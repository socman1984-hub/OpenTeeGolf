// The graphics quality level the settings are at.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"

namespace otg::quality
{
	// 0 Low, 1 Medium, 2 High, 3 Epic, or -1 with the parts at different levels. Unreal's own
	// GetOverallScalabilityLevel also wants the render resolution at its preset for the level (Low 50%,
	// Medium 71%, High 87%, Epic 100%); the game sets that apart, so Medium at 100% read as Custom.
	inline int32 Level(const UGameUserSettings& G)
	{
		const int32 L = G.GetViewDistanceQuality();
		for (const int32 Q : { G.GetAntiAliasingQuality(), G.GetShadowQuality(), G.GetGlobalIlluminationQuality(), G.GetReflectionQuality(),
			G.GetPostProcessingQuality(), G.GetTextureQuality(), G.GetVisualEffectQuality(), G.GetFoliageQuality(), G.GetShadingQuality(), G.GetLandscapeQuality() })
			if (Q != L) return -1;
		return L;
	}
}
