// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "FarcrestMountainBaker.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/ScopedSlowTask.h"

#define LOCTEXT_NAMESPACE "FarcrestMountainBaker"

AFarcrestMountainBaker::AFarcrestMountainBaker()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsEditorOnlyActor = true;
	Preview = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Preview"));
	Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Preview->SetMobility(EComponentMobility::Static);
	SetRootComponent(Preview);
}

void AFarcrestMountainBaker::BakeMountain()
{
	if (OutputFolder.IsEmpty() || MountainName.IsEmpty())
	{
		return;
	}
	FScopedSlowTask Task(1.0f, LOCTEXT("Baking", "Generating and baking Farcrest mountain..."));
	Task.MakeDialog();
	Task.EnterProgressFrame(1.0f);
	if (UStaticMesh* Mesh = UFarcrestBakeLibrary::BakeMountain(Mountain, OutputFolder, MountainName, Bake, AddToSet))
	{
		Preview->SetStaticMesh(Mesh);
		if (AddToSet != nullptr)
		{
			UFarcrestBakeLibrary::SaveAsset(AddToSet);
		}
	}
}

void AFarcrestMountainBaker::RandomSeedAndBake()
{
	Mountain.Seed = FMath::RandRange(1, 999999);
	BakeMountain();
}

#undef LOCTEXT_NAMESPACE
