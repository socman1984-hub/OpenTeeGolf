// See OTGRuntimeCourse.h: building the course in order (all at once or a step a frame), its pictures,
// and the frame's work. Each part of the course is in a file of its own: OTGCourseGround.cpp,
// OTGCourseTrees.cpp, OTGCourseWater.cpp (and OTGWater.cpp), OTGCourseFarLand.cpp, OTGCourseProps.cpp,
// OTGCourseGrass.cpp.

#include "World/OTGRuntimeCourse.h"
#include "App/OTGCartoon.h"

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
#include "EngineUtils.h"
#include "World/OTGKiteDemo.h"
#include "World/OTGPalette.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"

AOTGRuntimeCourse::AOTGRuntimeCourse()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Ground.Course = Water.Course = Trees.Course = FarLand.Course = Props.Course = Turf.Course = this;
}

void AOTGRuntimeCourse::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	Super::AddReferencedObjects(InThis, Collector);
	AOTGRuntimeCourse* C = CastChecked<AOTGRuntimeCourse>(InThis);
	C->Ground.AddReferencedObjects(Collector);
	C->Water.AddReferencedObjects(Collector);
	C->Trees.AddReferencedObjects(Collector);
	C->Turf.AddReferencedObjects(Collector);
}

void AOTGRuntimeCourse::Build(UOTGCourseData* D, TFunction<void(float, const FString&)> Progress)
{
	Data = D;
	if (!D) return;
	otg::cartoon::ApplyRendering();   // (the Simple (cartoon) quality's, or back as they were)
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
	BuildBridges();
	Turf.BuildGrass();
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("%s built in %.1f s"), *D->CourseName, FPlatformTime::Seconds() - T0);
}

void AOTGRuntimeCourse::BuildInSteps(UOTGCourseData* D, TFunction<void(float, const FString&)> Progress, TFunction<void()> Done)
{
	Data = D;
	if (!D) { if (Done) Done(); return; }
	otg::cartoon::ApplyRendering();   // (the Simple (cartoon) quality's, or back as they were)
	LandCm = (D->HeightSamples - 1) * D->MetresPerSample * 100.0;
	StepProgress = Progress;
	StepsDone = Done;
	Steps.Add({ TEXT("The course's pictures"), [this]() { LoadPictures(); Ground.PrepareGround(); } });
	// (the ground's tiles: added as steps once its size is known - PrepareGround - so the bar is right)
	const int32 N = D->HeightSamples;
	const int32 Quads = N > 2049 ? 128 : 64, Count = FMath::DivideAndRoundUp(N - 1, Quads), Total = Count * Count;
	const int32 Batch = Quads > 64 ? 6 : 24;
	for (int32 From = 0; From < Total; From += Batch)
		Steps.Add({ TEXT("The ground"), [this, From, Batch, Total]() { Ground.BuildGroundTiles(From, FMath::Min(From + Batch, Total)); } });
	Steps.Add({ TEXT("Trees"), [this]() { Trees.BuildTrees(); } });
	Steps.Add({ TEXT("Rocks and water"), [this]() { Trees.BuildBoulders(); Water.BuildWater(); Water.BuildSea(); } });
	Steps.Add({ TEXT("The land round it"), [this]() { FarLand.BuildFarLand(); } });
	Steps.Add({ TEXT("Houses"), [this]() { Props.BuildHouses(); } });   // (OTGHouses.cpp: before the props - the export's blocks under them left out there)
	Steps.Add({ TEXT("Paths and buildings"), [this]() { Props.BuildProps(); BuildBridges(); } });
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
static void SmoothCollars(TMap<FString, otg::FPicture>& Masks, double LandCm, double& OutWidthM)
{
	OutWidthM = 0;
	otg::FPicture* G = Masks.Find(TEXT("green"));
	otg::FPicture* F = Masks.Find(TEXT("fringe"));
	if (!G || !F || G->W != F->W || G->H != F->H || G->Channels != 1 || F->Channels != 1 || !G->W || LandCm <= 0) return;
	if (FParse::Param(FCommandLine::Get(), TEXT("roughcollars"))) return;
	const int32 W = G->W, H = G->H;
	const uint8* Gp = G->Pixels.GetData();
	uint8* Fp = F->Pixels.GetData();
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

void AOTGRuntimeCourse::LoadPictures()
{
	EnsureWindCollections(GetWorld());
	const FString& Dir = Data->ExportDir;
	if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, TEXT("photo.jpg")), otg::ETexKind::Photo, PictureMax, this)) Textures.Add(TEXT("Photo"), T);
	for (const TCHAR* K : MaskKeys)
	{
		otg::FPicture Pix;
		if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, FString::Printf(TEXT("layer_%s.png"), K)), otg::ETexKind::Mask, PictureMax, this, &Pix))
		{
			Textures.Add(FName(FString::Printf(TEXT("Mask_%s"), K)), T);
			MaskPixels.Add(K, MoveTemp(Pix));   // (the grass reads them where it grows)
		}
	}
	double CollarM = 0;
	SmoothCollars(MaskPixels, LandCm, CollarM);
	if (CollarM > 0)
		if (UTexture2D* T = otg::MakeTexture(MaskPixels[TEXT("fringe")], otg::ETexKind::Mask, this))
		{
			Textures.Add(TEXT("Mask_fringe"), T);
			UE_LOG(LogTemp, Display, TEXT("Collars: their outer edge redrawn round the greens, %.1f m wide"), CollarM);
		}
	if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, TEXT("layer_mow.png")), otg::ETexKind::Data, MowMax, this)) Textures.Add(TEXT("Mow"), T);
}

// (the fairways' stripes: how strong, against build_course.py's MOW_CONTRAST - full strength read as dark bands)
static TAutoConsoleVariable<float> CVarMowFairway(TEXT("OTG.Mow.Fairway"), 0.6f, TEXT("The fairways' mowing stripes: how strong (1: build_course.py's MOW_CONTRAST; read as a course's ground is made)"));

void AOTGRuntimeCourse::SetPictures(UMaterialInstanceDynamic* M) const
{
	for (const auto& P : Textures) M->SetTextureParameterValue(P.Key, P.Value);
	M->SetScalarParameterValue(TEXT("LandSizeM"), float(LandCm / 100.0));
	M->SetScalarParameterValue(TEXT("LandSizeCm"), float(LandCm));
	// (the mowing stripes, as the course editor has them: none, or stripes - build_course.py mow_shade)
	if (Data)
	{
		M->SetScalarParameterValue(TEXT("MowFairway"), Data->MowFairwayOn() * CVarMowFairway.GetValueOnGameThread());
		M->SetScalarParameterValue(TEXT("MowGreen"), Data->MowGreenOn());
		// (and each surface's colours: the aerial photo's, or the game's - build_course.py PhotoColour_<k>)
		M->SetScalarParameterValue(TEXT("PhotoColour_fairway"), Data->bPhotoFairway ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("PhotoColour_green"), Data->bPhotoGreen ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("PhotoColour_rough"), Data->bPhotoRough ? 1.f : 0.f);
	}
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
	// (BuildInSteps: one step a frame)
	if (Steps.Num())
	{
		const TPair<FString, TFunction<void()>> S = Steps[0];
		Steps.RemoveAt(0);
		S.Value();
		if (StepProgress) StepProgress(1.f - float(Steps.Num()) / FMath::Max(1, StepsTotal), Steps.Num() ? Steps[0].Key : FString(TEXT("Ready")));
		if (!Steps.Num())
		{
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("%s built"), Data ? *Data->CourseName : TEXT("?"));
			if (StepsDone) StepsDone();
		}
		return;
	}
	if (!Turf.Grass.IsValid()) return;
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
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
