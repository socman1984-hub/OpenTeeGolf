// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MistwrightSubsystem.generated.h"

class UMaterialParameterCollection;

/**
 * Global fog state for one world: wind and overall fog amount. It integrates the wind into a scroll offset and writes
 * the values to the material parameter collection MPC_Mistwright, which every Mistwright material reads.
 *
 * Drive it from your own weather system with SetWind / SetFogAmount, or drop an AMistwrightWeatherLink in the level to
 * copy the values from any material parameter collection.
 */
UCLASS()
class MISTWRIGHT_API UMistwrightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Sets the wind. Direction is the way the wind blows towards (world space, Z ignored); speed is in metres per second. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetWind(FVector Direction, float SpeedMetresPerSecond);

	/** Multiplies the density of every Mistwright fog in the world. 1 = as authored, 0 = no fog. */
	UFUNCTION(BlueprintCallable, Category = "Mistwright")
	void SetFogAmount(float Amount);

	UFUNCTION(BlueprintPure, Category = "Mistwright")
	FVector GetWindDirection() const { return WindDirection; }

	UFUNCTION(BlueprintPure, Category = "Mistwright")
	float GetWindSpeed() const { return WindSpeed; }

	UFUNCTION(BlueprintPure, Category = "Mistwright")
	float GetFogAmount() const { return FogAmount; }

	/** Distance the fog pattern has travelled so far, in centimetres. */
	UFUNCTION(BlueprintPure, Category = "Mistwright")
	FVector GetWindOffset() const { return FVector(WindOffset); }

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return true; }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	static UMistwrightSubsystem* Get(const UObject* WorldContextObject);

	/**
	 * Direction towards the sun: the visible directional light flagged as atmosphere sun light 0, or else the first
	 * visible directional light. Returns false when the world has none.
	 */
	static bool FindSunDirection(const UWorld* World, FVector& OutTowardsSun);

private:
	void Push();
	void TrackSun(float DeltaTime);

	FVector LastSunDirection = FVector::ZeroVector;
	double NextSunCheck = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> Collection;

	FVector WindDirection = FVector(1, 0, 0);
	float WindSpeed = 1.5f;
	float FogAmount = 1.f;
	FVector3d WindOffset = FVector3d::ZeroVector;
	bool bDirty = true;
};
