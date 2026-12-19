// The driving range's games played (FOTGTargetGame, OTGRange.h), kept for the History page's Range games
// view: each finished game - when, which game and how it was set up, each player's score and best ball,
// who won - written to games.json in the History folder (HistoryTest while testing).
#pragma once

#include "CoreMinimal.h"

struct FOTGGameRecord
{
	FDateTime When;
	FString Kind;            // (FOTGTargetGame::Kind: targets, closest, long, bocce, knock, balloons, hoops, boats, twentyone)
	FString Title, Describe; // ("Long drive", "3 balls each, a 50 yd grid")
	FString Where;           // (the course's name for golf bocce on a course; empty on the range)
	struct FPlayer
	{
		FString Name;
		FLinearColor Colour = FLinearColor::White;
		int32 Score = 0;     // (points: target practice, knock-down; golf bocce's points)
		double BestM = -1;   // (closest: the closest ball; long drive: the longest; -1 none)
		int32 Balls = 0, Counted = 0;   // (balls hit, and those that counted - on the target, in the grid, on the green)
	};
	TArray<FPlayer> Players;
	int32 Winner = -1;       // (an index into Players; -1 none, or a game on your own)
	int32 Shots = 0;         // (shots each)
	// the game's own numbers: target practice's bullseyes, knock-down's blocks down, hits on the full and
	// structures knocked down (balloons popped, hoops gone through, boats sunk: in Blocks too), golf bocce's ends
	int32 Bullseyes = 0, Blocks = 0, OnTheFull = 0, Cleared = 0, Ends = 0;
	bool bNewBest = false;
	// (how it finished, in a line: "43 points", "Sam wins  ·  13 ft", "Sam 11  ·  Alex 7")
	FString Result() const;
	bool Lower() const { return Kind == TEXT("closest"); }
};

namespace otg::gamehistory
{
	OPENTEEGOLF_API void Add(const FOTGGameRecord& R);
	// (every game kept, newest first)
	OPENTEEGOLF_API TArray<FOTGGameRecord> List();
	OPENTEEGOLF_API bool Clear();
}
