// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FarcrestTypes.h"
#include "FarcrestBakeLibrary.generated.h"

class UStaticMesh;
class UMaterialInterface;

USTRUCT(BlueprintType)
struct FARCRESTEDITOR_API FFarcrestBakeSettings
{
	GENERATED_BODY()

	/** Quads per side of the source mesh (the Nanite mesh). Empty border quads are dropped, so 384 gives roughly 100k triangles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "32", ClampMax = "1024"))
	int32 MeshQuads = 384;

	/** Size of the baked normal map. 0 = same as the simulation resolution. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	int32 NormalMapSize = 0;

	/** Size of the baked mask map (flow, deposit, occlusion). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	int32 MaskMapSize = 1024;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	bool bEnableNanite = true;

	/** Share of the source triangles kept in the non-Nanite LOD 0 (also the Nanite fallback mesh). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0.01", ClampMax = "1"))
	float Lod0Percent = 0.16f;

	/** Number of extra LODs, each a quarter of the previous one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0", ClampMax = "4"))
	int32 ExtraLods = 3;
};

/** Editor-only asset generation for Farcrest. Every function can be called from Blueprint editor utilities or Python. */
UCLASS()
class FARCRESTEDITOR_API UFarcrestBakeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Generates a mountain and saves SM_FC_<Name>, T_FC_<Name>_N, T_FC_<Name>_M and MI_FC_<Name> under ContentRoot
	 * (for example "/Game/Mountains"). Returns the static mesh.
	 */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static UStaticMesh* BakeMountain(const FFarcrestMountainParams& Params, const FString& ContentRoot, const FString& Name,
		const FFarcrestBakeSettings& Settings, UFarcrestMountainSet* AddToSet);

	/** Creates the detail texture, parameter collection, master material and biome instances under /Farcrest. */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static bool BuildSharedAssets();

	/** Loads or creates a mountain set asset. */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static UFarcrestMountainSet* GetOrCreateMountainSet(const FString& PackagePath, bool bClear);

	/** Adds every mountain of Source to Target (for mixed sets). */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static void AppendMountainSet(UFarcrestMountainSet* Target, const UFarcrestMountainSet* Source);

	/** A large, gently rolling ground disc for demo levels. Dips below zero inside the given sector to make room for water. */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static UStaticMesh* BakeGroundDisc(const FString& PackagePath, float RadiusMeters, float RollHeightMeters, float SeaDirection, float SeaWidth,
		UMaterialInterface* Material);

	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static bool SaveAsset(UObject* Asset);

	/** Triangle counts per LOD (index 0 first) and the Nanite source triangle count, for budget reports. */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static FString DescribeMesh(UStaticMesh* Mesh);

	/** Saves a material's usage flags so that cooked builds have them. */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Bake")
	static UMaterialInterface* BiomeMaterial(EFarcrestBiome Biome);
};
