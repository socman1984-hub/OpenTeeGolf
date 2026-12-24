// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "MistwrightVolume.h"

#include "MistwrightSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "TextureResource.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace MistwrightVolumePrivate
{
	const int32 MaxLights = 4;

	struct FLightEntry
	{
		const ULocalLightComponent* Light = nullptr;
		float Score = 0.f;
	};

	const ULocalLightComponent* FindLocalLight(const AActor* Actor)
	{
		return Actor ? Actor->FindComponentByClass<ULocalLightComponent>() : nullptr;
	}
}

AMistwrightVolume::AMistwrightVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(Extent);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetGenerateOverlapEvents(false);
	Box->ShapeColor = FColor(170, 200, 230);
	RootComponent = Box;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BoxMesh(TEXT("/Mistwright/Meshes/SM_MW_FogBox.SM_MW_FogBox"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MarchMat(TEXT("/Mistwright/Materials/M_MW_FogMarched.M_MW_FogMarched"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> VolumeMat(TEXT("/Mistwright/Materials/M_MW_FogVolumetric.M_MW_FogVolumetric"));
	MarchMaterial = MarchMat.Object;
	VolumetricMaterial = VolumeMat.Object;

	UStaticMesh* BoxAsset = BoxMesh.Object;
	auto Setup = [this, BoxAsset](UStaticMeshComponent* Mesh)
	{
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetStaticMesh(BoxAsset);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		Mesh->bAffectDynamicIndirectLighting = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->bReceivesDecals = false;
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->bVisibleInRayTracing = false;
		Mesh->bVisibleInReflectionCaptures = false;
		Mesh->bVisibleInRealTimeSkyCaptures = false;
	};
	MarchMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MarchMesh"));
	Setup(MarchMesh);
	VolumetricMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VolumetricMesh"));
	Setup(VolumetricMesh);
}

void AMistwrightVolume::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateFog();
}

void AMistwrightVolume::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (RootComponent && !MoveHandle.IsValid())
	{
		MoveHandle = RootComponent->TransformUpdated.AddUObject(this, &AMistwrightVolume::OnRootMoved);
	}
	UpdateFog();
}

void AMistwrightVolume::BeginPlay()
{
	Super::BeginPlay();
	if ((bHugGround || bTerrainShadows) && (bScanOnBeginPlay || GroundHeights.Num() == 0))
	{
		ScanGround();
	}
	if (bAutoGatherLights)
	{
		GatherLights();
	}
	UpdateFog();
	if (LightRefreshRate > 0.f)
	{
		GetWorldTimerManager().SetTimer(LightTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (MarchMID)
			{
				PushLights(MarchMID);
			}
		}), 1.f / LightRefreshRate, true);
	}
}

void AMistwrightVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(LightTimer);
	Super::EndPlay(EndPlayReason);
}

#if WITH_EDITOR
void AMistwrightVolume::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	bGroundTextureDirty = true;
	UpdateFog();
}
#endif

void AMistwrightVolume::OnRootMoved(USceneComponent* Component, EUpdateTransformFlags Flags, ETeleportType Teleport)
{
	UpdateFog();
}

void AMistwrightVolume::ApplyPreset()
{
	if (Preset)
	{
		Modify();
		Look = Preset->Look;
		if (bApplySuggestedSize)
		{
			Extent = Preset->SuggestedExtent;
			LayerHeight = Preset->SuggestedLayerHeight;
		}
		UpdateFog();
	}
}

void AMistwrightVolume::SetPreset(UMistwrightPreset* NewPreset)
{
	Preset = NewPreset;
	ApplyPreset();
}

void AMistwrightVolume::SetMode(EMistwrightMode NewMode)
{
	Mode = NewMode;
	UpdateFog();
}

void AMistwrightVolume::SetQuality(EMistwrightQuality NewQuality)
{
	Quality = NewQuality;
	UpdateFog();
}

void AMistwrightVolume::SetLook(const FMistwrightLook& NewLook)
{
	Look = NewLook;
	UpdateFog();
}

void AMistwrightVolume::SetDensityMultiplier(float Multiplier)
{
	DensityMultiplier = FMath::Max(0.f, Multiplier);
	UpdateFog();
}

float AMistwrightVolume::ResolveHybridDistance() const
{
	if (HybridDistance > 0.f)
	{
		return HybridDistance;
	}
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (const UExponentialHeightFogComponent* Fog = It->FindComponentByClass<UExponentialHeightFogComponent>())
			{
				if (Fog->bEnableVolumetricFog)
				{
					return Fog->VolumetricFogDistance;
				}
			}
		}
	}
	return 6000.f;
}

void AMistwrightVolume::UpdateFog()
{
	if (!Box || !MarchMesh || !VolumetricMesh || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}
	Extent = Extent.ComponentMax(FVector(10.0));
	if (!Box->GetUnscaledBoxExtent().Equals(Extent, 0.01))
	{
		Box->SetBoxExtent(Extent, false);
	}
	// The fog box mesh is a 100 cm cube centred on its origin.
	const FVector MeshScale = Extent / 50.0;
	MarchMesh->SetRelativeScale3D(MeshScale);
	VolumetricMesh->SetRelativeScale3D(MeshScale);

	const bool bMarch = Mode != EMistwrightMode::Volumetric;
	const bool bVolumetric = Mode != EMistwrightMode::Marched;
	MarchMesh->SetVisibility(bMarch);
	VolumetricMesh->SetVisibility(bVolumetric);
	MarchMesh->SetTranslucentSortPriority(SortPriority);

	if (bMarch && MarchMaterial)
	{
		if (!MarchMID || MarchMID->Parent != MarchMaterial)
		{
			MarchMID = UMaterialInstanceDynamic::Create(MarchMaterial, this);
		}
		if (MarchMesh->GetMaterial(0) != MarchMID)
		{
			MarchMesh->SetMaterial(0, MarchMID);
		}
		PushCommon(MarchMID, 1.f);
		const float Steps = Quality == EMistwrightQuality::Low ? 8.f : (Quality == EMistwrightQuality::Medium ? 14.f : 24.f);
		const float Near = Mode == EMistwrightMode::Hybrid ? ResolveHybridDistance() : 0.f;
		MarchMID->SetVectorParameterValue(TEXT("MW_March"), FLinearColor(Steps, float(uint8(Quality)), bHugGround && GroundTexture ? 1.f : 0.f, Near));
		PushLights(MarchMID);
	}
	if (bVolumetric && VolumetricMaterial)
	{
		if (!VolumetricMID || VolumetricMID->Parent != VolumetricMaterial)
		{
			VolumetricMID = UMaterialInstanceDynamic::Create(VolumetricMaterial, this);
		}
		if (VolumetricMesh->GetMaterial(0) != VolumetricMID)
		{
			VolumetricMesh->SetMaterial(0, VolumetricMID);
		}
		PushCommon(VolumetricMID, VolumetricDensityScale);
		VolumetricMID->SetVectorParameterValue(TEXT("MW_March"), FLinearColor(0.f, 2.f, bHugGround && GroundTexture ? 1.f : 0.f, 0.f));
	}
}

void AMistwrightVolume::PushCommon(UMaterialInstanceDynamic* Material, float DensityScale)
{
	if (bGroundTextureDirty)
	{
		RebuildGroundTexture();
	}
	const FTransform Xf = Box->GetComponentTransform();
	const FVector Scale = Xf.GetScale3D().GetAbs().ComponentMax(FVector(KINDA_SMALL_NUMBER));
	const FVector Half = Extent * Scale;
	const FQuat Rot = Xf.GetRotation();
	const FVector Origin = Xf.GetLocation();
	const FVector AxisX = Rot.GetAxisX() / Half.X;
	const FVector AxisY = Rot.GetAxisY() / Half.Y;
	const FVector AxisZ = Rot.GetAxisZ() / Half.Z;
	const float Layer = bHugGround ? FMath::Max(LayerHeight, 10.f) : float(Half.Z * 2.0);

	Material->SetVectorParameterValue(TEXT("MW_Origin"), FLinearColor(float(Origin.X), float(Origin.Y), float(Origin.Z), 0.f));
	Material->SetVectorParameterValue(TEXT("MW_AxisX"), FLinearColor(float(AxisX.X), float(AxisX.Y), float(AxisX.Z), 0.f));
	Material->SetVectorParameterValue(TEXT("MW_AxisY"), FLinearColor(float(AxisY.X), float(AxisY.Y), float(AxisY.Z), 0.f));
	Material->SetVectorParameterValue(TEXT("MW_AxisZ"), FLinearColor(float(AxisZ.X), float(AxisZ.Y), float(AxisZ.Z), 0.f));
	Material->SetVectorParameterValue(TEXT("MW_Extent"), FLinearColor(float(Half.X), float(Half.Y), float(Half.Z), Layer));
	Material->SetVectorParameterValue(TEXT("MW_Shape"), FLinearColor(Look.EdgeSoftness, Look.Roundness, Look.HeightFade, Look.TopSoftness));
	Material->SetVectorParameterValue(TEXT("MW_Noise"), FLinearColor(1.f / FMath::Max(Look.NoiseScale * 4.f, 100.f), Look.Patchiness, Look.Detail, Look.Billow));
	// Density is stored per metre; the shaders work per centimetre.
	Material->SetVectorParameterValue(TEXT("MW_Color"), FLinearColor(Look.Color.R, Look.Color.G, Look.Color.B, Look.Density * 0.01f * DensityScale * DensityMultiplier));
	Material->SetVectorParameterValue(TEXT("MW_Emissive"), FLinearColor(Look.Emissive.R, Look.Emissive.G, Look.Emissive.B, 0.f));
	Material->SetVectorParameterValue(TEXT("MW_Light"), FLinearColor(Look.SunScatter, Look.SunBrightness, Look.SkyBrightness, Look.SelfShadow));
	Material->SetVectorParameterValue(TEXT("MW_Wind"), FLinearColor(float(Look.LocalDrift.X), float(Look.LocalDrift.Y), float(Look.LocalDrift.Z), Look.WindInfluence));
	// The march only needs the part of the box the hugging layer can occupy; a thin layer then gets all the steps.
	float SlabLo = -1.f;
	float SlabHi = 1.f;
	if (bHugGround && GroundTexture)
	{
		SlabLo = FMath::Clamp(GroundMin * 2.f - 1.f, -1.f, 1.f);
		SlabHi = FMath::Clamp((FMath::Min(GroundMax, 1.f) + Layer / float(Half.Z * 2.0)) * 2.f - 1.f, SlabLo + 0.001f, 1.f);
	}
	Material->SetVectorParameterValue(TEXT("MW_Slab"), FLinearColor(SlabLo, SlabHi, bTerrainShadows && GroundTexture ? 1.f : 0.f, 0.f));
	if (GroundTexture)
	{
		Material->SetTextureParameterValue(TEXT("MW_GroundTex"), GroundTexture);
	}
}

void AMistwrightVolume::PushLights(UMaterialInstanceDynamic* Material)
{
	using namespace MistwrightVolumePrivate;
	static const FName PosNames[MaxLights] = { TEXT("MW_L0Pos"), TEXT("MW_L1Pos"), TEXT("MW_L2Pos"), TEXT("MW_L3Pos") };
	static const FName ColNames[MaxLights] = { TEXT("MW_L0Col"), TEXT("MW_L1Col"), TEXT("MW_L2Col"), TEXT("MW_L3Col") };
	static const FName DirNames[MaxLights] = { TEXT("MW_L0Dir"), TEXT("MW_L1Dir"), TEXT("MW_L2Dir"), TEXT("MW_L3Dir") };
	int32 Count = 0;
	for (const AActor* Actor : LocalLights)
	{
		if (Count >= MaxLights)
		{
			break;
		}
		const ULocalLightComponent* Light = FindLocalLight(Actor);
		if (!Light || !Light->IsVisible())
		{
			continue;
		}
		const FVector Pos = Light->GetComponentLocation();
		const FLinearColor Col = Light->GetColoredLightBrightness() * LocalLightBrightness;
		FVector Dir = FVector::ZeroVector;
		float CosOuter = -2.f;
		float CosInner = -2.f;
		if (const USpotLightComponent* Spot = Cast<USpotLightComponent>(Light))
		{
			Dir = Spot->GetForwardVector();
			const float Outer = FMath::DegreesToRadians(FMath::Clamp(Spot->OuterConeAngle, 1.f, 89.f));
			const float Inner = FMath::DegreesToRadians(FMath::Clamp(Spot->InnerConeAngle, 0.f, Spot->OuterConeAngle));
			CosOuter = FMath::Cos(Outer);
			CosInner = FMath::Max(FMath::Cos(Inner), CosOuter + 0.001f);
		}
		Material->SetVectorParameterValue(PosNames[Count], FLinearColor(float(Pos.X), float(Pos.Y), float(Pos.Z), Light->AttenuationRadius));
		Material->SetVectorParameterValue(ColNames[Count], FLinearColor(Col.R, Col.G, Col.B, CosInner));
		Material->SetVectorParameterValue(DirNames[Count], FLinearColor(float(Dir.X), float(Dir.Y), float(Dir.Z), CosOuter));
		++Count;
	}
	for (int32 Index = Count; Index < MaxLights; ++Index)
	{
		Material->SetVectorParameterValue(PosNames[Index], FLinearColor(0, 0, 0, 0));
		Material->SetVectorParameterValue(ColNames[Index], FLinearColor(0, 0, 0, -2.f));
		Material->SetVectorParameterValue(DirNames[Index], FLinearColor(0, 0, 0, -2.f));
	}
	Material->SetScalarParameterValue(TEXT("MW_LightCount"), float(Count));
}

void AMistwrightVolume::GatherLights()
{
	using namespace MistwrightVolumePrivate;
	UWorld* World = GetWorld();
	if (!World || !Box)
	{
		return;
	}
	const FBox Bounds = Box->Bounds.GetBox();
	TArray<FLightEntry> Found;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		const ULocalLightComponent* Light = FindLocalLight(*It);
		if (!Light || !Light->IsVisible())
		{
			continue;
		}
		const FVector Pos = Light->GetComponentLocation();
		const double DistSq = Bounds.ComputeSquaredDistanceToPoint(Pos);
		if (DistSq > FMath::Square(double(Light->AttenuationRadius)))
		{
			continue;
		}
		FLightEntry Entry;
		Entry.Light = Light;
		// Strong lights deep inside the box matter most.
		Entry.Score = Light->GetColoredLightBrightness().GetLuminance() / float(1.0 + DistSq * 1e-4);
		Found.Add(Entry);
	}
	Found.Sort([](const FLightEntry& A, const FLightEntry& B) { return A.Score > B.Score; });
	LocalLights.Reset();
	for (int32 Index = 0; Index < FMath::Min(Found.Num(), MaxLights); ++Index)
	{
		LocalLights.Add(Found[Index].Light->GetOwner());
	}
	if (MarchMID)
	{
		PushLights(MarchMID);
	}
}

void AMistwrightVolume::ScanGround()
{
	UWorld* World = GetWorld();
	if (!World || !Box)
	{
		return;
	}
	Modify();
	const int32 Size = FMath::Clamp(ScanResolution, 8, 256);
	const FTransform Xf = Box->GetComponentTransform();
	const FVector Scale = Xf.GetScale3D().GetAbs();
	const FVector Half = Extent * Scale;
	const FQuat Rot = Xf.GetRotation();
	const FVector Origin = Xf.GetLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MistwrightScan), true, this);
	GroundHeights.SetNumUninitialized(Size * Size);
	int32 Hits = 0;
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			// Texel centres, so the texture lines up with the box under clamp addressing.
			const double U = (X + 0.5) / Size * 2.0 - 1.0;
			const double V = (Y + 0.5) / Size * 2.0 - 1.0;
			const FVector Base = Origin + Rot.GetAxisX() * (U * Half.X) + Rot.GetAxisY() * (V * Half.Y);
			const FVector Top = Base + Rot.GetAxisZ() * Half.Z;
			const FVector Bottom = Base - Rot.GetAxisZ() * Half.Z;
			FHitResult Hit;
			float Height = 0.f;
			if (World->LineTraceSingleByChannel(Hit, Top, Bottom, ScanChannel, Params))
			{
				Height = Hit.bStartPenetrating ? 1.f : 1.f - Hit.Time;
				++Hits;
			}
			GroundHeights[Y * Size + X] = Height;
		}
	}
	ShadowHeights.Reset();
	ShadowSize = 0;
	if (bTerrainShadows)
	{
		// A second, wider grid for the ground that casts shadows: it reaches past the box by Shadow Scan Margin and
		// starts well above the lid, so hills beside and above the fog still shade it.
		ShadowCoverage = 1.f + 2.f * FMath::Clamp(ShadowScanMargin, 0.f, 3.f);
		ShadowSize = FMath::Clamp(FMath::RoundToInt(Size * ShadowCoverage), 8, 512);
		ShadowHeights.SetNumUninitialized(ShadowSize * ShadowSize);
		const double Head = FMath::Max(ShadowScanHeight, 0.f);
		const double FullHeight = FMath::Max(Half.Z * 2.0, 1.0);
		for (int32 Y = 0; Y < ShadowSize; ++Y)
		{
			for (int32 X = 0; X < ShadowSize; ++X)
			{
				const double U = ((X + 0.5) / ShadowSize * 2.0 - 1.0) * ShadowCoverage;
				const double V = ((Y + 0.5) / ShadowSize * 2.0 - 1.0) * ShadowCoverage;
				const FVector Base = Origin + Rot.GetAxisX() * (U * Half.X) + Rot.GetAxisY() * (V * Half.Y);
				const FVector High = Base + Rot.GetAxisZ() * (Half.Z + Head);
				const FVector Bottom = Base - Rot.GetAxisZ() * Half.Z;
				FHitResult Hit;
				float Caster = 0.f;
				if (World->LineTraceSingleByChannel(Hit, High, Bottom, ScanChannel, Params))
				{
					Caster = float((Hit.bStartPenetrating ? 1.0 : 1.0 - Hit.Time) * (FullHeight + Head) / FullHeight);
				}
				ShadowHeights[Y * ShadowSize + X] = Caster;
			}
		}
	}
	ScanSize = Size;
	bGroundTextureDirty = true;
	UE_LOG(LogTemp, Log, TEXT("Mistwright: %s scanned %d x %d, %d hits"), *GetName(), Size, Size, Hits);
	UpdateFog();
}

void AMistwrightVolume::RebuildGroundTexture()
{
	bGroundTextureDirty = false;
	GroundMin = 0.f;
	GroundMax = 1.f;
	if ((!bHugGround && !bTerrainShadows) || ScanSize < 2 || GroundHeights.Num() != ScanSize * ScanSize || !FApp::CanEverRender())
	{
		GroundTexture = nullptr;
		return;
	}
	UTexture2D* Texture = UTexture2D::CreateTransient(ScanSize, ScanSize, PF_FloatRGBA);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
	{
		GroundTexture = nullptr;
		return;
	}
	Texture->SRGB = false;
	Texture->Filter = TF_Bilinear;
	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	TArray<float> Tops;
	if (bTerrainShadows)
	{
		ComputeShadowTops(Tops);
	}
	GroundMin = 1.f;
	GroundMax = 0.f;
	if (FFloat16Color* Data = static_cast<FFloat16Color*>(Mip.BulkData.Lock(LOCK_READ_WRITE)))
	{
		for (int32 Index = 0; Index < GroundHeights.Num(); ++Index)
		{
			const float Ground = GroundHeights[Index];
			GroundMin = FMath::Min(GroundMin, Ground);
			GroundMax = FMath::Max(GroundMax, Ground);
			// R: ground height. G: height below which the fog is in the shadow of the ground. Both 0..1 of the box height.
			Data[Index].R = FFloat16(Ground);
			Data[Index].G = FFloat16(Tops.IsValidIndex(Index) ? FMath::Min(Tops[Index], 60000.f) : 0.f);
			Data[Index].B = FFloat16(0.f);
			Data[Index].A = FFloat16(1.f);
		}
	}
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	GroundTexture = Texture;
}

void AMistwrightVolume::SetGroundHeights(const TArray<float>& Heights, int32 Size)
{
	if (Size < 2 || Heights.Num() != Size * Size)
	{
		return;
	}
	Modify();
	GroundHeights = Heights;
	ScanSize = Size;
	bGroundTextureDirty = true;
	UpdateFog();
}

void AMistwrightVolume::SetShadowHeights(const TArray<float>& Heights, int32 Size, float Margin)
{
	if (Size < 2 || Heights.Num() != Size * Size)
	{
		return;
	}
	Modify();
	ShadowHeights = Heights;
	ShadowSize = Size;
	ShadowScanMargin = FMath::Max(Margin, 0.f);
	ShadowCoverage = 1.f + 2.f * ShadowScanMargin;
	bGroundTextureDirty = true;
	UpdateFog();
}

void AMistwrightVolume::RefreshTerrainShadows()
{
	if (bTerrainShadows && Mode != EMistwrightMode::Volumetric && GroundHeights.Num() > 0)
	{
		bGroundTextureDirty = true;
		UpdateFog();
	}
}

void AMistwrightVolume::ComputeShadowTops(TArray<float>& OutTops) const
{
	// For every cell: the height below which the fog is hidden from the sun by ground elsewhere in the box. Found by
	// walking from the cell towards the sun over the height grid and keeping the highest shadow edge that reaches it.
	const int32 Cells = ScanSize;
	const bool bOwnGrid = ShadowSize >= 2 && ShadowHeights.Num() == ShadowSize * ShadowSize;
	const TArray<float>& Casters = bOwnGrid ? ShadowHeights : GroundHeights;
	const int32 N = bOwnGrid ? ShadowSize : ScanSize;
	const float Coverage = bOwnGrid ? FMath::Max(ShadowCoverage, 1.f) : 1.f;
	OutTops.Reset();
	FVector Sun;
	if (Cells < 2 || N < 2 || Casters.Num() != N * N || !Box || !UMistwrightSubsystem::FindSunDirection(GetWorld(), Sun))
	{
		return;
	}
	OutTops.SetNumZeroed(Cells * Cells);
	const FTransform Xf = Box->GetComponentTransform();
	const FVector Half = Extent * Xf.GetScale3D().GetAbs().ComponentMax(FVector(KINDA_SMALL_NUMBER));
	const FQuat Rot = Xf.GetRotation();
	// Cells per centimetre travelled towards the sun, and box heights gained per centimetre.
	const double CellsX = FVector::DotProduct(Sun, Rot.GetAxisX()) / Half.X * (N * 0.5) / Coverage;
	const double CellsY = FVector::DotProduct(Sun, Rot.GetAxisY()) / Half.Y * (N * 0.5) / Coverage;
	const double Rise = FVector::DotProduct(Sun, Rot.GetAxisZ()) / (Half.Z * 2.0);
	if (Rise <= 0.0)
	{
		// Sun below the floor of the box: everything is in shadow.
		for (float& Top : OutTops)
		{
			Top = 60000.f;
		}
		return;
	}
	const double Fastest = FMath::Max(FMath::Abs(CellsX), FMath::Abs(CellsY));
	if (Fastest < 1e-9)
	{
		return;
	}
	// One step towards the sun moves exactly one cell along the faster axis ("lines") and a fraction of a cell along
	// the other. Lines are visited starting at the edge nearest the sun, so the line one step sunwards is already
	// done and each cell only needs it: shadow top = max(caster there, shadow top there) - the drop over one step.
	// That is one pass over the grid instead of a walk per cell.
	const double StepCm = 1.0 / Fastest;
	const bool bAlongX = FMath::Abs(CellsX) >= FMath::Abs(CellsY);
	const int32 Dir = (bAlongX ? CellsX : CellsY) > 0.0 ? 1 : -1;
	const float Side = float((bAlongX ? CellsY : CellsX) * StepCm);
	const float StepRise = float(Rise * StepCm);
	auto At = [N, bAlongX](int32 Line, int32 Across) { return bAlongX ? Across * N + Line : Line * N + Across; };
	TArray<float> Grid;
	Grid.SetNumZeroed(N * N);
	for (int32 Count = 1; Count < N; ++Count)
	{
		const int32 Line = Dir > 0 ? N - 1 - Count : Count;
		const int32 Sunward = Line + Dir;
		for (int32 Across = 0; Across < N; ++Across)
		{
			const float Pos = Across + Side;
			if (Pos < 0.f || Pos > N - 1)
			{
				continue;
			}
			const int32 A0 = FMath::Min(FMath::FloorToInt(Pos), N - 2);
			const float T = Pos - A0;
			const int32 I0 = At(Sunward, A0);
			const int32 I1 = At(Sunward, A0 + 1);
			const float Caster = FMath::Lerp(Casters[I0], Casters[I1], T);
			const float Above = FMath::Lerp(Grid[I0], Grid[I1], T);
			Grid[At(Line, Across)] = FMath::Max(FMath::Max(Caster, Above) - StepRise, 0.f);
		}
	}
	// Resample the caster-sized grid onto the cells of the box.
	for (int32 CellY = 0; CellY < Cells; ++CellY)
	{
		for (int32 CellX = 0; CellX < Cells; ++CellX)
		{
			const float X = (((CellX + 0.5f) / Cells * 2.f - 1.f) / Coverage + 1.f) * 0.5f * N - 0.5f;
			const float Y = (((CellY + 0.5f) / Cells * 2.f - 1.f) / Coverage + 1.f) * 0.5f * N - 0.5f;
			const int32 X0 = FMath::Clamp(FMath::FloorToInt(X), 0, N - 2);
			const int32 Y0 = FMath::Clamp(FMath::FloorToInt(Y), 0, N - 2);
			const float FX = FMath::Clamp(X - X0, 0.f, 1.f);
			const float FY = FMath::Clamp(Y - Y0, 0.f, 1.f);
			const float A = FMath::Lerp(Grid[Y0 * N + X0], Grid[Y0 * N + X0 + 1], FX);
			const float B = FMath::Lerp(Grid[(Y0 + 1) * N + X0], Grid[(Y0 + 1) * N + X0 + 1], FX);
			OutTops[CellY * Cells + CellX] = FMath::Lerp(A, B, FY);
		}
	}
}
