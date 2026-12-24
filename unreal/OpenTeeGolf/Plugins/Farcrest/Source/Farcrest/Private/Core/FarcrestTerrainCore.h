// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#pragma once

// Engine-independent terrain synthesis. Uses only the C++ standard library so the same file
// can be compiled into the plugin and into the stand-alone preview tool (Tools/preview).

#include <cstdint>
#include <vector>

namespace FarcrestCore
{
	enum class EBiome : uint8_t
	{
		Alpine = 0,
		Desert,
		Hills,
		Forest,
		Volcanic,
		Arctic,
		Count
	};

	struct FParams
	{
		int32_t Seed = 1;
		EBiome Biome = EBiome::Alpine;
		/** Height samples per side. Power of two, 256..2048. */
		int32_t Resolution = 1024;
		/** Footprint of the square piece in metres. */
		float SizeMeters = 9000.0f;
		/** Height of the highest summit above the base in metres. */
		float Relief = 2400.0f;
		/** 0..2. Sharpness of ridges and steepness limit. */
		float Ruggedness = 1.0f;
		/** 0..2. Amount of fine gully erosion. */
		float Erosion = 1.0f;
		/** Number of main summits. 0 = choose from the seed. */
		int32_t Summits = 0;
		/** Metres the border of the piece sinks below zero so it can intersect any ground. */
		float SkirtDrop = 80.0f;
	};

	struct FResult
	{
		int32_t N = 0;
		float CellSize = 0.0f;
		float MinHeight = 0.0f;
		float MaxHeight = 0.0f;
		/** Row-major heights in metres, N * N. */
		std::vector<float> Height;
		/** 0..1 water flow (gullies and valley floors). */
		std::vector<float> Flow;
		/** 0..1 deposited sediment (scree, talus, valley fill, ice). */
		std::vector<float> Deposit;
		/** 0..1 sky visibility (1 = open, 0 = enclosed). */
		std::vector<float> Occlusion;
		/** 1 where the cell is outside the mountain footprint (flat skirt). */
		std::vector<uint8_t> Outside;
	};

	/** Biome-typical size and relief with seeded variation. */
	FParams DefaultParams(EBiome Biome, int32_t Seed);

	/** Runs the whole pipeline. Deterministic for a given parameter set. */
	bool Generate(const FParams& Params, FResult& Out);

	/** Value noise helpers shared with the preview tool. */
	float Noise2D(float X, float Y, uint32_t Seed);
	float Fbm2D(float X, float Y, int32_t Octaves, uint32_t Seed);
	/** Gradient noise that repeats every Period lattice cells (for tileable textures). */
	float NoisePeriodic(float X, float Y, int32_t Period, uint32_t Seed);
}
