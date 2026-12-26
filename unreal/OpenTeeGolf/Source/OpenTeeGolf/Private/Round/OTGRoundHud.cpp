// The round's HUD wiring (see OTGRound.h): what the HUD (SOTGHud) shows of the round - the hole, the
// shot's numbers, the pin's yardage, the minimap, the wind box, banners, the scorecard.

#include "Round/OTGRound.h"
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
#include "Round/OTGDrills.h"
#include "Engine/GameInstance.h"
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
#include "UI/Hud/SOTGSecondPanels.h"
#include "UI/Hud/SOTGRange.h"
#include "Round/OTGRangeTargets.h"
#include "Round/OTGKnockdown.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"
#include "UI/OTGUnits.h"
#include "App/OTGPrefs.h"

namespace
{
	// Level fairway everywhere: the ground a club's typical strike is flown over to see what a lie costs it
	struct FFlatFairway : otg::Course
	{
		double HeightAt(double, double) const override { return 0; }
		otg::V3 NormalAt(double, double) const override { return otg::V3{ 0, 1, 0 }; }
		otg::Surface SurfaceAt(double, double) const override { return otg::Surface::Fairway; }
	};

	// How much carry the lie takes off the club's typical strike, percent (0: none, or a putter): the strike
	// flown clean and with the lie's ball speed and spin (otg::LieEffectFor, as OnShot plays it), in still air
	int32 LieCarryLoss(otg::Surface Lie, int32 ClubIdx)
	{
		static TMap<int32, int32> Known;
		const int32 Key = int32(Lie) * 64 + ClubIdx;
		if (const int32* K = Known.Find(Key)) return *K;
		const FClub& C = Clubs[ClubIdx];
		int32 Loss = 0;
		if (C.Mph > 0)
		{
			const otg::LieEffect Fx = otg::LieEffectFor(Lie, LieVla(ClubIdx));
			const FFlatFairway Flat;
			otg::Shot S;
			S.speedMph = C.Mph; S.vla = C.Vla; S.backSpin = C.Spin;
			const double Clean = otg::SimulateShot(Flat, otg::V3{ 0, 0, 0 }, S, otg::ShotOptions()).carry;
			S.speedMph *= Fx.speed; S.backSpin *= Fx.spin;
			const double From = otg::SimulateShot(Flat, otg::V3{ 0, 0, 0 }, S, otg::ShotOptions()).carry;
			if (Clean > 1) Loss = FMath::RoundToInt((1 - From / Clean) * 100);
		}
		Known.Add(Key, Loss);
		return Loss;
	}

	// What the lie does to the shot about to be hit, for the line under the lie: "Ball speed -10%  ·  spin
	// -38%  ·  about 14% less carry  ·  runs out more". Nothing on a tee or a green (nothing's lost there)
	FString LieEffectLine(otg::Surface Lie, const FString& Club)
	{
		const otg::LieEffect Fx = otg::LieEffectFor(Lie, LieVla(ClubIndex(Club)));
		const int32 Speed = FMath::RoundToInt((1 - Fx.speed) * 100), Spin = FMath::RoundToInt((1 - Fx.spin) * 100);
		if (Speed <= 0 && Spin <= 0) return Lie == otg::Surface::Fairway ? FString(TEXT("Clean lie: full distance and spin")) : FString();
		TArray<FString> Parts;
		if (Speed > 0) Parts.Add(FString::Printf(TEXT("ball speed -%d%%"), Speed));
		if (Spin > 0) Parts.Add(FString::Printf(TEXT("spin -%d%%"), Spin));
		const int32 Loss = LieCarryLoss(Lie, ClubIndex(Club));
		if (Loss >= 1) Parts.Add(FString::Printf(TEXT("about %d%% less carry"), Loss));
		// (a third of the spin gone or more: it won't check on landing as the same shot from the fairway)
		if (Spin >= 30) Parts.Add(TEXT("runs out more"));
		FString Line = FString::Join(Parts, TEXT("  ·  "));
		if (Line.Len()) Line[0] = FChar::ToUpper(Line[0]);
		return Line;
	}

	// A spot UpM metres above the ball (below -): "12 ft uphill", and its colour
	// (level: within half a foot, in either units)
	FString ElevText(double UpM, FLinearColor& Ink)
	{
		const int32 Ft = FMath::RoundToInt(UpM * M_TO_FT);
		Ink = Ft >= 1 ? FLinearColor(1.f, 0.62f, 0.45f) : Ft <= -1 ? FLinearColor(0.55f, 0.8f, 1.f) : FLinearColor(0.8f, 0.85f, 0.8f);
		return Ft == 0 ? FString(TEXT("level")) : FString::Printf(TEXT("%s %s"), *otg::units::Short(FMath::Abs(UpM)), Ft > 0 ? TEXT("uphill") : TEXT("downhill"));
	}

	// A length on a green, where inches count: inches under a foot, then feet to a half; centimetres under a metre
	FString GreenLen(double M)
	{
		return otg::units::Metric() ? (M < 1 ? FString::Printf(TEXT("%d cm"), FMath::RoundToInt(M * 100)) : FString::Printf(TEXT("%.1f m"), M))
			: M < 0.3048 ? FString::Printf(TEXT("%d in"), FMath::RoundToInt(M * 39.3701))
			: FString::Printf(TEXT("%s ft"), *FString::SanitizeFloat(FMath::RoundToDouble(M * M_TO_FT * 2) / 2, 0));
	}

	// ElevText for a putt: a few inches matter there ("5 in uphill"; level: within half an inch, or half a centimetre)
	FString PuttElevText(double UpM, FLinearColor& Ink)
	{
		const double Level = otg::units::Metric() ? 0.005 : 0.0127;
		Ink = UpM >= Level ? FLinearColor(1.f, 0.62f, 0.45f) : UpM <= -Level ? FLinearColor(0.55f, 0.8f, 1.f) : FLinearColor(0.8f, 0.85f, 0.8f);
		return FMath::Abs(UpM) < Level ? FString(TEXT("level")) : FString::Printf(TEXT("%s %s"), *GreenLen(FMath::Abs(UpM)), UpM > 0 ? TEXT("uphill") : TEXT("downhill"));
	}

	// The flat putt that's struck as hard as this one: "plays like 24 ft". The climb costs the ball the energy
	// that would have rolled it (climb / rolling friction) further on the flat, and the friction's what the
	// game's own flat putt of this length needs at this green's speed (wet or firm, as SimulateShot has it). Nothing if it's as good as flat
	FString PuttPlaysText(double D, double UpM, double Stimp)
	{
		if (D < 0.3) return FString();
		static double ForD = -1, ForStimp = -1, Friction = 0.06;   // (worked out once a putt, not every frame)
		if (D != ForD || Stimp != ForStimp)
		{
			const double V = otg::PuttLaunchSpeed(D, Stimp);
			const double Roll = V * (5 + 2 * 0.05) / 7;   // (what's left once it's done skidding: struck with hardly any roll)
			Friction = FMath::Max(Roll * Roll * 7 / (10 * 9.81 * D), 0.01);
			ForD = D; ForStimp = Stimp;
		}
		const double Plays = D + UpM / Friction;
		if (FMath::Abs(Plays - D) < 0.15) return FString();
		// (so far downhill it all but rolls there by itself)
		if (Plays < D * 0.15) return FString::Printf(TEXT("plays like under %s"), *GreenLen(D * 0.15));
		return FString::Printf(TEXT("plays like %s"), *otg::units::Short(Plays));
	}
}

void FOTGRoundHud::UpdatePinTag()
{
	if (!Round->Hud) return;
	// (and once the ball's down, its distance from the pin counted as it rolls - with the camera keeping both in view)
	const bool bRolling = Round->Phase == AOTGRound::EPhase::Flying && Round->Res.hasCarryPoint && Round->AnimT >= Round->Res.carryPoint.t && otg::prefs::CameraPin();
	const bool bWant = !Round->bRange && !Round->bMini && (Round->Phase == AOTGRound::EPhase::Ready || Round->Phase == AOTGRound::EPhase::Resting || bRolling) && !Round->bPaused
		&& otg::prefs::PinTagPlace() != TEXT("off");
	APlayerController* PC = bWant ? Round->GetWorld()->GetFirstPlayerController() : nullptr;
	FVector2D Px;
	const otg::V3 P = Round->Pin();
	// (over the flag, about its top: 2.5 m up)
	if (!PC || !PC->ProjectWorldLocationToScreen(Round->World(otg::V3{ P.x, P.y + 2.5, P.z }), Px, true)) { Round->Hud->SetPinTag(false, FVector2D::ZeroVector, FString(), FString(), FLinearColor::White); return; }
	// (the viewport's pixels to the HUD's own units)
	FVector2D Vp(1, 1);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Vp);
	const FVector2D Local = Round->Hud->GetCachedGeometry().GetLocalSize();
	const double K = Local.X > 1 && Vp.X > 1 ? Local.X / Vp.X : 1.0;
	const FVector2D At = Px * K;
	if (At.X < 0 || At.Y < 0 || At.X > Local.X || At.Y > Local.Y) { Round->Hud->SetPinTag(false, FVector2D::ZeroVector, FString(), FString(), FLinearColor::White); return; }
	const otg::V3 From = bRolling ? Round->OnGround(Round->BallShown.x, Round->BallShown.z) : Round->Ball;
	const double D = Dist(From, P);
	FLinearColor C;
	const bool bPutt = bRolling ? Round->Course.SurfaceAt(From.x, From.z) == otg::Surface::Green : Round->OnGreen();
	FString Elev = bPutt ? PuttElevText(P.y - From.y, C) : ElevText(P.y - From.y, C);
	// (and what that does to the putt, while it's lined up)
	if (bPutt && Round->Phase == AOTGRound::EPhase::Ready)
		if (const FString Plays = PuttPlaysText(D, P.y - From.y, FMath::Max(6.0, Round->Stimp() - 1.8 * FMath::Clamp(double(Round->Weather.PlayWet()), -1.0, 1.0))); !Plays.IsEmpty()) Elev += TEXT("\n") + Plays;
	Round->Hud->SetPinTag(true, At, bPutt ? Round->Putt(D) : Round->Len(D), Elev, C);
}

// A game on the range: how far off each target is, over it - from the mat, over the ground - and which one the
// aim is on (gold, its yardage in the range panel and the hole box too, so there's always a number to hit)
void FOTGRoundHud::UpdateTargetTags()
{
	if (!Round->Hud || !Round->bRange || !Round->RangeMode.Game) return;
	FOTGRoundRangeMode& RM = Round->RangeMode;
	TArray<SOTGHud::FTargetTag> Tags;
	const bool bWant = (Round->Phase == AOTGRound::EPhase::Ready || Round->Phase == AOTGRound::EPhase::Resting) && !Round->bPaused && !Round->Replay.bOn && !RM.Score.bOver;
	APlayerController* PC = bWant ? Round->GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) { Round->Hud->SetTargetTags(Tags); return; }

	// the targets: what's in the air or on the pond, the structure, or the greens played to
	const FOTGTargetGame& G = *RM.Game;
	const TArray<otg::range::FTarget>& Greens = otg::range::Targets();
	TArray<AOTGRangeTargets::FSpot> Spots;
	auto AddSpot = [&](double X, double Z, double Up, int32 Yards) {
		const otg::V3 At = Round->OnGround(X, Z);
		AOTGRangeTargets::FSpot& S = Spots.AddDefaulted_GetRef();
		S.At = FVector2D(X, Z);
		S.Top = FVector(X, At.y + Up, Z);
		S.DistM = Yards / M_TO_YD;
	};
	if (G.UsesTargets()) { if (RM.Targets) Spots = RM.Targets->Spots(); }
	else if (G.IsKnock()) { 
		// (over the top of it, as much as still stands)
		if (RM.Knock && RM.Knock->Num())
			AddSpot(RM.KnockAt.X, RM.KnockAt.Y, FMath::Max(1.0, (RM.Knock->GetComponentsBoundingBox(true).Max.Z - Round->World(Round->OnGround(RM.KnockAt.X, RM.KnockAt.Y)).Z) / 100), RM.Score.TargetYards);
	}
	else if (G.IsTwentyOne()) { for (const otg::range::FTarget& T : Greens) AddSpot(T.X, T.Z, 2.5, T.Yards); }
	else if (!G.IsLong() && Greens.IsValidIndex(RM.TargetIdx)) AddSpot(Greens[RM.TargetIdx].X, Greens[RM.TargetIdx].Z, 2.5, Greens[RM.TargetIdx].Yards);

	const otg::V3 Tee = Round->TeeOf(Round->Hole(), Round->TeeName);
	const FVector2D From(Tee.x, Tee.z), Way(FMath::Sin(Round->Heading), FMath::Cos(Round->Heading));
	Spots.Sort([&](const AOTGRangeTargets::FSpot& A, const AOTGRangeTargets::FSpot& B) { return FVector2D::DistSquared(A.At, From) < FVector2D::DistSquared(B.At, From); });
	// (the one aimed at: the nearest the aim's line, and of those about on it, the nearest its distance)
	auto Far = [&From](const AOTGRangeTargets::FSpot& S) { return S.DistM >= 0 ? S.DistM : FVector2D::Distance(S.At, From); };
	int32 Aimed = INDEX_NONE;
	double Best = 1e18;
	for (int32 i = 0; i < Spots.Num(); i++)
	{
		const FVector2D D = Spots[i].At - From;
		const double Off = FMath::Abs(FVector2D::CrossProduct(D, Way)) + 0.25 * FMath::Abs(D.Size() - Round->AimDist) + (FVector2D::DotProduct(D, Way) < 0 ? 1e6 : 0);
		if (Off < Best) { Best = Off; Aimed = i; }
	}
	if (Aimed != INDEX_NONE && Round->Phase == AOTGRound::EPhase::Ready && (G.UsesTargets() || G.IsTwentyOne()))
	{
		const int32 Yd = FMath::RoundToInt32(Far(Spots[Aimed]) * M_TO_YD);
		if (Yd != RM.Score.TargetYards)
		{
			RM.Score.TargetYards = Yd;
			RM.UpdateRange();
			UpdateHudInfo();
		}
	}

	FVector2D Vp(1, 1);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Vp);
	const FVector2D Local = Round->Hud->GetCachedGeometry().GetLocalSize();
	const double K = Local.X > 1 && Vp.X > 1 ? Local.X / Vp.X : 1.0;
	for (int32 i = 0; i < Spots.Num(); i++)
	{
		const AOTGRangeTargets::FSpot& S = Spots[i];
		FVector2D Px;
		if (!PC->ProjectWorldLocationToScreen(Round->World(otg::V3{ S.Top.X, S.Top.Y, S.Top.Z }), Px, true)) continue;
		SOTGHud::FTargetTag T;
		T.Screen = Px * K;
		if (T.Screen.X < 0 || T.Screen.Y < 0 || T.Screen.X > Local.X || T.Screen.Y > Local.Y) continue;
		T.Yards = Round->Len(Far(S));
		T.bAimed = i == Aimed;
		if (T.bAimed && G.UsesTargets())
			T.Note = (S.UpM > 0 ? otg::units::Height(S.UpM) + TEXT(" up  ·  ") : FString()) + FString::Printf(TEXT("%d points"), S.Points);
		Tags.Add(MoveTemp(T));
	}
	Round->Hud->SetTargetTags(Tags);
}

// The ball in the rough, deep rough or heather, waiting to be hit: the grass hides it, so a tag over it
// says where it is (the HUD's, over everything - a marker in the scene would be hidden as the ball is)
void FOTGRoundHud::UpdateBallTag()
{
	if (!Round->Hud) return;
	// (as the player has it: a ring round the ball, the tag, or nothing - read each frame, it's cheap)
	const FString Marker = otg::prefs::BallMarker();
	auto Off = [this]() { Round->Hud->SetBallTag(false, FVector2D::ZeroVector); Round->Hud->SetBallRing(false, FVector2D::ZeroVector, 0); };
	const otg::Surface L = Round->Lie;
	const bool bLong = L == otg::Surface::Rough || L == otg::Surface::DeepRough || L == otg::Surface::Native;
	// (and down but far from the camera, which drops back to show the pin too: its true size is a speck there)
	const bool bDown = Round->Phase == AOTGRound::EPhase::Resting || (Round->Phase == AOTGRound::EPhase::Flying && Round->Res.hasCarryPoint && Round->AnimT >= Round->Res.carryPoint.t);
	const bool bFar = bDown && !Round->Camera.bFreeView && FVector::Dist(Round->Camera.CamPos, Round->World(Round->BallShown)) > 2000.0;
	const bool bWant = Marker != TEXT("none") && !Round->bMini && !Round->bPaused
		&& (bFar || (bLong && (Round->Phase == AOTGRound::EPhase::Ready || Round->Phase == AOTGRound::EPhase::Resting)));
	APlayerController* PC = bWant ? Round->GetWorld()->GetFirstPlayerController() : nullptr;
	FVector2D Px;
	const FVector Ball = Round->World(bDown ? Round->BallShown : Round->Ball);
	if (!PC || !PC->ProjectWorldLocationToScreen(Ball, Px, true)) { Off(); return; }
	FVector2D Vp(1, 1);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Vp);
	const FVector2D Local = Round->Hud->GetCachedGeometry().GetLocalSize();
	const double K = Local.X > 1 && Vp.X > 1 ? Local.X / Vp.X : 1.0;
	const FVector2D At = Px * K;
	if (At.X < 0 || At.Y < 0 || At.X > Local.X || At.Y > Local.Y) { Off(); return; }
	if (Marker == TEXT("tag")) { Round->Hud->SetBallRing(false, FVector2D::ZeroVector, 0); Round->Hud->SetBallTag(true, At); return; }
	// (the ball's size on the screen: a point its radius off to the camera's side, projected too)
	double R = 0;
	FVector2D Side;
	if (PC->PlayerCameraManager && PC->ProjectWorldLocationToScreen(Ball + PC->PlayerCameraManager->GetCameraRotation().Quaternion().GetRightVector() * 2.135, Side, true))
		R = FVector2D::Distance(Side * K, At);
	Round->Hud->SetBallTag(false, FVector2D::ZeroVector);
	Round->Hud->SetBallRing(true, At, R);
}

void FOTGRoundHud::UpdateMap()
{
	if (!Round->Hud || !Round->Hud->Minimap()) return;
	FOTGMapState S;
	S.bValid = true;
	const otg::V3 P = Round->Pin(), T = Round->TeeOf(Round->Hole(), Round->TeeName), A = Round->AimPoint();
	S.Ball = FVector2D(Round->BallShown.x, Round->BallShown.z);
	S.Pin = FVector2D(P.x, P.z);
	S.Tee = FVector2D(T.x, T.z);
	S.Aim = FVector2D(A.x, A.z);
	// (the aim point's rise or drop from the ball, as the flag's tag gives the pin's)
	S.AimElev = ElevText(A.y - Round->OnGround(Round->BallShown.x, Round->BallShown.z).y, S.AimElevInk);
	S.bOnGreen = Round->OnGreen();
	if (!S.bOnGreen && Round->Phase == AOTGRound::EPhase::Ready && !Round->Replay.bOn) Round->Caddie.Landing(S);
	UpdateGreenEdges(S.Ball, S.Pin);
	S.bGreenEdges = bGreenEdges;
	S.GreenFront = GreenFront;
	S.GreenBack = GreenBack;
	if (!Round->Turns.Game->Single())
	{
		S.Ring = Round->Turns.Game->Sides[Round->Turns.SideIdx].Colour;
		for (int32 i = 0; i < Round->Turns.Game->Sides.Num(); i++)
			if (i != Round->Turns.SideIdx && !Round->Turns.Game->Sides[i].bHoled) S.Others.Emplace(FVector2D(Round->Turns.Game->Sides[i].Ball.x, Round->Turns.Game->Sides[i].Ball.z), Round->Turns.Game->Sides[i].Colour);
	}
	for (const TSharedPtr<SOTGMinimap>& M : Round->Hud->Minimaps()) M->SetState(S);   // (the second screen's too)
}

// The green's front and back as seen from the ball: where the line from the ball to the pin goes onto
// the green and off it again, walked out from the pin both ways (gaps under a metre - a sprinkler
// cut, a mask's speck - don't end it). If the pin isn't on green in the course's surfaces, or the walk
// finds nothing, the nearest and farthest bits of green round the pin instead.
void FOTGRoundHud::UpdateGreenEdges(const FVector2D& Ball, const FVector2D& Pin)
{
	if (Ball.Equals(GreenFor, 0.25) && Pin.Equals(GreenPinFor, 0.05)) return;
	GreenFor = Ball;
	auto IsGreen = [this](const FVector2D& P) { return Round->Course.SurfaceAt(P.X, P.Y) == otg::Surface::Green; };
	if (!Pin.Equals(GreenPinFor, 0.05))
	{
		// (a new pin: the green round it, every metre out to 45 m)
		GreenPinFor = Pin;
		GreenNearPin.Reset();
		for (int32 Y = -45; Y <= 45; Y++)
			for (int32 X = -45; X <= 45; X++)
				if (X * X + Y * Y <= 45 * 45 && IsGreen(Pin + FVector2D(X, Y))) GreenNearPin.Add(Pin + FVector2D(X, Y));
	}
	bGreenEdges = false;
	const double Len = (Pin - Ball).Size();
	if (Len < 1) return;
	const FVector2D U = (Pin - Ball) / Len;
	constexpr double Step = 0.25, Gap = 1.0, Far = 60;
	// (from the pin, along U * Sign, to the last green before a gap; -1 if the pin's spot isn't green)
	auto Walk = [&](double Sign, double Limit) {
		double Last = -1;
		for (double D = 0; D <= Limit; D += Step)
		{
			if (IsGreen(Pin + U * (Sign * D))) Last = D;
			else if (Last < 0 ? D > 2 : D - Last > Gap) break;   // (the pin may sit just off the mask's green: look 2 m)
		}
		return Last;
	};
	const double Front = Walk(-1, FMath::Min(Len, Far)), Back = Walk(1, Far);
	if (Front >= 0 && Back >= 0)
	{
		GreenFront = Pin - U * Front;
		GreenBack = Pin + U * Back;
		bGreenEdges = true;
		return;
	}
	if (GreenNearPin.IsEmpty()) return;
	double Lo = 1e30, Hi = -1;
	for (const FVector2D& G : GreenNearPin)
	{
		const double D = (G - Ball).SizeSquared();
		if (D < Lo) { Lo = D; GreenFront = G; }
		if (D > Hi) { Hi = D; GreenBack = G; }
	}
	bGreenEdges = true;
}

// The wind box: an arrow against the aim (up: helping), its speed and gusts, how it plays, the weather
void FOTGRoundHud::UpdateWindBox()
{
	if (!Round->Hud || !Round->Hud->Wind()) return;
	double Mps, FromDeg;
	Round->HoleWind(Mps, FromDeg);
	const FString Line2 = FString::Printf(TEXT("%s%s  ·  %s%s"), Round->Weather.bLive ? TEXT("Live: ") : TEXT(""), *Round->Weather.Label, *otg::units::Temperature(Round->Weather.TempC), *(Round->Weather.GroundText().IsEmpty() ? FString() : TEXT("  ·  ") + Round->Weather.GroundText()));
	if (Mps <= 0)
	{
		for (const TSharedPtr<SOTGWind>& W : Round->Hud->Winds()) W->Set(0, true, TEXT("Calm"), Line2);
		return;
	}
	// (how it plays: against the aim; the arrow: against the way you're looking, so it stays true in the
	// free view and as the camera turns - FollowViewForWind)
	const double BlowRel = FromDeg + 180 - FMath::RadiansToDegrees(Round->Heading);
	WindDrawnFor = ViewHeading();
	const double ArrowRel = FromDeg + 180 - FMath::RadiansToDegrees(WindDrawnFor);
	const double Along = FMath::Cos(FMath::DegreesToRadians(BlowRel));
	// (golf's words: headwind, tailwind, and across "left to right" or "right to left"; at an angle both)
	const double Side = FMath::Sin(FMath::DegreesToRadians(BlowRel));   // (+: blowing to the right)
	const FString Across = Side > 0 ? TEXT("left to right") : TEXT("right to left");
	const FString Feel = FMath::Abs(Along) < 0.38 ? Across : FMath::Abs(Side) < 0.38 ? FString(Along > 0 ? TEXT("tailwind") : TEXT("headwind"))
		: FString(Along > 0 ? TEXT("tailwind, ") : TEXT("headwind, ")) + Across;
	const FString Gust = Round->Weather.GustMph > Round->Weather.WindMph + 3 ? FString::Printf(TEXT(", gusts %d"), FMath::RoundToInt(otg::units::SpeedValue(Round->Weather.GustMph))) : FString();
	const FString Line1 = FString::Printf(TEXT("%s%s  ·  %s"), *otg::units::Speed(Round->Weather.WindMph), *Gust, *Feel);
	for (const TSharedPtr<SOTGWind>& W : Round->Hud->Winds()) W->Set(ArrowRel, false, Line1, Line2);   // (the second screen's too)
}

double FOTGRoundHud::ViewHeading() const
{
	// (the level's X is the course's east, its Y the course's south)
	if (const APlayerController* PC = Round->GetWorld() ? Round->GetWorld()->GetFirstPlayerController() : nullptr)
		if (PC->PlayerCameraManager)
		{
			const FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector();
			if (FMath::Abs(F.X) + FMath::Abs(F.Y) > 1e-3) return FMath::Atan2(F.X, -F.Y);
		}
	return Round->Heading;
}

void FOTGRoundHud::FollowViewForWind()
{
	if (!Round->Hud || !Round->Hud->Wind()) return;
	if (FMath::Abs(FMath::RadiansToDegrees(FMath::FindDeltaAngleRadians(ViewHeading(), WindDrawnFor))) > 1.0) UpdateWindBox();
}

void FOTGRoundHud::UpdateHudInfo()
{
	UnitsShown = otg::units::Metric() ? 1 : 0;
	if (!Round->Hud || !Round->Data) return;
	if (Round->bRange || Round->RangeMode.Game)
	{
		UpdateWindBox();
		const FClub& RC = Clubs[ClubIndex(Round->Club)];
		// (target practice: the shot, the points so far, the target)
		const FOTGRoundRangeMode& RM = Round->RangeMode;
		if (RM.Game)
		{
			const FOTGTargetScore& S = RM.Score;
			const FString Target = otg::units::Metric() ? otg::units::Distance(S.TargetYards / M_TO_YD) : FString::Printf(TEXT("%d yd"), S.TargetYards);
			if (RM.Game->TakesTurns())
			{
				const int32 Ball = FMath::Min(S.Shot + (Round->Phase == AOTGRound::EPhase::Resting ? 0 : 1), RM.Game->TotalShots());
				const int32 Hitter = Round->Phase == AOTGRound::EPhase::Resting && S.Shot > 0 ? (S.Shot - 1) % RM.Game->NumPlayers() : S.Turn();
				FString L2 = S.bOver ? FString(TEXT("Game over"))
					: RM.Game->NumPlayers() > 1 ? FString::Printf(TEXT("%s  ·  ball %d of %d"), *RM.Game->PlayerName(Hitter), (Ball - 1) / RM.Game->NumPlayers() + 1, RM.Game->Shots)
					: FString::Printf(TEXT("Ball %d of %d"), Ball, RM.Game->Shots);
				if (RM.Game->IsBocce() && !S.bOver) L2 += FString::Printf(TEXT("  ·  end %d"), S.End);
				if (RM.Game->IsTwentyOne() && !S.bOver && S.Totals.IsValidIndex(Hitter)) L2 += FString::Printf(TEXT("  ·  on %d"), S.Totals[Hitter]);
				Round->Hud->SetInfo(RM.Game->Title(), L2, RM.Game->IsTwentyOne() ? FString::Printf(TEXT("%s  ·  green at %s"), RC.Name, *Target) : RM.Game->IsLong()
					? FString::Printf(TEXT("%s  ·  %s"), RC.Name, RM.Game->GridYd > 0 ? *FString::Printf(TEXT("grid %s wide"), *otg::units::Distance(RM.Game->GridYd / M_TO_YD)) : TEXT("no grid"))
					: FString::Printf(TEXT("%s  ·  pin %s"), RC.Name, *Target));
				return;
			}
			const FString Line2 = S.bOver ? FString::Printf(TEXT("Game over  ·  %d points"), S.Points)
				: FString::Printf(TEXT("Shot %d of %d  ·  %d point%s"), FMath::Min(S.Shot + (Round->Phase == AOTGRound::EPhase::Resting ? 0 : 1), RM.Game->Shots), RM.Game->Shots, S.Points, S.Points == 1 ? TEXT("") : TEXT("s"));
			Round->Hud->SetInfo(RM.Game->Title(), Line2, RM.Game->UsesTargets() ? FString::Printf(TEXT("%s  ·  %s at %s"), RC.Name,
				RM.Game->Kind == TEXT("balloons") ? TEXT("balloon") : RM.Game->Kind == TEXT("hoops") ? TEXT("hoop") : TEXT("boat"), *Target)
				: FString::Printf(TEXT("%s  ·  %s %s"), RC.Name, RM.Game->IsKnock() ? TEXT("at") : TEXT("target"), *Target));
			return;
		}
		const FString R2 = Round->Phase == AOTGRound::EPhase::Flying ? FString::Printf(TEXT("Ball %d  ·  on its way"), Round->RangeMode.RangeBalls + 1)
			: Round->Phase == AOTGRound::EPhase::Resting ? FString::Printf(TEXT("Ball %d  ·  a new ball in a moment (Enter: now)"), Round->RangeMode.RangeBalls)
			: FString::Printf(TEXT("Ball %d  ·  on the mat"), Round->RangeMode.RangeBalls + 1);
		Round->Hud->SetInfo(TEXT("Driving range"), R2, FString::Printf(TEXT("%s  ·  aiming at %s"), RC.Name, *Round->Len(Round->AimDist)));
		return;
	}
	const FOTGHole& H = Round->Hole();
	const double D = Round->DistToPin();
	const FString L1 = Round->bMini ? FString::Printf(TEXT("Hole %d  ·  %s  ·  Par %d"), H.Number, *H.Name, H.Par)
		: FString::Printf(TEXT("Hole %d  ·  Par %d  ·  %s"), H.Number, H.Par, *Round->Len(Dist(Round->TeeOf(H, Round->TeeName), Round->Pin())));
	FString L2;
	const FOTGSide& Sd = Round->Turns.Game->Sides[Round->Turns.SideIdx];
	const FString Who = Round->Turns.Game->Single() ? FString() : Round->Turns.Game->SideLabel(Round->Turns.SideIdx) + TEXT("  ·  ");
	if (Round->Phase == AOTGRound::EPhase::Holed || Round->Phase == AOTGRound::EPhase::Done) L2 = FString::Printf(TEXT("%d stroke%s"), Sd.Scores[Round->HoleIndex], Sd.Scores[Round->HoleIndex] == 1 ? TEXT("") : TEXT("s"));
	else if (Round->Phase == AOTGRound::EPhase::Between) L2 = FString::Printf(TEXT("%sholed out"), *Who);
	else if (Round->Phase == AOTGRound::EPhase::Flying) L2 = FString::Printf(TEXT("%sStroke %d  ·  on its way"), *Who, Round->Strokes);
	else if (Round->bMini) L2 = FString::Printf(TEXT("%sStroke %d  ·  %s to the cup"), *Who, Round->Strokes + 1, *Round->Putt(D));
	else L2 = FString::Printf(TEXT("%sStroke %d  ·  %s to the pin"), *Who, Round->Strokes + 1, Round->OnGreen() ? *Round->Putt(D) : *Round->Len(D));
	// (the lie, on its own line in its colour - not in the air, nor after the hole)
	{
		const bool bLie = !Round->bMini && (Round->Phase == AOTGRound::EPhase::Ready || Round->Phase == AOTGRound::EPhase::Resting);
		// (and what it'll do to the shot, while it's being lined up - a putt's not changed by it)
		const bool bFx = bLie && Round->Phase == AOTGRound::EPhase::Ready && !Round->OnGreen() && Round->Club != TEXT("PT");
		FString Fx = bFx ? LieEffectLine(Round->Lie, Round->Club) : FString();
		// (and the slope under it, for the club in hand's usual strike: Sloped lies)
		if (bFx)
		{
			const otg::StanceSlope Sl = Round->StanceNow();
			const FClub& C = Clubs[ClubIndex(Round->Club)];
			const FString Slope = StanceLine(Sl, otg::StanceEffectFor(Sl, C.Vla, C.Spin, Round->HitterLeftHanded()));
			if (!Slope.IsEmpty()) Fx = Fx.IsEmpty() ? Slope : Fx + TEXT("\n") + Slope;
		}
		Round->Hud->SetLie(bLie ? SurfaceDisplay(Round->Lie) : FString(), LieColour(Round->Lie), Fx);
	}
	// (watching a saved shot: what it was)
	if (Round->Replay.bWatch)
	{
		const FOTGShotRecord& P = Round->Replay.Playing;
		UpdateWindBox();
		Round->Hud->SetLie(FString(), FLinearColor::White);
		Round->Hud->SetCaddie(FString(), FString());
		Round->Hud->SetInfo(FString::Printf(TEXT("Hole %d  ·  Par %d"), P.Hole, P.Par),
			FString::Printf(TEXT("%sStroke %d from the %s  ·  %s"), P.Player.IsEmpty() ? TEXT("") : *(P.Player + TEXT("  ·  ")), P.Stroke, *P.Lie.ToLower(), *P.WhenText(false)),
			P.Title.IsEmpty() ? P.Club : P.Club + TEXT("  ·  ") + P.Title);
		return;
	}
	const FClub& C = Clubs[ClubIndex(Round->Club)];
	FString L3 = Round->OnGreen() || Round->Club == TEXT("PT") ? FString(C.Name) : FString::Printf(TEXT("%s  ·  aiming at %s"), C.Name, *Round->Len(Round->AimDist));
	// (putting: how far the aim's off the hole, at the hole - the marker's stick - "at the hole" inside 2 cm)
	if (Round->OnGreen() && !Round->bMini && Round->AimTurn < 0)
	{
		const otg::V3 Pn = Round->Pin();
		const double Off = Round->AimDist * FMath::Sin(FMath::UnwindRadians(Round->Heading - FMath::Atan2(Pn.x - Round->Ball.x, Pn.z - Round->Ball.z)));
		const double A = FMath::Abs(Off);
		const FString By = GreenLen(A);
		L3 += A < 0.02 ? FString(TEXT("  ·  aim at the hole")) : FString::Printf(TEXT("  ·  aim %s %s"), *By, Off > 0 ? TEXT("right") : TEXT("left"));
		// (the hole above or below the ball, and the flat putt it's struck like: here too, as close in the flag's
		// top - and its tag - is off the screen)
		if (Round->Phase == AOTGRound::EPhase::Ready)
		{
			FLinearColor Unused;
			const double Up = Pn.y - Round->Ball.y;
			L3 += TEXT("\n") + PuttElevText(Up, Unused);
			if (const FString Plays = PuttPlaysText(D, Up, FMath::Max(6.0, Round->Stimp() - 1.8 * FMath::Clamp(double(Round->Weather.PlayWet()), -1.0, 1.0))); !Plays.IsEmpty()) L3 += TEXT("  ·  ") + Plays;
		}
	}
	UpdateWindBox();
	Round->Hud->SetInfo(L1, L2, L3);
	PushSecond();
	// (the caddie's club for this shot, under the club picked: while the shot's being lined up)
	{
		const bool bCaddie = Round->Phase == AOTGRound::EPhase::Ready && !Round->Replay.bOn;
		const FOTGCaddieAdvice* A = bCaddie ? &Round->Caddie.Advise() : nullptr;
		Round->Hud->SetCaddie(A && A->bOn ? A->Line1 : FString(), A && A->bOn ? A->Line2 : FString());
	}
	// (players together: everyone, whoever is up ringed - top left; who's winning - on the right)
	{
		TArray<SOTGHud::FPlayerRow> Rows;
		const FOTGGame& G = *Round->Turns.Game;
		if (!G.Single())
			for (int32 i = 0; i < G.Sides.Num(); i++)
			{
				const FOTGSide& S = G.Sides[i];
				const bool bUp = i == Round->Turns.SideIdx && Round->Phase != AOTGRound::EPhase::Done;
				const int32 Played = G.Sides[i].Scores.IsValidIndex(Round->HoleIndex) ? G.Sides[i].Scores[Round->HoleIndex] : -1;
				const int32 Stk = bUp ? Round->Strokes : S.Strokes;
				const bool bIn = S.bHoled || S.bPicked || Played > 0;
				FString Note = S.bHoled || Played > 0 ? FString::Printf(TEXT("holed in %d"), Played > 0 ? Played : Stk)
					: S.bPicked ? FString(TEXT("picked up"))
					: Stk > 0 ? FString::Printf(TEXT("%d stroke%s"), Stk, Stk == 1 ? TEXT("") : TEXT("s")) : FString(TEXT("on the tee"));
				if (!bIn) Note = (bUp ? Round->Turns.ToPin(Round->Ball, Round->Lie) : Round->Turns.ToPin(S.Ball, S.Lie)) + TEXT("  ·  ") + Note;
				Rows.Add({ G.SideLabel(i), Note, S.Colour, bUp });
			}
		// (taking turns: a click on a name makes it that player's turn - AOTGRound::PickTurn)
		TFunction<void(int32)> Pick;
		if (Rows.Num() && !Round->Online.bTogether && Round->Phase != AOTGRound::EPhase::Done && G.F.Shared != TEXT("scramble"))
		{
			TWeakObjectPtr<AOTGRound> Self(Round);
			Pick = [Self](int32 Side) { if (Self.IsValid()) Self->PickTurn(Side); };
		}
		Round->Hud->SetPlayers(Rows, Pick, Round->Turns.UpNext());
	}
	if (!Round->Turns.Game->Single())
	{
		FString Summary;
		Round->Hud->SetStandings(Round->Turns.Game->F.Name, Round->Turns.Game->Standings(Summary), Summary);
	}
}

void FOTGRoundHud::ShowShotData(bool bWithResult)
{
	if (!Round->Hud) return;
	const FOTGShot& S = Round->LastShot;
	const FString L1 = FString::Printf(TEXT("%s  ·  %.1f%s up  ·  %s  ·  %s rpm  ·  axis %s"), *otg::units::Speed(S.SpeedMph, 1), S.VLA, DEG, *Side(S.HLA),
		*FText::AsNumber(FMath::RoundToInt(S.TotalSpin)).ToString(), *Side(S.SpinAxis));
	FString L2;
	// (a putt: played from the green - a replay's, as it was)
	const bool bPuttShot = Round->Replay.bOn || Round->Replay.bWatch ? Round->Replay.Playing.bPutt : Round->Undo && Round->Undo->Lie == otg::Surface::Green;
	if (Round->bHasRes && (Round->bCarryShown || bWithResult))
	{
		const bool bPutt = bPuttShot;
		L2 = bPutt ? FString::Printf(TEXT("Rolled %s"), *Round->Putt(Round->Res.total)) : FString::Printf(TEXT("Carry %s"), *Round->Len(Round->Res.carry));
		if (bWithResult && !bPutt)
		{
			L2 += FString::Printf(TEXT("  ·  Total %s"), *Round->Len(Round->Res.total));
			if (FMath::Abs(Round->Res.offline) >= 0.5) L2 += FString::Printf(TEXT("  ·  %s %s"), *otg::units::Distance(FMath::Abs(Round->Res.offline)), Round->Res.offline > 0 ? TEXT("right") : TEXT("left"));
			L2 += FString::Printf(TEXT("  ·  apex %s"), *otg::units::Height(Round->Res.apex));
		}
	}
	Round->Hud->SetShotData(FString(), FString());
	// the tiles (SOTGHud: which show and where are the player's)
	TMap<FString, FString> V;
	auto Num = [](double X, int32 Places, const TCHAR* Unit) { return FMath::IsFinite(X) ? FString::SanitizeFloat(FMath::RoundToDouble(X * FMath::Pow(10.0, Places)) / FMath::Pow(10.0, Places), Places) + Unit : FString(); };
	auto Rpm = [](double X) { return FText::AsNumber(FMath::RoundToInt(FMath::Abs(X))).ToString() + TEXT(" rpm"); };
	const FOTGClubData& Cl = S.Club;
	V.Add(TEXT("ballspeed"), otg::units::Speed(S.SpeedMph, 1));
	V.Add(TEXT("clubspeed"), Cl.bValid && FMath::IsFinite(Cl.SpeedMph) ? otg::units::Speed(Cl.SpeedMph, 1) : FString());
	{
		double Smash = Cl.bValid ? Cl.SmashFactor : NAN;
		if (!FMath::IsFinite(Smash) && Cl.bValid && FMath::IsFinite(Cl.SpeedMph) && Cl.SpeedMph > 1) Smash = S.SpeedMph / Cl.SpeedMph;
		V.Add(TEXT("smash"), Num(Smash, 2, TEXT("")));
	}
	V.Add(TEXT("launch"), FString::Printf(TEXT("%.1f%s"), S.VLA, DEG));
	V.Add(TEXT("direction"), Side(S.HLA));
	// (Mevo+: the radar's first spin estimate on top, the final spin under it - "…" until it's in)
	if (S.EarlySpin >= 0)
	{
		const FString Final = S.bEarly ? FString(TEXT("…")) : FText::AsNumber(FMath::RoundToInt(S.TotalSpin)).ToString();
		V.Add(TEXT("spin"), FString::Printf(TEXT("%s first\n%s final"), *FText::AsNumber(FMath::RoundToInt(S.EarlySpin)).ToString(), *Final));
	}
	else V.Add(TEXT("spin"), Rpm(S.TotalSpin));
	V.Add(TEXT("backspin"), Rpm(S.BackSpin));
	V.Add(TEXT("sidespin"), FMath::Abs(S.SideSpin) < 1 ? FString(TEXT("0 rpm")) : Rpm(S.SideSpin) + (S.SideSpin > 0 ? TEXT(" R") : TEXT(" L")));
	V.Add(TEXT("axis"), Side(S.SpinAxis));
	V.Add(TEXT("aoa"), Cl.bValid && FMath::IsFinite(Cl.AngleOfAttack) ? FString::Printf(TEXT("%.1f%s %s"), FMath::Abs(Cl.AngleOfAttack), DEG, Cl.AngleOfAttack >= 0 ? TEXT("up") : TEXT("down")) : FString());
	V.Add(TEXT("path"), Cl.bValid && FMath::IsFinite(Cl.Path) ? Side(Cl.Path) : FString());
	V.Add(TEXT("face"), Cl.bValid && FMath::IsFinite(Cl.FaceToTarget) ? Side(Cl.FaceToTarget) : FString());
	V.Add(TEXT("loft"), Cl.bValid ? Num(Cl.Loft, 1, DEG) : FString());
	if (Round->bHasRes && (Round->bCarryShown || bWithResult))
	{
		const bool bPutt = bPuttShot;
		if (bPutt) V.Add(TEXT("total"), Round->Putt(Round->Res.total));
		else
		{
			V.Add(TEXT("carry"), Round->Len(Round->Res.carry));
			if (bWithResult)
			{
				V.Add(TEXT("total"), Round->Len(Round->Res.total));
				const int32 Off = FMath::RoundToInt(otg::units::DistanceValue(FMath::Abs(Round->Res.offline)));
				V.Add(TEXT("offline"), Off == 0 ? otg::units::Distance(0) : FString::Printf(TEXT("%s %s"), *otg::units::Distance(FMath::Abs(Round->Res.offline)), Round->Res.offline > 0 ? TEXT("R") : TEXT("L")));
				V.Add(TEXT("apex"), otg::units::Height(Round->Res.apex));
			}
		}
	}
	(void)L1; (void)L2;
	Round->Hud->SetShotValues(V);
	PushSecond();
}

void FOTGRoundHud::PushSecond()
{
	if (!Round->Hud || Round->bRange || !Round->Turns.Game) return;
	const FOTGGame& G = *Round->Turns.Game;
	const int32 Pi = G.Sides.IsValidIndex(Round->Turns.SideIdx) ? FMath::Max(0, G.Hitter(G.Sides[Round->Turns.SideIdx])) : 0;
	const FOTGRoundHistory& H = Round->History;
	const FString Now = FString::Printf(TEXT("%d|%d|%d|%d|%s|%s"), H.bOn ? 1 : 0, H.Rec.Shots.Num(), H.CurHole, Pi, *Round->Club, *H.Path);
	if (Now == SecondStamp) return;
	SecondStamp = Now;
	FOTGSecondContext C;
	if (H.bOn) C.Live = MakeShared<FOTGHistoryRound>(H.Rec);
	C.LivePath = H.Path;
	C.HoleRec = H.CurHole;
	C.Player = Pi;
	C.CourseId = H.Rec.CourseId;
	C.Club = Round->Club;
	Round->Hud->SetSecondContext(C);
}

void FOTGRoundHud::Banner(const FString& Title, const FString& Small, float Seconds)
{
	if (Round->Hud) Round->Hud->Banner(Title, Small, Seconds);
}

void FOTGRoundHud::Toast(const FString& Text, float Seconds)
{
	if (Round->Hud) Round->Hud->Toast(Text, Seconds);
	UE_LOG(LogOTGRound, Display, TEXT("%s"), *Text);
}

void FOTGRoundHud::ShowScorecard(bool bShow)
{
	Round->bScorecard = bShow;
	if (!Round->Hud) return;
	if (!bShow) return Round->Hud->HideScorecard();
	FOTGCard Card;
	Card.Course = Round->Data->CourseName;
	Card.Format = Round->Turns.Game->Single() ? FString() : Round->Turns.Game->F.Name;
	Card.bFinal = Round->Phase == AOTGRound::EPhase::Done;
	for (int32 i = 0; i < Round->Data->Holes.Num(); i++)
	{
		const FOTGHole& H = Round->Data->Holes[i];
		// (the yardage: these tees to the day's pin, as the HUD has it)
		int32 Yards = 0;
		if (!Round->bMini)
		{
			const FVector* Pn = H.Pins.Find(Round->PinName);
			if (!Pn && H.Pins.Num()) Pn = &H.Pins.CreateConstIterator()->Value;
			const FVector Q = Pn ? *Pn : H.GreenCenter;
			const otg::V3 T = Round->TeeOf(H, Round->TeeName);
			Yards = FMath::RoundToInt(otg::units::DistanceValue(FMath::Sqrt(FMath::Square(T.x - Q.X) + FMath::Square(T.z - Q.Z))));   // (in the units shown)
		}
		Card.Holes.Add(FOTGScoreRow{ H.Number, H.Par, Yards });
	}
	Card.Tee = Round->bMini ? FString() : Round->TeeName + TEXT(" tees");
	// (after holing out, waiting for the next hole: its countdown)
	if (Round->Phase == AOTGRound::EPhase::Holed && !Round->bScorecardAuto)
	{
		TWeakObjectPtr<AOTGRound> Weak(Round);
		Card.SecondsLeft = [Weak]() { return Weak.IsValid() ? float(Weak->PhaseTimer) : 0.f; };
	}
	for (const FOTGSide& S : Round->Turns.Game->Sides) Card.Sides.Add(FOTGCard::FSide{ Round->Turns.Game->Single() ? FString(TEXT("Score")) : S.Name, S.Colour, S.Scores, S.Mulligans });
	if (!Round->Turns.Game->Single()) Card.Standings = Round->Turns.Game->Standings(Card.Summary);
	if (Card.bFinal && !Round->Online.bOn && !Round->bMini && Round->History.Rec.Shots.Num())
	{
		const auto& Rec = Round->History.Rec;
		TWeakObjectPtr<AOTGRound> Weak(Round);
		Card.Actions.Emplace(TEXT("Highlights"), [Weak]() { if (Weak.IsValid()) Weak->WatchHighlights(); });
		for (int32 I=0; I<Rec.Players.Num(); ++I)
		{
			TMap<int32,double> Loss;
			otg::history::ShotsGained(Rec,I,Loss);
			const auto Picks = otg::drills::MissesFor(Rec,Loss);
			if (!Picks.Num()) continue;
			const FString Who = Rec.Players.Num()==1 ? FString(TEXT("my")) : Rec.Players[I].Name + TEXT("'s");
			Card.Actions.Emplace(FString::Printf(TEXT("Practice %s misses (%d x 5)"), *Who, Picks.Num()), [Weak, Picks]() {
				if (auto* R = Weak.Get())
					if (!otg::drills::Open(R->GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>(), MakeShared<FOTGHistoryRound>(R->History.Rec), Picks))
						R->HudView.Toast(TEXT("Course unavailable"), 3.f);
			});
		}
	}
	Round->Hud->ShowScorecard(Card);
}
