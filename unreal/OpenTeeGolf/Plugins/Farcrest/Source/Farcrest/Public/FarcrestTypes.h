// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FarcrestTypes.generated.h"

class UStaticMesh;

UENUM(BlueprintType)
enum class EFarcrestBiome : uint8
{
	Alpine,
	Desert,
	Hills,
	Forest,
	Volcanic,
	Arctic
};

/** Everything that defines one generated mountain. The same parameters always give the same mountain. */
USTRUCT(BlueprintType)
struct FARCREST_API FFarcrestMountainParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	EFarcrestBiome Biome = EFarcrestBiome::Alpine;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest")
	int32 Seed = 1;

	/** Height samples per side of the simulation: 512, 1024 or 2048. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "256", ClampMax = "2048"))
	int32 Resolution = 1024;

	/** Footprint of the square piece in metres. 0 = typical value for the biome. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0"))
	float SizeMeters = 0.0f;

	/** Height of the highest summit in metres. 0 = typical value for the biome, varied by the seed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0"))
	float ReliefMeters = 0.0f;

	/** Sharpness of ridges and steepness of faces. 0 = from the seed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0", ClampMax = "2"))
	float Ruggedness = 0.0f;

	/** Amount of fine gully erosion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0", ClampMax = "2"))
	float Erosion = 1.0f;

	/** Number of main summits. 0 = from the seed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farcrest", meta = (ClampMin = "0", ClampMax = "8"))
	int32 Summits = 0;
};

/** Result of the terrain synthesis: heights plus the masks the material uses. */
USTRUCT(BlueprintType)
struct FARCREST_API FFarcrestHeightfield
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Farcrest")
	int32 Resolution = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Farcrest")
	float SizeMeters = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Farcrest")
	float ReliefMeters = 0.0f;

	/** Row-major heights in metres. */
	UPROPERTY(BlueprintReadOnly, Category = "Farcrest")
	TArray<float> Heights;

	TArray<float> Flow;
	TArray<float> Deposit;
	TArray<float> Occlusion;
	TArray<uint8> Outside;
};

USTRUCT(BlueprintType)
struct FARCREST_API FFarcrestMountainEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farcrest")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farcrest")
	EFarcrestBiome Biome = EFarcrestBiome::Alpine;

	/** Footprint of the mesh in metres at scale 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farcrest")
	float SizeMeters = 9000.0f;

	/** Summit height in metres at scale 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farcrest")
	float ReliefMeters = 2000.0f;

	/** Relative chance of being picked by a backdrop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farcrest", meta = (ClampMin = "0"))
	float Weight = 1.0f;
};

/** A list of mountain meshes a backdrop picks from. One set per biome ships with the plugin; make your own to mix biomes. */
UCLASS(BlueprintType)
class FARCREST_API UFarcrestMountainSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farcrest")
	TArray<FFarcrestMountainEntry> Mountains;
};

/** Runs the terrain synthesis. Pure CPU work, usable in the editor and at runtime (takes seconds at 1024). */
namespace Farcrest
{
	FARCREST_API bool GenerateHeightfield(const FFarcrestMountainParams& Params, FFarcrestHeightfield& Out);
	/** Fills in the zero "automatic" fields of the parameters with the values the generator would use. */
	FARCREST_API FFarcrestMountainParams ResolveParams(const FFarcrestMountainParams& Params);
	/** Tileable gradient noise for texture generation. */
	FARCREST_API float PeriodicNoise(float X, float Y, int32 Period, uint32 Seed);
}
