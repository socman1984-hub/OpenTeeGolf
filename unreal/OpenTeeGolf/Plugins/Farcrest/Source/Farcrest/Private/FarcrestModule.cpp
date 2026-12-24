// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "Modules/ModuleManager.h"
#include "FarcrestTypes.h"
#include "Core/FarcrestTerrainCore.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, Farcrest)

namespace Farcrest
{
	static FarcrestCore::FParams ToCore(const FFarcrestMountainParams& In)
	{
		FarcrestCore::FParams P = FarcrestCore::DefaultParams(static_cast<FarcrestCore::EBiome>(static_cast<uint8>(In.Biome)), In.Seed);
		P.Resolution = In.Resolution;
		if (In.SizeMeters > 0.0f) { P.SizeMeters = In.SizeMeters; }
		if (In.ReliefMeters > 0.0f) { P.Relief = In.ReliefMeters; }
		if (In.Ruggedness > 0.0f) { P.Ruggedness = In.Ruggedness; }
		P.Erosion = In.Erosion;
		P.Summits = In.Summits;
		return P;
	}

	FFarcrestMountainParams ResolveParams(const FFarcrestMountainParams& Params)
	{
		const FarcrestCore::FParams P = ToCore(Params);
		FFarcrestMountainParams Out = Params;
		Out.SizeMeters = P.SizeMeters;
		Out.ReliefMeters = P.Relief;
		Out.Ruggedness = P.Ruggedness;
		return Out;
	}

	bool GenerateHeightfield(const FFarcrestMountainParams& Params, FFarcrestHeightfield& Out)
	{
		const FarcrestCore::FParams P = ToCore(Params);
		FarcrestCore::FResult R;
		if (!FarcrestCore::Generate(P, R))
		{
			return false;
		}
		Out.Resolution = R.N;
		Out.SizeMeters = P.SizeMeters;
		Out.ReliefMeters = R.MaxHeight;
		const int32 Count = R.N * R.N;
		Out.Heights.SetNumUninitialized(Count);
		Out.Flow.SetNumUninitialized(Count);
		Out.Deposit.SetNumUninitialized(Count);
		Out.Occlusion.SetNumUninitialized(Count);
		Out.Outside.SetNumUninitialized(Count);
		FMemory::Memcpy(Out.Heights.GetData(), R.Height.data(), Count * sizeof(float));
		FMemory::Memcpy(Out.Flow.GetData(), R.Flow.data(), Count * sizeof(float));
		FMemory::Memcpy(Out.Deposit.GetData(), R.Deposit.data(), Count * sizeof(float));
		FMemory::Memcpy(Out.Occlusion.GetData(), R.Occlusion.data(), Count * sizeof(float));
		FMemory::Memcpy(Out.Outside.GetData(), R.Outside.data(), Count);
		return true;
	}

	float PeriodicNoise(float X, float Y, int32 Period, uint32 Seed)
	{
		return FarcrestCore::NoisePeriodic(X, Y, Period, Seed);
	}
}
