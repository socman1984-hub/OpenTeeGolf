// The add-ons' walkthrough (see SOTGMainMenu.h, OTGAddOns.h): a window over the menu that shows one add-on
// at a time - a picture (MenuArt/AddOns/<id>.jpg), what it is, where to find it - and asks whether the
// player wants it.
//
//  - A new player: a welcome, every add-on, then what they picked
//  - Anyone else: only the add-ons added since they were last asked, if there are any
//  - Add-ons > Walk me through them: every one again
//
// Each answer is kept as it's given, so a walkthrough left half way carries on at the next start. It's drawn
// in the look of the menus being used, Modern or Classic.
//
// Testing: it stays away from other tests' pictures (TestRun). -addontour shows it in those too, and
// -addontourtest photographs every step (Saved/Screenshots/addontour_<n>.png), answering yes and no in turn,
// then closes the game. Give either a settings file of its own (-GameUserSettingsINI=<file>): answers are kept.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "App/OTGDriverCheck.h"
#include "App/OTGNetSubsystem.h"

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	// A run started by a test's switches: its pictures are of the menu, not of this window over it
	bool TestRun()
	{
		TArray<FString> Tokens, Switches;
		FCommandLine::Parse(FCommandLine::Get(), Tokens, Switches);
		for (const FString& S : Switches)
		{
			FString Name = S;
			S.Split(TEXT("="), &Name, nullptr);
			if (Name.EndsWith(TEXT("test"))) return true;
			for (const TCHAR* N : { TEXT("unattended"), TEXT("ExecCmds"), TEXT("execat"), TEXT("shot"), TEXT("menupreview"), TEXT("updatewindow"), TEXT("studio"), TEXT("howto"), TEXT("menusettings"), TEXT("nethost"), TEXT("netjoin") })
				if (Name == N) return true;
		}
		return false;
	}
	const otg::addons::FAddOn* AddOnOf(const FString& Id)
	{
		return otg::addons::All().FindByPredicate([&](const otg::addons::FAddOn& A) { return A.Id == Id; });
	}
	// (the bars and dots: PillBrush's corners are too round for anything this small)
	const FSlateBrush* TinyBrush()
	{
		static const FSlateRoundedBoxBrush B(FLinearColor::White, 2.f);
		return &B;
	}
	FString NamesOf(const TArray<FString>& Ids, bool bOn)
	{
		TArray<FString> L;
		for (const FString& Id : Ids) if (const otg::addons::FAddOn* A = AddOnOf(Id); A && otg::addons::On(*Id) == bOn) L.Add(A->Name);
		return FString::Join(L, TEXT(", "));
	}
}

void SOTGMainMenu::StartTour(ETour Kind)
{
	Tour = Kind;
	TourIds.Reset();
	TourSeen.Reset();
	if (Kind == ETour::Again) for (const otg::addons::FAddOn& A : otg::addons::All()) TourIds.Add(A.Id);
	else if (Kind != ETour::None) TourIds = otg::addons::NotAsked();
	if (!TourIds.Num()) Tour = ETour::None;
	// (the welcome: not for a new player who left half way and is back for the rest)
	TourAt = Kind == ETour::Welcome && TourIds.Num() == otg::addons::All().Num() ? -1 : 0;
	RebuildTour();
}

void SOTGMainMenu::TourOnStart()
{
	const bool bPhotograph = FParse::Param(FCommandLine::Get(), TEXT("addontourtest"));
	const bool bForced = bPhotograph || FParse::Param(FCommandLine::Get(), TEXT("addontour"));
	if ((TestRun() && !bForced) || (Net() && Net()->InSession())) return;
	StartTour(otg::addons::Welcoming() ? ETour::Welcome : ETour::Added);
	if (!bPhotograph) return;
	RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this, Step = -4, Shots = 0](double, float) mutable {
		if (!GEngine || ++Step < 0) return EActiveTimerReturnType::Continue;
		if (UOTGUpdateSubsystem* U = Updater(); U && U->StartupWindowOpen()) { U->CloseStartupWindow(); return EActiveTimerReturnType::Continue; }
		if (Step % 2 == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("addontourtest: %d: tour %d, step %d of %d; still to ask: %s"), Shots, int32(Tour), TourAt, TourIds.Num(), *FString::Join(otg::addons::NotAsked(), TEXT(",")));
			GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot addontour_%d"), Shots++));
			return EActiveTimerReturnType::Continue;
		}
		if (Tour == ETour::None) { GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop; }
		if (TourAt < 0) { TourAt = 0; RebuildTour(); }
		else if (TourIds.IsValidIndex(TourAt)) TourAnswer(TourAt % 2 == 0);
		else EndTour();
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGMainMenu::TourAnswer(bool bOn)
{
	if (!TourIds.IsValidIndex(TourAt)) return;
	const FString Id = TourIds[TourAt];
	// (gone through again, one left as it was isn't touched: its own settings stay as they are)
	if (Tour != ETour::Again || otg::addons::On(*Id) != bOn) SetAddOn(Id, bOn);
	otg::addons::SetAsked({ Id }, false);
	TourSeen.Add(Id);
	++TourAt;
	// (one or two new ones need no summing up)
	if (TourAt >= TourIds.Num() && Tour == ETour::Added) EndTour();
	else RebuildTour();
}

void SOTGMainMenu::EndTour()
{
	otg::addons::SetAsked(Tour == ETour::Again ? TArray<FString>() : TourIds, true);
	Tour = ETour::None;
	RebuildTour();
	Rebuild();   // (the Add-ons page beneath: its boxes as picked)
}

void SOTGMainMenu::RebuildTour()
{
	if (!TourBox) return;
	if (Tour == ETour::None) { TourBox->SetContent(SNullWidget::NullWidget); return; }
	const FLinearColor Tint = bModern ? otg::menu::Lime : Accent;
	auto Title = [this](const FString& S) {
		return SNew(STextBlock).Text(FText::FromString(S)).Font(bModern ? otg::menu::Display(36) : Font(28, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true);
	};
	auto Press = [this](const FString& Label, TFunction<void()> Fn, bool bMain) -> TSharedRef<SWidget> {
		if (bModern) return otg::menu::Action(Label, MoveTemp(Fn), bMain, 16);
		return Button(Label, MoveTemp(Fn), 16, bMain);
	};
	TSharedRef<SHorizontalBox> Foot = SNew(SHorizontalBox);
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	auto Link = [&](const FString& Label, TFunction<void()> Fn) { Foot->AddSlot().AutoWidth().VAlign(VAlign_Center)[Ghost(Label, MoveTemp(Fn), 14)]; };
	auto Space = [&]() { Foot->AddSlot().FillWidth(1)[SNullWidget::NullWidget]; };
	auto Add = [&](const TSharedRef<SWidget>& W) { Foot->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[W]; };

	if (TourAt < 0)
	{
		V->AddSlot().AutoHeight()[Caps(TEXT("Welcome"), 12, Tint)];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Title(TEXT("Welcome to Big Splash Golf"))];
		V->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Para(FString::Printf(TEXT("The game has %d extra parts, called add-ons. Take a quick look at each one and choose the ones you want. The ones you turn off stay out of your way."), TourIds.Num()), 17, Soft)];
		TSharedRef<SWrapBox> Names = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10, 10));
		for (const FString& Id : TourIds)
			if (const otg::addons::FAddOn* A = AddOnOf(Id))
				Names->AddSlot()[SNew(SBorder).BorderImage(InsetBrush()).Padding(FMargin(16, 10))[Text(A->Name, 15, Ink, "Bold")]];
		V->AddSlot().FillHeight(1).VAlign(VAlign_Center)[Names];
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 20)[Para(TEXT("You can change your mind at any time on the Add-ons page. If you skip this, everything is on except the gamepad."), 14, Dim)];
		Link(TEXT("Skip"), [this]() { EndTour(); });
		Space();
		Add(Press(TEXT("Show me"), [this]() { TourAt = 0; RebuildTour(); }, true));
	}
	else if (const otg::addons::FAddOn* A = TourIds.IsValidIndex(TourAt) ? AddOnOf(TourIds[TourAt]) : nullptr)
	{
		const FString Id = A->Id;
		const int32 N = TourIds.Num();
		const FString Kind = Tour == ETour::Added ? TEXT("New add-on") : TEXT("Add-on");
		V->AddSlot().AutoHeight()[Caps(N > 1 ? FString::Printf(TEXT("%s %d of %d"), *Kind, TourAt + 1, N) : Kind, 12, Tint)];
		// (how far along: a bar for each, lit up to this one)
		if (N > 1)
		{
			TSharedRef<SHorizontalBox> Bars = SNew(SHorizontalBox);
			for (int32 i = 0; i < N; i++)
				Bars->AddSlot().FillWidth(1).Padding(0, 0, i + 1 < N ? 6 : 0, 0)
				[SNew(SBox).HeightOverride(4)[SNew(SBorder).BorderImage(TinyBrush()).BorderBackgroundColor(i <= TourAt ? Tint : FLinearColor(1, 1, 1, 0.12f)).Padding(0)]];
			V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Bars];
		}
		V->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[Title(A->Name)];
		TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
		for (int32 i = 0; i < A->Points.Num(); i++)
		{
			if (!i) { Words->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Para(A->Points[i], 17, Ink)]; continue; }
			Words->AddSlot().AutoHeight().Padding(0, 9, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(2, 7, 12, 0)[SNew(SBox).WidthOverride(7).HeightOverride(7)[SNew(SBorder).BorderImage(TinyBrush()).BorderBackgroundColor(Tint).Padding(0)]]
				+ SHorizontalBox::Slot().FillWidth(1)[Para(A->Points[i], 14, Soft)]
			];
		}
		if (!A->Where.IsEmpty())
		{
			Words->AddSlot().AutoHeight().Padding(0, 20, 0, 0)[Caps(TEXT("Where to find it"), 11, Tint)];
			Words->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(A->Where, 14, Ink)];
		}
		TSharedRef<SHorizontalBox> Middle = SNew(SHorizontalBox);
		if (const FSlateBrush* Picture = MenuArt(TEXT("AddOns/") + Id + TEXT(".jpg")))
			Middle->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 32, 0)[SNew(SBox).WidthOverride(560).HeightOverride(315)[SNew(SImage).Image(Picture)]];
		Middle->AddSlot().FillWidth(1).VAlign(VAlign_Top)[Words];
		V->AddSlot().FillHeight(1).Padding(0, 18, 0, 14)[Middle];

		// (answered already, or gone through again: the buttons say what it is now)
		const bool bOn = otg::addons::On(*Id), bKnown = Tour == ETour::Again || TourSeen.Contains(Id);
		if (TourAt > 0) Link(TEXT("Back"), [this]() { --TourAt; RebuildTour(); });
		if (N > 1) Link(Tour == ETour::Again ? TEXT("Close") : TEXT("Skip the rest"), [this]() { EndTour(); });
		Space();
		const FString Hint = Id == TEXT("online") && Net() && Net()->InSession() ? FString(TEXT("You're in an online game: leave it before turning this off."))
			: bKnown ? FString(bOn ? TEXT("It's on now") : TEXT("It's off now")) : Tour == ETour::Added ? FString(TEXT("You can change this on the Add-ons page")) : FString();
		Foot->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(Hint, 13, Dim)];
		TSharedRef<SWidget> No = Press(!bKnown ? TEXT("No thanks") : bOn ? TEXT("Turn it off") : TEXT("Leave it off"), [this]() { TourAnswer(false); }, !bOn);
		No->SetEnabled(!(Id == TEXT("online") && Net() && Net()->InSession()));
		Add(No);
		Add(Press(bKnown && bOn ? TEXT("Keep it on") : TEXT("Turn it on"), [this]() { TourAnswer(true); }, bOn));
	}
	else
	{
		const FString On = NamesOf(TourIds, true), Off = NamesOf(TourIds, false);
		V->AddSlot().AutoHeight()[Caps(TEXT("Add-ons"), 12, Tint)];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Title(TEXT("You're all set"))];
		TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
		auto List = [&](const TCHAR* Name, const FString& Names) {
			if (Names.IsEmpty()) return;
			L->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Caps(Name, 12, Tint)];
			L->AddSlot().AutoHeight().Padding(0, 0, 0, 26)[Para(Names, 18, Ink)];
		};
		List(TEXT("On"), On);
		List(TEXT("Off"), Off);
		V->AddSlot().FillHeight(1).Padding(0, 28, 0, 0)[L];
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 20)[Para(TEXT("Change any of these on the Add-ons page, where you can go through this again too. When the game gets a new add-on, it will ask you about that one."), 14, Dim)];
		Link(TEXT("Back"), [this]() { TourAt = TourIds.Num() - 1; RebuildTour(); });
		Space();
		Add(Press(TEXT("Done"), [this]() { EndTour(); }, true));
	}
	V->AddSlot().AutoHeight()[Foot];
	// (always the same size, so the buttons stay where they are from one to the next; smaller on a small window)
	TourBox->SetContent(SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
		[SNew(SBox).WidthOverride(1120).HeightOverride(640)[Card(V, FMargin(36, 30))]]);
}

TSharedRef<SWidget> SOTGMainMenu::TourWindow()
{
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f)).Padding(FMargin(30))
		// (after an update's window and the graphics driver's, not under them)
		.Visibility_Lambda([this]() {
			UOTGUpdateSubsystem* U = Updater();
			return Tour != ETour::None && !(U && U->StartupWindowOpen()) && !otg::driver::Get().bOld ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[SAssignNew(TourBox, SBox)];
}
