// Mods: players' own pictures in place of the game's. Each is a folder in Documents/OpenTeeGolf/Mods with
// pictures named for what they replace (ball.png, flag.png, fairway.jpg...: Parts), and if it likes a
// mod.json with its name, author and what it is. Nothing in a mod runs: it's only pictures, read as a
// course or the range loads. Turned on and off on the main menu's Mods page (Add-ons > Mods).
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

	struct FMod
	{
		FString Id;           // (its folder's name)
		FString Name, Author, About;
		FString Dir;
		TMap<FString, FString> Files;   // (a part's key, or <key>_normal, to its picture)
		TArray<FString> Unused;         // (pictures whose names aren't a part's: a slip in the name, most likely)
		TArray<FString> Bad;            // (pictures that aren't PNG or JPEG inside, or are damaged)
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
	// A small mod to start from, a ball and a flag to paint over, written as a new folder. Its folder, or
	// empty if it couldn't be written
	OPENTEEGOLF_API FString MakeStarter();
}
