// See OTGRuntimeCourse.h: building the course in order (all at once or a step a frame), its pictures,
// and the frame's work. Each part of the course is in a file of its own: OTGCourseGround.cpp,
// OTGCourseTrees.cpp, OTGCourseWater.cpp (and OTGWater.cpp), OTGCourseFarLand.cpp, OTGCourseProps.cpp,
// OTGCourseGrass.cpp.

#include "World/OTGRuntimeCourse.h"
#include "Async/ParallelFor.h"
#include "App/OTGCartoon.h"
#include "App/OTGVideoMemory.h"

#include "Course/OTGCourseData.h"
#include "Glb/OTGGlb.h"
#include "World/OTGGrass.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Course/OTGTextures.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Misc/Paths.h"
#include "Algo/Sort.h"
#include "EngineUtils.h"
#include "World/OTGKiteDemo.h"
#include "World/OTGPalette.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"
#include "World/OTGModModels.h"
#include "World/OTGScenery.h"

AOTGRuntimeCourse::AOTGRuntimeCourse()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Ground.Course = Water.Course = Trees.Course = FarLand.Course = Props.Course = Turf.Course = Pools.Course = this;
}

void AOTGRuntimeCourse::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	Super::AddReferencedObjects(InThis, Collector);
	AOTGRuntimeCourse* C = CastChecked<AOTGRuntimeCourse>(InThis);
	C->Ground.AddReferencedObjects(Collector);
	C->Water.AddReferencedObjects(Collector);
	C->Trees.AddReferencedObjects(Collector);
	C->Turf.AddReferencedObjects(Collector);
	C->Pools.AddReferencedObjects(Collector);
}

void AOTGRuntimeCourse::Build(UOTGCourseData* D, TFunction<void(float, const FString&)> Progress)
{
	Data = D;
	if (!D) return;
	otg::cartoon::ApplyRendering();   // (the Simple (cartoon) quality's, or back as they were)
	otg::vram::Apply();   // (the Video memory setting's)
	const double T0 = FPlatformTime::Seconds();
	LandCm = (D->HeightSamples - 1) * D->MetresPerSample * 100.0;
	if (Progress) Progress(0.02f, TEXT("The course's pictures"));
	LoadPictures();
	Ground.BuildGround(Progress);
	if (Progress) Progress(0.6f, TEXT("Trees"));
	Trees.BuildTrees();
	if (Progress) Progress(0.75f, TEXT("Water, paths and buildings"));
	Trees.BuildBoulders();
	Water.BuildWater();
	Water.BuildSea();
	FarLand.BuildFarLand();
	Props.BuildHouses();   // (before the props: the export's blocks under Hearthline's houses left out there)
	Props.BuildProps();
	Pools.Build();
	BuildBridges();
	BuildStructures(true);
	FarLand.UpdateForestFloor();
	if (Scenery) Scenery->Build();
	Turf.BuildGrass();
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("%s built in %.1f s"), *D->CourseName, FPlatformTime::Seconds() - T0);
}

static const TCHAR* const GroundStep = TEXT("The ground");   // (BuildInSteps' short steps)

// How much of the loading bar each of BuildInSteps' long steps is, in percent: about its part of the time.
// The ground's short ones share the rest. (Each step counted the same, a big course's 500 ground tiles
// were the whole bar: it stood at 0% through the first step, the longest, and on past it)
static const TPair<const TCHAR*, float> LongSteps[] = {
	{ TEXT("The course's pictures"), 35.f }, { TEXT("The banks and the water's edge"), 5.f }, { TEXT("Trees"), 6.f }, { TEXT("Rocks and water"), 6.f },
	{ TEXT("The land round it"), 7.f }, { TEXT("Houses"), 3.f }, { TEXT("Paths and buildings"), 4.f }, { TEXT("Course details"), 2.f }, { TEXT("Grass"), 2.f } };

static float BarShare(const FString& Step, int32 StepsTotal)
{
	float Rest = 100.f;
	for (const auto& L : LongSteps)
	{
		if (Step == L.Key) return L.Value;
		Rest -= L.Value;
	}
	return Rest / FMath::Max(1, StepsTotal - int32(UE_ARRAY_COUNT(LongSteps)));
}

void AOTGRuntimeCourse::BuildInSteps(UOTGCourseData* D, TFunction<void(float, const FString&)> Progress, TFunction<void()> Done)
{
	Data = D;
	if (!D) { if (Done) Done(); return; }
	otg::cartoon::ApplyRendering();   // (the Simple (cartoon) quality's, or back as they were)
	otg::vram::Apply();   // (the Video memory setting's)
	LandCm = (D->HeightSamples - 1) * D->MetresPerSample * 100.0;
	StepProgress = Progress;
	StepsDone = Done;
	Steps.Add({ TEXT("The course's pictures"), [this]() { LoadPictures(); } });
	Steps.Add({ TEXT("The banks and the water's edge"), [this]() { Ground.PrepareGround(); } });
	// (the ground's tiles: added as steps once its size is known - PrepareGround - so the bar is right)
	const int32 N = D->HeightSamples;
	const int32 Quads = N > 2049 ? 128 : 64, Count = FMath::DivideAndRoundUp(N - 1, Quads), Total = Count * Count;
	// (small batches: a frame each, a tenth of a second or so, so the loading screen's spinner keeps turning
	// on the game's own frames - not worth the loading thread, RunStep, at that size)
	const int32 Batch = Quads > 64 ? 2 : 8;
	for (int32 From = 0; From < Total; From += Batch)
		Steps.Add({ GroundStep, [this, From, Batch, Total]() { Ground.BuildGroundTiles(From, FMath::Min(From + Batch, Total)); } });
	Steps.Add({ TEXT("Trees"), [this]() { Trees.BuildTrees(); } });
	Steps.Add({ TEXT("Rocks and water"), [this]() { Trees.BuildBoulders(); Water.BuildWater(); Water.BuildSea(); } });
	Steps.Add({ TEXT("The land round it"), [this]() { FarLand.BuildFarLand(); } });
	Steps.Add({ TEXT("Houses"), [this]() { Props.BuildHouses(); } });   // (OTGHouses.cpp: before the props - the export's blocks under them left out there)
	Steps.Add({ TEXT("Paths and buildings"), [this]() { Props.BuildProps(); Pools.Build(); BuildBridges(); BuildStructures(true); } });
	// LoadPictures creates the survey in the first queued step.
	Steps.Add({ TEXT("Course details"), [this]() { FarLand.UpdateForestFloor(); if (Scenery) Scenery->Build(); } });
	Steps.Add({ TEXT("Grass"), [this]() { Turf.BuildGrass(); } });
	StepsTotal = Steps.Num();
	if (Progress) Progress(0.f, Steps[0].Key);
}

// The wind's parameter collections, in this level before any grass or tree material that reads them
// is drawn. A level sets up the collections loaded when it opens; one loaded after (in a packaged
// game, the first time the round set the wind) has no place in it, and the first material reading
// it brings the game down ("Failed to find parameter collection buffer" - M_Turf_rough, the tall
// grass). In the editor they're loaded already, so it never showed there.
void AOTGRuntimeCourse::EnsureWindCollections(UWorld* W)
{
	if (!W) return;
	for (const TCHAR* Path : { TEXT("/Game/OpenTeeGolf/Game/MPC_Wind.MPC_Wind"), TEXT("/Game/Fab/MaterialParameterCollection/QMPC_GlobalFoliageActor.QMPC_GlobalFoliageActor"),
		TEXT("/Farcrest/Materials/MPC_Farcrest.MPC_Farcrest") })   // (the Farcrest mountains' snow and wetness: OTGCourseMountains.cpp)
		if (UMaterialParameterCollection* C = LoadObject<UMaterialParameterCollection>(nullptr, Path))
			W->GetParameterCollectionInstance(C);   // (made, and added to the scene, if it isn't there)
}

// The collars round the greens with a smooth outer edge. The export cuts them from the map's metre grid,
// so their outer edge came in steps and notches, half a metre either way (the inner edge's the green's
// own already). Where a green has its collar, the collar's outer edge is redrawn as the green's outline
// pushed out as wide as the course's collars are (their usual width, measured here) - the green's mask a
// distance field, 0.5 on its outline and 1/6 a metre in or out. Where a collar ends (none on the map
// there) it fades out over a metre or so as before. -roughcollars: as exported.
static void SmoothCollars(TMap<FString, otg::FPicture>& Masks, double LandCm, double& OutWidthM, bool& bChanged)
{
	OutWidthM = 0;
	bChanged = false;
	otg::FPicture* G = Masks.Find(TEXT("green"));
	otg::FPicture* F = Masks.Find(TEXT("fringe"));
	if (!G || !F || G->W != F->W || G->H != F->H || G->Channels != 1 || F->Channels != 1 || !G->W || LandCm <= 0) return;
	if (FParse::Param(FCommandLine::Get(), TEXT("roughcollars"))) return;
	const int32 W = G->W, H = G->H;
	const uint8* Gp = G->Pixels.GetData();
	uint8* Fp = F->Pixels.GetData();
	// (a course exported before the collar was brought up to the green - derive-layers.js collarToGreen,
	// 0.40 - has its collar as a metre-grid band blurred thin: under 0.5 all round, so neither collar nor
	// green nor fairway right outside the green, a strip of the rough or first cut there between the green
	// and the fairway-cut ring beyond, and no collar here to measure. Done here as the export now does it:
	// within 1.5 m outside a green the collar at least 1 - the green's field, not over sand or water)
	{
		auto Same = [&](const TCHAR* K) { const otg::FPicture* P = Masks.Find(K); return P && P->W == W && P->H == H && P->Channels == 1 ? P->Pixels.GetData() : nullptr; };
		const uint8* Bp = Same(TEXT("bunker"));
		const uint8* Wp = Same(TEXT("water"));
		int32 Lifted = 0;
		for (int32 q = 0; q < W * H; q++)
		{
			const uint8 g = Gp[q];
			if (g <= 64 || g == 255 || (Bp && Bp[q] >= 128) || (Wp && Wp[q] >= 128)) continue;
			const uint8 V = uint8(255 - g);
			if (V > Fp[q]) { Fp[q] = V; Lifted++; }
		}
		bChanged = Lifted > 0;
		if (Lifted > W * H / 20000) UE_LOG(LogTemp, Display, TEXT("Collars: brought up to the greens (%d pixels)"), Lifted);
	}
	// (the collars' width: where each one's outer edge is, how far out from its green)
	TArray<float> Widths;
	for (int32 j = 1; j + 1 < H; j++)
		for (int32 i = 1; i + 1 < W; i++)
		{
			const int32 q = j * W + i;
			const uint8 g = Gp[q];
			if (Fp[q] < 128 || g == 0 || g >= 115) continue;
			if (Fp[q - 1] >= 128 && Fp[q + 1] >= 128 && Fp[q - W] >= 128 && Fp[q + W] >= 128) continue;
			Widths.Add((0.5f - g / 255.f) * 6.f);
		}
	if (Widths.Num() < 200) return;
	Widths.Sort();
	const float Wm = FMath::Clamp(Widths[Widths.Num() / 2], 0.5f, 2.5f);
	OutWidthM = Wm;
	bChanged = true;
	// (where there's a collar: the map's, spread a metre and a half)
	const double Mpp = LandCm / 100.0 / W;
	const int32 R = FMath::Max(1, FMath::RoundToInt(1.5 / Mpp));
	TArray<float> Row, Have;
	Row.SetNumZeroed(W * H); Have.SetNumZeroed(W * H);
	for (int32 j = 0; j < H; j++)
	{
		int32 Sum = 0;
		const int32 o = j * W;
		for (int32 t = -R; t <= R; t++) Sum += Fp[o + FMath::Clamp(t, 0, W - 1)] >= 128;
		for (int32 i = 0; i < W; i++)
		{
			Row[o + i] = float(Sum);
			Sum += (Fp[o + FMath::Min(W - 1, i + R + 1)] >= 128) - (Fp[o + FMath::Max(0, i - R)] >= 128);
		}
	}
	for (int32 i = 0; i < W; i++)
	{
		float Sum = 0;
		for (int32 t = -R; t <= R; t++) Sum += Row[FMath::Clamp(t, 0, H - 1) * W + i];
		for (int32 j = 0; j < H; j++)
		{
			Have[j * W + i] = Sum;
			Sum += Row[FMath::Min(H - 1, j + R + 1) * W + i] - Row[FMath::Max(0, j - R) * W + i];
		}
	}
	const float Area = float((2 * R + 1) * (2 * R + 1));
	for (int32 q = 0; q < W * H; q++)
	{
		const uint8 g = Gp[q];
		if (g == 0) continue;   // (over 3 m from any green: as it was)
		const float P = FMath::SmoothStep(0.02f, 0.2f, Have[q] / Area);
		if (P <= 0) continue;
		const float Gf = g / 255.f;
		const float Ring = FMath::Min(Gf + Wm / 6.f, 1.f - Gf);   // (0.5 on the green's outline and Wm out from it)
		const float V = FMath::Lerp(Fp[q] / 255.f, Ring, P);
		Fp[q] = uint8(FMath::Clamp(FMath::RoundToInt(V * 255.f), 0, 255));
	}
}

// The bunkers with smooth, rounded edges. The export draws each one from the map's outline, a corner every
// few metres: a straight-sided polygon of sand with pointed corners (Majestic hole 1's, six sides). Each
// bunker's sand blurred just enough to soften corners while keeping bays and fingers,
// cut where it keeps its area. Back to the masks' distance field: 0.5 on the edge,
// 1/6 a metre in or out (a blurred edge is
// the normal curve across it, so its inverse gives the distance). The ball's sand the same: the surfaces'
// cells in or out of the new outline (the old outline's sand, now outside it, takes the turf round it).
// -sharpbunkers: as exported.
namespace
{
	float ErfInv(float X)
	{
		// (Giles' single-precision approximation)
		float W = -FMath::Loge((1.f - X) * (1.f + X)), P;
		if (W < 5.f)
		{
			W -= 2.5f;
			P = 2.81022636e-08f; P = 3.43273939e-07f + P * W; P = -3.5233877e-06f + P * W; P = -4.39150654e-06f + P * W; P = 0.00021858087f + P * W;
			P = -0.00125372503f + P * W; P = -0.00417768164f + P * W; P = 0.246640727f + P * W; P = 1.50140941f + P * W;
		}
		else
		{
			W = FMath::Sqrt(W) - 3.f;
			P = -0.000200214257f; P = 0.000100950558f + P * W; P = 0.00134934322f + P * W; P = -0.00367342844f + P * W; P = 0.00573950773f + P * W;
			P = -0.0076224613f + P * W; P = 0.00943887047f + P * W; P = 1.00167406f + P * W; P = 2.83297682f + P * W;
		}
		return P * X;
	}
	float Probit(float P) { return UE_SQRT_2 * ErfInv(2.f * FMath::Clamp(P, 1e-6f, 1.f - 1e-6f) - 1.f); }

}

// Straight seams across the surface masks healed. The course editor's quick update (OTGQuickUpdate.cpp)
// draws the masks again only in boxes round what changed, and where a box's edge cut through a green whose
// outline there differed from the export's, the green's edge stepped at the box's edge - its collar with a
// notch of rough in it, a dark crease where they met (Majestic hole 1's, 1.2 m). Found as a run of pixels
// along a row or column where a mask jumps further than a distance field can from one pixel to the next;
// there, across 3 m either side of it, each side's field carried on over the seam and the two crossfaded,
// so the outline runs from one to the other smoothly. -keepseams: as they are.
static int32 HealSeams(TMap<FString, otg::FPicture>& Masks)
{
	if (FParse::Param(FCommandLine::Get(), TEXT("keepseams"))) return 0;
	const TCHAR* Look[] = { TEXT("green"), TEXT("fairway"), TEXT("tee"), TEXT("bunker"), TEXT("rough") };
	const TCHAR* Mend[] = { TEXT("green"), TEXT("fringe"), TEXT("fairway"), TEXT("tee"), TEXT("bunker"), TEXT("rough") };
	const otg::FPicture* G = Masks.Find(TEXT("green"));
	if (!G || !G->W || G->Channels != 1) return 0;
	const int32 W = G->W, H = G->H;
	auto Ok = [&](const otg::FPicture* P) { return P && P->W == W && P->H == H && P->Channels == 1 && P->Pixels.Num() >= W * H; };
	// (a distance field changes 6 m over 255 - under 25 a pixel at half a metre; the seams jump 60 and more)
	constexpr int32 Jump = 45, Run = 3, Band = 6, Pad = 8;
	int32 Healed = 0;
	for (int32 Axis = 0; Axis < 2; Axis++)
	{
		// (Axis 0: a seam between rows r and r+1, along x; 1: between columns, along y)
		const int32 Along = Axis == 0 ? W : H, Across = Axis == 0 ? H : W;
		auto Index = [&](int32 a, int32 c) { return Axis == 0 ? c * W + a : a * W + c; };
		TArray<uint8> Marked;
		for (int32 r = Band + 2; r + Band + 3 < Across; r++)
		{
			Marked.Init(0, Along);
			bool bAny = false;
			for (int32 a = 0; a < Along; a++)
				for (const TCHAR* K : Look)
				{
					const otg::FPicture* P = Masks.Find(K);
					if (!Ok(P)) continue;
					if (FMath::Abs(int32(P->Pixels[Index(a, r)]) - int32(P->Pixels[Index(a, r + 1)])) > Jump) { Marked[a] = 1; bAny = true; break; }
				}
			if (!bAny) continue;
			// (runs of Run or more, widened by Pad either way)
			TArray<FIntPoint> Spans;
			for (int32 a = 0; a < Along;)
			{
				if (!Marked[a]) { a++; continue; }
				int32 b = a;
				while (b < Along && Marked[b]) b++;
				if (b - a >= Run) Spans.Add(FIntPoint(FMath::Max(0, a - Pad), FMath::Min(Along - 1, b - 1 + Pad)));
				a = b;
			}
			for (const FIntPoint& Sp : Spans)
			{
				for (const TCHAR* K : Mend)
				{
					otg::FPicture* P = Masks.Find(K);
					if (!Ok(P)) continue;
					for (int32 a = Sp.X; a <= Sp.Y; a++)
					{
						auto V = [&](int32 c) { return float(P->Pixels[Index(a, c)]); };
						// (each side's field carried on straight over the seam, from its last two pixels' slope)
						const float Top = V(r), TopSlope = FMath::Clamp((V(r) - V(r - 2)) * 0.5f, -25.f, 25.f);
						const float Bot = V(r + 1), BotSlope = FMath::Clamp((V(r + 3) - V(r + 1)) * 0.5f, -25.f, 25.f);
						float Out[2 * Band + 2];
						for (int32 k = 0; k < 2 * Band + 2; k++)
						{
							const int32 c = r - Band + k;
							const float A = c <= r ? V(c) : Top + TopSlope * (c - r);
							const float B = c >= r + 1 ? V(c) : Bot + BotSlope * (c - r - 1);
							const float T = FMath::SmoothStep(0.f, 1.f, (k + 0.5f) / (2 * Band + 2));
							Out[k] = FMath::Clamp(FMath::Lerp(A, B, T), 0.f, 255.f);
						}
						for (int32 k = 0; k < 2 * Band + 2; k++) P->Pixels[Index(a, r - Band + k)] = uint8(FMath::RoundToInt32(Out[k]));
					}
				}
				Healed++;
				UE_LOG(LogTemp, Display, TEXT("Masks: a seam healed between %s %d and %d, %s %d to %d"), Axis == 0 ? TEXT("rows") : TEXT("columns"), r, r + 1, Axis == 0 ? TEXT("columns") : TEXT("rows"), Sp.X, Sp.Y);
			}
		}
	}
	if (Healed) UE_LOG(LogTemp, Display, TEXT("Masks: %d seams from the quick update's boxes healed"), Healed);
	return Healed;
}

namespace
{
	// Fit a plane to the turf just outside a bunker. Compare the sand with that
	// local grade so even on a hillside we only supply the missing hollow.
	struct FBunkerRim
	{
		FVector Sum = FVector::ZeroVector;
		double XX = 0, XY = 0, YY = 0, XZ = 0, YZ = 0;
		int32 Count = 0;

		void Add(FVector P)
		{
			Sum += P;
			XX += P.X * P.X; XY += P.X * P.Y; YY += P.Y * P.Y;
			XZ += P.X * P.Z; YZ += P.Y * P.Z;
			Count++;
		}

		bool Fit(FVector& Mean, FVector2D& Grade) const
		{
			if (Count < 6) return false;
			Mean = Sum / Count;
			const double A = XX - Sum.X * Mean.X, B = XY - Sum.X * Mean.Y, C = YY - Sum.Y * Mean.Y;
			const double U = XZ - Sum.X * Mean.Z, V = YZ - Sum.Y * Mean.Z;
			const double Det = A * C - B * B;
			if (Det < 1.e-4) return false;
			Grade = FVector2D(C * U - B * V, A * V - B * U) / Det;
			return Grade.SizeSquared() < 0.35 * 0.35;
		}
	};
}

static bool RoundBunkers(TMap<FString, otg::FPicture>& Masks, double LandCm, UOTGCourseData* D)
{
	otg::FPicture* B = Masks.Find(TEXT("bunker"));
	if (!B || !B->W || B->Channels != 1 || B->Pixels.Num() < B->W * B->H || LandCm <= 0) return false;
	if (FParse::Param(FCommandLine::Get(), TEXT("sharpbunkers"))) return false;
	const double T0 = FPlatformTime::Seconds();
	const int32 W = B->W, H = B->H;
	const double Mpp = LandCm / 100.0 / W;
	const TArray<uint8> Old = B->Pixels;
	auto Dist = [&](uint8 V) { return (V / 255.f - 0.5f) * 6.f; };   // (metres in, - out)
	// (each bunker: its pixels, joined corner to corner)
	TArray<int32> Label;
	Label.SetNumZeroed(W * H);
	struct FOne { FIntRect Box; int32 Area = 0; float Inner = 0; float Sigma = 0; int32 Pad = 0; };
	TArray<FOne> Ones;
	TArray<int32> Stack;
	for (int32 q0 = 0; q0 < W * H; q0++)
	{
		if (Old[q0] < 128 || Label[q0]) continue;
		FOne O;
		O.Box = FIntRect(q0 % W, q0 / W, q0 % W, q0 / W);
		const int32 Id = Ones.Num() + 1;
		Label[q0] = Id;
		Stack.Reset();
		Stack.Add(q0);
		while (Stack.Num())
		{
			const int32 q = Stack.Pop(EAllowShrinking::No);
			const int32 i = q % W, j = q / W;
			O.Area++;
			O.Inner = FMath::Max(O.Inner, Dist(Old[q]));
			O.Box.Min = O.Box.Min.ComponentMin(FIntPoint(i, j));
			O.Box.Max = O.Box.Max.ComponentMax(FIntPoint(i, j));
			for (int32 dj = -1; dj <= 1; dj++)
				for (int32 di = -1; di <= 1; di++)
				{
					const int32 x = i + di, y = j + dj;
					if (x < 0 || y < 0 || x >= W || y >= H) continue;
					const int32 n = y * W + x;
					if (Old[n] >= 128 && !Label[n]) { Label[n] = Id; Stack.Add(n); }
				}
		}
		const double Across = FMath::Sqrt(O.Area * Mpp * Mpp);
		O.Sigma = FMath::Clamp(float(0.12 * Across), 0.65f, FMath::Clamp(O.Inner, 0.65f, 1.8f));
		O.Pad = FMath::CeilToInt32(3.0 * O.Sigma / Mpp) + FMath::CeilToInt32(3.5 / Mpp);
		O.Box.Min = (O.Box.Min - FIntPoint(O.Pad)).ComponentMax(FIntPoint(0));
		O.Box.Max = (O.Box.Max + FIntPoint(O.Pad)).ComponentMin(FIntPoint(W - 1, H - 1));
		Ones.Add(O);
	}
	if (!Ones.Num()) return false;
	// (drawn afresh round each: nothing, then each one's own field, the higher where two meet)
	for (const FOne& O : Ones)
		for (int32 j = O.Box.Min.Y; j <= O.Box.Max.Y; j++)
			FMemory::Memzero(&B->Pixels[j * W + O.Box.Min.X], O.Box.Max.X - O.Box.Min.X + 1);
	TArray<float> Ind, Tmp, Vals;
	for (int32 k = 0; k < Ones.Num(); k++)
	{
		const FOne& O = Ones[k];
		const int32 Id = k + 1, BW = O.Box.Width() + 1, BH = O.Box.Height() + 1;
		// (its sand, the edge's pixels part-covered as the field has them; another bunker's left out)
		Ind.SetNumUninitialized(BW * BH);
		float Sum = 0;
		for (int32 j = 0; j < BH; j++)
			for (int32 i = 0; i < BW; i++)
			{
				const int32 q = (O.Box.Min.Y + j) * W + O.Box.Min.X + i;
				const float V = (Label[q] == Id || Label[q] <= 0) ? FMath::Clamp(float(Dist(Old[q]) / Mpp + 0.5), 0.f, 1.f) : 0.f;
				Ind[j * BW + i] = V;
				Sum += V;
			}
		// (blurred: across, then down)
		const float Sp = float(O.Sigma / Mpp);
		const int32 R = FMath::CeilToInt32(3.f * Sp);
		TArray<float> K;
		K.SetNumUninitialized(2 * R + 1);
		float Ks = 0;
		for (int32 t = -R; t <= R; t++) { K[t + R] = FMath::Exp(-0.5f * t * t / (Sp * Sp)); Ks += K[t + R]; }
		for (float& V : K) V /= Ks;
		Tmp.SetNumZeroed(BW * BH);
		for (int32 j = 0; j < BH; j++)
			for (int32 i = 0; i < BW; i++)
			{
				float A = 0;
				for (int32 t = -R; t <= R; t++) { const int32 x = i + t; if (x >= 0 && x < BW) A += K[t + R] * Ind[j * BW + x]; }
				Tmp[j * BW + i] = A;
			}
		for (int32 j = 0; j < BH; j++)
			for (int32 i = 0; i < BW; i++)
			{
				float A = 0;
				for (int32 t = -R; t <= R; t++) { const int32 y = j + t; if (y >= 0 && y < BH) A += K[t + R] * Tmp[y * BW + i]; }
				Ind[j * BW + i] = A;
			}
		// (cut where it has the area it had)
		Vals = Ind;
		const int32 Keep = FMath::Clamp(FMath::RoundToInt32(Sum), 1, Vals.Num() - 1);
		Algo::Sort(Vals, TGreater<float>());
		const float Cut = FMath::Clamp(Vals[Keep], 0.15f, 0.85f);
		const float CutP = Probit(Cut);
		for (int32 j = 0; j < BH; j++)
			for (int32 i = 0; i < BW; i++)
			{
				const float Bl = Ind[j * BW + i];
				if (Bl < 1e-5f) continue;
				const int32 x = O.Box.Min.X + i, y = O.Box.Min.Y + j;
				const float Dm = O.Sigma * (Probit(Bl) - CutP);
				const uint8 V = uint8(FMath::Clamp(FMath::RoundToInt32((0.5f + Dm / 6.f) * 255.f), 0, 255));
				const int32 q = y * W + x;
				uint8& P = B->Pixels[q];
				// The nearest bunker owns the rim when two padded boxes overlap.
				// Negative labels remain exterior for the next blur pass.
				if (V > P && Label[q] <= 0) Label[q] = -Id;
				P = FMath::Max(P, V);
			}
	}
	// (the rough given what the sand gave up, and taken off what it took: with neither there - the old outline's
	// corners - the ground showed the aerial photo, a black wedge by the sand. But only as far as the mown
	// turf leaves room: the sand's field reaches 3 m past its outline, and where a fairway runs close by,
	// the rough raised over the fairway's edge too had both drawn there, twice as bright - a pale crescent)
	const uint8* Mown[4] = {};
	int32 MownN = 0;
	for (const TCHAR* K : { TEXT("fairway"), TEXT("green"), TEXT("tee"), TEXT("fringe") })
		if (const otg::FPicture* P = Masks.Find(K); P && P->W == W && P->H == H && P->Channels == 1 && P->Pixels.Num() >= W * H) Mown[MownN++] = P->Pixels.GetData();
	if (otg::FPicture* Ro = Masks.Find(TEXT("rough")); Ro && Ro->W == W && Ro->H == H && Ro->Channels == 1 && Ro->Pixels.Num() >= W * H)
		for (const FOne& O : Ones)
			for (int32 j = O.Box.Min.Y; j <= O.Box.Max.Y; j++)
				for (int32 i = O.Box.Min.X; i <= O.Box.Max.X; i++)
				{
					const int32 q = j * W + i;
					const int32 Was = Old[q], Now = B->Pixels[q];
					uint8& R = Ro->Pixels[q];
					if (Now < Was)
					{
						int32 Turf = 0;
						for (int32 m = 0; m < MownN; m++) Turf = FMath::Max(Turf, int32(Mown[m][q]));
						R = uint8(FMath::Max(int32(R), FMath::Min(int32(R) + (Was - Now), 255 - Turf)));
					}
					else if (Now > Was) R = uint8(FMath::Min(int32(R), 255 - Now));
				}
	// the ball's sand: the surfaces' cells by the new outline
	int32 In = 0, Out = 0;
	if (D && D->SurfaceW > 0 && D->Surfaces.Num() >= D->SurfaceW * D->SurfaceH)
	{
		constexpr uint8 Sand = 11;
		auto Turf = [](uint8 C) { return C == 3 || (C >= 4 && C <= 9 && C != 5); };   // (fringe, fairway, first cut, rough, deep rough, native: not a green, tee, path, water)
		auto Sample = [&](const TArray<uint8>& Px, double Xc, double Yc) {
			const double U = Xc / LandCm * W - 0.5, V = Yc / LandCm * H - 0.5;
			const int32 i = FMath::Clamp(FMath::FloorToInt32(U), 0, W - 2), j = FMath::Clamp(FMath::FloorToInt32(V), 0, H - 2);
			const float Fu = FMath::Clamp(float(U - i), 0.f, 1.f), Fv = FMath::Clamp(float(V - j), 0.f, 1.f);
			return FMath::Lerp(FMath::Lerp(float(Px[j * W + i]), float(Px[j * W + i + 1]), Fu), FMath::Lerp(float(Px[(j + 1) * W + i]), float(Px[(j + 1) * W + i + 1]), Fu), Fv) / 255.f;
		};
		const TArray<uint8> Was = D->Surfaces;
		const int32 SW = D->SurfaceW, SH = D->SurfaceH;
		for (const FOne& O : Ones)
		{
			// (the bunker's box in the surfaces' cells)
			auto Cell = [&](int32 i, int32 j) {
				const double Xm = D->HeightX0 + i * Mpp, Zm = D->HeightZ1 - j * Mpp;
				return FIntPoint(FMath::FloorToInt32((Xm - D->SurfaceMinX) / D->SurfaceRes), FMath::FloorToInt32((D->SurfaceMaxZ - Zm) / D->SurfaceRes));
			};
			const FIntPoint A = Cell(O.Box.Min.X, O.Box.Min.Y).ComponentMax(FIntPoint(0)), Z = Cell(O.Box.Max.X + 1, O.Box.Max.Y + 1).ComponentMin(FIntPoint(SW - 1, SH - 1));
			for (int32 j = A.Y; j <= Z.Y; j++)
				for (int32 i = A.X; i <= Z.X; i++)
				{
					const double Xm = D->SurfaceMinX + (i + 0.5) * D->SurfaceRes, Zm = D->SurfaceMaxZ - (j + 0.5) * D->SurfaceRes;
					const double Xc = (Xm - D->HeightX0) * 100.0, Yc = (D->HeightZ1 - Zm) * 100.0;
					const bool bNow = Sample(B->Pixels, Xc, Yc) >= 0.5f, bWas = Sample(Old, Xc, Yc) >= 0.5f;
					uint8& C = D->Surfaces[j * SW + i];
					if (bNow && C != Sand && Turf(C)) { C = Sand; In++; }
					else if (!bNow && bWas && C == Sand)
					{
						// (the turf most round it)
						int32 Count[16] = {};
						for (int32 dj = -3; dj <= 3; dj++)
							for (int32 di = -3; di <= 3; di++)
							{
								const int32 x = i + di, y = j + dj;
								if (x < 0 || y < 0 || x >= SW || y >= SH) continue;
								const uint8 N = Was[y * SW + x];
								if (N < 16 && Turf(N)) Count[N]++;
							}
						uint8 Best = 7;
						for (uint8 c = 0; c < 16; c++) if (Count[c] > Count[Best]) Best = c;
						C = Best;
						Out++;
					}
				}
		}
		// Both the play course and the tile builder copy this heightfield. Only
		// change sand samples. Leave the export and designer deltas untouched.
		const int32 N = D->HeightSamples;
		const double Step = D->MetresPerSample, Unit = D->HeightRange / 65535.0;
		if (!D->bBunkersShaped && N >= 3 && D->Heights.Num() == N * N && Step > 0 && Unit > 0)
		{
			struct FBed { int32 Index; FVector P; double Weight; };
			TArray<FBed> Bed;
			int32 Shaped = 0;
			for (int32 k = 0; k < Ones.Num(); k++)
			{
				const FOne& O = Ones[k];
				if (O.Inner < 0.9f) continue;
				FBunkerRim Rim;
				Bed.Reset();
				const int32 X0 = FMath::CeilToInt32(O.Box.Min.X * Mpp / Step), X1 = FMath::Min(N - 1, FMath::FloorToInt32(O.Box.Max.X * Mpp / Step));
				const int32 Y0 = FMath::CeilToInt32(O.Box.Min.Y * Mpp / Step), Y1 = FMath::Min(N - 1, FMath::FloorToInt32(O.Box.Max.Y * Mpp / Step));
				for (int32 j = Y0; j <= Y1; j++)
					for (int32 i = X0; i <= X1; i++)
					{
						const double X = i * Step, Y = j * Step;
						const int32 Id = Label[FMath::Min(H - 1, int32(Y / Mpp)) * W + FMath::Min(W - 1, int32(X / Mpp))];
						if (FMath::Abs(Id) != k + 1) continue;
						const double Depth = (Sample(B->Pixels, X * 100, Y * 100) - 0.5) * 6;
						if (Depth < -1.25) continue;
						const int32 Q = j * N + i;
						const FVector P(X, Y, (int32(D->Heights[Q]) - D->GroundEdits.Units.FindRef(Q)) * Unit);
						const uint8 Lie = D->SurfaceCodeAt(D->HeightX0 + X, D->HeightZ1 - Y);
						if (Depth <= 0 && Turf(Lie)) Rim.Add(P);
						if (Depth <= 0 || Lie != Sand) continue;
						// Ease in at the rim as well as the floor. An abrupt drop at
						// the first sand sample scalloped the lip on the metre grid.
						Bed.Add({Q, P, FMath::SmoothStep(0., 2.7, Depth)});
					}
				FVector Mean;
				FVector2D Grade;
				if (Bed.Num() < 3 || !Rim.Fit(Mean, Grade)) continue;
				double Existing = 0, Weight = 0;
				for (const FBed& S : Bed)
				{
					const FVector V = S.P - Mean;
					Existing += (V.X * Grade.X + V.Y * Grade.Y - V.Z) * S.Weight;
					Weight += S.Weight * S.Weight;
				}
				if (Weight < 1) continue;
				const double Target = FMath::Min(0.94, 0.31 * O.Inner);
				const double Cut = FMath::Clamp(Target - Existing / Weight, 0., Target);
				for (const FBed& S : Bed)
				{
					uint16& Ht = D->Heights[S.Index];
					const int32 Units = FMath::Min(FMath::RoundToInt32(Cut * S.Weight / Unit), FMath::Min(int32(Ht), int32(Ht) - D->GroundEdits.Units.FindRef(S.Index)));
					if (Units > 0)
					{
						Ht -= Units;
						Shaped++;
					}
				}
			}
			D->bBunkersShaped = true;
			UE_LOG(LogTemp, Display, TEXT("Bunkers: shaped %d sand height samples"), Shaped);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Bunkers: %d drawn round (the ball's sand: %d cells in, %d out) in %.2f s"), Ones.Num(), In, Out, FPlatformTime::Seconds() - T0);
	return true;
}

// A fairway patch round a green - the map's fairway drawn as a pad round the green, or a lobe of it
// on one side (Snoqualmie Falls' 16th) - made the green's collar, so the green reads green, collar,
// first cut, rough as every green does, not green, collar, a striped ring or lobe of fairway, first
// cut, rough. Found among the fairway mask's pieces (over 0.5): one joined to a green (the export's
// 1.5 m collar ring of fairway cut round every green is in the fairway mask, so each green's pieces
// meet it) and no more than three times the green's area - a fairway that runs up to the green is far
// more, and stays. Each piece's soft edge goes with it (shared out first come, first served between
// pieces); there the collar's mask is raised to the fairway's, and the ball's fairway cells made
// fringe. The fairway mask stays: the ground takes the collar over the fairway and keeps the stripes
// off it, and the fairway's ring round the green fills the strip at the green's edge that the green
// and the collar each only half cover (cleared, it showed the rough there as a dark line).
// -fairwaypads: as exported.
bool AOTGRuntimeCourse::InsideM(const TCHAR* Surface, const FVector& World, double& OutM) const
{
	const otg::FPicture* P = MaskPixels.Find(Surface);
	if (!P || P->W < 2 || P->H < 2 || P->Channels != 1 || LandCm <= 0 || !Data) return false;
	const FVector L = World - Data->LevelOrigin;
	const double U = L.X / LandCm * P->W - 0.5, V = L.Y / LandCm * P->H - 0.5;
	const int32 I = FMath::Clamp(FMath::FloorToInt(U), 0, P->W - 2), J = FMath::Clamp(FMath::FloorToInt(V), 0, P->H - 2);
	const double Fu = FMath::Clamp(U - I, 0.0, 1.0), Fv = FMath::Clamp(V - J, 0.0, 1.0);
	auto At = [&](int32 a, int32 b) { return P->Pixels[b * P->W + a] / 255.0; };
	OutM = (FMath::Lerp(FMath::Lerp(At(I, J), At(I + 1, J), Fu), FMath::Lerp(At(I, J + 1), At(I + 1, J + 1), Fu), Fv) - 0.5) * 6.0;
	return true;
}

static bool FringePads(TMap<FString, otg::FPicture>& Masks, double LandCm, UOTGCourseData* D)
{
	if (FParse::Param(FCommandLine::Get(), TEXT("fairwaypads"))) return false;
	otg::FPicture* Fa = Masks.Find(TEXT("fairway"));
	otg::FPicture* G = Masks.Find(TEXT("green"));
	otg::FPicture* Fr = Masks.Find(TEXT("fringe"));
	if (!Fa || !G || !Fr || LandCm <= 0) return false;
	const int32 W = Fa->W, H = Fa->H;
	if (!W || !H || G->W != W || G->H != H || Fr->W != W || Fr->H != H || Fa->Channels != 1 || G->Channels != 1 || Fr->Channels != 1) return false;
	const double T0 = FPlatformTime::Seconds();
	const uint8* Fp = Fa->Pixels.GetData();
	const uint8* Gp = G->Pixels.GetData();
	uint8* Rp = Fr->Pixels.GetData();
	const double Mpp = LandCm / 100.0 / W, PixM2 = Mpp * Mpp;
	const int32 N = W * H;

	// (the fairway's pieces, and the greens', 4-connected)
	auto Label = [&](TArray<int32>& Lab, TFunctionRef<bool(int32)> In) {
		Lab.Init(-1, N);
		TArray<int32> Stack;
		int32 Count = 0;
		for (int32 q0 = 0; q0 < N; q0++)
		{
			if (Lab[q0] >= 0 || !In(q0)) continue;
			Lab[q0] = Count;
			Stack.Add(q0);
			while (Stack.Num())
			{
				const int32 q = Stack.Pop(EAllowShrinking::No);
				const int32 i = q % W, j = q / W;
				auto Try = [&](int32 n) { if (Lab[n] < 0 && In(n)) { Lab[n] = Count; Stack.Add(n); } };
				if (i > 0) Try(q - 1);
				if (i + 1 < W) Try(q + 1);
				if (j > 0) Try(q - W);
				if (j + 1 < H) Try(q + W);
			}
			Count++;
		}
		return Count;
	};
	TArray<int32> FLab, GLab;
	const int32 NF = Label(FLab, [&](int32 q) { return Fp[q] >= 128; });
	const int32 NG = Label(GLab, [&](int32 q) { return Gp[q] >= 128; });
	if (!NF || !NG) return false;

	struct FPiece { int64 Area = 0, GreenPx = 0; bool bPad = false; };
	TArray<FPiece> P;
	P.SetNum(NF);
	for (int32 q = 0; q < N; q++) if (FLab[q] >= 0) P[FLab[q]].Area++;
	// (each green the piece round it: the fairway piece most of its edge touches, within 2 pixels)
	TArray<TMap<int32, int32>> Touch;
	Touch.SetNum(NG);
	TArray<int64> GArea; GArea.SetNumZeroed(NG);
	for (int32 j = 0; j < H; j++)
		for (int32 i = 0; i < W; i++)
		{
			const int32 q = j * W + i, g = GLab[q];
			if (g < 0) continue;
			GArea[g]++;
			for (const FIntPoint& Dd : { FIntPoint(2, 0), FIntPoint(-2, 0), FIntPoint(0, 2), FIntPoint(0, -2) })
			{
				const int32 x = i + Dd.X, y = j + Dd.Y;
				if (x < 0 || y < 0 || x >= W || y >= H) continue;
				if (const int32 f = FLab[y * W + x]; f >= 0) Touch[g].FindOrAdd(f)++;
			}
		}
	for (int32 g = 0; g < NG; g++)
	{
		int32 Best = -1, Most = 0;
		for (const auto& T : Touch[g]) if (T.Value > Most) { Most = T.Value; Best = T.Key; }
		if (Best < 0) continue;
		FPiece& Pc = P[Best];
		Pc.GreenPx += GArea[g];
	}
	int32 Pads = 0;
	double PadM2 = 0;
	for (FPiece& Pc : P)
	{
		Pc.bPad = Pc.GreenPx > 0 && Pc.Area <= 3 * Pc.GreenPx;
		if (Pc.bPad) { Pads++; PadM2 += Pc.Area * PixM2; }
	}
	if (!Pads) return false;

	// (each piece's soft edge, over 0, shared out between them as they grow into it)
	TArray<int32> Queue;
	Queue.Reserve(N / 8);
	for (int32 q = 0; q < N; q++) if (FLab[q] >= 0) Queue.Add(q);
	for (int32 k = 0; k < Queue.Num(); k++)
	{
		const int32 q = Queue[k], f = FLab[q];
		const int32 i = q % W, j = q / W;
		auto Try = [&](int32 n) { if (FLab[n] < 0 && Fp[n] > 0) { FLab[n] = f; Queue.Add(n); } };
		if (i > 0) Try(q - 1);
		if (i + 1 < W) Try(q + 1);
		if (j > 0) Try(q - W);
		if (j + 1 < H) Try(q + W);
	}
	for (int32 q = 0; q < N; q++)
		if (FLab[q] >= 0 && P[FLab[q]].bPad)
		{
			Rp[q] = FMath::Max(Rp[q], Fp[q]);
		}

	// (the ball's lie: fairway there now fringe)
	int32 Cells = 0;
	if (D && D->Surfaces.Num() == D->SurfaceW * D->SurfaceH)
	{
		constexpr uint8 Fairway = 4, Fringe = 3;
		for (int32 j = 0; j < D->SurfaceH; j++)
			for (int32 i = 0; i < D->SurfaceW; i++)
			{
				uint8& C = D->Surfaces[j * D->SurfaceW + i];
				if (C != Fairway) continue;
				const double Xm = D->SurfaceMinX + (i + 0.5) * D->SurfaceRes, Zm = D->SurfaceMaxZ - (j + 0.5) * D->SurfaceRes;
				const int32 u = FMath::RoundToInt32((Xm - D->HeightX0) * 100.0 / LandCm * W - 0.5);
				const int32 v = FMath::RoundToInt32((D->HeightZ1 - Zm) * 100.0 / LandCm * H - 0.5);
				if (u < 0 || v < 0 || u >= W || v >= H) continue;
				const int32 f = FLab[v * W + u];
				if (f >= 0 && P[f].bPad) { C = Fringe; Cells++; }
			}
	}
	UE_LOG(LogTemp, Display, TEXT("Fairway pads round greens made collar: %d (%.0f m2; the ball's lie %d cells) in %.2f s"), Pads, PadM2, Cells, FPlatformTime::Seconds() - T0);
	return true;
}

// ('Aerial photo colors': how bright the photo's turf is made - the whole photo's average, linear -
// build_course.py PHOTO_TURF_LUM, 0.04 before 0.41; darker with the game's palette, by as much:
// OTG.Palette.Fairway 0.094 -> 0.07)
static TAutoConsoleVariable<float> CVarPhotoTurfLum(TEXT("OTG.Photo.TurfLum"), 0.012f, TEXT("'Aerial photo colors': the photo's average brightness on the ground (linear - 0.012: the 3D turf about as light on screen as the map shows it; build_course.py PHOTO_TURF_LUM 0.04; read as a course's ground is made)"));

// (and how far its colours are taken towards grey - build_course.py PHOTO_TURF_GREY, 0.35 before 0.41,
// when the photos came lime; brought to Sentinel-2's colour now (photo_colour.png), they're the map's as
// they are)
static TAutoConsoleVariable<float> CVarPhotoRoughLift(TEXT("OTG.Photo.RoughLift"), 1.f, TEXT("'Aerial photo colors': the rough's and deep rough's blades this much lighter than the map's (as dark as it, their sheen reads frosty grey; read as a course loads)"));
static TAutoConsoleVariable<float> CVarPhotoBladeGain(TEXT("OTG.Photo.BladeGain"), 1.5f, TEXT("'Aerial photo colors': lit grass and turf (blades and ground, PhotoTurfGain) show its red and blue (as shares of its green) about this times their square, so the blades are given the square root of the map's over it (read as a course loads)"));
static TAutoConsoleVariable<float> CVarPhotoTurfGrey(TEXT("OTG.Photo.Grey"), 0.f, TEXT("'Aerial photo colors': how far the photo's colours on the turf are taken towards grey (0: the map's own; read as a course's ground is made)"));

// 'Aerial photo colors' on the grass too: each cut with the photo's colours (the course's fairways and
// tees, greens and collars, rough and deep rough, as the course editor sets them) given the photo's
// colour as the ground draws it there - the photo, linear, times PhotoTurfLum over the whole photo's
// average brightness (its last mip: its bytes averaged, then made linear), OTG.Photo.Grey of the way to
// grey - averaged over the cut's mask. Its blades, Greensward's mats and the golf turf's tufts are
// drawn in it (otg::Palette::FromPhoto) in place of the palette's.
static void PhotoTurfColours(const otg::FPicture& Photo, const TMap<FString, otg::FPicture>& Masks, const UOTGCourseData* D)
{
	TMap<FString, FLinearColor>& Out = otg::Palette::FromPhoto();
	Out.Reset();
	if (!D || !(D->bPhotoFairway || D->bPhotoGreen || D->bPhotoRough) || Photo.Channels != 4 || Photo.W < 2 || Photo.H < 2) return;
	const int32 PW = Photo.W, PH = Photo.H;
	const uint8* Px = Photo.Pixels.GetData();
	// (the whole photo's average, as its last mip has it)
	double Sum[3] = { 0, 0, 0 };
	for (int64 q = 0; q < int64(PW) * PH; q++) for (int32 c = 0; c < 3; c++) Sum[c] += Px[q * 4 + 2 - c];   // (R G B from B G R A)
	const int64 N = int64(PW) * PH;
	const FLinearColor Avg = FLinearColor::FromSRGBColor(FColor(uint8(FMath::RoundToInt(Sum[0] / N)), uint8(FMath::RoundToInt(Sum[1] / N)), uint8(FMath::RoundToInt(Sum[2] / N))));
	const float K = FMath::Max(0.002f, CVarPhotoTurfLum.GetValueOnGameThread()) / FMath::Max(0.02f, Avg.R * 0.2126f + Avg.G * 0.7152f + Avg.B * 0.0722f);
	const float Grey = FMath::Clamp(CVarPhotoTurfGrey.GetValueOnGameThread(), 0.f, 1.f);
	auto At = [&](const TCHAR* Key, double U, double V) -> int32
	{
		const otg::FPicture* M = Masks.Find(Key);
		if (!M || M->Channels != 1 || !M->W) return -1;
		return M->Pixels[FMath::Clamp(int32(V * M->H), 0, M->H - 1) * M->W + FMath::Clamp(int32(U * M->W), 0, M->W - 1)];
	};
	// (the photo's pixels in each cut: every 4th a side is plenty)
	struct FAcc { double R = 0, G = 0, B = 0; int64 N = 0; };
	TMap<FString, FAcc> Acc;
	float Lut[256];
	for (int32 i = 0; i < 256; i++) Lut[i] = FLinearColor::FromSRGBColor(FColor(uint8(i), uint8(i), uint8(i))).R;
	for (int32 j = 0; j < PH; j += 4)
		for (int32 i = 0; i < PW; i += 4)
		{
			const double U = (i + 0.5) / PW, V = (j + 0.5) / PH;
			auto Is = [&](const TCHAR* Key) { return At(Key, U, V) >= 128; };
			FString Cut;
			if (Is(TEXT("water")) || Is(TEXT("bunker")) || Is(TEXT("path")) || Is(TEXT("road"))) continue;
			if (Is(TEXT("green"))) Cut = D->bPhotoGreen ? TEXT("green") : TEXT("");
			else if (Is(TEXT("fringe"))) Cut = D->bPhotoGreen ? TEXT("fringe") : TEXT("");
			else if (Is(TEXT("fairway")) || Is(TEXT("tee"))) Cut = D->bPhotoFairway ? TEXT("fairway") : TEXT("");
			else if (Is(TEXT("native"))) Cut = D->bPhotoRough ? TEXT("native") : TEXT("");
			else if (Is(TEXT("rough"))) Cut = D->bPhotoRough ? TEXT("rough") : TEXT("");
			if (Cut.IsEmpty()) continue;
			const uint8* P = &Px[(int64(j) * PW + i) * 4];
			FAcc& A = Acc.FindOrAdd(Cut);
			A.R += Lut[P[2]]; A.G += Lut[P[1]]; A.B += Lut[P[0]]; A.N++;
		}
	for (const auto& [Cut, A] : Acc)
	{
		if (A.N < 50) continue;
		// (the rough's and deep rough's blades OTG.Photo.RoughLift lighter: as dark as the map's, the tall
		// blades' sheen took over and they read a frosty grey)
		const float Kc = K * ((Cut == TEXT("rough") || Cut == TEXT("native")) ? FMath::Max(1.f, CVarPhotoRoughLift.GetValueOnGameThread()) : 1.f);
		const FLinearColor C(float(A.R / A.N) * Kc, float(A.G / A.N) * Kc, float(A.B / A.N) * Kc);
		const float L = C.R * 0.2126f + C.G * 0.7152f + C.B * 0.0722f;
		const FLinearColor G = FMath::Lerp(C, FLinearColor(L, L, L), Grey);
		// (the blades in the colour that shows as the map's: lit, their red and blue as shares of their
		// green come out about Gain times their square - light bounced among blades deepens the green -
		// so each share is the square root of the map's over Gain)
		const float Gain = FMath::Max(0.1f, CVarPhotoBladeGain.GetValueOnGameThread());
		const float Gr = FMath::Max(G.G, 0.002f);
		const FLinearColor B(Gr * FMath::Sqrt(FMath::Max(G.R / Gr, 0.f) / Gain), Gr, Gr * FMath::Sqrt(FMath::Max(G.B / Gr, 0.f) / Gain), 1.f);
		Out.Add(Cut, B);
		UE_LOG(LogTemp, Display, TEXT("Aerial photo colors: the %s's grass %.3f %.3f %.3f (the map's %.3f %.3f %.3f)"), *Cut, B.R, B.G, B.B, G.R, G.G, G.B);
	}
	// (the collars and the deep rough with none of their own in the photo: their neighbours')
	if (!Out.Contains(TEXT("fringe")) && Out.Contains(TEXT("green")) && D->bPhotoGreen) Out.Add(TEXT("fringe"), Out[TEXT("green")]);
	if (!Out.Contains(TEXT("native")) && Out.Contains(TEXT("rough")) && D->bPhotoRough) Out.Add(TEXT("native"), Out[TEXT("rough")]);
}

// The aerial photo recoloured, each surface to its own colour as a summer aerial view shows it (the user's
// Google Maps view of Majestic Springs, 2026-12-09: mint fairways and greens, a darker olive rough, a
// brownish deep rough, dark woods) - the photos the builder can download are often taken in a dry spell, the
// rough straw and the fairways lime, and no one shift of the whole photo turns one into the other. Each
// surface's pixels (by the course's masks) are given its colour, OTG.Photo.<Surface> (sRGB), keeping
// OTG.Photo.LookKeep of their own light and colour against the surface's average, OTG.Photo.Look of the
// way; green pixels outside the course (woods, fields) by how green they are. The minimap, the turf with
// 'Aerial photo colors' and its grass blades all draw this photo.
static TAutoConsoleVariable<float> CVarPhotoLook(TEXT("OTG.Photo.Look"), 1.f, TEXT("The aerial photo recoloured, each surface to its summer colour (OTG.Photo.Fairway etc.): 0 as downloaded, 1 all the way (read as a course loads)"));
static TAutoConsoleVariable<float> CVarPhotoLookKeep(TEXT("OTG.Photo.LookKeep"), 0.6f, TEXT("The aerial photo recoloured: how much of each pixel's own light and colour, against its surface's average, is kept (1 all, 0 one flat colour)"));
static TAutoConsoleVariable<FString> CVarPhotoGreen(TEXT("OTG.Photo.Green"), TEXT("152,172,88"), TEXT("The aerial photo's greens and collars recoloured to this (sRGB R,G,B; an olive as golf sims that read as real keep it - 128,176,110 until 2026-12-10 read hue 93 on screen at Pebble Beach 7th, 140,172,92 read 79, 148,172,90 75)"));
static TAutoConsoleVariable<FString> CVarPhotoFairway(TEXT("OTG.Photo.Fairway"), TEXT("134,160,80"), TEXT("The aerial photo's fairways and tees recoloured to this (sRGB R,G,B; 118,166,100 until 2026-12-10 read hue 87 on screen at Pebble Beach 7th, 130,160,80 read 75 - the rough's olive, OTG.Palette.RoughOlive)"));
static TAutoConsoleVariable<FString> CVarPhotoRough(TEXT("OTG.Photo.Rough"), TEXT("92,140,50"), TEXT("The aerial photo's rough recoloured to this (sRGB R,G,B; a step darker than the fairways, as golf sims that read as real keep it - 74,112,46 until 2026-12-11 read two thirds as light as the fairway on screen at Majestic Springs 1st, 92,140,58 0.88)"));
static TAutoConsoleVariable<FString> CVarPhotoNative(TEXT("OTG.Photo.Native"), TEXT("104,104,72"), TEXT("The aerial photo's deep rough recoloured to this (sRGB R,G,B)"));
static TAutoConsoleVariable<FString> CVarPhotoWoods(TEXT("OTG.Photo.Woods"), TEXT("48,74,38"), TEXT("The aerial photo's greens outside the course (woods, fields) recoloured to this (sRGB R,G,B)"));

static bool RecolourPhoto(otg::FPicture& Photo, const TMap<FString, otg::FPicture>& Masks)
{
	const float Look = FMath::Clamp(CVarPhotoLook.GetValueOnGameThread(), 0.f, 1.f);
	if (Look <= 0 || Photo.Channels != 4 || Photo.W < 2 || Photo.H < 2 || FParse::Param(FCommandLine::Get(), TEXT("rawphoto"))) return false;
	const float Keep = FMath::Clamp(CVarPhotoLookKeep.GetValueOnGameThread(), 0.f, 1.f);
	float ToLin[256];
	for (int32 i = 0; i < 256; i++) ToLin[i] = FLinearColor::FromSRGBColor(FColor(uint8(i), uint8(i), uint8(i))).R;
	auto Parse = [](const FString& S, FVector3f D) {
		TArray<FString> P;
		S.Replace(TEXT("/"), TEXT(",")).ParseIntoArray(P, TEXT(","));   // (R/G/B too, for -dpcvars, which splits at commas)
		if (P.Num() != 3) return D;
		const FLinearColor L = FLinearColor::FromSRGBColor(FColor(uint8(FMath::Clamp(FCString::Atoi(*P[0]), 0, 255)), uint8(FMath::Clamp(FCString::Atoi(*P[1]), 0, 255)), uint8(FMath::Clamp(FCString::Atoi(*P[2]), 0, 255))));
		return FVector3f(L.R, L.G, L.B);
	};
	// (0 green and collar, 1 fairway and tee, 2 rough, 3 deep rough, 4 outside the course)
	const FVector3f Target[5] = {
		Parse(CVarPhotoGreen.GetValueOnGameThread(), FVector3f(0.2f, 0.43f, 0.16f)), Parse(CVarPhotoFairway.GetValueOnGameThread(), FVector3f(0.18f, 0.38f, 0.13f)),
		Parse(CVarPhotoRough.GetValueOnGameThread(), FVector3f(0.08f, 0.14f, 0.04f)), Parse(CVarPhotoNative.GetValueOnGameThread(), FVector3f(0.14f, 0.14f, 0.07f)),
		Parse(CVarPhotoWoods.GetValueOnGameThread(), FVector3f(0.03f, 0.07f, 0.02f)) };
	const int32 W = Photo.W, H = Photo.H;
	auto At = [&](const TCHAR* Key, int32 i, int32 j) -> uint8
	{
		const otg::FPicture* M = Masks.Find(Key);
		if (!M || M->Channels != 1 || !M->W) return 0;
		return M->Pixels[FMath::Clamp(int32((j + 0.5) / H * M->H), 0, M->H - 1) * M->W + FMath::Clamp(int32((i + 0.5) / W * M->W), 0, M->W - 1)];
	};
	// (a pixel's surface and how much of it counts: -1 none - water, sand, paths, roads, or not green)
	auto ClassOf = [&](int32 i, int32 j, float R, float G, float B, float& Wt) -> int32
	{
		Wt = 1.f;
		if (At(TEXT("water"), i, j) >= 128 || At(TEXT("bunker"), i, j) >= 128 || At(TEXT("path"), i, j) >= 128 || At(TEXT("road"), i, j) >= 128) return -1;
		if (At(TEXT("green"), i, j) >= 128 || At(TEXT("fringe"), i, j) >= 128) return 0;
		if (At(TEXT("fairway"), i, j) >= 128 || At(TEXT("tee"), i, j) >= 128) return 1;
		if (At(TEXT("native"), i, j) >= 128) return 3;
		if (At(TEXT("rough"), i, j) >= 128) return 2;
		Wt = G > 1e-4f ? FMath::Clamp((G - FMath::Max(R, B)) / G * 3.f, 0.f, 1.f) : 0.f;
		return Wt > 0 ? 4 : -1;
	};
	uint8* Px = Photo.Pixels.GetData();
	double Sum[5][3] = {}, Wsum[5] = {};
	for (int32 j = 0; j < H; j += 3)
		for (int32 i = 0; i < W; i += 3)
		{
			const uint8* P = &Px[(int64(j) * W + i) * 4];
			const float R = ToLin[P[2]], G = ToLin[P[1]], B = ToLin[P[0]];
			float Wt;
			const int32 C = ClassOf(i, j, R, G, B, Wt);
			if (C < 0) continue;
			Sum[C][0] += R * Wt; Sum[C][1] += G * Wt; Sum[C][2] += B * Wt; Wsum[C] += Wt;
		}
	FVector3f Avg[5];
	for (int32 c = 0; c < 5; c++)
		Avg[c] = Wsum[c] > 20 ? FVector3f(float(Sum[c][0] / Wsum[c]), float(Sum[c][1] / Wsum[c]), float(Sum[c][2] / Wsum[c])) : FVector3f::ZeroVector;
	ParallelFor(H, [&](int32 j)
	{
		for (int32 i = 0; i < W; i++)
		{
			uint8* P = &Px[(int64(j) * W + i) * 4];
			const float In[3] = { ToLin[P[2]], ToLin[P[1]], ToLin[P[0]] };
			float Wt;
			const int32 C = ClassOf(i, j, In[0], In[1], In[2], Wt);
			if (C < 0 || Avg[C].Y <= 0) continue;
			const float A[3] = { FMath::Max(Avg[C].X, 1e-4f), FMath::Max(Avg[C].Y, 1e-4f), FMath::Max(Avg[C].Z, 1e-4f) };
			const float T[3] = { Target[C].X, Target[C].Y, Target[C].Z };
			uint8 Out[3];
			for (int32 k = 0; k < 3; k++)
			{
				const float New = T[k] * FMath::Pow(FMath::Max(In[k], 1e-4f) / A[k], Keep);
				Out[k] = FLinearColor(FMath::Lerp(In[k], New, Look * Wt), 0, 0).ToFColorSRGB().R;
			}
			P[2] = Out[0]; P[1] = Out[1]; P[0] = Out[2];
		}
	});
	UE_LOG(LogTemp, Display, TEXT("Aerial photo recoloured to summer colours (look %.2f, keep %.2f): greens' average was %.3f %.3f %.3f, fairways' %.3f %.3f %.3f, rough's %.3f %.3f %.3f"),
		Look, Keep, Avg[0].X, Avg[0].Y, Avg[0].Z, Avg[1].X, Avg[1].Y, Avg[1].Z, Avg[2].X, Avg[2].Y, Avg[2].Z);
	return true;
}

void AOTGRuntimeCourse::LoadPictures()
{
	EnsureWindCollections(GetWorld());
	const FString& Dir = Data->ExportDir;
	otg::FPicture PhotoPix;
	if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, TEXT("photo.jpg")), otg::ETexKind::Photo, PictureMax, this, &PhotoPix)) Textures.Add(TEXT("Photo"), T);
	for (const TCHAR* K : MaskKeys)
	{
		otg::FPicture Pix;
		// (a packed mask: its pixels only - PackMasks, below, makes the texture it shares)
		if (IsPackedMask(K))
		{
			if (otg::LoadMaskPixels(FPaths::Combine(Dir, FString::Printf(TEXT("layer_%s.png"), K)), PictureMax, Pix)) MaskPixels.Add(K, MoveTemp(Pix));
		}
		else if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, FString::Printf(TEXT("layer_%s.png"), K)), otg::ETexKind::Mask, PictureMax, this, &Pix))
		{
			Textures.Add(FName(FString::Printf(TEXT("Mask_%s"), K)), T);
			MaskPixels.Add(K, MoveTemp(Pix));   // (the grass reads them where it grows)
		}
	}
	const bool bSeams = HealSeams(MaskPixels) > 0;
	const bool bBunkers = RoundBunkers(MaskPixels, LandCm, Data);
	// (the masks changed here made into textures again: the fringe's after SmoothCollars, below)
	for (const TCHAR* K : { TEXT("green"), TEXT("fairway"), TEXT("tee"), TEXT("bunker"), TEXT("rough") })
		if (!IsPackedMask(K) && (bSeams || (bBunkers && (FCString::Strcmp(K, TEXT("bunker")) == 0 || FCString::Strcmp(K, TEXT("rough")) == 0))))
			if (const otg::FPicture* P = MaskPixels.Find(K))
				if (UTexture2D* T = otg::MakeTexture(*P, otg::ETexKind::Mask, this)) Textures.Add(FName(FString::Printf(TEXT("Mask_%s"), K)), T);
	double CollarM = 0;
	bool bCollars = false;
	SmoothCollars(MaskPixels, LandCm, CollarM, bCollars);
	if (CollarM > 0) UE_LOG(LogTemp, Display, TEXT("Collars: their outer edge redrawn round the greens, %.1f m wide"), CollarM);
	FringePads(MaskPixels, LandCm, Data);
	Props.SurveyRoads(PhotoPix);
	Scenery = FOTGScenery::Survey(*this,PhotoPix);
	// (the packed masks' textures, once their pixels are final: the fringe's after its collars and pads)
	PackMasks();
	if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, TEXT("layer_mow.png")), otg::ETexKind::Data, MowMax, this)) Textures.Add(TEXT("Mow"), T);
	// Use the sharper aerial photo's original vegetation before applying the turf palette.
	FarLand.PlanHills(PhotoPix);
	// (the photo in each surface's summer colour, once its masks are final: made into the texture again)
	if (RecolourPhoto(PhotoPix, MaskPixels))
		if (UTexture2D* T = otg::MakeTexture(PhotoPix, otg::ETexKind::Photo, this)) Textures.Add(TEXT("Photo"), T);
	PhotoTurfColours(PhotoPix, MaskPixels, Data);
	ApplyRoughEdits();
	WaterLook = WaterLookSaved = FOTGWaterDesign::Load(Dir);   // (the water's looks set with the pictures, SetPictures; its plants once the course is built, Tick)
}

// (the fairways' stripes: how strong, against build_course.py's MOW_CONTRAST - full strength read as dark bands)
static TAutoConsoleVariable<float> CVarMowFairway(TEXT("OTG.Mow.Fairway"), 0.6f, TEXT("The fairways' mowing stripes: how strong (1: build_course.py's MOW_CONTRAST; read as a course's ground is made)"));

static TAutoConsoleVariable<float> CVarMowGreen(TEXT("OTG.Mow.Green"), 1.f, TEXT("The greens' mowing stripes: how strong (1: build_course.py's MOW_CONTRAST; read as a course's ground is made)"));
static TAutoConsoleVariable<float> CVarMownVary(TEXT("OTG.Grass.MownVary"), 1.f, TEXT("Colour and growth variation on tees, fairways and greens (0 to 2, on course load)"));
static TAutoConsoleVariable<float> CVarMownWear(TEXT("OTG.Grass.MownWear"), 1.f, TEXT("Wear and repaired marks on tees, fairways and greens (0 to 2, on course load)"));

void AOTGRuntimeCourse::PackMasks(const TCHAR* Changed)
{
	for (const FMaskPack& Pack : MaskPacks)
	{
		const otg::FPicture* Src[4] = {};
		int32 W = 0, H = 0;
		bool bWanted = !Changed;
		for (int32 c = 0; c < 4; c++)
		{
			if (!Pack.Keys[c]) continue;
			if (Changed && FCString::Strcmp(Pack.Keys[c], Changed) == 0) bWanted = true;
			const otg::FPicture* P = MaskPixels.Find(Pack.Keys[c]);
			if (!P || P->Channels != 1 || P->W <= 0 || P->H <= 0 || P->Pixels.Num() != P->W * P->H) continue;
			Src[c] = P;
			if (P->W * P->H > W * H) { W = P->W; H = P->H; }
		}
		if (!bWanted) continue;
		// (a mask the course hasn't: nothing in its channel, as its own blank texture was)
		if (!W) W = H = 4;
		otg::FPicture Pic;
		Pic.W = W; Pic.H = H; Pic.Channels = 4;
		Pic.Pixels.SetNumZeroed(W * H * 4);
		static const int32 Byte[4] = { 2, 1, 0, 3 };   // (the pixels are BGRA: where red, green, blue and alpha are)
		for (int32 c = 0; c < 4; c++)
		{
			const otg::FPicture* P = Src[c];
			if (!P) continue;
			uint8* Out = Pic.Pixels.GetData() + Byte[c];
			const uint8* In = P->Pixels.GetData();
			if (P->W == W && P->H == H)
			{
				for (int32 q = 0, N = W * H; q < N; q++) Out[q * 4] = In[q];
				continue;
			}
			// (a mask of another size - the export writes them all the same - stretched to fit)
			for (int32 j = 0; j < H; j++)
			{
				const double v = FMath::Clamp((j + 0.5) * P->H / H - 0.5, 0.0, P->H - 1.0);
				const int32 j0 = int32(v), j1 = FMath::Min(j0 + 1, P->H - 1);
				for (int32 i = 0; i < W; i++)
				{
					const double u = FMath::Clamp((i + 0.5) * P->W / W - 0.5, 0.0, P->W - 1.0);
					const int32 i0 = int32(u), i1 = FMath::Min(i0 + 1, P->W - 1);
					const double a = FMath::Lerp(double(In[j0 * P->W + i0]), double(In[j0 * P->W + i1]), u - i0);
					const double b = FMath::Lerp(double(In[j1 * P->W + i0]), double(In[j1 * P->W + i1]), u - i0);
					Out[(j * W + i) * 4] = uint8(FMath::Lerp(a, b, v - j0) + 0.5);
				}
			}
		}
		if (UTexture2D* T = otg::MakeTexture(Pic, otg::ETexKind::Data, this))
		{
			Textures.Add(Pack.Name, T);
			if (GroundMat) GroundMat->SetTextureParameterValue(Pack.Name, T);
		}
	}
}

void AOTGRuntimeCourse::SetPictures(UMaterialInstanceDynamic* M) const
{
	M->SetVectorParameterValue(TEXT("CupXYRadius"), CupXYRadius);
	for (const auto& P : Textures) M->SetTextureParameterValue(P.Key, P.Value);
	M->SetScalarParameterValue(TEXT("LandSizeM"), float(LandCm / 100.0));
	M->SetScalarParameterValue(TEXT("LandSizeCm"), float(LandCm));
	M->SetScalarParameterValue(TEXT("MownVary"), FMath::Clamp(CVarMownVary.GetValueOnGameThread(), 0.f, 2.f));
	M->SetScalarParameterValue(TEXT("MownWear"), FMath::Clamp(CVarMownWear.GetValueOnGameThread(), 0.f, 2.f));
	// (the mowing stripes, as the course editor has them: none, or stripes - build_course.py mow_shade)
	if (Data)
	{
		M->SetScalarParameterValue(TEXT("MowFairway"), Data->MowFairwayOn() * CVarMowFairway.GetValueOnGameThread());
		M->SetScalarParameterValue(TEXT("MowGreen"), Data->MowGreenOn() * CVarMowGreen.GetValueOnGameThread());
		// (and each surface's colours: the aerial photo's, or the game's - build_course.py PhotoColour_<k>)
		M->SetScalarParameterValue(TEXT("PhotoColour_fairway"), Data->bPhotoFairway ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("PhotoColour_green"), Data->bPhotoGreen ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("PhotoColour_rough"), Data->bPhotoRough ? 1.f : 0.f);
	}
	ApplyWaterLook(M);   // (the designer's Water tab: the edge and the pond bottom)
	M->SetScalarParameterValue(TEXT("PhotoTurfLum"), FMath::Max(0.002f, CVarPhotoTurfLum.GetValueOnGameThread()));
	M->SetScalarParameterValue(TEXT("PhotoTurfGrey"), FMath::Clamp(CVarPhotoTurfGrey.GetValueOnGameThread(), 0.f, 1.f));
	M->SetScalarParameterValue(TEXT("PhotoTurfGain"), FMath::Max(0.1f, CVarPhotoBladeGain.GetValueOnGameThread()));
}

UHierarchicalInstancedStaticMeshComponent* AOTGRuntimeCourse::Instances(UStaticMesh* Mesh, const TArray<FTransform>& Xfs, int32 CullFrom, int32 CullTo, int32 CustomFloats)
{
	UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	// (each instance's own data, all 0, before there are any: set afterwards, a packaged game drew some
	// trees' leaves with others' numbers - red and blue)
	if (CustomFloats > 0) C->SetNumCustomDataFloats(CustomFloats);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	C->InstanceStartCullDistance = CullFrom;
	C->InstanceEndCullDistance = CullTo;
	if (otg::IsModMesh(Mesh))
	{
		// (a tree out of a mod has no Nanite: its shadow kept from frame to frame though its top sways a little,
		// the sway itself only near by, and out of ray tracing, which would hold its every leaf)
		C->bVisibleInRayTracing = false;
		C->WorldPositionOffsetDisableDistance = 8000;
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
	}
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	C->AddInstances(Xfs, false, true);
	Parts.Add(C);
	return C;
}

void AOTGRuntimeCourse::Tick(float Dt)
{
	Super::Tick(Dt);
	if ((Water.Lakes.Num() || Water.Rivers.Num() || Water.Sea || Water.EwsSea || Water.EwsLakes.Num()) && FPlatformTime::Seconds() > Water.TidewrightCheckAt) { Water.TidewrightCheckAt = FPlatformTime::Seconds() + 0.5; Water.UpdateTidewright(); }
	// (the picked one's marks: gone once the designer stops calling; the cone bobbing)
	Trees.UpdateMarks();
	UpdateMarkPoints();
	if (bBare && FPlatformTime::Seconds() - BareAt > 0.2) ApplyBare();
	// (BuildInSteps: one step a frame)
	if (Steps.Num())
	{
		const TPair<FString, TFunction<void()>> S = Steps[0];
		Steps.RemoveAt(0);
		if (RunStep && S.Key != GroundStep) RunStep(S.Value); else S.Value();
		float Left = 0;
		for (const auto& Next : Steps) Left += BarShare(Next.Key, StepsTotal);
		if (StepProgress) StepProgress(1.f - Left / 100.f, Steps.Num() ? Steps[0].Key : FString(TEXT("Ready")));
		if (!Steps.Num())
		{
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("%s built"), Data ? *Data->CourseName : TEXT("?"));
			if (StepsDone) StepsDone();
		}
		return;
	}
	if (!bWaterPlantsBuilt && Data) { bWaterPlantsBuilt = true; BuildWaterPlants(); DrawWaterLook(); }   // (and the water's looks: the ponds' outlines known now)
	if (Scenery) Scenery->Tick(Dt);
	if (PondMarks && PondMarks->IsVisible() && FPlatformTime::Seconds() - PondMarksAt > 0.25) PondMarks->SetVisibility(false);   // (the water there to stand them on)
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (Water.EwsLakes.Num() && PC && PC->PlayerCameraManager) Water.PondShine(PC->PlayerCameraManager->GetCameraLocation());
	if (!Turf.Grass.IsValid()) return;
	if (PC && PC->PlayerCameraManager) Turf.Grass->Update(PC->PlayerCameraManager->GetCameraLocation());
}

bool AOTGRuntimeCourse::GrassSettled() const
{
	return Steps.Num() == 0 && (!Turf.Grass.IsValid() || Turf.Grass->Settled());
}

void AOTGRuntimeCourse::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Turf.Grass.IsValid()) Turf.Grass->Wait();
	Super::EndPlay(Reason);
}

FVector2D AOTGRuntimeCourse::CourseXZ(const FVector& World) const
{
	if (!Data) return FVector2D::ZeroVector;
	const FVector C = Data->WorldToCourse(World);
	return FVector2D(C.X, C.Z);
}

FVector2D AOTGRuntimeCourse::RockXY(const FVector& World) const
{
	if (!Data) return FVector2D::ZeroVector;
	const FVector L = World - Data->LevelOrigin;
	return FVector2D(L.X / 100.0, L.Y / 100.0);
}

TArray<otg::FGrassKind> AOTGRuntimeCourse::SavedGrassKinds() const { return Turf.SavedGrassKinds(); }
