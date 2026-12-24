// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MistwrightWeatherLink.generated.h"

class UMaterialParameterCollection;

/**
 * Optional bridge to an external weather system. Drop one in the level, point Source at any material parameter
 * collection and name the parameters that hold wind and fog amount; Mistwright then follows them.
 *
 * Mistwright has no dependency on the source: the collection is a soft reference and parameters are found by name.
 * A parameter that is left empty or does not exist is simply not followed.
 */
UCLASS(BlueprintType, HideCategories = (Collision, Physics, Navigation, HLOD, Input, Replication, Cooking, Rendering))
class MISTWRIGHT_API AMistwrightWeatherLink : public AActor
{
	GENERATED_BODY()

public:
	AMistwrightWeatherLink();

	/** The collection to read. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	TSoftObjectPtr<UMaterialParameterCollection> Source;

	/** Vector parameter holding the direction the wind blows towards (XY used). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	FName WindDirectionParameter = TEXT("WindDirection");

	/** Scalar parameter holding the wind speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	FName WindSpeedParameter = TEXT("WindSpeed");

	/** Multiplier that turns the wind speed of the source into metres per second (1 if it already is). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	float WindSpeedScale = 1.f;

	/** Scalar parameter holding how foggy the weather is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	FName FogParameter = TEXT("Fogginess");

	/** Source value range that maps onto Fog Amount Range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	FVector2D FogSourceRange = FVector2D(0, 1);

	/** Mistwright fog amount at the low and high end of the source range (1 = fog as authored). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright")
	FVector2D FogAmountRange = FVector2D(0.35f, 1.6f);

	/** Times per second the source is read. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mistwright", meta = (ClampMin = "0.1", ClampMax = "60"))
	float UpdateRate = 10.f;

	/** Reads the source once and applies it. Called automatically while playing. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Mistwright")
	void SyncNow();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> Loaded;

	FTimerHandle Timer;
};

/** Blueprint shortcuts to the Mistwright state of the world. */
UCLASS()
class MISTWRIGHT_API UMistwrightLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Sets the wind for every Mistwright fog. Direction is the way the wind blows towards; speed is in metres per second. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright", meta = (WorldContext = "WorldContextObject"))
	static void SetMistwrightWind(const UObject* WorldContextObject, FVector Direction, float SpeedMetresPerSecond);

	/** Multiplies the density of every Mistwright fog. 1 = as authored. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright", meta = (WorldContext = "WorldContextObject"))
	static void SetMistwrightFogAmount(const UObject* WorldContextObject, float Amount);

	UFUNCTION(BlueprintPure, Category = "Mistwright", meta = (WorldContext = "WorldContextObject"))
	static float GetMistwrightFogAmount(const UObject* WorldContextObject);
};
