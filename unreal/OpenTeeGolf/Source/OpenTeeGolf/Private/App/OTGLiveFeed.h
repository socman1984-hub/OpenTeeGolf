// The live feed (the "livefeed" add-on): what's going on in the game, for other programs on this PC -
// a floor projector's display, a dashboard, a stream overlay. JSON over a WebSocket on
// ws://127.0.0.1:9211 (OTGFeedServer.h). What the messages hold is for others to build on: docs/live-feed.md
// says it, so change both together, only add to them, and raise FeedVersion if something must change meaning.
//
//  - "hello" once connected, then "state" - everything as it stands - then and whenever it changes
//  - "shot" as a ball's struck, "result" when it stops, "hole" as each player finishes one
//  - "roundStart", "holeStart", "turn" (a player to hit), "mulligan", "replay" and "roundEnd"
//
// The port: [OpenTeeGolf.LiveFeed] Port in GameUserSettings.ini, or -feedport=.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OTGLiveFeed.generated.h"

class AOTGRound;
class FOTGFeedServer;

// The round read for the feed, each frame (Round/OTGRoundFeed.cpp)
struct FOTGRoundFeed
{
	void Watch(const AOTGRound* Round, TArray<FString>& Events);   // (what's just happened)
	static FString State(AOTGRound* Round);                        // (null: the menu)

private:
	void WatchPlay(const AOTGRound* Round, TArray<FString>& Events);   // (whose turn, the holes, the scores)
	TWeakObjectPtr<const AOTGRound> Seen;
	bool bFlying = false;
	int32 Shot = 0;                 // (the round's shots, counted: ties a result to its shot)
	FString Who, Club, From;        // (the shot in the air: whose, with what, off what)
	int32 Hole = 0, Stroke = 0;
	bool bTheirs = false;           // (another computer's, online)
	TArray<TArray<int32>> Scores, Mulligans;   // (each side's, as last seen)
	FString WhoId, Out;             // (... whose, by id; how the last one ended)
	int32 OutSide = -1;             // (... and which side's it was)
	bool bReplay = false;
	bool bRound = false, bEnded = false;   // (a scored round begun; and finished)
	FString Course;
	int32 HoleAt = -1;              // (the hole last said to have started)
	FString Turn;                   // (the turn last told: the hole, the player, the stroke)
	int32 DueStrokes = -1;          // (auto-putt's or a gimme's putts about to be counted: the strokes before them)
};

UCLASS()
class UOTGLiveFeed : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 DefaultPort = 9211, FeedVersion = 1;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float Dt);
	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<FOTGFeedServer> Server;
	TWeakObjectPtr<AOTGRound> Round;
	FOTGRoundFeed Feed;
	FString Last;
	double NextLook = 0, NextState = 0;
	int32 Joined = 0;
};
