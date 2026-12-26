// The round's shots (see OTGRound.h; the web version's main.js onShot, finishShot): a shot played on the
// course's physics, where it finished, penalties and relief, holing out and the next hole.

#include "App/OTGPrefs.h"
#include "Round/OTGRound.h"
#include "World/OTGRuntimeCourse.h"
#include "World/OTGScenery.h"
#include "App/OTGHelperSubsystem.h"
#include "Round/OTGMiniGolf.h"
#include "App/OTGNetSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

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
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

// ------------------------------------------------------------------ shots

namespace
{
	// The shot's luck (leaves, branches, lip-outs): online, numbers from a seed every game has, so the
	// ball flies the same on each
	std::function<double()> Seeded(int32 Seed)
	{
		TSharedRef<FRandomStream> R = MakeShared<FRandomStream>(Seed);
		return [R]() { return double(R->FRand()); };
	}
}

void AOTGRound::OnShot(const FOTGShot& Shot)
{
	if (bPaused)
	{
		HudView.Toast(TEXT("Paused: the shot wasn't played"));
		return;
	}
	// (watching a saved shot: nothing's played; a replay of the last shot: put away for this one)
	if (Replay.bWatch)
	{
		HudView.Toast(TEXT("Watching a saved shot: the menu to play"), 2.f);
		return;
	}
	// (a replay being shown to everyone: no shots till it's over)
	if (FString Why; Replay.BlocksShots(&Why))
	{
		HudView.Toast(Why + TEXT(": the shot wasn't played"), 2.5f);
		return;
	}
	Replay.Stop();
	// (online, taking turns: someone else's turn - their shot comes from their computer)
	if (!Online.MayHit())
	{
		HudView.Toast(FString::Printf(TEXT("It's %s's turn"), *Online.SideName(Turns.SideIdx)), 2.f);
		return;
	}
	// A swing while the last ball is still moving: finish that one at once, then play this one
	// from where it stops (rather than losing it)
	if (Phase == EPhase::Flying || Phase == EPhase::Resting)
	{
		PendingShot = Shot;
		if (Phase == EPhase::Flying) AnimT = 1e9;
		else PhaseTimer = 0;
		HudView.Toast(TEXT("New shot: skipping to where the last ball stopped"));
		return;
	}
	if (Phase != EPhase::Ready)
	{
		HudView.Toast(TEXT("Hole finished: Enter for the next one"));
		return;
	}
	LastShot = Shot;
	// (the lie, and the club in hand: a long one loses more from a bad lie)
	const otg::LieEffect Fx = otg::LieEffectFor(Lie, LieVla(ClubIndex(Club)));
	otg::Shot Play;
	LastBoost = BoostFactor();
	Play.speedMph = Shot.SpeedMph * Fx.speed * LastBoost;
	if (LastBoost > 1) History.OnBoost();
	// (and the slope it sits on: Sloped lies)
	LastStance = StanceNow();
	const otg::StanceEffect St = StanceFor(Shot.VLA, Shot.BackSpin);
	Play.vla = Shot.VLA + St.vlaDeg;
	Play.hla = Shot.HLA + St.hlaDeg;
	Play.backSpin = Shot.BackSpin * Fx.spin * St.spin;
	Play.sideSpin = (Shot.SideSpin + St.sideSpinRpm) * Fx.spin;
	StanceNote = StanceLine(LastStance, St);
	if (LastStance.uphillDeg != 0 || LastStance.aboveDeg != 0)
		UE_LOG(LogOTGRound, Display, TEXT("Sloped lie: %+.1f uphill, ball %+.1f above the feet (%s-handed): launch %+.1f, direction %+.1f, spin x%.2f, side spin %+.0f"), LastStance.uphillDeg, LastStance.aboveDeg,
			HitterLeftHanded() ? TEXT("left") : TEXT("right"), St.vlaDeg, St.hlaDeg, St.spin, St.sideSpinRpm);
	otg::ShotOptions O;
	O.heading = Heading;
	O.altitudeM = Data->AltitudeM;
	// the wind for this shot (the hole's, with a gust), and the air and the ground
	{
		double Mps, FromDeg;
		HoleWind(Mps, FromDeg);
		if (Mps > 0 && !DrillShot())
		{
			double GustMph, Wobble;
			Weather.Gust(GustMph, Wobble);
			Mps = GustMph * 0.44704;
			FromDeg += Wobble;
		}
		O.windMps = Mps;
		O.windFromDeg = FromDeg;
		O.tempC = Weather.TempC;
		O.humidity = Weather.Humidity;
		O.pressureHpa = Weather.PressureHpa;
		O.wet = Weather.PlayWet();
		O.rainMm = Weather.RainMm;
	}
	O.stimp = Stimp();
	// (a putt-putt putt rolls: no chipping over the boards)
	if (bMini) Play.vla = FMath::Min(Play.vla, 4.0);
	const int32 Seed = FMath::Rand();
	Online.SendShot(Shot, Play, O, Fx.speed, Fx.spin, Seed);
	Online.bRemoteShot = false;
	StartShot(Play, O, Fx.speed, Fx.spin, Seed);
	StanceNote.Empty();
}

bool AOTGRound::HitterLeftHanded() const
{
	return Turns.Game && Turns.Game->Sides.IsValidIndex(Turns.SideIdx) ? Turns.Game->Players[Turns.Game->Hitter(Turns.Game->Sides[Turns.SideIdx])].bLeftHanded : false;
}

TArray<FString> AOTGRound::Bag() const
{
	FString Id = RangePlayer;
	if (!bRange && Turns.Game && Turns.Game->Sides.IsValidIndex(Turns.SideIdx)) Id = Turns.Game->Players[Turns.Game->Hitter(Turns.Game->Sides[Turns.SideIdx])].Id;
	return otg::clubs::Bag(Id);
}

FString AOTGRound::ClubFor(double Yards) const { return otg::clubs::Nearest(Bag(), Yards); }

otg::StanceSlope AOTGRound::StanceNow() const
{
	// (flat as on the mat: the setting off - online it's on for everyone, so no one plays flat lies the rest
	// don't - a putt - the putting stroke's barely turned by it - or putt-putt)
	return Club == TEXT("PT") ? otg::StanceSlope() : StanceAlong(Heading);
}

otg::StanceSlope AOTGRound::StanceAlong(double HeadingRad) const
{
	if (!(otg::prefs::SlopedLies() || Online.bOn) || bMini || OnGreen()) return otg::StanceSlope();
	return otg::StanceSlopeAt(Course, Ball.x, Ball.z, HeadingRad, HitterLeftHanded());
}

otg::StanceEffect AOTGRound::StanceFor(double Vla, double BackSpin) const
{
	return otg::StanceEffectFor(LastStance, Vla, BackSpin, HitterLeftHanded());
}

void AOTGRound::StartShot(const otg::Shot& Play, otg::ShotOptions O, double FxSpeed, double FxSpin, int32 Seed)
{
	// (the hole's flyover still going: behind the ball now, so the shot's watched from there)
	if (Flyover.bOn) Flyover.Stop(true);
	O.hasPin = true;
	O.pin = Pin();
	O.trees = &Trees;
	O.collider = &Collider;
	Online.ShotSeed = Seed;
	if (Online.bOn) O.random = Seeded(Seed);
	else O.random = []() { return double(FMath::FRand()); };
	// (the putt-putt windmill's sails turn as it goes)
	if (bMini) if (AOTGMiniGolf* M = AOTGMiniGolf::In(GetWorld())) M->AddMovers(O);
	const double T0 = FPlatformTime::Seconds();
	Res = otg::SimulateShot(Course, Ball, Play, O);
	bHasRes = true;
	// (kept for a Mevo+ fast shot's full result: OnShotUpdate)
	LastOpts = O;
	LastFxSpeed = FxSpeed;
	LastFxSpin = FxSpin;
	BlendT0 = -1;
	UE_LOG(LogOTGRound, Display, TEXT("Shot from %s: %s -> %s, carry %.1f m, total %.1f m (%.0f ms)"), *SurfaceDisplay(Lie), *OTGShotLine(LastShot),
		UTF8_TO_TCHAR(Res.result.c_str()), Res.carry, Res.total, (FPlatformTime::Seconds() - T0) * 1000);
	Undo = FUndo{ Ball, Strokes, Lie, Heading, AimDist, Club, Turns.SideIdx };
	if (Turns.Game && Turns.Game->Sides.IsValidIndex(Turns.SideIdx)) Undo->Side = Turns.Game->Sides[Turns.SideIdx];
	PrevBall = Ball;
	Strokes++;
	Phase = EPhase::Flying;
	AnimT = 0;
	WaterFx.NewFlight();
	bCarryShown = false;
	Camera.ShotFrom = World(Ball);
	bLandedMark=false;
	if (!bMini && !bRange) FOTGScenery::Shot(CourseOf(GetWorld()),*this,false);
	if (Lie == otg::Surface::Sand && Res.points.size() > 1)
	{
		if (AOTGRuntimeCourse* RC = CourseOf(GetWorld()))
		{
			const auto& P = Res.points[1];
			RC->SetSandStrike(Camera.ShotFrom, World(otg::V3{ P.x, P.y, P.z }) - Camera.ShotFrom);
		}
	}
	Camera.ResetFlight();
	ClearTracer();
	AimMesh->SetVisibility(false);
	TellLaunchMonitor(false);
	HudView.ShowShotData(false);
	if (Hud) Hud->HideReplayBar();
	{
		// (what the lie and the slope did to it: the slope's only known on the computer it was hit on)
		TArray<FString> Said;
		if (Lie != otg::Surface::Tee && FxSpeed < 1)
			Said.Add(FString::Printf(TEXT("From the %s: -%d%% ball speed, -%d%% spin"), *SurfaceDisplay(Lie).ToLower(), FMath::RoundToInt((1 - FxSpeed) * 100), FMath::RoundToInt((1 - FxSpin) * 100)));
		if (!StanceNote.IsEmpty()) Said.Add(StanceNote);
		if (Said.Num()) HudView.Toast(FString::Join(Said, TEXT("\n")), 3.f + Said.Num() - 1);
	}
	HudView.UpdateHudInfo();
	Commentary.ShotStruck();   // (where it will finish is known already: its lines made while it flies)
}

void AOTGRound::OnShotUpdate(const FOTGShot& Shot)
{
	// (the early result is still waiting to be played: play this one instead)
	if (PendingShot && PendingShot->bEarly && PendingShot->ShotNumber == Shot.ShotNumber)
	{
		PendingShot = Shot;
		return;
	}
	// (the early result wasn't played - it came while the game wasn't ready, say): this one is the shot
	if (!bHasRes || !LastShot.bEarly || LastShot.ShotNumber != Shot.ShotNumber) return OnShot(Shot);
	LastShot = Shot;
	if (Phase != EPhase::Flying)
	{
		// (already finished: only the numbers shown change)
		HudView.ShowShotData(true);
		return;
	}
	otg::Shot Play;
	Play.speedMph = Shot.SpeedMph * LastFxSpeed * LastBoost;
	const otg::StanceEffect St = StanceFor(Shot.VLA, Shot.BackSpin);
	Play.vla = bMini ? FMath::Min(Shot.VLA, 4.0) : Shot.VLA + St.vlaDeg;
	Play.hla = Shot.HLA + St.hlaDeg;
	Play.backSpin = Shot.BackSpin * LastFxSpin * St.spin;
	Play.sideSpin = (Shot.SideSpin + St.sideSpinRpm) * LastFxSpin;
	const int32 Seed = Online.ShotSeed + 1;
	Online.SendUpdate(Play, Seed);
	RefineShot(Play, Seed);
	UE_LOG(LogOTGRound, Display, TEXT("Shot corrected by the full result: %s -> %s, carry %.1f m, total %.1f m"), *OTGShotLine(Shot), UTF8_TO_TCHAR(Res.result.c_str()), Res.carry, Res.total);
}

void AOTGRound::RefineShot(const otg::Shot& Play, int32 Seed)
{
	auto At = [this](const otg::ShotResult& R) {
		const std::vector<otg::PathPoint>& Pts = R.points;
		int32 N = 0;
		while (N < int32(Pts.size()) && Pts[N].t <= AnimT) N++;
		if (N < int32(Pts.size()) && N > 0)
		{
			const otg::PathPoint& A = Pts[N - 1];
			const otg::PathPoint& B = Pts[N];
			const double F = (AnimT - A.t) / FMath::Max(1e-6, B.t - A.t);
			return otg::V3{ A.x + (B.x - A.x) * F, A.y + (B.y - A.y) * F, A.z + (B.z - A.z) * F };
		}
		if (N > 0) return otg::V3{ Pts.back().x, Pts.back().y, Pts.back().z };
		return R.rest;
	};
	const otg::V3 Was = At(Res);
	Online.ShotSeed = Seed;
	if (Online.bOn) LastOpts.random = Seeded(Seed);
	Res = otg::SimulateShot(Course, PrevBall, Play, LastOpts);
	const otg::V3 Now = At(Res);
	BlendOffset = otg::V3{ Was.x - Now.x, Was.y - Now.y, Was.z - Now.z };
	BlendT0 = AnimT;
	if (Res.hasCarryPoint && AnimT < Res.carryPoint.t) bCarryShown = false;
	HudView.ShowShotData(false);
}

void AOTGRound::FinishShot()
{
	if (bRange || RangeMode.Game) return RangeMode.RangeShotDone();   // (a game on a course's par 3 too)
	// (online: this computer's shot - where it finished, to the others; another's - their word on it)
	const bool bRemote = Online.bRemoteShot;
	FinishShotHere();
	if (bRemote) Online.ApplyRest();
	else Online.SendRest();
	if (!bPractice && !Online.bOn && !bMini && !PendingShot && !Penalty.bOn && Replay.Last &&
		otg::prefs::CameraGet(TEXT("Coverage")) == TEXT("full"))
	{
		const bool Holed = Res.result == "holed";
		if ((Holed && Res.total >= 5.) || (!Holed && Res.total > 65. && Dist(Res.rest, Pin()) < 1.5))
			Replay.InstantIn = .85;
	}
}

void AOTGRound::FinishShotHere()
{
	Replay.Record();   // (kept to watch again: V, and to save)
	History.OnShot();  // (and in the round's history)
	const otg::Surface Surface = Course.SurfaceAt(Res.rest.x, Res.rest.z);
	WaterFx.BallIn(Res);   // (into the water, and no splash yet)
	if (DrillShot()) return ScoreDrill();
	FString Title, Small;
	if (Res.result == "holed")
	{
		Ball = Res.rest;
		PlaceBall(Ball);
		return HoleOut(false, FString());
	}
	// (putt-putt: anywhere off the felt is out, and the pond's water too: from where it was)
	if (bMini && (Res.result != "rest" || Surface != otg::Surface::Green))
	{
		Strokes++;
		Ball = PrevBall;
		Title = Res.result == "water" || Surface == otg::Surface::Water ? TEXT("In the pond") : TEXT("Off the course");
		Small = TEXT("+1 stroke: play again from where you were");
	}
	else if (Res.result == "oob" || Surface == otg::Surface::Oob || Surface == otg::Surface::None)
	{
		Strokes++; // stroke and distance
		Ball = PrevBall;
		Title = TEXT("Out of bounds");
		Small = TEXT("Stroke and distance: replay from the previous spot");
		// (or a drop near where it went out, for one - the Rules' local rule E-5 charges two; the game, one)
		otg::V3 Out;
		if (OutDrop(Out))
			OfferPenaltyChoice(Title, { { TEXT("Replay from where you hit (+1)"), PrevBall, Strokes }, { TEXT("Drop where it went out (+1)"), Out, Strokes } }, 0);
	}
	else if (Res.result == "water" || Surface == otg::Surface::Water)
	{
		Strokes++;
		WaterDrop(Ball);
		Title = TEXT("Penalty area");
		Small = TEXT("+1 stroke: drop where it went in");
		OfferPenaltyChoice(Title, { { TEXT("Drop where it went in (+1)"), Ball, Strokes }, { TEXT("Replay from where you hit (+1)"), PrevBall, Strokes } }, 0);
	}
	else Ball = Res.rest;
	// (never left up in the air - caught on something the physics didn't drop it off: on the ground under it)
	{
		const otg::V3 G = OnGround(Ball.x, Ball.z);
		if (Ball.y > G.y + 0.3)
		{
			UE_LOG(LogOTGRound, Warning, TEXT("The ball finished %.1f m up off the ground: put down under it"), Ball.y - G.y);
			Ball = G;
		}
	}
	Lie = Course.SurfaceAt(Ball.x, Ball.z);
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	// Free relief from a cart path: the nearest spot off the path, no nearer the hole
	if (Lie == otg::Surface::Path && Title.IsEmpty())
	{
		otg::V3 Drop;
		if (PathRelief(Ball, Drop))
		{
			Ball = Drop;
			Lie = Course.SurfaceAt(Ball.x, Ball.z);
			ReliefNote = TEXT("Free relief from the cart path");
		}
	}
	if (!Title.IsEmpty()) HudView.Banner(Title, Small, 2.6f);
	else
	{
		const otg::Surface Landed = Res.hasCarryPoint ? Course.SurfaceAt(Res.carryPoint.x, Res.carryPoint.z) : otg::Surface::None;
		auto Has = [&](const char* K) { for (const std::string& H : Res.treeHits) if (H == K) return true; return false; };
		const FString Tree = Has("lodged") ? TEXT("Caught up there, then dropped down! ") : Has("pole") ? TEXT("Off the flagstick! ") : Has("building") ? TEXT("Off the building! ") : Has("trunk") ? TEXT("Off the trunk! ")
			: Has("rock") ? TEXT("Off a rock! ") : Has("stem") ? TEXT("Stopped in a bush! ") : Has("bush") ? TEXT("Through a bush. ")
			: Has("branch") ? TEXT("Hit a branch! ") : Has("leaves") ? TEXT("Clipped the leaves. ") : TEXT("");
		if (bMini) { if (Has("blade")) HudView.Toast(TEXT("Blocked by the windmill!"), 2.5f); }
		else if (!ReliefNote.IsEmpty()) HudView.Toast(FString::Printf(TEXT("%s%s: dropped in the %s"), *Tree, *ReliefNote, *SurfaceDisplay(Lie).ToLower()), 4.f);
		else if (Landed != otg::Surface::None && Landed != Lie) HudView.Toast(FString::Printf(TEXT("%sLanded: %s, finished: %s"), *Tree, *SurfaceDisplay(Landed), *SurfaceDisplay(Lie)), 3.5f);
		else HudView.Toast(FString::Printf(TEXT("%sIn the %s"), *Tree, *SurfaceDisplay(Lie).ToLower()), Tree.IsEmpty() ? 2.5f : 3.5f);
		ReliefNote.Reset();
	}
	PlaceBall(Ball);
	HudView.ShowShotData(true);
	// (auto-putt: stopped on the green - a moment to see it there, then the putts counted and the hole done)
	if (AutoPutting() && Lie == otg::Surface::Green && Title.IsEmpty())
	{
		bAutoPuttDue = true;
		// (the circle turns green when the ball's stopped inside it: one putt)
		const otg::V3 Pn = Pin();
		SetPuttCircleIn(Dist(Ball, Pn) <= AutoPuttRadiusM());
		Phase = EPhase::Resting;
		PhaseTimer = 1.4;
		HudView.UpdateHudInfo();
		return;
	}
	// (gimmes: stopped on the green inside the circle - the circle lit green a moment, then the next putt given)
	if (Gimmes() && Lie == otg::Surface::Green && Title.IsEmpty() && Dist(Ball, Pin()) <= GimmeRadiusM())
	{
		bAutoPuttDue = true;
		SetPuttCircleIn(true);
		Phase = EPhase::Resting;
		PhaseTimer = 1.4;
		HudView.UpdateHudInfo();
		return;
	}
	if (Strokes >= MaxStrokes()) { Penalty.bOn = false; if (Hud) Hud->HideChoice(); return HoleOut(true, TEXT("Maximum strokes reached: picked up")); }
	Phase = EPhase::Resting;
	PhaseTimer = PendingShot ? 0.0 : Title.IsEmpty() ? 1.6 : 2.4;
	// (a choice to make: play waits for it - PickPenalty, or Enter for the one lit)
	if (Penalty.bOn) PhaseTimer = 1e9;
	HudView.UpdateHudInfo();
}

// Out of bounds or into the water, offline: the other way to go on offered too, as buttons - the one
// lit (Default) is where the ball is now. Online the others' games would need telling: not offered
void AOTGRound::OfferPenaltyChoice(const FString& Title, const TArray<FPenaltyOption>& Options, int32 Default)
{
	Penalty = FPenaltyChoice();
	if (bMini || bRange || Online.bOn || PendingShot || Options.Num() < 2) return;
	if (bPractice && otg::prefs::PracticeSameSpot()) return;   // (practice from one spot: straight back to it)
	Penalty.bOn = true;
	Penalty.Options = Options;
	Penalty.Picked = Default;
	ShowPenaltyChoice(Title);
}

void AOTGRound::ShowPenaltyChoice(const FString& Title)
{
	TArray<SOTGHud::FChoice> C;
	for (int32 i = 0; i < Penalty.Options.Num(); i++)
	{
		TWeakObjectPtr<AOTGRound> Self(this);
		C.Add({ Penalty.Options[i].Label, [Self, i]() { if (Self.IsValid()) Self->PickPenalty(i); }, i == Penalty.Picked });
	}
	Penalty.Title = Title;
	if (Hud) Hud->ShowChoice(Title, TEXT("Pick one to play on (Enter: the lit one)"), C);
}

// The player's pick: the ball there and the strokes so, then on to the next shot
void AOTGRound::PickPenalty(int32 I)
{
	if (!Penalty.bOn || !Penalty.Options.IsValidIndex(I) || Phase != EPhase::Resting) return;
	const FPenaltyOption& O = Penalty.Options[I];
	Ball = O.Ball;
	Strokes = O.Strokes;
	Lie = Course.SurfaceAt(Ball.x, Ball.z);
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	PlaceBall(Ball);
	Penalty.bOn = false;
	if (Hud) Hud->HideChoice();
	UE_LOG(LogOTGRound, Display, TEXT("Penalty: %s - stroke %d next"), *O.Label, Strokes + 1);
	HudView.UpdateHudInfo();
	if (Strokes >= MaxStrokes()) return HoleOut(true, TEXT("Maximum strokes reached: picked up"));
	PhaseTimer = 0.4;
}

// Out of bounds: where it last was in play along its flight, a metre or so back toward where it was
// hit and on playable ground (the Rules' local rule E-5 drops within two club lengths of it)
bool AOTGRound::OutDrop(otg::V3& Out) const
{
	const std::vector<otg::PathPoint>& Pts = Res.points;
	for (int32 i = int32(Pts.size()) - 1; i >= 0; i--)
	{
		const otg::Surface S = Course.SurfaceAt(Pts[i].x, Pts[i].z);
		if (!Playable(S)) continue;
		const double OX = PrevBall.x - Pts[i].x, OZ = PrevBall.z - Pts[i].z, OL = FMath::Max(1e-6, FMath::Sqrt(OX * OX + OZ * OZ));
		for (double Back = 1; Back < 40; Back += 0.5)
		{
			const double X = Pts[i].x + OX / OL * Back, Z = Pts[i].z + OZ / OL * Back;
			const otg::Surface T = Course.SurfaceAt(X, Z);
			if (Playable(T) && T != otg::Surface::Path) { Out = OnGround(X, Z); return true; }
		}
		return false;
	}
	return false;
}

void AOTGRound::NextShot()
{
	// (practice, the same spot every shot: back there)
	if (bPractice && otg::prefs::PracticeSameSpot()) { PracticeAgain(); return; }
	if (Penalty.bOn) { Penalty.bOn = false; if (Hud) Hud->HideChoice(); }
	Phase = EPhase::Ready;
	if (OnGreen()) ClearTracer();
	ResetAim(true);
	Camera.AddressView(false);
	HudView.UpdateHudInfo();
	TellLaunchMonitor(true);
	if (PendingShot)
	{
		const FOTGShot S = *PendingShot;
		PendingShot.Reset();
		OnShot(S);
	}
	else CaddieTalk.ShotReady();   // (its thoughts on this one, if wanted unasked)
}

// The nearest point off the cart path (searching outward), not closer to the hole
bool AOTGRound::PathRelief(const otg::V3& B, otg::V3& Out) const
{
	const otg::V3 P = Pin();
	const double D0 = Dist(B, P);
	for (double R = 0.5; R <= 8; R += 0.25)
	{
		bool bFound = false;
		double BX = 0, BZ = 0, BD = 0;
		for (int32 K = 0; K < 24; K++)
		{
			const double A = K / 24.0 * UE_DOUBLE_TWO_PI, X = B.x + FMath::Cos(A) * R, Z = B.z + FMath::Sin(A) * R;
			const otg::Surface S = Course.SurfaceAt(X, Z);
			if (!Playable(S) || S == otg::Surface::Path) continue;
			const double DD = FMath::Sqrt((X - P.x) * (X - P.x) + (Z - P.z) * (Z - P.z));
			if (DD < D0 - 0.01) continue;
			if (!bFound || DD < BD) { bFound = true; BX = X; BZ = Z; BD = DD; }
		}
		if (bFound)
		{
			// a little further, clear of the edge
			const double EX = BX + (BX - B.x) / R * 0.3, EZ = BZ + (BZ - B.z) / R * 0.3;
			const bool bOk = Course.SurfaceAt(EX, EZ) != otg::Surface::Path;
			Out = OnGround(bOk ? EX : BX, bOk ? EZ : BZ);
			return true;
		}
	}
	return false;
}

// The drop zone of the water it went in (the export's), or where it last crossed into the water,
// moved back toward where it was hit until clear of it
bool AOTGRound::WaterDrop(otg::V3& Out) const
{
	const FOTGDropZone* Best = nullptr;
	double BestD = 1e18;
	for (const FOTGDropZone& Z : Data->DropZones)
	{
		const bool bIn = Z.bHasBox && Res.rest.x >= Z.Box.X - 5 && Res.rest.x <= Z.Box.Z + 5 && Res.rest.z >= Z.Box.Y - 5 && Res.rest.z <= Z.Box.W + 5;
		const double D = FMath::Square(Z.Position.X - Res.rest.x) + FMath::Square(Z.Position.Z - Res.rest.z);
		if ((bIn ? D - 1e12 : D) < BestD) { BestD = bIn ? D - 1e12 : D; Best = &Z; }
	}
	if (Best && (Best->bHasBox ? BestD < 0 : BestD < 200 * 200))
	{
		Out = OnGround(Best->Position.X, Best->Position.Z);
		return true;
	}
	const std::vector<otg::PathPoint>& Pts = Res.points;
	for (int32 i = int32(Pts.size()) - 1; i >= 0; i--)
	{
		if (!Playable(Course.SurfaceAt(Pts[i].x, Pts[i].z))) continue;
		const double OX = PrevBall.x - Pts[i].x, OZ = PrevBall.z - Pts[i].z, OL = FMath::Max(1e-6, FMath::Sqrt(OX * OX + OZ * OZ));
		for (double Back = 2; Back < 40; Back += 1)
		{
			const double X = Pts[i].x + OX / OL * Back, Z = Pts[i].z + OZ / OL * Back;
			if (Playable(Course.SurfaceAt(X, Z))) { Out = OnGround(X, Z); return true; }
		}
		Out = OnGround(Pts[i].x, Pts[i].z);
		return true;
	}
	Out = PrevBall;
	return false;
}

void AOTGRound::HoleOut(bool bPickedUp, const FString& Note)
{
	const FOTGHole& H = Hole();
	PendingShot.Reset();
	bAutoPuttDue = false;
	const int32 Total = bPickedUp ? MaxStrokes() : Strokes;
	// (practice: nothing scored - a word on it, then back to the spot for another go)
	if (bPractice)
	{
		const FString T = bPickedUp ? FString(TEXT("Picked up")) : Strokes == 1 ? FString(TEXT("In with one!")) : FString::Printf(TEXT("Holed in %d"), Strokes);
		HudView.Banner(T, PracticeSpot ? TEXT("Back to your spot") : TEXT("Back to the tee"), 2.4f);
		AimMesh->SetVisibility(false);
		Phase = EPhase::Between;
		PhaseTimer = 2.4;
		bPracticeReset = true;
		TellLaunchMonitor(false);
		return;
	}
	FOTGSide& Sd = Turns.Game->Sides[Turns.SideIdx];
	Sd.Attempts.Reset();
	Strokes = Total;
	Turns.SaveSide();
	Turns.Game->HoleOut(Sd, Total, bPickedUp);
	History.OnHoleOut(Turns.SideIdx, Total, bPickedUp);
	Sd.Ball = Pin();
	const FString ToPar = Total == H.Par ? TEXT("E") : FString::Printf(TEXT("%+d"), Total - H.Par);
	const FString Who = Turns.Game->Single() ? FString() : Sd.Name + TEXT(": ");
	if (!bPickedUp) Commentary.Holed(Total);   // (the score called)
	const FString Title = Who + (bPickedUp ? FString(TEXT("Picked up")) : ScoreName(Total, H.Par));
	FString Small = FString::Printf(TEXT("Hole %d: %d (%s)%s"), H.Number, Total, *ToPar, Note.IsEmpty() ? TEXT("") : *(TEXT("  ·  ") + Note));
	UE_LOG(LogOTGRound, Display, TEXT("Hole %d: %s%d (%s)"), H.Number, *Who, Total, *ToPar);
	AimMesh->SetVisibility(false);
	if (Online.IsLocalSide(Turns.SideIdx)) Online.SendHoled(Total, bPickedUp, bFinishingHole ? Note : FString());
	// (everyone at once online: done here, the others perhaps still playing)
	if (Online.bTogether && !Online.AllDone())
	{
		Phase = EPhase::Between;
		Online.bWaiting = true;
		HudView.Banner(Title, Small + TEXT("\nWaiting for ") + Online.WaitingFor(), 4.f);
		TellLaunchMonitor(false);
		HudView.UpdateHudInfo();
		return;
	}
	// Someone else still to finish the hole: their turn next
	const int32 Next = Online.bTogether ? -1 : Turns.Game->Next([this](const otg::V3& B) { return PinDist(B); });
	if (Next >= 0)
	{
		Phase = EPhase::Between;
		Turns.NextSide = Next;
		PhaseTimer = 2.4;
		HudView.Banner(Title, Small, 2.6f);
		TellLaunchMonitor(false);
		HudView.UpdateHudInfo();
		return;
	}
	EveryoneIn(Title, Small);
}

// Everyone's finished the hole: its news, then the scorecard, then the next hole
void AOTGRound::EveryoneIn(const FString& Title, FString Small)
{
	Turns.Game->EndHole();
	Phase = EPhase::Holed;
	if (!Turns.Game->Single())
	{
		const FString News = Turns.Game->HoleNews(HoleIndex);
		if (!News.IsEmpty()) Small += TEXT("\n") + News;
		UE_LOG(LogOTGRound, Display, TEXT("%s"), *News);
	}
	HudView.Banner(Title, Small, 3.8f);
	TellLaunchMonitor(false);
	PhaseTimer = 2.6;
	bScorecardAuto = true;
	HudView.UpdateHudInfo();
}

void AOTGRound::AutoPutt()
{
	bAutoPuttDue = false;
	const otg::V3 P = Pin();
	const double D = Dist(Ball, P);
	const bool bGimme = !AutoPutting();   // (gimmes: the one putt given)
	const int32 Putts = bGimme || D <= AutoPuttRadiusM() ? 1 : 2;
	Strokes += Putts;
	UE_LOG(LogOTGRound, Display, TEXT("%s: %d from %.1f m"), bGimme ? TEXT("Gimme") : TEXT("Auto-putt"), Putts, D);
	// (the ball in the cup, as the score has it)
	Ball = P;
	PlaceBall(otg::V3{ P.x, P.y - 0.06, P.z });
	if (Strokes > MaxStrokes()) return HoleOut(true, TEXT("Maximum strokes reached: picked up"));
	if (bGimme) return HoleOut(false, FString::Printf(TEXT("Gimme from %s"), *Putt(D)));
	HoleOut(false, FString::Printf(TEXT("Auto-putt: %d putt%s from %s"), Putts, Putts > 1 ? TEXT("s") : TEXT(""), *Putt(D)));
}

// Auto-putt's or the gimme's circle round the hole: short white dashes painted on the green, over its slopes
void AOTGRound::ShowPuttCircle()
{
	if (!PuttCircle) return;
	PuttCircle->ClearInstances();
	if (!PuttCircleOn())
	{
		PuttCircle->SetVisibility(false);
		return;
	}
	if (!PuttCircle->GetMaterial(0) || !PuttCircle->GetMaterial(0)->IsA<UMaterialInstanceDynamic>())
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.9f, 0.9f, 0.9f));
			PuttCircle->SetMaterial(0, M);
		}
	const otg::V3 P = Pin();
	const double R = PuttCircleRadiusM();
	const int32 N = FMath::Clamp(FMath::RoundToInt32(UE_DOUBLE_TWO_PI * R / 0.18), 24, 400);
	TArray<FTransform> Xfs;
	for (int32 i = 0; i < N; i++)
	{
		const double A = i * UE_DOUBLE_TWO_PI / N;
		const otg::V3 G = OnGround(P.x + FMath::Cos(A) * R, P.z + FMath::Sin(A) * R);
		const FVector At = World(G) + FVector(0, 0, 0.4);
		// (each dash along the circle: its direction there, from this point to the next)
		const otg::V3 G2 = OnGround(P.x + FMath::Cos(A + 0.01) * R, P.z + FMath::Sin(A + 0.01) * R);
		const FVector Along = (World(G2) - World(G)).GetSafeNormal();
		Xfs.Add(FTransform(Along.Rotation(), At, FVector(0.12, 0.055, 0.006)));   // (the cube's a metre: 12 cm by 5.5 cm)
	}
	PuttCircle->AddInstances(Xfs, false, true);
	PuttCircle->SetVisibility(true);
	SetPuttCircleIn(false);
}

// Putt auto-aim: the heading that rolls the ball over the middle of the cup at a good pace - one that
// would finish about 45 cm past it - on this green's slopes and speed. The putt's flown by the game's own
// physics (no pin, so it rolls on by), then turned by how far it passed the hole to one side and paced by
// how far it ran, until it passes within a few millimetres (a handful of tries, each well under a ms)
bool AOTGRound::PuttAutoAim(double& OutHeading) const
{
	const otg::V3 P = Pin();
	const double D = Dist(Ball, P);
	if (!Data || D < 0.3) return false;
	const double Want = D + 0.45;
	otg::ShotOptions O;
	O.altitudeM = Data->AltitudeM;
	HoleWind(O.windMps, O.windFromDeg);
	O.tempC = Weather.TempC;
	O.humidity = Weather.Humidity;
	O.pressureHpa = Weather.PressureHpa;
	O.wet = Weather.PlayWet();
	O.rainMm = Weather.RainMm;
	O.stimp = Stimp();
	O.random = []() { return 0.5; };
	otg::Shot S;
	S.vla = 1.5;
	const double ToPin = HeadingTo(Ball, P.x, P.z);
	double H = ToPin;
	double Mps = otg::PuttLaunchSpeed(Want, O.stimp);
	double Best = 1e9, BestH = H;
	const double T0 = FPlatformTime::Seconds();
	int32 Tries = 0;
	for (; Tries < 12; Tries++)
	{
		S.speedMph = Mps * 2.23694;
		O.heading = H;
		const otg::ShotResult R = otg::SimulateShot(Course, Ball, S, O);
		if (R.points.empty()) break;
		// (the nearest the roll came to the hole: along each step, not just at its ends)
		double Near = 1e18, NX = R.points[0].x, NZ = R.points[0].z;
		for (size_t i = 0; i + 1 < R.points.size(); i++)
		{
			const otg::PathPoint& A = R.points[i];
			const otg::PathPoint& B = R.points[i + 1];
			const double Ex = B.x - A.x, Ez = B.z - A.z, L2 = Ex * Ex + Ez * Ez;
			const double T = L2 > 1e-12 ? FMath::Clamp(((P.x - A.x) * Ex + (P.z - A.z) * Ez) / L2, 0.0, 1.0) : 0.0;
			const double X = A.x + Ex * T, Z = A.z + Ez * T;
			const double Dd = (X - P.x) * (X - P.x) + (Z - P.z) * (Z - P.z);
			if (Dd < Near) { Near = Dd; NX = X; NZ = Z; }
		}
		Near = FMath::Sqrt(Near);
		const double Rolled = Dist(Ball, R.rest);
		if (Near < Best) { Best = Near; BestH = H; }
		if (Near < 0.005 && FMath::Abs(Rolled - Want) < 0.15) break;
		// (turned by the angle it missed by, seen from the ball; paced by the distance it ran - a roll's length
		// goes roughly with the square of its speed)
		if (FMath::Square(NX - Ball.x) + FMath::Square(NZ - Ball.z) > 1e-6)
			H += FMath::Clamp(FMath::UnwindRadians(ToPin - HeadingTo(Ball, NX, NZ)), -0.35, 0.35);
		if (Rolled > 0.05) Mps *= FMath::Clamp(FMath::Sqrt(Want / Rolled), 0.7, 1.4);
	}
	// (the check, in the log: that putt struck as read, with the pin in - holed?)
	otg::ShotOptions Q = O;
	Q.heading = BestH;
	Q.hasPin = true;
	Q.pin = P;
	S.speedMph = Mps * 2.23694;
	const std::string Check = otg::SimulateShot(Course, Ball, S, Q).result;
	UE_LOG(LogOTGRound, Display, TEXT("Putt auto-aim: %.1f m, %.1f deg %s of the hole, passes %.1f cm from it (%d tries, %.1f ms) - struck so: %s"),
		D, FMath::Abs(FMath::RadiansToDegrees(FMath::UnwindRadians(BestH - ToPin))), BestH >= ToPin ? TEXT("right") : TEXT("left"),
		Best * 100, Tries + 1, (FPlatformTime::Seconds() - T0) * 1000, UTF8_TO_TCHAR(Check.c_str()));
	// (nothing close - a putt off the green's edge, say: straight at the hole)
	if (Best > 0.25) return false;
	OutHeading = BestH;
	return true;
}

// Where a putt's aimed: short cyan dashes along the green from in front of the ball out to the aim spot
// (the stick stands there) - shown on every putt, aimed by hand or by Settings > Putt auto-aim
void AOTGRound::ShowPuttAimLine()
{
	if (!PuttAimLine) return;
	PuttAimLine->ClearInstances();
	const double Len = AimDist;
	const double Step = 0.3, Start = 0.35;
	const double Sx = FMath::Sin(Heading), Sz = FMath::Cos(Heading);
	const int32 N = FMath::Clamp(FMath::FloorToInt32((Len - Start) / Step) + 1, 0, 200);
	TArray<FTransform> Xfs;
	for (int32 i = 0; i < N; i++)
	{
		const double At = Start + i * Step;
		const otg::V3 G = OnGround(Ball.x + Sx * At, Ball.z + Sz * At);
		const otg::V3 G2 = OnGround(Ball.x + Sx * (At + 0.05), Ball.z + Sz * (At + 0.05));
		const FVector Along = (World(G2) - World(G)).GetSafeNormal();
		Xfs.Add(FTransform(Along.Rotation(), World(G) + FVector(0, 0, 1.3), FVector(0.12, 0.012, 0.006)));   // (the cube's a metre: 12 cm by 1.2 cm; over the slope grid's lines)
	}
	if (Xfs.Num()) PuttAimLine->AddInstances(Xfs, false, true);
	PuttAimLine->SetVisibility(Xfs.Num() > 0);
}

// The circle's colour: white, or bright green with the ball inside it (as it rolls, and stopped: a one-putt)
void AOTGRound::SetPuttCircleIn(bool bIn)
{
	bPuttCircleIn = bIn;
	if (!PuttCircle) return;
	if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(PuttCircle->GetMaterial(0)))
		M->SetVectorParameterValue(TEXT("Color"), bIn ? FLinearColor(0.15f, 1.f, 0.25f) : FLinearColor(0.9f, 0.9f, 0.9f));
}

void AOTGRound::NextHole()
{
	HudView.ShowScorecard(false);
	// (the next hole in the round not yet started - from this one on, then round from the first: a
	// hole skipped stays skipped, and after going back to one the round carries on where it was)
	for (int32 k = 1; k < LastHole - FirstHole + 1; k++)
	{
		const int32 I = FirstHole + (HoleIndex - FirstHole + k) % FMath::Max(1, LastHole - FirstHole);
		if (I >= FirstHole && I < LastHole && !HolesStarted.Contains(I)) return StartHole(I);
	}
	Phase = EPhase::Done;
	Turns.RecordRound();
	History.OnRoundDone();
	Keep.OnRoundDone();
	HudView.ShowScorecard(true);
	TellLaunchMonitor(false);
	UE_LOG(LogOTGRound, Display, TEXT("Round complete"));
	if (!Online.bOn && !bMini && History.Rec.Shots.Num() && otg::prefs::CameraGet(TEXT("Coverage")) == TEXT("full"))
		WatchHighlights();
}
