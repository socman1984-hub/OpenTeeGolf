// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "MistwrightSubsystem.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MistwrightVolume.h"

namespace MistwrightSubsystemPrivate
{
	// The scroll offset wraps here so single precision in the shader keeps centimetre accuracy.
	const double WrapDistance = 8388608.0; // 2^23 cm, about 84 km
}

UMistwrightSubsystem* UMistwrightSubsystem::Get(const UObject* WorldContextObject)
{
	if (GEngine)
	{
		if (const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
		{
			return World->GetSubsystem<UMistwrightSubsystem>();
		}
	}
	return nullptr;
}

bool UMistwrightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::Editor || WorldType == EWorldType::PIE;
}

void UMistwrightSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	Collection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Mistwright/Materials/MPC_Mistwright.MPC_Mistwright"));
	bDirty = true;
}

TStatId UMistwrightSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMistwrightSubsystem, STATGROUP_Tickables);
}

void UMistwrightSubsystem::SetWind(FVector Direction, float SpeedMetresPerSecond)
{
	Direction.Z = 0;
	if (!Direction.Normalize())
	{
		Direction = FVector(1, 0, 0);
	}
	WindDirection = Direction;
	WindSpeed = FMath::Max(0.f, SpeedMetresPerSecond);
	bDirty = true;
}

void UMistwrightSubsystem::SetFogAmount(float Amount)
{
	FogAmount = FMath::Max(0.f, Amount);
	bDirty = true;
}

void UMistwrightSubsystem::Tick(float DeltaTime)
{
	using namespace MistwrightSubsystemPrivate;
	TrackSun(DeltaTime);
	if (WindSpeed > 0.f && DeltaTime > 0.f)
	{
		WindOffset += FVector3d(WindDirection) * double(WindSpeed) * 100.0 * double(FMath::Min(DeltaTime, 0.25f));
		WindOffset.X = FMath::Fmod(WindOffset.X, WrapDistance);
		WindOffset.Y = FMath::Fmod(WindOffset.Y, WrapDistance);
		bDirty = true;
	}
	if (bDirty)
	{
		Push();
	}
}

void UMistwrightSubsystem::Push()
{
	UWorld* World = GetWorld();
	if (!World || !Collection)
	{
		return;
	}
	if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(Collection))
	{
		Instance->SetVectorParameterValue(TEXT("WindOffset"), FLinearColor(float(WindOffset.X), float(WindOffset.Y), float(WindOffset.Z), 0.f));
		Instance->SetVectorParameterValue(TEXT("Wind"), FLinearColor(float(WindDirection.X), float(WindDirection.Y), 0.f, WindSpeed));
		Instance->SetScalarParameterValue(TEXT("FogAmount"), FogAmount);
		bDirty = false;
	}
}

bool UMistwrightSubsystem::FindSunDirection(const UWorld* World, FVector& OutTowardsSun)
{
	if (!World)
	{
		return false;
	}
	const UDirectionalLightComponent* Best = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		const UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!Light || !Light->IsVisible())
		{
			continue;
		}
		if (Light->IsUsedAsAtmosphereSunLight() && Light->GetAtmosphereSunLightIndex() == 0)
		{
			Best = Light;
			break;
		}
		if (!Best)
		{
			Best = Light;
		}
	}
	if (!Best)
	{
		return false;
	}
	OutTowardsSun = -Best->GetForwardVector();
	return true;
}

void UMistwrightSubsystem::TrackSun(float DeltaTime)
{
	// Four checks a second are plenty for a moving sun; the shadows are only rebuilt when it has turned a little.
	const double Now = FPlatformTime::Seconds();
	if (Now < NextSunCheck)
	{
		return;
	}
	NextSunCheck = Now + 0.25;
	UWorld* World = GetWorld();
	FVector Sun;
	if (!FindSunDirection(World, Sun))
	{
		return;
	}
	if (FVector::DotProduct(Sun, LastSunDirection) > 0.99999)
	{
		return;
	}
	LastSunDirection = Sun;
	for (TActorIterator<AMistwrightVolume> It(World); It; ++It)
	{
		It->RefreshTerrainShadows();
	}
}
