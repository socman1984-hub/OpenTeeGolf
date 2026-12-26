// The round's console commands (OTG.Round.*, OTG.Trees.*, OTG.Look.*, OTG.Later ...): each finds the
// round (or the course) in the world and calls it. See OTGRound.h.

#include "Round/OTGRound.h"
#include "App/OTGPrefs.h"
#include "World/OTGRuntimeCourse.h"
#include "App/OTGHelperSubsystem.h"
#include "Round/OTGMiniGolf.h"

#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture2D.h"
#include "Minimap/SOTGMinimap.h"
#include "UI/Hud/SOTGPanels.h"
#include "UI/OTGUnits.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Course/OTGCourseData.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/Designer/SOTGGroundDesigner.h"
#include "UI/Hud/SOTGRange.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"
#include "UI/Designer/SOTGRoughDesigner.h"
#include "UI/Designer/SOTGWaterDesigner.h"

namespace
{

	using FCmd = FConsoleCommandWithWorldAndArgsDelegate;
	FAutoConsoleCommandWithWorldAndArgs TestShotCmd(TEXT("OTG.Round.TestShot"), TEXT("A test shot for the club and distance (the Space key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->TestShot(); }));
	FAutoConsoleCommandWithWorldAndArgs ContinueCmd(TEXT("OTG.Round.Continue"), TEXT("Skip the flight / next hole (the Enter key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->Continue(); }));
	FAutoConsoleCommandWithWorldAndArgs AimCmd(TEXT("OTG.Round.Aim"), TEXT("OTG.Round.Aim <degrees>: turn the aim (+ right)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W); R && A.Num()) R->AimBy(FCString::Atod(*A[0])); }));
	FAutoConsoleCommandWithWorldAndArgs ClubCmd(TEXT("OTG.Round.Club"), TEXT("OTG.Round.Club 1|-1: a longer / shorter club"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W); R && A.Num()) R->ChangeClub(FCString::Atoi(*A[0])); }));
	FAutoConsoleCommandWithWorldAndArgs DropCmd(TEXT("OTG.Round.Drop"), TEXT("OTG.Round.Drop <yards>: (testing) the ball that far from the pin, on the line it's on"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W); R && A.Num()) R->DropNearPin(FCString::Atod(*A[0])); }));
	FAutoConsoleCommandWithWorldAndArgs SlopesCmd(TEXT("OTG.Round.Slopes"), TEXT("OTG.Round.Slopes [grid|all|heat|off]: how the slopes show (all: the fairway and green); nothing given: the next (the G key)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) { if (A.Num()) R->ShowGreenSlopes(A[0]); else R->ToggleSlopeGrid(); }
	}));
	FAutoConsoleCommand HeatStrengthCmd(TEXT("OTG.Round.HeatStrength"), TEXT("OTG.Round.HeatStrength <10..100>: how strong the slope heatmap's colours are (the menus' slider)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (A.Num()) otg::prefs::SetHeatStrength(FCString::Atof(*A[0]) / 100); }));
	FAutoConsoleCommandWithWorldAndArgs UnplayableCmd(TEXT("OTG.Round.Unplayable"), TEXT("An unplayable lie: a drop for a stroke (the U key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->DropUnplayable(); }));
	FAutoConsoleCommandWithWorldAndArgs MulliganCmd(TEXT("OTG.Round.Mulligan"), TEXT("A mulligan: the last shot taken back (the Backspace key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->Mulligan(); }));
	FAutoConsoleCommandWithWorldAndArgs PenaltyCmd(TEXT("OTG.Round.Penalty"), TEXT("OTG.Round.Penalty <1|2>: after out of bounds or the water, that choice (the buttons)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W); R && A.Num()) R->PickPenalty(FCString::Atoi(*A[0]) - 1); }));
	FAutoConsoleCommandWithWorldAndArgs HoleCmd(TEXT("OTG.Round.Hole"), TEXT("OTG.Round.Hole <number>: (testing) straight to that hole"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W); R && A.Num()) R->TestHole(FCString::Atoi(*A[0])); }));
	FAutoConsoleCommandWithWorldAndArgs PauseCmd(TEXT("OTG.Round.Pause"), TEXT("The pause menu (the Esc key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->TogglePause(); }));
	FAutoConsoleCommandWithWorldAndArgs MenuCmd(TEXT("OTG.Round.Menu"), TEXT("OTG.Round.Menu [0|1|2|3]: the round's menu open on that tab (the round, settings, the launch monitor, the camera)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) { if (!R->IsPaused()) R->TogglePause(); if (A.Num()) R->ShowMenu(FCString::Atoi(*A[0])); }
	}));
	FAutoConsoleCommandWithWorldAndArgs LineUpCmd(TEXT("OTG.Round.LineUp"), TEXT("OTG.Round.LineUp [percent] [ahead|middle]: the bar that lines the ball up with the real one; a number: the ball that far right of the middle, aimed straight ahead of it or at the middle"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) { if (A.Num() > 1) otg::prefs::SetAimMiddle(A[1] == TEXT("middle")); if (A.Num()) otg::prefs::SetBallOffset(FCString::Atoi(*A[0])); else R->LineUpBall(); }
	}));
	FAutoConsoleCommand PuttPlaceCmd(TEXT("OTG.Round.PuttPlace"), TEXT("OTG.Round.PuttPlace <percent|same>: the ball that far right of the middle on putts, or as on the other shots"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (A.Num()) otg::prefs::SetPuttOffset(A[0]); }));
	FAutoConsoleCommandWithWorldAndArgs FlyoverCmd(TEXT("OTG.Round.Flyover"), TEXT("The hole's flyover again"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->WatchFlyover(); }));
	FAutoConsoleCommandWithWorldAndArgs SkipCmd(TEXT("OTG.Round.Skip"), TEXT("Skip to the next hole (online: asks everyone)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->SkipHole(); }));
	FAutoConsoleCommandWithWorldAndArgs GoToCmd(TEXT("OTG.Round.GoTo"), TEXT("OTG.Round.GoTo <number>: to that hole of the round (online: asks everyone)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W); R && A.Num()) R->GoToHole(FCString::Atoi(*A[0])); }));
	FAutoConsoleCommandWithWorldAndArgs QuitCmd(TEXT("OTG.Round.Quit"), TEXT("Back to the main menu, the round kept to carry on with (the menu's Save and quit)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->QuitToMenu(); }));
	FAutoConsoleCommandWithWorldAndArgs FinishCmd(TEXT("OTG.Round.Finish"), TEXT("Finish this hole: the strokes it would likely take, and a penalty stroke"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->FinishHole(); }));
	FAutoConsoleCommandWithWorldAndArgs TurnCmd(TEXT("OTG.Round.Turn"), TEXT("OTG.Round.Turn <side>: (as a click on a player's name) their turn, 0 the first"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W); R && A.Num()) R->PickTurn(FCString::Atoi(*A[0])); }));
	FAutoConsoleCommandWithWorldAndArgs PracPickCmd(TEXT("OTG.Practice.Pick"), TEXT("(practice on a course) as Drop the ball...: the next click on the course drops it"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->PracticePick(true); }));
	FAutoConsoleCommandWithWorldAndArgs PracDropCmd(TEXT("OTG.Practice.Drop"), TEXT("(practice on a course) OTG.Practice.Drop <x> <z>: the ball dropped there, course metres - or OTG.Practice.Drop <0..1>: that far from this hole's tee to its pin"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRound* R = RoundIn(W);
		if (!R || A.Num() == 0) return;
		if (A.Num() >= 2) { R->PracticeDropAt(FCString::Atod(*A[0]), FCString::Atod(*A[1])); return; }
		R->PracticeDropAlong(FCString::Atod(*A[0]));
	}));
	FAutoConsoleCommandWithWorldAndArgs PracTeeCmd(TEXT("OTG.Practice.Tee"), TEXT("(practice on a course) back to the tee"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->PracticeToTee(); }));
	FAutoConsoleCommandWithWorldAndArgs FlyAddCmd(TEXT("OTG.Flyover.Add"), TEXT("The hole's own flyover: a view where the camera is now"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->Flyovers().AddView(); }));
	FAutoConsoleCommandWithWorldAndArgs FlySaveCmd(TEXT("OTG.Flyover.Save"), TEXT("The course's own flyovers saved"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) { FString Where; const bool bOk = R->Flyovers().Save(Where); UE_LOG(LogOTGRound, Display, TEXT("Flyovers %s %s"), bOk ? TEXT("saved to") : TEXT("couldn't be saved to"), *Where); }
	}));
	FAutoConsoleCommandWithWorldAndArgs FlyClearCmd(TEXT("OTG.Flyover.Clear"), TEXT("This hole back to the automatic flyover (not saved)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) { R->Flyovers().Load(); R->Flyovers().Custom.Reset(); R->Flyovers().bDirty = true; }
	}));
	FAutoConsoleCommandWithWorldAndArgs SurfTestCmd(TEXT("OTG.Round.SurfaceTest"), TEXT("(testing) shots fanned out from the ball: carry, roll and bounce by the surface each lands on, in the log"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->SurfaceTest(); }));
	FAutoConsoleCommandWithWorldAndArgs CaddieCmd(TEXT("OTG.Caddie"), TEXT("The caddie's numbers in the log: what the player hits each club, today's form, and its club for this shot"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->CaddieReport(); }));
	FAutoConsoleCommandWithWorldAndArgs CaddieAskCmd(TEXT("OTG.Caddie.Ask"), TEXT("OTG.Caddie.Ask <a question>: ask the caddie in writing - its answer on the HUD, in the log, and spoken when its voice is installed"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->CaddieAsk(FString::Join(A, TEXT(" "))); }));
	FAutoConsoleCommandWithWorldAndArgs CaddieKeyCmd(TEXT("OTG.Caddie.Key"), TEXT("OTG.Caddie.Key 1|0: (testing) the talk key (C) held down or let go"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->CaddieKey(A.Num() && A[0] != TEXT("0")); }));
	FAutoConsoleCommandWithWorldAndArgs CastCmd(TEXT("OTG.Round.CastTest"), TEXT("(testing) what a ball meets flying at the flagstick and at the nearest trunk; or with x z x z [height]: along that line, course metres"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { TArray<double> L; for (const FString& S : A) L.Add(FCString::Atod(*S)); if (AOTGRound* R = RoundIn(W)) R->CastTest(L); }));
	FAutoConsoleCommandWithWorldAndArgs PanelCmd(TEXT("OTG.Round.ShotPanel"), TEXT("The test shot panel (the T key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->ToggleShotPanel(); }));
	FAutoConsoleCommandWithWorldAndArgs ShotDataCmd(TEXT("OTG.Round.ShotData"), TEXT("Which shot numbers show, and where (the I key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->ToggleShotSettings(); }));
	FAutoConsoleCommandWithWorldAndArgs FreeCmd(TEXT("OTG.Round.FreeView"), TEXT("The free view (the F key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->ToggleFreeView(); }));
	FAutoConsoleCommandWithWorldAndArgs OverheadCmd(TEXT("OTG.Round.Overhead"), TEXT("The overhead view (the Ground tab's tick box): OTG.Round.Overhead [1|0]"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) R->SetOverhead(A.Num() ? A[0] != TEXT("0") : !R->IsOverhead());
	}));
	FAutoConsoleCommandWithWorldAndArgs FlyCmd(TEXT("OTG.Round.Fly"), TEXT("OTG.Round.Fly <forward m> <right m> <up m> [yaw] [pitch]: (testing) move the free view"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRound* R = RoundIn(W);
		if (!R || A.Num() < 3) return;
		auto Arg = [&](int32 i) { return A.IsValidIndex(i) ? FCString::Atod(*A[i]) : 0.0; };
		R->FreeFly(1.f / 60, FVector(0, 0, 0), FVector2D(Arg(3), Arg(4)), false);
		for (int32 k = 0; k < 60; k++) R->FreeFly(1.f / 60, FVector(Arg(0), Arg(1), Arg(2)).GetClampedToMaxSize(1.0), FVector2D::ZeroVector, false);
	}));
	FAutoConsoleCommandWithWorldAndArgs LookAtCmd(TEXT("OTG.Round.LookAt"), TEXT("OTG.Round.LookAt <X> <Y> <Z> [distance cm] [height cm] [yaw]: (testing) the free view looking at a spot in the level, or 'pin' for the flag, 'ball' for the ball"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			AOTGRound* R = RoundIn(W);
			if (!R || !A.Num()) return;
			auto Arg = [&](int32 i, double D) { return A.IsValidIndex(i) ? FCString::Atod(*A[i]) : D; };
			const bool bPin = A[0] == TEXT("pin");
			const bool bBall = A[0] == TEXT("ball");
			const int32 O = bPin || bBall ? 1 : 3;
			R->FreeLookAt(bPin ? R->PinWorld() + FVector(0, 0, 200) : bBall ? R->BallWorld() : FVector(Arg(0, 0), Arg(1, 0), Arg(2, 0)), Arg(O, 800), Arg(O + 1, 300), Arg(O + 2, 30));
		}));
	FAutoConsoleCommandWithWorldAndArgs HudPlaceCmd(TEXT("OTG.Hud.Place"), TEXT("OTG.Hud.Place <hole|wind|standings|map|keys|shots> <tl|tc|tr|bl|bc|br|off; shots: bottom|top|left|right|bottomleft|bottomright|off; pintag: above|left|right|off; shotsize: 75 to 300>: where a part of the HUD shows (saved, as the settings); OTG.Hud.Place reset"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->PlaceHudPart(A.Num() ? A[0] : FString(), A.Num() > 1 ? A[1] : FString()); }));
	FAutoConsoleCommandWithWorldAndArgs ReplayCmd(TEXT("OTG.Round.Replay"), TEXT("Replay the last shot (the V key); OTG.Round.Replay 0.5: at half speed"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) { if (A.Num()) R->SetReplaySpeed(FCString::Atod(*A[0])); R->ReplayLast(); } }));
	FAutoConsoleCommandWithWorldAndArgs ReplaysCmd(TEXT("OTG.Round.Replays"), TEXT("The replays list: this round's shots and the course's saved ones (the H key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->ToggleReplays(); }));
	FAutoConsoleCommandWithWorldAndArgs ShareReplayCmd(TEXT("OTG.Round.ShareReplay"), TEXT("Online: ask everyone to watch the last shot's replay together"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->ShareLastReplay(); }));
	FAutoConsoleCommandWithWorldAndArgs SaveShotCmd(TEXT("OTG.Round.SaveShot"), TEXT("Save the last shot (the K key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->SaveLastShot(); }));
	FAutoConsoleCommandWithWorldAndArgs PerfCmd(TEXT("OTG.Round.Perf"), TEXT("Frame rate and timings (the P key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->TogglePerf(); }));

	FAutoConsoleCommandWithWorldAndArgs TreesSetCmd(TEXT("OTG.Trees.Set"), TEXT("OTG.Trees.Set <species|all|rocks> model|size|density|on <value>"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRuntimeCourse* C = CourseOf(W);
		if (!C || A.Num() < 3) return;
		FOTGTreeDesign D = C->TreeDesign();
		const FString F = A[1].ToLower();
		const float V = FCString::Atof(*A[2]);
		if (A[0] == TEXT("all")) { if (F == TEXT("size")) D.AllSize = V; else if (F == TEXT("density")) D.AllDensity = V; }
		else if (A[0] == TEXT("rocks")) { if (F == TEXT("size")) D.RockSize = V; else if (F == TEXT("density")) D.RockDensity = V; else if (F == TEXT("on")) D.bRocks = V != 0; else if (F == TEXT("model")) D.RockModel = FOTGTreeDesign::RockModels().Contains(A[2]) ? A[2] : FString(); }
		else
		{
			FOTGSpeciesLook& L = D.Species.FindOrAdd(A[0]);
			if (F == TEXT("model") && FOTGTreeDesign::Models().Contains(A[2])) L.Model = A[2];
			else if (F == TEXT("size")) L.Size = V;
			else if (F == TEXT("density")) L.Density = V;
		}
		C->SetTreeDesign(D);
		if (AOTGRound* R = RoundIn(W)) R->RefreshTrees();
	}));
	FAutoConsoleCommandWithWorldAndArgs TreesSaveCmd(TEXT("OTG.Trees.Save"), TEXT("Save the course's trees and rocks as they are now (trees_design.json)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		FString Where;
		// (saved first: a Shipping build leaves out the log, its arguments and all)
		if (AOTGRuntimeCourse* C = CourseOf(W)) { const bool bOk = C->SaveTreeDesign(&Where); UE_LOG(LogTemp, Display, TEXT("Trees %s %s"), bOk ? TEXT("saved to") : TEXT("NOT saved to"), *Where); }
	}));
	FAutoConsoleCommandWithWorldAndArgs TurfSetCmd(TEXT("OTG.Turf.Set"), TEXT("OTG.Turf.Set fairway|tee|green|fringe|cut1 hue|sat|bright|texture|mix|share <value>: (testing) the mown turf's colour or grass texture (a Fab surface's folder, none: the game's own; mix: up to two folders mixed in, none: no mix; share: their percentages), as the grass designer sets it"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRuntimeCourse* C = CourseOf(W);
		if (!C || A.Num() < 3) return;
		FOTGTurfLook L = C->TurfLook(A[0]);
		const float V = FCString::Atof(*A[2]);
		if (A[1] == TEXT("hue")) L.Hue = V; else if (A[1] == TEXT("sat")) L.Sat = V; else if (A[1] == TEXT("bright")) L.Bright = V;
		else if (A[1] == TEXT("texture")) L.Texture = A[2] == TEXT("none") ? FString() : A[2];
		else if (A[1] == TEXT("mix")) { L.Mix.Empty(); for (int32 i = 2; i < A.Num() && L.Mix.Num() < 2; i++) if (A[i] != TEXT("none")) L.Mix.AddUnique(A[i]); }
		else if (A[1] == TEXT("share")) { L.Share.Empty(); for (int32 i = 2; i < A.Num() && L.Share.Num() < 2; i++) L.Share.Add(FCString::Atof(*A[i]) / 100.f); }
		C->SetTurfLook(A[0], L);
	}));
	// (the turf's colour checked: unreal/tests/turf_colours.ps1 photographs each cut so - the free view
	// 5 m from a spot well inside the surface, 2.5 m up, looking at it the way the camera already faced)
	FAutoConsoleCommandWithWorldAndArgs SwatchCmd(TEXT("OTG.Look.Swatch"), TEXT("OTG.Look.Swatch <fairway|green|fringe|rough|native|tee> [distance cm] [height cm] [metres in]: (testing) the free view on a patch of that surface"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRuntimeCourse* C = CourseOf(W);
		AOTGRound* R = RoundIn(W);
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (!C || !R || !A.Num() || !PC || !PC->PlayerCameraManager) return;
		const FVector From = PC->PlayerCameraManager->GetCameraLocation();
		FVector At;
		auto Arg = [&](int32 i, double D) { return A.IsValidIndex(i) ? FCString::Atod(*A[i]) : D; };
		// (as far in as it goes: a collar is only a metre or so wide)
		bool bFound = false;
		for (const double In : { Arg(3, 3), 1.5, 0.6, 0.3, 0.05 })
			if ((bFound = C->FindSurface(A[0], From, At, In))) break;
		if (!bFound) { UE_LOG(LogTemp, Warning, TEXT("Swatch %s: none near here"), *A[0]); return; }
		const double Yaw = (At - From).Rotation().Yaw;
		R->FreeLookAt(At, Arg(1, 500), Arg(2, 250), Yaw);
		UE_LOG(LogTemp, Display, TEXT("Swatch %s at %s"), *A[0], *At.ToString());
	}));
	// (the ground's turf textures made from the grass itself: OTGTurfBake.cpp. Bring the camera near
	// first - OTG.Look.Swatch - so the grass there is drawn)
	FAutoConsoleCommandWithWorldAndArgs BakeCmd(TEXT("OTG.Look.Bake"), TEXT("OTG.Look.Bake <fairway|green|fringe|rough|native|tee> <size cm> <name>: (making textures) the grass on a patch of that surface, from above, into Saved/TurfBake"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRuntimeCourse* C = CourseOf(W);
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (!C || A.Num() < 3 || !PC || !PC->PlayerCameraManager) return;
		C->BakeTurf(A[0], FCString::Atod(*A[1]), A[2], PC->PlayerCameraManager->GetCameraLocation());
	}));
	FAutoConsoleCommandWithWorldAndArgs TreesShowCmd(TEXT("OTG.Trees.Show"), TEXT("OTG.Trees.Show <species>: the free view flown to one"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) if (A.Num()) R->ShowTree(A[0]);
	}));
	FAutoConsoleCommandWithWorldAndArgs TreesListCmd(TEXT("OTG.Trees.List"), TEXT("The species on the course, and the trees and rocks drawn"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		AOTGRuntimeCourse* C = CourseOf(W);
		if (!C) return;
		for (const TPair<FString, int32>& S : C->TreeSpecies())
		{
			const FOTGSpeciesLook L = C->TreeDesign().For(S.Key);
			UE_LOG(LogTemp, Display, TEXT("%-12s %5d  %s size %.2f density %.2f"), *S.Key, S.Value, *L.Model, L.Size, L.Density);
		}
		UE_LOG(LogTemp, Display, TEXT("Drawn: %d trees, %d rocks"), C->TreesDrawn(), C->RocksDrawn());
	}));
	// (testing: a command a while later - the screenshot's commands all run at once, and a click
	// after "Show me" needs the camera to have got there: OTG.Later 2 OTG.Trees.Click 0.5 0.5)
	FAutoConsoleCommandWithWorldAndArgs LaterCmd(TEXT("OTG.Later"), TEXT("OTG.Later <seconds> <command ...>: (testing) a console command run that much later"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W || A.Num() < 2) return;
		const FString Cmd = FString::Join(TArrayView<const FString>(A).RightChop(1), TEXT(" "));
		FTimerHandle H;
		TWeakObjectPtr<UWorld> WW(W);
		W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([WW, Cmd]() {
			if (APlayerController* PC = WW.IsValid() ? WW->GetFirstPlayerController() : nullptr) PC->ConsoleCommand(Cmd);
		}), FMath::Max(0.01f, FCString::Atof(*A[0])), false);
	}));
	FAutoConsoleCommandWithWorldAndArgs TreesEditCmd(TEXT("OTG.Trees.Edit"), TEXT("OTG.Trees.Edit size|height|hue|bright|kind|model|out|reset [value]: (testing) the picked tree or rock changed"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W); R && A.Num()) R->EditPicked(A[0], A.Num() > 1 ? A[1] : FString());
	}));
	FAutoConsoleCommandWithWorldAndArgs GrassShowCmd(TEXT("OTG.Grass.Show"), TEXT("OTG.Grass.Show <kind>: the free view flown to where it grows"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) if (A.Num()) R->ShowGrass(A[0]);
	}));
	FAutoConsoleCommandWithWorldAndArgs DesignClickCmd(TEXT("OTG.Trees.Click"), TEXT("OTG.Trees.Click <0..1 across> <0..1 down> [pick|tree|rock|bush|out]: (testing) a click on the course in the designer's trees, rocks or bushes tab"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			AOTGRound* R = RoundIn(W);
			if (!R || A.Num() < 2) return;
			if (A.Num() > 2) R->SetDesignTool(A[2] == TEXT("tree") ? 1 : A[2] == TEXT("rock") ? 2 : A[2] == TEXT("bush") ? 4 : A[2] == TEXT("out") ? 3 : 0);
			R->DesignClickAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]));
		}));
	FAutoConsoleCommandWithWorldAndArgs GrassCmd(TEXT("OTG.Round.GrassDesigner"), TEXT("The course designer (the R key; OTG.Round.GrassDesigner trees|rocks|bushes|bridges|ground|rough|water|flyover|structures: on that tab)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) R->ToggleGrassDesigner(!A.Num() ? -1 : A[0] == TEXT("trees") ? 1 : A[0] == TEXT("rocks") ? 2 : A[0] == TEXT("bushes") ? 3 : A[0] == TEXT("bridges") ? 4 : A[0] == TEXT("ground") ? 5 : A[0] == TEXT("rough") ? 6 : A[0] == TEXT("water") ? 7 : A[0] == TEXT("flyover") ? 8 : A[0] == TEXT("structures") ? 9 : -1);
	}));
	// (testing the ground tab - the designer open on it first, OTG.Round.GrassDesigner ground: course metres x z)
	FAutoConsoleCommandWithWorldAndArgs GroundToolCmd(TEXT("OTG.Ground.Tool"), TEXT("OTG.Ground.Tool raise|lower|smooth|flatten|set|ramp|mound|hollow|roll|putback: (testing) the ground tab's tool"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->GroundDesigner() && A.Num()) R->GroundDesigner()->SetToolKey(A[0]);
		}));
	FAutoConsoleCommandWithWorldAndArgs GroundBrushCmd(TEXT("OTG.Ground.Brush"), TEXT("OTG.Ground.Brush size|strength|edge|height|mound|only|protect <value>: (testing) the ground tab's brush (size: m across; only: green|fringe|fairway|tee|bunker|rough|offgreen|any)"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->GroundDesigner() && A.Num() >= 2) R->GroundDesigner()->SetBrush(A[0], A[1]);
		}));
	FAutoConsoleCommandWithWorldAndArgs GroundHoldCmd(TEXT("OTG.Ground.Hold"), TEXT("OTG.Ground.Hold <x> <z> <seconds> [invert]: (testing) the held brush at a point, as a stroke"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->GroundDesigner() && A.Num() >= 3) R->GroundDesigner()->HoldAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]), A.Num() > 3 && A[3] != TEXT("0"));
		}));
	FAutoConsoleCommandWithWorldAndArgs GroundStampCmd(TEXT("OTG.Ground.Stamp"), TEXT("OTG.Ground.Stamp <x> <z>: (testing) a mound (or, the hollow tool picked, a hollow) at a point"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->GroundDesigner() && A.Num() >= 2) R->GroundDesigner()->StampAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]));
		}));
	FAutoConsoleCommandWithWorldAndArgs GroundRampCmd(TEXT("OTG.Ground.Ramp"), TEXT("OTG.Ground.Ramp <x> <z> <x> <z>: (testing) a ramp from one point to another"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->GroundDesigner() && A.Num() >= 4) R->GroundDesigner()->RampAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]), FCString::Atod(*A[3]));
		}));
	FAutoConsoleCommandWithWorldAndArgs GroundUndoCmd(TEXT("OTG.Ground.Undo"), TEXT("OTG.Ground.Undo [redo]: (testing) the last stroke undone, or done again"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->GroundDesigner()) { if (A.Num() && A[0] == TEXT("redo")) R->GroundDesigner()->Redo(); else R->GroundDesigner()->Undo(); }
		}));
	FAutoConsoleCommandWithWorldAndArgs GroundSaveCmd(TEXT("OTG.Ground.Save"), TEXT("OTG.Ground.Save: (testing) the shaped ground saved for the course (ground_edits.json)"),
		FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
			FString Where;
			if (AOTGRound* R = RoundIn(W); R && R->GroundDesigner()) UE_LOG(LogTemp, Display, TEXT("Ground save: %s (%s)"), R->GroundDesigner()->Save(&Where) ? TEXT("saved") : TEXT("FAILED"), *Where);
		}));
	// (testing the deep rough tab - the designer open on it first, OTG.Round.GrassDesigner rough: course metres x z)
	FAutoConsoleCommandWithWorldAndArgs RoughPaintCmd(TEXT("OTG.Rough.Paint"), TEXT("OTG.Rough.Paint <x> <z> <size m across> [erase]: (testing) the deep rough brush at a point, as a stroke"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->RoughDesigner() && A.Num() >= 3) R->RoughDesigner()->PaintAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]), A.Num() > 3 && A[3] != TEXT("0"));
		}));
	FAutoConsoleCommandWithWorldAndArgs RoughUndoCmd(TEXT("OTG.Rough.Undo"), TEXT("OTG.Rough.Undo [redo]: (testing) the last deep rough stroke undone, or done again"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->RoughDesigner()) { if (A.Num() && A[0] == TEXT("redo")) R->RoughDesigner()->Redo(); else R->RoughDesigner()->Undo(); }
		}));
	FAutoConsoleCommandWithWorldAndArgs RoughSaveCmd(TEXT("OTG.Rough.Save"), TEXT("OTG.Rough.Save: (testing) the painted deep rough saved for the course (rough_edits.json)"),
		FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
			FString Where;
			if (AOTGRound* R = RoundIn(W); R && R->RoughDesigner()) UE_LOG(LogTemp, Display, TEXT("Rough save: %s (%s)"), R->RoughDesigner()->Save(&Where) ? TEXT("saved") : TEXT("FAILED"), *Where);
		}));
	// (testing the water tab - the designer open on it first, OTG.Round.GrassDesigner water: course metres x z)
	FAutoConsoleCommandWithWorldAndArgs WaterPlantCmd(TEXT("OTG.Water.Plant"), TEXT("OTG.Water.Plant lilypads|cattails|reeds|remove <x> <z> <size m across> [seconds]: (testing) the water tab's brush held at a point"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->WaterDesigner() && A.Num() >= 4) R->WaterDesigner()->PlantAt(A[0], FCString::Atod(*A[1]), FCString::Atod(*A[2]), FCString::Atod(*A[3]), A.Num() > 4 ? FCString::Atod(*A[4]) : 2.0);
		}));
	FAutoConsoleCommandWithWorldAndArgs WaterLookCmd(TEXT("OTG.Water.Look"), TEXT("OTG.Water.Look edge|bottom|type <key>: (testing) the water's edge (mud, grass, sand, stones), the pond bottom (silt, mud, gravel, sand) or the ponds' type (natural, clean, swamp)"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->WaterDesigner() && A.Num() >= 2) R->WaterDesigner()->SetLook(A[0], A[1]);
		}));
	FAutoConsoleCommandWithWorldAndArgs WaterPickCmd(TEXT("OTG.Water.Pick"), TEXT("OTG.Water.Pick <x> <z> [add]: (testing) the pond at a point picked, for a look of its own"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->WaterDesigner() && A.Num() >= 2) R->WaterDesigner()->PickAt(FVector2D(FCString::Atod(*A[0]), FCString::Atod(*A[1])), A.Num() > 2);
		}));
	FAutoConsoleCommandWithWorldAndArgs WaterUndoCmd(TEXT("OTG.Water.Undo"), TEXT("OTG.Water.Undo [redo]: (testing) the water tab's last change undone, or done again"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && R->WaterDesigner()) { if (A.Num() && A[0] == TEXT("redo")) R->WaterDesigner()->Redo(); else R->WaterDesigner()->Undo(); }
		}));
	FAutoConsoleCommandWithWorldAndArgs WaterSaveCmd(TEXT("OTG.Water.Save"), TEXT("OTG.Water.Save: (testing) the water saved for the course (water_design.json)"),
		FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
			FString Where;
			if (AOTGRound* R = RoundIn(W); R && R->WaterDesigner()) UE_LOG(LogTemp, Display, TEXT("Water save: %s (%s)"), R->WaterDesigner()->Save(&Where) ? TEXT("saved") : TEXT("FAILED"), *Where);
		}));
	FAutoConsoleCommandWithWorldAndArgs RoughAtCmd(TEXT("OTG.Rough.At"), TEXT("OTG.Rough.At <x> <z>: (testing) the ball's surface there (its lie) and the course data's"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && A.Num() >= 2) R->LogSurfaceAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]));
		}));
	FAutoConsoleCommandWithWorldAndArgs GroundAtCmd(TEXT("OTG.Ground.At"), TEXT("OTG.Ground.At <x> <z>: (testing) the ground's height there - the ball's, the drawn ground's - and the samples shaped"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			AOTGRound* R = RoundIn(W);
			AOTGRuntimeCourse* C = CourseOf(W);
			if (!R || !C || !C->CourseData() || A.Num() < 2) return;
			const double X = FCString::Atod(*A[0]), Z = FCString::Atod(*A[1]);
			const UOTGCourseData* D = C->CourseData();
			UE_LOG(LogTemp, Display, TEXT("Ground at %.1f %.1f: data %.3f m, ball %.3f m, drawn %.3f m; %d samples shaped (%d saved)"), X, Z, D->GroundAt(X, Z), R->BallGroundAt(X, Z),
				D->HeightBase + C->DrawnGroundCmAt(X, Z) / 100.0, D->GroundEdits.Units.Num(), D->GroundEditsSaved.Units.Num());
		}));
	// (testing the bridges tab - the designer open on it first, OTG.Round.GrassDesigner bridges: a click
	// on the course, a bridge from one point to another in course metres, the picked or new one changed)
	FAutoConsoleCommandWithWorldAndArgs BridgeClickCmd(TEXT("OTG.Bridges.Click"), TEXT("OTG.Bridges.Click <0..1 across> <0..1 down> [pick|add]: (testing) a click on the course in the designer's bridges tab"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			AOTGRound* R = RoundIn(W);
			if (!R || A.Num() < 2) return;
			if (A.Num() > 2) R->SetBridgeTool(A[2] == TEXT("add") ? 1 : 0);
			R->DesignClickAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]));
		}));
	FAutoConsoleCommandWithWorldAndArgs BridgeAddCmd(TEXT("OTG.Bridges.Add"), TEXT("OTG.Bridges.Add <x> <z> <x> <z>: (testing) a new bridge between two points (course metres), as two clicks would make it"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && A.Num() >= 4) R->AddBridgeAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]), FCString::Atod(*A[3]));
		}));
	FAutoConsoleCommandWithWorldAndArgs WallAddCmd(TEXT("OTG.Bridges.Wall"), TEXT("OTG.Bridges.Wall <x> <z> <x> <z> [stone|wood]: (testing) a wall along a pond's edge between two points (course metres), as two clicks would make it"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && A.Num() >= 4) R->AddWallAt(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]), FCString::Atod(*A[3]), A.Num() > 4 ? A[4] : FString(TEXT("stone")));
		}));
	FAutoConsoleCommandWithWorldAndArgs StructAddCmd(TEXT("OTG.Structures.Add"), TEXT("OTG.Structures.Add <house|clubhouse|garage|shed|barn|shelter|commercial|fence|road|track> <x> <z> [<x> <z> ...]: (testing) put up as clicks at those points (course metres) would"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			AOTGRound* R = RoundIn(W);
			if (!R || A.Num() < 3) return;
			TArray<FVector2D> P;
			for (int32 i = 1; i + 1 < A.Num(); i += 2) P.Add(FVector2D(FCString::Atod(*A[i]), FCString::Atod(*A[i + 1])));
			R->AddStructure(A[0], P);
		}));
	FAutoConsoleCommandWithWorldAndArgs StructEditCmd(TEXT("OTG.Structures.Edit"), TEXT("OTG.Structures.Edit <map [number or x,z]|click x,z|takeout|putback|mine|pick|yaw|width|depth|storeys|style|type|look|seed|random|back|out|undo|redo|save> [value]: (testing) the picked thing changed, as its panel would"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && A.Num()) R->EditStructure(A[0], A.Num() > 1 ? A[1] : FString());
		}));
	FAutoConsoleCommandWithWorldAndArgs BridgeShowCmd(TEXT("OTG.Bridges.Show"), TEXT("OTG.Bridges.Show [which, 1..; last] [distance m] [height m] [yaw]: (testing) the free view looking at a bridge, from its side"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			AOTGRuntimeCourse* C = CourseOf(W);
			AOTGRound* R = RoundIn(W);
			if (!C || !R || !C->BridgeDesign().Bridges.Num()) return;
			const TArray<FOTGBridge>& L = C->BridgeDesign().Bridges;
			auto Arg = [&](int32 i, double D) { return A.IsValidIndex(i) ? FCString::Atod(*A[i]) : D; };
			const int32 I = FMath::Clamp(int32(Arg(0, L.Num())) - 1, 0, L.Num() - 1);
			const FOTGBridge& B = L[I];
			const FVector Mid = C->CourseToWorldAt((B.AX + B.BX) / 2, B.TopAt(0.5), (B.AZ + B.BZ) / 2);
			const FVector Along = C->CourseToWorldAt(B.BX, B.BY, B.BZ) - C->CourseToWorldAt(B.AX, B.AY, B.AZ);
			const double Side = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)) + 90;
			R->FreeLookAt(Mid, Arg(1, 25) * 100, Arg(2, 6) * 100, A.IsValidIndex(3) ? Arg(3, 0) : Side);
		}));
	FAutoConsoleCommandWithWorldAndArgs BridgeEditCmd(TEXT("OTG.Bridges.Edit"), TEXT("OTG.Bridges.Edit shape flat|arch, rails on|off, look wood|stone|white|japanese, width|rise <m>, build|cancel|out: (testing) the picked or new bridge"),
		FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (AOTGRound* R = RoundIn(W); R && A.Num()) R->EditBridge(A[0], A.Num() > 1 ? A[1] : FString());
		}));
	FAutoConsoleCommandWithWorldAndArgs WxCmd(TEXT("OTG.Round.WeatherPanel"), TEXT("The weather panel (the L key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->ToggleWeatherPanel(); }));
	FAutoConsoleCommandWithWorldAndArgs TimeCmd(TEXT("OTG.Round.Time"), TEXT("OTG.Round.Time <hour, 5.5-19.5> | auto: (testing) the time of day"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRound* R = RoundIn(W)) R->SetSunHour(A.Num() && A[0] != TEXT("auto") ? FCString::Atod(*A[0]) : -1.0);
	}));
	FAutoConsoleCommandWithWorldAndArgs WxSetCmd(TEXT("OTG.Round.Weather"), TEXT("OTG.Round.Weather <key> | wind <mph> | from <deg> | cloud <0-1> | rain <mm> | fog <0-1>"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRound* R = RoundIn(W);
		if (!R || !A.Num()) return;
		const double V = A.Num() > 1 ? FCString::Atod(*A[1]) : 0;
		if (A[0] == TEXT("wind")) R->SetWindMph(V);
		else if (A[0] == TEXT("from")) R->SetWindFrom(V);
		else if (A[0] == TEXT("cloud")) R->SetCloud(V);
		else if (A[0] == TEXT("rain")) R->SetRain(V);
		else if (A[0] == TEXT("fog")) R->SetFog(V);
		else R->SetWeatherKey(A[0]);
	}));
	FAutoConsoleCommandWithWorldAndArgs NewBallCmd(TEXT("OTG.Range.NewBall"), TEXT("The driving range: a new ball on the mat now (Enter / Backspace)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->NewBall(); }));
	FAutoConsoleCommandWithWorldAndArgs UnitsCmd(TEXT("OTG.Units"), TEXT("OTG.Units imperial|metric: the units numbers show in (the Settings page's Units)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld*) {
		if (A.Num()) otg::units::SetMetric(A[0].Equals(TEXT("metric"), ESearchCase::IgnoreCase));
		UE_LOG(LogTemp, Display, TEXT("Units: %s"), otg::units::Metric() ? TEXT("metric") : TEXT("imperial"));
	}));
	FAutoConsoleCommandWithWorldAndArgs CardCmd(TEXT("OTG.Round.Scorecard"), TEXT("Show / hide the scorecard (the Tab key)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) { if (AOTGRound* R = RoundIn(W)) R->ToggleScorecard(); }));

}
