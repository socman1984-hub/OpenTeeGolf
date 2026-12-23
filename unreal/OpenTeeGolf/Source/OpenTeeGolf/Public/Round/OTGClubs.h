// The golf clubs: every club the game knows, each with a typical player's strike with it, and which of
// them each player carries (the Clubs page: SOTGMainMenuClubs.cpp).
//
// A bag is kept in GameUserSettings.ini ([OpenTeeGolf.Bags]) as its clubs' codes ("DR,W3,I5,...") - one
// for everyone ("all": also a round on your own with nobody picked), and one under a player's profile id
// for a player with a bag of their own. Neither set: the standard bag, as the game always had.
//
// The codes (DR, W3, H4, I7, PW...) are what the rounds keep and what the launch monitors are told.

#pragma once

#include "CoreMinimal.h"

namespace otg::clubs
{
	enum class EGroup : uint8 { Wood, Hybrid, Iron, Wedge, Putter };
	// (the full carry in yards, and a typical strike: ball speed mph, launch degrees, back spin rpm)
	struct FClub { const TCHAR* Code; const TCHAR* Name; double CarryYd, Mph, Vla, Spin; EGroup Group; };

	// Every club, longest first, the putter last
	OPENTEEGOLF_API const TArray<FClub>& All();
	OPENTEEGOLF_API int32 Index(const FString& Code);          // (in All; INDEX_NONE: no such club)
	OPENTEEGOLF_API const FClub* Find(const FString& Code);
	OPENTEEGOLF_API const TArray<FString>& Standard();         // (the bag nobody's changed)

	// The clubs a player carries, longest first, the putter always last and at least one club before it.
	// Player: their profile id ("" or one with no bag of their own: everyone's)
	OPENTEEGOLF_API TArray<FString> Bag(const FString& Player);
	OPENTEEGOLF_API bool HasOwn(const FString& Player);
	OPENTEEGOLF_API void SetBag(const FString& Player, const TArray<FString>& Codes);
	OPENTEEGOLF_API void ClearBag(const FString& Player);      // (back to everyone's; "": back to the standard one)
	// The club in a bag whose typical carry is nearest (never the putter)
	OPENTEEGOLF_API FString Nearest(const TArray<FString>& Codes, double Yards);
}
