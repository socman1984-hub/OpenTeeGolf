// See OTGGameMode.h.

#include "App/OTGGameMode.h"
#include "App/OTGMods.h"
#include "App/OTGMonitor.h"
#include "App/OTGAudioDevices.h"
#include "GameFramework/PlayerInput.h"

#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Round/OTGRound.h"
#include "World/OTGRuntimeCourse.h"
#include "Round/OTGMiniGolf.h"
#include "UI/SOTGLoading.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Text/STextBlock.h"
#include "UI/Menus/SOTGMainMenu.h"
#include "UI/Hud/SOTGSecondScreen.h"
#include "UnrealClient.h"
#include "App/OTGKeys.h"
#include "App/OTGAddOns.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Round/OTGShotRecord.h"
#include "ContentStreaming.h"
#include "Containers/Ticker.h"
#include "PipelineStateCache.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogOTGGame, Log, All);

namespace
{
	// How long the loading screen waits, after the course is built, for what the first view shows
	constexpr double MaxWaitS = 25.0;

	// Everything the first view needs loaded: the grass round the camera, the textures wanted at full
	// sharpness, the shaders still compiling (an unpackaged game) and the draw states being prepared
	bool Ready(const AOTGRuntimeCourse* Course)
	{
		if (Course && !Course->GrassSettled()) return false;
		if (IStreamingManager::Get().GetNumWantingResources() > 0) return false;
#if WITH_EDITOR
		if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0) return false;
#endif
		if (PipelineStateCache::NumActivePrecacheRequests() > 0) return false;
		return true;
	}

	TWeakPtr<SOTGMainMenu> TheMenu;
	FAutoConsoleCommand MenuStartCmd(TEXT("OTG.Menu.Start"), TEXT("Start the round set up in the menu (the Start button)"),
		FConsoleCommandDelegate::CreateLambda([]() { if (TSharedPtr<SOTGMainMenu> M = TheMenu.Pin()) M->Start(); }));
	// The words in a widget (a button's label), and the button shown with exactly these
	FString WordsIn(const TSharedRef<SWidget>& W)
	{
		if (W->GetType() == TEXT("STextBlock")) return StaticCastSharedRef<STextBlock>(W)->GetText().ToString();
		FString Out;
		W->GetChildren()->ForEachWidget([&Out](SWidget& C) { Out += WordsIn(C.AsShared()); });
		return Out;
	}
	TSharedPtr<SWidget> ButtonSaying(const TSharedRef<SWidget>& W, const FString& Label)
	{
		if (!W->GetVisibility().IsVisible()) return nullptr;
		if (W->GetType() == TEXT("SButton") && WordsIn(W) == Label) return W;
		TSharedPtr<SWidget> Found;
		W->GetChildren()->ForEachWidget([&](SWidget& C) { if (!Found) Found = ButtonSaying(C.AsShared(), Label); });
		return Found;
	}
	FAutoConsoleCommand MenuPressCmd(TEXT("OTG.Menu.Press"), TEXT("OTG.Menu.Press <label>: (testing) the menu's button with that label pressed, as Enter on it does"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) {
			TSharedPtr<SOTGMainMenu> M = TheMenu.Pin();
			const FString Label = FString::Join(A, TEXT(" "));
			const TSharedPtr<SWidget> B = M ? ButtonSaying(M.ToSharedRef(), Label) : nullptr;
			const bool bOn = B && B->IsEnabled();
			UE_LOG(LogOTGGame, Display, TEXT("Press \"%s\": %s"), *Label, !B ? TEXT("no such button") : bOn ? TEXT("pressed") : TEXT("disabled"));
			if (!bOn) return;
			const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
			B->OnKeyDown(B->GetCachedGeometry(), Enter);
			B->OnKeyUp(B->GetCachedGeometry(), Enter);
		}));
	FAutoConsoleCommand MenuResumeCmd(TEXT("OTG.Menu.Resume"), TEXT("Carry on with the unfinished round (the Play page's Resume round)"),
		FConsoleCommandDelegate::CreateLambda([]() { if (TSharedPtr<SOTGMainMenu> M = TheMenu.Pin()) M->Resume(); }));
	FAutoConsoleCommand MenuPageCmd(TEXT("OTG.Menu.Page"), TEXT("OTG.Menu.Page play|players|lm"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (TSharedPtr<SOTGMainMenu> M = TheMenu.Pin(); M && A.Num()) M->ShowPage(A[0]); }));
	FAutoConsoleCommand MenuAddOnCmd(TEXT("OTG.Menu.AddOn"), TEXT("OTG.Menu.AddOn <id> 0|1: an add-on's tick box on the Add-ons page (caddie, coach...: OTGAddOns.cpp)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (TSharedPtr<SOTGMainMenu> M = TheMenu.Pin(); M && A.Num() == 2) M->SetAddOn(A[0], A[1] == TEXT("1")); }));
	FAutoConsoleCommand ModStarterCmd(TEXT("OTG.Mods.Starter"), TEXT("OTG.Mods.Starter: a mod to start from written in the mods folder (the Mods page's Start a mod of your own)"),
		FConsoleCommandDelegate::CreateLambda([]() { UE_LOG(LogOTGGame, Display, TEXT("Starter mod: %s"), *otg::mods::MakeStarter()); }));
	FAutoConsoleCommand MenuEditCmd(TEXT("OTG.Menu.Edit"), TEXT("OTG.Menu.Edit <course id>: the course editor"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (TSharedPtr<SOTGMainMenu> M = TheMenu.Pin(); M && A.Num()) M->EditCourse(A[0]); }));
	FAutoConsoleCommand MenuWatchCmd(TEXT("OTG.Menu.WatchShot"), TEXT("OTG.Menu.WatchShot [file]: a saved shot watched on its course (no file: the newest)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) {
			TSharedPtr<SOTGMainMenu> M = TheMenu.Pin();
			if (!M) return;
			if (A.Num()) { M->WatchShot(A[0]); return; }
			const TArray<otg::shots::FSaved> L = otg::shots::List();
			if (L.Num()) M->WatchShot(L[0].Path);
		}));
	FAutoConsoleCommand ShotCmd(TEXT("OTG.Shot"), TEXT("OTG.Shot <name>: a screenshot, HUD and all, in Saved/Screenshots/<name>.png"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args) {
			const FString Name = Args.Num() ? Args[0] : TEXT("otg");
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / (Name + TEXT(".png")), true, false);
			UE_LOG(LogOTGGame, Display, TEXT("Screenshot %s"), *Name);
		}));
}

AOTGGameMode::AOTGGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = AOTGPlayerController::StaticClass();
}

void AOTGGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	// (no pawn: the round's camera is the view)
}

void AOTGGameMode::StartPlay()
{
	Super::StartPlay();
	otg::audio::ApplySpeakers();   // (the speakers chosen in Settings > Sound)
	otg::monitor::AtStart();       // (the monitor picked for the course: Settings > Display)
	SOTGSecondScreen::Sync();      // (the second screen, if it's on: Settings > Screen layout)
	UOTGCourseSubsystem* Courses = GetGameInstance() ? GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>() : nullptr;
	UOTGCourseData* Course = Courses ? Courses->Current.Get() : nullptr;
	// (a round only in the course's own level; anywhere else, the menu)
	const FString Here = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
	if (!Course || Course->Level.ToSoftObjectPath().GetLongPackageName() != Here)
	{
		ShowMenu();
		return;
	}
	// What the menu set up (or, opened from the command line, what it was last set to)
	FOTGRoundSetup Setup = Courses->bHasPendingSetup && Courses->PendingSetup.CourseId == Course->CourseId ? Courses->PendingSetup : FOTGPlayers::LoadSetup();
	Courses->bHasPendingSetup = false;
	Setup.CourseId = Course->CourseId;
	const bool bMini = Course->Generated == AOTGMiniGolf::CourseId;
	if (bMini) Setup.StartHole = 1;   // (the putt-putt: from the first, unless -hole says)
	const TCHAR* Cmd = FCommandLine::Get();
	FParse::Value(Cmd, TEXT("hole="), Setup.StartHole);
	FParse::Value(Cmd, TEXT("tee="), Setup.Tee);
	FParse::Value(Cmd, TEXT("pin="), Setup.Pin);
	if (FParse::Param(Cmd, TEXT("practice"))) Setup.bPractice = true;   // (testing: practice on the course)
	{
		FString Who;   // (testing, -players=<id>,<id>: those profiles, in that order)
		if (FParse::Value(Cmd, TEXT("players="), Who, false)) Who.ParseIntoArray(Setup.Picked, TEXT(","));
	}
	// (the mouse aims: on the minimap, or a click on the ground)
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetShowMouseCursor(true);
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	}
	// (an exported course: built here first, from its folder, a step a frame behind a loading
	// screen; then the round. The steps start once the screen has been drawn: this is the frame the
	// level opened in, and the world ticks before Slate draws, so the first step - the course's
	// pictures, many seconds - would run before the screen was ever shown, the menu frozen meanwhile)
	if (!Course->ExportDir.IsEmpty())
	{
		AOTGRuntimeCourse* Built = GetWorld()->SpawnActor<AOTGRuntimeCourse>();
		TSharedRef<SOTGLoading> Screen = SNew(SOTGLoading).Title(Course->CourseName);
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->AddViewportWidgetContent(Screen, 20);
		TWeakObjectPtr<AOTGGameMode> Self(this);
		TWeakObjectPtr<UOTGCourseData> C(Course);
		TWeakObjectPtr<AOTGRuntimeCourse> BuiltW(Built);
		TFunction<void()> Then = [Self, C, Setup, Screen, BuiltW]() {
			auto Off = [Screen]() { if (GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Screen); };
			if (!Self.IsValid() || !C.IsValid()) { Off(); return; }
			// The round set up behind the screen, its camera on the first hole's top view, standing still;
			// the screen stays until what that view shows has loaded - the grass round it, the textures,
			// the shaders - then the top view starts
			AOTGRound* Round = Self->GetWorld()->SpawnActor<AOTGRound>();
			Round->Hold();
			Round->Setup(C.Get(), Setup);
			Screen->Set(1.f, TEXT("Growing the grass and loading the scenery"));
			TWeakObjectPtr<AOTGRound> RoundW(Round);
			const double Began = FPlatformTime::Seconds();
			TSharedRef<double> SettledSince = MakeShared<double>(-1.0);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Off, RoundW, BuiltW, Began, SettledSince](float) {
				if (!RoundW.IsValid()) { Off(); return false; }
				const double Now = FPlatformTime::Seconds();
				const bool bReady = Ready(BuiltW.Get());
				if (!bReady) *SettledSince = -1.0;
				else if (*SettledSince < 0) *SettledSince = Now;
				// (settled for half a second - the last cells and textures drawn a few frames - or, whatever
				// is still loading, at most MaxWaitS: never stuck here)
				if ((*SettledSince >= 0 && Now - *SettledSince > 0.5) || Now - Began > MaxWaitS)
				{
					UE_LOG(LogOTGGame, Display, TEXT("Course shown %.1f s after it was built%s"), Now - Began, bReady ? TEXT("") : TEXT(" (still loading: waited long enough)"));
					Off();
					RoundW->Reveal();
					return false;
				}
				return true;
			}));
		};
		const double Added = FPlatformTime::Seconds();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Screen, C, BuiltW, Then, Added](float) {
			if (!BuiltW.IsValid() || !C.IsValid())
			{
				if (GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Screen);
				return false;
			}
			// (on the screen - or, should it somehow not be, after a second anyway)
			if (!Screen->IsShowing() && FPlatformTime::Seconds() - Added < 1.0) return true;
			UE_LOG(LogOTGGame, Display, TEXT("Loading screen up %.2f s after the course's level opened; building %s"), FPlatformTime::Seconds() - Added, *C->CourseName);
			BuiltW->RunStep = [Screen](const TFunction<void()>& Work) { Screen->WhileBusy([&Work]() { Work(); }); };
			BuiltW->BuildInSteps(C.Get(), [Screen](float F, const FString& What) { Screen->Set(F, What); }, Then);
			return false;
		}));
		return;
	}
	// (the putt-putt: drawn here, then the round)
	if (bMini) GetWorld()->SpawnActor<AOTGMiniGolf>()->Build(Course);
	AOTGRound* Round = GetWorld()->SpawnActor<AOTGRound>();
	Round->Setup(Course, Setup);
}

void AOTGGameMode::ShowMenu()
{
	if (!GEngine || !GEngine->GameViewport) return;
	TSharedRef<SOTGMainMenu> M = SNew(SOTGMainMenu);
	Menu = M;
	TheMenu = M;
	GEngine->GameViewport->AddViewportWidgetContent(M, 5);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetShowMouseCursor(true);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(M);
		PC->SetInputMode(Mode);
	}
	UE_LOG(LogOTGGame, Display, TEXT("Menu"));
}

void AOTGGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Menu && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
	Menu.Reset();
	Super::EndPlay(Reason);
}

// ------------------------------------------------------------------ the keys

AOTGPlayerController::AOTGPlayerController()
{
	bShowMouseCursor = false;
}

AOTGRound* AOTGPlayerController::Round()
{
	if (!Cached.IsValid())
		for (TActorIterator<AOTGRound> It(GetWorld()); It; ++It) { Cached = *It; break; }
	return Cached.Get();
}

void AOTGPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// (the engine's debug keys, on in development builds: ; swapped this controller for its debug camera
	// - none of the game's keys work there, and its F freezes the rendering, so the picture stops
	// updating - and F1 to F5 turned the view into wireframe or unlit. Gone: F9's screenshot stays)
	if (PlayerInput)
		PlayerInput->DebugExecBindings.RemoveAll([](const FKeyBind& B) {
			return B.Key == EKeys::Semicolon || B.Key == EKeys::F1 || B.Key == EKeys::F2 || B.Key == EKeys::F3 || B.Key == EKeys::F4 || B.Key == EKeys::F5;
		});
	// (the player's keys for each: the Keys page, OTGKeys.h. In the free view W A S D, Q / E and Space
	// fly the camera: the round's keys wait, but for the few that work there too)
	auto Bind = [this](const FKey& Key, TFunction<void(AOTGRound*)> Fn, bool bInFreeView = false) {
		FInputKeyBinding B(FInputChord(Key), IE_Pressed);
		B.KeyDelegate.GetDelegateForManualSet().BindLambda([this, Fn, bInFreeView]() { if (AOTGRound* R = Round(); R && !R->IsHeld() && (bInFreeView || !R->IsFreeView())) Fn(R); });
		InputComponent->KeyBindings.Add(B);
	};
	auto Action = [&](const TCHAR* Id, TFunction<void(AOTGRound*)> Fn) {
		const otg::keys::FAction* A = otg::keys::Find(Id);
		for (const FKey& K : otg::keys::Get(Id)) Bind(K, Fn, A && A->bInFreeView);
		// (its gamepad button, unless it's one of its keys already)
		if (const FKey P = otg::keys::Pad(Id); P.IsValid() && !otg::keys::Get(Id).Contains(P)) Bind(P, Fn, A && A->bInFreeView);
	};
	bPad = otg::addons::On(TEXT("gamepad"));
	if (!bPad) otg::keys::SetPadInUse(false);
	auto Held = [](const TCHAR* Id) {
		TArray<FKey> K = otg::keys::Get(Id);
		if (const FKey P = otg::keys::Pad(Id); P.IsValid()) K.AddUnique(P);
		return K;
	};
	Action(TEXT("club_up"), [](AOTGRound* R) { R->ChangeClub(1); });
	Action(TEXT("club_down"), [](AOTGRound* R) { R->ChangeClub(-1); });
	Action(TEXT("test_shot"), [](AOTGRound* R) { R->TestShot(); });
	Action(TEXT("swing"), [](AOTGRound* R) { R->SwingKey(); });
	Action(TEXT("continue"), [](AOTGRound* R) { R->Continue(); });
	Action(TEXT("scorecard"), [](AOTGRound* R) { R->ToggleScorecard(); });
	Action(TEXT("mulligan"), [](AOTGRound* R) { R->Mulligan(); });
	Action(TEXT("replay"), [](AOTGRound* R) { R->ReplayLast(); });
	Action(TEXT("save_shot"), [](AOTGRound* R) { R->SaveLastShot(); });
	Action(TEXT("replays"), [](AOTGRound* R) { R->ToggleReplays(); });
	Action(TEXT("unplayable"), [](AOTGRound* R) { R->DropUnplayable(); });
	Action(TEXT("flyover"), [](AOTGRound* R) { R->FlyoverKey(); });
	Action(TEXT("menu"), [](AOTGRound* R) { if (R->IsFreeView()) R->ToggleFreeView(); else R->TogglePause(); });
	Action(TEXT("shot_panel"), [](AOTGRound* R) { R->ToggleShotPanel(); });
	Action(TEXT("free_view"), [](AOTGRound* R) { R->ToggleFreeView(); });
	Action(TEXT("camera"), [](AOTGRound* R) { R->CameraKey(); });
	Action(TEXT("slope_grid"), [](AOTGRound* R) { R->ToggleSlopeGrid(); });
	Action(TEXT("perf"), [](AOTGRound* R) { R->TogglePerf(); });
	Action(TEXT("shot_data"), [](AOTGRound* R) { R->ToggleShotSettings(); });
	Action(TEXT("weather"), [](AOTGRound* R) { R->ToggleWeatherPanel(); });
	Action(TEXT("designer"), [](AOTGRound* R) { R->ToggleGrassDesigner(); });
	// (Esc always leaves the free view and opens the menu, whatever the menu's key is: never stuck)
	if (!otg::keys::Get(TEXT("menu")).Contains(EKeys::Escape))
		Bind(EKeys::Escape, [](AOTGRound* R) { if (R->IsFreeView()) R->ToggleFreeView(); else R->TogglePause(); }, true);
	HeldAimLeft = Held(TEXT("aim_left"));
	HeldAimRight = Held(TEXT("aim_right"));
	HeldFast = Held(TEXT("aim_fast"));
	HeldTalk = Held(TEXT("caddie_talk"));
	// a click on the ground aims there - or, with the course designer open on its trees, picks or
	// adds a tree or rock there (in the free view too)
	Bind(EKeys::LeftMouseButton, [this](AOTGRound* R) {
		// (along the line under the cursor to where it meets the course's ground: the course's own
		// heights, so it needs no collision on the ground)
		FVector Origin, Dir;
		if (!DeprojectMousePositionToWorld(Origin, Dir)) return;
		if (R->PracticeClick(Origin, Dir)) return;   // (practice: where the ball goes)
		if (R->DesignClick(Origin, Dir)) return;
		if (!R->IsFreeView()) R->AimAlongRay(Origin, Dir);
	}, true);
	// the course designer's Ground tab: the mouse wheel sizes the brush (Ctrl: its strength), Ctrl+Z
	// undoes a stroke and Ctrl+Y does it again (in the free view too)
	auto Wheel = [this](const FKey& Key, int32 Dir) {
		FInputKeyBinding B(FInputChord(Key), IE_Pressed);
		B.KeyDelegate.GetDelegateForManualSet().BindLambda([this, Dir]() {
			if (AOTGRound* R = Round(); R && !R->IsHeld()) R->DesignWheel(Dir, IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl));
		});
		InputComponent->KeyBindings.Add(B);
	};
	Wheel(EKeys::MouseScrollUp, 1);
	Wheel(EKeys::MouseScrollDown, -1);
	auto Undo = [this](const FKey& Key, bool bRedo) {
		FInputKeyBinding B(FInputChord(Key, false, true, false, false), IE_Pressed);
		B.KeyDelegate.GetDelegateForManualSet().BindLambda([this, bRedo]() { if (AOTGRound* R = Round(); R && !R->IsHeld()) R->DesignUndo(bRedo); });
		InputComponent->KeyBindings.Add(B);
	};
	Undo(EKeys::Z, false);
	Undo(EKeys::Y, true);
}

double AOTGPlayerController::PadAxis(const FKey& Key) const
{
	if (!bPad || !PlayerInput) return 0.0;
	const double V = FMath::Clamp(double(PlayerInput->GetRawKeyValue(Key)), -1.0, 1.0);
	return Key == EKeys::Gamepad_RightY ? -V : V;   // (the engine turns this one upside down: FSceneViewport::OnAnalogValueChanged)
}

// (testing, -sticktest: swings made with a made-up gamepad, sent the way Windows sends a real one's, each
// logged by the round; then its buttons. Pictures in Saved/Screenshots/stick_*, and the game closed)
void AOTGPlayerController::StickTest(float Dt)
{
	AOTGRound* R = Round();
	if (!R || R->RoundSeconds() < 6) return;
	FSlateApplication& App = FSlateApplication::Get();
	const FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
	auto Shot = [this](const TCHAR* Name) { if (GEngine) GEngine->Exec(GetWorld(), *FString::Printf(TEXT("OTG.Shot stick_%s"), Name)); };
	auto Move = [&](double X, double Y) {
		App.OnControllerAnalog(FGamepadKeyNames::RightAnalogX, User, Device, float(X));
		App.OnControllerAnalog(FGamepadKeyNames::RightAnalogY, User, Device, float(Y));
	};
	auto Press = [&](const FGamepadKeyNames::Type& K) { App.OnControllerButtonPressed(K, User, Device, false); App.OnControllerButtonReleased(K, User, Device, false); };
	// (how far back, seconds held there, seconds from the top to the middle, and sideways at the end; Through 0: let go)
	struct FTry { const TCHAR* Name; double Back, Hold, Down, Side; bool bThrough; };
	static const FTry Tries[] = {
		{ TEXT("full"), 1, 1.15, 0.11, 0, true }, { TEXT("half"), 0.55, 1.2, 0.07, 0, true }, { TEXT("right"), 1, 1.0, 0.11, 0.5, true },
		{ TEXT("left"), 1, 1.0, 0.11, -0.5, true }, { TEXT("slow"), 1, 1.0, 0.3, 0, true }, { TEXT("rushed"), 1, 1.0, 0.02, 0, true },
		{ TEXT("over"), 1, 2.0, 0.11, 0, true }, { TEXT("letgo"), 1, 0.8, 0.05, 0, false },
	};
	StickTestT += Dt;
	// (-stickbuttons: just the buttons. -stickputt: on a course, two putts from near the pin, then the buttons)
	static const bool bButtons = FParse::Param(FCommandLine::Get(), TEXT("stickbuttons")), bPutt = FParse::Param(FCommandLine::Get(), TEXT("stickputt"));
	static bool bDropped = false;
	if (bPutt && !bDropped)
	{
		if (!R->MaySwing(false)) return;
		bDropped = true;
		R->DropNearPin(8);
		StickTestT = -2;   // (settled first)
	}
	if ((bButtons && StickTestStep == 0) || (bPutt && StickTestStep == 2)) StickTestStep = UE_ARRAY_COUNT(Tries);
	if (StickTestStep < int32(UE_ARRAY_COUNT(Tries)))
	{
		const FTry& S = Tries[StickTestStep];
		if (StickTestAt < 0)
		{
			Move(0, 0);
			if (!R->MaySwing(false) || StickTestT < 1) return;
			UE_LOG(LogOTGGame, Display, TEXT("sticktest: %s"), S.Name);
			StickTestAt = StickTestT;
		}
		const double T = StickTestT - StickTestAt, Pull = 0.2;
		if (T < Pull) Move(0, -S.Back * T / Pull);
		else if (T < Pull + S.Hold) Move(0, -S.Back);
		else
		{
			const double U = (T - Pull - S.Hold) / S.Down;   // (1 at the middle)
			const double Y = FMath::Min(S.bThrough ? 1.0 : 0.0, S.Back * (U - 1));
			Move(S.bThrough ? S.Side * FMath::Clamp((Y + S.Back) / (1 + S.Back), 0.0, 1.0) : 0.0, Y);
			if (U > 4 && T > Pull + S.Hold + 0.6)
			{
				UE_LOG(LogOTGGame, Display, TEXT("sticktest: %s done, swing %s, %s"), S.Name, R->Stick.bOn ? TEXT("still on") : TEXT("over"), R->MaySwing(false) ? TEXT("ball still there or at rest") : TEXT("ball away"));
				if (StickTestStep == 2) Shot(TEXT("after"));
				StickTestStep++;
				StickTestAt = -1;
				StickTestT = 0;
			}
		}
		if (StickTestStep == 0 && T >= 0.8 && T - Dt < 0.8) Shot(TEXT("back"));
		return;
	}
	// the buttons: the meter, a club down, the aim, the menu
	auto At = [&](double T) { return StickTestT >= T && StickTestT - Dt < T; };
	if (At(2)) { UE_LOG(LogOTGGame, Display, TEXT("sticktest: aim %.4f, club %s"), R->AimHeading(), *R->ClubNow()); App.OnControllerAnalog(FGamepadKeyNames::LeftAnalogX, User, Device, 1.f); }
	if (At(2.5)) { App.OnControllerAnalog(FGamepadKeyNames::LeftAnalogX, User, Device, 0.f); Press(FGamepadKeyNames::DPadDown); }
	if (At(3)) { UE_LOG(LogOTGGame, Display, TEXT("sticktest: aim %.4f, club %s (the left stick, D-pad down)"), R->AimHeading(), *R->ClubNow()); Press(FGamepadKeyNames::FaceButtonLeft); }
	if (At(2.3)) Shot(TEXT("padline"));
	// (a key that does nothing: the line's back to the keyboard's)
	if (At(4)) { const FKeyEvent J(EKeys::J, FModifierKeysState(), 0, false, 0, 0); App.ProcessKeyDownEvent(J); App.ProcessKeyUpEvent(J); }
	if (At(4.5)) Shot(TEXT("keyline"));
	if (At(3.3)) UE_LOG(LogOTGGame, Display, TEXT("sticktest: meter stage %d (X)"), R->Swing.Stage);
	if (At(7)) Press(FGamepadKeyNames::SpecialRight);
	if (At(7.5)) { UE_LOG(LogOTGGame, Display, TEXT("sticktest: menu %s (Menu button)"), R->IsPaused() ? TEXT("open") : TEXT("shut")); R->ShowMenu(1); }
	if (At(8)) Shot(TEXT("menu"));
	if (At(9)) FPlatformMisc::RequestExit(false, TEXT("sticktest"));
}

void AOTGPlayerController::PlayerTick(float Dt)
{
	Super::PlayerTick(Dt);
	static const bool bStickTest = FParse::Param(FCommandLine::Get(), TEXT("sticktest"));
	if (bStickTest) StickTest(Dt);
	// (the gamepad or the keyboard and mouse: whichever was touched last, the bottom line tells its buttons)
	if (bPad)
	{
		bool bTouched = false;
		for (const FKey& K : { EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY, EKeys::Gamepad_RightX, EKeys::Gamepad_RightY }) bTouched |= FMath::Abs(PadAxis(K)) > 0.2;
		for (const FKey& K : otg::keys::PadButtons()) bTouched |= WasInputKeyJustPressed(K);
		if (bTouched) otg::keys::SetPadInUse(true);
		else if (otg::keys::PadInUse() && WasInputKeyJustPressed(EKeys::AnyKey)) otg::keys::SetPadInUse(false);
	}
	if (AOTGRound* R = Round(); R && R->IsHeld()) return;   // (behind the loading screen)
	// the caddie's talk key: it listens while the key's down (in the free view too)
	{
		bool bTalk = false;
		for (const FKey& K : HeldTalk) bTalk |= IsInputKeyDown(K);
		if (bTalk != bTalkDown)
		{
			bTalkDown = bTalk;
			if (AOTGRound* R = Round()) R->CaddieTalkKey(bTalk);
		}
	}
	// the course designer's Ground tab: the brush's ring under the cursor, at work while the left
	// button's held (Shift: the opposite)
	if (AOTGRound* R = Round())
	{
		FVector Origin, Dir;
		if (DeprojectMousePositionToWorld(Origin, Dir))
			R->DesignHover(Origin, Dir, IsInputKeyDown(EKeys::LeftMouseButton), IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift), Dt);
	}
	// the free view: fly with the keys, look with the mouse (right button held)
	if (AOTGRound* R = Round(); R && R->IsFreeView())
	{
		auto Axis = [this](const FKey& Plus, const FKey& Plus2, const FKey& Minus, const FKey& Minus2) {
			return float((IsInputKeyDown(Plus) || IsInputKeyDown(Plus2) ? 1 : 0) - (IsInputKeyDown(Minus) || IsInputKeyDown(Minus2) ? 1 : 0));
		};
		FVector Move(Axis(EKeys::W, EKeys::Up, EKeys::S, EKeys::Down), Axis(EKeys::D, EKeys::Right, EKeys::A, EKeys::Left),
			Axis(EKeys::E, EKeys::SpaceBar, EKeys::Q, EKeys::Q));
		FVector2D Look = FVector2D::ZeroVector;
		if (IsInputKeyDown(EKeys::RightMouseButton))
		{
			float DX = 0, DY = 0;
			GetInputMouseDelta(DX, DY);
			Look = FVector2D(DX, DY) * 2.0;
		}
		// (a gamepad: the left stick flies, the right one looks, the D-pad goes up and down)
		if (bPad)
		{
			R->DropStick();   // (back at the ball, no swing till the stick's been let go)
			auto Bent = [this](const FKey& K) { const double V = PadAxis(K); return FMath::Abs(V) < 0.2 ? 0.0 : V * FMath::Abs(V); };
			Move += FVector(Bent(EKeys::Gamepad_LeftY), Bent(EKeys::Gamepad_LeftX), (IsInputKeyDown(EKeys::Gamepad_DPad_Up) ? 1 : 0) - (IsInputKeyDown(EKeys::Gamepad_DPad_Down) ? 1 : 0));
			Look += FVector2D(Bent(EKeys::Gamepad_RightX), Bent(EKeys::Gamepad_RightY)) * 90.0 * Dt;
		}
		R->FreeFly(Dt, Move.GetClampedToMaxSize(1.0), Look, IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift));
		return;
	}
	// aiming: held keys turn it (faster with Shift - the player's keys for each)
	auto AnyDown = [this](const TArray<FKey>& Keys) { for (const FKey& K : Keys) if (IsInputKeyDown(K)) return true; return false; };
	const bool bLeft = AnyDown(HeldAimLeft);
	const bool bRight = AnyDown(HeldAimRight);
	if (bLeft != bRight)
		if (AOTGRound* R = Round())
		{
			const double Rate = AnyDown(HeldFast) ? 30.0 : 8.0;
			R->AimBy((bRight ? 1 : -1) * Rate * Dt);
		}
	// the gamepad: the right stick swings, the left one aims (the further over, the faster)
	if (AOTGRound* R = Round(); R && bPad)
	{
		R->StickSwing(PadAxis(EKeys::Gamepad_RightX), PadAxis(EKeys::Gamepad_RightY), Dt);
		const double Turn = PadAxis(EKeys::Gamepad_LeftX);
		if (FMath::Abs(Turn) > 0.25 && !R->Stick.bOn) R->AimBy(FMath::Sign(Turn) * FMath::Square((FMath::Abs(Turn) - 0.25) / 0.75) * 30.0 * Dt);
	}
}
