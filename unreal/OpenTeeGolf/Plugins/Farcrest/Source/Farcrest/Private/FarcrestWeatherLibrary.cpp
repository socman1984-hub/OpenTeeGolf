// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "FarcrestWeatherLibrary.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace FarcrestWeatherPrivate
{
	static void SetCollectionScalar(const UObject* WorldContextObject, FName Name, float Value)
	{
		UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
		if (World == nullptr)
		{
			return;
		}
		static TWeakObjectPtr<UMaterialParameterCollection> Cached;
		UMaterialParameterCollection* Collection = Cached.Get();
		if (Collection == nullptr)
		{
			Collection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Farcrest/Materials/MPC_Farcrest.MPC_Farcrest"));
			Cached = Collection;
		}
		if (Collection != nullptr)
		{
			if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(Collection))
			{
				Instance->SetScalarParameterValue(Name, FMath::Clamp(Value, 0.0f, 1.0f));
			}
		}
	}
}

void UFarcrestWeatherLibrary::SetFarcrestSnowCover(const UObject* WorldContextObject, float SnowCover)
{
	FarcrestWeatherPrivate::SetCollectionScalar(WorldContextObject, TEXT("SnowCover"), SnowCover);
}

void UFarcrestWeatherLibrary::SetFarcrestWetness(const UObject* WorldContextObject, float Wetness)
{
	FarcrestWeatherPrivate::SetCollectionScalar(WorldContextObject, TEXT("Wetness"), Wetness);
}

bool UFarcrestWeatherLibrary::GenerateMountainHeights(const FFarcrestMountainParams& Params, FFarcrestHeightfield& Heightfield)
{
	return Farcrest::GenerateHeightfield(Params, Heightfield);
}
