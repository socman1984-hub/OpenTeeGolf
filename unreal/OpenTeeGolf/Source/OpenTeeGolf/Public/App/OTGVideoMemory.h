// The game's use of video memory. Two parts:
//
// - The Video memory setting (Settings > Display; GameUserSettings.ini [OpenTeeGolf] VideoMemory): "normal", or
//   "less" or "least" for a graphics card that's short of it or shared with something else - a launch monitor's
//   own program reading its camera pictures on the same card. It makes Unreal's own fixed pools smaller
//   (shadows, bounced light, the sharpening's history, textures), over whatever the graphics quality set.
// - What's loaded but never drawn, freed whatever the setting (ReleaseUndrawn): the pack trees are drawn by
//   Nanite, which has its own data, while their ordinary levels of detail and their far pictures (impostors)
//   sat in video memory unused - about 2.2 GB.

#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;

namespace otg::vram
{
	OPENTEEGOLF_API TArray<FString> Keys();
	OPENTEEGOLF_API FString Key();
	OPENTEEGOLF_API FString Label(const FString& Key);
	// (kept and applied at once)
	OPENTEEGOLF_API void Set(const FString& Key);
	// The setting's render settings (each time a course is built)
	OPENTEEGOLF_API void Apply();

	// Frees these meshes' ordinary levels of detail and impostor pictures where Nanite draws them: only when it
	// draws every one of Drawn, the components they're in (all of one pack's materials, so it draws the rest too).
	// It can't be undone while a mesh is loaded: CanDraw says whether a component can still be drawn.
	OPENTEEGOLF_API void ReleaseUndrawn(const TArray<UStaticMesh*>& Meshes, const TArray<UStaticMeshComponent*>& Drawn);
	OPENTEEGOLF_API bool CanDraw(const UStaticMeshComponent* C);
	// Whether Nanite draws it: on a card without Nanite, tens of thousands of a detailed tree would be far too slow
	OPENTEEGOLF_API bool ByNanite(const UStaticMeshComponent* C);
}
