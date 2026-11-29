// The mountains on the horizon, past the land round the course (OTGCourseFarLand.cpp): the Farcrest
// plugin's eroded mountains (AFarcrestBackdrop), only where the real heights say there are mountains.
//
//  - Where: the real land round the course (farland.json - elevation tiles 80 km across, the course
//    itself lidar) is measured in each direction, 12 to 40 km out, for how high it rises over the
//    course. Where it rises 400 m and more, a range carries on past it: an arc of Farcrest mountains
//    that way, just past the land's corners (58 km and more out, where the real heights end - so none
//    stands in its sea or on its own hills), their feet hidden by its rim. Flat country all round (the
//    Ohio courses, Miami): none. No real land round the course (made-up hills): none - nothing says
//    there are any.
//  - How high: as high as the real land that way rises (a little more: they're further off), so a
//    500 m coastal range has green hills past it and the Rockies have Alpine peaks - not a wall of
//    5 km snow peaks over Monterey Bay.
//  - Which: Alpine peaks in both rows past real land 1500 m and more over the course; wooded ranges
//    in both past 900 m (snow behind a 1300 m coastal range looked wrong); green hills with wooded
//    ranges behind past less.
//  - Every course its own skyline (the seed from its name).
//
// What they cost: Nanite meshes, one instanced component per mesh per arc; no shadows (50 km out,
// past the shadow maps' reach, they'd only draw into them), no ray tracing, no distance fields, no
// collision. Off: otg.FarMountains 0.

#include "World/OTGRuntimeCourse.h"

#include "Course/OTGCourseData.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "FarcrestBackdrop.h"
#include "FarcrestTypes.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Crc.h"
#include "MistwrightTypes.h"
#include "MistwrightVolume.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGMountains, Log, All);

static TAutoConsoleVariable<int32> CVarFarMountains(TEXT("otg.FarMountains"), 1,
	TEXT("The Farcrest mountains on the horizon, where the real land round the course has mountains: 1 on, 0 off (read when a course is built)"));
static TAutoConsoleVariable<float> CVarRangeClouds(TEXT("otg.RangeClouds"), 1.f,
	TEXT("The driving range: the cloud banks round its mountains (x; 0 none - read when the range is built)"));
static TAutoConsoleVariable<float> CVarFarMountainsMin(TEXT("otg.FarMountainsMin"), 400.f,
	TEXT("How high (m) the real land round a course must rise over it, that way, for Farcrest mountains past it (read when a course is built)"));

namespace
{
	UFarcrestMountainSet* MountainSet(const TCHAR* Name)
	{
		// (cooked: DefaultGame.ini's MapsToCook names these sets - they bring their meshes, materials and textures)
		return LoadObject<UFarcrestMountainSet>(nullptr, *FString::Printf(TEXT("/Farcrest/Sets/%s.%s"), Name, Name));
	}

	// A set's mountains' mean summit height at scale 1 (m)
	double SetRelief(const UFarcrestMountainSet* Set)
	{
		double Sum = 0, W = 0;
		for (const FFarcrestMountainEntry& E : Set->Mountains)
			if (E.Mesh && E.Weight > 0) { Sum += E.ReliefMeters * E.Weight; W += E.Weight; }
		return W > 0 ? Sum / W : 1500.0;
	}

	// One arc of Farcrest mountains round At (the level's cm), RingM out (metres), MidDeg its middle
	// (0 east, 90 south) and WidthDeg wide, their summits about TopM over At; null if there are no sets
	AFarcrestBackdrop* SpawnArc(AOTGRuntimeCourse* Course, const FVector& At, int32 Seed, const TCHAR* NearName, const TCHAR* FarName,
		double RingM, double MidDeg, double WidthDeg, double TopM, int32 Rows = 2, float Density = 1.1f)
	{
		UFarcrestMountainSet* Near = MountainSet(NearName);
		if (!Near)
		{
			UE_LOG(LogOTGMountains, Warning, TEXT("Mountains: no Farcrest mountain sets - none on the horizon"));
			return nullptr;
		}
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		AFarcrestBackdrop* B = Course->GetWorld()->SpawnActor<AFarcrestBackdrop>(AFarcrestBackdrop::StaticClass(), FTransform(At), SP);
		if (!B) return nullptr;
		B->MountainSet = Near;
		B->FarRowSet = MountainSet(FarName);
		B->Seed = Seed;
		B->Radius = float(RingM * 100.0);
		B->ArcDirection = float(MidDeg);
		B->ArcAngle = float(FMath::Min(WidthDeg, 360.0));
		B->Rows = Rows;
		B->RowSpacing = 1100000.f;
		B->Density = Density;
		B->RadiusJitter = 0.35f;
		// (as high as asked; the mountains' own heights at scale 1 differ by set)
		const double Want = FMath::Clamp(TopM, 300.0, 4000.0);
		const double U = Want / (SetRelief(Near) * 1.15);
		B->ScaleRange = FVector2D(U * 0.85, U * 1.1);
		B->HeightScaleRange = FVector2D(1.05, 1.25);
		B->FarRowScale = 1.2f;
		B->bCastShadows = false;
		B->Regenerate();
		TArray<UInstancedStaticMeshComponent*> Comps;
		B->GetComponents(Comps);
		for (UInstancedStaticMeshComponent* C : Comps)
		{
			C->SetVisibleInRayTracing(false);
			C->bUseAsOccluder = false;
		}
		return B;
	}
}

void FOTGCourseFarLand::BuildMountains(const FVector2D& CentreM, double RingM, double BaseM, const TArray<double>& Peaks)
{
	for (const TWeakObjectPtr<AFarcrestBackdrop>& M : Mountains) if (M.IsValid()) M->Destroy();
	Mountains.Reset();
	if (CVarFarMountains.GetValueOnGameThread() == 0 || !Course || !Course->GetWorld() || !Course->Data) return;
	const int32 N = MountainSectors;
	if (Peaks.Num() != N)
	{
		UE_LOG(LogOTGMountains, Display, TEXT("Mountains: no real heights round the course - none on the horizon"));
		return;
	}
	const double SectorDeg = 360.0 / N;
	const double MinM = CVarFarMountainsMin.GetValueOnGameThread();
	// (each direction with its neighbours: one high summit makes a range a sector or two wide)
	TArray<double> P;
	P.SetNum(N);
	for (int32 k = 0; k < N; k++) P[k] = FMath::Max3(Peaks[(k + N - 1) % N], Peaks[k], Peaks[(k + 1) % N]);
	const double Highest = FMath::Max(P);
	int32 Start = INDEX_NONE;
	for (int32 k = 0; k < N; k++) if (P[k] < MinM) { Start = k; break; }

	// the high stretches, each an arc of its own
	struct FArc { double Mid = 0, Width = 0, Top = 0; };
	TArray<FArc> Arcs;
	if (Start == INDEX_NONE)
	{
		Arcs.Add({ 0, 360, Highest });   // (mountains all round)
	}
	else
	{
		int32 RunFrom = INDEX_NONE;
		double Top = 0;
		for (int32 s = 1; s <= N; s++)
		{
			const int32 k = (Start + s) % N;
			const bool bHigh = s < N && P[k] >= MinM;
			if (bHigh && RunFrom == INDEX_NONE) { RunFrom = s; Top = 0; }
			if (bHigh) Top = FMath::Max(Top, P[k]);
			if (!bHigh && RunFrom != INDEX_NONE)
			{
				const int32 Len = s - RunFrom;
				// (a single sector is one summit seen past its neighbours: no range)
				if (Len >= 2)
				{
					const double FromDeg = (Start + RunFrom) * SectorDeg;
					Arcs.Add({ FromDeg + Len * SectorDeg * 0.5, Len * SectorDeg + 10.0, Top });
				}
				RunFrom = INDEX_NONE;
			}
		}
	}
	if (!Arcs.Num())
	{
		UE_LOG(LogOTGMountains, Display, TEXT("Mountains: the real land round the course rises %.0f m at most - no mountains on the horizon"), Highest);
		return;
	}

	// (the export's frame - metres, x east, y up, z south - in the level's: cm, X east, Y south, Z up)
	const FVector At = Course->Data->LevelOrigin + FVector(CentreM.X * 100.0, CentreM.Y * 100.0, BaseM * 100.0);
	const int32 Seed = int32(FCrc::StrCrc32(*Course->Data->CourseName) % 999983u) + 1;
	FString Said;
	for (int32 a = 0; a < Arcs.Num(); a++)
	{
		const FArc& Arc = Arcs[a];
		const TCHAR* NearName = Arc.Top >= 1500 ? TEXT("DA_FC_Alpine") : Arc.Top >= 900 ? TEXT("DA_FC_Forest") : TEXT("DA_FC_Hills");
		const TCHAR* FarName = Arc.Top >= 1500 ? TEXT("DA_FC_Alpine") : TEXT("DA_FC_Forest");
		AFarcrestBackdrop* B = SpawnArc(Course, At, Seed + a * 7919, NearName, FarName, RingM, Arc.Mid, Arc.Width, Arc.Top * 1.2);
		if (!B) return;
		Mountains.Add(B);
		Said += FString::Printf(TEXT("%s%.0f deg %.0f wide, %.0f m (%d %s)"), Said.IsEmpty() ? TEXT("") : TEXT("; "), FMath::Fmod(Arc.Mid, 360.0), Arc.Width, Arc.Top, B->GetMountainCount(), NearName);
	}
	UE_LOG(LogOTGMountains, Display, TEXT("Mountains: %d km out, where the real land rises %.0f m and more (0 deg east, 90 south): %s"), FMath::RoundToInt(RingM / 1000), MinM, *Said);
}

// The driving range's mountains: its land is made up (OTGRange.cpp: meadows, woods and foothills rising
// to about 700 m), so nothing to measure - an Alpine range of snowy peaks across the far end, down the
// range, and wooded ranges round the sides and behind, all RangeRingKm out; their feet in a bank of
// cloud (Mistwright: a marched volume per stretch of a ring 9 km out, in front of them - its marched fog
// fades out past about 10 km - a layer 640 m thick across their lower slopes as seen from the tee,
// patchy, drifting a little), as a mountain range is on a still, damp day.
//
// Down the range is north (the range's play frame: z north; the export's: z south): 270 degrees here.
void FOTGCourseFarLand::BuildRangeMountains(const FVector2D& CentreM, double BaseM)
{
	for (const TWeakObjectPtr<AFarcrestBackdrop>& M : Mountains) if (M.IsValid()) M->Destroy();
	Mountains.Reset();
	for (const TWeakObjectPtr<AActor>& A : Clouds) if (A.IsValid()) A->Destroy();
	Clouds.Reset();
	if (CVarFarMountains.GetValueOnGameThread() == 0 || !Course || !Course->GetWorld() || !Course->Data) return;
	constexpr double RingKm = 15.0, CloudKm = 9.0, AheadDeg = 270.0;
	const FVector At = Course->Data->LevelOrigin + FVector(CentreM.X * 100.0, CentreM.Y * 100.0, BaseM * 100.0);
	const int32 Seed = 4271;
	// snowy peaks across the far end (a near row 15 km out, a taller one behind), wooded ranges round the rest
	if (AFarcrestBackdrop* B = SpawnArc(Course, At, Seed, TEXT("DA_FC_Alpine"), TEXT("DA_FC_Alpine"), RingKm * 1000.0, AheadDeg, 150.0, 2100.0, 2, 1.25f)) Mountains.Add(B);
	if (AFarcrestBackdrop* B = SpawnArc(Course, At, Seed + 7919, TEXT("DA_FC_Forest"), TEXT("DA_FC_Alpine"), RingKm * 1000.0 * 0.9, AheadDeg + 180.0, 230.0, 1300.0, 2, 1.f)) Mountains.Add(B);
	UE_LOG(LogOTGMountains, Display, TEXT("Mountains: the range's, %.0f km out - %d snowy peaks ahead, %d wooded behind"), RingKm,
		Mountains.Num() > 0 && Mountains[0].IsValid() ? Mountains[0]->GetMountainCount() : 0, Mountains.Num() > 1 && Mountains[1].IsValid() ? Mountains[1]->GetMountainCount() : 0);

	// ---- the cloud round their feet: a volume for each stretch of the ring, tangent to it
	const float Amount = FMath::Max(0.f, CVarRangeClouds.GetValueOnGameThread());
	if (Amount <= 0) return;
	const UMistwrightPreset* Preset = LoadObject<UMistwrightPreset>(nullptr, TEXT("/Mistwright/Presets/MW_Preset_FogBank.MW_Preset_FogBank"));
	constexpr int32 NumBanks = 9;          // (every 30 degrees, from 120 left of down the range to 120 right)
	constexpr double StepDeg = 30.0;
	// (cm: 9 km out, in front of the mountains and seen against them - Mistwright's marched fog draws
	// nothing much past 10 km: a bank round their own feet, 14 km out, never showed)
	const double R = CloudKm * 100000.0;
	const double HalfAlong = R * FMath::Tan(FMath::DegreesToRadians(StepDeg * 0.5)) * 1.35;   // (overlapping: no gaps)
	// (3 km deep, 450 to 1090 m up: from the tee it lies across the mountains' lower slopes, over the
	// foothills in front - any lower and they hide it)
	const double HalfAcross = 150000.0, HalfUp = 32000.0, Lift = 77000.0;
	for (int32 k = 0; k < NumBanks; k++)
	{
		const double Deg = AheadDeg + (k - (NumBanks - 1) * 0.5) * StepDeg;
		const double Rad = FMath::DegreesToRadians(Deg);
		const FVector Out(FMath::Cos(Rad), FMath::Sin(Rad), 0.0);   // (0 east, 90 south: the level's X, Y)
		const FVector Pos = At + Out * R + FVector(0, 0, Lift);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		SP.bDeferConstruction = true;
		// (X across the ring - out from the tee - and Y along it)
		const FTransform T(Out.Rotation(), Pos);
		AMistwrightVolume* V = Course->GetWorld()->SpawnActor<AMistwrightVolume>(AMistwrightVolume::StaticClass(), T, SP);
		if (!V) continue;
		V->Mode = EMistwrightMode::Marched;
		V->bTerrainShadows = false;
		V->bAutoGatherLights = false;
		V->bHugGround = false;
		V->Extent = FVector(HalfAcross, HalfAlong, HalfUp);
		V->Quality = EMistwrightQuality::Low;   // (far off and soft: few steps do)
		FMistwrightLook L = Preset ? Preset->Look : V->Look;
		L.Density = 0.0025f * Amount;      // (per metre: about 1.6 km to see through - thick where it's thick, the peaks rising out of it)
		L.Color = FLinearColor(0.97f, 0.97f, 1.f);
		L.HeightFade = 0.45f;              // (thicker low down, thinning to its top)
		L.TopSoftness = 0.6f;
		L.EdgeSoftness = 0.45f;
		L.Roundness = 0.9f;
		L.NoiseScale = 220000.f;           // (billows two kilometres across)
		L.Patchiness = 0.7f;
		L.Detail = 0.25f;
		L.Billow = 0.25f;
		L.WindInfluence = 0.15f;
		L.SunScatter = 0.45f;
		V->Look = L;
		V->FinishSpawning(T);
		V->SetLook(L);
		Clouds.Add(V);
	}
	UE_LOG(LogOTGMountains, Display, TEXT("Mountains: %d cloud banks round the range's mountains"), Clouds.Num());
}
