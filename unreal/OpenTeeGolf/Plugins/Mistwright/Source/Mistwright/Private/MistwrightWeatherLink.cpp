// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "MistwrightWeatherLink.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MistwrightSubsystem.h"
#include "TimerManager.h"

AMistwrightWeatherLink::AMistwrightWeatherLink()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AMistwrightWeatherLink::BeginPlay()
{
	Super::BeginPlay();
	SyncNow();
	GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &AMistwrightWeatherLink::SyncNow), 1.f / FMath::Clamp(UpdateRate, 0.1f, 60.f), true);
}

void AMistwrightWeatherLink::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(Timer);
	Super::EndPlay(EndPlayReason);
}

void AMistwrightWeatherLink::SyncNow()
{
	UWorld* World = GetWorld();
	UMistwrightSubsystem* Fog = World ? World->GetSubsystem<UMistwrightSubsystem>() : nullptr;
	if (!Fog)
	{
		return;
	}
	if (!Loaded || Loaded != Source.Get())
	{
		Loaded = Source.LoadSynchronous();
	}
	if (!Loaded)
	{
		return;
	}
	UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(Loaded);
	if (!Instance)
	{
		return;
	}
	FVector Direction = Fog->GetWindDirection();
	float Speed = Fog->GetWindSpeed();
	bool bWind = false;
	FLinearColor Vector;
	if (!WindDirectionParameter.IsNone() && Instance->GetVectorParameterValue(WindDirectionParameter, Vector))
	{
		Direction = FVector(Vector.R, Vector.G, 0.0);
		bWind = true;
	}
	float Scalar = 0.f;
	if (!WindSpeedParameter.IsNone() && Instance->GetScalarParameterValue(WindSpeedParameter, Scalar))
	{
		Speed = Scalar * WindSpeedScale;
		bWind = true;
	}
	if (bWind)
	{
		Fog->SetWind(Direction, Speed);
	}
	if (!FogParameter.IsNone() && Instance->GetScalarParameterValue(FogParameter, Scalar))
	{
		Fog->SetFogAmount(float(FMath::GetMappedRangeValueClamped(FogSourceRange, FogAmountRange, double(Scalar))));
	}
}

void UMistwrightLibrary::SetMistwrightWind(const UObject* WorldContextObject, FVector Direction, float SpeedMetresPerSecond)
{
	if (UMistwrightSubsystem* Fog = UMistwrightSubsystem::Get(WorldContextObject))
	{
		Fog->SetWind(Direction, SpeedMetresPerSecond);
	}
}

void UMistwrightLibrary::SetMistwrightFogAmount(const UObject* WorldContextObject, float Amount)
{
	if (UMistwrightSubsystem* Fog = UMistwrightSubsystem::Get(WorldContextObject))
	{
		Fog->SetFogAmount(Amount);
	}
}

float UMistwrightLibrary::GetMistwrightFogAmount(const UObject* WorldContextObject)
{
	const UMistwrightSubsystem* Fog = UMistwrightSubsystem::Get(WorldContextObject);
	return Fog ? Fog->GetFogAmount() : 1.f;
}
