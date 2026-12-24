// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MistwrightTypes.h"
#include "MistwrightCard.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/**
 * A soft sheet of fog: the cheapest way to add mist to a spot. The card faces along the actor's X axis.
 *
 * The pattern is taken from the same world-space noise as the fog volumes, so cards that overlap each other or a
 * volume read as one body of fog. The card fades where it meets geometry and when the camera passes through it.
 */
UCLASS(BlueprintType, HideCategories = (Collision, Physics, Navigation, HLOD, Input, Replication, Cooking, DataLayers, WorldPartition))
class MISTWRIGHT_API AMistwrightCard : public AActor
{
	GENERATED_BODY()

public:
	AMistwrightCard();

	/** Width and height of the card in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright", meta = (ClampMin = "10"))
	FVector2D Size = FVector2D(2000, 1000);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	EMistwrightCardShape Shape = EMistwrightCardShape::Curved;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	EMistwrightCardLighting Lighting = EMistwrightCardLighting::Lit;

	/** Optional preset. Press Apply Preset (or call ApplyPreset) to copy it into Look. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	TObjectPtr<UMistwrightPreset> Preset;

	/** Height Fade, Top Softness and Roundness are not used by cards; everything else is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright", meta = (ShowOnlyInnerProperties))
	FMistwrightLook Look;

	/** How much fog the card stands for, in centimetres. Opacity = 1 - exp(-Density x Thickness). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Card", meta = (ClampMin = "1", UIMax = "5000"))
	float Thickness = 800.f;

	/** Distance over which the card dissolves into geometry behind it, in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Card", meta = (ClampMin = "1", UIMax = "2000"))
	float SoftDepth = 250.f;

	/** The card fades out as the camera comes closer than this, in centimetres, so walking through it never shows a hard plane. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Card", meta = (ClampMin = "1", UIMax = "3000"))
	float CameraFade = 600.f;

	/**
	 * How many times the fog is sampled through the card's thickness. 1 is a flat slice (cheapest). 3 or more gives the
	 * pattern depth and parallax and hides the sheet when it is seen at a slant. Cost rises with each sample.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Card", meta = (ClampMin = "1", ClampMax = "6"))
	int32 DepthSamples = 3;

	/** Strength of the fake volumetric shading (lit and shaded sides of the billows). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Card", meta = (ClampMin = "0", ClampMax = "1"))
	float ShadingStrength = 0.6f;

	/** Leave the card in the ray tracing scene (ray traced translucency, path tracer). Off keeps it raster only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Card")
	bool bVisibleInRayTracing = true;

	/** Sort order against other translucent objects. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Card")
	int32 SortPriority = 0;

	/** Copies the preset into Look and rebuilds. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Mistwright")
	void ApplyPreset();

	/** Pushes every setting to the material. Call after changing properties from Blueprint or C++. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void UpdateFog();

	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetLook(const FMistwrightLook& NewLook);

	/** Density multiplier for this card only. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetDensityMultiplier(float Multiplier);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	UPROPERTY(VisibleAnywhere, Category = "Mistwright")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> FlatMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CurvedMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CrossMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> LitMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FastMaterial;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;

	float DensityMultiplier = 1.f;
};
