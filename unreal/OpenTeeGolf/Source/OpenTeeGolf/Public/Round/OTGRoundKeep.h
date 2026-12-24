// The unfinished round: one round on a course, kept as it's played (after every shot, every hole and as
// it's left) so it can be stopped part way and carried on with later from the menu's Play page - the
// same players, scores, balls, tees, pins and weather, and the same entry in History. One file,
// unfinished.json in the History folder; gone once the round is finished, and another round takes its
// place from its first shot. Not online rounds, the range, practice or the putt-putt.

#pragma once

#include "CoreMinimal.h"
#include "Round/OTGPlayers.h"

class AOTGRound;
class FJsonObject;

namespace otg::unfinished
{
	struct FInfo
	{
		FString CourseId, CourseName;
		FString Line;              // ("Hole 7, 2 strokes played  ·  6 holes done, +3")
		FString Players;           // ("Sam, Alex  ·  Stableford")
		FDateTime SavedAt;         // (UTC)
		FOTGRoundSetup Setup;      // (to start it with: bResume set)
	};
	OPENTEEGOLF_API FString Path();
	OPENTEEGOLF_API TOptional<FInfo> Get();   // (unset: none, or it doesn't read)
	OPENTEEGOLF_API void Discard();
}

// The round's part (OTGRoundKeep.cpp): writes it, and puts it back
struct FOTGRoundKeep
{
	AOTGRound* Round = nullptr;

	bool Wanted() const;       // (a round of the kind that's kept)
	bool HasPlay() const;      // (... with something played in it)
	void Tick();               // (each frame: written again when the play has moved on)
	void Save();
	void OnQuit();             // (leaving for the menu: a ball in the air finishes first, so the shot counts)
	void OnRoundDone();        // (finished: nothing to carry on with)

	// Carrying on with it, as the round is set up: read, the players as they were, the weather, then the play
	bool Open(FOTGRoundSetup& Setup, int32 CourseHoles);
	bool Players(TArray<FOTGGamePlayer>& Out) const;
	bool RestoreWeather();
	bool RestorePlay();        // (false: not carrying on - the round starts as usual)
	bool bRefused = false;     // (asked to, but the course has changed too much: a new round)
	bool bMidHole = false;     // (carried on part way down a hole: shown from behind the ball, no flyover)

private:
	bool HoleChanged(const TSharedPtr<FJsonObject>& S) const;
	TSharedPtr<FJsonObject> From;
	FString Stamp;
};
