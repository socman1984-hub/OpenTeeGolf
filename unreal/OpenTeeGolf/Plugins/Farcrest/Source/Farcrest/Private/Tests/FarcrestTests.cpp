// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FarcrestBackdrop.h"
#include "FarcrestTypes.h"

namespace FarcrestTests
{
	static FFarcrestMountainParams SmallParams(EFarcrestBiome Biome, int32 Seed)
	{
		FFarcrestMountainParams Params;
		Params.Biome = Biome;
		Params.Seed = Seed;
		Params.Resolution = 256;
		return Params;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarcrestGeneratorDeterministicTest, "Farcrest.Generator.Deterministic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FFarcrestGeneratorDeterministicTest::RunTest(const FString& Parameters)
{
	FFarcrestHeightfield A, B, C;
	TestTrue(TEXT("Generate A"), Farcrest::GenerateHeightfield(FarcrestTests::SmallParams(EFarcrestBiome::Alpine, 5), A));
	TestTrue(TEXT("Generate B"), Farcrest::GenerateHeightfield(FarcrestTests::SmallParams(EFarcrestBiome::Alpine, 5), B));
	TestTrue(TEXT("Generate C"), Farcrest::GenerateHeightfield(FarcrestTests::SmallParams(EFarcrestBiome::Alpine, 6), C));
	TestEqual(TEXT("Same size"), A.Heights.Num(), B.Heights.Num());
	bool bSame = A.Heights.Num() == B.Heights.Num();
	bool bDifferent = false;
	for (int32 Index = 0; bSame && Index < A.Heights.Num(); ++Index)
	{
		bSame = A.Heights[Index] == B.Heights[Index];
		bDifferent |= A.Heights[Index] != C.Heights[Index];
	}
	TestTrue(TEXT("Same seed gives identical heights"), bSame);
	TestTrue(TEXT("Different seed gives a different mountain"), bDifferent);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarcrestGeneratorBoundsTest, "Farcrest.Generator.Bounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FFarcrestGeneratorBoundsTest::RunTest(const FString& Parameters)
{
	for (int32 BiomeIndex = 0; BiomeIndex < 6; ++BiomeIndex)
	{
		const EFarcrestBiome Biome = static_cast<EFarcrestBiome>(BiomeIndex);
		const FFarcrestMountainParams Params = Farcrest::ResolveParams(FarcrestTests::SmallParams(Biome, 3));
		FFarcrestHeightfield Field;
		if (!TestTrue(FString::Printf(TEXT("Biome %d generates"), BiomeIndex), Farcrest::GenerateHeightfield(Params, Field)))
		{
			continue;
		}
		const int32 N = Field.Resolution;
		TestEqual(TEXT("Resolution"), N, 256);
		float MaxHeight = -1.0e9f;
		bool bFinite = true, bMasksInRange = true, bBorderBelowZero = true;
		for (int32 Index = 0; Index < N * N; ++Index)
		{
			const float H = Field.Heights[Index];
			bFinite &= FMath::IsFinite(H);
			MaxHeight = FMath::Max(MaxHeight, H);
			bMasksInRange &= Field.Flow[Index] >= 0.0f && Field.Flow[Index] <= 1.0f && Field.Deposit[Index] >= 0.0f && Field.Deposit[Index] <= 1.0f
				&& Field.Occlusion[Index] >= 0.0f && Field.Occlusion[Index] <= 1.0f;
		}
		for (int32 Index = 0; Index < N; ++Index)
		{
			bBorderBelowZero &= Field.Heights[Index] < 0.0f && Field.Heights[(N - 1) * N + Index] < 0.0f
				&& Field.Heights[Index * N] < 0.0f && Field.Heights[Index * N + N - 1] < 0.0f;
		}
		TestTrue(FString::Printf(TEXT("Biome %d heights are finite"), BiomeIndex), bFinite);
		TestTrue(FString::Printf(TEXT("Biome %d masks are 0..1"), BiomeIndex), bMasksInRange);
		TestTrue(FString::Printf(TEXT("Biome %d border sinks below zero"), BiomeIndex), bBorderBelowZero);
		TestTrue(FString::Printf(TEXT("Biome %d summit matches the requested relief (%f vs %f)"), BiomeIndex, MaxHeight, Params.ReliefMeters),
			FMath::IsNearlyEqual(MaxHeight, Params.ReliefMeters, Params.ReliefMeters * 0.02f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarcrestBackdropLayoutTest, "Farcrest.Backdrop.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FFarcrestBackdropLayoutTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Cube mesh"), Cube))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	UFarcrestMountainSet* Set = NewObject<UFarcrestMountainSet>();
	FFarcrestMountainEntry Entry;
	Entry.Mesh = Cube;
	Entry.SizeMeters = 9000.0f;
	Set->Mountains.Add(Entry);

	auto CountInstances = [](AFarcrestBackdrop* Backdrop, float GapDirection, float GapWidth, int32& OutInGap)
	{
		int32 Total = 0;
		OutInGap = 0;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Components(Backdrop);
		for (UInstancedStaticMeshComponent* Component : Components)
		{
			for (int32 Index = 0; Index < Component->GetInstanceCount(); ++Index)
			{
				FTransform Transform;
				Component->GetInstanceTransform(Index, Transform, false);
				const FVector Location = Transform.GetLocation();
				const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Location.Y, Location.X));
				if (FMath::Abs(FMath::FindDeltaAngleDegrees(Angle, GapDirection)) < GapWidth * 0.5f)
				{
					++OutInGap;
				}
				++Total;
			}
		}
		return Total;
	};

	AFarcrestBackdrop* Backdrop = World->SpawnActor<AFarcrestBackdrop>();
	Backdrop->MountainSet = Set;
	Backdrop->Seed = 42;
	Backdrop->Rows = 2;
	Backdrop->Regenerate();
	int32 InGap = 0;
	const int32 Closed = CountInstances(Backdrop, 180.0f, 60.0f, InGap);
	TestTrue(TEXT("A closed ring places mountains"), Closed > 8);
	TestTrue(TEXT("A closed ring has mountains in every direction"), InGap > 0);
	TestEqual(TEXT("Reported count matches the instances"), Backdrop->GetMountainCount(), Closed);

	Backdrop->Regenerate();
	TestEqual(TEXT("Same seed gives the same count"), CountInstances(Backdrop, 180.0f, 60.0f, InGap), Closed);

	FFarcrestGap Gap;
	Gap.Direction = 180.0f;
	Gap.Width = 60.0f;
	Gap.Falloff = 20.0f;
	Backdrop->Gaps.Add(Gap);
	Backdrop->Regenerate();
	const int32 WithGap = CountInstances(Backdrop, 180.0f, 60.0f, InGap);
	TestTrue(TEXT("A gap removes mountains"), WithGap < Closed);
	TestEqual(TEXT("No mountain centre inside the gap"), InGap, 0);

	Backdrop->Gaps.Reset();
	Backdrop->ArcAngle = 90.0f;
	Backdrop->ArcDirection = 0.0f;
	Backdrop->Regenerate();
	const int32 Arc = CountInstances(Backdrop, 180.0f, 180.0f, InGap);
	TestTrue(TEXT("An arc places fewer mountains than a ring"), Arc > 0 && Arc < Closed);
	TestEqual(TEXT("An arc stays on its side"), InGap, 0);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
