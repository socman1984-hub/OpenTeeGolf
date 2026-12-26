// The add-ons: the parts of the game a player can do without, each turned on or off on the main menu's
// Add-ons page (SOTGMainMenuAddOns.cpp). One that's off shows nowhere: no page, no settings, no key, no
// part of the round's screen. What's left is the game itself: courses, the range, the launch monitor,
// the club suggestions, the scorecard, history and replays.
//
// Once picked, kept in GameUserSettings.ini ([OpenTeeGolf.AddOns], an add-on's id = True or False). Until
// then each is as it comes (FAddOn::bDefault), for new and returning players alike: all on but the gamepad.
//
// To make a feature an add-on: a line in All (OTGAddOns.cpp), and otg::addons::On where it shows. A key
// of its own names it in OTGKeys.cpp; a menu page, in SOTGMainMenu::PageAddOn. Its picture for the
// walkthrough: MenuArt/AddOns/<id>.jpg, 960 x 540.
//
// The walkthrough (SOTGMainMenuAddOnTour.cpp): a new player is taken through every add-on on their first
// start, and anyone else through those added since they last played: a new line in All is asked about by
// itself. Which have been asked about is kept as AskedAbout in the same section.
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
		TArray<FString> Points;  // (the walkthrough's words: what it is in a sentence, then a few points)
		FString Where;           // (and where to find it)
		bool bDefault = true;   // (on until the player says otherwise)
	};

	// Every add-on, in the page's order
	OPENTEEGOLF_API const TArray<FAddOn>& All();
	OPENTEEGOLF_API bool On(const TCHAR* Id);
	OPENTEEGOLF_API void Set(const FString& Id, bool b);

	// The walkthrough. Begin: once the menu is up, before anything else is kept - works out whether this
	// is a new player. NotAsked: the add-ons still to ask about, in order. Welcoming: a new player's first
	// time through, not finished yet. SetAsked: those have been; bDone, the walkthrough is over
	OPENTEEGOLF_API void Begin();
	OPENTEEGOLF_API TArray<FString> NotAsked();
	OPENTEEGOLF_API bool Welcoming();
	OPENTEEGOLF_API void SetAsked(const TArray<FString>& Ids, bool bDone);
}
