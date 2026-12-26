// Showing the round (see OTGRound.h): the ball, the aim marker, the tracer, and the cameras - the hole
// from above the tee, behind the ball at address, following it in flight.

#include "Round/OTGRound.h"
#include "Round/OTGRoundCamera.h"
#include "Tracer/OTGShotTracerComponent.h"
#include "World/OTGRuntimeCourse.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGPrefs.h"
#include "Containers/Ticker.h"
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
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

// ------------------------------------------------------------------ showing it

namespace { constexpr double TeeLiftCm = 3.4; }   // (a teed-up ball's bottom above the ground)

FVector AOTGRound::World(const otg::V3& P) const
{
	return Data->CourseToWorld(FVector(P.x, P.y, P.z));
}

FVector AOTGRound::BallWorld(const otg::V3& P) const
{
	const float K = BallMesh->GetComponentScale().X / 0.0427f;
	// (on the tee spot, before it's hit: sat on the tee)
	const FVector Tee = TeeMesh ? TeeMesh->GetComponentLocation() - FVector(0, 0, 1.5) : FVector::ZeroVector;
	const bool bTeed = TeeMesh && TeeMesh->IsVisible() && FVector::Dist2D(World(P), Tee) < 3.0;
	const FVector At = World(P);
	if (PuttingCup->IsVisible() && FVector::DistSquared2D(At, PuttingCup->GetComponentLocation()) < 5.4 * 5.4)
	{
		// The simulator sinks the ball 3 cm towards the pin centre. Map that
		// drop onto the visible cup and stop the ball alongside the stick.
		// Auto-putts already end 6 cm below the surface.
		const FVector Cup = PuttingCup->GetComponentLocation();
		const double Drop = World(Pin()).Z - At.Z;
		if (Drop > 0 && (Res.result == "holed" || Drop >= 5.9))
		{
			const double T = FMath::Min(Drop / 3.0, 1.0);
			FVector Entry = Camera.ShotFrom - Cup;
			if (Res.result == "holed" && Res.points.size() >= 9)
			{
				const auto& A = Res.points[Res.points.size() - 9]; // before dropIntoCup's eight samples
				Entry = World(otg::V3{A.x, A.y, A.z}) - Cup;
			}
			const FVector Side = Entry.SizeSquared2D() < 0.001 ? FVector::RightVector : Entry.GetSafeNormal2D();
			const double Radius = FMath::Lerp(FMath::Max(FVector::Dist2D(At, Cup), 2.88), 2.88, T);
			return Cup + Side * Radius + FVector(0, 0, FMath::Lerp(2.135 * K, -9.05, T));
		}
	}
	return At + FVector(0, 0, 2.135 * K + (bTeed ? TeeLiftCm : 0.0));
}

void AOTGRound::PlaceBall(const otg::V3& P)
{
	BallShown = P;
	BallMesh->SetWorldLocation(BallWorld(P));
}

void AOTGRound::ShowAim()
{
	const otg::V3 A = AimPoint();
	// (putting: the spot at the hole's distance along the aim, a short stick there and a line to it)
	if (OnGreen())
	{
		AimMesh->SetVisibility(true);
		AimMesh->SetWorldLocation(World(A) + FVector(0, 0, 3));
		AimMesh->SetWorldScale3D(FVector(0.1, 0.1, 0.03));
		ShowPuttAimLine();
		HudView.UpdateHudInfo();
		return;
	}
	if (PuttAimLine) PuttAimLine->ClearInstances();
	const double R = FMath::Max(0.8, AimDist * 0.012); // metres
	AimMesh->SetVisibility(true);
	AimMesh->SetWorldLocation(World(A) + FVector(0, 0, 3));
	AimMesh->SetWorldScale3D(FVector(R * 2, R * 2, 0.03));
	HudView.UpdateHudInfo();
}

void AOTGRound::UpdateTracer(int32 Upto, const FVector& Head)
{
	// The path so far (the level's cm), drawn by the tracer (Plugins/OTGShotTracer) as a ribbon facing the camera
	TArray<FVector> Path;
	const std::vector<otg::PathPoint>& Pts = Res.points;
	if (!Pts.empty() && !TracerFrom(otg::V3{ Pts[0].x, Pts[0].y, Pts[0].z })) { TracerMesh->Clear(); return; }
	if (Res.hasCarryPoint && AnimT >= Res.carryPoint.t)
	{
		// down: drawn once more to where it landed, then left to fade (Tick)
		if (TracerLandedAt >= 0) return;
		int32 C = 0;
		while (C < int32(Pts.size()) && Pts[C].t <= Res.carryPoint.t) C++;
		for (int32 i = 0; i < C; i++) Path.Add(World(otg::V3{ Pts[i].x, Pts[i].y, Pts[i].z }));
		TracerMesh->Draw(Path, World(otg::V3{ Res.carryPoint.x, Res.carryPoint.y, Res.carryPoint.z }), Camera.CamPos);
		TracerLandedAt = RoundTime;
		return;
	}
	for (int32 i = 0; i < Upto && i < int32(Pts.size()); i++) Path.Add(World(otg::V3{ Pts[i].x, Pts[i].y, Pts[i].z }));
	TracerMesh->Draw(Path, Head, Camera.CamPos);
}

bool AOTGRound::TracerFrom(const otg::V3& Start) const
{
	if (bRange || bMini) return true;   // (the range and mini golf: as ever)
	constexpr double NearGreenM = 30.0 / M_TO_YD;   // (30 yards from the pin)
	return Dist(Start, Pin()) > NearGreenM;
}

void AOTGRound::ClearTracer()
{
	TracerMesh->Clear();
	TracerLandedAt = -1;
}

double FOTGRoundCamera::OffsetNow() const { return otg::prefs::BallOffsetFor(Round->Putting()) / 100.0; }

double FOTGRoundCamera::AsideWant() const
{
	return otg::prefs::AimMiddle() && !Round->Replay.bOn && !Round->Replay.bWatch ? OffsetNow() : 0.0;
}

FVector FOTGRoundCamera::EaseLook(const FVector& Look) const
{
	if (Aside == 0 || bChasing || Round->Replay.bOn || Round->AnimT >= 1.2) return Look;
	const FVector D = Look - CamPos;
	const double Left = 1.0 - FMath::SmoothStep(0.0, 1.2, FMath::Max(0.0, Round->AnimT));
	return CamPos + D.RotateAngleAxis(FRotator::NormalizeAxis(AsideYaw - D.Rotation().Yaw) * Left, FVector::UpVector);
}

void FOTGRoundCamera::AddressView(bool bSnap)
{
	ResetLens();
	// Behind the ball, looking along the aim (lower and closer for a putt)
	const FVector B = Round->World(Round->Ball);
	const FVector D(FMath::Sin(Round->Heading), -FMath::Cos(Round->Heading), 0);
	if (Round->OnGreen())
	{
		CamGoal = B - D * 260 + FVector(0, 0, 120);
		CamLook = B + D * 300;
	}
	else
	{
		CamGoal = B - D * 350 + FVector(0, 0, 135);
		CamLook = B + D * 700;
	}
	Aside = AsideWant();
	if (Aside != 0)
	{
		// The aim in the middle of the picture, the ball off to a side: the camera over the other way, turned to
		// the aim. A is how far over puts the ball that share of the width across (its depth in the picture
		// changes with the turn, so by steps). Too near a putt would need a big turn: a point further along
		// the line's used then, the cup a little to the ball's side of the middle
		const double Back = FVector::DotProduct(B - CamGoal, D), Up = CamGoal.Z - B.Z, Ahead = FVector::DotProduct(CamLook - B, D);
		const double Pitch = FMath::Atan2(Up, Back + Ahead), K = FMath::Abs(Aside) * 2 * FMath::Tan(FMath::DegreesToRadians(30.0));
		double A = 0, Turn = 0;
		for (double T = FMath::Max(300.0, Round->AimDist * 100); T < 1e6; T *= 1.25)
		{
			A = Turn = 0;
			for (int32 i = 0; i < 30 && Turn < 1.2; i++)
			{
				const double Depth = (Back * FMath::Cos(Turn) + A * FMath::Sin(Turn)) * FMath::Cos(Pitch) + Up * FMath::Sin(Pitch);
				A = K * Depth * (Back + T) / (T * FMath::Cos(Turn));
				Turn = FMath::Atan2(A, Back + T);
			}
			if (Turn < FMath::DegreesToRadians(20.0)) break;
		}
		const double Side = Aside > 0 ? 1 : -1;
		CamGoal -= FVector::CrossProduct(FVector::UpVector, D) * (A * Side);
		const FVector Face = D.RotateAngleAxis(FMath::RadiansToDegrees(Turn) * Side, FVector::UpVector);
		CamLook = FVector(CamGoal.X, CamGoal.Y, B.Z) + Face * (Back + Ahead);
		AsideYaw = Face.Rotation().Yaw;
	}
	CamSpeed = 2.5f;
	OverviewLeft = 0;
	OrbitCentre = B;
	OrbitGoal = CamGoal;   // (UpdateCamera swings round the ball to it, not across)
	if (bSnap) { CamPos = CamGoal; CamLookNow = CamLook; bShiftSnap = true; }
}

void FOTGRoundCamera::OverviewView()
{
	if (Round->bMini)
	{
		// (the putt-putt: the whole hole - tee, turn and cup - from above behind the tee)
		const FOTGHole& H = Round->Hole();
		FBox Box(ForceInit);
		for (const FVector& Q : H.Path) Box += Round->World(Round->OnGround(Q.X, Q.Z));
		Box += Round->World(Round->Ball);
		const FVector Mid = Box.GetCenter();
		const double L = FMath::Max(Box.GetSize().X, Box.GetSize().Y);
		FVector D = FVector(Mid.X - Round->World(Round->Ball).X, Mid.Y - Round->World(Round->Ball).Y, 0).GetSafeNormal();
		if (D.IsNearlyZero()) D = FVector(FMath::Sin(Round->Heading), -FMath::Cos(Round->Heading), 0);
		CamPos = CamGoal = Mid - D * (L * 0.55 + 200) + FVector(0, 0, L * 0.7 + 280);
		CamLookNow = CamLook = Mid;
		OverviewLeft = 2.8;
		return;
	}
	// The hole from high behind the tee, looking down at where it's aimed, then down to the ball
	const FVector B = Round->World(Round->Ball);
	const FVector D(FMath::Sin(Round->Heading), -FMath::Cos(Round->Heading), 0);
	const double Ahead = FMath::Min(Round->AimDist, 200.0) * 100;
	CamPos = CamGoal = B - D * 2600 + FVector(0, 0, 1800);
	CamLookNow = CamLook = Round->World(Round->OnGround(Round->Ball.x + FMath::Sin(Round->Heading) * Ahead / 100, Round->Ball.z + FMath::Cos(Round->Heading) * Ahead / 100));
	OverviewLeft = 2.8;
}

void FOTGRoundCamera::ResetFlight()
{
	ResetLens();
	const FString Mode = FParse::Param(FCommandLine::Get(), TEXT("drilltest")) ? FString(TEXT("live")) : otg::prefs::CameraGet(TEXT("Coverage"));
	bBroadcast = !Round->bRange && !Round->bMini && (Mode == TEXT("live") || Mode == TEXT("full") || (Mode == TEXT("replays") && Round->Replay.bOn));
	FlightTopZ = ShotFrom.Z;
	PinLean = 0;
	bChasing = false;
	ChaseDir = FVector::ZeroVector;
	ApexAt = -1;
	ChaseSide = 0;
	ChaseSideSign = 0;
	FrameK = 0;
	bFrameSolved = false;
}

double FOTGRoundCamera::HalfViewV() const
{
	FVector2D Vp(16, 9);
	if (UGameViewportClient* GV = Round->GetWorld()->GetGameViewport()) { GV->GetViewportSize(Vp); if (Vp.X < 1 || Vp.Y < 1) Vp = FVector2D(16, 9); }
	return FMath::Atan(FMath::Tan(FMath::DegreesToRadians(30.0)) * Vp.Y / Vp.X);
}

void FOTGRoundCamera::SolveFrame(const FVector& Land, const FVector& Rest, const FVector& LandDir, double Back0, double Height0, double Side)
{
	const double Started = FPlatformTime::Seconds();
	const FVector Foot = Round->World(Round->Pin());
	const FVector PinMid = Foot + FVector(0, 0, 100);
	// (the two no further apart in the picture than this, so both stand clear of its edges)
	const double MaxYaw = 34.0, MaxPitch = FMath::Max(10.0, FMath::RadiansToDegrees(HalfViewV()) * 2 - 9.0);
	auto EyeFor = [&](const FVector& Ball, double Turn, double Back, double Up) {
		const FVector D = LandDir.RotateAngleAxis(Turn, FVector::UpVector);
		return Ball - D * Back + FVector::CrossProduct(FVector::UpVector, D) * Side + FVector(0, 0, Up);
	};
	// how far (degrees) the ball and the pin are past fitting in the picture together
	auto Over = [&](const FVector& Eye, const FVector& Ball) {
		const FRotator A = (Ball - Eye).Rotation(), B = (PinMid - Eye).Rotation();
		return FMath::Max(0.0, FMath::Abs(FRotator::NormalizeAxis(B.Yaw - A.Yaw)) - MaxYaw) + FMath::Max(0.0, FMath::Abs(B.Pitch - A.Pitch) - MaxPitch);
	};
	// a tree's crown (or a bush) at a spot
	std::vector<const otg::Tree*> Near;
	auto InLeaves = [&](const FVector& W) {
		const FVector C = Round->Data->WorldToCourse(W);
		Near.clear();
		Round->Trees.Near(C.X, C.Z, Near);
		for (const otg::Tree* T : Near)
		{
			const double R = FMath::Sqrt(FMath::Square(C.X - T->x) + FMath::Square(C.Z - T->z));
			if (T->cone)
			{
				const double H = C.Y - T->coneBase;
				if (H >= 0 && H < T->coneH && R < T->coneR * (1 - H / T->coneH) + 0.3) return true;
			}
			else if (T->rh > 0 && T->rv > 0 && FMath::Square(R / T->rh) + FMath::Square((C.Y - T->cy) / T->rv) < 1.1) return true;
		}
		return false;
	};
	auto Blocked = [&](const FVector& Eye, const FVector& To, bool& bGround) {
		const double L = FVector::Dist(Eye, To), Step = FMath::Max(200.0, L / 80);
		for (double S = Step; S < L - 150; S += Step)
		{
			const FVector W = Eye + (To - Eye) * (S / L), C = Round->Data->WorldToCourse(W);
			const double G = Round->Course.HeightAt(C.X, C.Z);
			if (FMath::IsFinite(G) && C.Y < G) { bGround = true; return true; }
			if (InLeaves(W)) return true;
		}
		return false;
	};
	// Every place round the ball, the least out of the way first: turning costs a little a degree, dropping
	// back and climbing a little a metre - so one just past the pin is watched from further back, one well
	// past it from its far side, looking back
	struct FTry { double Turn, Back, Up, Cost; };
	TArray<FTry> Tries;
	for (int32 Turn = -180; Turn < 180; Turn += 10)
		for (double B : { 0.0, 6.0, 14.0, 24.0, 36.0, 50.0 })
			for (double U : { 0.0, 2.5, 6.0, 10.0 })
			{
				FTry T{ double(Turn), Back0 + B * 100, Height0 + U * 100, 0 };
				T.Cost = FMath::Abs(Turn) + 2.0 * B + 3.0 * U
					+ 20.0 * FMath::Max(Over(EyeFor(Land, T.Turn, T.Back, T.Up), Land), Over(EyeFor(Rest, T.Turn, T.Back, T.Up), Rest));
				Tries.Add(T);
			}
	Tries.Sort([](const FTry& A, const FTry& B) { return A.Cost < B.Cost; });
	// (then what's in the way: the ball hidden where it stops, the camera in a tree, the pin behind a rise or trees)
	FTry Best = Tries[0];
	double BestCost = 1e30;
	for (const FTry& T : Tries)
	{
		if (T.Cost >= BestCost) break;
		const FVector Eye = EyeFor(Rest, T.Turn, T.Back, T.Up);
		double Cost = T.Cost;
		bool bGround = false;
		if (InLeaves(Eye)) Cost += 50;
		if (Blocked(Eye, Rest + FVector(0, 0, 20), bGround)) Cost += 50;
		bGround = false;
		if (Cost < BestCost && Blocked(Eye, Foot + FVector(0, 0, 170), bGround)) Cost += bGround ? 40 : 25;
		if (Cost < BestCost) { BestCost = Cost; Best = T; }
	}
	FrameTurn = FMath::DegreesToRadians(Best.Turn);
	FrameBack = Best.Back;
	FrameHeight = Best.Up;
	UE_LOG(LogOTGRound, Display, TEXT("The camera at the landing: turned %.0f degrees, %.0f m back, %.1f m up, over by %.1f (%.1f ms)"), Best.Turn, Best.Back / 100, Best.Up / 100,
		FMath::Max(Over(EyeFor(Land, Best.Turn, Best.Back, Best.Up), Land), Over(EyeFor(Rest, Best.Turn, Best.Back, Best.Up), Rest)), (FPlatformTime::Seconds() - Started) * 1000);
}

// (testing, -cameratest: shots played that land short of the pin, past it, wide of it and from the tee, with
// the camera set off at different times; each photographed as it lands and as it stops (camera_<n>_land,
// _rest), and the log says how much of the last 10 m down and the roll had the ball and the pin both in the
// picture. The settings put back after, the game closed)
void FOTGRoundCamera::StartTest()
{
	struct FCase { const TCHAR* What; double Yards; double Aim; const TCHAR* Club; const TCHAR* Start; const TCHAR* Distance; };
	static const TArray<FCase> Cases = {
		{ TEXT("at the pin"), 150, 0, TEXT("I7"), TEXT("top"), TEXT("usual") },
		{ TEXT("25 yards past"), 130, 0, TEXT("I6"), TEXT("top"), TEXT("usual") },
		{ TEXT("60 yards past"), 110, 0, TEXT("I5"), TEXT("top"), TEXT("usual") },
		{ TEXT("wide right"), 150, 12, TEXT("I7"), TEXT("top"), TEXT("usual") },
		{ TEXT("wide left, followed at once"), 150, -18, TEXT("I7"), TEXT("hit"), TEXT("usual") },
		{ TEXT("a chip"), 30, 0, TEXT("SW"), TEXT("top"), TEXT("usual") },
		{ TEXT("a pitch, close"), 70, 4, TEXT("LW"), TEXT("1"), TEXT("close") },
		{ TEXT("from the tee"), 0, 0, TEXT("DR"), TEXT("top"), TEXT("usual") },
		{ TEXT("from the tee, very far"), 0, 8, TEXT("DR"), TEXT("2"), TEXT("veryfar") },
		{ TEXT("followed on its way down"), 170, 5, TEXT("I6"), TEXT("down"), TEXT("usual") },
		{ TEXT("watched from where it was hit"), 150, 0, TEXT("I7"), TEXT("stay"), TEXT("usual") },
	};
	struct FRun { int32 I = 0, Step = 0, Frames = 0, Both = 0, BallOut = 0; double At = 0; bool bLand = false, bRest = false; FString Start, Distance; };
	TSharedRef<FRun> T = MakeShared<FRun>();
	T->At = FPlatformTime::Seconds() + 10;
	T->Start = otg::prefs::CameraGet(TEXT("Start"));
	T->Distance = otg::prefs::CameraGet(TEXT("Distance"));
	TWeakObjectPtr<AOTGRound> Weak(Round);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, T](float) {
		AOTGRound* R = Weak.Get();
		if (!R) return false;
		const double Now = FPlatformTime::Seconds();
		if (Now < T->At) return true;
		auto Photo = [&](const TCHAR* When) { if (GEngine) GEngine->Exec(R->GetWorld(), *FString::Printf(TEXT("OTG.Shot camera_%d_%s"), T->I, When)); };
		if (T->Step == 0)
		{
			if (T->I >= Cases.Num())
			{
				otg::prefs::CameraSet(TEXT("Start"), T->Start);
				otg::prefs::CameraSet(TEXT("Distance"), T->Distance);
				UE_LOG(LogOTGRound, Display, TEXT("cameratest: done"));
				FPlatformMisc::RequestExit(false, TEXT("cameratest"));
				return false;
			}
			if (R->IsHeld()) { T->At = Now + 1; return true; }
			const FCase& C = Cases[T->I];
			R->GoToHoleNow(R->HoleIndex);   // (the hole from the start again: every shot from its tee's line)
			R->Flyover.Stop(true);
			if (C.Yards > 0) R->DropNearPin(C.Yards);
			R->SetClub(C.Club);
			R->AimBy(C.Aim);
			R->Camera.AddressView(true);
			otg::prefs::CameraSet(TEXT("Start"), C.Start);
			otg::prefs::CameraSet(TEXT("Distance"), C.Distance);
			T->Frames = T->Both = T->BallOut = 0;
			T->bLand = T->bRest = false;
			T->Step = 1; T->At = Now + 3;
		}
		else if (T->Step == 1)
		{
			if (R->Phase != AOTGRound::EPhase::Ready) return true;
			R->TestShot();
			T->Step = 2;
		}
		else if (R->Phase == AOTGRound::EPhase::Flying && R->bHasRes)
		{
			const FVector Ball = R->BallMesh->GetComponentLocation();
			const bool bDown = R->Res.hasCarryPoint && R->AnimT >= R->Res.carryPoint.t;
			const FRotator View = (R->Camera.CamLookNow - R->Camera.CamPos).Rotation();
			const double Tx = FMath::Tan(FMath::DegreesToRadians(30.0)), Ty = FMath::Tan(R->Camera.HalfViewV());
			auto In = [&](const FVector& W) { const FVector V = View.UnrotateVector(W - R->Camera.CamPos); return V.X > 0 && FMath::Abs(V.Y / V.X / Tx) < 1 && FMath::Abs(V.Z / V.X / Ty) < 1; };
			const bool bBall = In(Ball), bPin = In(R->PinWorld() + FVector(0, 0, 100));
			if (!bBall) T->BallOut++;
			if (bDown || (R->Camera.ApexAt >= 0 && Ball.Z < R->World(R->Res.rest).Z + 1000)) { T->Frames++; T->Both += bBall && bPin; }
			if (bDown && !T->bLand) { T->bLand = true; Photo(TEXT("land")); }
			if (!R->Res.points.empty() && R->AnimT > R->Res.points.back().t - 0.15 && !T->bRest) { T->bRest = true; Photo(TEXT("rest")); }
		}
		else
		{
			const FCase& C = Cases[T->I];
			UE_LOG(LogOTGRound, Display, TEXT("cameratest %d, %s: ball and pin both in the picture %d of %d frames coming in and rolling; the ball out of it %d frames of the flight; stopped %.0f m from the pin, camera %.0f m from the ball"),
				T->I, C.What, T->Both, T->Frames, T->BallOut, Dist(R->Res.rest, R->Pin()), FVector::Dist(R->Camera.CamPos, R->BallMesh->GetComponentLocation()) / 100);
			T->I++; T->Step = 0; T->At = Now + 1;
		}
		return true;
	}));
}

void FOTGRoundCamera::UpdateCamera(float Dt)
{
	const float K = 1.f - FMath::Exp(-Dt * CamSpeed);
	if (Round->Phase != AOTGRound::EPhase::Flying && CamGoal.Equals(OrbitGoal, 1.0))
	{
		// Turning to a new aim behind the ball: round the ball, the shorter way, keeping the
		// camera's height and distance from it (in a straight line, a big turn cut low across the ball)
		auto Swing = [&](FVector& Now, const FVector& Goal) {
			const FVector A = Now - OrbitCentre, G = Goal - OrbitCentre;
			double Yaw = FMath::Atan2(A.Y, A.X);
			const double YawG = FMath::Atan2(G.Y, G.X);
			Yaw += FMath::FindDeltaAngleRadians(Yaw, YawG) * K;
			const double R = FMath::Lerp(FVector2D(A).Size(), FVector2D(G).Size(), double(K));
			const double Z = FMath::Lerp(A.Z, G.Z, double(K));
			Now = OrbitCentre + FVector(FMath::Cos(Yaw) * R, FMath::Sin(Yaw) * R, Z);
		};
		Swing(CamPos, CamGoal);
		Swing(CamLookNow, CamLook);
	}
	else
	{
		CamPos += (CamGoal - CamPos) * K;
		if (Round->Phase != AOTGRound::EPhase::Flying) CamLookNow += (CamLook - CamLookNow) * K;
	}
	// (never under the ground)
	const FVector C = Round->Data->WorldToCourse(CamPos);
	const double G = Round->Course.HeightAt(C.X, C.Z);
	if (FMath::IsFinite(G))
	{
		// (a metre: lower, following the ball in, it skimmed the grass)
		const double MinZ = Round->Data->CourseToWorld(FVector(C.X, G, C.Z)).Z + (bLow ? 32 : 100);
		if (CamPos.Z < MinZ) CamPos.Z = MinZ;
	}
	// (nor under the water: there's nothing to see down there)
	if (const AOTGRuntimeCourse* RC = CourseOf(Round->GetWorld()))
		CamPos.Z = FMath::Max(CamPos.Z, RC->WaterTopAt(CamPos) + 60);
	if (Cam) Cam->SetActorLocationAndRotation(CamPos, (CamLookNow - CamPos).Rotation());
}

void FOTGRoundCamera::UpdateShift(float Dt)
{
	const bool bReady = Round->Phase == AOTGRound::EPhase::Ready;
	// (views the camera cuts to: the shift goes at once with them; the free view and the chase glide away)
	const bool bCut = Round->Flyover.bOn || Round->Replay.bOn || OverviewLeft > 0 || bCutAway;
	const bool bHere = !bCut && !bFreeView && (bReady || !bChasing);
	// (the setting changed: the view behind the ball again)
	if (bReady && !bCut && !bFreeView && Aside != AsideWant()) AddressView(false);
	const double Want = bHere && !otg::prefs::AimMiddle() ? OffsetNow() : 0.0;
	if (bCut || bShiftSnap) Shift = Want;
	else Shift += (Want - Shift) * (1.0 - FMath::Exp(-Dt * 3.0));
	if (FMath::Abs(Want - Shift) < 1e-4) Shift = Want;
	bShiftSnap = false;
	if (UOTGRoundCameraComponent* C = Cam ? Cast<UOTGRoundCameraComponent>(Cam->GetCameraComponent()) : nullptr) C->Shift = Shift;
}

void FOTGRoundCamera::ResetLens()
{
	bBroadcast = bLow = bCutAway = false;
	if (Cam) Cam->GetCameraComponent()->SetFieldOfView(60.f);
}

// Fixed tripods, tracking the actual ball rather than steering along the recorded
// path. Use the finish of the replay, which may be on another hole entirely.
bool FOTGRoundCamera::Broadcast(const FVector& B, bool bPutt)
{
	if (!bBroadcast || bFreeView || !Cam || Round->AnimT < 0) return false;
	const auto& Res = Round->Res;
	const FVector Rest = Round->World(Res.rest);
	const FVector Axis = (Rest - ShotFrom).GetSafeNormal2D();
	if (Axis.IsNearlyZero()) return false;
	const FVector Side(-Axis.Y, Axis.X, 0);
	const double Length = FVector::Dist2D(Rest, ShotFrom);
	const double T = Round->AnimT;
	const double LandT = Res.hasCarryPoint ? Res.carryPoint.t : 0;
	const bool Sand = Round->Replay.bOn ? Round->Replay.Playing.Lie.Contains(TEXT("sand")) || Round->Replay.Playing.Lie.Contains(TEXT("bunker")) :
		Round->Undo && Round->Undo->Lie == otg::Surface::Sand;
	const bool Close = !Round->Replay.bOn || Round->Replay.Playing.Hole == Round->Hole().Number;
	const FVector Cup = Close ? Round->World(Round->Pin()) : Rest;
	const bool Green = FVector::Dist2D(Cup, Rest) < 1800;
	FVector Eye, Look = B;
	float Fov = 48.f;
	bLow = false;
	if (bPutt)
	{
		// Dolly down the line before cutting to the reverse angle at the cup.
		bLow = true;
		if (Length > 500 && FVector::Dist2D(B, Rest) > 370)
			Eye = B - Axis * 240 + Side * 67 + FVector(0,0,48);
		else
		{
			Eye = Rest + Axis * 210 - Side * 115 + FVector(0,0,42);
			if (FVector::Dist2D(Cup, Rest) < 110) Look = FMath::Lerp(B, Cup, .25);
			Fov = 39;
		}
	}
	else if (Sand && T < .32)
	{
		Eye = ShotFrom - Axis * 185 + Side * 315 + FVector(0,0,112);
		Fov = 54;
	}
	else if (LandT < 1.65 || T >= LandT - .78)
	{
		// Across the flag for an approach. Keep the missed green in frame, too.
		const FVector Anchor = Green ? FMath::Lerp(Rest, Cup, .48) : Rest;
		const double Back = Green ? 1370. : 2050.;
		Eye = Anchor + Axis * Back + Side * (Green ? 780. : 1300.) + FVector(0,0,Green ? 156. : 385.);
		if (Green) Look = FMath::Lerp(B, Cup, .38 * FMath::Clamp(1. - FVector::Dist(B, Cup)/2300., 0., 1.));
		Fov = Green ? 54 : 43;
	}
	else if (T > FMath::Min(.85, LandT * .26))
	{
		// Long lens on a stationary tower off the fairway. Reverse sides on replay.
		Eye = ShotFrom + Axis * (.66 * Length) + Side * (Round->Replay.bOn ? -4600. : 4600.) + FVector(0,0,850);
		Fov = float(FMath::Clamp(33. - FVector::Dist(B, Eye) * .00125, 14., 30.));
	}
	else return false;
	// Anchor to the local terrain and lift the tripod over banks in the sightline.
	auto FloorZ = [&](const FVector& W) {
		const auto Q = Round->Data->WorldToCourse(W);
		const double H = Round->Course.HeightAt(Q.X, Q.Z);
		return FMath::IsFinite(H) ? Round->Data->CourseToWorld(FVector(Q.X,H,Q.Z)).Z : W.Z;
	};
	const double Offset = bPutt ? 44. : Sand && T < .32 ? 112. : LandT >= 1.65 && T < LandT - .78 ? 850. : Green ? 156. : 385.;
	Eye.Z = FloorZ(Eye) + Offset;
	for (int32 I = 1; I < 9; ++I)
	{
		const double K = I / 9.;
		const FVector At = FMath::Lerp(Eye, B, K);
		Eye.Z += FMath::Max(0., FloorZ(At) + 16. * (1.-K) - At.Z) / (1.-K);
	}
	CamGoal = CamPos = Eye;
	CamLookNow = CamLook = Look;
	Cam->GetCameraComponent()->SetFieldOfView(Fov);
	bCutAway = true;
	return true;
}
