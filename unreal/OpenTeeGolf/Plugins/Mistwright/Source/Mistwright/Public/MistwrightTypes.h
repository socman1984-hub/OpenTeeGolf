// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MistwrightTypes.generated.h"

/** How a fog volume is drawn. */
UENUM(BlueprintType)
enum class EMistwrightMode : uint8
{
	/** One translucent ray-marched pass. Needs no engine volumetric fog. Lit by sun, sky and up to four listed local lights; no shadows. */
	Marched,
	/** Injected into the engine's Volumetric Fog (the level needs an Exponential Height Fog with Volumetric Fog on). Shadows, light shafts, every light. */
	Volumetric,
	/** Volumetric near the camera, marched beyond the Volumetric Fog view distance, cross-faded. */
	Hybrid
};

/** Cost / quality of the marched mode. */
UENUM(BlueprintType)
enum class EMistwrightQuality : uint8
{
	/** 8 steps, one noise sample per step, no self shadowing. */
	Low,
	/** 14 steps, billow warp and detail, self shadowing. */
	Medium,
	/** 24 steps, billow warp and detail, self shadowing. */
	High
};

/** Card mesh shapes. */
UENUM(BlueprintType)
enum class EMistwrightCardShape : uint8
{
	/** Flat quad. */
	Flat,
	/** Gently curved sheet, hides the flat silhouette when seen at an angle. */
	Curved,
	/** Three crossed sheets for a puff that reads from any side. */
	Cross
};

/** How a fog card is lit. */
UENUM(BlueprintType)
enum class EMistwrightCardLighting : uint8
{
	/** Lit translucency: sun with shadows, sky, local lights, Lumen. */
	Lit,
	/** Unlit: sun and sky colour read from the view. Cheapest, no shadows, no local lights. */
	Fast
};

/** The look of a piece of fog. Shared by volumes, cards and presets. */
USTRUCT(BlueprintType)
struct MISTWRIGHT_API FMistwrightLook
{
	GENERATED_BODY()

	/** Extinction per metre at the thickest point. 0.02 is thin haze (about 200 m visibility), 0.3 is a wall (about 13 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright", meta = (ClampMin = "0", UIMax = "1"))
	float Density = 0.06f;

	/** Scattering colour of the fog. Keep it near white for water mist; tint for smoke, dust or swamp gas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	FLinearColor Color = FLinearColor(0.92f, 0.95f, 1.0f, 1.0f);

	/** Light the fog gives off by itself (nits per unit of density). Black for natural fog. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	FLinearColor Emissive = FLinearColor(0, 0, 0, 1);

	/** 0 = the same density from floor to top. 1 = concentrated at the floor and thinning quickly upwards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Shape", meta = (ClampMin = "0", ClampMax = "1"))
	float HeightFade = 0.5f;

	/** Fraction of the layer height over which the top dissolves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Shape", meta = (ClampMin = "0.01", ClampMax = "1"))
	float TopSoftness = 0.5f;

	/** Fraction of the footprint over which the sides dissolve. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Shape", meta = (ClampMin = "0.01", ClampMax = "1"))
	float EdgeSoftness = 0.45f;

	/** 0 = box footprint, 1 = ellipse footprint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Shape", meta = (ClampMin = "0", ClampMax = "1"))
	float Roundness = 0.7f;

	/** Size of the large billows in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Noise", meta = (ClampMin = "100", UIMax = "20000"))
	float NoiseScale = 2500.f;

	/** 0 = even sheet of fog. 1 = broken into separate drifting patches. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Noise", meta = (ClampMin = "0", ClampMax = "1"))
	float Patchiness = 0.45f;

	/** Amount of fine wisps on top of the large billows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Noise", meta = (ClampMin = "0", ClampMax = "1"))
	float Detail = 0.5f;

	/** How much the fog rolls and changes shape over time, independent of wind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Motion", meta = (ClampMin = "0", ClampMax = "2"))
	float Billow = 0.6f;

	/** How strongly the global Mistwright wind carries this fog. 0 = sheltered. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Motion", meta = (ClampMin = "0", ClampMax = "2"))
	float WindInfluence = 1.f;

	/** Extra constant drift in cm/s, added to the global wind (world space). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Motion")
	FVector LocalDrift = FVector::ZeroVector;

	/** Forward scattering: how strongly the fog glows when looking towards the sun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Light", meta = (ClampMin = "0", ClampMax = "0.95"))
	float SunScatter = 0.6f;

	/** Sun light multiplier (marched volumes and Fast cards). Lower it for fog in shade or indoors: these modes cannot see shadows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Light", meta = (ClampMin = "0", UIMax = "4"))
	float SunBrightness = 1.f;

	/** Sky light multiplier (marched volumes and Fast cards). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Light", meta = (ClampMin = "0", UIMax = "4"))
	float SkyBrightness = 1.f;

	/** How much the fog shades itself: darker base and far side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Light", meta = (ClampMin = "0", ClampMax = "1"))
	float SelfShadow = 0.6f;
};

/** A saved look plus suggested placement, applied to a volume or card with one click. */
UCLASS(BlueprintType)
class MISTWRIGHT_API UMistwrightPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** What this preset is for; shown as a tooltip in pickers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mistwright")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mistwright", meta = (ShowOnlyInnerProperties))
	FMistwrightLook Look;

	/** Suggested half size of a fog volume in centimetres. Applied only when "Apply Suggested Size" is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mistwright")
	FVector SuggestedExtent = FVector(3000, 3000, 400);

	/** Suggested thickness of the fog above the ground when Hug Ground is on, in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mistwright")
	float SuggestedLayerHeight = 300.f;
};
