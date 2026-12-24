// The round's keys, as the player has them (the main menu's Keys page): each action - a club up, aim
// left, the scorecard ... - with up to two keys, kept in GameUserSettings.ini ([OpenTeeGolf.Keys],
// an action's id = its keys' names, comma separated; not there: the game's own). The round's player
// controller binds them as a round starts (AOTGPlayerController), and the HUD's line of keys reads them.
// The free view's flying (W A S D, Q / E, Space, the right mouse button) and a click to aim stay as they are.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

namespace otg::keys
{
	constexpr int32 MaxKeys = 2;

	struct FAction
	{
		FString Id;            // (its name in the settings)
		FString Label;         // (as the Keys page shows it)
		TArray<FKey> Defaults;
		bool bHeld = false;    // (works while held: aiming, faster)
		bool bInFreeView = false;   // (works in the free view too)
		const TCHAR* AddOn = nullptr;   // (the add-on it belongs to - OTGAddOns.h: off, it has no key and the Keys page leaves it out)
		bool On() const;
	};

	// Every action, in the Keys page's order
	OPENTEEGOLF_API const TArray<FAction>& Actions();
	OPENTEEGOLF_API const FAction* Find(const FString& Id);

	// An action's keys as the player has them (its defaults if never changed)
	OPENTEEGOLF_API TArray<FKey> Get(const FString& Id);
	OPENTEEGOLF_API void Set(const FString& Id, const TArray<FKey>& Keys);
	OPENTEEGOLF_API void ResetAll();
	OPENTEEGOLF_API bool IsDefault(const FString& Id);

	// "Up / W", "Space" ... ("none" with no key)
	OPENTEEGOLF_API FString Names(const FString& Id);
	OPENTEEGOLF_API FString KeyName(const FKey& Key);
	// The other actions a key is on too (their labels)
	OPENTEEGOLF_API TArray<FString> AlsoOn(const FKey& Key, const FString& NotId);

	// The HUD's line of keys: on the course, and at the driving range
	OPENTEEGOLF_API FString HudLine();
	OPENTEEGOLF_API FString RangeLine();
}
