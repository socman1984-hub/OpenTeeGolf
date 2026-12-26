// The trees and tall grass out of mods (OTGMods.h, FThing::IsPlant) as meshes: see OTGModModels.cpp.

#pragma once

#include "CoreMinimal.h"
#include "App/OTGMods.h"

class UStaticMesh;

namespace otg
{
	// A mod's tree, clump of grass or patch of mown blades (no materials of its own: it's drawn in the game's turf's) as a mesh: cm, its foot at 0, with simpler copies of it for further off (null: its
	// file can't be used). Made once while anything has it
	UStaticMesh* ModPlantMesh(const mods::FThing& T);
	bool IsModMesh(const UStaticMesh* Mesh);
}
