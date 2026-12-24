// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FarcrestBakeLibrary.h"
#include "FarcrestMountainBaker.generated.h"

class UStaticMeshComponent;

/**
 * Editor-only helper for making new mountains. Drop it in a level, choose a biome and a seed and press
 * "Bake Mountain": the mesh, its two textures and its material instance are saved under Output Folder and the
 * result is shown on this actor. The actor itself is never cooked.
 */
UCLASS(meta = (DisplayName = "Farcrest Mountain Baker"))
class FARCRESTEDITOR_API AFarcrestMountainBaker : public AActor
{
	GENERATED_BODY()

public:
	AFarcrestMountainBaker();

	UPROPERTY(EditAnywhere, Category = "Farcrest")
	FFarcrestMountainParams Mountain;

	UPROPERTY(EditAnywhere, Category = "Farcrest")
	FFarcrestBakeSettings Bake;

	/** Content folder that receives Meshes, Textures and Materials sub folders. */
	UPROPERTY(EditAnywhere, Category = "Farcrest")
	FString OutputFolder = TEXT("/Game/Farcrest");

	/** Asset base name, for example "MyPeak_01". Existing assets of the same name are overwritten. */
	UPROPERTY(EditAnywhere, Category = "Farcrest")
	FString MountainName = TEXT("Custom_01");

	/** Optional set that the baked mountain is appended to, so backdrops can pick it. */
	UPROPERTY(EditAnywhere, Category = "Farcrest")
	TObjectPtr<UFarcrestMountainSet> AddToSet;

	/** Generates and saves the mountain. Takes a few seconds at 1024 and up to a minute at 2048. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Farcrest")
	void BakeMountain();

	/** Picks a new seed and bakes again under the same name. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Farcrest")
	void RandomSeedAndBake();

	virtual bool IsEditorOnly() const override { return true; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Farcrest")
	TObjectPtr<UStaticMeshComponent> Preview;
};
