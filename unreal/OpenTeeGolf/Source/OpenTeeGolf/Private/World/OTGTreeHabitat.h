// One reproducible estimate per rendered tree, independent of planting order.
#pragma once
#include "CoreMinimal.h"
#include "World/OTGTreeDesign.h"

namespace otg::wood
{
	struct FSite
	{
		int32 Seed;
		float Maturity, Stress;
		bool Conifer, Palm;

		FSite(FVector2D Cm, double HeightCm, const FString& Kind)
		{
			Seed = int32(HashCombine(GetTypeHash(FMath::RoundToInt(Cm.X)),GetTypeHash(FMath::RoundToInt(Cm.Y))));
			FRandomStream Age(Seed);
			Conifer = FOTGTreeDesign::IsConifer(Kind);
			Palm = Kind.Contains(TEXT("palm"));
			Maturity = FMath::SmoothStep(600., Conifer ? 1950. : 1750., HeightCm*Age.FRandRange(.88,1.14));
			// Weak trees occur more often together on exposed patches.
			const float Exposure = FMath::PerlinNoise2D(Cm/4150.);
			Stress = FMath::SmoothStep(.93f,1.16f,float(Age.FRand())+Exposure*.27f)*(.35f+.65f*Maturity);
		}

		FLinearColor LeafShift() const
		{
			FRandomStream Tone(Seed);
			const float Warm = Tone.FRandRange(-.065f,.07f) + .025f*Maturity;
			const float Fade = Stress*(Conifer ? .62f : 1.f);
			return FLinearColor(Warm+.41f*Fade, .052f*(1.f-Maturity)-.19f*Fade, -Warm*.6f-.27f*Fade, 0.f);
		}
	};
}
