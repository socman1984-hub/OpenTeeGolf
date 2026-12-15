// The main menu's Practice and Players pages (see SOTGMainMenu.h).

#include "UI/Menus/SOTGMainMenu.h"
#include "Round/OTGKnockdown.h"
#include "Widgets/SCanvas.h"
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

TSharedRef<SWidget> SOTGMainMenu::PracticePage()
{
	// a simple picture for each: a range's distance boards, a green with its cup
	auto RangeArt = []() {
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		const TCHAR* Boards[] = { TEXT("250"), TEXT("200"), TEXT("150"), TEXT("100"), TEXT("50") };
		for (const TCHAR* B : Boards)
			V->AddSlot().FillHeight(1).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.18f))]]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)[Caps(B, 9, FLinearColor(1, 1, 1, 0.55f))]
			];
		return StaticCastSharedRef<SWidget>(V);
	};
	auto PuttArt = []() {
		return StaticCastSharedRef<SWidget>(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(150).HeightOverride(110)
				[
					SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.22f, 0.55f, 0.28f, 1.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(18).HeightOverride(18)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.02f, 1.f))]
					]
				]
			]);
	};
	// (a fairway running up to a green with its flag)
	auto CourseArt = []() {
		return StaticCastSharedRef<SWidget>(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(190).HeightOverride(46)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.30f, 0.62f, 0.30f, 1.f))]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(-20, 0, 0, 0)
				[
					SNew(SBox).WidthOverride(96).HeightOverride(80).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.38f, 0.74f, 0.36f, 1.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.9f, 0.1f, 0.08f, 1.f))]
						]
					]
				]
			]);
	};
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
	// (target practice: rings round a green)
	auto TargetArt = []() {
		const FLinearColor Ring[] = { FLinearColor(0.88f, 0.88f, 0.85f, 1.f), FLinearColor(0.04f, 0.22f, 0.80f, 1.f), FLinearColor(0.85f, 0.06f, 0.04f, 1.f), FLinearColor(1.f, 0.72f, 0.04f, 1.f) };
		const float Size[] = { 140, 104, 68, 32 };
		TSharedRef<SOverlay> O = SNew(SOverlay);
		for (int32 k = 0; k < 4; k++)
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(Size[k]).HeightOverride(Size[k])[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(Ring[k]).Padding(0)]
			];
		return StaticCastSharedRef<SWidget>(O);
	};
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
	// (balloon pop, hoops, sink the boats, exactly 21: little pictures on a canvas)
	auto Dot = [](TSharedRef<SCanvas>& Cv, float X, float Y, float W, float H, const FLinearColor& C, bool bRound = true) {
		Cv->AddSlot().Position(FVector2D(X, Y)).Size(FVector2D(W, H))
		[
			SNew(SBorder).BorderImage(bRound ? PillBrush() : FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(C).Padding(0)
		];
	};
	auto Framed = [](const TSharedRef<SCanvas>& Cv) { return StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(300).HeightOverride(150)[Cv]); };
	auto BalloonArt = [&Dot, &Framed]() {
		TSharedRef<SCanvas> Cv = SNew(SCanvas);
		const FLinearColor Cs[] = { FLinearColor(0.9f, 0.15f, 0.12f), FLinearColor(0.15f, 0.4f, 0.95f), FLinearColor(0.95f, 0.75f, 0.1f), FLinearColor(0.2f, 0.75f, 0.3f), FLinearColor(0.75f, 0.25f, 0.85f) };
		const FVector2D At[] = { { 60, 40 }, { 115, 20 }, { 165, 50 }, { 210, 25 }, { 245, 60 } };
		for (int32 i = 0; i < 5; i++)
		{
			Dot(Cv, At[i].X + 10, At[i].Y + 34, 1.5f, 40, FLinearColor(1, 1, 1, 0.7f), false);
			Dot(Cv, At[i].X, At[i].Y, 22, 28, Cs[i]);
		}
		Dot(Cv, 30, 136, 240, 4, FLinearColor(0.25f, 0.5f, 0.25f), false);
		return Framed(Cv);
	};
	auto HoopArt = [&Dot, &Framed]() {
		TSharedRef<SCanvas> Cv = SNew(SCanvas);
		const FLinearColor Bg(0.36f, 0.6f, 0.6f);
		const float Hs[][3] = { { 50, 40, 56 }, { 135, 55, 40 }, { 205, 30, 64 } };
		const FLinearColor Cs[] = { FLinearColor(0.9f, 0.15f, 0.12f), FLinearColor(0.95f, 0.75f, 0.1f), FLinearColor(0.15f, 0.4f, 0.95f) };
		for (int32 i = 0; i < 3; i++)
		{
			const float X = Hs[i][0], Y = Hs[i][1], D = Hs[i][2];
			Dot(Cv, X + D / 2 - 1.5f, Y + D, 3, 136 - Y - D, FLinearColor(0.9f, 0.9f, 0.9f), false);
			Dot(Cv, X, Y, D, D, Cs[i]);
			Dot(Cv, X + 6, Y + 6, D - 12, D - 12, Bg);
		}
		Dot(Cv, 30, 136, 240, 4, FLinearColor(0.25f, 0.5f, 0.25f), false);
		return Framed(Cv);
	};
	auto BoatArt = [&Dot, &Framed]() {
		TSharedRef<SCanvas> Cv = SNew(SCanvas);
		Dot(Cv, 25, 35, 250, 95, FLinearColor(0.75f, 0.65f, 0.45f));
		Dot(Cv, 30, 40, 240, 85, FLinearColor(0.1f, 0.35f, 0.5f));
		const FVector2D At[] = { { 70, 60 }, { 150, 85 }, { 205, 55 } };
		const FLinearColor Cs[] = { FLinearColor(0.9f, 0.15f, 0.12f), FLinearColor(0.95f, 0.75f, 0.1f), FLinearColor(0.2f, 0.75f, 0.3f) };
		for (int32 i = 0; i < 3; i++)
		{
			Dot(Cv, At[i].X + 14, At[i].Y - 22, 2, 24, FLinearColor(0.9f, 0.9f, 0.9f), false);
			Dot(Cv, At[i].X + 16, At[i].Y - 20, 10, 16, FLinearColor(0.95f, 0.95f, 0.95f), false);
			Dot(Cv, At[i].X, At[i].Y, 36, 9, FLinearColor(0.95f, 0.95f, 0.95f));
			Dot(Cv, At[i].X + 6, At[i].Y - 6, 12, 7, Cs[i], false);
		}
		return Framed(Cv);
	};
	auto TwentyOneArt = [&Dot, &Framed]() {
		TSharedRef<SCanvas> Cv = SNew(SCanvas);
		const FLinearColor Rings[] = { FLinearColor(0.88f, 0.88f, 0.85f), FLinearColor(0.04f, 0.22f, 0.8f), FLinearColor(0.85f, 0.06f, 0.04f), FLinearColor(1.f, 0.72f, 0.04f) };
		for (int32 g = 0; g < 3; g++)
			for (int32 r = 0; r < 4; r++)
			{
				const float D = (g == 1 ? 76 : 50) * (1 - r * 0.22f), Cx = 60 + g * 90, Cy = g == 1 ? 70 : 85;
				Dot(Cv, Cx - D / 2, Cy - D / 2, D, D, Rings[r]);
			}
		Cv->AddSlot().Position(FVector2D(18, 6)).Size(FVector2D(60, 40))[Text(TEXT("21"), 26, FLinearColor(1, 1, 1), "Bold")];
		return Framed(Cv);
	};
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
	// (knock-down: a little castle of blocks, two knocked off)
	auto KnockArt = []() {
		TSharedRef<SCanvas> Cv = SNew(SCanvas);
		auto Block = [&Cv](float X, float Y, const FLinearColor& C) {
			Cv->AddSlot().Position(FVector2D(X, Y)).Size(FVector2D(21, 21))
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(C).Padding(0)
			];
		};
		const FLinearColor Stone(0.55f, 0.55f, 0.52f), Blue(0.15f, 0.3f, 0.8f), Red(0.75f, 0.12f, 0.08f);
		for (int32 r = 0; r < 4; r++)
			for (int32 i = 0; i < 4; i++) Block(115 + i * 22, 120 - r * 22, (r + i) % 2 ? Stone : Stone * 0.85f);
		for (int32 r = 0; r < 5; r++) { Block(91, 120 - r * 22, r == 4 ? Blue : Stone * 0.9f); Block(205, 120 - r * 22, r == 4 ? Blue : Stone * 0.9f); }
		Block(241, 120, Red);
		Block(261, 108, Blue);
		Cv->AddSlot().Position(FVector2D(65, 142)).Size(FVector2D(240, 4))[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.25f, 0.5f, 0.25f)).Padding(0)];
		return StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(300).HeightOverride(150)[Cv]);
	};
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
	// (closest to the pin: a green with its flag, and balls round it in the players' colours)
	auto ClosestArt = []() {
		TSharedRef<SOverlay> O = SNew(SOverlay);
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(190).HeightOverride(120)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.38f, 0.74f, 0.36f, 1.f))]
		];
		const FLinearColor Balls[] = { FLinearColor(0.9f, 0.2f, 0.15f, 1.f), FLinearColor(0.15f, 0.45f, 0.95f, 1.f), FLinearColor(1.f, 0.8f, 0.1f, 1.f), FLinearColor(0.95f, 0.95f, 0.95f, 1.f) };
		const FMargin At[] = { FMargin(40, 0, 0, 34), FMargin(0, 30, 56, 0), FMargin(0, 0, 30, 50), FMargin(70, 44, 0, 0) };
		for (int32 k = 0; k < 4; k++)
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(At[k])
			[
				SNew(SBox).WidthOverride(11).HeightOverride(11)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(Balls[k]).Padding(0)]
			];
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.02f, 1.f))]
		];
		return StaticCastSharedRef<SWidget>(O);
	};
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
	// (long drive: a grid down a fairway, a ball far along it)
	auto LongArt = []() {
		TSharedRef<SOverlay> O = SNew(SOverlay);
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(240).HeightOverride(90)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.30f, 0.62f, 0.30f, 1.f))]
		];
		TSharedRef<SHorizontalBox> Lines = SNew(SHorizontalBox);
		for (int32 k = 0; k < 5; k++)
			Lines->AddSlot().AutoWidth().Padding(k ? 36 : 0, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(2).HeightOverride(70)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.6f)).Padding(0)]
			];
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Lines];
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(170, 10, 0, 0))
		[
			SNew(SBox).WidthOverride(11).HeightOverride(11)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.95f, 0.95f, 0.95f, 1.f)).Padding(0)]
		];
		return StaticCastSharedRef<SWidget>(O);
	};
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
	// (golf bocce: a green with balls in two colours bunched round the cup)
	auto BocceArt = []() {
		TSharedRef<SOverlay> O = SNew(SOverlay);
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(170).HeightOverride(120)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.38f, 0.74f, 0.36f, 1.f))]
		];
		const FLinearColor A(0.9f, 0.2f, 0.15f, 1.f), B(0.15f, 0.45f, 0.95f, 1.f);
		const TPair<FMargin, FLinearColor> Balls[] = { { FMargin(30, 0, 0, 14), A }, { FMargin(0, 22, 26, 0), A }, { FMargin(0, 0, 44, 30), A },
			{ FMargin(0, 0, 18, 26), B }, { FMargin(50, 26, 0, 0), B }, { FMargin(64, 0, 0, 40), B } };
		for (const TPair<FMargin, FLinearColor>& Ball : Balls)
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(Ball.Key)
			[
				SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(Ball.Value).Padding(0)]
			];
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.02f, 1.f))]
		];
		return StaticCastSharedRef<SWidget>(O);
	};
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
		const bool bReady = bool(M.Open);
		const TFunction<void()> Open = M.Open;
		const FLinearColor Tint = i % 2 ? FLinearColor(0.10f, 0.30f, 0.30f, 1.f) : FLinearColor(0.12f, 0.32f, 0.16f, 1.f);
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
							SNew(SBorder).BorderImage(&ArtBrush).BorderBackgroundColor(Tint).Padding(FMargin(20, 14))
							[M.Name == TEXT("On a course") ? CourseArt() : M.Name == TEXT("Putt-putt") ? PuttArt() : M.Name == TEXT("Target practice") ? TargetArt() : M.Name == TEXT("Closest to the pin") ? ClosestArt() : M.Name == TEXT("Long drive") ? LongArt() : M.Name == TEXT("Golf bocce") ? BocceArt() : M.Name == TEXT("Knock-down") ? KnockArt() : M.Name == TEXT("Balloon pop") ? BalloonArt() : M.Name == TEXT("Hoops") ? HoopArt() : M.Name == TEXT("Sink the boats") ? BoatArt() : M.Name == TEXT("Exactly 21") ? TwentyOneArt() : RangeArt()]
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
							SNew(SButton).ButtonStyle(&ButtonStyle(bReady)).ContentPadding(FMargin(26, 10)).OnClicked_Lambda([Open]() { if (Open) Open(); return FReply::Handled(); })
							[Text(bReady ? TEXT("Start") : TEXT("Not ready yet"), 16, bReady ? Ink : Dim, "Bold")]
						]
					], FMargin(16, 16, 16, 20))
			]
		];
	}
	// (testing, -practicescroll=<px>: the page opened scrolled down that far, for a picture of the cards below)
	TSharedPtr<SScrollBox> Scroll;
	TSharedRef<SWidget> Out = SAssignNew(Scroll, SScrollBox) + SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Practice"), 30, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 22)[Para(TEXT("Warm up before a round, or work on one part of your game."), 15)]
			+ SVerticalBox::Slot().AutoHeight()[Cards]
		];
	if (float Down = 0; FParse::Value(FCommandLine::Get(), TEXT("practicescroll="), Down)) Scroll->SetScrollOffset(Down);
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
				.ToolTipText(FText::FromString(bOn ? TEXT("This player's colour") : TEXT("Use this colour")))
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
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Played ? FString::Printf(TEXT("%d round%s played"), Played, Played == 1 ? TEXT("") : TEXT("s")) : FString(), 12, Soft)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(ConfirmRemove == i ? TEXT("Remove (sure?)") : TEXT("Remove"), [this, i]() {
					if (ConfirmRemove != i) { ConfirmRemove = i; Rebuild(); return; }
					Draft.RemoveAt(i);
					ConfirmRemove = -1;
					Rebuild();
				}, 13)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Divider()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Choice(TEXT("Colour"), Swatches)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
			[
				Choice(TEXT("Hand"), SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Chip(TEXT("Right handed"), [this, i]() { if (Draft.IsValidIndex(i)) { Draft[i].bLeftHanded = false; Rebuild(); } }, !P.bLeftHanded)]
					+ SHorizontalBox::Slot().AutoWidth()[Chip(TEXT("Left handed"), [this, i]() { if (Draft.IsValidIndex(i)) { Draft[i].bLeftHanded = true; Rebuild(); } }, P.bLeftHanded)])
			]
			+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("Tees"), Tees)];
		Cards.Add(Card(CardBody, FMargin(24, 18)));
	}
	if (!Draft.Num()) Cards.Add(Card(Para(TEXT("No players yet. Add a player to give them a name, colour, hand and tees."), 14, Soft), FMargin(24, 18)));
	return SetPage(SetHeader(TEXT("Players"), TEXT("Everyone who plays on this computer: their name, colour, handicap, which hand they play with and their usual tees. Save to keep your changes."),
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
}
