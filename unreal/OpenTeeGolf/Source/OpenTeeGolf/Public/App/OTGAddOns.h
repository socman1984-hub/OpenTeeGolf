// The add-ons: the parts of the game a player can do without, each turned on or off on the main menu's
// Add-ons page (SOTGMainMenuAddOns.cpp). One that's off shows nowhere: no page, no settings, no key, no
// part of the round's screen. What's left is the game itself: courses, the range, the launch monitor,
// the club suggestions, the scorecard, history and replays.
//
// Kept in GameUserSettings.ini ([OpenTeeGolf.AddOns], an add-on's id = True or False). The first start
// with none kept there: all on for someone who has played before (nothing of theirs goes missing), all
// off for a new player.
//
// To make a feature an add-on: a line in All (OTGAddOns.cpp), and otg::addons::On where it shows. A key
// of its own names it in OTGKeys.cpp; a menu page, in SOTGMainMenu::PageAddOn.
//
// Testing: -addons=none, -addons=all or -addons=caddie,coach (not kept).

#pragma once

#include "CoreMinimal.h"

namespace otg::addons
{
	struct FAddOn
	{
		FString Id;
		FString Name;
		FString About;   // (what it is, and where it shows once it's on)
	};

	// Every add-on, in the page's order
	OPENTEEGOLF_API const TArray<FAddOn>& All();
	OPENTEEGOLF_API bool On(const TCHAR* Id);
	OPENTEEGOLF_API void Set(const FString& Id, bool b);
	// The first start's choice made, if it hasn't been. Called before the menu writes anything of its
	// own to the settings: that's how it tells a new player from one who has played before
	OPENTEEGOLF_API void Init();
}
