// The slope grid on the green (see OTGRound.h; the web version's putting grid, the G key): lines draped
// over the green coloured by its slope, or a heatmap of the whole green, and dots sliding downhill.

#include "Round/OTGRound.h"
#include "World/OTGRuntimeCourse.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGPrefs.h"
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

// ------------------------------------------------------------------ the slope grid (the web version's putting grid)

// On the green, ready to putt (and not turned off): a grid of lines draped over the green, square to
// the putt about a metre apart, each coloured by the slope under it (white flat, under 1%; yellow
// to 2.5%; orange to 4%; red 4% and more), and at every crossing two dots - one on each line - sliding
// downhill along it, faster the steeper that way is, still where it's flat
void FOTGRoundSlopeGrid::UpdateSlopeGrid(float Dt)
{
	const bool bWant = Show != TEXT("off") && Round->Phase == AOTGRound::EPhase::Ready && Round->OnGreen() && !Round->Camera.bFreeView;
	if (!bWant) { HideSlopeGrid(); return; }
	const otg::V3 P = Round->Pin();
	const FVector Key(Round->Ball.x + Round->Ball.z * 1e-3, P.x + P.z * 1e-3, 1);
	if (!GridFor.Equals(Key, 1e-4)) { GridFor = Key; BuildSlopeGrid(); }
	TArray<FTransform> T;
	T.Reserve(Dots.Num());
	for (FOTGRoundSlopeGrid::FGridDot& D : Dots)
	{
		// (a grid square in 5 s on a 1% slope, in 2 s on 3%, no quicker than one in 1.1 s from 6%: real greens
		// are mostly 2 to 4%, and at half a square a second for each 1% nearly every dot raced)
		if (D.Pct > 0) D.Phase = FMath::Fmod(D.Phase + Dt * FMath::Min(0.9, 0.06 + D.Pct * 0.14), 1.0);
		const double Travel = D.Pct > 0 ? D.Phase * GridSpacing : 0;
		const double X = D.X + D.Dx * Travel, Z = D.Z + D.Dz * Travel;
		T.Add(FTransform(FQuat::Identity, Round->World(otg::V3{ X, Round->Course.HeightAt(X, Z) + 0.02, Z }), FVector(0.028)));
	}
	if (GridDots->GetInstanceCount() == T.Num()) GridDots->BatchUpdateInstancesTransforms(0, T, true, true, true);
	else { GridDots->ClearInstances(); GridDots->AddInstances(T, false, true); }
}

void FOTGRoundSlopeGrid::ToggleSlopeGrid()
{
	SetShow(Show == TEXT("grid") ? TEXT("heat") : Show == TEXT("heat") ? TEXT("off") : TEXT("grid"));
	Round->HudView.Toast(Show == TEXT("heat") ? TEXT("Green slopes: heatmap (blue is flat, red is 4% and steeper)") : Show == TEXT("off") ? TEXT("Green slopes: hidden") : TEXT("Green slopes: grid"));
}

void FOTGRoundSlopeGrid::SetShow(const FString& S)
{
	Show = S;
	if (!Round->bMini) otg::prefs::SetGreenSlopes(S);   // (the putt-putt starts without, whatever's picked for the courses)
	GridFor = FVector::ZeroVector;
}

void FOTGRoundSlopeGrid::HideSlopeGrid()
{
	// (the heatmap has no lines, so the dots and it are asked too: or it stayed on when switched off)
	if (GridFor.IsZero() && !GridMesh->GetNumSections() && !HeatMesh->GetNumSections() && !Dots.Num()) return;
	GridFor = FVector::ZeroVector;
	GridMesh->ClearAllMeshSections();
	HeatMesh->ClearAllMeshSections();
	MapHeat(nullptr);
	GridDots->ClearInstances();
	Dots.Reset();
}

// The heatmap's picture on the minimaps (the second screen's too), or none
void FOTGRoundSlopeGrid::MapHeat(UTexture2D* Picture, double X0, double Z1, const FVector2D& SizeM)
{
	if (!Round->Hud) return;
	for (const TSharedPtr<SOTGMinimap>& M : Round->Hud->Minimaps())
		if (M) M->SetHeat(Picture, X0, Z1, SizeM);
}

// The heatmap: the whole green under the ball, coloured smoothly by its slope - blue flat, green at 1.5%,
// yellow 2.5%, orange 3.25%, red 4% and more (the grid's yellow, orange and red, near enough) - see-through,
// fading out over the last quarter metre at the green's edge
void FOTGRoundSlopeGrid::BuildHeatmap()
{
	constexpr double Cell = 0.25;
	constexpr int32 Reach = 240, Side = Reach * 2 + 1;   // (60 m from the ball every way)
	const otg::V3 B = Round->Ball, P = Round->Pin();
	auto XAt = [&](int32 i) { return B.x + (i - Reach) * Cell; };
	auto ZAt = [&](int32 j) { return B.z + (j - Reach) * Cell; };
	auto In = [](int32 i, int32 j) { return i > 0 && j > 0 && i < Side - 1 && j < Side - 1; };
	// the green the ball's on, and the pin's: spreading out from each while it's still green
	TArray<uint8> Seen;   // (0 not looked at, 1 not green, 2 green)
	Seen.SetNumZeroed(Side * Side);
	TArray<FIntPoint> Cells;
	auto Try = [&](int32 i, int32 j) {
		if (!In(i, j) || Seen[j * Side + i]) return;
		const bool bGreen = Round->Course.SurfaceAt(XAt(i), ZAt(j)) == otg::Surface::Green;
		Seen[j * Side + i] = bGreen ? 2 : 1;
		if (bGreen) Cells.Add(FIntPoint(i, j));
	};
	Try(Reach, Reach);
	Try(Reach + FMath::RoundToInt((P.x - B.x) / Cell), Reach + FMath::RoundToInt((P.z - B.z) / Cell));
	for (int32 k = 0; k < Cells.Num(); k++)
	{
		const FIntPoint C = Cells[k];
		Try(C.X + 1, C.Y); Try(C.X - 1, C.Y); Try(C.X, C.Y + 1); Try(C.X, C.Y - 1);
	}
	if (!Cells.Num()) return;
	auto ColourAt = [](double Pct) {
		static const TPair<double, FLinearColor> Stops[] = {
			{ 0.0, FLinearColor(0.02f, 0.10f, 0.85f) }, { 0.75, FLinearColor(0.0f, 0.45f, 0.80f) }, { 1.5, FLinearColor(0.0f, 0.65f, 0.12f) },
			{ 2.5, FLinearColor(0.95f, 0.80f, 0.02f) }, { 3.25, FLinearColor(1.0f, 0.32f, 0.01f) }, { 4.0, FLinearColor(0.85f, 0.02f, 0.01f) } };
		for (int32 i = 1; i < UE_ARRAY_COUNT(Stops); i++)
			if (Pct < Stops[i].Key) return FMath::Lerp(Stops[i - 1].Value, Stops[i].Value, float((Pct - Stops[i - 1].Key) / (Stops[i].Key - Stops[i - 1].Key)));
		return Stops[UE_ARRAY_COUNT(Stops) - 1].Value;
	};
	TArray<FVector> V, N;
	TArray<int32> Tri, At;
	TArray<FLinearColor> Colours;
	At.Init(-1, Side * Side);
	auto Corner = [&](int32 i, int32 j) {
		int32& Id = At[j * Side + i];
		if (Id >= 0) return Id;
		const double X = XAt(i), Z = ZAt(j), e = 0.5;   // (a metre across: the lie of the ground, not its ripples)
		const double Gx = (Round->Course.HeightAt(X + e, Z) - Round->Course.HeightAt(X - e, Z)) / (2 * e);
		const double Gz = (Round->Course.HeightAt(X, Z + e) - Round->Course.HeightAt(X, Z - e)) / (2 * e);
		FLinearColor C = ColourAt(FMath::Sqrt(Gx * Gx + Gz * Gz) * 100.0);
		C.A = Seen[j * Side + i] == 2 ? 1.f : 0.f;
		Id = V.Add(Round->World(otg::V3{ X, Round->Course.HeightAt(X, Z) + 0.010, Z }));
		N.Add(FVector::UpVector);
		Colours.Add(C);
		return Id;
	};
	// (every square with a green corner)
	TSet<FIntPoint> Squares;
	Squares.Reserve(Cells.Num() * 2);
	for (const FIntPoint& C : Cells)
		for (int32 dj = -1; dj <= 0; dj++)
			for (int32 di = -1; di <= 0; di++) Squares.Add(FIntPoint(C.X + di, C.Y + dj));
	for (const FIntPoint& Q : Squares)
	{
		const int32 a = Corner(Q.X, Q.Y), b = Corner(Q.X + 1, Q.Y), c = Corner(Q.X, Q.Y + 1), d = Corner(Q.X + 1, Q.Y + 1);
		Tri.Append({ a, b, c, c, b, d });
	}
	HeatMesh->CreateMeshSection_LinearColor(0, V, Tri, N, {}, Colours, {}, false);
	const FVector Cup = Round->World(P);
	HeatMat->SetVectorParameterValue(TEXT("Cup"), FLinearColor(Cup.X, Cup.Y, Cup.Z, 7.f));   // (left clear round the cup, cm)
	HeatMesh->SetMaterial(0, HeatMat);

	// the same on the minimap: a pixel a corner, north at the top, clear off the green
	FIntPoint Lo(Side, Side), Hi(0, 0);
	for (const FIntPoint& C : Cells) { Lo = Lo.ComponentMin(C); Hi = Hi.ComponentMax(C); }
	Lo -= FIntPoint(1, 1);
	Hi += FIntPoint(1, 1);
	const int32 Wide = Hi.X - Lo.X + 1, High = Hi.Y - Lo.Y + 1;
	TArray<FColor> Px;
	Px.Init(FColor(0, 0, 0, 0), Wide * High);
	for (int32 j = Lo.Y; j <= Hi.Y; j++)
		for (int32 i = Lo.X; i <= Hi.X; i++)
			if (const int32 Id = At[j * Side + i]; Id >= 0) Px[(Hi.Y - j) * Wide + i - Lo.X] = Colours[Id].ToFColor(true);
	if (UTexture2D* Tex = UTexture2D::CreateTransient(Wide, High, PF_B8G8R8A8))
	{
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = Tex->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
		FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Px.GetData(), Px.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
		MapHeat(Tex, XAt(Lo.X) - Cell / 2, ZAt(Hi.Y) + Cell / 2, FVector2D(Wide * Cell, High * Cell));
	}
}

void FOTGRoundSlopeGrid::BuildSlopeGrid()
{
	GridMesh->ClearAllMeshSections();
	HeatMesh->ClearAllMeshSections();
	MapHeat(nullptr);
	GridDots->ClearInstances();
	Dots.Reset();
	// (the heatmap in place of the lines; the dots either way: colour alone doesn't say which way it runs)
	const bool bHeat = Show == TEXT("heat") && HeatMat;
	if (bHeat) BuildHeatmap();
	const otg::V3 P = Round->Pin();
	const double dx = P.x - Round->Ball.x, dz = P.z - Round->Ball.z, Dist = FMath::Max(FMath::Sqrt(dx * dx + dz * dz), 1e-3);
	const double Fx = dx / Dist, Fz = dz / Dist, Rx = Fz, Rz = -Fx;   // along the putt, across it
	const double Half = FMath::Min(16.0, FMath::Max(5.0, Dist * 0.6 + 3));
	const double Cx = (Round->Ball.x + P.x) / 2, Cz = (Round->Ball.z + P.z) / 2;
	GridSpacing = FMath::Min(1.2, FMath::Max(0.6, Half * 2 / 18));
	const double Sp = GridSpacing;
	auto OnGreenAt = [&](double X, double Z) { const otg::Surface S = Round->Course.SurfaceAt(X, Z); return S == otg::Surface::Green || S == otg::Surface::Fringe; };
	// (the slope: % and its downhill way, from the heights a few cm either side)
	auto SlopeAt = [&](double X, double Z, double& Gx, double& Gz) {
		const double e = 0.25;
		Gx = -(Round->Course.HeightAt(X + e, Z) - Round->Course.HeightAt(X - e, Z)) / (2 * e);
		Gz = -(Round->Course.HeightAt(X, Z + e) - Round->Course.HeightAt(X, Z - e)) / (2 * e);
		return FMath::Sqrt(Gx * Gx + Gz * Gz) * 100.0;
	};
	// (white under 1%, yellow to 2.5%, orange to 4%, red from there: red from 2.5% had half of a real green red)
	auto Band = [](double Pct) { return Pct < 1.0 ? 0 : Pct < 2.5 ? 1 : Pct < 4.0 ? 2 : 3; };
	struct FSec { TArray<FVector> V; TArray<int32> Tri; TArray<FVector> N; };
	FSec Secs[4];
	const int32 Steps = FMath::CeilToInt(Half / Sp);
	const double W = 0.006;   // (half a line's width, m)
	for (int32 Dir = 0; Dir < 2 && !bHeat; Dir++)
	{
		const double Ax = Dir ? Rx : Fx, Az = Dir ? Rz : Fz, Bx = Dir ? Fx : Rx, Bz = Dir ? Fz : Rz;
		for (int32 k = -Steps; k <= Steps; k++)
		{
			const double Ox = Cx + Bx * k * Sp, Oz = Cz + Bz * k * Sp;
			bool bPrev = false;
			FVector PrevL, PrevR;
			for (double s = -Half; s <= Half + 1e-6; s += Sp / 4)
			{
				const double X = Ox + Ax * s, Z = Oz + Az * s;
				if (!OnGreenAt(X, Z)) { bPrev = false; continue; }
				const double Y = Round->Course.HeightAt(X, Z) + 0.012;
				const FVector L = Round->World(otg::V3{ X - Bx * W, Y, Z - Bz * W }), R = Round->World(otg::V3{ X + Bx * W, Y, Z + Bz * W });
				if (bPrev)
				{
					double gx, gz;
					FSec& S = Secs[Band(SlopeAt(X, Z, gx, gz))];
					const int32 b = S.V.Num();
					S.V.Append({ PrevL, PrevR, L, R });
					S.N.Append({ FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector });
					// (both faces: whichever way the frame turns them)
					S.Tri.Append({ b, b + 1, b + 2, b + 2, b + 1, b + 3, b, b + 2, b + 1, b + 2, b + 3, b + 1 });
				}
				PrevL = L; PrevR = R; bPrev = true;
			}
		}
	}
	for (int32 i = 0; i < 4; i++)
		if (Secs[i].V.Num())
		{
			GridMesh->CreateMeshSection_LinearColor(i, Secs[i].V, Secs[i].Tri, Secs[i].N, {}, {}, {}, false);
			GridMesh->SetMaterial(i, GridMats[i]);
		}
	// the dots: two at each crossing on the green, one on each of its lines
	for (int32 i = -Steps; i <= Steps; i++)
		for (int32 j = -Steps; j <= Steps; j++)
		{
			const double X = Cx + Fx * i * Sp + Rx * j * Sp, Z = Cz + Fz * i * Sp + Rz * j * Sp;
			if (!OnGreenAt(X, Z)) continue;
			double gx, gz;
			const double Pct = SlopeAt(X, Z, gx, gz), L = FMath::Max(FMath::Sqrt(gx * gx + gz * gz), 1e-9);
			for (int32 Dir = 0; Dir < 2; Dir++)
			{
				const double Ux = Dir ? Rx : Fx, Uz = Dir ? Rz : Fz;
				const double Part = (gx * Ux + gz * Uz) / L, PartPct = Pct * FMath::Abs(Part);
				const double Sx = Ux * FMath::Sign(Part), Sz = Uz * FMath::Sign(Part);
				const bool bMoves = PartPct >= 0.3 && OnGreenAt(X + Sx * Sp, Z + Sz * Sp);
				Dots.Add({ X, Z, Sx, Sz, bMoves ? PartPct : 0.0, FMath::FRand() });
			}
		}
}
