// See OTGCartoon.h.

#include "App/OTGCartoon.h"

#include "App/OTGPrefs.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGCartoon, Log, All);

namespace
{
	struct FSetting { const TCHAR* Name; const TCHAR* Value; };
	const FSetting Settings[] = {
		{ TEXT("r.DynamicGlobalIlluminationMethod"), TEXT("0") },   // (no Lumen)
		{ TEXT("r.ReflectionMethod"), TEXT("2") },                  // (the screen's reflections only)
		{ TEXT("r.Shadow.Virtual.Enable"), TEXT("0") },             // (plain cascaded shadow maps)
		{ TEXT("r.Shadow.CSM.MaxCascades"), TEXT("2") },
		{ TEXT("r.Shadow.DistanceScale"), TEXT("0.6") },
		{ TEXT("r.DistanceFieldShadowing"), TEXT("0") },
		{ TEXT("r.DistanceFieldAO"), TEXT("0") },
		{ TEXT("r.ContactShadows"), TEXT("0") },
		{ TEXT("r.VolumetricFog"), TEXT("0") },
		{ TEXT("r.TranslucencyLightingVolume"), TEXT("0") },        // (the rain's streaks lit flat)
		{ TEXT("r.AmbientOcclusionLevels"), TEXT("0") },
		{ TEXT("r.MotionBlurQuality"), TEXT("0") },
		{ TEXT("r.BloomQuality"), TEXT("1") },
		{ TEXT("r.AntiAliasingMethod"), TEXT("1") },                // (FXAA)
		{ TEXT("r.Tonemapper.Sharpen"), TEXT("0.5") },              // (crisper flat colours)
	};
	TMap<FString, FString> Was;   // (each setting as it was before the cartoon quality set it)
}

void otg::cartoon::ApplyRendering()
{
	const bool bOn = otg::prefs::Cartoon();
	IConsoleManager& CM = IConsoleManager::Get();
	int32 Changed = 0;
	for (const FSetting& S : Settings)
	{
		IConsoleVariable* V = CM.FindConsoleVariable(S.Name);
		if (!V) continue;
		if (bOn)
		{
			if (!Was.Contains(S.Name)) Was.Add(S.Name, V->GetString());
			if (V->GetString() != S.Value) { V->Set(S.Value, ECVF_SetByCode); Changed++; }
		}
		else if (const FString* Old = Was.Find(S.Name))
		{
			V->Set(**Old, ECVF_SetByCode);
			Changed++;
		}
	}
	if (!bOn) Was.Reset();
	if (Changed) UE_LOG(LogOTGCartoon, Display, TEXT("Simple (cartoon) render settings %s (%d changed)"), bOn ? TEXT("on") : TEXT("back as they were"), Changed);
}
