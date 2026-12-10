// The main menu's What's new and Settings pages (see SOTGMainMenu.h).

#include "UI/Menus/SOTGMainMenu.h"
#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "Round/OTGMiniGolf.h"
#include "UI/Builder/SOTGCourseBuilder.h"
#include "UI/Editor/SOTGCourseEditor.h"
#include "App/OTGPrefs.h"
#include "App/OTGKeys.h"
#include "App/OTGNetSubsystem.h"
#include "UI/Hud/SOTGHud.h"
#include "Widgets/Input/SSlider.h"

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

TSharedRef<SWidget> SOTGMainMenu::WhatsNewPage()
{
	struct FVersionNotes { FString Version, Date; TArray<FString> Lines; };
	TArray<FVersionNotes> Versions;
	{
		const FString Candidates[] = {
			FPaths::RootDir() / TEXT("WHATS_NEW.md"),
			FPaths::ProjectDir() / TEXT("../release/WHATS_NEW.md"),
		};
		TArray<FString> Lines;
		for (const FString& Path : Candidates)
			if (FFileHelper::LoadFileToStringArray(Lines, *FPaths::ConvertRelativePathToFull(Path))) break;
		for (const FString& L : Lines)
		{
			if (L.StartsWith(TEXT("## ")))
			{
				FVersionNotes& V = Versions.AddDefaulted_GetRef();
				if (!L.Mid(3).Split(TEXT(" - "), &V.Version, &V.Date)) V.Version = L.Mid(3);
				V.Version.TrimStartAndEndInline();
				V.Date.TrimStartAndEndInline();
			}
			else if (Versions.Num() && L.StartsWith(TEXT("- "))) Versions.Last().Lines.Add(L.Mid(2).TrimStartAndEnd());
		}
	}
	const FString Mine = GetDefault<UGeneralProjectSettings>()->ProjectVersion;

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	if (Versions.IsEmpty())
		List->AddSlot().AutoHeight()[Card(Para(TEXT("The release notes aren't with this copy of the game. Every version's are on GitHub: \"All release notes\" above.")))];
	for (const FVersionNotes& V : Versions)
	{
		TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(TEXT("Version ") + V.Version, 18, Ink, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(V.Date, 13, Dim)];
		if (V.Version == Mine)
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[Pill(TEXT("You have this"), FLinearColor(0.20f, 0.52f, 0.26f, 0.95f))];
		C->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Head];
		for (const FString& L : V.Lines)
			C->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 10, 0)[Text(TEXT("•"), 14, Accent, "Bold")]
				+ SHorizontalBox::Slot().FillWidth(1)[Para(L)]
			];
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Card(C)];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("What's new"), 22, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Para(FString::Printf(TEXT("You have version %s. The game updates itself: it checks when it starts."), *Mine), 13, Dim)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Button(TEXT("All release notes"), []() { OpenUrl(ReleasesUrl); }, 14)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[DiscordButton()]
		]
		+ SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox) + SScrollBox::Slot()[List]];
}

// Display and graphics, applied and saved at once (GameUserSettings.ini)
TSharedRef<SWidget> SOTGMainMenu::SettingsPage()
{
	UGameUserSettings* GS = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("Settings"), 22, Ink, "Bold")];
	if (!GS) return Box(V, FMargin(20, 16), Solid);
	auto Apply = [this, GS]() { GS->ApplySettings(false); GS->SaveSettings(); Rebuild(); };
	auto Row2 = [&](const FString& Label, const TSharedRef<SWidget>& W) {
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Heading(Label)];
		V->AddSlot().AutoHeight()[W];
	};
	// how the game fills the screen
	{
		TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
		const TPair<EWindowMode::Type, FString> Modes[] = { { EWindowMode::WindowedFullscreen, TEXT("Full screen (borderless)") }, { EWindowMode::Fullscreen, TEXT("Full screen") }, { EWindowMode::Windowed, TEXT("In a window") } };
		for (const auto& M : Modes)
		{
			const EWindowMode::Type Mode = M.Key;
			W->AddSlot().Padding(0, 0, 6, 6)[Button(M.Value, [GS, Mode, Apply]() { GS->SetFullscreenMode(Mode); Apply(); }, 14, GS->GetFullscreenMode() == Mode)];
		}
		Row2(TEXT("Display"), W);
	}
	// the resolution (the screen's own sizes)
	{
		TArray<FIntPoint> Sizes;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
		Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y > B.X * B.Y; });
		TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
		const FIntPoint Now = GS->GetScreenResolution();
		int32 Shown = 0;
		for (const FIntPoint& S : Sizes)
		{
			if (S.X < 1280 || ++Shown > 8) continue;
			W->AddSlot().Padding(0, 0, 6, 6)[Button(FString::Printf(TEXT("%d x %d"), S.X, S.Y), [GS, S, Apply]() { GS->SetScreenResolution(S); Apply(); }, 13, Now == S)];
		}
		Row2(TEXT("Resolution"), W);
	}
	// graphics quality (Unreal's scalability levels: shadows, foliage, effects, view distance)
	{
		TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
		const FString Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
		const int32 Level = GS->GetOverallScalabilityLevel();
		const bool bCartoon = otg::prefs::Cartoon();
		// Simple (cartoon), for slow PCs: Low, and the course in flat colours with no grass blades
		// (otg::prefs::Cartoon) - taking effect the next time a course is built
		W->AddSlot().Padding(0, 0, 6, 6)[Button(TEXT("Simple (cartoon)"), [GS, Apply]() {
			float N, Keep, Lo, Hi;
			GS->GetResolutionScaleInformationEx(N, Keep, Lo, Hi);
			GS->SetOverallScalabilityLevel(0);
			GS->SetResolutionScaleValueEx(Keep);
			otg::prefs::SetCartoon(true);
			Apply();
		}, 14, bCartoon)];
		for (int32 i = 0; i < 4; i++)
			W->AddSlot().Padding(0, 0, 6, 6)[Button(Names[i], [GS, i, Apply]() {
				// (a quality level sets the render resolution to 100% too: kept as chosen)
				float N, Keep, Lo, Hi;
				GS->GetResolutionScaleInformationEx(N, Keep, Lo, Hi);
				GS->SetOverallScalabilityLevel(i);
				GS->SetResolutionScaleValueEx(Keep);
				otg::prefs::SetCartoon(false);
				Apply();
			}, 14, !bCartoon && Level == i)];
		// (the parts set to different levels - by Pick for this PC, or by hand: no one level, shown as such)
		if (Level < 0) W->AddSlot().Padding(0, 0, 6, 6)[Button(TEXT("Custom (mixed)"), []() {}, 14, true)];
		W->AddSlot().Padding(8, 0, 6, 6)[Button(TEXT("Pick for this PC"), [GS, Apply]() {
			GS->RunHardwareBenchmark();
			GS->ApplyHardwareBenchmarkResults();
			// (a slow graphics card - Unreal's score under 25, where an average one is 100, and Low for
			// everything: Simple (cartoon))
			const float Gpu = GS->GetLastGPUBenchmarkResult();
			otg::prefs::SetCartoon(Gpu > 0 && (Gpu < 25.f || GS->GetOverallScalabilityLevel() == 0));
			UE_LOG(LogTemp, Display, TEXT("Pick for this PC: graphics card score %.0f, CPU %.0f: %s"), Gpu, GS->GetLastCPUBenchmarkResult(), otg::prefs::Cartoon() ? TEXT("Simple (cartoon)") : TEXT("as Unreal picked"));
			Apply();
		}, 13)];
		Row2(TEXT("Graphics quality"), W);
		if (Level < 0)
			V->AddSlot().AutoHeight().Padding(0, 2)[Text(TEXT("Custom: shadows, effects, foliage and view distance are at different levels. Pick one above to set them all the same."), 12, Soft)];
		V->AddSlot().AutoHeight().Padding(0, 2)[Text(TEXT("Lower it if the game runs slowly: the grass, trees and shadows cost the most."), 12, Soft)];
		V->AddSlot().AutoHeight().Padding(0, 2)[Text(bCartoon ? TEXT("Simple (cartoon): the course in flat colours, no grass blades or ground mist, still water. For slow PCs; it shows from the next course you open.")
			: TEXT("Simple (cartoon) draws the course in flat colours with no grass blades: for slow PCs."), 12, Soft)];
	}
	// render resolution: the picture drawn smaller and sharpened up to the screen (TSR) - the
	// biggest single saving, most of the cost is per pixel
	{
		TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
		float N, Now, Lo, Hi;
		GS->GetResolutionScaleInformationEx(N, Now, Lo, Hi);
		const TPair<int32, const TCHAR*> Scales[] = { { 100, TEXT("Native (100%)") }, { 85, TEXT("85%") }, { 75, TEXT("75%") }, { 67, TEXT("67%") } };
		for (const auto& Sc : Scales)
		{
			const int32 Pct = Sc.Key;
			W->AddSlot().Padding(0, 0, 6, 6)[Button(Sc.Value, [GS, Pct, Apply]() { GS->SetResolutionScaleValueEx(float(Pct)); Apply(); }, 14, FMath::RoundToInt(Now) == Pct)];
		}
		Row2(TEXT("Render resolution"), W);
		V->AddSlot().AutoHeight().Padding(0, 2)[Text(TEXT("Below 100% the game draws fewer pixels and sharpens them up to your screen: much faster, a little softer. 75% suits most PCs."), 12, Soft)];
	}
	// updates: where things stand, and a button to look now
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Ink).AutoWrapText(true)
			.Text_Lambda([this]() { UOTGUpdateSubsystem* U = Updater(); return FText::FromString(U ? U->StatusLine() : FString(TEXT("Updates aren't available here."))); })
		];
		W->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)
		[
			Button(TEXT("Check for updates"), [this]() { bUpdateLater = false; if (UOTGUpdateSubsystem* U = Updater()) U->Check(true); }, 13)
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("The game checks each time it starts and downloads only the files that changed."), 12, Soft)];
		Row2(TEXT("Updates"), W);
	}
	// where the game finds exported courses (the web version writes them to the default)
	if (UOTGCourseSubsystem* C = Courses())
	{
		const FString Folder = C->CoursesFolder();
		const bool bDefault = Folder == UOTGCourseSubsystem::DefaultCoursesFolder();
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight()
		[
			SNew(SEditableTextBox).Text(FText::FromString(Folder)).Font(Font(13))
			.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type How) {
				if (How == ETextCommit::OnCleared) return;
				if (UOTGCourseSubsystem* S = Courses()) { S->SetCoursesFolder(T.ToString().TrimStartAndEnd()); CourseList = S->ListCourses(); }
				Rebuild();
			})
		];
		TSharedRef<SWrapBox> Btns = SNew(SWrapBox).UseAllottedSize(true);
		Btns->AddSlot().Padding(0, 6, 6, 0)[Button(TEXT("Open it"), [Folder]() { IFileManager::Get().MakeDirectory(*Folder, true); FPlatformProcess::ExploreFolder(*Folder); }, 13)];
		if (!bDefault)
			Btns->AddSlot().Padding(0, 6, 6, 0)[Button(TEXT("Back to the usual place"), [this]() { if (UOTGCourseSubsystem* S = Courses()) { S->SetCoursesFolder(FString()); CourseList = S->ListCourses(); } Rebuild(); }, 13)];
		W->AddSlot().AutoHeight()[Btns];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("The web version's Export to Unreal puts courses in the usual place (Documents\\OpenTeeGolf\\Courses)."), 12, Soft)];
		Row2(TEXT("Courses folder"), W);
	}
	// the units numbers show in: distances, heights, speeds, the temperature (display only)
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			otg::ui::Dropdown({ TEXT("Imperial"), TEXT("Metric") }, otg::units::Metric() ? TEXT("Metric") : TEXT("Imperial"),
				[](const FString& U) { return U == TEXT("Metric") ? FString(TEXT("Metric (metres, km/h, °C)")) : FString(TEXT("Imperial (yards, feet, mph, °F)")); },
				[this](const FString& U) { otg::units::SetMetric(U == TEXT("Metric")); Rebuild(); }, 14)
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("How distances, heights, speeds and the temperature read everywhere in the game. It changes at once."), 12, Soft)];
		Row2(TEXT("Units"), W);
	}
	// where each part of the round's screen shows (SOTGHud::HudParts; the shot data's own place too) -
	// the same choices as the round's shot data settings (I), there seen at once
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		auto Row = [&](const FString& Label, const TSharedRef<SWidget>& Pick) {
			W->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(300)[Text(Label, 14, Ink)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(180)[Pick]]
			];
		};
		for (const SOTGHud::FHudPart& P : SOTGHud::HudParts())
		{
			const FString Id = P.Id;
			const bool bOnOff = P.bOnOff;
			const TArray<FString> Places = bOnOff ? TArray<FString>{ FString(P.Default), FString(TEXT("off")) } : SOTGHud::HudPlaces();
			Row(P.Label, otg::ui::Dropdown(Places, otg::prefs::HudPlace(Id, P.Default),
				[bOnOff](const FString& Pl) { return bOnOff ? FString(Pl == TEXT("off") ? TEXT("Hidden") : TEXT("Shown")) : SOTGHud::HudPlaceLabel(Pl); },
				[this, Id](const FString& Pl) { otg::prefs::SetHudPlace(Id, Pl); Rebuild(); }, 14));
		}
		Row(TEXT("The shot data (ball speed, carry...)"), otg::ui::Dropdown(SOTGHud::ShotPlaces(), SOTGHud::ShotPlace(), [](const FString& Pl) { return SOTGHud::ShotPlaceLabel(Pl); },
			[this](const FString& Pl) { SOTGHud::SetShotPlace(Pl); Rebuild(); }, 14));
		W->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)[Button(TEXT("Put them all back"), [this]() { otg::prefs::ResetHudPlaces(); SOTGHud::SetShotPlace(TEXT("bottom")); Rebuild(); }, 13)];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("Where each part shows while you play. Parts put in the same place stack. In a round, I (shot data) changes them too, and you see it at once."), 12, Soft)];
		Row2(TEXT("Screen layout"), W);
	}
	// playing: the scorecard after each hole, or straight on
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight()
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([]() { return otg::prefs::SkipScorecard() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([](ECheckBoxState St) { otg::prefs::SetSkipScorecard(St == ECheckBoxState::Checked); })
			[Text(TEXT("Go straight to the next hole after holing out (skip the scorecard)"), 14, Ink)]
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("Tab shows the scorecard any time. Off: it shows after each hole, counting down to the next."), 12, Soft)];
		Row2(TEXT("Between holes"), W);
	}
	// the ball when the grass hides it: a ring round it, a tag over it, or nothing
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			otg::ui::Dropdown({ TEXT("outline"), TEXT("tag"), TEXT("none") }, otg::prefs::BallMarker(),
				[](const FString& M) { return M == TEXT("tag") ? FString(TEXT("A \"Ball\" tag over it")) : M == TEXT("none") ? FString(TEXT("Nothing (find it yourself)")) : FString(TEXT("An outline round the ball")); },
				[this](const FString& M) { otg::prefs::SetBallMarker(M); Rebuild(); }, 14)
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("When your ball sits in the rough or long grass, deep enough to be hidden."), 12, Soft)];
		Row2(TEXT("Ball in long grass"), W);
	}
	// the greens' speed: each course's own, or one for all of them (otg::prefs::GreenSpeed)
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		const TArray<FString> Speeds = { TEXT("course"), TEXT("7"), TEXT("7.5"), TEXT("8"), TEXT("8.5"), TEXT("9"), TEXT("9.5"), TEXT("10"), TEXT("10.5"), TEXT("11"), TEXT("12"), TEXT("13") };
		const float Now = otg::prefs::GreenSpeed();
		const FString Cur = Now > 0.f ? FString::SanitizeFloat(Now, 0) : FString(TEXT("course"));
		W->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			otg::ui::Dropdown(Speeds, Speeds.Contains(Cur) ? Cur : FString(TEXT("course")),
				[](const FString& V) {
					if (V == TEXT("course")) return FString(TEXT("As each course has it"));
					const float F = FCString::Atof(*V);
					return FString::Printf(TEXT("Stimp %s%s"), *V, F <= 8.f ? TEXT(" (slow)") : F >= 11.f ? TEXT(" (fast)") : F == 10.f ? TEXT(" (most courses' own)") : TEXT(""));
				},
				[this](const FString& V) { otg::prefs::SetGreenSpeed(V == TEXT("course") ? 0.f : FCString::Atof(*V)); Rebuild(); }, 14)
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("How fast putts run on every course: lower is slower. As each course has it uses the course editor's Green speed (most are 10). Online games always use the course's own."), 12, Soft)];
		Row2(TEXT("Green speed"), W);
	}
	// club boost: more ball speed on every shot but a putt (otg::prefs::ClubBoost) - for playing on your own
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		const TArray<FString> Boosts = { TEXT("0"), TEXT("3"), TEXT("5"), TEXT("8"), TEXT("10"), TEXT("15"), TEXT("20"), TEXT("25") };
		const FString Cur = FString::FromInt(FMath::RoundToInt(otg::prefs::ClubBoost()));
		UOTGNetSubsystem* N = UOTGNetSubsystem::Get();
		const bool bOnline = N && N->InSession();
		W->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			SNew(SBox).IsEnabled(!bOnline)
			[
				otg::ui::Dropdown(Boosts, Boosts.Contains(Cur) ? Cur : FString(TEXT("0")),
					[](const FString& V) { return V == TEXT("0") ? FString(TEXT("Off")) : FString::Printf(TEXT("+%s%% ball speed"), *V); },
					[this](const FString& V) { otg::prefs::SetClubBoost(FCString::Atof(*V)); Rebuild(); }, 14)
			]
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(bOnline
			? FString(TEXT("Can't be changed while you're in an online game: leave it first."))
			: FString(TEXT("Adds ball speed to every shot except putts, so every club goes farther (about the same share of distance). Meant for playing on your own: in an online game everyone else is told and must accept it, or leave. Rounds played with it are marked \"club boost on\" in History.")), 12, Soft)];
		Row2(TEXT("Club boost"), W);
	}
	// the caddie: the club for each shot from the player's own distances (it changes at the next shot)
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight()
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([]() { return otg::prefs::Caddie() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([](ECheckBoxState St) { otg::prefs::SetCaddie(St == ECheckBoxState::Checked); })
			[Text(TEXT("Suggest a club for each shot from how far I hit mine"), 14, Ink)]
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("Works out what you hit each club from the shots your rounds have kept, and how you're hitting it today, then picks the club for the shot: its lie, the wind and the slope counted. It shows what the shot plays and where to aim, and is the club picked for you until you change it. Until you've hit a club a few times it goes by a typical player's distances, scaled to yours. Off: the club whose typical carry reaches."), 12, Soft)];
		W->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4, 0, 0)[Ghost(TEXT("Talking to the caddie: set it up, or turn it off"), [this]() { GoToPage(EPage::Caddie); }, 13)];
		Row2(TEXT("Caddie"), W);
	}
	// trees and bushes in the way of a shot: see-through, and how much (it changes at once)
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight()
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([]() { return otg::prefs::SeeThrough() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([](ECheckBoxState St) { otg::prefs::SetSeeThrough(St == ECheckBoxState::Checked); })
			[Text(TEXT("See through trees and bushes in the way while lining up a shot"), 14, Ink)]
		];
		W->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox).IsEnabled_Lambda([]() { return otg::prefs::SeeThrough(); })
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110)[Text(TEXT("How see-through"), 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).MaxWidth(320).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([]() { return (otg::prefs::SeeThroughAmount() - 0.1f) / 0.8f; })
				.OnValueChanged_Lambda([](float X) { otg::prefs::SetSeeThroughAmount(0.1f + 0.8f * X); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(60)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink)
					.Text_Lambda([]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(otg::prefs::SeeThroughAmount() * 100))); })]
			]
		];
		W->AddSlot().AutoHeight().Padding(0, 4)[Text(TEXT("Trees and bushes between you and where you're aiming fade so you can see the shot. Only how they look: the ball still meets them."), 12, Soft)];
		Row2(TEXT("Plants in the way"), W);
	}
	V->AddSlot().AutoHeight().Padding(0, 8)
	[
		SNew(SCheckBox).IsChecked_Lambda([GS]() { return GS->IsVSyncEnabled() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([GS, Apply](ECheckBoxState S) { GS->SetVSyncEnabled(S == ECheckBoxState::Checked); Apply(); })
		[Text(TEXT("Vertical sync (no tearing; caps the frame rate at the screen's)"), 14, Ink)]
	];
	return SNew(SScrollBox) + SScrollBox::Slot()[Box(V, FMargin(20, 16), Solid)];
}
