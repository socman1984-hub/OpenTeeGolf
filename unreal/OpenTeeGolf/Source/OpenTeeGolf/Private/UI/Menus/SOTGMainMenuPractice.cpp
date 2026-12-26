// The main menu's Practice and Players pages (see SOTGMainMenu.h).

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "Round/OTGKnockdown.h"
#include "Round/OTGClubs.h"
#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "Round/OTGMiniGolf.h"
#include "UI/Builder/SOTGCourseBuilder.h"
#include "UI/Editor/SOTGCourseEditor.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "GeneralProjectSettings.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "App/OTGUpdateSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Course/OTGTextures.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Course/OTGCourseData.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Round/OTGRange.h"
#include "Round/OTGHistory.h"
#include "Round/OTGWeather.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Engine/Texture2D.h"

using namespace otg::ui;

#include "UI/Menus/SOTGMenuStyle.h"

// ------------------------------------------------------------------ Practice

// (a mode there now: the games - everything but the range itself and a course - are an add-on)
static bool ModeOn(const FString& Name)
{
	return Name == TEXT("Driving range") || Name == TEXT("On a course") || otg::addons::On(TEXT("games"));
}

// (a course's par 3s - hole numbers - read from its data the first time it's asked for)
const TArray<int32>& SOTGMainMenu::Par3sOf(const FString& Id)
{
	if (const TArray<int32>* Have = Par3s.Find(Id)) return *Have;
	TArray<int32> Out;
	if (UOTGCourseSubsystem* C = Courses())
		if (const UOTGCourseData* D = C->LoadCourse(Id))
			for (const FOTGHole& H : D->Holes) if (H.Par == 3) Out.Add(H.Number);
	return Par3s.Add(Id, MoveTemp(Out));
}

void SOTGMainMenu::SetPracticeMode(const FString& Name, TFunction<void()> Open)
{
	if (FPracticeMode* M = PracticeModes.FindByPredicate([&](const FPracticeMode& X) { return X.Name == Name; })) M->Open = MoveTemp(Open);
	else PracticeModes.Add({ Name, FString(), MoveTemp(Open) });
	if (Page == EPage::Practice && SubBar.IsValid()) Rebuild();   // (not while the menu's still being made: -menupractice)
}

const FSlateBrush* SOTGMainMenu::PracticePicture(const FString& Name)
{
	if (const TSharedPtr<FSlateBrush>* B = PracticePictures.Find(Name)) return B->Get();
	// (the texture make_game_assets.py makes from unreal/practice_cards/<name>.png: "Golf bocce" ->
	// T_PracticeCard_Golf_bocce)
	FString Safe;
	for (TCHAR C : Name) Safe.AppendChar(FChar::IsAlnum(C) ? C : TEXT('_'));
	const FString Path = FString::Printf(TEXT("/Game/OpenTeeGolf/Game/Runtime/PracticeCards/T_PracticeCard_%s.T_PracticeCard_%s"), *Safe, *Safe);
	TSharedPtr<FSlateBrush> Brush;
	if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		PracticePictureTextures.Emplace(T);
		// (drawn to the card's picture box, its corners rounded as the cards' are)
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(T);
		Brush->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
		Brush->DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush->OutlineSettings = FSlateBrushOutlineSettings(FVector4(9, 9, 9, 9), FSlateColor(FLinearColor::Transparent), 0);
		Brush->OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	}
	PracticePictures.Add(Name, Brush);
	return Brush.Get();
}

// Your practice plan (otg::history::Plan): whose, what their rounds say, and for each part of the game
// that costs strokes a button that opens the practice for it
TSharedRef<SWidget> SOTGMainMenu::PracticePlan()
{
	const TArray<otg::history::FSaved> Rounds = otg::history::List();
	// (everyone with a round kept, whoever played last first)
	TArray<FString> Keys;
	TMap<FString, FString> NameOf;
	for (const otg::history::FSaved& S : Rounds)
		if (S.Rec.IsValid()) for (const FOTGHistoryPlayer& P : S.Rec->Players) if (!NameOf.Contains(P.Key())) { Keys.Add(P.Key()); NameOf.Add(P.Key(), P.Name); }
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// (no one picked: whoever played last and has rounds enough for a plan; none has: whoever played last)
	if (!Keys.Contains(PlanPlayer))
	{
		PlanPlayer = Keys.Num() ? Keys[0] : FString();
		for (const FString& K : Keys) if (otg::history::Plan(Rounds, K).Items.Num()) { PlanPlayer = K; break; }
	}
	const otg::history::FPlan Plan = otg::history::Plan(Rounds, PlanPlayer);
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("Your practice plan"), 22, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			Keys.Num() > 1 ? StaticCastSharedRef<SWidget>(SNew(SBox).MinDesiredWidth(180)[Dropdown(Keys, PlanPlayer, [NameOf](const FString& K) { const FString* N = NameOf.Find(K); return N ? *N : K; }, [this](const FString& K) { PlanPlayer = K; Rebuild(); }, 14)])
				: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
		]
	];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Para(Plan.Note, 14)];
	for (const otg::history::FPlanItem& I : Plan.Items)
	{
		const FString Mode = I.Mode, Arg = I.Arg;
		const FPracticeMode* M = PracticeModes.FindByPredicate([&](const FPracticeMode& X) { return X.Name == Mode; });
		const TFunction<void()> Open = M ? M->Open : TFunction<void()>();
		V->AddSlot().AutoHeight().Padding(0, 16, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(I.Area, 17, I.PerRound < -0.05 ? Gold : Accent, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Para(I.Why, 14, Ink)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Para(I.Do, 14)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(20, 0, 0, 0)
			[
				SNew(SBox).IsEnabled(bool(Open))
				[
					Button(ModeOn(Mode) ? TEXT("Start: ") + Mode : FString(TEXT("Turn on range games")), [this, Open, Mode, Arg]() {
						if (!ModeOn(Mode)) { AskForAddOn(TEXT("games")); return; }
						// (target practice: the plan's target, ten shots, scored where the ball stops)
						if (Mode == TEXT("Target practice")) { TargetGame.Shots = 10; TargetGame.bWhereStops = true; TargetGame.Targets = Arg.IsEmpty() ? FString(TEXT("ladder")) : Arg; }
						if (Open) Open();
					}, 14)
				]
			]
		];
	}
	return Card(V, FMargin(22, 18, 22, 20));
}

TSharedRef<SWidget> SOTGMainMenu::PracticePage()
{
	static const FSlateRoundedBoxBrush ArtBrush(FLinearColor::White, 9.f);
	// (practice on a course: the courses to pick from - the Play page's at first)
	TSharedRef<SWidget> CoursePick = SNullWidget::NullWidget;
	{
		TArray<FString> Ids;
		TMap<FString, FString> NameOf;
		for (const FOTGCourseInfo& I : CourseList) { Ids.Add(I.Id); NameOf.Add(I.Id, I.Name.IsEmpty() ? I.Id : I.Name); }
		Ids.Sort([&NameOf](const FString& A, const FString& B) { return NameOf[A] < NameOf[B]; });
		if (PracticeCourse.IsEmpty() || !Ids.Contains(PracticeCourse)) PracticeCourse = Ids.Contains(Setup.CourseId) ? Setup.CourseId : Ids.Num() ? Ids[0] : FString();
		if (Ids.Num())
			CoursePick = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("Course"), 14, Soft)]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					Dropdown(Ids, PracticeCourse, [NameOf](const FString& Id) { const FString* N = NameOf.Find(Id); return N ? *N : Id; },
						[this](const FString& Id) { PracticeCourse = Id; Rebuild(); }, 14)
				];
	}
	// (target practice: how many shots, which targets, where it's scored)
	TSharedRef<SWidget> TargetPick = SNullWidget::NullWidget;
	{
		auto Row = [](const TCHAR* Label, const TSharedRef<SWidget>& W) {
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(Label, 14, Soft)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
		};
		TArray<FString> ShotChoices = { TEXT("5"), TEXT("10"), TEXT("15"), TEXT("20"), TEXT("25") };
		TArray<FString> Picks = { TEXT("random"), TEXT("ladder") };
		for (const otg::range::FTarget& T : otg::range::Targets()) Picks.Add(FString::FromInt(T.Yards));
		const FString Shots = FString::FromInt(TargetGame.Shots);
		ShotChoices.AddUnique(Shots);   // (one set some other way: -targetshots, the console)
		TargetPick = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Shots"), Dropdown(ShotChoices, Shots,
					[](const FString& V) { return V + TEXT(" shots"); },
					[this](const FString& V) { TargetGame.Shots = FCString::Atoi(*V); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Targets"), Dropdown(Picks, Picks.Contains(TargetGame.Targets) ? TargetGame.Targets : FString(TEXT("random")),
					[](const FString& V) {
						if (V == TEXT("random")) return FString(TEXT("A different one each shot"));
						if (V == TEXT("ladder")) return FString(TEXT("Up and down the range"));
						return FString::Printf(TEXT("Only the %s"), *otg::units::Distance(FCString::Atoi(*V) / 1.0936133));
					},
					[this](const FString& V) { TargetGame.Targets = V; Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Row(TEXT("Scored"), Dropdown(TArray<FString>{ TEXT("lands"), TEXT("stops") }, TargetGame.bWhereStops ? TEXT("stops") : TEXT("lands"),
					[](const FString& V) { return V == TEXT("stops") ? FString(TEXT("Where the ball stops")) : FString(TEXT("Where the ball lands")); },
					[this](const FString& V) { TargetGame.bWhereStops = V == TEXT("stops"); Rebuild(); }, 14))
			];
	}
	// (the shots for these four, and exactly 21's players)
	auto ShotsPick = [this](FOTGTargetGame& G, bool bPlayers) {
		auto Row = [](const TCHAR* Label, const TSharedRef<SWidget>& W) {
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(Label, 14, Soft)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
		};
		TArray<FString> Choices = { TEXT("5"), TEXT("10"), TEXT("15"), TEXT("20") };
		const FString Shots = FString::FromInt(G.Shots);
		Choices.AddUnique(Shots);
		FOTGTargetGame* Gp = &G;
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Shots"), Dropdown(Choices, Shots, [bPlayers](const FString& X) { return X + (bPlayers ? TEXT(" shots each, at most") : TEXT(" shots")); },
					[this, Gp](const FString& X) { Gp->Shots = FCString::Atoi(*X); Rebuild(); }, 14))
			];
		if (bPlayers)
		{
			TArray<FString> Names;
			for (const FString& Id : Setup.Picked)
				if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; })) Names.Add(P->Name);
			V->AddSlot().AutoHeight()[Row(TEXT("Players"), Text(Names.Num() ? FString::Join(Names, TEXT(", ")) : FString(TEXT("Just you (pick players on the Play page)")), 14, Names.Num() ? Ink : Soft))];
		}
		return StaticCastSharedRef<SWidget>(V);
	};
	// (putt-putt: which course)
	TSharedRef<SWidget> PuttPick = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(TEXT("Course"), 14, Soft)]]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			Dropdown(AOTGMiniGolf::LayoutNames(), AOTGMiniGolf::LayoutNames()[FMath::Clamp(PuttCourse, 0, AOTGMiniGolf::LayoutNames().Num() - 1)], [](const FString& X) { return X; },
				[this](const FString& X) { PuttCourse = FMath::Max(0, AOTGMiniGolf::LayoutNames().IndexOfByKey(X)); Rebuild(); }, 14)
		];
	const TSharedRef<SWidget> BalloonPick = ShotsPick(BalloonGame, false), HoopPick = ShotsPick(HoopGame, false), BoatPick = ShotsPick(BoatGame, false), TwentyOnePick = ShotsPick(TwentyOneGame, true);
	// (knock-down: shots, where, what's built)
	TSharedRef<SWidget> KnockPick = SNullWidget::NullWidget;
	{
		auto Row = [](const TCHAR* Label, const TSharedRef<SWidget>& W) {
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(Label, 14, Soft)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
		};
		TArray<FString> ShotChoices = { TEXT("5"), TEXT("10"), TEXT("15"), TEXT("20") };
		const FString Shots = FString::FromInt(KnockGame.Shots);
		ShotChoices.AddUnique(Shots);
		TArray<FString> Picks = { TEXT("random"), TEXT("ladder") };
		for (const otg::range::FTarget& T : otg::range::Targets()) Picks.Add(FString::FromInt(T.Yards));
		TArray<FString> Builds = { TEXT("random") };
		Builds.Append(AOTGKnockdown::Kinds());
		KnockPick = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Shots"), Dropdown(ShotChoices, Shots, [](const FString& V) { return V + TEXT(" shots"); },
					[this](const FString& V) { KnockGame.Shots = FCString::Atoi(*V); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Where"), Dropdown(Picks, Picks.Contains(KnockGame.Targets) ? KnockGame.Targets : FString(TEXT("random")),
					[](const FString& V) {
						if (V == TEXT("random")) return FString(TEXT("A different green each time"));
						if (V == TEXT("ladder")) return FString(TEXT("Up and down the range"));
						return FString::Printf(TEXT("Only the %s"), *otg::units::Distance(FCString::Atoi(*V) / 1.0936133));
					},
					[this](const FString& V) { KnockGame.Targets = V; Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Row(TEXT("Build"), Dropdown(Builds, Builds.Contains(KnockGame.Structure) ? KnockGame.Structure : FString(TEXT("random")),
					[](const FString& V) { return AOTGKnockdown::KindName(V); },
					[this](const FString& V) { KnockGame.Structure = V; Rebuild(); }, 14))
			];
	}
	// (closest to the pin: balls each, the pin, what counts, and who's playing)
	TSharedRef<SWidget> ClosestPick = SNullWidget::NullWidget;
	{
		auto Row = [](const TCHAR* Label, const TSharedRef<SWidget>& W) {
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(Label, 14, Soft)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
		};
		TArray<FString> BallChoices = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("5"), TEXT("10") };
		const FString Balls = FString::FromInt(ClosestGame.Shots);
		BallChoices.AddUnique(Balls);
		TArray<FString> Pins = { TEXT("random") };
		for (const otg::range::FTarget& T : otg::range::Targets()) Pins.Add(FString::FromInt(T.Yards));
		TArray<FString> Names;
		for (const FString& Id : Setup.Picked)
			if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; })) Names.Add(P->Name);
		ClosestPick = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Balls"), Dropdown(BallChoices, Balls, [](const FString& V) { return V == TEXT("1") ? FString(TEXT("1 ball each")) : V + TEXT(" balls each"); },
					[this](const FString& V) { ClosestGame.Shots = FCString::Atoi(*V); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Pin"), Dropdown(Pins, Pins.Contains(ClosestGame.Targets) ? ClosestGame.Targets : FString(TEXT("150")),
					[](const FString& V) { return V == TEXT("random") ? FString(TEXT("Any, picked at random")) : FString::Printf(TEXT("The %s"), *otg::units::Distance(FCString::Atoi(*V) / 1.0936133)); },
					[this](const FString& V) { ClosestGame.Targets = V; Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Counts"), Dropdown(TArray<FString>{ TEXT("green"), TEXT("any") }, ClosestGame.bGreenOnly ? TEXT("green") : TEXT("any"),
					[](const FString& V) { return V == TEXT("green") ? FString(TEXT("Only on the green")) : FString(TEXT("Anywhere on the range")); },
					[this](const FString& V) { ClosestGame.bGreenOnly = V == TEXT("green"); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Row(TEXT("Players"), Text(Names.Num() ? FString::Join(Names, TEXT(", ")) : FString(TEXT("Just you (pick players on the Play page)")), 14, Names.Num() ? Ink : Soft))
			];
	}
	// (long drive: balls each, the grid, how it's scored, and who's playing)
	TSharedRef<SWidget> LongPick = SNullWidget::NullWidget;
	{
		auto Row = [](const TCHAR* Label, const TSharedRef<SWidget>& W) {
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(Label, 14, Soft)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
		};
		TArray<FString> BallChoices = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("5"), TEXT("6") };
		const FString Balls = FString::FromInt(LongGame.Shots);
		BallChoices.AddUnique(Balls);
		TArray<FString> Grids = { TEXT("30"), TEXT("50"), TEXT("70"), TEXT("0") };
		const FString Grid = FString::FromInt(FMath::RoundToInt32(LongGame.GridYd));
		Grids.AddUnique(Grid);
		TArray<FString> Names;
		for (const FString& Id : Setup.Picked)
			if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; })) Names.Add(P->Name);
		LongPick = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Balls"), Dropdown(BallChoices, Balls, [](const FString& V) { return V == TEXT("1") ? FString(TEXT("1 ball each")) : V + TEXT(" balls each"); },
					[this](const FString& V) { LongGame.Shots = FCString::Atoi(*V); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Grid"), Dropdown(Grids, Grid,
					[](const FString& V) { return V == TEXT("0") ? FString(TEXT("No grid: anywhere counts")) : FString::Printf(TEXT("%s wide"), *otg::units::Distance(FCString::Atof(*V) / 1.0936133)); },
					[this](const FString& V) { LongGame.GridYd = FCString::Atof(*V); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Scored"), Dropdown(TArray<FString>{ TEXT("total"), TEXT("less") }, LongGame.bLessOffline ? TEXT("less") : TEXT("total"),
					[](const FString& V) { return V == TEXT("less") ? FString(TEXT("Distance less how far off line")) : FString(TEXT("Distance down the range")); },
					[this](const FString& V) { LongGame.bLessOffline = V == TEXT("less"); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Row(TEXT("Players"), Text(Names.Num() ? FString::Join(Names, TEXT(", ")) : FString(TEXT("Just you (pick players on the Play page)")), 14, Names.Num() ? Ink : Soft))
			];
	}
	// (golf bocce: balls each, the points to win, where, and who's playing)
	TSharedRef<SWidget> BoccePick = SNullWidget::NullWidget;
	{
		auto Row = [](const TCHAR* Label, const TSharedRef<SWidget>& W) {
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(Label, 14, Soft)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
		};
		TArray<FString> BallChoices = { TEXT("2"), TEXT("3"), TEXT("4") };
		const FString Balls = FString::FromInt(BocceGame.Shots);
		BallChoices.AddUnique(Balls);
		TArray<FString> To = { TEXT("11"), TEXT("15"), TEXT("21") };
		const FString PlayTo = FString::FromInt(BocceGame.PlayTo);
		To.AddUnique(PlayTo);
		// (where: the range, then every course by name)
		TArray<FString> Where = { TEXT("range") };
		TMap<FString, FString> NameOf;
		NameOf.Add(TEXT("range"), TEXT("The range's 150"));
		TArray<FString> Ids;
		for (const FOTGCourseInfo& I : CourseList) { Ids.Add(I.Id); NameOf.Add(I.Id, I.Name.IsEmpty() ? I.Id : I.Name); }
		Ids.Sort([&NameOf](const FString& A, const FString& B) { return NameOf[A] < NameOf[B]; });
		Where.Append(Ids);
		if (!Where.Contains(BocceWhere)) BocceWhere = TEXT("range");
		TArray<FString> Holes;
		if (BocceWhere != TEXT("range"))
			for (int32 H : Par3sOf(BocceWhere)) Holes.Add(FString::FromInt(H));
		if (Holes.Num() && !Holes.Contains(FString::FromInt(BocceHole))) BocceHole = FCString::Atoi(*Holes[0]);
		TArray<FString> Names;
		for (const FString& Id : Setup.Picked)
			if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; })) Names.Add(P->Name);
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Balls"), Dropdown(BallChoices, Balls, [](const FString& X) { return X + TEXT(" balls each"); },
					[this](const FString& X) { BocceGame.Shots = FCString::Atoi(*X); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Play to"), Dropdown(To, PlayTo, [](const FString& X) { return X + TEXT(" points"); },
					[this](const FString& X) { BocceGame.PlayTo = FCString::Atoi(*X); Rebuild(); }, 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Where"), Dropdown(Where, BocceWhere, [NameOf](const FString& X) { const FString* N = NameOf.Find(X); return N ? *N : X; },
					[this](const FString& X) { BocceWhere = X; Rebuild(); }, 14))
			];
		if (BocceWhere != TEXT("range"))
			V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Row(TEXT("Hole"), Holes.Num()
					? Dropdown(Holes, FString::FromInt(BocceHole), [](const FString& X) { return FString::Printf(TEXT("Hole %s  ·  par 3"), *X); },
						[this](const FString& X) { BocceHole = FCString::Atoi(*X); Rebuild(); }, 14)
					: StaticCastSharedRef<SWidget>(Text(TEXT("No par 3s: played on the range"), 14, Soft)))
			];
		V->AddSlot().AutoHeight()
		[
			Row(TEXT("Players"), Text(Names.Num() ? FString::Join(Names, TEXT(", ")) : FString(TEXT("Just you (pick players on the Play page)")), 14, Names.Num() ? Ink : Soft))
		];
		BoccePick = V;
	}
	TSharedRef<SWrapBox> Cards = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(20, 20));
	for (int32 i = 0; i < PracticeModes.Num(); i++)
	{
		const FPracticeMode& M = PracticeModes[i];
		if (bModern && !PracticeFocus.IsEmpty() && PracticeFocus != M.Name) continue;
		if (!ModeOn(M.Name)) continue;
		const bool bReady = bool(M.Open);
		const TFunction<void()> Open = M.Open;
		const FLinearColor Tint = i % 2 ? FLinearColor(0.10f, 0.30f, 0.30f, 1.f) : FLinearColor(0.12f, 0.32f, 0.16f, 1.f);
		const FSlateBrush* Picture = PracticePicture(M.Name);
		Cards->AddSlot()
		[
			SNew(SBox).WidthOverride(PracticeModes.Num() > 2 ? 400 : 440)
			[
				Card(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(180)
						[
							// (its picture; a plain panel if it has none)
							Picture ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Picture))
								: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(&ArtBrush).BorderBackgroundColor(Tint))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(M.Name, 22, Ink, "Bold")]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[bReady ? SNullWidget::NullWidget : Pill(TEXT("Coming soon"), FLinearColor(1.f, 0.82f, 0.35f, 0.18f), Gold)]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBox).MinDesiredHeight(60)[Para(M.About, 14)]]
					// (on a course: which one)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[M.Name == TEXT("On a course") ? CoursePick : M.Name == TEXT("Target practice") ? TargetPick : M.Name == TEXT("Closest to the pin") ? ClosestPick : M.Name == TEXT("Long drive") ? LongPick : M.Name == TEXT("Golf bocce") ? BoccePick : M.Name == TEXT("Knock-down") ? KnockPick : M.Name == TEXT("Balloon pop") ? BalloonPick : M.Name == TEXT("Hoops") ? HoopPick : M.Name == TEXT("Sink the boats") ? BoatPick : M.Name == TEXT("Exactly 21") ? TwentyOnePick : M.Name == TEXT("Putt-putt") ? PuttPick : SNullWidget::NullWidget]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0).HAlign(HAlign_Left)
					[
						SNew(SBox).IsEnabled(bReady)
						[
							SNew(SButton).ButtonStyle(bModern ? &otg::menu::Style(bReady) : &ButtonStyle(bReady)).ContentPadding(FMargin(26, 10)).OnClicked_Lambda([Open]() { if (Open) Open(); return FReply::Handled(); })
							[Text(bReady ? TEXT("Start") : TEXT("Not ready yet"), 16, bModern && bReady ? otg::menu::Forest : bReady ? Ink : Dim, "Bold")]
						]
					], FMargin(16, 16, 16, 20))
			]
		];
	}
	// (testing, -practicescroll=<px>: the page opened scrolled down that far, for a picture of the cards below)
	TSharedRef<SWidget> Out = SAssignNew(PracticeScroll, SScrollBox) + SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[bModern ? Ghost(TEXT("Back to practice"), [this]() { GoToPage(EPage::Practice); }, 16) : StaticCastSharedRef<SWidget>(Text(TEXT("Practice"), 30, Ink, "Bold"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 22)[Para(TEXT("Warm up before a round, or work on one part of your game."), 15)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)[bModern && !PracticeFocus.IsEmpty() ? SNullWidget::NullWidget : PracticePlan()]
			+ SVerticalBox::Slot().AutoHeight()[Cards]
		];
	if (float Down = 0; FParse::Value(FCommandLine::Get(), TEXT("practicescroll="), Down)) PracticeScroll->SetScrollOffset(Down);
	return Out;
}

TSharedRef<SWidget> SOTGMainMenu::PlayersPage()
{
	TArray<TSharedRef<SWidget>> Cards;
	const TArray<FLinearColor> Colours = FOTGPlayers::Colours();
	// (each player a card: name, handicap and remove on top; then each choice laid out in full - every
	// colour, both hands, every tee - the chosen one green, or ringed for a colour)
	static const FSlateRoundedBoxBrush Ring(FLinearColor::Transparent, 15.f, FLinearColor::White, 2.f);
	static const FSlateRoundedBoxBrush NoRing(FLinearColor::Transparent, 15.f, FLinearColor(1, 1, 1, 0.f), 2.f);
	auto Choice = [](const FString& Label, const TSharedRef<SWidget>& W) -> TSharedRef<SWidget> {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80)[Caps(Label)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
	};
	for (int32 i = 0; i < Draft.Num(); i++)
	{
		FOTGPlayerProfile& P = Draft[i];
		int32 Played = P.Rounds.Num();
		// the colours: a swatch each
		TSharedRef<SWrapBox> Swatches = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 4));
		for (int32 k = 0; k < Colours.Num(); k++)
		{
			const bool bOn = Colours[k].Equals(P.Colour, 0.01f);
			const FLinearColor C = Colours[k];
			Swatches->AddSlot()
			[
				SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(FMargin(0))
				.ToolTipText(FText::FromString(bOn ? TEXT("This player's color") : TEXT("Use this color")))
				.OnClicked_Lambda([this, i, C]() { if (Draft.IsValidIndex(i)) { Draft[i].Colour = C; Rebuild(); } return FReply::Handled(); })
				[
					SNew(SBorder).BorderImage(bOn ? &Ring : &NoRing).Padding(3)
					[
						SNew(SBox).WidthOverride(22).HeightOverride(22)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(C).Padding(0)]
					]
				]
			];
		}
		// the tees: the round's, or one of these
		TSharedRef<SWrapBox> Tees = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
		for (int32 k = 0; k < UE_ARRAY_COUNT(PlayerTees); k++)
		{
			const FString T = PlayerTees[k];
			Tees->AddSlot()[Chip(T.IsEmpty() ? FString(TEXT("Round's tees")) : T, [this, i, T]() { if (Draft.IsValidIndex(i)) { Draft[i].Tee = T; Rebuild(); } }, P.Tee == T, T.IsEmpty() ? FLinearColor::Transparent : TeeColour(T))];
		}
		TSharedRef<SWidget> FromRounds = SNullWidget::NullWidget;
		if (double Idx = 0; otg::history::PlayerIndex(otg::history::List(), P.Id.IsEmpty() ? TEXT("name:") + P.Name : P.Id, Idx))
		{
			Idx = FMath::RoundToDouble(Idx * 10) / 10;
			if (FMath::IsNearlyEqual(Idx, P.Handicap, 0.05)) FromRounds = Text(TEXT("as your rounds have it"), 12, Soft);
			else FromRounds = Button(FString::Printf(TEXT("Use %s%.1f from your rounds"), Idx < 0 ? TEXT("+") : TEXT(""), FMath::Abs(Idx)), [this, i, Idx]() { if (Draft.IsValidIndex(i)) { Draft[i].Handicap = Idx; Rebuild(); } }, 13);
		}
		TSharedRef<SVerticalBox> CardBody = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
				[
					SNew(SBox).WidthOverride(14).HeightOverride(14)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(P.Colour).Padding(0)]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)
				[
					SNew(SBox).WidthOverride(240)[SNew(SEditableTextBox).Style(&SearchStyle()).Text(FText::FromString(P.Name)).Font(Font(15))
						.OnTextChanged_Lambda([this, i](const FText& T) { if (Draft.IsValidIndex(i)) Draft[i].Name = T.ToString(); })]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Caps(TEXT("Handicap"))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
				[
					Number(-10, 54, 0.1, [this, i]() { return Draft.IsValidIndex(i) ? Draft[i].Handicap : 0.0; }, [this, i](double X) { if (Draft.IsValidIndex(i)) Draft[i].Handicap = FMath::RoundToDouble(X * 10) / 10; })
				]
				// (the handicap their rounds in History work out to: one click to play off it)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
[FromRounds]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Played ? FString::Printf(TEXT("%d round%s played"), Played, Played == 1 ? TEXT("") : TEXT("s")) : FString(), 12, Soft)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(ConfirmRemove == i ? TEXT("Remove (sure?)") : TEXT("Remove"), [this, i]() {
					if (ConfirmRemove != i) { ConfirmRemove = i; Rebuild(); return; }
					Draft.RemoveAt(i);
					ConfirmRemove = -1;
					Rebuild();
				}, 13)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Divider()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Choice(TEXT("Color"), Swatches)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
			[
				Choice(TEXT("Hand"), SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Chip(TEXT("Right handed"), [this, i]() { if (Draft.IsValidIndex(i)) { Draft[i].bLeftHanded = false; Rebuild(); } }, !P.bLeftHanded)]
					+ SHorizontalBox::Slot().AutoWidth()[Chip(TEXT("Left handed"), [this, i]() { if (Draft.IsValidIndex(i)) { Draft[i].bLeftHanded = true; Rebuild(); } }, P.bLeftHanded)])
			]
			+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("Tees"), Tees)];
		Cards.Add(Card(CardBody, FMargin(24, 18)));
	}
	if (!Draft.Num()) Cards.Add(Card(Para(TEXT("No players yet. Add a player to give them a name, color, hand and tees."), 14, Soft), FMargin(24, 18)));
	auto EditorPage = SetPage(SetHeader(TEXT("Players"), TEXT("Everyone who plays on this computer: their name, color, handicap, which hand they play with and their usual tees. Save to keep your changes."),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Add a player"), [this]() { Draft.Add(FOTGPlayers::NewProfile(FString::Printf(TEXT("Player %d"), Draft.Num() + 1), Draft.Num())); Rebuild(); }, 15)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Save the players"), [this]() {
			Draft.RemoveAll([](const FOTGPlayerProfile& P) { return P.Name.TrimStartAndEnd().IsEmpty(); });
			Profiles = Draft;
			FOTGPlayers::Save(Profiles);
			Setup.Picked.RemoveAll([&](const FString& Id) { return !Profiles.ContainsByPredicate([&](const FOTGPlayerProfile& P) { return P.Id == Id; }); });
			Remember();
			Page = EPage::Play;
			Rebuild();
		}, 15, true)]), Cards, 1100.f);
	if (!bModern || !PageOn(EPage::Clubs)) return EditorPage;
	TArray<FString> Ids{FString()};
	TMap<FString,FString> Names;
	Names.Add(FString(),TEXT("Everyone"));
	for (const auto& P : Profiles) { Ids.Add(P.Id); Names.Add(P.Id,P.Name); }
	if (!Ids.Contains(ClubsPlayer)) ClubsPlayer.Reset();
	auto Chart = SNew(SVerticalBox);
	for (const FString& Code : otg::clubs::Bag(ClubsPlayer))
	{
		const auto* Club = otg::clubs::Find(Code);
		if (!Club || Club->Group == otg::clubs::EGroup::Putter) continue;
		const float Fraction = FMath::Clamp(float(Club->CarryYd / 300.), .02f, 1.f);
		Chart->AddSlot().AutoHeight().Padding(0,10)
		[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(65)[Text(Code,14,Ink,"Bold")]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SBox).HeightOverride(9)
				[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(Fraction)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(otg::menu::Lime)]
					+ SHorizontalBox::Slot().FillWidth(1-Fraction)[SNullWidget::NullWidget]]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(otg::units::Distance(Club->CarryYd / 1.09361),14,otg::menu::Mist)]];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(.65f)[EditorPage]
		+ SHorizontalBox::Slot().FillWidth(.35f).Padding(16,0,0,0)
		[SNew(SScrollBox)+SScrollBox::Slot()[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("My clubs"),22,Ink,"Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0,16)[Dropdown(Ids,ClubsPlayer,[Names](const FString& Key){ return Names.FindRef(Key); },[this](const FString& Key){ ClubsPlayer=Key; Rebuild(); },15)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[Caps(TEXT("Typical carry"),11,Dim)]
			+ SVerticalBox::Slot().AutoHeight()[Chart]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0,16,0,0)[Ghost(TEXT("Edit clubs"),[this]() { GoToPage(EPage::Clubs); },15)],FMargin(25,22))]];
}
