// Shared daylight controls for Ultra Dynamic Sky, Meridian and the level sun.
#pragma once
#include "CoreMinimal.h"

class UDirectionalLightComponent;

namespace otg::lighting
{
	bool Photographic();
	void ContactShadows(UDirectionalLightComponent* Sun);
}
