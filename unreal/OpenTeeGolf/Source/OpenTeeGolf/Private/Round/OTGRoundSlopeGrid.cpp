// The slope grid on the green (see OTGRound.h; the web version's putting grid, the G key): lines draped
// over the green coloured by its slope, or a heatmap of the green
// or the fairway too, and dots sliding downhill.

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

// Ready to hit (and not turned off). The grid, on the green: lines draped over it, square to
// the putt about a metre apart, each coloured by the slope under it (white flat, under 1%; yellow
// to 2.5%; orange to 4%; red 4% and more), and at every crossing two dots - one on each line - sliding
// downhill along it, faster the steeper that way is, still where it's flat. The heatmap in place of the
// lines, from anywhere on the hole; the dots with it on a putt. In the free view too, to look the slopes over:
// the grid's then over the whole green, wherever the ball is
void FOTGRoundSlopeGrid::UpdateSlopeGrid(float Dt)
{
	if (const FString S = Wanted(); S != Show) { Show = S; GridFor = FVector::ZeroVector; }
	if (Show == TEXT("off") || Round->bRange || Round->Phase != AOTGRound::EPhase::Ready) { HideSlopeGrid(); return; }
	const otg::V3 P = Round->Pin();
	const bool bHeat = Show != TEXT("grid") && HeatMat;
	if (bHeat)
	{
		const FVector For(P.x, P.z, 1);
		if (!HeatFor.Equals(For, 1e-4))
		{
			HeatFor = For;
			ShowHeat(0);
			HeatMesh->ClearAllMeshSections();
			HeatMade[0] = HeatMade[1] = false;
			HeatPictures[0] = HeatPictures[1] = FHeatPicture();
		}
	}
	ShowHeat(!bHeat ? 0 : Show == TEXT("all") ? 2 : 1);
	const bool bWhole = !bHeat && Round->Camera.bFreeView && !Round->bMini;
	if (!bWhole && !Round->OnGreen()) { ClearPutt(); return; }
	const FVector Key(Round->Ball.x + Round->Ball.z * 1e-3, P.x + P.z * 1e-3, bWhole ? 2 : 1);
	if (!GridFor.Equals(Key, 1e-4)) { GridFor = Key; BuildSlopeGrid(bWhole); }
	TArray<FTransform> T;
	T.Reserve(Dots.Num());
	for (FOTGRoundSlopeGrid::FGridDot& D : Dots)
	{
		// (a grid square in 5 s on a 1% slope, in 2 s on 3%, no quicker than one in 1.1 s from 6%: real greens
		// are mostly 2 to 4%, and at half a square a second for each 1% nearly every dot raced)
		if (D.Pct > 0) D.Phase = FMath::Fmod(D.Phase + Dt * FMath::Min(0.9, 0.06 + D.Pct * 0.14), 1.0);
		const double Travel = D.Pct > 0 ? D.Phase * GridSpacing : 0;
		const double X = D.X + D.Dx * Travel, Z = D.Z + D.Dz * Travel;
		T.Add(FTransform(FQuat::Identity, Round->World(otg::V3{ X, Round->Course.HeightAt(X, Z) + (bWhole ? 0.04 : 0.02), Z }), FVector(bWhole ? 0.07 : 0.028)));
	}
	if (GridDots->GetInstanceCount() == T.Num()) GridDots->BatchUpdateInstancesTransforms(0, T, true, true, true);
	else { GridDots->ClearInstances(); GridDots->AddInstances(T, false, true); }
}

void FOTGRoundSlopeGrid::ToggleSlopeGrid()
{
	// (the grid's on the green for a putt, or for the free view: anywhere else there'd be nothing to see of it)
	const bool bGrid = Round->OnGreen() || Round->Camera.bFreeView;
	FString Now = Wanted();
	if (Now == TEXT("grid") && !bGrid) Now = TEXT("off");
	SetShow(Now == TEXT("off") ? (otg::prefs::HeatFairway() ? TEXT("all") : TEXT("heat")) : Now == TEXT("all") ? TEXT("heat")
		: Now == TEXT("heat") && bGrid ? TEXT("grid") : TEXT("off"));
	Round->HudView.Toast(Show == TEXT("all") ? TEXT("Slopes: fairway and green (blue is flat; red is 12% on the fairway, 4% on the green)")
		: Show == TEXT("heat") ? TEXT("Slopes: green only (blue is flat, red is 4% and steeper)") : Show == TEXT("off") ? TEXT("Slopes: off") : TEXT("Slopes: grid on the green"));
}

void FOTGRoundSlopeGrid::SetShow(const FString& S)
{
	if (Round->OnGreen())
	{
		Putting = S;
		if (S == TEXT("off")) Away = S;   // (turned off on the green: not back at the next tee)
	}
	else Away = S;
	Show = Wanted();
	GridFor = FVector::ZeroVector;
}

FString FOTGRoundSlopeGrid::Wanted() const
{
	FString S = Away;
	if (Round->OnGreen())
	{
		// (the key's pick on a putt; else the heatmap if it was on already; else the setting's)
		if (!Putting.IsEmpty()) S = Putting;
		else if (Away != TEXT("all") && Away != TEXT("heat")) S = otg::prefs::PuttSlopes() == TEXT("heat") ? FString(TEXT("all")) : otg::prefs::PuttSlopes();
	}
	return S == TEXT("all") && !otg::prefs::HeatFairway() ? FString(TEXT("heat")) : S;
}

void FOTGRoundSlopeGrid::HideSlopeGrid()
{
	ShowHeat(0);
	ClearPutt();
}

void FOTGRoundSlopeGrid::ClearPutt()
{
	if (GridFor.IsZero() && !GridMesh->GetNumSections() && !Dots.Num()) return;
	GridFor = FVector::ZeroVector;
	GridMesh->ClearAllMeshSections();
	GridDots->ClearInstances();
	Dots.Reset();
}

// (the heatmap's colours by the slope, % on the green; on the fairway they stand for three times it)
static const TArray<TPair<double, FLinearColor>>& HeatColours()
{
	static const TArray<TPair<double, FLinearColor>> Stops = {
		{ 0.0, FLinearColor(0.02f, 0.10f, 0.85f) }, { 0.75, FLinearColor(0.0f, 0.45f, 0.80f) }, { 1.5, FLinearColor(0.0f, 0.65f, 0.12f) },
		{ 2.5, FLinearColor(0.95f, 0.80f, 0.02f) }, { 3.25, FLinearColor(1.0f, 0.32f, 0.01f) }, { 4.0, FLinearColor(0.85f, 0.02f, 0.01f) } };
	return Stops;
}
constexpr double HeatFairwayTimes = 3.0;

// The heatmap's parts shown, each made the first time it's wanted on a hole and kept: the ground doesn't
// change between shots
void FOTGRoundSlopeGrid::ShowHeat(int32 Parts)
{
	if (Parts > 0)
		if (const float Strength = otg::prefs::HeatStrength(); Strength != StrengthShown)
		{
			StrengthShown = Strength;
			HeatMat->SetScalarParameterValue(TEXT("Opacity"), Strength * Strength);
			if (Round->Hud)
				for (const TSharedPtr<SOTGMinimap>& M : Round->Hud->Minimaps())
					if (M) M->SetHeatStrength(FMath::Clamp(Strength * 1.625f, 0.2f, 1.f));   // (a small map: more of it)
		}
	if (const int32 Key = otg::prefs::HeatKey(); Parts > 0 && Key != KeyShown && Round->Hud)
	{
		KeyShown = Key;
		for (const TSharedPtr<SOTGMinimap>& M : Round->Hud->Minimaps())
			if (M) M->SetHeatKey(Key ? HeatColours() : TArray<TPair<double, FLinearColor>>(), HeatFairwayTimes);
	}
	if (Parts == HeatShown) return;
	HeatShown = Parts;
	for (int32 i = 0; i < 2; i++)
	{
		const bool bOn = i < Parts;
		if (bOn && !HeatMade[i]) { HeatMade[i] = true; BuildHeatmap(i); }
		if (HeatMesh->GetProcMeshSection(i)) HeatMesh->SetMeshSectionVisible(i, bOn);
		const FHeatPicture& H = HeatPictures[i];
		if (Round->Hud)
			for (const TSharedPtr<SOTGMinimap>& M : Round->Hud->Minimaps())
				if (M) M->SetHeat(i, bOn ? H.Tex.Get() : nullptr, H.X0, H.Z1, H.SizeM);
	}
}

// The heatmap: the hole's green (Part 0) or its fairway and fringe (1), coloured smoothly by the slope.
// The green: blue flat, green at 1.5%, yellow 2.5%, orange 3.25%, red 4% and more (the grid's yellow, orange
// and red, near enough). The fairway: three times those, red at 12% - by the green's, most would be red. The fringe goes by the green's.
// See-through, up to the turf's drawn edge: how far inside it each corner is goes to the material in the
// alpha (0.5 on the edge, 0 and 1 half a metre either way), which cuts it there. The ball's own map of the
// surfaces is in half-metre squares: by that the edge came in steps
void FOTGRoundSlopeGrid::BuildHeatmap(int32 Part)
{
	const double Began = FPlatformTime::Seconds();
	const bool bFairway = Part == 1;
	const double Cell = bFairway ? 0.5 : 0.25;
	const otg::V3 P = Round->Pin();
	// (the hole's line, tee to green, and how far from it is still this hole's)
	TArray<FVector2D> Way;
	if (bFairway)
	{
		for (const FVector& Q : Round->Hole().Path) Way.Add(FVector2D(Q.X, Q.Z));
		if (Way.Num() < 2)
		{
			Way.Reset();
			for (const auto& T : Round->Hole().Tees) { Way.Add(FVector2D(T.Value.X, T.Value.Z)); break; }
			for (const FVector& Q : Round->Hole().Aims) Way.Add(FVector2D(Q.X, Q.Z));
		}
	}
	Way.Add(FVector2D(P.x, P.z));
	constexpr double Wide = 60;
	FBox2D Box(ForceInit);
	for (const FVector2D& Q : Way) Box += Q;
	Box = Box.ExpandBy(Wide);
	const int32 Nx = FMath::CeilToInt(Box.GetSize().X / Cell) + 1, Nz = FMath::CeilToInt(Box.GetSize().Y / Cell) + 1;
	if (int64(Nx) * Nz > 16000000) return;   // (no hole's that long)
	auto XAt = [&](int32 i) { return Box.Min.X + i * Cell; };
	auto ZAt = [&](int32 j) { return Box.Min.Y + j * Cell; };
	auto Near = [&](const FVector2D& Q) {
		if (Way.Num() < 2) return true;
		for (int32 k = 1; k < Way.Num(); k++)
			if (FVector2D::DistSquared(Q, FMath::ClosestPointOnSegment2D(Q, Way[k - 1], Way[k])) < Wide * Wide) return true;
		return false;
	};
	// (how far inside the edge, m: the ground's own masks; the surfaces' squares where there are none)
	const AOTGRuntimeCourse* RC = Round->bMini ? nullptr : CourseOf(Round->GetWorld());
	auto InsideAt = [&](double X, double Z) {
		const FVector W = Round->World(otg::V3{ X, 0, Z });
		double Green = 0, Fair = -3, Fringe = -3, Sand = -3;
		if (RC && RC->InsideM(TEXT("green"), W, Green))
		{
			if (!bFairway) return Green;
			RC->InsideM(TEXT("fairway"), W, Fair);
			RC->InsideM(TEXT("fringe"), W, Fringe);
			RC->InsideM(TEXT("bunker"), W, Sand);
			return FMath::Min3(FMath::Max(Fair, Fringe), -Green, -Sand);
		}
		const otg::Surface S = Round->Course.SurfaceAt(X, Z);
		return (bFairway ? S == otg::Surface::Fairway || S == otg::Surface::Fringe : S == otg::Surface::Green) ? 0.25 : -0.25;
	};
	// (whose scale: 1 the green's, 3 the fairway's, from the one to the other across the collar's edge)
	auto ScaleAt = [&](double X, double Z) {
		double Fringe = 0;
		if (!bFairway) return 1.0;
		if (RC && RC->InsideM(TEXT("fringe"), Round->World(otg::V3{ X, 0, Z }), Fringe)) return HeatFairwayTimes - (HeatFairwayTimes - 1) * FMath::Clamp(0.5 + Fringe, 0.0, 1.0);
		return Round->Course.SurfaceAt(X, Z) == otg::Surface::Fairway ? HeatFairwayTimes : 1.0;
	};
	// spreading out from the pin, or from all along the hole's line, while it's still the same turf
	TArray<uint8> Seen;   // (0 not looked at, 1 not it, 2 it)
	Seen.SetNumZeroed(Nx * Nz);
	TArray<FIntPoint> Cells;
	auto Try = [&](int32 i, int32 j) {
		if (i <= 0 || j <= 0 || i >= Nx - 1 || j >= Nz - 1 || Seen[j * Nx + i]) return;
		const bool bIt = InsideAt(XAt(i), ZAt(j)) > 0 && Near(FVector2D(XAt(i), ZAt(j)));
		Seen[j * Nx + i] = bIt ? 2 : 1;
		if (bIt) Cells.Add(FIntPoint(i, j));
	};
	auto TryAt = [&](const FVector2D& Q) { Try(FMath::RoundToInt((Q.X - Box.Min.X) / Cell), FMath::RoundToInt((Q.Y - Box.Min.Y) / Cell)); };
	TryAt(FVector2D(P.x, P.z));
	for (int32 k = 1; k < Way.Num(); k++)
	{
		const FVector2D D = Way[k] - Way[k - 1], U = D.GetSafeNormal(), Across(-U.Y, U.X);
		for (double s = 0; s <= D.Size(); s += 3)
			for (double w = -24; w <= 24; w += 3) TryAt(Way[k - 1] + U * s + Across * w);
	}
	for (int32 k = 0; k < Cells.Num(); k++)
	{
		const FIntPoint C = Cells[k];
		Try(C.X + 1, C.Y); Try(C.X - 1, C.Y); Try(C.X, C.Y + 1); Try(C.X, C.Y - 1);
	}
	if (!Cells.Num()) return;
	auto ColourAt = [](double Pct) {
		const TArray<TPair<double, FLinearColor>>& Stops = HeatColours();
		for (int32 i = 1; i < Stops.Num(); i++)
			if (Pct < Stops[i].Key) return FMath::Lerp(Stops[i - 1].Value, Stops[i].Value, float((Pct - Stops[i - 1].Key) / (Stops[i].Key - Stops[i - 1].Key)));
		return Stops.Last().Value;
	};
	TArray<FVector> V, N;
	TArray<int32> Tri, At;
	TArray<FLinearColor> Colours;
	At.Init(-1, Nx * Nz);
	auto Corner = [&](int32 i, int32 j) {
		int32& Id = At[j * Nx + i];
		if (Id >= 0) return Id;
		const double X = XAt(i), Z = ZAt(j), e = bFairway ? 1.0 : 0.5;   // (the lie of the ground, not its ripples)
		const double Gx = (Round->Course.HeightAt(X + e, Z) - Round->Course.HeightAt(X - e, Z)) / (2 * e);
		const double Gz = (Round->Course.HeightAt(X, Z + e) - Round->Course.HeightAt(X, Z - e)) / (2 * e);
		double Y = Round->Course.HeightAt(X, Z), Pct = FMath::Sqrt(Gx * Gx + Gz * Gz) * 100.0 / ScaleAt(X, Z);
		if (!FMath::IsFinite(Pct)) Pct = 0;   // (the course's very edge)
		if (!FMath::IsFinite(Y)) Y = P.y;
		FLinearColor C = ColourAt(Pct);
		C.A = (Seen[j * Nx + i] & 3) == 2 || Near(FVector2D(X, Z)) ? float(FMath::Clamp(0.5 + InsideAt(X, Z), 0.0, 1.0)) : 0.f;
		Id = V.Add(Round->World(otg::V3{ X, Y + 0.010, Z }));
		N.Add(FVector::UpVector);
		Colours.Add(C);
		return Id;
	};
	// (every square with a corner on it, once: marked at its lowest corner)
	for (const FIntPoint& C : Cells)
		for (int32 dj = -1; dj <= 0; dj++)
			for (int32 di = -1; di <= 0; di++)
			{
				Seen[(C.Y + dj) * Nx + C.X + di] |= 4;
			}
	TArray<FIntPoint> Squares;
	for (int32 j = 0; j < Nz - 1; j++)
		for (int32 i = 0; i < Nx - 1; i++)
			if (uint8& M = Seen[j * Nx + i]; M & 4) { M &= 3; Squares.Add(FIntPoint(i, j)); }
	Tri.Reserve(Squares.Num() * 6);
	for (const FIntPoint& Q : Squares)
	{
		const int32 a = Corner(Q.X, Q.Y), b = Corner(Q.X + 1, Q.Y), c = Corner(Q.X, Q.Y + 1), d = Corner(Q.X + 1, Q.Y + 1);
		Tri.Append({ a, b, c, c, b, d });
	}
	HeatMesh->CreateMeshSection_LinearColor(Part, V, Tri, N, {}, Colours, {}, false);
	const FVector Cup = Round->World(P);
	HeatMat->SetVectorParameterValue(TEXT("Cup"), FLinearColor(Cup.X, Cup.Y, Cup.Z, 7.f));   // (left clear round the cup, cm)
	HeatMesh->SetMaterial(Part, HeatMat);

	// the same for the minimap: a pixel a corner, north at the top, clear off the turf
	FIntPoint Lo(Nx, Nz), Hi(0, 0);
	for (const FIntPoint& C : Cells) { Lo = Lo.ComponentMin(C); Hi = Hi.ComponentMax(C); }
	Lo -= FIntPoint(1, 1);
	Hi += FIntPoint(1, 1);
	const int32 W = Hi.X - Lo.X + 1, H = Hi.Y - Lo.Y + 1;
	TArray<FColor> Px;
	Px.Init(FColor(0, 0, 0, 0), W * H);
	for (int32 j = Lo.Y; j <= Hi.Y; j++)
		for (int32 i = Lo.X; i <= Hi.X; i++)
			if (const int32 Id = At[j * Nx + i]; Id >= 0)
			{
				FLinearColor C = Colours[Id];
				C.A = FMath::Clamp(0.5f + (C.A - 0.5f) / float(Cell), 0.f, 1.f);   // (its edge within a pixel)
				Px[(Hi.Y - j) * W + i - Lo.X] = C.ToFColor(true);
			}
	if (UTexture2D* Tex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8))
	{
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = Tex->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
		FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Px.GetData(), Px.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
		HeatPictures[Part] = { Tex, XAt(Lo.X) - Cell / 2, ZAt(Hi.Y) + Cell / 2, FVector2D(W * Cell, H * Cell) };
	}
	UE_LOG(LogOTGRound, Display, TEXT("Slope heatmap, %s: %d squares in %.0f ms"), bFairway ? TEXT("fairway") : TEXT("green"), Squares.Num(), (FPlatformTime::Seconds() - Began) * 1000);
}

// Round the putt, or over the whole green (to be seen from the air: its lines and dots bigger)
void FOTGRoundSlopeGrid::BuildSlopeGrid(bool bWhole)
{
	GridMesh->ClearAllMeshSections();
	GridDots->ClearInstances();
	Dots.Reset();
	// (the heatmap in place of the lines; the dots either way: colour alone doesn't say which way it runs)
	const bool bHeat = Show != TEXT("grid") && HeatMat;
	const otg::V3 P = Round->Pin();
	const double dx = P.x - Round->Ball.x, dz = P.z - Round->Ball.z, Dist = FMath::Max(FMath::Sqrt(dx * dx + dz * dz), 1e-3);
	const double Fx = dx / Dist, Fz = dz / Dist, Rx = Fz, Rz = -Fx;   // along the putt, across it
	double Half = FMath::Min(16.0, FMath::Max(5.0, Dist * 0.6 + 3));
	double Cx = (Round->Ball.x + P.x) / 2, Cz = (Round->Ball.z + P.z) / 2;
	GridSpacing = FMath::Min(1.2, FMath::Max(0.6, Half * 2 / 18));
	auto OnGreenAt = [&](double X, double Z) { const otg::Surface S = Round->Course.SurfaceAt(X, Z); return S == otg::Surface::Green || S == otg::Surface::Fringe; };
	if (bWhole)
	{
		// (the pin's green and its fringe, a metre at a time out from the pin: its middle, and how far it reaches)
		TArray<FIntPoint> Cells = { FIntPoint(0, 0) };
		TSet<FIntPoint> Seen = { FIntPoint(0, 0) };
		FBox2D Box(ForceInit);
		for (int32 k = 0; k < Cells.Num() && k < 10000; k++)
		{
			const FIntPoint C = Cells[k];
			Box += FVector2D(P.x + C.X, P.z + C.Y);
			for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
			{
				bool bWas = false;
				Seen.Add(C + D, &bWas);
				if (!bWas && OnGreenAt(P.x + C.X + D.X, P.z + C.Y + D.Y)) Cells.Add(C + D);
			}
		}
		const FVector2D Mid = Box.GetCenter();
		Cx = Mid.X; Cz = Mid.Y;
		Half = 5;
		for (const FIntPoint& C : Cells) Half = FMath::Max(Half, FVector2D::Distance(Mid, FVector2D(P.x + C.X, P.z + C.Y)) + 1);
		GridSpacing = FMath::Max(1.2, Half * 2 / 40);   // (a big green's: no more dots than can be moved every frame)
	}
	const double Sp = GridSpacing;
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
	const double W = bWhole ? 0.02 : 0.006, Up = bWhole ? 0.03 : 0.012;   // (half a line's width, and how far over the ground, m)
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
				const double Y = Round->Course.HeightAt(X, Z) + Up;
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
