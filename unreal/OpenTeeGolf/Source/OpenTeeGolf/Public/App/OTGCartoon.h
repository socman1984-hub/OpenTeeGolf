// The Simple (cartoon) graphics quality's render settings (otg::prefs::Cartoon): what Unreal draws the
// picture with, cheap for a slow PC - no Lumen (the sky light alone lights the shade), no reflections
// past the screen's, plain shadow maps near the camera, no volumetric fog, ambient occlusion, motion
// blur or distance field shadows, and FXAA in place of TSR. Set each time a course is built
// (AOTGRuntimeCourse); turned off, each is put back as it was.

#pragma once

#include "CoreMinimal.h"

namespace otg::cartoon
{
	OPENTEEGOLF_API void ApplyRendering();
}
