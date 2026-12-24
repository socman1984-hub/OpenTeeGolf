// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "MistwrightCard.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AMistwrightCard::AMistwrightCard()
{
	PrimaryActorTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Flat(TEXT("/Mistwright/Meshes/SM_MW_CardFlat.SM_MW_CardFlat"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Curved(TEXT("/Mistwright/Meshes/SM_MW_CardCurved.SM_MW_CardCurved"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cross(TEXT("/Mistwright/Meshes/SM_MW_CardCross.SM_MW_CardCross"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lit(TEXT("/Mistwright/Materials/M_MW_CardLit.M_MW_CardLit"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fast(TEXT("/Mistwright/Materials/M_MW_CardFast.M_MW_CardFast"));
	FlatMesh = Flat.Object;
	CurvedMesh = Curved.Object;
	CrossMesh = Cross.Object;
	LitMaterial = Lit.Object;
	FastMaterial = Fast.Object;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetStaticMesh(CurvedMesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->bAffectDynamicIndirectLighting = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->bReceivesDecals = false;
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetupAttachment(RootComponent);
}

void AMistwrightCard::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateFog();
}

void AMistwrightCard::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	UpdateFog();
}

#if WITH_EDITOR
void AMistwrightCard::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	UpdateFog();
}
#endif

void AMistwrightCard::ApplyPreset()
{
	if (Preset)
	{
		Modify();
		Look = Preset->Look;
		UpdateFog();
	}
}

void AMistwrightCard::SetLook(const FMistwrightLook& NewLook)
{
	Look = NewLook;
	UpdateFog();
}

void AMistwrightCard::SetDensityMultiplier(float Multiplier)
{
	DensityMultiplier = FMath::Max(0.f, Multiplier);
	UpdateFog();
}

void AMistwrightCard::UpdateFog()
{
	if (!Mesh || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}
	UStaticMesh* Wanted = Shape == EMistwrightCardShape::Flat ? FlatMesh : (Shape == EMistwrightCardShape::Curved ? CurvedMesh : CrossMesh);
	if (Wanted && Mesh->GetStaticMesh() != Wanted)
	{
		Mesh->SetStaticMesh(Wanted);
	}
	// Card meshes are 100 cm wide (Y) and 100 cm tall (Z); depth (X) follows the width.
	const FVector2D Clamped = Size.ComponentMax(FVector2D(10.0, 10.0));
	const FVector WantedScale(Clamped.X / 100.0, Clamped.X / 100.0, Clamped.Y / 100.0);
	if (!Mesh->GetRelativeScale3D().Equals(WantedScale, 1e-4))
	{
		Mesh->SetRelativeScale3D(WantedScale);
	}
	Mesh->SetTranslucentSortPriority(SortPriority);
	if (Mesh->bVisibleInRayTracing != bVisibleInRayTracing)
	{
		Mesh->SetVisibleInRayTracing(bVisibleInRayTracing);
	}

	UMaterialInterface* Parent = Lighting == EMistwrightCardLighting::Lit ? LitMaterial : FastMaterial;
	if (!Parent)
	{
		return;
	}
	if (!MID || MID->Parent != Parent)
	{
		MID = UMaterialInstanceDynamic::Create(Parent, this);
	}
	if (Mesh->GetMaterial(0) != MID)
	{
		Mesh->SetMaterial(0, MID);
	}
	MID->SetVectorParameterValue(TEXT("MW_Shape"), FLinearColor(Look.EdgeSoftness, Look.Roundness, Look.HeightFade, Look.TopSoftness));
	MID->SetVectorParameterValue(TEXT("MW_Noise"), FLinearColor(1.f / FMath::Max(Look.NoiseScale * 4.f, 100.f), Look.Patchiness, Look.Detail, Look.Billow));
	MID->SetVectorParameterValue(TEXT("MW_Color"), FLinearColor(Look.Color.R, Look.Color.G, Look.Color.B, Look.Density * 0.01f * DensityMultiplier));
	MID->SetVectorParameterValue(TEXT("MW_Emissive"), FLinearColor(Look.Emissive.R, Look.Emissive.G, Look.Emissive.B, 0.f));
	MID->SetVectorParameterValue(TEXT("MW_Light"), FLinearColor(Look.SunScatter, Look.SunBrightness, Look.SkyBrightness, Look.SelfShadow));
	MID->SetVectorParameterValue(TEXT("MW_Wind"), FLinearColor(float(Look.LocalDrift.X), float(Look.LocalDrift.Y), float(Look.LocalDrift.Z), Look.WindInfluence));
	MID->SetVectorParameterValue(TEXT("MW_Card"), FLinearColor(Thickness, SoftDepth, CameraFade, ShadingStrength));
	MID->SetScalarParameterValue(TEXT("MW_CardSteps"), float(FMath::Clamp(DepthSamples, 1, 6)));
}
