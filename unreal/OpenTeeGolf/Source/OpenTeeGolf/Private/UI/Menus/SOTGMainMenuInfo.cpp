// The main menu's What's new and Settings pages (see SOTGMainMenu.h).

#include "UI/Menus/SOTGMainMenu.h"
#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "Round/OTGMiniGolf.h"
#include "UI/Builder/SOTGCourseBuilder.h"
#include "UI/Editor/SOTGCourseEditor.h"
#include "App/OTGMonitor.h"
#include "App/OTGPrefs.h"
#include "App/OTGQuality.h"
#include "App/OTGVideoMemory.h"
#include "App/OTGKeys.h"
#include "App/OTGNetSubsystem.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/Hud/SOTGSecondScreen.h"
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

// What's new: WHATS_NEW.md's versions, newest first, each a card that folds away under its heading (the
// newest and the one you have start open). A change is "- [New] **A title.** The rest": its label in a
// column down the side, its title over the rest of it, put in order by label.
namespace
{
	struct FNoteKind { const TCHAR* Name; FLinearColor Fill; const TCHAR* Count; };
	const FNoteKind NoteKinds[] = {
		{ TEXT("News"), FLinearColor(0.24f, 0.11f, 0.48f, 0.95f), TEXT("news") },
		{ TEXT("New"), FLinearColor(0.06f, 0.33f, 0.12f, 0.95f), TEXT("new") },
		{ TEXT("Improved"), FLinearColor(0.04f, 0.20f, 0.46f, 0.95f), TEXT("improved") },
		{ TEXT("Fixed"), FLinearColor(0.46f, 0.17f, 0.03f, 0.95f), TEXT("fixed") },
	};
	struct FNote { int32 Kind = INDEX_NONE; FString Title, Body; };
	FNote ReadNote(FString L)
	{
		FNote N;
		for (int32 k = 0; k < UE_ARRAY_COUNT(NoteKinds); k++)
			if (L.RemoveFromStart(FString::Printf(TEXT("[%s] "), NoteKinds[k].Name))) { N.Kind = k; break; }
		int32 End;
		if (L.StartsWith(TEXT("**")) && (End = L.Find(TEXT("**"), ESearchCase::CaseSensitive, ESearchDir::FromStart, 2)) != INDEX_NONE)
		{
			N.Title = L.Mid(2, End - 2);
			N.Title.RemoveFromEnd(TEXT("."));
			L = L.Mid(End + 2);
		}
		N.Body = L.TrimStartAndEnd();
		return N;
	}
	TSharedRef<SWidget> NoteRow(const FNote& N)
	{
		TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
		if (!N.Title.IsEmpty()) Words->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[SNew(STextBlock).Text(FText::FromString(N.Title)).Font(Font(16, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)];
		if (!N.Body.IsEmpty()) Words->AddSlot().AutoHeight()[Para(N.Body, 14, Soft)];
		TSharedRef<SWidget> Label = SNullWidget::NullWidget;
		if (N.Kind != INDEX_NONE)
			Label = SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(NoteKinds[N.Kind].Fill).Padding(FMargin(0, 3)).HAlign(HAlign_Center)[Caps(NoteKinds[N.Kind].Name, 10, Ink)];
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 1, 20, 0)[SNew(SBox).WidthOverride(100)[Label]]
			+ SHorizontalBox::Slot().FillWidth(1)[Words];
	}
}

TSharedRef<SWidget> SOTGMainMenu::WhatsNewPage()
{
	struct FVersionNotes { FString Version, Date; TArray<FNote> Notes; };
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
			else if (Versions.Num() && L.StartsWith(TEXT("- "))) Versions.Last().Notes.Add(ReadNote(L.Mid(2).TrimStartAndEnd()));
		}
	}
	const FString Mine = GetDefault<UGeneralProjectSettings>()->ProjectVersion;

	TArray<TSharedRef<SWidget>> Cards;
	if (Versions.IsEmpty())
		Cards.Add(Card(Para(TEXT("The release notes aren't with this copy of the game. Every version's are on GitHub: \"All release notes\" above."))));
	for (int32 i = 0; i < Versions.Num(); i++)
	{
		FVersionNotes& V = Versions[i];
		V.Notes.StableSort([](const FNote& A, const FNote& B) { return A.Kind < B.Kind; });
		TArray<FString> Counts;
		for (int32 k = 0; k < UE_ARRAY_COUNT(NoteKinds); k++)
		{
			int32 n = 0;
			for (const FNote& N : V.Notes) n += N.Kind == k;
			if (n && FCString::Strcmp(NoteKinds[k].Name, TEXT("News"))) Counts.Add(FString::Printf(TEXT("%d %s"), n, NoteKinds[k].Count));
		}
		TSharedRef<bool> Open = MakeShared<bool>(i == 0 || V.Version == Mine);

		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				// (+ and -: the font has no triangles)
				SNew(SBox).WidthOverride(26)[SNew(STextBlock).Font(Font(18, "Bold")).ColorAndOpacity(Accent).Text_Lambda([Open]() { return FText::FromString(*Open ? TEXT("\u2212") : TEXT("+")); })]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(TEXT("Version ") + V.Version, 18, Ink, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(V.Date, 13, Dim)];
		if (V.Version == Mine)
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[Pill(TEXT("You have this"), FLinearColor(0.20f, 0.52f, 0.26f, 0.95f))];
		Head->AddSlot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Text(FString::Join(Counts, TEXT(",  ")), 13, Dim)];

		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (int32 n = 0; n < V.Notes.Num(); n++)
		{
			// (a faint line where the label changes)
			if (n == 0 || V.Notes[n].Kind != V.Notes[n - 1].Kind) Rows->AddSlot().AutoHeight().Padding(0, n ? 4 : 0, 0, 14)[Divider()];
			Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[NoteRow(V.Notes[n])];
		}
		Cards.Add(Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(FMargin(10, 10)).HAlign(HAlign_Fill)
				.OnClicked_Lambda([Open]() { *Open = !*Open; return FReply::Handled(); })[Head]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).Padding(FMargin(10, 6, 10, 0)).Visibility_Lambda([Open]() { return *Open ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[Rows]
			], FMargin(12, 6)));
	}

	const TSharedRef<SWidget> Actions = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Button(TEXT("All release notes"), []() { OpenUrl(ReleasesUrl); }, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[DiscordButton()];
	return SetPage(SetHeader(TEXT("What's new"), FString::Printf(TEXT("You have version %s. The game updates itself: it checks when it starts."), *Mine), Actions), Cards);
}

// Settings > Game: the game's settings in six parts - Display, Sound, Playing, Camera, Screen layout,
// Updates and files - picked in a list down the side, each a card of rows (a setting's name and
// what it does on the left, its control on the right). Display ones are applied and saved at once
// (GameUserSettings.ini); the rest are otg::prefs.
TSharedRef<SWidget> SOTGMainMenu::SettingsPage()
{
	UGameUserSettings* GS = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!GS) return SetPage(SetHeader(TEXT("Settings"), TEXT("Settings aren't available here.")), {});
	auto Apply = [this, GS]() { GS->ApplySettings(false); GS->SaveSettings(); Rebuild(); };
	TArray<TPair<FString, FString>> Parts = {
		{ TEXT("Display"), TEXT("Screen, quality, speed") },
		{ TEXT("Sound"), TEXT("Volume, speakers and microphone") },
		{ TEXT("Playing"), TEXT("Units, greens, the ball, help") },
		{ TEXT("Camera"), TEXT("How it follows your shots") },
		{ TEXT("Screen layout"), TEXT("Where things show in a round") },
		{ TEXT("Updates and files"), TEXT("Updates, the courses folder") },
	};
	SettingsCat = FMath::Clamp(SettingsCat, 0, Parts.Num() - 1);
	TArray<TSharedRef<SWidget>> Cards;
	FString About;

	if (SettingsCat == 0)
	{
		About = TEXT("How the game fills your screen, and how good it looks against how fast it runs. Changes apply at once.");
		// ---- the screen
		{
			FSetCard C;
			C.Add(TEXT("Menu style"), otg::menu::ClassicLaunch() ? TEXT("Changes apply only to this session when using the Classic shortcut.")
				: TEXT("Switch instantly. Your courses, players and round settings stay the same."),
				SetDrop(Dropdown(bModern, TEXT("Classic"), TEXT("Modern"), [this](bool On) { SetModern(On); }, 14)));
			const EWindowMode::Type Mode = GS->GetFullscreenMode();
			C.Add(TEXT("Display mode"), TEXT("Borderless is quickest to switch away from; full screen can run a little faster."),
				SetDrop(Dropdown({ TEXT("borderless"), TEXT("full"), TEXT("window") },
					Mode == EWindowMode::Fullscreen ? TEXT("full") : Mode == EWindowMode::Windowed ? TEXT("window") : TEXT("borderless"),
					[](const FString& M) { return FString(M == TEXT("full") ? TEXT("Full screen") : M == TEXT("window") ? TEXT("In a window") : TEXT("Full screen (borderless)")); },
					[GS, Apply](const FString& M) { GS->SetFullscreenMode(M == TEXT("full") ? EWindowMode::Fullscreen : M == TEXT("window") ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen); Apply(); }, 14)));
			// (the monitor the course shows on: a projector, say, every time)
			TArray<FString> MonLabels;
			const TArray<FString> Mons = otg::monitor::Choices(MonLabels);
			C.Add(TEXT("Monitor"), TEXT("Where the course shows. Pick your projector and the game opens on it every time."),
				SetDrop(Dropdown(Mons, otg::monitor::Chosen(), [Mons, MonLabels](const FString& V) { const int32 i = Mons.Find(V); return MonLabels.IsValidIndex(i) ? MonLabels[i] : V; },
					[this](const FString& V) { otg::monitor::Choose(V); Rebuild(); }, 14)));
			// (the screen's own sizes, biggest first)
			TArray<FIntPoint> Sizes;
			UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
			if (const FIntPoint Own = otg::monitor::CurrentSize(); Own.X > 0) Sizes.AddUnique(Own);   // (the monitor it's on may not be the main one)
			Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y > B.X * B.Y; });
			auto Name = [](const FIntPoint& S) { return FString::Printf(TEXT("%d x %d"), S.X, S.Y); };
			TArray<FString> Res;
			for (const FIntPoint& S : Sizes) if (S.X >= 1280 && Res.Num() < 10) Res.AddUnique(Name(S));
			const FString NowRes = Name(GS->GetScreenResolution());
			Res.AddUnique(NowRes);
			C.Add(TEXT("Resolution"), TEXT("Your screen's own size is the sharpest."),
				SetDrop(Dropdown(Res, NowRes, nullptr, [GS, Apply](const FString& R) {
					FString X, Y;
					if (R.Split(TEXT(" x "), &X, &Y)) { GS->SetScreenResolution(FIntPoint(FCString::Atoi(*X), FCString::Atoi(*Y))); Apply(); }
				}, 14)));
			C.Add(TEXT("Picture brightness"), TEXT("Brighter suits a projector, or a room that isn't dark. It shows on the course, not on these pages."),
				SetDrop(Dropdown(otg::prefs::BrightnessKeys(), otg::prefs::BrightnessKey(), [](const FString& V) { return otg::prefs::BrightnessLabel(V); },
					[this](const FString& V) { otg::prefs::SetBrightness(V); Rebuild(); }, 14)));
			C.Add(TEXT("Vertical sync"), TEXT("Stops tearing in the picture; caps the frame rate at your screen's."),
				SetTick([GS]() { return GS->IsVSyncEnabled(); }, [GS, Apply](bool b) { GS->SetVSyncEnabled(b); Apply(); }));
			Cards.Add(C.Make(TEXT("Screen")));
		}
		// ---- quality and speed
		{
			FSetCard C;
			const int32 Level = otg::quality::Level(*GS);
			const bool bCartoon = otg::prefs::Cartoon();
			TArray<FString> Q = { TEXT("cartoon"), TEXT("0"), TEXT("1"), TEXT("2"), TEXT("3") };
			if (Level < 0 && !bCartoon) Q.Add(TEXT("custom"));
			const FString NowQ = bCartoon ? FString(TEXT("cartoon")) : Level < 0 ? FString(TEXT("custom")) : FString::FromInt(Level);
			C.Add(TEXT("Graphics quality"), bCartoon
					? TEXT("Simple (cartoon): flat colors, no grass blades or ground mist, still water. For slow PCs; it shows from the next course you open.")
					: Level < 0 ? TEXT("Custom: shadows, effects, foliage and view distance are at different levels. Pick one to set them all the same.")
					: TEXT("Lower it if the game runs slowly: grass, trees and shadows cost the most. Simple (cartoon) is for slow PCs."),
				SetDrop(Dropdown(Q, NowQ,
					[](const FString& V) {
						if (V == TEXT("cartoon")) return FString(TEXT("Simple (cartoon)"));
						if (V == TEXT("custom")) return FString(TEXT("Custom (mixed)"));
						const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
						return FString(Names[FMath::Clamp(FCString::Atoi(*V), 0, 3)]);
					},
					[GS, Apply](const FString& V) {
						if (V == TEXT("custom")) return;
						// (a quality level sets the render resolution to 100% too: kept as chosen)
						float N, Keep, Lo, Hi;
						GS->GetResolutionScaleInformationEx(N, Keep, Lo, Hi);
						const bool bC = V == TEXT("cartoon");
						GS->SetOverallScalabilityLevel(bC ? 0 : FCString::Atoi(*V));
						GS->SetResolutionScaleValueEx(Keep);
						otg::prefs::SetCartoon(bC);
						Apply();
					}, 14)));
			C.Add(TEXT("Pick for this PC"), TEXT("Runs a quick test of your graphics card and processor and sets the quality to suit."),
				SNew(SBox).HAlign(HAlign_Left)[Button(TEXT("Test and pick"), [GS, Apply]() {
					// (the test sets the render resolution too, 100% on a good card: lower if it says so, never
					// higher than chosen)
					float N, Keep, Found, Lo, Hi;
					GS->GetResolutionScaleInformationEx(N, Keep, Lo, Hi);
					GS->RunHardwareBenchmark();
					GS->GetResolutionScaleInformationEx(N, Found, Lo, Hi);
					GS->SetResolutionScaleValueEx(FMath::Min(Keep, Found));
					GS->ApplyHardwareBenchmarkResults();
					// (a slow graphics card - Unreal's score under 25, where an average one is 100, and Low for
					// everything: Simple (cartoon))
					const float Gpu = GS->GetLastGPUBenchmarkResult();
					otg::prefs::SetCartoon(Gpu > 0 && (Gpu < 25.f || otg::quality::Level(*GS) == 0));
					UE_LOG(LogTemp, Display, TEXT("Pick for this PC: graphics card score %.0f, CPU %.0f: %s"), Gpu, GS->GetLastCPUBenchmarkResult(), otg::prefs::Cartoon() ? TEXT("Simple (cartoon)") : TEXT("as Unreal picked"));
					Apply();
				}, 14)]);
			// render resolution: the picture drawn smaller and sharpened up to the screen (TSR) - the
			// biggest single saving, most of the cost is per pixel
			float N, Now, Lo, Hi;
			GS->GetResolutionScaleInformationEx(N, Now, Lo, Hi);
			TArray<FString> Sc = { TEXT("100"), TEXT("85"), TEXT("75"), TEXT("67") };
			const FString NowSc = FString::FromInt(FMath::RoundToInt(Now));
			Sc.AddUnique(NowSc);
			C.Add(TEXT("Render resolution"), TEXT("Below 100% the game draws fewer pixels and sharpens them up to your screen: much faster, a little softer. 75% suits most PCs."),
				SetDrop(Dropdown(Sc, NowSc, [](const FString& V) { return V == TEXT("100") ? FString(TEXT("Native (100%)")) : V + TEXT("%"); },
					[GS, Apply](const FString& V) { GS->SetResolutionScaleValueEx(FCString::Atof(*V)); Apply(); }, 14)));
			C.Add(TEXT("Video memory"), TEXT("Lower it if your graphics card runs short, or shares its memory with your launch monitor's program. Shadows, light and textures get a little softer. Changes fully apply from the next course you open."),
				SetDrop(Dropdown(otg::vram::Keys(), otg::vram::Key(), [](const FString& V) { return otg::vram::Label(V); },
					[this](const FString& V) { otg::vram::Set(V); Rebuild(); }, 14)));
			Cards.Add(C.Make(TEXT("Quality and speed")));
		}
	}
	else if (SettingsCat == 1)
	{
		// the speakers or headphones the game plays through, and the microphone the caddie listens on
		// (otg::audio; "" for either: Windows' default)
		const bool bMic = PageOn(EPage::Caddie);   // (only the caddie listens)
		About = bMic ? TEXT("What you hear on the course, where the game's sound plays, and the microphone the caddie listens on.") : TEXT("What you hear on the course, and where the game's sound plays.");
		{
			auto Slide = [](const TCHAR* Key, float (*Get)()) {
				return SNew(SBox).WidthOverride(SetControlW)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[SNew(SSlider).Value_Lambda([Get]() { return Get(); }).OnValueChanged_Lambda([Key](float X) { otg::prefs::SetVolume(Key, X); })]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
					[
						SNew(SBox).WidthOverride(48)[SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink)
							.Text_Lambda([Get]() { const int32 P = FMath::RoundToInt(Get() * 100); return FText::FromString(P ? FString::Printf(TEXT("%d%%"), P) : FString(TEXT("Off"))); })]
					]
				];
			};
			FSetCard S;
			S.Add(TEXT("Ball sounds"), TEXT("The club, the ball landing, trees, the splash and the cup. You can change this during a round too, in the round's menu under Settings."), Slide(TEXT("BallVolume"), &otg::prefs::BallVolume));
			S.Add(TEXT("Club hit"), TEXT("The sound of the club on the ball. Turn it off if you'd rather hear only your own."), SetTick([]() { return otg::prefs::ClubSound(); }, [](bool b) { otg::prefs::SetClubSound(b); }));
			S.Add(TEXT("Birds"), TEXT("Birdsong in dry weather, most of it in the morning. They go quiet in rain and at night."), Slide(TEXT("BirdVolume"), &otg::prefs::BirdVolume));
			Cards.Add(S.Make(TEXT("On the course")));
		}
		FSetCard C;
		C.Add(TEXT("Speakers"), TEXT("Windows' default follows whatever Windows is set to."), SetDrop(SpeakerPicker()));
		if (bMic) C.Add(TEXT("Microphone"), TEXT("The one the caddie listens on when you talk to it."), SetDrop(MicPicker()));
		Cards.Add(C.Make(TEXT("Sound devices")));
	}
	else if (SettingsCat == 2)
	{
		About = TEXT("How numbers read, how the course plays, and the help you get while you play.");
		// ---- how things read and play
		{
			FSetCard C;
			// the units numbers show in: distances, heights, speeds, the temperature (display only)
			C.Add(TEXT("Units"), TEXT("How distances, heights, speeds and the temperature read everywhere in the game."),
				SetDrop(Dropdown({ TEXT("Imperial"), TEXT("Metric") }, otg::units::Metric() ? TEXT("Metric") : TEXT("Imperial"),
					[](const FString& U) { return U == TEXT("Metric") ? FString(TEXT("Metric (metres, km/h, °C)")) : FString(TEXT("Imperial (yards, feet, mph, °F)")); },
					[this](const FString& U) { otg::units::SetMetric(U == TEXT("Metric")); Rebuild(); }, 14)));
			// the greens' speed: each course's own, or one for all of them (otg::prefs::GreenSpeed)
			const TArray<FString> Speeds = { TEXT("course"), TEXT("7"), TEXT("7.5"), TEXT("8"), TEXT("8.5"), TEXT("9"), TEXT("9.5"), TEXT("10"), TEXT("10.5"), TEXT("11"), TEXT("12"), TEXT("13") };
			const float GNow = otg::prefs::GreenSpeed();
			const FString GCur = GNow > 0.f ? FString::SanitizeFloat(GNow, 0) : FString(TEXT("course"));
			C.Add(TEXT("Green speed"), TEXT("How fast putts run on every course: lower is slower. \"As each course has it\" uses the course editor's Green speed (most are 10). Online games always use the course's own."),
				SetDrop(Dropdown(Speeds, Speeds.Contains(GCur) ? GCur : FString(TEXT("course")),
					[](const FString& V) {
						if (V == TEXT("course")) return FString(TEXT("As each course has it"));
						const float F = FCString::Atof(*V);
						return FString::Printf(TEXT("Stimp %s%s"), *V, F <= 8.f ? TEXT(" (slow)") : F >= 11.f ? TEXT(" (fast)") : F == 10.f ? TEXT(" (most courses' own)") : TEXT(""));
					},
					[this](const FString& V) { otg::prefs::SetGreenSpeed(V == TEXT("course") ? 0.f : FCString::Atof(*V)); Rebuild(); }, 14)));
			// the ground: as the weather left it, or always soft, normal or firm (otg::prefs::Ground)
			C.Add(TEXT("Course conditions"), TEXT("How the ground plays. \"As the weather left it\": with live weather, rain in the last couple of days leaves it soft (the ball stops sooner) and a dry week leaves it firm (more bounce and run, quicker greens); with any other weather only rain softens it. Or play it soft, normal or firm every time."),
				SetDrop(Dropdown({ TEXT("weather"), TEXT("soft"), TEXT("normal"), TEXT("firm") }, otg::prefs::Ground(),
					[](const FString& V) { return V == TEXT("soft") ? FString(TEXT("Soft")) : V == TEXT("normal") ? FString(TEXT("Normal")) : V == TEXT("firm") ? FString(TEXT("Firm")) : FString(TEXT("As the weather left it")); },
					[this](const FString& V) { otg::prefs::SetGround(V); Rebuild(); }, 14)));
			// sloped lies: the slope the ball sits on changes the shot (otg::prefs::SlopedLies)
			C.Add(TEXT("Sloped lies"), TEXT("A ball on a slope plays as if you stood on it. Uphill launches higher and downhill lower; with the ball above your feet it goes left and hooks, below them it goes right and fades (the other way round left-handed). The more loft, the more it turns. The line under your lie says what it'll do. Putts aren't changed. Off: every shot plays as from flat ground. Always on in online games."),
				SetTick([]() { return otg::prefs::SlopedLies(); }, [](bool b) { otg::prefs::SetSlopedLies(b); }));
			if (otg::addons::On(TEXT("gamepad")))
				C.Add(TEXT("Stick swing"), TEXT("How exact a swing with the gamepad's right stick has to be. Forgiving lets more go: a push a little off straight, or too slow or too quick, still flies true. Demanding shows nearly everything."),
					SetDrop(Dropdown({ TEXT("easy"), TEXT("normal"), TEXT("hard") }, otg::prefs::StickForgive(), [](const FString& V) { return otg::prefs::StickForgiveLabel(V); },
						[this](const FString& V) { otg::prefs::SetStickForgive(V); Rebuild(); }, 14)));
			// club boost: more ball speed on every shot but a putt (otg::prefs::ClubBoost) - for playing on your own
			const TArray<FString> Boosts = { TEXT("0"), TEXT("3"), TEXT("5"), TEXT("8"), TEXT("10"), TEXT("15"), TEXT("20"), TEXT("25") };
			const FString BCur = FString::FromInt(FMath::RoundToInt(otg::prefs::ClubBoost()));
			UOTGNetSubsystem* Ns = UOTGNetSubsystem::Get();
			const bool bOnline = Ns && Ns->InSession();
			C.Add(TEXT("Club boost"), bOnline
					? FString(TEXT("Can't be changed while you're in an online game: leave it first."))
					: FString(TEXT("Adds ball speed to every shot except putts, so every club goes farther. For playing on your own: in an online game everyone else must accept it, or leave. Rounds played with it are marked \"club boost on\" in History.")),
				SetDrop(SNew(SBox).IsEnabled(!bOnline)
				[
					Dropdown(Boosts, Boosts.Contains(BCur) ? BCur : FString(TEXT("0")),
						[](const FString& V) { return V == TEXT("0") ? FString(TEXT("Off")) : FString::Printf(TEXT("+%s%% ball speed"), *V); },
						[this](const FString& V) { otg::prefs::SetClubBoost(FCString::Atof(*V)); Rebuild(); }, 14)
				]));
			// playing: the scorecard after each hole, or straight on
			C.Add(TEXT("Skip the scorecard between holes"), TEXT("Go straight to the next hole after holing out. Tab shows the scorecard any time; off, it shows after each hole, counting down to the next."),
				SetTick([]() { return otg::prefs::SkipScorecard(); }, [](bool b) { otg::prefs::SetSkipScorecard(b); }));
			Cards.Add(C.Make(TEXT("The game")));
		}
		// ---- help while you play
		{
			FSetCard C;
			// the ball when the grass hides it: a ring round it, a tag over it, or nothing
			C.Add(TEXT("Ball in long grass"), TEXT("How your ball shows when it sits deep enough in the rough or long grass to be hidden."),
				SetDrop(Dropdown({ TEXT("outline"), TEXT("tag"), TEXT("none") }, otg::prefs::BallMarker(),
					[](const FString& M) { return M == TEXT("tag") ? FString(TEXT("A \"Ball\" tag over it")) : M == TEXT("none") ? FString(TEXT("Nothing (find it yourself)")) : FString(TEXT("An outline round the ball")); },
					[this](const FString& M) { otg::prefs::SetBallMarker(M); Rebuild(); }, 14)));
			// trees and bushes in the way of a shot: see-through, and how much (it changes at once)
			C.Add(TEXT("See through plants in the way"), TEXT("Trees and bushes between you and where you're aiming fade while you line up a shot. Only how they look: the ball still meets them."),
				SetTick([]() { return otg::prefs::SeeThrough(); }, [](bool b) { otg::prefs::SetSeeThrough(b); }));
			C.Add(TEXT("How see-through"), FString(),
				SNew(SBox).WidthOverride(SetControlW)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						SNew(SSlider)
						.Value_Lambda([]() { return (otg::prefs::SeeThroughAmount() - 0.1f) / 0.8f; })
						.OnValueChanged_Lambda([](float X) { otg::prefs::SetSeeThroughAmount(0.1f + 0.8f * X); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
					[
						SNew(SBox).WidthOverride(48)[SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink)
							.Text_Lambda([]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(otg::prefs::SeeThroughAmount() * 100))); })]
					]
				],
				TAttribute<bool>::CreateLambda([]() { return otg::prefs::SeeThrough(); }));
			// what shows by itself on a putt (otg::prefs::PuttSlopes; the G key has the rest), what the heatmap's over, and how strong
			C.Add(TEXT("Slopes on putts"), TEXT("What shows the slopes by itself while you line up a putt, until you hit it. Grid: lines around your putt, white where it's flat to red where it's steep. Heatmap: the ground in color, blue where it's flat, then green, yellow, orange and red. Both have dots sliding downhill. Everywhere else the slopes stay off until you press the Slope grid / heatmap key (G unless you changed it), and they are off again when you start your next round."),
				SetDrop(Dropdown({ TEXT("grid"), TEXT("heat"), TEXT("off") }, otg::prefs::PuttSlopes(), [](const FString& V) { return otg::prefs::PuttSlopesLabel(V); },
					[this](const FString& V) { otg::prefs::SetPuttSlopes(V); Rebuild(); }, 14)));
			C.Add(TEXT("Heatmap covers"), TEXT("Fairway and green: the key shows both first, then the green only, then turns it off. Green only: the green, then off. Red is 4% and steeper on the green, and 12% on the fairway, where slopes are bigger."),
				SetDrop(Dropdown({ TEXT("all"), TEXT("green") }, otg::prefs::HeatFairway() ? TEXT("all") : TEXT("green"),
					[](const FString& V) { return V == TEXT("all") ? FString(TEXT("Fairway and green")) : FString(TEXT("Green only")); },
					[this](const FString& V) { otg::prefs::SetHeatFairway(V == TEXT("all")); Rebuild(); }, 14)));
			C.Add(TEXT("Heatmap strength"), TEXT("How solid the heatmap's colors are: lower shows more of the grass. You can change it during a round too, in the round's menu under Settings."),
				SNew(SBox).WidthOverride(SetControlW)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						SNew(SSlider)
						.Value_Lambda([]() { return (otg::prefs::HeatStrength() - 0.1f) / 0.9f; })
						.OnValueChanged_Lambda([](float X) { otg::prefs::SetHeatStrength(0.1f + 0.9f * X); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
					[
						SNew(SBox).WidthOverride(48)[SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink)
							.Text_Lambda([]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(otg::prefs::HeatStrength() * 100))); })]
					]
				]);
			C.Add(TEXT("Heatmap color key"), TEXT("While the heatmap is on, the minimap shows what slope each color means, in percent, for the green and for the fairway."),
				SetTick([]() { return otg::prefs::HeatKey(); }, [](bool b) { otg::prefs::SetHeatKey(b); }));
			// putting: the aim turned for the green's break (the marker where a putt's aimed shows either way)
			C.Add(TEXT("Putt auto-aim"), TEXT("On the green, your aim starts turned off the hole for the break, so a putt at a good pace (one that would stop about a foot and a half past) rolls in. Off, it starts straight at the hole. Either way the marker and line show where you're aimed, and the arrow keys still move it."),
				SetTick([]() { return otg::prefs::PuttAutoAim(); }, [](bool b) { otg::prefs::SetPuttAutoAim(b); }));
			// the caddie: the club for each shot from the player's own distances (it changes at the next shot)
			C.Add(TEXT("Club suggestions"), TEXT("The caddie picks the club for each shot from how far you hit yours, with the lie, wind and slope counted. After five measured full swings, the map shows your landing spread in teal, orange if it overlaps sand, water or out of bounds. Five from this lie use just those shots."),
				SetTick([]() { return otg::prefs::Caddie(); }, [](bool b) { otg::prefs::SetCaddie(b); }));
			C.Add(TEXT("Shot auto-aim"), TEXT("The caddie aims each full shot for the club in your hand, from how far you hit it and which way it drifts, with the wind, lie and slope counted. The yellow ring on the map is your aim, as far out as you carry that club. The teal dot is where the ball should land. Move the aim yourself and it stays there until you change club or play the shot."),
				SetTick([]() { return otg::prefs::CaddieAim(); }, [](bool b) { otg::prefs::SetCaddieAim(b); }));
			Cards.Add(C.Make(TEXT("Help while you play"), FString(), PageOn(EPage::Caddie) ? StaticCastSharedRef<SWidget>(Ghost(TEXT("Talking to the caddie  >"), [this]() { GoToPage(EPage::Caddie); }, 13)) : SNullWidget::NullWidget));
		}
	}
	else if (SettingsCat == 3)
	{
		// the flight camera (otg::prefs::CameraChoices): the round menu's Camera tab has the same
		About = FString::Printf(TEXT("How the camera follows a full shot. In a round, %s opens these too, and you can replay your last shot to see a change."),
			otg::keys::Get(TEXT("camera")).Num() ? *otg::keys::Names(TEXT("camera")) : TEXT("the menu's Camera tab"));
		{
			FSetCard W;
			W.Add(TEXT("Ball on the screen"), TEXT("If you don't hit from the middle of the screen, this moves the picture so the ball on it lines up with your real one. The percentage is of the picture's width. To line it up by eye, open the menu's Camera tab in a round."),
				SetDrop(Dropdown(otg::prefs::BallOffsetKeys(), FString::FromInt(otg::prefs::BallOffset()), [](const FString& V) { return otg::prefs::BallOffsetLabel(FCString::Atoi(*V)); },
					[this](const FString& V) { otg::prefs::SetBallOffset(FCString::Atoi(*V)); Rebuild(); }, 14)));
			W.Add(TEXT("Ball when putting"), TEXT("If you putt from a different spot, such as a smoother mat beside your hitting mat, pick where that is. The picture moves there whenever you're on the green or have the putter out."),
				SetDrop(Dropdown(otg::prefs::PuttOffsetKeys(), otg::prefs::PuttOffsetKey(), [](const FString& V) { return otg::prefs::PuttOffsetLabel(V); },
					[this](const FString& V) { otg::prefs::SetPuttOffset(V); Rebuild(); }, 14)));
			W.Add(TEXT("Where you aim"), TEXT("For when you hit from one side. Straight ahead of the ball suits a launch monitor pointed square at the screen. Pick the middle of the screen if yours points there: your aim stays in the middle and you hit across to it."),
				SetDrop(Dropdown(otg::prefs::AimMiddleKeys(), otg::prefs::AimMiddleKey(), [](const FString& V) { return otg::prefs::AimMiddleLabel(V); },
					[this](const FString& V) { otg::prefs::SetAimMiddle(V == TEXT("middle")); Rebuild(); }, 14)));
			Cards.Add(W.Make(TEXT("Where you hit from")));
		}
		FSetCard C;
		for (const otg::prefs::FCameraChoice& Ch : otg::prefs::CameraChoices())
		{
			const FString Key = Ch.Key;
			TArray<FString> Ids;
			TMap<FString, FString> Shown;
			for (const TPair<FString, FString>& V : Ch.Values) { Ids.Add(V.Key); Shown.Add(V.Key, V.Value); }
			// (watching from where it was hit: nothing follows, so the rest don't count)
			C.Add(Ch.Label, Ch.Help, SetDrop(Dropdown(Ids, otg::prefs::CameraGet(Key), [Shown](const FString& V) { return Shown.FindRef(V); },
				[this, Key](const FString& V) { otg::prefs::CameraSet(Key, V); Rebuild(); }, 14)),
				TAttribute<bool>::CreateLambda([Key]() { return Key == TEXT("Start") || otg::prefs::CameraGet(TEXT("Start")) != TEXT("stay"); }));
		}
		C.Add(TEXT("Keep the pin in the picture"), TEXT("As the ball comes down, the camera moves to where you can see the pin too, so you can tell how close you are while it lands and rolls. Off, it only follows the ball."),
			SetTick([]() { return otg::prefs::CameraPin(); }, [](bool b) { otg::prefs::SetCameraPin(b); }));
		Cards.Add(C.Make(TEXT("The flight camera"), FString(), Button(TEXT("Put them all back"), [this]() { otg::prefs::ResetCamera(); Rebuild(); }, 13)));
	}
	else if (SettingsCat == 4)
	{
		// where each part of the round's screen shows (SOTGHud::HudParts; the shot data's own place too) -
		// the same choices as the round's shot data settings (I), there seen at once
		About = TEXT("Where each part shows while you play. Parts put in the same place stack. In a round, I (shot data) changes these too, and you see it at once.");
		FSetCard C;
		for (const SOTGHud::FHudPart& P : SOTGHud::HudParts())
		{
			const FString Id = P.Id;
			const bool bOnOff = P.bOnOff;
			const TArray<FString> Places = bOnOff ? TArray<FString>{ FString(P.Default), FString(TEXT("off")) } : SOTGHud::HudPlaces();
			C.Add(P.Label, FString(), SetDrop(Dropdown(Places, otg::prefs::HudPlace(Id, P.Default),
				[bOnOff](const FString& Pl) { return bOnOff ? FString(Pl == TEXT("off") ? TEXT("Hidden") : TEXT("Shown")) : SOTGHud::HudPlaceLabel(Pl); },
				[this, Id](const FString& Pl) { otg::prefs::SetHudPlace(Id, Pl); Rebuild(); }, 14)));
		}
		C.Add(TEXT("The yardage at the flag"), TEXT("The small box with the distance and height to the pin. To the left or right, it leaves the flag clear to aim at."),
			SetDrop(Dropdown(otg::prefs::PinTagPlaces(), otg::prefs::PinTagPlace(), [](const FString& Pl) { return otg::prefs::PinTagLabel(Pl); },
				[this](const FString& Pl) { otg::prefs::SetHudPlace(TEXT("pintag"), Pl); Rebuild(); }, 14)));
		C.Add(TEXT("The shot data (ball speed, carry...)"), FString(), SetDrop(Dropdown(SOTGHud::ShotPlaces(), SOTGHud::ShotPlace(), [](const FString& Pl) { return SOTGHud::ShotPlaceLabel(Pl); },
			[this](const FString& Pl) { SOTGHud::SetShotPlace(Pl); Rebuild(); }, 14)));
		C.Add(TEXT("The shot data's size"), TEXT("How big its numbers are. When they don't fit in one row or column, they take another. The second screen has a size of its own."),
			SetDrop(Dropdown(otg::prefs::ShotSizes(), otg::prefs::ShotSize(), [](const FString& V) { return V + TEXT("%"); },
				[this](const FString& V) { otg::prefs::SetShotSize(V); Rebuild(); }, 14)));
		Cards.Add(C.Make(TEXT("The round's screen"), FString(),
			Button(TEXT("Put them all back"), [this]() { otg::prefs::ResetHudPlaces(); SOTGHud::SetShotPlace(TEXT("bottom")); Rebuild(); }, 13)));
		// the second screen: a window on another monitor with the parts sent there, each dragged where
		// the player likes (SOTGSecondScreen) - every choice a dropdown
		if (otg::addons::On(TEXT("secondscreen")))
		{
			FSetCard S;
			S.Add(TEXT("Second screen"), TEXT("A second window, on another monitor, showing the shot data, the minimap, the launch monitor and the rest - whichever you send there below. In a round, drag each part where you like on it: it stays there next time."),
				SetDrop(Dropdown(otg::prefs::SecondScreen(), TEXT("Off"), TEXT("On"), [this](bool b) { otg::prefs::SetSecondScreen(b); SOTGSecondScreen::Sync(); Rebuild(); }, 14)));
			TArray<FString> MonLabels;
			const TArray<FString> Mons = SOTGSecondScreen::Monitors(MonLabels);
			const FString MonNow = Mons.Contains(otg::prefs::SecondMonitor()) ? otg::prefs::SecondMonitor() : FString(TEXT("auto"));
			S.Add(TEXT("Monitor"), TEXT("Which monitor it fills. If the course is on that one, it takes another. With only one monitor it opens over the game."),
				SetDrop(Dropdown(Mons, MonNow, [Mons, MonLabels](const FString& V) { const int32 i = Mons.Find(V); return MonLabels.IsValidIndex(i) ? MonLabels[i] : V; },
					[this](const FString& V) { otg::prefs::SetSecondMonitor(V); SOTGSecondScreen::Sync(); Rebuild(); }, 14)));
			const TArray<FString> Sizes = { TEXT("75"), TEXT("100"), TEXT("125"), TEXT("150"), TEXT("175"), TEXT("200"), TEXT("250") };
			const FString SizeNow = FString::FromInt(otg::prefs::SecondSize());
			S.Add(TEXT("Size of its parts"), TEXT("How big everything is drawn on the second screen."),
				SetDrop(Dropdown(Sizes, Sizes.Contains(SizeNow) ? SizeNow : FString(TEXT("125")), [](const FString& V) { return V + TEXT("%"); },
					[this](const FString& V) { otg::prefs::SetSecondSize(FCString::Atoi(*V)); Rebuild(); }, 14)));
			if (UOTGLaunchMonitorSubsystem* L = GEngine && GEngine->GameViewport && GEngine->GameViewport->GetGameInstance() ? GEngine->GameViewport->GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr)
			{
				// (the swing replay's camera: the Mevo+'s own, or a webcam - any launch monitor)
				L->RefreshSwingCameras();
				TArray<FString> CamLabels;
				const TArray<FString> CamIds = L->SwingCameras(CamLabels);
				TWeakObjectPtr<UOTGLaunchMonitorSubsystem> WL(L);
				S.Add(TEXT("Swing replay camera"), TEXT("The camera the second screen's swing replay plays back from: a webcam (with any launch monitor), or the Mevo+'s own when it's connected directly."),
					SetDrop(Dropdown(CamIds, L->GetSwingSource(), [CamIds, CamLabels](const FString& V) { const int32 k = CamIds.Find(V); return CamLabels.IsValidIndex(k) ? CamLabels[k] : V; },
						[this, WL](const FString& V) { if (UOTGLaunchMonitorSubsystem* X = WL.Get()) X->SetSwingSource(V); Rebuild(); }, 14)));
			}
			S.Add(TEXT("Its shot data tiles"), TEXT("How the shot data's numbers are laid out on the second screen."),
				SetDrop(Dropdown({ TEXT("row"), TEXT("column"), TEXT("2"), TEXT("3"), TEXT("4") }, otg::prefs::SecondTiles(),
					[](const FString& V) { return V == TEXT("row") ? FString(TEXT("In one row")) : V == TEXT("column") ? FString(TEXT("In one column")) : V + TEXT(" columns"); },
					[this](const FString& V) { otg::prefs::SetSecondTiles(V); Rebuild(); }, 14)));
			for (const SOTGHud::FScreenPart& P : SOTGHud::ScreenParts())
			{
				const FString Id = P.Id;
				S.Add(P.Label, FString(), SetDrop(Dropdown(SOTGHud::Screens(), otg::prefs::HudScreen(Id), [](const FString& Sc) { return SOTGHud::ScreenLabel(Sc); },
					[this, Id](const FString& Sc) { otg::prefs::SetHudScreen(Id, Sc); Rebuild(); }, 14)));
			}
			Cards.Add(S.Make(TEXT("The second screen"), TEXT("Where each part shows: the course screen, the second screen, both or neither. With the second screen off, everything set to either screen shows on the course screen."),
				Button(TEXT("Put its parts back in place"), [this]() { otg::prefs::ResetSecondPlaces(); otg::prefs::ResetHudScreens(); Rebuild(); }, 13)));
		}
	}
	else
	{
		About = TEXT("Keeping the game up to date, and where it finds the courses you export.");
		// updates: where things stand, and a button to look now
		{
			FSetCard C;
			C.Wide(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 20, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(Font(15, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)
						.Text_Lambda([this]() { UOTGUpdateSubsystem* U = Updater(); return FText::FromString(U ? U->StatusLine() : FString(TEXT("Updates aren't available here."))); })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[Para(FString::Printf(TEXT("You have version %s. The game checks each time it starts and downloads only the files that changed."), *GetDefault<UGeneralProjectSettings>()->ProjectVersion), 12, Dim)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Button(TEXT("Check for updates"), [this]() { bUpdateLater = false; if (UOTGUpdateSubsystem* U = Updater()) U->Check(true); }, 14)
				]);
			Cards.Add(C.Make(TEXT("Updates")));
		}
		// where the game finds exported courses (the web version writes them to the default)
		if (UOTGCourseSubsystem* Cs = Courses())
		{
			FSetCard C;
			const FString Folder = Cs->CoursesFolder();
			const bool bDefault = Folder == UOTGCourseSubsystem::DefaultCoursesFolder();
			TSharedRef<SHorizontalBox> Btns = SNew(SHorizontalBox);
			Btns->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Open it"), [Folder]() { IFileManager::Get().MakeDirectory(*Folder, true); FPlatformProcess::ExploreFolder(*Folder); }, 13)];
			if (!bDefault)
				Btns->AddSlot().AutoWidth()[Button(TEXT("Back to the usual place"), [this]() { if (UOTGCourseSubsystem* S = Courses()) { S->SetCoursesFolder(FString()); CourseList = S->ListCourses(); } Rebuild(); }, 13)];
			C.Wide(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SEditableTextBox).Style(&SearchStyle()).Text(FText::FromString(Folder)).Font(Font(14))
					.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type How) {
						if (How == ETextCommit::OnCleared) return;
						if (UOTGCourseSubsystem* S = Courses()) { S->SetCoursesFolder(T.ToString().TrimStartAndEnd()); CourseList = S->ListCourses(); }
						Rebuild();
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Btns]);
			Cards.Add(C.Make(TEXT("Courses folder"), TEXT("The web version's Export to Unreal puts courses in the usual place (Documents\\OpenTeeGolf\\Courses). Type another folder and press Enter to look there instead.")));
		}
	}

	// (and the way to the keys, a page of their own)
	const int32 KeysAt = Parts.Emplace(TEXT("Key bindings"), TEXT("The keys you play with"));
	auto Layout = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 20, 0)[SNew(SScrollBox) + SScrollBox::Slot()[SideNav(Parts, SettingsCat, [this, KeysAt](int32 i) { if (i == KeysAt) { GoToPage(EPage::Keys); return; } SettingsCat = i; Rebuild(); })]]
		+ SHorizontalBox::Slot().FillWidth(1)[SetPage(SetHeader(Parts[SettingsCat].Key, About), Cards, 1150.f)];
	if (bModern && SettingsCat == 0)
	{
		Layout->AddSlot().FillWidth(.38f).VAlign(VAlign_Top).Padding(12,0)
			[Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(210)
					[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)
						[SNew(SImage).Image(MenuArt(TEXT("Majestic_Springs_Golf_Club.jpg")))]]]
				+ SVerticalBox::Slot().AutoHeight().Padding(20,20,20,8)[Text(TEXT("Graphics quality"),18,Ink,"Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(20,0,20,20)[Para(TEXT("For a sharper picture, match your projector’s native resolution. If play feels slow, lower the render resolution under Quality and speed."),14,Dim)],
				FMargin(6))];
	}
	return Layout;
}
