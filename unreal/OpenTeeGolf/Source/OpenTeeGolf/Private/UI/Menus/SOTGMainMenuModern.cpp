// Modern views share the existing setup, course browser, game modes and launch checks.
#include "UI/Menus/SOTGMainMenu.h"
#include "UI/Menus/SOTGMenuStyle.h"
#include "App/OTGAddOns.h"

using namespace otg::menu;

namespace
{
	TSharedRef<SWidget> Title(const FString& Name, int32 Size, float Height)
	{
		return SNew(SBox).HeightOverride(Height)
			[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				.HAlign(HAlign_Left).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Display(Size)).Text(FText::FromString(Name)).ColorAndOpacity(Ink)
					.ShadowOffset(FVector2D(0,2)).ShadowColorAndOpacity(FLinearColor(0,0,0,.3f))]];
	}
	TSharedRef<SWidget> Crop(const FSlateBrush* Picture)
	{
		return SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)
			[SNew(SImage).Image(Picture)];
	}
	FString ShortCourseName(const FString& Name)
	{
		FString Short = Name;
		if (!Short.RemoveFromEnd(TEXT(" Golf Club"))) Short.RemoveFromEnd(TEXT(" Golf Course"));
		return Short;
	}

	constexpr int32 CardsPerPage = 5;

	// Arrows only replace the visible cards. Browsing never changes the selected course
	// or loads the full library's photos. PageIndex belongs to the menu, not the row.
	TSharedRef<SWidget> CardStrip(const TCHAR* Label, const TCHAR* Noun, int32& PageIndex, int32 Total,
		const TSharedRef<SWidget>& More, TFunction<TSharedRef<SWidget>(int32)> CardAt,
		const TSharedRef<SWidget>& EmptyAction = SNullWidget::NullWidget)
	{
		const int32 LastPage = Total ? (Total - 1) / CardsPerPage : 0;
		auto Row = SNew(SHorizontalBox);
		auto Count = Text(FString(),14,Forest,"Bold");
		auto ShowPage = [&PageIndex, Row, Count, Total, LastPage, CardAt = MoveTemp(CardAt)](int32 Index) {
			PageIndex = FMath::Clamp(Index, 0, LastPage);
			const int32 First = PageIndex * CardsPerPage;
			const int32 End = FMath::Min(First + CardsPerPage, Total);
			FString Range = FString::FromInt(Total);
			if (LastPage)
				Range = First + 1 == End ? FString::Printf(TEXT("%d of %d"), End, Total)
					: FString::Printf(TEXT("%d\u2013%d of %d"), First + 1, End, Total);
			Count->SetText(FText::FromString(Range));
			Row->ClearChildren();
			for (int32 I = First; I < First + CardsPerPage; ++I)
				Row->AddSlot().FillWidth(1).Padding(7,0)[I < End ? CardAt(I) : SNullWidget::NullWidget];
		};
		ShowPage(PageIndex);
		auto Arrow = [&PageIndex, &ShowPage, LastPage, Noun](int32 Direction) {
			const bool bNext = Direction > 0;
			return SNew(SBox).WidthOverride(56).HeightOverride(80)
			[
				SNew(SButton).ButtonStyle(&Style(false)).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.IsEnabled_Lambda([&PageIndex, bNext, LastPage]() { return bNext ? PageIndex < LastPage : PageIndex > 0; })
				.ToolTipText(FText::FromString(FString(bNext ? TEXT("Next ") : TEXT("Previous ")) + Noun))
				.OnClicked_Lambda([&PageIndex, ShowPage, Direction]() { ShowPage(PageIndex + Direction); return FReply::Handled(); })
				[Text(bNext ? TEXT("\u203A") : TEXT("\u2039"),38,Lime,"Bold")]
			];
		};
		auto Strip = SNew(SHorizontalBox);
		if (LastPage) Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,7,0)[Arrow(-1)];
		Strip->AddSlot().FillWidth(1)[Row];
		if (LastPage) Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(7,0,0,0)[Arrow(1)];
		auto Heading = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Label,21,Ink,"Bold")];
		if (Total)
			Heading->AddSlot().AutoWidth().Padding(12,0).VAlign(VAlign_Center)
				[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(Lime).Padding(FMargin(10,3))[Count]];
		else
			Heading->AddSlot().AutoWidth().Padding(12,0).VAlign(VAlign_Center)[EmptyAction];
		Heading->AddSlot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center)[More];
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[Heading]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(Total ? 176.f : 0.f)[Strip]];
	}
}

void SOTGMainMenu::SetModern(bool bOn)
{
	if (otg::menu::ClassicLaunch()) otg::menu::bModernForClassicLaunch = bOn;
	else otg::menu::Save(TEXT("ModernMenus"), bOn);
	bModern = bOn;
	PlayView = EPlayView::Home;
	PracticeFocus.Reset();
	bPracticeAll = false;
	Rebuild();
}

void SOTGMainMenu::OpenPlay(EPlayView View)
{
	PlayView = View;
	Page = EPage::Play;
	OptionsScroll.Reset();
	Rebuild();
}

FReply SOTGMainMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (bModern && Event.GetKey() == EKeys::Escape)
	{
		if (Page == EPage::Play && PlayView != EPlayView::Home && ConfirmDelete.IsEmpty() && !bShowLoadShared)
		{
			OpenPlay(EPlayView::Home);
			return FReply::Handled();
		}
		if (Page == EPage::Practice && (bPracticeAll || !PracticeFocus.IsEmpty()))
		{
			GoToPage(EPage::Practice);
			return FReply::Handled();
		}
	}
	return SCompoundWidget::OnKeyDown(Geometry,Event);
}

const FSlateBrush* SOTGMainMenu::MenuArt(const FString& File)
{
	const FString Key = TEXT("#art/") + File;
	if (const auto* Have = Photos.Find(Key)) return Have->Get();
	UTexture2D* T = otg::LoadTexture(FPaths::ProjectDir() / TEXT("MenuArt") / File, otg::ETexKind::Photo, 2048, GetTransientPackage());
	if (!T) return nullptr;
	FolderPhotos.Add(Key, TStrongObjectPtr<UTexture2D>(T));
	auto Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(T);
	Brush->ImageSize = FVector2D(T->GetSizeX(),T->GetSizeY());
	Photos.Add(Key, Brush);
	return &Brush.Get();
}

TSharedRef<SWidget> SOTGMainMenu::Navigation()
{
	auto Bar = SNew(SHorizontalBox);
	Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,44,0)
	[SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(0)
		.OnClicked_Lambda([this]() { GoToPage(EPage::Play); return FReply::Handled(); })
		[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(55).HeightOverride(53)[SNew(SImage).Image(MenuArt(TEXT("Flag.png")))]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0)
		[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("BIG SPLASH"),18,Ink,"BoldItalic")]
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("G O L F"),11,Ink,"Bold")]]]];
	auto Tab = [&](const TCHAR* Label, EPage P, bool Active) {
		if (!PageOn(P)) return;
		Bar->AddSlot().AutoWidth().Padding(4,0)
		[SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(FMargin(14,0))
			.OnClicked_Lambda([this,P]() { GoToPage(P); return FReply::Handled(); })
			[SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1).VAlign(VAlign_Center)[Text(Label,16,Active?Lime:Ink,"Bold")]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(3)[Box(SNullWidget::NullWidget,FMargin(0),Active?Lime:FLinearColor::Transparent)]]]];
	};
	Tab(TEXT("Play"),EPage::Play,Page == EPage::Play || Page == EPage::Online);
	Tab(TEXT("Practice"),EPage::Practice,Page == EPage::Practice || Page == EPage::Shots);
	Tab(TEXT("History"),EPage::History,Page == EPage::History);
	Tab(TEXT("Course builder"),EPage::Build,Page == EPage::Build || Page == EPage::Studio);
	Tab(TEXT("Players"),EPage::Players,Page == EPage::Players || Page == EPage::Clubs);
	Tab(TEXT("Settings"),EPage::Settings,Page == EPage::Settings || Page == EPage::Keys || Page == EPage::LaunchMonitor || Page == EPage::Caddie || Page == EPage::Commentary);
	Tab(TEXT("Add-ons"),EPage::AddOns,Page == EPage::AddOns || Page == EPage::Mods);
	Tab(TEXT("Help"),EPage::Guide,Page == EPage::Guide || Page == EPage::WhatsNew);
	Bar->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
	if (PageOn(EPage::LaunchMonitor))
		Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0)
			[SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(FMargin(10,8))
			.OnClicked_Lambda([this]() { GoToPage(EPage::LaunchMonitor); return FReply::Handled(); })
			[SNew(STextBlock).Font(Font(13,"Bold")).ColorAndOpacity(Mist).Text_Lambda([]() {
				UGameInstance* GI = GameInstance();
				auto* L = GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
				return FText::FromString(L && L->GetStatus().bConnected ? L->GetInfo().Called() : FString(TEXT("Launch monitor")));
			})]];
	if (Page == EPage::Play)
		Bar->AddSlot().AutoWidth().VAlign(VAlign_Center)[Ghost(TEXT("Classic menus"), [this]() { SetModern(false); },12)];
	if (Page == EPage::Guide || Page == EPage::WhatsNew)
		Bar->AddSlot().AutoWidth().VAlign(VAlign_Center)[DiscordButton(12)];
	Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12,0)
		[otg::menu::Action(TEXT("Quit"),[]() { if (UGameInstance* GI = GameInstance()) UKismetSystemLibrary::QuitGame(GI->GetWorld(),nullptr,EQuitPreference::Quit,false); },false,13)];
	return SNew(SBox).HeightOverride(70)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
		[SNew(SBox).MinDesiredWidth(1520).HeightOverride(70)[Bar]]];
}

TSharedRef<SWidget> SOTGMainMenu::ModernPlay(const FOTGCourseInfo& Info, UOTGCourseData* Course, int32 Par, double LengthM,
	const TSharedRef<SWidget>& Browser, const TSharedRef<SWidget>& StartBar)
{
	const FString Id = Info.Id;
	const FSlateBrush* Pic = CoursePicture(Info, Course);
	const bool Map = Pic == &MapBrush;
	const bool Home = PlayView == EPlayView::Home;
	const bool Library = PlayView == EPlayView::Library;
	const bool Liked = Favorites.Contains(Id);
	auto Favorite = [this, Id]() {
		if (!Favorites.Remove(Id)) Favorites.Add(Id);
		GConfig->SetArray(TEXT("OpenTeeGolf"),TEXT("FavoriteCourses"),Favorites,GGameUserSettingsIni);
		GConfig->Flush(false,GGameUserSettingsIni);
		Rebuild();
	};
	auto Toggle = [this]() {
		bCourseMap = !bCourseMap;
		otg::menu::Save(TEXT("CourseMap"),bCourseMap);
		Rebuild();
	};
	auto SetupRound = [this]() { OpenPlay(EPlayView::Setup); };
	auto Browse = [this]() { OpenPlay(EPlayView::Library); };
	auto Back = [this]() { OpenPlay(EPlayView::Home); };
	const FString Name = ShortCourseName(Info.Name);
	FString Stats = FString::Printf(TEXT("%d holes"),Course ? Course->Holes.Num() : Info.Holes);
	if (Par) Stats += FString::Printf(TEXT("     |     Par %d"),Par);
	if (LengthM > 0) Stats += TEXT("     |     ") + FText::AsNumber(FMath::RoundToInt32(otg::units::DistanceValue(LengthM))).ToString() + TEXT(" ") + otg::units::DistanceWord();
	if (!Setup.Tee.IsEmpty()) Stats += TEXT("     |     ") + Setup.Tee + TEXT(" tees");
	const FString Problem = FOTGGame::Problem(Setup.Format,Setup.Picked,Setup.Teams);
	auto Location = Caps(Info.Location.IsEmpty() ? TEXT("Selected course") : Info.Location,Home ? 13 : 11,Lime);
	Location->SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	const FString Switch = bCourseMap ? TEXT("Course view") : TEXT("Course map");
	const FString Like = Liked ? TEXT("Favorited") : TEXT("Favorite");
	auto Credit = SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Mist).Text(FText::FromString(CoverCredit)).AutoWrapText(true);
	if (!Home)
	{
		auto CardInfo = SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1)[Map ? StaticCastSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Pic)]) : Crop(Pic)]
			+ SVerticalBox::Slot().AutoHeight().Padding(20,4)[Credit]
			+ SVerticalBox::Slot().AutoHeight().Padding(20,10,20,0)[Location]
			+ SVerticalBox::Slot().AutoHeight().Padding(20,4)[Title(Name,Library?42:34,Library?70:58)]
			+ SVerticalBox::Slot().AutoHeight().Padding(20,0,20,12)[Para(Stats,14,Mist)]
			+ SVerticalBox::Slot().AutoHeight().Padding(10,0,10,12)
			[SNew(SWrapBox).UseAllottedSize(true)
				+ SWrapBox::Slot()[Ghost(Switch,Toggle,14)]
				+ SWrapBox::Slot()[Ghost(Like,Favorite,14)]
				+ SWrapBox::Slot()[Ghost(Library?TEXT("Back to play"):TEXT("Change course"), Library ? TFunction<void()>(Back) : TFunction<void()>(Browse),14)]];
		if (Library)
		{
			CardInfo->AddSlot().AutoHeight().Padding(12,0)[EditLink(&Info)];
			CardInfo->AddSlot().AutoHeight().Padding(12,0)[CourseFileRow(&Info)];
			CardInfo->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(20,12,20,20)[Action(TEXT("Set up round"),SetupRound,true)];
		}
		TSharedRef<SWidget> Summary = Card(CardInfo,FMargin(6));
		auto Split = SNew(SHorizontalBox);
		if (Library)
		{
			Split->AddSlot().FillWidth(.5f).Padding(0,0,26,0)[Browser];
			Split->AddSlot().FillWidth(.5f)[Summary];
		}
		else
		{
			Split->AddSlot().FillWidth(.32f).Padding(0,0,26,0)[Summary];
			Split->AddSlot().FillWidth(.68f)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1)[OptionsScroll.ToSharedRef()]
				+ SVerticalBox::Slot().AutoHeight().Padding(0,16,0,0)[StartBar]];
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,22)
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[Title(Library?TEXT("Course library"):TEXT("Round setup"),42,68)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Ghost(TEXT("Back to play"),Back,16)]]
			+ SVerticalBox::Slot().FillHeight(1)[Split];
	}

	ModernScene->SetContent(Scene(Pic,Map));
	auto Buttons = SNew(SHorizontalBox);
	auto Add = [&](const TSharedRef<SWidget>& Widget) { Buttons->AddSlot().AutoWidth().Padding(0,0,14,0)[Widget]; };
	Add(Action(TEXT("Set up round"),SetupRound,true));
	auto Quick = Action(TEXT("Quick play"),[this]() { Start(); });
	Quick->SetEnabled(Course && Problem.IsEmpty());
	Quick->SetToolTipText(FText::FromString(Problem.IsEmpty()? TEXT("Start with the current round settings") : Problem));
	Add(Quick);
	Add(Action(Switch,Toggle));
	Add(Action(Like,Favorite));
	if (PageOn(EPage::Online)) Add(Ghost(TEXT("Online"),[this]() { GoToPage(EPage::Online); },15));

	// Use a stable recent-first order so selecting a card never moves it to the front.
	TArray<int32> Recent;
	TArray<FDateTime> Dates;
	for (int32 I=0; I<CourseList.Num(); ++I)
	{
		Recent.Add(I);
		Dates.Add(LastPlayedOf(CourseList[I]));
	}
	Recent.StableSort([&](int32 A,int32 B) { return Dates[A] > Dates[B]; });
	if (StripSelection != Id)
	{
		const int32 SelectedIndex = Recent.IndexOfByPredicate([&](int32 I) { return CourseList[I].Id == Id; });
		CoursesPage = FMath::Max(0, SelectedIndex) / CardsPerPage;
		StripSelection = Id;
	}
	const int32 Total = Recent.Num();
	auto CourseCard = [this, Id, Pic, Recent = MoveTemp(Recent)](int32 Index) -> TSharedRef<SWidget> {
		const FOTGCourseInfo& Item = CourseList[Recent[Index]];
		const FString Key = Item.Id;
		const bool Selected = Key == Id;
		auto Tile = SNew(SVerticalBox);
		Tile->AddSlot().FillHeight(1)[Selected ? Crop(Pic) :
			StaticCastSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)[CourseThumb(Key,180,120)])];
		Tile->AddSlot().AutoHeight().Padding(12,7,12,2)[SNew(STextBlock).Font(Font(16,"Bold")).Text(FText::FromString(ShortCourseName(Item.Name))).ColorAndOpacity(Selected ? Lime : Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis)];
		Tile->AddSlot().AutoHeight().Padding(12,0,12,9)[SNew(STextBlock).Font(Font(12)).Text(FText::FromString(Item.Location)).ColorAndOpacity(Mist).OverflowPolicy(ETextOverflowPolicy::Ellipsis)];
		return SNew(SButton).ButtonStyle(&RowStyle(Selected)).ContentPadding(FMargin(5))
			.ToolTipText(FText::FromString(Item.Name)).OnClicked_Lambda([this, Key]() {
				if (Setup.CourseId != Key) { ConfirmDelete.Reset(); CourseFileNote.Reset(); Setup.CourseId=Key; Remember(); Rebuild(); }
				return FReply::Handled();
			})[Tile];
	};
	auto Hero = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Location]
		+ SVerticalBox::Slot().AutoHeight().Padding(0,7)[Title(Name,76,123)]
		+ SVerticalBox::Slot().AutoHeight()[Text(Stats,17,Ink,"Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0,32,0,0)[Buttons];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(24,0)[UnfinishedCard()]
		+ SVerticalBox::Slot().FillHeight(1).Padding(24,10)
		[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)
			[SNew(SBox).WidthOverride(990)[Hero]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(24,0,24,6)[Credit]
		+ SVerticalBox::Slot().AutoHeight().Padding(24,0)
		[CardStrip(TEXT("Your courses"), TEXT("courses"), CoursesPage, Total, Ghost(TEXT("Course library"),Browse,17), MoveTemp(CourseCard))];
}

TSharedRef<SWidget> SOTGMainMenu::PracticeHome()
{
	ModernScene->SetContent(Scene(MenuArt(TEXT("Range.png")),false));
	auto Pick = [this](FString Name) { PracticeFocus = Name; bPracticeAll = Name.IsEmpty(); PracticeScroll.Reset(); Rebuild(); };
	auto Hero = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Free practice"),13,Lime)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0,8)[Title(TEXT("Driving range"),72,114)]
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Warm up, dial in your distances and review each shot."),18)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0,32,0,0)
		[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0,0,16,0)[Action(TEXT("Start practice"),PracticeModes[0].Open,true)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0,0,16,0)[Action(TEXT("On a course"),[Pick]() { Pick(TEXT("On a course")); })]
			+ SHorizontalBox::Slot().AutoWidth()[PageOn(EPage::Shots) ? StaticCastSharedRef<SWidget>(Action(TEXT("Saved shots"),[this]() { GoToPage(EPage::Shots); })) : SNullWidget::NullWidget]];
	// Show every playable game from the same list as the full Practice page.
	// Free practice and on-course practice already have buttons above.
	TArray<int32> Games;
	if (otg::addons::On(TEXT("games")))
	{
		for (int32 I = 0; I < PracticeModes.Num(); ++I)
		{
			const FPracticeMode& Mode = PracticeModes[I];
			if (Mode.Open && Mode.Name != TEXT("Driving range") && Mode.Name != TEXT("On a course")) Games.Add(I);
		}
	}
	const int32 Total = Games.Num();
	auto GameCard = [this, Pick, Games = MoveTemp(Games)](int32 Index) -> TSharedRef<SWidget> {
		const FPracticeMode& Mode = PracticeModes[Games[Index]];
		return SNew(SButton).ButtonStyle(&RowStyle(false)).ContentPadding(6)
			.ToolTipText(FText::FromString(Mode.About))
			.OnClicked_Lambda([Pick, Name = Mode.Name]() { Pick(Name); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1)[Crop(PracticePicture(Mode.Name))]
				+ SVerticalBox::Slot().AutoHeight().Padding(12,7)
				[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)
					[Text(Mode.Name,17,Ink,"Bold")]]
			];
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1).Padding(24,12)
		[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[Hero]]
		+ SVerticalBox::Slot().AutoHeight().Padding(24,0)
		[CardStrip(TEXT("Practice games"), TEXT("games"), PracticeGamesPage, Total,
			Ghost(TEXT("All modes and practice plan"), [Pick]() { Pick(FString()); },16), MoveTemp(GameCard),
			Ghost(TEXT("Enable in Add-ons"), [this]() { AskForAddOn(TEXT("games")); },16))];
}
