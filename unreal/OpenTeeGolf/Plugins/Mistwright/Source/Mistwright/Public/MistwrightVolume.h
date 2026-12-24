// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MistwrightTypes.h"
#include "MistwrightVolume.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;
class ULocalLightComponent;

/**
 * A box of fog. Place it, size the box, pick a preset.
 *
 * The same settings drive three ways of drawing it (see EMistwrightMode). The fog pattern lives in world space, so
 * overlapping volumes and fog cards line up with each other.
 */
UCLASS(BlueprintType, HideCategories = (Collision, Physics, Navigation, HLOD, Input, Replication, Cooking, DataLayers, WorldPartition))
class MISTWRIGHT_API AMistwrightVolume : public AActor
{
	GENERATED_BODY()

public:
	AMistwrightVolume();

	/** Half size of the fog box in centimetres (before actor scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright", meta = (ClampMin = "10"))
	FVector Extent = FVector(3000, 3000, 400);

	/** How the fog is drawn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	EMistwrightMode Mode = EMistwrightMode::Marched;

	/** Step count and noise detail of the marched pass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright", meta = (EditCondition = "Mode != EMistwrightMode::Volumetric"))
	EMistwrightQuality Quality = EMistwrightQuality::Medium;

	/** Optional preset. Press Apply Preset (or call ApplyPreset) to copy it into Look. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	TObjectPtr<UMistwrightPreset> Preset;

	/** When applying a preset, also take its suggested box size and layer height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	bool bApplySuggestedSize = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright", meta = (ShowOnlyInnerProperties))
	FMistwrightLook Look;

	// ---- Ground hugging ------------------------------------------------------------------------------------------

	/** Make the fog follow the ground (and anything else that blocks the trace channel) inside the box. Needs a scan. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground")
	bool bHugGround = false;

	/** Thickness of the fog above the scanned ground, in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground", meta = (EditCondition = "bHugGround", ClampMin = "10"))
	float LayerHeight = 300.f;

	/** Scan grid size per side. 64 is enough for rolling terrain; raise it for small volumes around detailed geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground", meta = (EditCondition = "bHugGround", ClampMin = "8", ClampMax = "256"))
	int32 ScanResolution = 64;

	/** Collision channel the scan traces against. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground", meta = (EditCondition = "bHugGround"))
	TEnumAsByte<ECollisionChannel> ScanChannel = ECC_Visibility;

	/** Scan again when play begins (for procedural or streamed worlds). The saved scan is used otherwise. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground", meta = (EditCondition = "bHugGround"))
	bool bScanOnBeginPlay = false;

	/**
	 * Marched and Hybrid modes: the scanned ground inside the box shadows the fog from the sun, so fog behind a hill
	 * is dark as it is in Volumetric mode. Needs a scan (press Scan Ground), also when Hug Ground is off.
	 * Only ground inside the box casts these shadows, and only what blocks the scan channel.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground")
	bool bTerrainShadows = true;

	/** How far above the top of the box the shadow scan starts, in centimetres, so hills taller than the box still cast shadows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground", meta = (EditCondition = "bTerrainShadows", ClampMin = "0"))
	float ShadowScanHeight = 5000.f;

	/** How far past the sides of the box the shadow scan reaches, as a fraction of the box size. 1 = one box width on every side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Ground", meta = (EditCondition = "bTerrainShadows", ClampMin = "0", ClampMax = "3"))
	float ShadowScanMargin = 1.f;

	// ---- Local lights (marched mode) -----------------------------------------------------------------------------

	/** Point and spot lights that light the marched fog (first four are used). Volumetric mode sees every light by itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Local Lights")
	TArray<TObjectPtr<AActor>> LocalLights;

	/** Fill the list with the strongest lights touching the box when the fog is built and when play begins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Local Lights")
	bool bAutoGatherLights = true;

	/** Re-read light positions, colours and intensities this many times per second during play. 0 = only at begin play. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Local Lights", meta = (ClampMin = "0", ClampMax = "60"))
	float LightRefreshRate = 0.f;

	/** Glow strength of local lights in the marched fog. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Local Lights", meta = (ClampMin = "0", UIMax = "4"))
	float LocalLightBrightness = 1.f;

	// ---- Advanced ------------------------------------------------------------------------------------------------

	/** Multiplies density in Volumetric mode only, to balance it against the marched look. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Advanced", meta = (ClampMin = "0", UIMax = "4"))
	float VolumetricDensityScale = 1.f;

	/** Hybrid mode: view distance of the engine's Volumetric Fog in centimetres. 0 = read it from the level's Exponential Height Fog. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Advanced", meta = (ClampMin = "0"))
	float HybridDistance = 0.f;

	/** Sort order against other translucent objects. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright|Advanced")
	int32 SortPriority = 0;

	/** Copies the preset into Look and rebuilds. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Mistwright")
	void ApplyPreset();

	/** Traces the ground inside the box and stores the result with the actor. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Mistwright")
	void ScanGround();

	/**
	 * Supplies ground heights directly instead of scanning (procedural worlds, height maps you already have).
	 * Size x Size values, row by row along the local Y axis of the box; each value is the ground height as 0..1 of the box height above the box floor.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetGroundHeights(const TArray<float>& Heights, int32 Size);

	/**
	 * Supplies the heights that cast terrain shadows directly instead of scanning. Size x Size values laid out like Set
	 * Ground Heights, but covering the box plus Margin box sizes on every side; values may exceed 1 for ground that
	 * rises above the top of the box.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetShadowHeights(const TArray<float>& Heights, int32 Size, float Margin);

	/** Recomputes the terrain shadows for the current sun direction. Called for you when the sun moves. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void RefreshTerrainShadows();

	/** Finds the strongest local lights touching the box and stores them in Local Lights. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Mistwright")
	void GatherLights();

	/** Pushes every setting to the materials. Call after changing properties from Blueprint or C++. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void UpdateFog();

	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetMode(EMistwrightMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetQuality(EMistwrightQuality NewQuality);

	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetLook(const FMistwrightLook& NewLook);

	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetPreset(UMistwrightPreset* NewPreset);

	/** Density multiplier for this volume only (fade a volume in or out without touching Look). */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetDensityMultiplier(float Multiplier);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	UPROPERTY(VisibleAnywhere, Category = "Mistwright")
	TObjectPtr<UBoxComponent> Box;

	UPROPERTY(VisibleAnywhere, Category = "Mistwright")
	TObjectPtr<UStaticMeshComponent> MarchMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mistwright")
	TObjectPtr<UStaticMeshComponent> VolumetricMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MarchMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> VolumetricMaterial;

	/** Scanned ground heights, 0..1 of the box height, ScanSize x ScanSize, row = Y. */
	UPROPERTY()
	TArray<float> GroundHeights;

	/** Heights that cast terrain shadows, ShadowSize x ShadowSize over the box times ShadowCoverage; may exceed 1. Empty = use GroundHeights. */
	UPROPERTY()
	TArray<float> ShadowHeights;

	UPROPERTY()
	int32 ShadowSize = 0;

	UPROPERTY()
	float ShadowCoverage = 1.f;

	UPROPERTY()
	int32 ScanSize = 0;

private:
	void OnRootMoved(USceneComponent* Component, EUpdateTransformFlags Flags, ETeleportType Teleport);
	void RebuildGroundTexture();
	void ComputeShadowTops(TArray<float>& OutTops) const;
	void PushLights(UMaterialInstanceDynamic* Material);
	void PushCommon(UMaterialInstanceDynamic* Material, float DensityScale);
	float ResolveHybridDistance() const;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MarchMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VolumetricMID;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GroundTexture;

	float DensityMultiplier = 1.f;
	float GroundMin = 0.f;
	float GroundMax = 1.f;
	bool bGroundTextureDirty = true;
	FTimerHandle LightTimer;
	FDelegateHandle MoveHandle;
};
