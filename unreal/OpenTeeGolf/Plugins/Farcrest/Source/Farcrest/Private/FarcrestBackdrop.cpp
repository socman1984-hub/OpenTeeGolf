// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "FarcrestBackdrop.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Math/RandomStream.h"

AFarcrestBackdrop::AFarcrestBackdrop()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

void AFarcrestBackdrop::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Regenerate();
}

void AFarcrestBackdrop::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	// Cooked levels do not run construction scripts, so build here when nothing has been built yet.
	if (!bBuilt && !HasAnyFlags(RF_ClassDefaultObject) && GetWorld() != nullptr)
	{
		Regenerate();
	}
}

void AFarcrestBackdrop::RandomizeSeed()
{
	Seed = FMath::RandRange(1, 999999);
	Regenerate();
}

void AFarcrestBackdrop::ClearMountains()
{
	for (UInstancedStaticMeshComponent* Component : MeshComponents)
	{
		if (Component != nullptr)
		{
			Component->DestroyComponent();
		}
	}
	MeshComponents.Reset();
	PlacedCount = 0;
}

UInstancedStaticMeshComponent* AFarcrestBackdrop::ComponentFor(UStaticMesh* Mesh)
{
	for (UInstancedStaticMeshComponent* Component : MeshComponents)
	{
		if (Component != nullptr && Component->GetStaticMesh() == Mesh)
		{
			return Component;
		}
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bCastShadows);
	Component->bCastFarShadow = bCastShadows;
	Component->bAffectDistanceFieldLighting = false;
	Component->bAffectDynamicIndirectLighting = false;
	Component->bReceivesDecals = false;
	Component->SetNumCustomDataFloats(4);
	if (MaxDrawDistance > 0.0f)
	{
		Component->SetCullDistances(0, FMath::RoundToInt32(MaxDrawDistance));
	}
	Component->SetupAttachment(GetRootComponent());
	Component->RegisterComponent();
	MeshComponents.Add(Component);
	return Component;
}

float AFarcrestBackdrop::GapFactor(float AngleDeg) const
{
	float Factor = 1.0f;
	for (const FFarcrestGap& Gap : Gaps)
	{
		const float Delta = FMath::Abs(FMath::FindDeltaAngleDegrees(AngleDeg, Gap.Direction));
		const float Half = Gap.Width * 0.5f;
		if (Delta <= Half)
		{
			return 0.0f;
		}
		if (Gap.Falloff > KINDA_SMALL_NUMBER)
		{
			Factor = FMath::Min(Factor, FMath::SmoothStep(0.0f, 1.0f, (Delta - Half) / Gap.Falloff));
		}
	}
	return Factor;
}

void AFarcrestBackdrop::Regenerate()
{
	ClearMountains();
	bBuilt = true;
	if (GetWorld() == nullptr || GetRootComponent() == nullptr || !GetRootComponent()->IsRegistered())
	{
		bBuilt = false;
		return;
	}

	auto Collect = [](const UFarcrestMountainSet* Set, TArray<const FFarcrestMountainEntry*>& Out, float& TotalWeight)
	{
		TotalWeight = 0.0f;
		if (Set == nullptr)
		{
			return;
		}
		for (const FFarcrestMountainEntry& Entry : Set->Mountains)
		{
			if (Entry.Mesh != nullptr && Entry.Weight > 0.0f && Entry.SizeMeters > 1.0f)
			{
				Out.Add(&Entry);
				TotalWeight += Entry.Weight;
			}
		}
	};

	TArray<const FFarcrestMountainEntry*> Near, Far;
	float NearWeight = 0.0f, FarWeight = 0.0f;
	Collect(MountainSet, Near, NearWeight);
	Collect(FarRowSet, Far, FarWeight);
	if (Near.Num() == 0)
	{
		return;
	}

	FRandomStream Rng(Seed);
	const float ArcStart = ArcAngle >= 359.9f ? 0.0f : ArcDirection - ArcAngle * 0.5f;
	const float ArcSpan = FMath::Min(ArcAngle, 360.0f);
	const bool bClosed = ArcAngle >= 359.9f;

	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const bool bUseFar = Row > 0 && Far.Num() > 0;
		const TArray<const FFarcrestMountainEntry*>& Pool = bUseFar ? Far : Near;
		const float PoolWeight = bUseFar ? FarWeight : NearWeight;
		const float RowRadius = Radius + RowSpacing * static_cast<float>(Row);
		const float RowScale = FMath::Pow(FarRowScale, static_cast<float>(Row));
		const float StartOffset = Rng.FRandRange(0.0f, 20.0f);
		float Angle = 0.0f;
		const FFarcrestMountainEntry* Previous = nullptr;

		while (Angle < ArcSpan)
		{
			const FFarcrestMountainEntry* Entry = nullptr;
			for (int32 Try = 0; Try < 4; ++Try)
			{
				float Pick = Rng.FRandRange(0.0f, PoolWeight);
				for (const FFarcrestMountainEntry* Candidate : Pool)
				{
					Pick -= Candidate->Weight;
					Entry = Candidate;
					if (Pick <= 0.0f)
					{
						break;
					}
				}
				if (Entry != Previous || Pool.Num() == 1)
				{
					break;
				}
			}
			Previous = Entry;

			const float Uniform = Rng.FRandRange(ScaleRange.X, ScaleRange.Y) * RowScale;
			const float Stretch = Rng.FRandRange(1.0f, FMath::Max(1.0f, MaxStretch));
			const float HeightScale = Rng.FRandRange(HeightScaleRange.X, HeightScaleRange.Y);
			const float JitterR = Rng.FRandRange(-1.0f, 1.0f);
			const float YawJitter = Rng.FRandRange(-18.0f, 18.0f);
			const bool bFlip = Rng.FRand() < 0.5f;
			const float SnowShift = Rng.FRandRange(-1.0f, 1.0f) * SnowLineVariation;
			const float Tint = Rng.FRandRange(-1.0f, 1.0f) * TintVariation;

			// The massif covers roughly two thirds of its square tile.
			const float WidthCm = Entry->SizeMeters * 100.0f * Uniform * Stretch * 0.62f;
			const float StepDeg = FMath::RadiansToDegrees(WidthCm / RowRadius) / FMath::Max(0.2f, Density);
			const float MidLocal = Angle + StepDeg * 0.5f;
			Angle += StepDeg;
			if (!bClosed && MidLocal > ArcSpan)
			{
				break;
			}
			const float WorldAngle = ArcStart + StartOffset * (bClosed ? 1.0f : 0.0f) + MidLocal;
			float Factor = GapFactor(WorldAngle);
			if (!bClosed)
			{
				// Ends of an open arc taper off like the sides of a gap.
				const float EdgeDeg = FMath::Min(MidLocal, ArcSpan - MidLocal);
				Factor *= FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(EdgeDeg / FMath::Max(1.0f, StepDeg * 1.5f) + 0.35f, 0.0f, 1.0f));
			}
			if (Factor <= 0.02f)
			{
				continue;
			}

			const float Rad = FMath::DegreesToRadians(WorldAngle);
			const float Dist = RowRadius + JitterR * RadiusJitter * RowSpacing * 0.5f;
			const float SizeXY = Uniform * FMath::Lerp(0.55f, 1.0f, Factor);
			const float SizeZ = Uniform * HeightScale * FMath::Lerp(0.3f, 1.0f, Factor);
			const FVector Scale(SizeXY * Stretch, SizeXY, SizeZ);
			const FVector Location(FMath::Cos(Rad) * Dist, FMath::Sin(Rad) * Dist, -SinkDepth * SizeZ);
			const FRotator Rotation(0.0f, WorldAngle + 90.0f + YawJitter + (bFlip ? 180.0f : 0.0f), 0.0f);

			UInstancedStaticMeshComponent* Component = ComponentFor(Entry->Mesh);
			const int32 Index = Component->AddInstance(FTransform(Rotation, Location, Scale), false);
			const TArray<float> Custom = { SnowShift, Tint, static_cast<float>(Scale.Z / Scale.X) - 1.0f, static_cast<float>(Scale.Z / Scale.Y) - 1.0f };
			Component->SetCustomData(Index, Custom, false);
			++PlacedCount;
		}
	}

	for (UInstancedStaticMeshComponent* Component : MeshComponents)
	{
		Component->MarkRenderStateDirty();
	}
}
