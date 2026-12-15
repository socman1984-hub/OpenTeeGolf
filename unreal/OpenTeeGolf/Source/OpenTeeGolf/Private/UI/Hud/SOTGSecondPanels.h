// The second screen's own parts (SOTGSecondScreen), there for the room it has - none on the course's
// screen. Made from the round as it's kept (OTGHistory.h) and the rounds before it on the same course:
//  - tracer: the last shot (or any picked) traced from the side and from above, its flight played again
//    at its own speed, with its numbers
//  - swing: the swing replay - a webcam (any launch monitor) or the Mevo+'s own camera (connected
//    directly; the other launch monitors keep their video in their own apps), caught round each shot, played again
//    at full speed or slowed, a picture at a time, the last few swings to flip back through
//  - roundshots: this round's shots, newest first; one clicked is traced
//  - card: the scorecard so far, every player
//  - stats: this round's numbers - fairways, greens, putts, scrambling, the longest drive, strokes gained
//  - holemap: this hole from above, with every shot the player hit on it in past rounds here (faint)
//    and today's, and how they've scored on it
//  - course: this course before - rounds here, the best and the average, the last five, and today
//    against the average after as many holes
//  - club: the club in hand across every round - its average carry, total, ball and club numbers (those
//    the launch monitor sent), and where its shots finish, left and right
// Each worked out again only when what it shows changes (a shot kept, the hole, the club).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

struct FOTGHistoryRound;
class SBox;

// What the second screen's parts are made from: given by the round (OTGRoundHud.cpp) when it changes
struct FOTGSecondContext
{
	TSharedPtr<const FOTGHistoryRound> Live;   // (this round as kept so far: null - none kept, as at the range)
	FString LivePath;                          // (its file: left out of the rounds before)
	int32 HoleRec = -1;                        // (Live->Holes' entry for the hole being played)
	int32 Player = 0;                          // (who's up: Live->Players' index)
	FString CourseId, Club;
};

class FOTGSecondPanels : public TSharedFromThis<FOTGSecondPanels>
{
public:
	FOTGSecondPanels();
	struct FPart { const TCHAR* Id; const TCHAR* Label; const TCHAR* Short; bool bDefault; const TCHAR* About; };
	static const TArray<FPart>& Parts();
	TSharedRef<SWidget> Widget(const FString& Id) const;
	void Update(const FOTGSecondContext& C);
	void Tick(float Dt);                       // (the tracer's flight and the swing replay playing)
	// (whether the swing part can show something: the Mevo+ connected directly; Why: why not)
	static bool SwingAvailable(FString& Why);

	// (testing: the tracer's flight and the swing at a moment, for a still picture)
	void TestPose(double TracerT, double SwingT);

private:
	FOTGSecondContext Ctx;
	FString Stamp;
	TMap<FString, TSharedPtr<SBox>> Slots;
	int32 Traced = -1;                         // (the shot traced: Live->Shots' index; -1 the newest)
	int32 TracedShown = -2;
	double TraceT = 0;                         // (how far through its flight, seconds)
	bool bTracePlaying = false;
	// (the rounds before on this course, the player's, read once a course)
	FString PastKey;
	TArray<TSharedPtr<const FOTGHistoryRound>> Past;
	TArray<TSharedPtr<const FOTGHistoryRound>> AllMine;   // (every round the player is in, for the club)
	void ReadPast();

	void BuildTracer();
	void BuildRoundShots();
	void BuildCard();
	void BuildStats();
	void BuildHoleMap();
	void BuildCourse();
	void BuildClub();
	void Set(const TCHAR* Id, const TSharedRef<SWidget>& W);

	// the swing replay
	struct FSwing;
	TSharedPtr<FSwing> Swing;
	void BuildSwing();
	void TickSwing(float Dt);
};
