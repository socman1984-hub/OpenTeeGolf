// The driving range (see OTGRound.h): each shot's numbers in the range panel, where the club's last
// shots stopped, and a new ball on the mat.

#include "Round/OTGRound.h"
#include "Round/OTGKnockdown.h"
#include "Round/OTGRangeTargets.h"
#include "Round/OTGGameHistory.h"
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
#include "UI/Hud/SOTGRange.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Containers/Ticker.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"
#include "UI/OTGUnits.h"

// ------------------------------------------------------------------ the driving range

// (a range flag by its yardage: "150", or in metres "137 m")
static FString RangeFlag(int32 Yards) { return otg::units::Metric() ? otg::units::Distance(Yards / M_TO_YD) : FString::FromInt(Yards); }

double FOTGRoundRangeMode::ClubCarryM() const { return FMath::Max(10.0, Clubs[ClubIndex(Round->Club)].CarryYd / M_TO_YD); }

// A shot on the range has stopped: its numbers kept and shown, where it went said, and a new ball
// on the mat in a few seconds
void FOTGRoundRangeMode::RangeShotDone()
{
	Round->Ball = Round->Res.rest;
	Round->PlaceBall(Round->Ball);
	RangeBalls++;
	FOTGRangeShot S;
	S.Club = Round->Club;
	S.ClubName = Clubs[ClubIndex(Round->Club)].Name;
	S.CarryYd = Round->Res.carry * M_TO_YD;
	S.TotalYd = Round->Res.total * M_TO_YD;
	S.OfflineYd = Round->Res.offline * M_TO_YD;
	S.ApexFt = Round->Res.apex * M_TO_FT;
	S.Mph = Round->LastShot.SpeedMph;
	S.Launch = Round->LastShot.VLA;
	S.Direction = Round->LastShot.HLA;
	S.Spin = Round->LastShot.TotalSpin > 0 ? Round->LastShot.TotalSpin : FMath::Sqrt(FMath::Square(Round->LastShot.BackSpin) + FMath::Square(Round->LastShot.SideSpin));
	S.Axis = Round->LastShot.SpinAxis;
	// (both spins once the full result is in; a flight skipped before it came keeps just the one it flew with)
	S.EarlySpin = Round->LastShot.bEarly ? -1.0 : Round->LastShot.EarlySpin;
	S.RestX = Round->Res.rest.x;
	S.RestZ = Round->Res.rest.z;
	RangeShots.Add(S);
	if (!Game) Round->Coach.OnShot();   // (the swing coach: the shot read)
	// where it went: on a target green, near one, or off the range
	const otg::Surface Rest = Round->Course.SurfaceAt(Round->Res.rest.x, Round->Res.rest.z);
	const otg::range::FTarget* Near = nullptr;
	double NearM = 1e9;
	for (const otg::range::FTarget& T : otg::range::Targets())
	{
		const double D = FMath::Sqrt(FMath::Square(Round->Res.rest.x - T.X) + FMath::Square(Round->Res.rest.z - T.Z));
		if (D < NearM) { NearM = D; Near = &T; }
	}
	FString Say;
	const bool bScored = Game && !Score.bOver;   // (a ball of the game's: one hit after it's over is only practice)
	if (bScored) { Say = ScoreShot(); if (Score.bOver && !Score.bCounting) RecordGame(); }
	else if (Round->Res.result == "holed") Say = TEXT("In the hole at the 150!");
	else if (Round->Res.result == "oob" || Rest == otg::Surface::None || Rest == otg::Surface::Oob) Say = TEXT("Off the range");
	else if (Near && Rest == otg::Surface::Green && NearM < Near->R * 1.4) Say = FString::Printf(TEXT("On the %s green, %s from the flag"), *RangeFlag(Near->Yards), *Round->Putt(NearM));
	else if (Near && NearM < 25) Say = FString::Printf(TEXT("%s from the %s flag"), *Round->Len(NearM), *RangeFlag(Near->Yards));
	else Say = FString::Printf(TEXT("In the %s"), *SurfaceDisplay(Rest).ToLower());
	Round->HudView.Toast(Say, 3.f);
	if (bScored) Round->Commentary.RangeBall(Game->Kind, Say, Score.bOver, Score.bNewBest);   // (the commentators' word on it)
	UE_LOG(LogOTGRound, Display, TEXT("Range ball %d, %s: carry %.0f yd, total %.0f yd, offline %.1f yd, apex %.0f ft (%s)"), RangeBalls, *S.ClubName, S.CarryYd, S.TotalYd, S.OfflineYd, S.ApexFt, *Say);
	Round->HudView.ShowShotData(true);
	UpdateRange();
	Round->Phase = AOTGRound::EPhase::Resting;
	Round->PhaseTimer = Round->PendingShot ? 0.0 : Game && Score.bOver ? 8.0 : Game && (Score.bEndDone || Score.bCounting) ? 5.5 : 3.5;   // (target practice over: a while to see the score)
	Round->HudView.UpdateHudInfo();
}

// A new ball on the middle mat: ready for the next shot (the aim and club as they were)
void FOTGRoundRangeMode::NewBall()
{
	if ((!Round->bRange && !Game) || !Round->Data) return;   // (a game on a course's par 3 too: golf bocce)
	if (Round->Phase == AOTGRound::EPhase::Flying) { Round->AnimT = 1e9; return; }   // (the flight skipped first: its numbers kept)
	Round->Ball = Round->TeeOf(Round->Hole(), Round->TeeName);
	Round->Lie = otg::Surface::Tee;
	Round->Strokes = 0;
	Round->ClearTracer();
	Round->Phase = AOTGRound::EPhase::Ready;
	Round->PlaceBall(Round->Ball);
	// (target practice: on to the next target, or once it's over another game - knock-down's last
	// shot counted first, if the blocks were still falling)
	if (Score.bCounting) CountKnock(true);
	if (Game && Score.bOver) StartGame();
	else if (Game && bTargetDue) NextTarget();
	Round->ShowAim();
	Round->Camera.AddressView(false);
	Round->HudView.UpdateHudInfo();
	Round->TellLaunchMonitor(true);
	if (Round->PendingShot)
	{
		const FOTGShot Next = *Round->PendingShot;
		Round->PendingShot.Reset();
		Round->OnShot(Next);
	}
}

// The range panel, and a gold mark where each of the last ten shots with this club stopped
void FOTGRoundRangeMode::UpdateRange()
{
	if (RangePanel) RangePanel->Show(RangeShots, Round->Club, Clubs[ClubIndex(Round->Club)].Name, Game ? &Score : nullptr,
		Game ? nullptr : Round->Coach.Panel(), !Game && Round->Coach.HideNumbers());
	if (!RangeDots) return;
	RangeDots->ClearInstances();
	if (Game) return;   // (a game: its rings or marks instead)
	int32 Shown = 0;
	for (int32 i = RangeShots.Num() - 1; i >= 0 && Shown < 10; i--)
	{
		const FOTGRangeShot& S = RangeShots[i];
		if (S.Club != Round->Club) continue;
		Shown++;
		RangeDots->AddInstance(FTransform(FRotator::ZeroRotator, Round->World(Round->OnGround(S.RestX, S.RestZ)) + FVector(0, 0, 2), FVector(0.7, 0.7, 0.02)), true);
	}
}

// ------------------------------------------------------------------ target practice, closest to the pin

namespace
{
	int32 BestOf(const FOTGTargetGame& G)
	{
		int32 B = 0;
		if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf"), *G.BestKey(), B, GGameUserSettingsIni);
		return B;
	}
}

// A new game: no points yet, the best for this way of playing, the first target
void FOTGRoundRangeMode::StartGame()
{
	if (!Game) return;
	Score = FOTGTargetScore();
	Score.Game = *Game;
	TargetIdx = -1;
	if (Game->IsClosest())
	{
		// (closest to the pin: one pin for the whole game, and the closest ball ever there)
		TargetIdx = PickTarget();
		const TArray<otg::range::FTarget>& T = otg::range::Targets();
		int32 Cm = 0;
		if (GConfig && T.IsValidIndex(TargetIdx)) GConfig->GetInt(TEXT("OpenTeeGolf"), *Game->BestKey(T[TargetIdx].Yards), Cm, GGameUserSettingsIni);
		Score.BestM = Cm > 0 ? Cm / 100.0 : -1;
	}
	else if (Game->IsBocce())
	{
		// (golf bocce: no points yet, the first end; on the range at the 150 - the round's own pin)
		Score.Totals.Init(0, Game->NumPlayers());
		const TArray<otg::range::FTarget>& T = otg::range::Targets();
		if (Round->bRange) for (int32 k = 0; k < T.Num(); k++) if (T[k].Yards == 150) TargetIdx = k;
	}
	else if (Game->IsLong())
	{
		// (long drive: the longest ever, for this grid and way of scoring)
		int32 Cm = 0;
		if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf"), *Game->BestKey(), Cm, GGameUserSettingsIni);
		Score.BestM = Cm > 0 ? Cm / 100.0 : -1;
	}
	else Score.Best = BestOf(*Game);
	if (Knock) Knock->Clear();   // (knock-down: a new structure for a new game)
	if (Game->UsesTargets())
	{
		// (balloons, hoops or boats laid out afresh)
		if (!Targets && Round->GetWorld()) Targets = Round->GetWorld()->SpawnActor<AOTGRangeTargets>();
		const otg::V3 Tee = Round->TeeOf(Round->Hole(), Round->TeeName);
		if (Targets) Targets->Build(Round->Data, Game->Kind, Tee.x, Tee.z);
	}
	else if (Targets) Targets->Clear();
	if (Game->IsTwentyOne()) Score.Totals.Init(0, Game->NumPlayers());
	NextTarget();
	if (Game->TakesTurns())
		Round->HudView.Banner(Game->Title(), Game->NumPlayers() > 1 ? FString::Printf(TEXT("%s  ·  %s first"), *Game->Describe(), *Game->PlayerName(0)) : Game->Describe(), 3.5f);
	else if (Game->UsesTargets())
		Round->HudView.Banner(Game->Title(), FString::Printf(TEXT("%s  ·  %s"), *Game->Describe(), Game->Kind == TEXT("balloons") ? TEXT("fly it through a balloon to pop it - further, higher and gold ones score more")
			: Game->Kind == TEXT("hoops") ? TEXT("fly it through the hoops - the smaller and further, the more") : TEXT("hit the boats to sink them - the small ones score most")), 3.5f);
	else if (Game->IsKnock()) Round->HudView.Banner(TEXT("Knock-down"), FString::Printf(TEXT("%s  ·  10 points a block knocked down, double for a hit on the full"), *Game->Describe()), 3.5f);
	else Round->HudView.Banner(TEXT("Target practice"), FString::Printf(TEXT("%s  ·  10 points for the bullseye, then 5, 3 and 1"), *Game->Describe()), 3.5f);
	UE_LOG(LogOTGRound, Display, TEXT("%s: %s, %d player(s) (best %d, closest %.2f m)"), *Game->Title(), *Game->Describe(), Game->NumPlayers(), Score.Best, Score.BestM);
	// (testing, -targettest: test shots until the game's over - Saved/Screenshots/target_tee (or closest_tee)
	// at the start, _first after the first has stopped, _over at the end - then the game closed)
	static bool bTesting = false;
	if (!bTesting && FParse::Param(FCommandLine::Get(), TEXT("targettest")))
	{
		bTesting = true;
		TWeakObjectPtr<AOTGRound> Weak(Round);
		TSharedRef<double> Next = MakeShared<double>(FPlatformTime::Seconds() + 25);   // (past the loading screen)
		TSharedRef<int32> Step = MakeShared<int32>(0);
		const FString Kind = Game->UsesTargets() || Game->IsTwentyOne() ? Game->Kind : Game->IsKnock() ? TEXT("knock") : Game->IsClosest() ? TEXT("closest") : Game->IsLong() ? TEXT("long") : Game->IsBocce() ? TEXT("bocce") : TEXT("target");
		const double GiveUp = FPlatformTime::Seconds() + 600;   // (never left running: ten minutes at most)
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Next, Step, Kind, GiveUp](float) {
			AOTGRound* X = Weak.Get();
			if (!X) return false;
			if (FPlatformTime::Seconds() > GiveUp) { UE_LOG(LogOTGRound, Warning, TEXT("Target test: out of time, closing")); FPlatformMisc::RequestExit(false, TEXT("targettest")); return false; }
			if (FPlatformTime::Seconds() < *Next) return true;
			*Next = FPlatformTime::Seconds() + 1.0;
			FOTGRoundRangeMode& M = X->RangeMode;
			auto Shot = [X, Kind](const TCHAR* Name) { if (GEngine) GEngine->Exec(X->GetWorld(), *FString::Printf(TEXT("OTG.Shot %s_%s"), *Kind, Name)); };
			if (*Step == 0 && X->Phase == AOTGRound::EPhase::Ready) { Shot(TEXT("tee")); *Step = 1; *Next = FPlatformTime::Seconds() + 2; return true; }
			if (*Step == 1 && M.Score.Shot == 1 && X->Phase == AOTGRound::EPhase::Resting) { Shot(TEXT("first")); *Step = 2; return true; }
			if (*Step == 2 && M.Score.bOver && X->Phase == AOTGRound::EPhase::Resting) { *Step = 3; *Next = FPlatformTime::Seconds() + 1.5; return true; }
			if (*Step == 3) { Shot(TEXT("over")); *Step = 4; *Next = FPlatformTime::Seconds() + 3; return true; }
			if (*Step == 4) { UE_LOG(LogOTGRound, Display, TEXT("Target test: done, closing")); FPlatformMisc::RequestExit(false, TEXT("targettest")); return false; }
			if (X->Phase == AOTGRound::EPhase::Ready && *Step >= 1 && *Step < 3) X->TestShot();
			return true;
		}));
	}
}

// The next shot's target: a different green at random, the next one up or down the ladder, or the one
// picked - its rings painted, the club whose carry is nearest it, and the aim on it
int32 FOTGRoundRangeMode::PickTarget() const
{
	const TArray<otg::range::FTarget>& T = otg::range::Targets();
	if (!Game || !T.Num()) return -1;
	int32 I = 0;
	if (Game->Targets == TEXT("random"))
	{
		// (its own random numbers: the game's are seeded for every shot, so the same ones would come up)
		static FRandomStream Pick{ int32(FPlatformTime::Cycles()) };
		I = Pick.RandRange(0, T.Num() - 1);
		if (I == TargetIdx && T.Num() > 1) I = (I + Pick.RandRange(1, T.Num() - 1)) % T.Num();
	}
	else if (Game->Targets == TEXT("ladder"))
	{
		// (up and back down: 50, 100 .. 250, 200 .. 100, 50, ...)
		const int32 Period = FMath::Max(1, 2 * (T.Num() - 1));
		const int32 K = Score.Shot % Period;
		I = K < T.Num() ? K : Period - K;
	}
	else
	{
		const int32 Yd = FCString::Atoi(*Game->Targets);
		for (int32 k = 0; k < T.Num(); k++) if (T[k].Yards == Yd) I = k;
	}
	return I;
}

// The next shot: its target (closest to the pin: the same pin all game) - the rings painted round it, or
// the balls so far marked - the club whose carry is nearest it, the aim on it, and whose turn it is
void FOTGRoundRangeMode::NextTarget()
{
	bTargetDue = false;
	const TArray<otg::range::FTarget>& T = otg::range::Targets();
	if (!Game || !T.Num()) return;
	// (balloons, hoops, boats: what was popped or sunk back, the ball shown again, aimed at one of them -
	// the club whose carry is nearest it)
	if (Game->UsesTargets())
	{
		if (RangeProps) RangeProps->ShowRings(Round->Data, nullptr);
		if (Round->BallMesh) Round->BallMesh->SetVisibility(true);
		ShotPts = 0;
		bKnockPrev = false;
		if (Targets)
		{
			Targets->NewShot();
			FVector2D Aim;
			if (Targets->PickAim(Aim))
			{
				Round->Heading = HeadingTo(Round->Ball, Aim.X, Aim.Y);
				Round->AimDist = FVector2D::Distance(Aim, FVector2D(Round->Ball.x, Round->Ball.z));
				Score.TargetYards = FMath::RoundToInt32(Round->AimDist * M_TO_YD);
				// (the club: boats, the one that carries to it; in the air, one that carries past it - a ball's
				// still well up at four fifths of its carry)
				const double Want = Game->Kind == TEXT("boats") ? Score.TargetYards : Score.TargetYards * 1.2 + 8;
				int32 Best = 0;
				for (int32 c = 0; c < NumClubs - 1; c++)
					if (FMath::Abs(Clubs[c].CarryYd - Want) < FMath::Abs(Clubs[Best].CarryYd - Want)) Best = c;
				Round->SetClub(Clubs[Best].Code);
				Round->Heading = HeadingTo(Round->Ball, Aim.X, Aim.Y);
				Round->AimDist = FVector2D::Distance(Aim, FVector2D(Round->Ball.x, Round->Ball.z));
				Round->ShowAim();
				Round->TellLaunchMonitor(Round->Phase == AOTGRound::EPhase::Ready);
			}
		}
		UpdateRange();
		return;
	}
	// (exactly 21: the rings round every green, the aim left as the player has it - at the 100 to start)
	if (Game->IsTwentyOne())
	{
		if (RangeProps && Round->Data)
		{
			TArray<const otg::range::FTarget*> All;
			for (const otg::range::FTarget& G : T) All.Add(&G);
			RangeProps->ShowRingsOn(Round->Data, All);
			RangeProps->ShowMarks(Round->Data, Score);
		}
		if (Score.Shot == 0)
			for (int32 k = 0; k < T.Num(); k++)
				if (T[k].Yards == 100)
				{
					TargetIdx = k;
					int32 Best = 0;
					for (int32 c = 0; c < NumClubs - 1; c++)
						if (FMath::Abs(Clubs[c].CarryYd - 100) < FMath::Abs(Clubs[Best].CarryYd - 100)) Best = c;
					Round->SetClub(Clubs[Best].Code);
					AimAtTarget();
				}
		Score.TargetYards = T.IsValidIndex(TargetIdx) ? T[TargetIdx].Yards : 100;
		if (Game->NumPlayers() > 1 && Score.Shot > 0) Round->HudView.Toast(FString::Printf(TEXT("%s to hit  ·  %d"), *Game->PlayerName(Score.Turn()), Score.Totals.IsValidIndex(Score.Turn()) ? Score.Totals[Score.Turn()] : 0), 2.f);
		UpdateRange();
		return;
	}
	// (knock-down: a structure on a target green - a new one when the last is all down - the club whose
	// carry is nearest it, the aim on it, and the ball's collider told where its blocks are now)
	if (Game->IsKnock())
	{
		if (!Knock && Round->GetWorld()) Knock = Round->GetWorld()->SpawnActor<AOTGKnockdown>();
		if (!Knock || !Round->Data) return;
		if (!Knock->Num() || Score.Down >= KnockClearAt())
		{
			const int32 I = PickTarget();
			if (!T.IsValidIndex(I)) return;
			TargetIdx = I;
			FString Kind = Game->Structure;
			if (!AOTGKnockdown::Kinds().Contains(Kind))
			{
				static FRandomStream Pick{ int32(FPlatformTime::Cycles()) };
				const TArray<FString>& K = AOTGKnockdown::Kinds();
				Kind = K[Pick.RandRange(0, K.Num() - 1)];
				if (Kind == Knock->Kind) Kind = K[(K.IndexOfByKey(Kind) + 1) % K.Num()];
			}
			// (stood just in front of the flag, square to the tee)
			const otg::V3 Tee = Round->TeeOf(Round->Hole(), Round->TeeName);
			const FVector2D ToTee = FVector2D(Tee.x - T[I].X, Tee.z - T[I].Z).GetSafeNormal();
			KnockAt = FVector2D(T[I].X, T[I].Z) + ToTee * 1.6;
			Knock->Build(Round->Data, Kind, KnockAt.X, KnockAt.Y, Tee.x, Tee.z, 1.3 + FMath::Max(0, T[I].Yards - 50) / 150.0);
			Score.Blocks = Knock->Num();
			Score.Down = 0;
			if (Score.Shot > 0 && !Score.bOver)
				Round->HudView.Toast(FString::Printf(TEXT("A new %s at %s"), *AOTGKnockdown::KindName(Kind).ToLower(), *RangeFlag(T[I].Yards)), 2.5f);
		}
		Score.TargetYards = T[TargetIdx].Yards;
		if (RangeProps) RangeProps->ShowRings(Round->Data, nullptr);
		// (the club for a few yards past it: a ball coming down just behind its front still hits it - it's
		// tall - where one landing short stops in front)
		const double WantYd = Score.TargetYards + 4;
		int32 Best = 0;
		for (int32 c = 0; c < NumClubs - 1; c++)
			if (FMath::Abs(Clubs[c].CarryYd - WantYd) < FMath::Abs(Clubs[Best].CarryYd - WantYd)) Best = c;
		Round->SetClub(Clubs[Best].Code);
		// (aimed at the structure itself)
		Round->Heading = HeadingTo(Round->Ball, KnockAt.X, KnockAt.Y);
		Round->AimDist = FVector2D::Distance(KnockAt, FVector2D(Round->Ball.x, Round->Ball.z));
		Round->ShowAim();
		Round->TellLaunchMonitor(Round->Phase == AOTGRound::EPhase::Ready);
		Round->BuildCollider();
		Knock->NewShot();
		bKnockPrev = bKnockHit = bKnockAir = false;
		KnockHitSpeed = 0;
		UpdateRange();
		return;
	}
	// (golf bocce: a new end if the last is done, then at the pin - the round's own, on the range or the
	// course - with the club whose carry is nearest it, the balls of this end marked, and whose turn)
	if (Game->IsBocce())
	{
		if (Score.bEndDone)
		{
			Score.bEndDone = false;
			Score.Balls.Reset();
			Score.Shot = 0;
			Score.End++;
			Score.EndStarter = (Score.EndStarter + 1) % Game->NumPlayers();
		}
		const otg::V3 P = Round->Pin();
		const double D = FMath::Sqrt(FMath::Square(P.x - Round->Ball.x) + FMath::Square(P.z - Round->Ball.z));
		Score.TargetYards = FMath::RoundToInt32(D * M_TO_YD);
		int32 Best = 0;
		for (int32 c = 0; c < NumClubs - 1; c++)
			if (FMath::Abs(Clubs[c].CarryYd - Score.TargetYards) < FMath::Abs(Clubs[Best].CarryYd - Score.TargetYards)) Best = c;
		Round->SetClub(Clubs[Best].Code);
		Round->Heading = HeadingTo(Round->Ball, P.x, P.z);
		Round->AimDist = D;
		Round->ShowAim();
		Round->TellLaunchMonitor(Round->Phase == AOTGRound::EPhase::Ready);
		if (RangeProps && Round->Data)
		{
			RangeProps->ShowRings(Round->Data, nullptr);
			RangeProps->ShowMarks(Round->Data, Score);
		}
		if (Game->NumPlayers() > 1)
		{
			if (Score.Shot == 0 && Score.End > 1) Round->HudView.Toast(FString::Printf(TEXT("End %d  ·  %s first"), Score.End, *Game->PlayerName(Score.Turn())), 2.5f);
			else if (Score.Shot > 0) Round->HudView.Toast(FString::Printf(TEXT("%s to hit"), *Game->PlayerName(Score.Turn())), 2.f);
		}
		UpdateRange();
		return;
	}
	// (long drive: the driver, aimed straight down the middle line, the grid painted and the balls so far marked)
	if (Game->IsLong())
	{
		TargetIdx = -1;
		Round->SetClub(TEXT("DR"));
		const otg::V3 Tee = Round->TeeOf(Round->Hole(), Round->TeeName);
		Round->Heading = HeadingTo(Tee, Tee.x, Tee.z + 100);
		Round->AimDist = ClubCarryM();
		Round->ShowAim();
		Round->TellLaunchMonitor(Round->Phase == AOTGRound::EPhase::Ready);
		if (RangeProps && Round->Data)
		{
			RangeProps->ShowGrid(Round->Data, Game->GridYd / 2 / M_TO_YD, Tee.z + 150 / M_TO_YD);
			RangeProps->ShowMarks(Round->Data, Score);
		}
		if (Game->NumPlayers() > 1 && Score.Shot > 0) Round->HudView.Toast(FString::Printf(TEXT("%s to hit"), *Game->PlayerName(Score.Turn())), 2.f);
		UpdateRange();
		return;
	}
	const int32 I = Game->IsClosest() && T.IsValidIndex(TargetIdx) ? TargetIdx : PickTarget();
	if (!T.IsValidIndex(I)) return;
	TargetIdx = I;
	Score.TargetYards = T[I].Yards;
	if (RangeProps && Round->Data)
	{
		RangeProps->ShowRings(Round->Data, Game->IsClosest() ? nullptr : &T[I]);
		RangeProps->ShowMarks(Round->Data, Score);
	}
	if (Game->NumPlayers() > 1 && Score.Shot > 0) Round->HudView.Toast(FString::Printf(TEXT("%s to hit"), *Game->PlayerName(Score.Turn())), 2.f);
	// (the club: the one whose usual carry is nearest the target - no putter)
	int32 Best = 0;
	for (int32 c = 0; c < NumClubs - 1; c++)
		if (FMath::Abs(Clubs[c].CarryYd - T[I].Yards) < FMath::Abs(Clubs[Best].CarryYd - T[I].Yards)) Best = c;
	Round->SetClub(Clubs[Best].Code);
	AimAtTarget();
	UpdateRange();
}

void FOTGRoundRangeMode::AimAtTarget()
{
	const TArray<otg::range::FTarget>& T = otg::range::Targets();
	if (!T.IsValidIndex(TargetIdx)) return;
	Round->Heading = HeadingTo(Round->Ball, T[TargetIdx].X, T[TargetIdx].Z);
	Round->AimDist = FMath::Sqrt(FMath::Square(T[TargetIdx].X - Round->Ball.x) + FMath::Square(T[TargetIdx].Z - Round->Ball.z));
	Round->ShowAim();
	Round->TellLaunchMonitor(Round->Phase == AOTGRound::EPhase::Ready);
}

// The shot that's just stopped, scored on the target's rings: where it first came down (or where it
// stopped, if that's the game), holed counting as the bullseye and off the range as nothing. The last
// shot ends the game - the best kept if it beats it
FString FOTGRoundRangeMode::ScoreShot()
{
	const TArray<otg::range::FTarget>& Ts = otg::range::Targets();
	if (Game && Game->IsLong()) return ScoreLong();
	if (Game && Game->IsBocce()) return ScoreBocce();
	if (Game && Game->IsKnock()) return ScoreKnock();
	if (Game && Game->UsesTargets()) return ScoreTargets();
	if (Game && Game->IsTwentyOne()) return ScoreTwentyOne();
	if (!Game || !Ts.IsValidIndex(TargetIdx)) return FString();
	if (Game->IsClosest()) return ScoreClosest();
	const otg::range::FTarget& T = Ts[TargetIdx];
	const auto& Res = Round->Res;
	const bool bHoled = Res.result == "holed", bOff = Res.result == "oob";
	const bool bLanding = !Game->bWhereStops && Res.hasCarryPoint;
	const double X = bLanding ? Res.carryPoint.x : Res.rest.x, Z = bLanding ? Res.carryPoint.z : Res.rest.z;
	const double D = FMath::Sqrt(FMath::Square(X - T.X) + FMath::Square(Z - T.Z));
	const int32 Pts = bHoled ? otg::range::RingPoints[0] : bOff ? 0 : otg::range::RingScore(T, X, Z);
	Score.Each.Add(Pts);
	Score.Points += Pts;
	Score.Shot++;
	bTargetDue = true;
	const FString Away = D < 9 ? Round->Putt(D) : Round->Len(D);
	FString Say = bHoled ? FString(TEXT("In the hole! 10 points"))
		: Pts == otg::range::RingPoints[0] ? FString::Printf(TEXT("Bullseye! 10 points  ·  %s from the middle"), *Away)
		: Pts ? FString::Printf(TEXT("%d point%s  ·  %s from the middle"), Pts, Pts == 1 ? TEXT("") : TEXT("s"), *Away)
		: bOff ? FString(TEXT("Off the range  ·  no points"))
		: FString::Printf(TEXT("No points  ·  %s from the middle"), *Away);
	UE_LOG(LogOTGRound, Display, TEXT("Target practice shot %d of %d at the %d yd target: %s %.1f m from the middle, %d points (%d in all)"),
		Score.Shot, Game->Shots, T.Yards, bLanding ? TEXT("landed") : TEXT("stopped"), D, Pts, Score.Points);
	if (Score.Shot >= Game->Shots)
	{
		Score.bOver = true;
		const int32 Max = Game->Shots * otg::range::RingPoints[0];
		if (Score.Points > Score.Best)
		{
			Score.bNewBest = Score.Best > 0 || Score.Points > 0;
			Score.Best = Score.Points;
			if (GConfig)
			{
				GConfig->SetInt(TEXT("OpenTeeGolf"), *Game->BestKey(), Score.Points, GGameUserSettingsIni);
				GConfig->Flush(false, GGameUserSettingsIni);
			}
		}
		Round->HudView.Banner(FString::Printf(TEXT("%d points"), Score.Points),
			Score.bNewBest ? FString::Printf(TEXT("A new best, out of %d  ·  another game in a moment (Enter: now)"), Max)
			: FString::Printf(TEXT("Out of %d  ·  your best: %d  ·  another game in a moment (Enter: now)"), Max, Score.Best), 7.f);
		UE_LOG(LogOTGRound, Display, TEXT("Target practice over: %d points of %d (best %d%s)"), Score.Points, Max, Score.Best, Score.bNewBest ? TEXT(", new") : TEXT(""));
	}
	return Say;
}

// Closest to the pin: the ball that's just stopped - how far from the pin, whether it counts (on the
// pin's green, unless anywhere will do; off the range never), its mark left there. The last ball ends
// the game: the closest wins, and the closest ever at this pin is kept
FString FOTGRoundRangeMode::ScoreClosest()
{
	const otg::range::FTarget& T = otg::range::Targets()[TargetIdx];
	const auto& Res = Round->Res;
	const bool bHoled = Res.result == "holed", bOff = Res.result == "oob";
	const double D = bHoled ? 0.0 : FMath::Sqrt(FMath::Square(Res.rest.x - T.X) + FMath::Square(Res.rest.z - T.Z));
	const bool bOnGreen = bHoled || (Round->Course.SurfaceAt(Res.rest.x, Res.rest.z) == otg::Surface::Green && D < T.R * 1.6);
	const bool bCounts = !bOff && (!Game->bGreenOnly || bOnGreen);
	FOTGTargetScore::FBall B;
	B.Player = Score.Turn();
	B.X = Res.rest.x; B.Z = Res.rest.z; B.DistM = D; B.bCounts = bCounts;
	Score.Balls.Add(B);
	Score.Shot++;
	bTargetDue = true;
	if (RangeProps && Round->Data) RangeProps->ShowMarks(Round->Data, Score);
	const bool bLeads = bCounts && Score.Leader() == Score.Balls.Num() - 1 && Score.Balls.Num() > 1;
	const FString Who = Game->NumPlayers() > 1 ? Game->PlayerName(B.Player) + TEXT(": ") : FString();
	const FString Away = D < 20 ? Round->Putt(D) : Round->Len(D);
	const FString Say = bHoled ? Who + TEXT("In the hole!")
		: bOff ? Who + TEXT("Off the range  ·  doesn't count")
		: !bCounts ? FString::Printf(TEXT("%sOff the green, %s from the pin  ·  doesn't count"), *Who, *Away)
		: FString::Printf(TEXT("%s%s from the pin%s"), *Who, *Away, bLeads ? TEXT("  ·  closest so far!") : TEXT(""));
	UE_LOG(LogOTGRound, Display, TEXT("Closest to the pin, ball %d of %d (%s) at the %d yd pin: %.2f m%s%s"), Score.Shot, Game->TotalShots(), *Game->PlayerName(B.Player), T.Yards, D,
		bCounts ? TEXT("") : TEXT(", doesn't count"), bLeads ? TEXT(", leads") : TEXT(""));
	if (Score.Shot >= Game->TotalShots())
	{
		Score.bOver = true;
		const int32 Lead = Score.Leader();
		FString Title, Sub;
		if (Lead < 0)
		{
			Title = Game->bGreenOnly ? TEXT("Nobody on the green") : TEXT("Nobody on the range");
			Sub = TEXT("No winner this time");
		}
		else
		{
			const FOTGTargetScore::FBall& W = Score.Balls[Lead];
			const FString Dist = W.DistM <= 0 ? FString(TEXT("in the hole")) : (W.DistM < 20 ? Round->Putt(W.DistM) : Round->Len(W.DistM)) + TEXT(" from the pin");
			if (Score.BestM < 0 || W.DistM < Score.BestM)
			{
				Score.bNewBest = true;
				Score.BestM = W.DistM;
				if (GConfig)
				{
					GConfig->SetInt(TEXT("OpenTeeGolf"), *Game->BestKey(T.Yards), FMath::Max(1, FMath::RoundToInt32(W.DistM * 100)), GGameUserSettingsIni);
					GConfig->Flush(false, GGameUserSettingsIni);
				}
			}
			Title = Game->NumPlayers() > 1 ? FString::Printf(TEXT("%s wins"), *Game->PlayerName(W.Player)) : FString::Printf(TEXT("Closest: %s"), *Dist);
			Sub = Game->NumPlayers() > 1 ? Dist : FString();
			const FString Best = Score.bNewBest ? FString(TEXT("the closest yet at this pin")) : FString::Printf(TEXT("closest yet here: %s"), *(Score.BestM < 20 ? Round->Putt(Score.BestM) : Round->Len(Score.BestM)));
			Sub = Sub.IsEmpty() ? Best : Sub + TEXT("  ·  ") + Best;
		}
		Round->HudView.Banner(Title, Sub + TEXT("  ·  another game in a moment (Enter: now)"), 7.f);
		UE_LOG(LogOTGRound, Display, TEXT("Closest to the pin over: %s (%s)"), *Title, *Sub);
	}
	return Say;
}

// Long drive: the ball that's just stopped - how far down the range from the tee and how far off the
// middle line, whether it finished in the grid (off the range never counts), its mark left there.
// The last ball ends the game: the longest wins, and the longest ever is kept
FString FOTGRoundRangeMode::ScoreLong()
{
	const auto& Res = Round->Res;
	const otg::V3 Tee = Round->TeeOf(Round->Hole(), Round->TeeName);
	const double Down = Res.rest.z - Tee.z, Off = Res.rest.x - Tee.x;
	const bool bOff = Res.result == "oob" || Res.result == "water";
	const bool bInGrid = Game->GridYd <= 0 || FMath::Abs(Off) <= Game->GridYd / 2 / M_TO_YD;
	const bool bCounts = !bOff && bInGrid && Down > 0;
	FOTGTargetScore::FBall B;
	B.Player = Score.Turn();
	B.X = Res.rest.x; B.Z = Res.rest.z;
	B.DistM = Game->bLessOffline ? Down - FMath::Abs(Off) : Down;
	B.OffM = Off;
	B.bCounts = bCounts;
	Score.Balls.Add(B);
	Score.Shot++;
	bTargetDue = true;
	if (RangeProps && Round->Data) RangeProps->ShowMarks(Round->Data, Score);
	const bool bLeads = bCounts && Score.Leader() == Score.Balls.Num() - 1 && Score.Balls.Num() > 1;
	const FString Who = Game->NumPlayers() > 1 ? Game->PlayerName(B.Player) + TEXT(": ") : FString();
	const FString Line = FMath::Abs(Off) < 0.5 ? FString(TEXT("down the middle")) : FString::Printf(TEXT("%s %s"), *Round->Len(FMath::Abs(Off)), Off > 0 ? TEXT("right") : TEXT("left"));
	const FString Say = bOff ? Who + TEXT("Off the range  ·  doesn't count")
		: !bCounts ? FString::Printf(TEXT("%sOut of the grid, %s  ·  doesn't count"), *Who, *Line)
		: Game->bLessOffline ? FString::Printf(TEXT("%s%s, %s  ·  counts %s%s"), *Who, *Round->Len(Down), *Line, *Round->Len(B.DistM), bLeads ? TEXT("  ·  longest so far!") : TEXT(""))
		: FString::Printf(TEXT("%s%s, %s%s"), *Who, *Round->Len(Down), *Line, bLeads ? TEXT("  ·  longest so far!") : TEXT(""));
	UE_LOG(LogOTGRound, Display, TEXT("Long drive, ball %d of %d (%s): %.1f m down the range, %.1f m off line, scores %.1f m%s%s"), Score.Shot, Game->TotalShots(), *Game->PlayerName(B.Player), Down, Off, B.DistM,
		bCounts ? TEXT("") : TEXT(", doesn't count"), bLeads ? TEXT(", leads") : TEXT(""));
	if (Score.Shot >= Game->TotalShots())
	{
		Score.bOver = true;
		const int32 Lead = Score.Leader();
		FString Title, Sub;
		if (Lead < 0)
		{
			Title = TEXT("Nobody in the grid");
			Sub = TEXT("No winner this time");
		}
		else
		{
			const FOTGTargetScore::FBall& W = Score.Balls[Lead];
			if (Score.BestM < 0 || W.DistM > Score.BestM)
			{
				Score.bNewBest = true;
				Score.BestM = W.DistM;
				if (GConfig)
				{
					GConfig->SetInt(TEXT("OpenTeeGolf"), *Game->BestKey(), FMath::Max(1, FMath::RoundToInt32(W.DistM * 100)), GGameUserSettingsIni);
					GConfig->Flush(false, GGameUserSettingsIni);
				}
			}
			Title = Game->NumPlayers() > 1 ? FString::Printf(TEXT("%s wins"), *Game->PlayerName(W.Player)) : FString::Printf(TEXT("Longest: %s"), *Round->Len(W.DistM));
			const FString Best = Score.bNewBest ? FString(TEXT("the longest yet")) : FString::Printf(TEXT("longest yet: %s"), *Round->Len(Score.BestM));
			Sub = Game->NumPlayers() > 1 ? Round->Len(W.DistM) + TEXT("  ·  ") + Best : Best;
		}
		Round->HudView.Banner(Title, Sub + TEXT("  ·  another game in a moment (Enter: now)"), 7.f);
		UE_LOG(LogOTGRound, Display, TEXT("Long drive over: %s (%s)"), *Title, *Sub);
	}
	return Say;
}

// Golf bocce: the ball that's just stopped - how far from the pin, whether it counts (on the pin's
// green; holed is as close as can be), its mark left there. The end's last ball scores the end: the
// player with the closest ball gets a point for each of their balls closer than everyone else's
// closest. Reaching the points to win ends the game
FString FOTGRoundRangeMode::ScoreBocce()
{
	const auto& Res = Round->Res;
	const otg::V3 P = Round->Pin();
	const bool bHoled = Res.result == "holed", bOff = Res.result == "oob" || Res.result == "water";
	const double D = bHoled ? 0.0 : FMath::Sqrt(FMath::Square(Res.rest.x - P.x) + FMath::Square(Res.rest.z - P.z));
	const bool bOnGreen = bHoled || (Round->Course.SurfaceAt(Res.rest.x, Res.rest.z) == otg::Surface::Green && D < 35);
	const bool bCounts = !bOff && bOnGreen;
	const int32 N = Game->NumPlayers();
	FOTGTargetScore::FBall B;
	B.Player = Score.Turn();
	B.X = Res.rest.x; B.Z = Res.rest.z; B.DistM = D; B.bCounts = bCounts;
	Score.Balls.Add(B);
	Score.Shot++;
	bTargetDue = true;
	if (RangeProps && Round->Data) RangeProps->ShowMarks(Round->Data, Score);
	const bool bLeads = bCounts && Score.Leader() == Score.Balls.Num() - 1;
	const FString Who = N > 1 ? Game->PlayerName(B.Player) + TEXT(": ") : FString();
	const FString Away = D < 20 ? Round->Putt(D) : Round->Len(D);
	FString Say = bHoled ? Who + TEXT("In the hole!")
		: bOff ? Who + TEXT("Off the course  ·  doesn't count")
		: !bCounts ? FString::Printf(TEXT("%sOff the green, %s from the pin  ·  doesn't count"), *Who, *Away)
		: FString::Printf(TEXT("%s%s from the pin%s"), *Who, *Away, bLeads && Score.Balls.Num() > 1 ? TEXT("  ·  closest!") : TEXT(""));
	UE_LOG(LogOTGRound, Display, TEXT("Golf bocce, end %d, ball %d of %d (%s): %.2f m%s"), Score.End, Score.Shot, Game->TotalShots(), *Game->PlayerName(B.Player), D, bCounts ? TEXT("") : TEXT(", doesn't count"));
	if (Score.Shot < Game->TotalShots()) return Say;

	// the end's done: who scores, and how many
	Score.bEndDone = true;
	const int32 Lead = Score.Leader();
	FString Title, Sub;
	int32 Won = 0, Winner = -1;
	if (Lead >= 0)
	{
		Winner = Score.Balls[Lead].Player;
		double Others = 1e9;   // (everyone else's closest ball that counts)
		for (int32 p = 0; p < N; p++)
			if (p != Winner) { const int32 b = Score.BestOf(p); if (b >= 0) Others = FMath::Min(Others, Score.Balls[b].DistM); }
		for (const FOTGTargetScore::FBall& X : Score.Balls) if (X.Player == Winner && X.bCounts && X.DistM < Others) Won++;
		Score.Totals[Winner] += Won;
	}
	FString Standing;
	for (int32 p = 0; p < N; p++) Standing += FString::Printf(TEXT("%s%s %d"), p ? TEXT("  ·  ") : TEXT(""), *Game->PlayerName(p), Score.Totals[p]);
	if (Winner >= 0 && Score.Totals[Winner] >= Game->PlayTo)
	{
		Score.bOver = true;
		Title = N > 1 ? FString::Printf(TEXT("%s wins!"), *Game->PlayerName(Winner)) : FString::Printf(TEXT("%d points in %d ends"), Score.Totals[Winner], Score.End);
		Sub = Standing + TEXT("  ·  another game in a moment (Enter: now)");
	}
	else
	{
		Title = Winner < 0 ? FString::Printf(TEXT("End %d: nobody on the green"), Score.End)
			: FString::Printf(TEXT("End %d: %s scores %d"), Score.End, *(N > 1 ? Game->PlayerName(Winner) : FString(TEXT("you"))), Won);
		Sub = Standing + FString::Printf(TEXT("  ·  first to %d"), Game->PlayTo);
	}
	Round->HudView.Banner(Title, Sub, Score.bOver ? 7.f : 5.f);
	UE_LOG(LogOTGRound, Display, TEXT("Golf bocce: %s (%s)"), *Title, *Standing);
	return Say;
}

// ------------------------------------------------------------------ knock-down

// The ball, flying or rolling, now at P: going into a block of the structure since the last frame, it
// knocks it (once a block a shot) - the first hit remembered, and whether the ball was still in the air
void FOTGRoundRangeMode::FlyBy(const otg::V3& P)
{
	if (!Game) return;
	const FVector Cur(P.x, P.y, P.z);
	// (balloons, hoops, boats: each met scores at once; into the pond, the ball's gone)
	if (Game->UsesTargets())
	{
		if (Targets && bKnockPrev && Cur != KnockPrev)
		{
			const bool bWasIn = Targets->bSplashed;
			for (const AOTGRangeTargets::FHit& H : Targets->FlyBy(KnockPrev, Cur))
			{
				ShotPts += H.Points;
				Score.Down++;
				Round->HudView.Toast(H.Say, 2.f);
				UE_LOG(LogOTGRound, Display, TEXT("%s: %s (target %d)"), *Game->Title(), *H.Say, H.Index);
			}
			if (Targets->bSplashed && !bWasIn)
			{
				if (Round->BallMesh) Round->BallMesh->SetVisibility(false);
				UE_LOG(LogOTGRound, Display, TEXT("%s: into the pond"), *Game->Title());
			}
		}
		KnockPrev = Cur;
		bKnockPrev = true;
		return;
	}
	if (!Knock || !Game->IsKnock()) return;
	if (bKnockPrev && Cur != KnockPrev)
	{
		// (its speed coming in: from the flight's own points either side of the last frame - before any bounce off the block)
		const std::vector<otg::PathPoint>& Pts = Round->Res.points;
		FVector Vel = FVector::ZeroVector;
		for (size_t n = 1; n < Pts.size(); n++)
			if (Pts[n].t > KnockPrevT || n + 1 == Pts.size())
			{
				const double Dt = FMath::Max(1e-4, Pts[n].t - Pts[n - 1].t);
				Vel = FVector(Pts[n].x - Pts[n - 1].x, Pts[n].y - Pts[n - 1].y, Pts[n].z - Pts[n - 1].z) / Dt;
				break;
			}
		if (Knock->FlyBy(KnockPrev, Cur, Vel) && !bKnockHit)
		{
			bKnockHit = true;
			bKnockAir = !Round->Res.hasCarryPoint || Round->AnimT < Round->Res.carryPoint.t;
			KnockHitSpeed = Vel.Size();
			UE_LOG(LogOTGRound, Display, TEXT("Knock-down: hit %s at %.0f mph"), bKnockAir ? TEXT("on the full") : TEXT("rolling"), KnockHitSpeed * 2.23694);
		}
	}
	KnockPrev = Cur;
	KnockPrevT = Round->AnimT;
	bKnockPrev = true;
}

// The shot that's just stopped: counted once the blocks it knocked have settled (straight away if it
// missed); the last shot ends the game
FString FOTGRoundRangeMode::ScoreKnock()
{
	Score.Shot++;
	Score.Each.Add(0);
	bTargetDue = true;
	if (Score.Shot >= Game->Shots) Score.bOver = true;
	Score.bCounting = true;
	CountBy = FPlatformTime::Seconds() + 5.0;
	if (!bKnockHit) { CountKnock(true); return Round->Res.result == "oob" ? FString(TEXT("Off the range  ·  no points")) : FString(TEXT("Missed  ·  no points")); }
	if (Round->GetWorld())
		Round->GetWorld()->GetTimerManager().SetTimer(CountTimer, FTimerDelegate::CreateWeakLambda(Round, [this]() { CountKnock(); }), 0.25f, true);
	return bKnockAir ? FString::Printf(TEXT("Hit it on the full at %s!"), *otg::units::Speed(KnockHitSpeed * 2.23694)) : FString(TEXT("Rolled into it"));
}

void FOTGRoundRangeMode::CountKnock(bool bNow)
{
	if (!Score.bCounting) return;
	if (!bNow && Knock && Knock->Moving() && FPlatformTime::Seconds() < CountBy) return;   // (still falling)
	if (Round->GetWorld()) Round->GetWorld()->GetTimerManager().ClearTimer(CountTimer);
	Score.bCounting = false;
	const int32 Down = Knock ? Knock->Down() : 0;
	const int32 New = FMath::Max(0, Down - Score.Down);
	Score.Down = Down;
	// 10 a block, double on the full; nearly everything down (KnockClearAt), 50 more and a new structure for the next shot
	const bool bCleared = Score.Blocks > 0 && Down >= KnockClearAt();
	Score.DownAll += New;
	if (bKnockHit) { Score.Hits++; if (bKnockAir) Score.OnFull++; }
	if (bCleared && New) Score.Cleared++;
	const int32 Pts = New * 10 * (bKnockAir ? 2 : 1) + (bCleared && New ? 50 : 0);
	if (Score.Each.Num()) Score.Each.Last() = Pts;
	Score.Points += Pts;
	UE_LOG(LogOTGRound, Display, TEXT("Knock-down shot %d of %d: %s, %d block(s) down (%d of %d), %d points (%d in all)"), Score.Shot, Game->Shots,
		!bKnockHit ? TEXT("missed") : bKnockAir ? TEXT("on the full") : TEXT("rolling"), New, Down, Score.Blocks, Pts, Score.Points);
	if (bKnockHit)
	{
		const FString Blocks = FString::Printf(TEXT("%d block%s down"), New, New == 1 ? TEXT("") : TEXT("s"));
		Round->HudView.Toast(bCleared && New ? FString::Printf(TEXT("Knocked it down! %s  ·  %d points"), *Blocks, Pts)
			: New ? FString::Printf(TEXT("%s%s  ·  %d points"), bKnockAir ? TEXT("Solid hit! ") : TEXT(""), *Blocks, Pts)
			: FString(TEXT("Hit it, but nothing fell")), 3.f);
	}
	if (Score.bOver)
	{
		if (Score.Points > Score.Best)
		{
			Score.bNewBest = Score.Best > 0 || Score.Points > 0;
			Score.Best = Score.Points;
			if (GConfig)
			{
				GConfig->SetInt(TEXT("OpenTeeGolf"), *Game->BestKey(), Score.Points, GGameUserSettingsIni);
				GConfig->Flush(false, GGameUserSettingsIni);
			}
		}
		Round->HudView.Banner(FString::Printf(TEXT("%d points"), Score.Points),
			Score.bNewBest ? FString(TEXT("A new best  ·  another game in a moment (Enter: now)"))
			: FString::Printf(TEXT("Your best: %d  ·  another game in a moment (Enter: now)"), Score.Best), 7.f);
		UE_LOG(LogOTGRound, Display, TEXT("Knock-down over: %d points (best %d%s)"), Score.Points, Score.Best, Score.bNewBest ? TEXT(", new") : TEXT(""));
		RecordGame();
	}
	UpdateRange();
	Round->HudView.UpdateHudInfo();
}

// ------------------------------------------------------------------ kept in History

// The game just over: each player's score and best ball, who won, and the game's own numbers
void FOTGRoundRangeMode::RecordGame()
{
	if (!Game || Score.bRecorded) return;
	Score.bRecorded = true;
	FOTGGameRecord R;
	R.When = FDateTime::Now();
	R.Kind = Game->Kind;
	R.Title = Game->Title();
	R.Describe = Game->Describe();
	R.Shots = Game->Shots;
	R.bNewBest = Score.bNewBest;
	if (!Round->bRange && Round->Data)
		R.Where = FString::Printf(TEXT("%s, hole %d"), *(Round->Data->CourseName.IsEmpty() ? Round->Data->CourseId.Replace(TEXT("_"), TEXT(" ")) : Round->Data->CourseName), Round->Hole().Number);
	for (int32 p = 0; p < Game->NumPlayers(); p++)
	{
		FOTGGameRecord::FPlayer P;
		P.Name = Game->PlayerName(p);
		P.Colour = Game->PlayerColour(p);
		for (const FOTGTargetScore::FBall& B : Score.Balls) if (B.Player == p) { P.Balls++; if (B.bCounts) P.Counted++; }
		const int32 Best = Score.BestOf(p);
		if (Best >= 0) P.BestM = Score.Balls[Best].DistM;
		if (Game->UsesTotals()) { P.Score = Score.Totals.IsValidIndex(p) ? Score.Totals[p] : 0; P.BestM = -1; P.Balls = P.Counted = 0; }
		R.Players.Add(P);
	}
	if (Game->UsesTotals())
	{
		if (Game->IsBocce()) R.Ends = Score.End;
		for (int32 p = 0; p < R.Players.Num(); p++) if (R.Winner < 0 || R.Players[p].Score > R.Players[R.Winner].Score) R.Winner = p;
		// (exactly 21 can end level, out of shots: then nobody's won)
		if (R.Winner >= 0 && R.Players.Num() > 1)
			for (int32 p = 0; p < R.Players.Num(); p++) if (p != R.Winner && R.Players[p].Score == R.Players[R.Winner].Score) { R.Winner = -1; break; }
	}
	else if (Game->TakesTurns())
	{
		const int32 Lead = Score.Leader();
		if (Lead >= 0) R.Winner = Score.Balls[Lead].Player;
	}
	else
	{
		// (on your own: the points, and how many shots scored)
		FOTGGameRecord::FPlayer& P = R.Players[0];
		P.Score = Score.Points;
		P.Balls = Score.Shot;
		if (Game->IsKnock()) { P.Counted = Score.Hits; R.Blocks = Score.DownAll; R.OnTheFull = Score.OnFull; R.Cleared = Score.Cleared; }
		else if (Game->UsesTargets()) { P.Counted = Score.Hits; R.Blocks = Score.Down; }
		else for (int32 E : Score.Each) { if (E > 0) P.Counted++; if (E >= otg::range::RingPoints[0]) R.Bullseyes++; }
	}
	if (R.Players.Num() < 2) R.Winner = -1;
	otg::gamehistory::Add(R);
}

// ------------------------------------------------------------------ balloon pop, hoops, sink the boats

// The shot that's just stopped: what it met in its flight scored already (FlyBy) - added up; the last
// shot ends the game, the best kept
FString FOTGRoundRangeMode::ScoreTargets()
{
	Score.Shot++;
	Score.Each.Add(ShotPts);
	Score.Points += ShotPts;
	if (ShotPts > 0) Score.Hits++;
	bTargetDue = true;
	const bool bWet = Targets && Targets->bSplashed;
	const FString Say = ShotPts > 0 ? FString::Printf(TEXT("%d points this shot  ·  %d in all"), ShotPts, Score.Points)
		: bWet ? FString(TEXT("In the water  ·  no points")) : Round->Res.result == "oob" ? FString(TEXT("Off the range  ·  no points")) : FString(TEXT("Missed  ·  no points"));
	UE_LOG(LogOTGRound, Display, TEXT("%s shot %d of %d: %d points (%d in all)%s"), *Game->Title(), Score.Shot, Game->Shots, ShotPts, Score.Points, bWet ? TEXT(", in the pond") : TEXT(""));
	if (Score.Shot >= Game->Shots)
	{
		Score.bOver = true;
		if (Score.Points > Score.Best)
		{
			Score.bNewBest = Score.Best > 0 || Score.Points > 0;
			Score.Best = Score.Points;
			if (GConfig)
			{
				GConfig->SetInt(TEXT("OpenTeeGolf"), *Game->BestKey(), Score.Points, GGameUserSettingsIni);
				GConfig->Flush(false, GGameUserSettingsIni);
			}
		}
		Round->HudView.Banner(FString::Printf(TEXT("%d points"), Score.Points),
			FString::Printf(TEXT("%d %s  ·  %s  ·  another game in a moment (Enter: now)"), Score.Down, *Score.CountLabel().ToLower(),
				Score.bNewBest ? TEXT("a new best") : *FString::Printf(TEXT("your best: %d"), Score.Best)), 7.f);
		UE_LOG(LogOTGRound, Display, TEXT("%s over: %d points, %d %s (best %d%s)"), *Game->Title(), Score.Points, Score.Down, *Score.CountLabel().ToLower(), Score.Best, Score.bNewBest ? TEXT(", new") : TEXT(""));
	}
	return Say;
}

// ------------------------------------------------------------------ exactly 21

// The ball that's just come down, scored on whichever green's rings it landed in (10, 5, 3, 1; holed
// 10): added to the player's points - exactly 21 wins, over goes back to 11. Every shot gone with
// nobody on 21: the nearest it wins
FString FOTGRoundRangeMode::ScoreTwentyOne()
{
	const auto& Res = Round->Res;
	const int32 N = Game->NumPlayers();
	const int32 P = Score.Turn();
	const bool bHoled = Res.result == "holed", bOff = Res.result == "oob";
	const double X = Res.hasCarryPoint ? Res.carryPoint.x : Res.rest.x, Z = Res.hasCarryPoint ? Res.carryPoint.z : Res.rest.z;
	int32 Pts = 0;
	if (bHoled) Pts = otg::range::RingPoints[0];
	else if (!bOff) for (const otg::range::FTarget& T : otg::range::Targets()) Pts = FMath::Max(Pts, otg::range::RingScore(T, X, Z));
	if (Score.Totals.Num() != N) Score.Totals.Init(0, N);
	// (each round's balls marked, cleared as the next round starts)
	if (Score.Shot % N == 0) Score.Balls.Reset();
	FOTGTargetScore::FBall B;
	B.Player = P; B.X = X; B.Z = Z; B.DistM = 10 - Pts; B.bCounts = Pts > 0;
	Score.Balls.Add(B);
	Score.Shot++;
	bTargetDue = true;
	const int32 Was = Score.Totals[P], Now = Was + Pts;
	const FString Who = N > 1 ? Game->PlayerName(P) + TEXT(": ") : FString();
	FString Say;
	if (Now > 21) { Score.Totals[P] = 11; Say = FString::Printf(TEXT("%s%d makes %d - bust! Back to 11"), *Who, Pts, Now); }
	else
	{
		Score.Totals[P] = Now;
		Say = Pts ? FString::Printf(TEXT("%s%d point%s  ·  %d now%s"), *Who, Pts, Pts == 1 ? TEXT("") : TEXT("s"), Now, Now == 21 ? TEXT("!") : *FString::Printf(TEXT(", %d to go"), 21 - Now))
			: FString::Printf(TEXT("%sNo points  ·  still %d"), *Who, Now);
	}
	if (RangeProps && Round->Data) RangeProps->ShowMarks(Round->Data, Score);
	UE_LOG(LogOTGRound, Display, TEXT("Exactly 21, shot %d (%s): %d points, %d now"), Score.Shot, *Game->PlayerName(P), Pts, Score.Totals[P]);
	FString Standing;
	for (int32 p = 0; p < N; p++) Standing += FString::Printf(TEXT("%s%s %d"), p ? TEXT("  ·  ") : TEXT(""), *Game->PlayerName(p), Score.Totals[p]);
	int32 Winner = Score.Totals[P] == 21 ? P : -1;
	if (Winner < 0 && Score.Shot >= Game->TotalShots())
	{
		// (out of shots: the nearest 21)
		for (int32 p = 0; p < N; p++) if (Winner < 0 || Score.Totals[p] > Score.Totals[Winner]) Winner = p;
	}
	if (Winner >= 0)
	{
		Score.bOver = true;
		int32 Level = 0;
		for (int32 p = 0; p < N; p++) if (Score.Totals[p] == Score.Totals[Winner]) Level++;
		const FString Title = Score.Totals[Winner] != 21 && Level > 1 ? FString::Printf(TEXT("A tie on %d - out of shots"), Score.Totals[Winner])
			: Score.Totals[Winner] == 21
			? (N > 1 ? FString::Printf(TEXT("%s makes 21!"), *Game->PlayerName(Winner)) : FString::Printf(TEXT("21 in %d shots!"), Score.Shot))
			: (N > 1 ? FString::Printf(TEXT("%s wins on %d"), *Game->PlayerName(Winner), Score.Totals[Winner]) : FString::Printf(TEXT("%d - out of shots"), Score.Totals[Winner]));
		Round->HudView.Banner(Title, Standing + TEXT("  ·  another game in a moment (Enter: now)"), 7.f);
		UE_LOG(LogOTGRound, Display, TEXT("Exactly 21: %s (%s)"), *Title, *Standing);
	}
	return Say;
}
