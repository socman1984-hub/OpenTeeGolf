// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FarcrestTypes.h"
#include "FarcrestWeatherLibrary.generated.h"

/**
 * Optional weather hooks. All Farcrest materials read two scalars from the material parameter collection
 * /Farcrest/Materials/MPC_Farcrest: "SnowCover" and "Wetness" (both 0..1). Drive them from any weather system,
 * either with these functions or with a plain Set Scalar Parameter Value on the collection.
 */
UCLASS()
class FARCREST_API UFarcrestWeatherLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 0 = snow only above each biome's snow line, 1 = snow down to the valley floor. */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Weather", meta = (WorldContext = "WorldContextObject"))
	static void SetFarcrestSnowCover(const UObject* WorldContextObject, float SnowCover);

	/** 0 = dry, 1 = soaked (darker, glossier rock and soil). */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Weather", meta = (WorldContext = "WorldContextObject"))
	static void SetFarcrestWetness(const UObject* WorldContextObject, float Wetness);

	/** Runs the terrain generator and returns the heights (metres, row-major). Slow: seconds at 1024. */
	UFUNCTION(BlueprintCallable, Category = "Farcrest|Generation")
	static bool GenerateMountainHeights(const FFarcrestMountainParams& Params, FFarcrestHeightfield& Heightfield);
};
