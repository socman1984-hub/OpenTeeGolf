// Full-screen pause presentation. Game rules and settings stay in OTGRoundMenu.cpp.
#include "Round/OTGRound.h"
#include "Round/OTGRoundTee.h"
#include "Round/OTGRoundShared.h"
#include "App/OTGAddOns.h"
#include "Course/OTGTextures.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "UI/OTGUi.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"

using namespace otg::ui;
using namespace otg::menu;

// Brushes keep stable addresses across tab changes. The resources last for this round only.
struct FOTGPauseArt
{
	TArray<TStrongObjectPtr<UTexture2D>> Textures;
	TMap<FString, TSharedPtr<FSlateBrush>> Brushes;

	const FSlateBrush* Get(const FString& File)
	{
		if (auto* B = Brushes.Find(File)) return B->Get();
		const FString Path = FPaths::ProjectDir() / TEXT("MenuArt") / File;
		return Put(File, otg::LoadTexture(Path, otg::ETexKind::Photo, 768, GetTransientPackage()));
	}

	const FSlateBrush* Put(const FString& Key, UTexture2D* Image)
	{
		if (!Image) return nullptr;
		Textures.Emplace(Image);
		TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
		B->SetResourceObject(Image);
		B->ImageSize = FVector2D(Image->GetSizeX(), Image->GetSizeY());
		Brushes.Add(Key, B);
		return B.Get();
	}

	const FSlateBrush* Layout(const UOTGCourseData& Course)
	{
		if (auto* B = Brushes.Find(TEXT("#map"))) return B->Get();
		return Put(TEXT("#map"), otg::menu::DrawLayout(Course));
	}

	const FSlateBrush* Flyover(const FString& CourseId)
	{
		if (auto* B = Brushes.Find(TEXT("#flight"))) return B->Get();
		const FString File = CoverFile(CourseId);
		if (FPaths::FileExists(File))
			if (UTexture2D* Tex = otg::LoadTexture(File, otg::ETexKind::Photo, 768, GetTransientPackage()))
				return Put(TEXT("#flight"), Tex);
		return Get(TEXT("Round/round-flyover.jpg"));
	}

	const FSlateBrush* Wash(bool bTile)
	{
		const FString Key = bTile ? TEXT("#tile") : TEXT("#screen");
		if (auto* B = Brushes.Find(Key)) return B->Get();
		otg::FPicture Pic;
		Pic.W = 128; Pic.H = 72; Pic.Channels = 4;
		for (int32 Y=0; Y<Pic.H; ++Y)
			for (int32 X=0; X<Pic.W; ++X)
			{
				const float U = X/127.f, V = Y/71.f;
				const float Left = bTile ? 1.f-.93f*FMath::SmoothStep(.31f,.94f,U) :
					.98f-.95f*FMath::SmoothStep(.045f,.61f,U);
				const float Top = bTile ? 0.f : .96f*(1.f-FMath::SmoothStep(.03f,.34f,V));
				const float Bottom = bTile ? .4f*V : FMath::SmoothStep(.49f,.91f,V);
				const float A = 1.f-(1.f-Left)*(1.f-Top)*(1.f-Bottom);
				Pic.Pixels.Append({uint8(bTile?27:16),uint8(bTile?33:21),uint8(bTile?14:6),uint8(255*A)});
			}
		return Put(Key, otg::MakeTexture(Pic, otg::ETexKind::Photo, GetTransientPackage()));
	}

	TSharedRef<SWidget> Icon(const FString& Id, float Size, FLinearColor Color = Lime)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
			[SNew(SImage).Image(Get(TEXT("Round/") + Id + TEXT(".png"))).ColorAndOpacity(Color)];
	}

	TSharedRef<SButton> ActionIcon(const FString& Id, const FString& Label, TFunction<void()> Click, bool Primary = false, int32 Size = 16)
	{
		const FLinearColor Tint = Primary ? Forest : Ink;
		return SNew(SButton).ButtonStyle(&Style(Primary)).ContentPadding(FMargin(23,14))
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[Icon(Id,Size+5,Tint)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Label,Size,Tint,"Bold")]];
	}

	TSharedRef<SButton> Tile(const FString& Id, const FString& Title, const FString& Detail,
		const FSlateBrush* Picture, TFunction<void()> Click)
	{
		static const FButtonStyle Frame = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(FColor(14,33,27)),14.f,FLinearColor(1,1,1,.24f),1.f))
			.SetHovered(FSlateRoundedBoxBrush(Forest,14.f,Lime,2.f))
			.SetPressed(FSlateRoundedBoxBrush(Forest,14.f,Lime,3.f));
		auto Layers = SNew(SOverlay);
		if (Picture)
		{
			Layers->AddSlot().Padding(128,0,0,0)
				[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)
					[SNew(SImage).Image(Picture)]];
			Layers->AddSlot()[SNew(SImage).Image(Wash(true))];
		}
		Layers->AddSlot().Padding(23,0).VAlign(VAlign_Center)
		[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0,0,0,14)[Icon(Id,30)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Title,20,Ink,"Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[Text(Detail,14,Ink)]];
		return SNew(SButton).ButtonStyle(&Frame).ContentPadding(3).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })[Layers];
	}
};

namespace
{
	TSharedRef<SWidget> PauseTitle(const FString& Label, int32 Size = 67)
	{
		return SNew(SBox).HeightOverride(Size*1.6f)
			[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			.HAlign(HAlign_Left).VAlign(VAlign_Center)
			[SNew(STextBlock).Text(FText::FromString(Label)).Font(Display(Size)).ColorAndOpacity(Ink)]];
	}

	TSharedRef<SWidget> PauseLabel(FOTGPauseArt& Art, const FString& Label)
	{
		FSlateFontInfo Face = Font(13,"Bold");
		Face.LetterSpacing = 110;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[Art.Icon(TEXT("Pause"),17)]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(Face).ColorAndOpacity(Lime).Text(FText::FromString(Label.ToUpper()))];
	}

	TSharedRef<SWidget> PauseLine()
	{
		return SNew(SBox).HeightOverride(1)[Box(SNullWidget::NullWidget,FMargin(0),FLinearColor(1,1,1,.19f))];
	}

	TSharedRef<SWidget> PausePanel(const TSharedRef<SWidget>& Inside)
	{
		static const FSlateRoundedBoxBrush Fill(FLinearColor(FColor(14,34,28,248)),16.f,FLinearColor(1,1,1,.18f),1.f);
		return SNew(SBorder).BorderImage(&Fill).Padding(28,20)[Inside];
	}

	// All Slate callbacks resolve the round at click time. Close before changing play state.
	TFunction<void()> PauseAction(AOTGRound* Round, TFunction<void(AOTGRound&)> Fn, bool Close = false)
	{
		return [Self=TWeakObjectPtr<AOTGRound>(Round), Fn, Close]() {
			if (!Self.IsValid() || !Self->IsPaused()) return;
			if (Close) Self->TogglePause();
			Fn(*Self);
		};
	}
}

void AOTGRound::SetMenuDialog(EMenuDialog Dialog)
{
	if (!bPaused) return;
	MenuDialog = Dialog;
	ShowMenu();
}

void AOTGRound::ShowModernMenu(const TSharedRef<SWidget>& Options)
{
	if (!PauseArt) PauseArt = MakeShared<FOTGPauseArt>();
	FOTGPauseArt& Art = *PauseArt;
	const TCHAR* Tabs[] = { TEXT("This round"), TEXT("Settings"), TEXT("Launch monitor"), TEXT("Camera") };
	auto Nav = SNew(SHorizontalBox);
	Nav->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(54).HeightOverride(52)
		[SNew(SImage).Image(Art.Get(TEXT("Flag.png")))]];
	Nav->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12,0,70,0)
	[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("BIG SPLASH"),18,Ink,"BoldItalic")]
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("G O L F"),11,Ink,"Bold")]];
	static const FButtonStyle TabStyle = FButtonStyle().SetNormal(FSlateNoResource())
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1,1,1,.06f),8.f)).SetPressed(FSlateNoResource());
	for (int32 T : {0,1,3,2})
	{
		const bool Active = T == MenuTab;
		Nav->AddSlot().AutoWidth().Padding(16,0)
		[SNew(SButton).ButtonStyle(&TabStyle).ContentPadding(FMargin(5,0))
			.OnClicked_Lambda([Self=TWeakObjectPtr<AOTGRound>(this),T]() {
				if (Self.IsValid() && Self->bPaused) Self->ShowMenu(T);
				return FReply::Handled();
			})
			[SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1).VAlign(VAlign_Center)[Text(Tabs[T],17,Active ? Lime : Ink,"Bold")]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(3)
					[Box(SNullWidget::NullWidget,FMargin(0), Active ? Lime : FLinearColor::Transparent)]]]];
	}
	Nav->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
	Nav->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[Art.ActionIcon(TEXT("LogOut"), TEXT("Exit to menu"), PauseAction(this,[](AOTGRound& R){ R.SetMenuDialog(EMenuDialog::Exit); }),false,14)];

	auto Layout = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(102)[Nav]]
		+ SVerticalBox::Slot().AutoHeight()[PauseLine()];
	if (MenuTab == 0)
	{
		Layout->AddSlot().FillHeight(1)[PauseHome()];
	}
	else
	{
		const float Offset = MenuScroll ? MenuScroll->GetScrollOffset() : 0.f;
		auto Scroll = SAssignNew(MenuScroll,SScrollBox)
			+ SScrollBox::Slot().Padding(0,0,15,0)[Options];
		MenuScroll->SetScrollOffset(Offset);
		Layout->AddSlot().FillHeight(1).HAlign(HAlign_Left).Padding(0,38,0,0)
		[SNew(SBox).WidthOverride(MenuTab == 2 ? 1120.f : 790.f)
			[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[PauseLabel(Art,bPractice || bRange ? TEXT("Practice paused") : TEXT("Round paused"))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0,6,0,18)[PauseTitle(Tabs[MenuTab],52)]
				+ SVerticalBox::Slot().FillHeight(1)[PausePanel(Scroll)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0,24,0,0)
				[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Art.ActionIcon(TEXT("Play"), TEXT("Resume"), PauseAction(this,[](AOTGRound& R){ R.TogglePause(); }),true)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(16,0)[Action(TEXT("Back to round"),PauseAction(this,[](AOTGRound& R){ R.ShowMenu(0); }))]]]];
	}

	auto Layer = SNew(SOverlay);
	if (!MenuTab && !bRange && !Replay.bWatch && Data && Data->Holes.IsValidIndex(HoleIndex))
	{
		// Project the real pin onto the same 1600 x 900 design area as the title.
		// Suppress the tag when the camera points away or it would obscure controls.
		static const FSlateRoundedBoxBrush PinBg(FLinearColor(FColor(7,28,21,242)),9.f,FLinearColor(1,1,1,.3f),1.f);
		Layer->AddSlot()[SNew(SCanvas).Visibility(EVisibility::HitTestInvisible).Clipping(EWidgetClipping::ClipToBounds)
			+ SCanvas::Slot().Size(FVector2D(138,118))
			.Position_Lambda([Self=TWeakObjectPtr<AOTGRound>(this)]() -> FVector2D {
				const FVector2D Hidden(-500,-500);
				if (!Self.IsValid() || !Self->GetWorld() || !Self->Data || !Self->Data->Holes.IsValidIndex(Self->HoleIndex)) return Hidden;
				APlayerController* PC = Self->GetWorld()->GetFirstPlayerController();
				int32 W=0, H=0;
				FVector2D Pixel;
				if (!PC || !PC->ProjectWorldLocationToScreen(Self->World(Self->Pin()),Pixel,true)) return Hidden;
				PC->GetViewportSize(W,H);
				const double Scale = FMath::Min(W/1600., H/900.);
				if (Scale <= 0) return Hidden;
				const FVector2D At = (Pixel - FVector2D(W*.5,H*.5))/Scale + FVector2D(800,450);
				if (At.X < 80 || At.X > 1520 || At.Y < 228 || At.Y > 610 ||
					(At.X < 843 && (At.X < 345 || At.Y > 292))) return Hidden;
				return At - FVector2D(69,118);
			})
			[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[SNew(SBorder).BorderImage(&PinBg).Padding(13,9)
					[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,9,0)[Art.Icon(TEXT("Flag"),18)]
						+ SHorizontalBox::Slot().AutoWidth()[Text(Len(DistToPin()),15,Ink,"Bold")]]]
				+ SVerticalBox::Slot().FillHeight(1).HAlign(HAlign_Center)[SNew(SBox).WidthOverride(2)[Box(SNullWidget::NullWidget,FMargin(0),Ink)]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(12).HeightOverride(4)[Box(SNullWidget::NullWidget,FMargin(0),Lime)]]]];
	}
	Layer->AddSlot().Padding(66,0,66,49)[SNew(SBox).IsEnabled(MenuDialog == EMenuDialog::None)[Layout]];
	if (MenuDialog != EMenuDialog::None)
	{
		Layer->AddSlot()[Box(SNullWidget::NullWidget,FMargin(0),FLinearColor(.001f,.006f,.004f,.79f))];
		Layer->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[PauseConfirmation()];
	}
	// Match the main menu's typography and proportions even on a small simulator screen.
	Hud->ShowMenu(SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(Art.Wash(false))]
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
			[SNew(SBox).WidthOverride(1600).HeightOverride(900)[Layer]]]);
}

TSharedRef<SWidget> AOTGRound::PauseHome()
{
	FOTGPauseArt& Art = *PauseArt;
	const bool HasHole = !bRange && !Replay.bWatch && Data && Data->Holes.IsValidIndex(HoleIndex);
	const bool Practice = bPractice || bRange;
	const bool Multi = HasHole && !Turns.Game->Single() && !Online.bTogether;
	const bool CanScore = HasHole && !bPractice;
	const bool Voting = HoleVote.State != FOTGRoundHoleVote::EState::None;
	const FString Player = Multi ? Turns.Game->SideLabel(Turns.SideIdx) : FString();
	FString Title = Data ? Data->CourseName : FString();
	if (Title.IsEmpty() && Data) Title = Data->CourseId.Replace(TEXT("_"),TEXT(" "));
	if (!Title.RemoveFromEnd(TEXT(" Golf Club"))) Title.RemoveFromEnd(TEXT(" Golf Course"));
	if (bRange) Title = TEXT("Driving range");
	else if (bMini) Title = TEXT("Putt-putt");
	if (Title.IsEmpty()) Title = TEXT("Golf");
	auto Summary = SNew(SHorizontalBox);
	auto Stat = [&](const FString& Label, bool bTee = false) {
		if (Summary->NumSlots())
			Summary->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(22,0)
				[SNew(SBox).WidthOverride(1).HeightOverride(22)[Box(SNullWidget::NullWidget,FMargin(0),FLinearColor(1,1,1,.38f))]];
		if (bTee)
		{
			static const FSlateRoundedBoxBrush Dot(FLinearColor::White,7.f,FLinearColor(1,1,1,.65f),1.f);
			Summary->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,9,0)
				[SNew(SBox).WidthOverride(14).HeightOverride(14)
					[SNew(SBorder).BorderImage(&Dot).BorderBackgroundColor(otg::tees::TeeColour(TeeName))]];
		}
		Summary->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(Label,17,Ink,"Bold")];
	};
	if (HasHole)
	{
		const FOTGHole& H = Hole();
		Stat(FString::Printf(TEXT("Hole %d of %d"),H.Number,Data->Holes.Num()));
		Stat(FString::Printf(TEXT("Par %d"),H.Par));
		Stat(Len(Dist(TeeOf(H,TeeName),Pin())));
		if (!bMini && !TeeName.IsEmpty()) Stat(TeeName + TEXT(" tees"),true);
	}
	else Stat(Replay.bWatch ? TEXT("Shot replay") : TEXT("Practice"));

	auto Buttons = SNew(SHorizontalBox);
	auto Add = [&](const TSharedRef<SWidget>& W) { Buttons->AddSlot().AutoWidth().Padding(0,0,16,0)[W]; };
	const TCHAR* Resume = Replay.bWatch ? TEXT("Resume replay") : Practice ? TEXT("Resume practice") : TEXT("Resume round");
	Add(Art.ActionIcon(TEXT("Play"), Resume, PauseAction(this,[](AOTGRound& R){ R.TogglePause(); }),true));
	Add(Art.ActionIcon(TEXT("Table2"), TEXT("Scorecard"), PauseAction(this,[](AOTGRound& R){ R.ToggleScorecard(); },true)));
	if (History.bOn && History.Rec.Shots.Num() > 8)
		Add(Action(TEXT("Highlights"),PauseAction(this,[](AOTGRound& R){ R.WatchHighlights(); },true)));
	if (Multi && Turns.Game->F.Shared != TEXT("scramble"))
		Add(Action(TEXT("Change turn"),PauseAction(this,[](AOTGRound& R){ R.SetMenuDialog(EMenuDialog::Turn); })));

	auto Hero = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[PauseLabel(Art,Replay.bWatch ? TEXT("Replay paused") : Practice ? TEXT("Practice paused") : TEXT("Round paused"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0,14,0,16)[SNew(SBox).WidthOverride(722)[PauseTitle(Title)]]
		+ SVerticalBox::Slot().AutoHeight()[Summary]
		+ SVerticalBox::Slot().AutoHeight().Padding(0,42,0,0)[Buttons];
	auto Page = SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1).HAlign(HAlign_Left).VAlign(VAlign_Center)[Hero];
	if (!HasHole) return Page;

	auto ActionHeader = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("Hole actions"),20,Ink,"Bold")]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(20,0)[PauseLine()];
	if (Voting && HoleVote.IsAsking())
	{
		ActionHeader->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,15,0)[Text(TEXT("Waiting for ") + HoleVote.Waiting(),14,Lime)];
		ActionHeader->AddSlot().AutoWidth()[Button(TEXT("Stop asking"),PauseAction(this,[](AOTGRound& R){
			R.HoleVote.Cancel(TEXT("You stopped asking")); R.ShowMenu();
		}),14)];
	}
	else
	{
		const FString Format = Practice ? TEXT("Practice") : Turns.Game->F.Name;
		const FString Status = (Multi ? Player + TEXT("     ·     ") : FString()) + Format
			+ FString::Printf(TEXT("     ·     %d stroke%s"),Strokes,Strokes == 1 ? TEXT("") : TEXT("s"));
		ActionHeader->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(Status,14,Mist,"Bold")];
	}
	auto Tiles = SNew(SHorizontalBox);
	auto Card = [&](const TSharedRef<SButton>& Tile, bool Enabled) {
		Tile->SetEnabled(Enabled);
		Tiles->AddSlot().FillWidth(1).Padding(Tiles->NumSlots() ? 20.f : 0.f,0,0,0)[Tile];
	};
	if (!bMini)
	{
		Card(Art.Tile(TEXT("CirclePlay"),TEXT("Watch flyover"),Phase == EPhase::Ready ? TEXT("Preview the route to the green") : TEXT("Available when the ball stops"),
			Art.Flyover(Data->CourseId),PauseAction(this,[](AOTGRound& R){ R.WatchFlyover(); },true)),Phase == EPhase::Ready);
	}
	Card(Art.Tile(TEXT("MapPinned"),TEXT("Change hole"),Online.bOn ? TEXT("Ask the group to move") : Practice ? TEXT("Choose another hole") : TEXT("Skip ahead or choose a hole"),
		Art.Layout(*Data),PauseAction(this,[](AOTGRound& R){ R.SetMenuDialog(EMenuDialog::Change); })),Phase != EPhase::Done && !Voting && LastHole-FirstHole > 1);
	if (CanScore)
	{
		const bool Mine = !Online.bOn || Online.bTogether || Online.IsLocalSide(Turns.SideIdx);
		const bool CanFinish = Phase == EPhase::Ready && Mine && !Replay.bOn && !Turns.Game->Sides[Turns.SideIdx].bHoled;
		Card(Art.Tile(TEXT("FlagTriangleRight"),TEXT("Finish hole"),CanFinish ? TEXT("Review your score first") : !Mine ? TEXT("Only on your turn") : TEXT("Unavailable for this shot"),
			Art.Get(TEXT("Round/round-cup.png")),PauseAction(this,[](AOTGRound& R){ R.SetMenuDialog(EMenuDialog::Finish); })),CanFinish);
	}
	if (!bMini && otg::addons::On(TEXT("editor")) && !Online.bOn)
	{
		auto Edit = Action(TEXT("Edit flyover"),PauseAction(this,[](AOTGRound& R){ R.EditFlyover(); },true),false,13);
		Edit->SetContentPadding(FMargin(14,6));
		ActionHeader->AddSlot().AutoWidth().Padding(20,0,0,0)[Edit];
	}
	Page->AddSlot().AutoHeight().Padding(0,0,0,16)[ActionHeader];
	Page->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(159)[Tiles]];
	return Page;
}

TSharedRef<SWidget> AOTGRound::PauseConfirmation()
{
	auto Content = SNew(SVerticalBox);
	auto Buttons = SNew(SHorizontalBox);
	Buttons->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
	auto Add = [&](const TSharedRef<SButton>& B) { Buttons->AddSlot().AutoWidth().Padding(12,0,0,0)[B]; };
	Add(Action(TEXT("Cancel"),PauseAction(this,[](AOTGRound& R){ R.SetMenuDialog(EMenuDialog::None); })));
	auto Title = [&](const FString& Label, const FString& About) {
		Content->AddSlot().AutoHeight()[PauseTitle(Label,36)];
		Content->AddSlot().AutoHeight().Padding(0,12,0,20)
			[SNew(STextBlock).Text(FText::FromString(About)).AutoWrapText(true).Font(Font(16)).ColorAndOpacity(Mist)];
	};
	if (MenuDialog == EMenuDialog::Change)
	{
		Title(TEXT("Change hole"), (Online.bOn ? FString(TEXT("Everyone must agree before you move. ")) : FString()) +
			(bPractice ? TEXT("Choose a hole to practice.") : TEXT("The hole you leave will be unscored. You can return to it later.")));
		const int32 End = FMath::Min(LastHole,Data->Holes.Num());
		int32 Default = INDEX_NONE;
		bool HasPick = false;
		for (int32 I=FirstHole; I<End; ++I)
		{
			if (I == HoleIndex) continue;
			if (Default == INDEX_NONE || I == HoleIndex+1) Default = I;
			if (Data->Holes[I].Number == MenuHolePick) HasPick = true;
		}
		if (!HasPick) MenuHolePick = Default != INDEX_NONE ? Data->Holes[Default].Number : -1;
		auto Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(5));
		for (int32 I=FirstHole; I<End; ++I)
		{
			const FOTGHole& H = Data->Holes[I];
			const int32 Number = H.Number;
			const bool Selected = Number == MenuHolePick;
			const FLinearColor Color = Selected ? Forest : Ink;
			Grid->AddSlot((I-FirstHole)%6,(I-FirstHole)/6)
			[SNew(SButton).ButtonStyle(&Style(Selected)).HAlign(HAlign_Center).ContentPadding(FMargin(4,11))
				.IsEnabled(I != HoleIndex)
				.OnClicked_Lambda([Self=TWeakObjectPtr<AOTGRound>(this),Number](){
					if (Self.IsValid() && Self->bPaused) { Self->MenuHolePick=Number; Self->ShowMenu(); }
					return FReply::Handled();
				})
				[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::FromInt(Number),18,Color,"Bold")]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("Par %d"),H.Par),13,Color)]]];
		}
		Content->AddSlot().AutoHeight()[SNew(SBox).MaxDesiredHeight(420)[SNew(SScrollBox)+SScrollBox::Slot()[Grid]]];
		if (!bPractice)
			Add(Action(Online.bOn ? TEXT("Ask to skip") : TEXT("Skip to next hole"),PauseAction(this,[](AOTGRound& R){ R.SkipHole(); },true),false,15));
		const FString Go = FString(Online.bOn ? TEXT("Ask to go to hole ") : TEXT("Go to hole ")) + FString::FromInt(MenuHolePick);
		auto Confirm = Action(Go,PauseAction(this,[](AOTGRound& R){ R.GoToHole(R.MenuHolePick); },true),true,15);
		Confirm->SetEnabled(Default != INDEX_NONE && Phase != EPhase::Done && HoleVote.State == FOTGRoundHoleVote::EState::None);
		Add(Confirm);
	}
	else if (MenuDialog == EMenuDialog::Finish)
	{
		int32 Remaining = 0;
		const int32 Total = FinishScore(&Remaining);
		const FString For = Turns.Game->Single() || Online.bTogether ? FString() : TEXT(" for ") + Turns.Game->SideLabel(Turns.SideIdx);
		Title(FString::Printf(TEXT("Finish hole %d%s?"),Hole().Number,*For),
			Total >= MaxStrokes() ? TEXT("The final score is capped at this hole's maximum.") : TEXT("Finishing now adds the estimated strokes left and one penalty stroke."));
		auto ScoreRow = [&](const FString& Label, int32 Value, bool Final = false) {
			Content->AddSlot().AutoHeight()[PauseLine()];
			Content->AddSlot().AutoHeight().Padding(2,13)
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[Text(Label,16,Final ? Lime : Ink)]
				+ SHorizontalBox::Slot().AutoWidth()[Text(FString::FromInt(Value),17,Final ? Lime : Ink,"Bold")]];
		};
		ScoreRow(TEXT("Strokes taken"),Strokes);
		ScoreRow(TEXT("Estimated strokes remaining"),Remaining);
		ScoreRow(TEXT("Penalty stroke"),1);
		ScoreRow(TEXT("Score to record"),Total,true);
		Add(Action(TEXT("Finish hole"),PauseAction(this,[](AOTGRound& R){ R.FinishHole(); },true),true));
	}
	else if (MenuDialog == EMenuDialog::Turn)
	{
		Title(TEXT("Change turn"), Online.bOn ? TEXT("Ask another player to take the next shot.") : TEXT("Choose who plays the next shot."));
		auto Players = SNew(SVerticalBox);
		for (int32 I=0; I<Turns.Game->Sides.Num(); ++I)
		{
			auto Pick = Action(Turns.Game->SideLabel(I),PauseAction(this,[I](AOTGRound& R){ R.PickTurn(I); },true),I == Turns.SideIdx);
			Pick->SetEnabled(I != Turns.SideIdx && !Turns.Game->Sides[I].bHoled && Phase == EPhase::Ready && !Replay.bOn);
			Players->AddSlot().AutoHeight().Padding(0,4)[Pick];
		}
		Content->AddSlot().AutoHeight()[SNew(SBox).MaxDesiredHeight(400)[SNew(SScrollBox)+SScrollBox::Slot()[Players]]];
	}
	else
	{
		const bool Saved = Keep.HasPlay();
		Title(TEXT("Exit to main menu?"), Saved ? TEXT("Your round is saved after each shot. Resume it later from Play.") :
			Online.bOn && Phase != EPhase::Done ? TEXT("You will leave the online game.") : TEXT("Leave this session and return to the main menu?"));
		Add(Action(Saved ? TEXT("Save and quit") : TEXT("Exit to menu"),PauseAction(this,[](AOTGRound& R){ R.QuitToMenu(); }),true));
	}
	Content->AddSlot().AutoHeight().Padding(0,22,0,6)[Buttons];
	return SNew(SBox).WidthOverride(740)[PausePanel(Content)];
}
