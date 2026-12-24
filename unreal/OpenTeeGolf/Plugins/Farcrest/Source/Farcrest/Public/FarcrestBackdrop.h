// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FarcrestTypes.h"
#include "FarcrestBackdrop.generated.h"

class UInstancedStaticMeshComponent;

/** A stretch of the ring that is left open, for a sea view or a valley mouth. */
USTRUCT(BlueprintType)
struct FARCREST_API FFarcrestGap
{
	GENERATED_BODY()

	/** Direction of the middle of the gap in degrees (0 = actor +X, 90 = +Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	float Direction = 0.0f;

	/** Angular width of the fully open part in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0", ClampMax = "360"))
	float Width = 50.0f;

	/** Degrees on each side over which the mountains shrink towards the gap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0", ClampMax = "180"))
	float Falloff = 25.0f;
};

/**
 * Surrounds a level with background mountains. Place it at the centre of the playable area, pick a mountain set
 * and a seed. Everything is drawn as instanced static meshes without collision.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Farcrest Backdrop"))
class FARCREST_API AFarcrestBackdrop : public AActor
{
	GENERATED_BODY()

public:
	AFarcrestBackdrop();

	/** Mountains to pick from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	TObjectPtr<UFarcrestMountainSet> MountainSet;

	/** Optional second set mixed into the outer rows (for example snowy peaks behind green hills). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	TObjectPtr<UFarcrestMountainSet> FarRowSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	int32 Seed = 1;

	/** Distance from the actor to the centre line of the first row, in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout", meta = (ClampMin = "10000", Units = "cm"))
	float Radius = 1400000.0f;

	/** Direction of the middle of the arc in degrees. Only matters when Arc Angle is below 360. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout")
	float ArcDirection = 0.0f;

	/** 360 = closed ring. Smaller values give an arc or, with a large radius, a straight-looking range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout", meta = (ClampMin = "5", ClampMax = "360"))
	float ArcAngle = 360.0f;

	/** Rows of mountains behind each other. More rows give more layered depth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout", meta = (ClampMin = "1", ClampMax = "5"))
	int32 Rows = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout", meta = (ClampMin = "0", Units = "cm"))
	float RowSpacing = 550000.0f;

	/** 1 = mountains just overlap. Higher packs them tighter, lower leaves valleys between them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout", meta = (ClampMin = "0.2", ClampMax = "3"))
	float Density = 1.0f;

	/** Random in / out shift of each mountain as a fraction of the row spacing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout", meta = (ClampMin = "0", ClampMax = "1"))
	float RadiusJitter = 0.3f;

	/** Parts of the ring to leave open. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Layout")
	TArray<FFarcrestGap> Gaps;

	/** Uniform size range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Size")
	FVector2D ScaleRange = FVector2D(0.9, 1.25);

	/** Extra vertical scale range. Above 1 exaggerates height, which usually reads well in the distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Size")
	FVector2D HeightScaleRange = FVector2D(1.0, 1.35);

	/** Largest stretch along the ring. Turns round massifs into range segments. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Size", meta = (ClampMin = "1", ClampMax = "3"))
	float MaxStretch = 1.4f;

	/** Size multiplier applied per row going outwards, so the far rows stand above the near ones. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Size", meta = (ClampMin = "0.5", ClampMax = "3"))
	float FarRowScale = 1.3f;

	/** How far the base of each mountain is pushed below the actor, to hide the skirt in uneven ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Size", meta = (Units = "cm"))
	float SinkDepth = 1500.0f;

	/** Random shift of the snow line per mountain in metres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Look", meta = (ClampMin = "0"))
	float SnowLineVariation = 120.0f;

	/** Random brightness variation per mountain. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Look", meta = (ClampMin = "0", ClampMax = "0.5"))
	float TintVariation = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Rendering")
	bool bCastShadows = true;

	/** Draw distance limit in centimetres. 0 = never culled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest|Rendering", meta = (ClampMin = "0", Units = "cm"))
	float MaxDrawDistance = 0.0f;

	/** Rebuilds the mountains from the current settings. Called automatically when a property changes. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Farcrest")
	void Regenerate();

	/** Picks a new seed and rebuilds. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Farcrest")
	void RandomizeSeed();

	UFUNCTION(BlueprintPure, Category = "Farcrest")
	int32 GetMountainCount() const { return PlacedCount; }

	UFUNCTION(BlueprintPure, Category = "Farcrest")
	int32 GetUniqueMeshCount() const { return MeshComponents.Num(); }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;

private:
	void ClearMountains();
	UInstancedStaticMeshComponent* ComponentFor(UStaticMesh* Mesh);
	float GapFactor(float AngleDeg) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> MeshComponents;

	int32 PlacedCount = 0;
	bool bBuilt = false;
};
