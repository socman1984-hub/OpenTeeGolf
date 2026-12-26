// Mods: players' own pictures in place of the game's, and their own buildings and objects to put on a
// course. Each is a folder in Documents/OpenTeeGolf/Mods with pictures named for what they replace
// (ball.png, flag.png, fairway.jpg...: Parts), models in folders called buildings, objects, trees and grass (.glb:
// Things), and if it likes a mod.json with its name, author, what it is, and more about its models.
// Nothing in a mod runs: it's only pictures and models, read as a course or the range loads. Turned on and off on the main menu's Mods page (Add-ons > Mods).
//
// Two that replace the same thing: the first in the list (by folder name) has it.
//
// What's turned off is kept in GameUserSettings.ini ([OpenTeeGolf.Mods] Off), so one just put in the
// folder is on. Testing: -modsdir=<folder> (another folder), -nomods (none).
//
// To let mods replace something else: a line in Parts (OTGMods.cpp), and Picture(<its key>) where the
// game sets that thing's texture.

#pragma once

#include "CoreMinimal.h"

class UObject;
class UTexture2D;

namespace otg::mods
{
	// Something a mod can replace
	struct FPart
	{
		const TCHAR* Key;     // (the picture's file name)
		const TCHAR* Name;    // (as the menu says it)
		bool bGround;         // (repeats over the ground, and can have bumps: <key>_normal)
	};

	// A building or an object of a mod's, to put up on a course (OTGStructures.h; drawn by OTGModModels.cpp),
	// or a tree: one of the models a species can be drawn with (OTGTreeDesign.h). Several in a folder of
	// their own inside trees are one tree in the lists, and a course mixes them. Or a clump of tall grass, the
	// same way: a plant for the grass designer (OTGGrass.h)
	struct FThing
	{
		FString Type;         // ("mod:<the mod's folder>/<the file's name>": what a course's structures.json keeps)
		FString Name;         // (as the menus say it)
		FString File;
		bool bObject = false; // (stands on the ground as it is; a building gets a foundation on a slope)
		bool bSolid = true;   // (stops the ball)
		float Turn = 0, Sink = 0;           // (as its mod.json has them: degrees clockwise, metres)
		float Scale = 1;                    // (the file's metres to the course's)
		float Width = 0, Depth = 0, Height = 0;   // (m, as it's put up: across its front, front to back, up)
		TArray<FVector2D> Outline;          // (round it on the ground, as FOTGPlacedBuilding::Shape has it)
		int32 Triangles = 0;
		FString Problem;      // (why it can't be used, if it can't)
		// (more than this and it slows a round down where there are a few: the Mods page says so)
		static constexpr int32 Many = 100000, ManyTree = 50000, ManyGrass = 5000;
		bool IsHeavy() const { return Triangles > (bTree ? ManyTree : bGrass ? ManyGrass : bTurf ? MostTurf() : Many); }
		bool bTree = false, bGrass = false;
		// (a patch of a mown cut's blades, in a folder called turf: which cut its file's name says - green, fringe, fairway,
		// first_cut, rough. It's drawn in place of the game's on every course while the mod is on, as a picture is)
		bool bTurf = false;
		float Tile = 0;       // (turf: how far apart its patches go, m, as big as its blades' feet reach)
		// (turf: the most triangles it's drawn with close by. By the ground it covers: 2500 for 20 cm of fairway, 2700 for
		// 30 cm of rough, which is drawn much further out)
		int32 MostTurf() const { return FMath::Clamp(FMath::RoundToInt32((Height > .06f || Type.EndsWith(TEXT("/rough")) ? 30000.f : 62500.f) * Tile * Tile), 600, 60000); }
		bool IsPlant() const { return bTree || bGrass || bTurf; }
		FString Tree;         // ("mod:<the mod's folder>/trees/<the file's or folder's name>": what a course's trees_design.json keeps; grass/... its grass.json)
		bool bSeasons = false;   // (its leaves turn with the seasons, as the game's broadleaf trees' do)
	};

	struct FMod
	{
		FString Id;           // (its folder's name)
		FString Name, Author, About;
		FString Dir;
		TMap<FString, FString> Files;   // (a part's key, or <key>_normal, to its picture)
		TArray<FString> Unused;         // (pictures whose names aren't a part's: a slip in the name, most likely)
		TArray<FString> Bad;            // (pictures that aren't PNG or JPEG inside, or are damaged)
		TArray<FThing> Things;
	};

	OPENTEEGOLF_API const TArray<FPart>& Parts();
	OPENTEEGOLF_API FString Folder();
	// The mods there; Scan looks in the folder again
	OPENTEEGOLF_API const TArray<FMod>& All();
	OPENTEEGOLF_API void Scan();
	OPENTEEGOLF_API bool On(const FString& Id);
	OPENTEEGOLF_API void Set(const FString& Id, bool b);
	// The mod a part's picture comes from (null: the game's own)
	OPENTEEGOLF_API const FMod* Has(const FString& Key);
	// That picture, repeating, or null for the game's own. Mean: its average colour (linear)
	OPENTEEGOLF_API UTexture2D* Picture(const FString& Key, FLinearColor* Mean = nullptr);
	// A mown surface's colour with its mod's picture, as a multiplier on From, the colour the game gives it
	// (white: no mod's picture). For the ground and the blades on it alike
	OPENTEEGOLF_API FLinearColor TurfTint(const FString& Surface, const FLinearColor& From);
	// The buildings and objects of the mods that are on, that can be used: their types, for a list
	OPENTEEGOLF_API TArray<FString> ThingTypes();
	// The trees likewise (FThing::Tree), and the models of one (none: its mod isn't here, or is off)
	OPENTEEGOLF_API TArray<FString> TreeTypes();
	OPENTEEGOLF_API TArray<const FThing*> TreesOf(const FString& Tree);
	OPENTEEGOLF_API bool IsTree(const FString& Model);
	// The tall grass likewise
	OPENTEEGOLF_API TArray<FString> GrassTypes();
	OPENTEEGOLF_API TArray<const FThing*> GrassOf(const FString& Grass);
	OPENTEEGOLF_API bool IsGrass(const FString& Plant);
	// The blades a mod has for a mown cut (green, fringe, fairway - the tees too -, first_cut, rough): the first mod that has them
	OPENTEEGOLF_API const FThing* Turf(const FString& Cut);
	// One by its type (null: its mod isn't here, is off, or its model can't be used)
	OPENTEEGOLF_API const FThing* Thing(const FString& Type);
	OPENTEEGOLF_API bool IsThing(const FString& Type);
	// Its name, from the type alone when its mod isn't here
	OPENTEEGOLF_API FString ThingName(const FString& Type);
	// A small mod to start from, a ball and a flag to paint over, written as a new folder. Its folder, or
	// empty if it couldn't be written
	OPENTEEGOLF_API FString MakeStarter();
}
