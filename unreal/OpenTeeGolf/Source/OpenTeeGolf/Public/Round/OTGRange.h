// The driving range: a practice ground the game makes itself (no download, no export), played with
// the launch monitor or the test shot panel as a round is (AOTGRound in its range mode).
//
//  - otg::range::Ensure writes it as an exported course folder (play.json, heightmap.png,
//    surfaces.png, photo.jpg, layer_*.png, trees.json) under Saved/Range, once per version of the
//    layout, so the course subsystem opens it the same way as any course (L_Course, built by
//    AOTGRuntimeCourse). It's laid out as the web version's (public/js/practice.js drivingRange): a
//    wide mown fan from a long tee line out to a bank at 330 m, a target green with a flag at 50,
//    100, 150, 200 and 250 yards, a couple of bunkers, woods down both sides and valley sides
//    rising beyond.
//  - AOTGRangeProps stands the range's things on it: the hitting mats along the tee line, a flag on
//    every target green but the 150's (the round's own flag and cup are there), and a distance board
//    every 50 yards down both sides, its numbers made of blocks (no fonts or text materials: the same
//    engine shapes as the round's ball and flagstick, so a Shipping build has them all).
//
// Opened with OTG.Range (console), -range (command line) or the menu's Driving range button
// (UOTGCourseSubsystem::PlayRange). Target practice (FOTGTargetGame) plays it as a game of shots at
// ringed targets.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OTGRange.generated.h"

// One shot on the range (yards, feet, mph, degrees, rpm; offline + right of the aim)
struct FOTGRangeShot
{
	FString Club, ClubName;
	double CarryYd = 0, TotalYd = 0, OfflineYd = 0, ApexFt = 0, Mph = 0, Launch = 0, Direction = 0, Spin = 0, Axis = 0;
	double RestX = 0, RestZ = 0;   // (where it stopped: course metres)
	double EarlySpin = -1;         // (Mevo+: the radar's first spin estimate, shown above the final; -1 none)
};

// A game on the range: target practice or closest to the pin (the menu's Practice cards, or
// -targetpractice / -closest).
//  - Target practice: a round of so many shots, each at one of the target greens with rings painted
//    round it - 10 points for the bullseye, then 5, 3 and 1 - scored where the ball first lands (or,
//    picked, where it stops). A ball holed at the 150 scores the bullseye. The best score for each way
//    of playing is kept.
//  - Closest to the pin: everyone playing takes turns hitting so many balls at one pin; each ball's
//    mark stays where it stopped, in its player's colour, and the closest ball wins - only balls on
//    the green count, unless picked otherwise. A holed ball can't be beaten. The closest ball ever at
//    each pin is kept.
//  - Long drive: everyone takes turns with the driver down a grid painted on the range; a ball counts
//    if it finishes inside the grid, by how far it went down the range (or, picked, less how far it
//    finished off the middle line), and the longest wins. The longest ever is kept.
//  - Golf bocce: a par 3 - the range's 150, or one on a course, played as practice on it - in ends:
//    everyone hits so many balls each, taking turns, and a ball counts only on the green. The player
//    with the closest ball scores a point for each of their balls closer than everyone else's closest.
//    Ends go on, the first to hit taking turns, until someone reaches 11, 15 or 21.
struct FOTGTargetGame
{
	FString Kind = TEXT("targets");     // "targets", "closest", "long", "bocce", "knock", "balloons", "hoops", "boats" or "twentyone"
	int32 Shots = 10;                    // (closest: balls each)
	FString Targets = TEXT("random");   // "random" (a different green each shot - closest: one for the game), "ladder" (50 up to 250 and back), or one green's yards ("150")
	bool bWhereStops = false;            // (target practice: scored where the ball stops, not where it lands)
	bool bGreenOnly = true;              // (closest: only balls on the green count)
	struct FPlayer { FString Name; FLinearColor Colour = FLinearColor(0.95f, 0.75f, 0.1f); };
	TArray<FPlayer> Players;             // (closest, long drive: who takes turns - none, just you)
	double GridYd = 50;                  // (long drive: the grid's width, yards - 0, no grid: anywhere on the range counts)
	bool bLessOffline = false;           // (long drive: the distance less how far off the middle line it finished)
	int32 PlayTo = 11;                   // (golf bocce: the points that win)
	FString Structure = TEXT("random");  // (knock-down: what's built - AOTGKnockdown::Kinds - or "random")
	bool IsClosest() const { return Kind == TEXT("closest"); }
	bool IsLong() const { return Kind == TEXT("long"); }
	bool IsBocce() const { return Kind == TEXT("bocce"); }
	bool IsKnock() const { return Kind == TEXT("knock"); }
	// (balloon pop, hoops, sink the boats: targets the ball meets in its flight - AOTGRangeTargets)
	bool UsesTargets() const { return Kind == TEXT("balloons") || Kind == TEXT("hoops") || Kind == TEXT("boats"); }
	bool IsTwentyOne() const { return Kind == TEXT("twentyone"); }
	bool UsesTotals() const { return IsBocce() || IsTwentyOne(); }   // (each player's points, in Totals)
	bool TakesTurns() const { return IsClosest() || IsLong() || IsBocce() || IsTwentyOne(); }
	int32 NumPlayers() const { return TakesTurns() ? FMath::Max(1, Players.Num()) : 1; }
	FString Title() const { return IsClosest() ? TEXT("Closest to the pin") : IsLong() ? TEXT("Long drive") : IsBocce() ? TEXT("Golf bocce") : IsKnock() ? TEXT("Knock-down")
		: Kind == TEXT("balloons") ? TEXT("Balloon pop") : Kind == TEXT("hoops") ? TEXT("Hoops") : Kind == TEXT("boats") ? TEXT("Sink the boats") : IsTwentyOne() ? TEXT("Exactly 21") : TEXT("Target practice"); }
	int32 TotalShots() const { return Shots * NumPlayers(); }
	FString PlayerName(int32 I) const { return Players.IsValidIndex(I) ? Players[I].Name : FString(TEXT("You")); }
	FLinearColor PlayerColour(int32 I) const { return Players.IsValidIndex(I) ? Players[I].Colour : FPlayer().Colour; }
	// (the key its best is kept under - closest: by the pin's yards - and how it reads: "10 shots, random targets")
	FString BestKey(int32 Yards = 0) const;
	FString Describe() const;
};

// How a game on the range stands, for the range panel
struct FOTGTargetScore
{
	FOTGTargetGame Game;
	int32 Shot = 0, Points = 0, Best = 0, TargetYards = 0;
	TArray<int32> Each;          // (target practice: each shot's points so far)
	bool bOver = false, bNewBest = false;
	// closest to the pin, long drive: every ball hit - whose, where it stopped (course metres), how far
	// from the pin or how far it scores down the range, how far off the middle line (long drive: + right),
	// whether it counts - and the best ever (metres; -1 none)
	struct FBall { int32 Player = 0; double X = 0, Z = 0, DistM = 0, OffM = 0; bool bCounts = true; };
	TArray<FBall> Balls;
	double BestM = -1;
	// golf bocce: the end being played (from 1), who hit first in it, each player's points, and the
	// end just finished waiting for the next ball to start a new one
	int32 End = 1, EndStarter = 0;
	TArray<int32> Totals;
	bool bEndDone = false;
	// knock-down: the structure's blocks and how many are down, and the shot just hit still to be counted
	int32 Blocks = 0, Down = 0;
	bool bCounting = false;
	// (knock-down, the whole game: blocks down, shots that hit, on the full, structures knocked down)
	int32 DownAll = 0, Hits = 0, OnFull = 0, Cleared = 0;
	bool bRecorded = false;   // (kept in History)
	int32 Turn() const { return (EndStarter + Shot) % Game.NumPlayers(); }
	// (sink the boats etc: what's been met - popped, through, sunk - this game, counted in Down)
	FString CountLabel() const { return Game.Kind == TEXT("balloons") ? TEXT("Popped") : Game.Kind == TEXT("hoops") ? TEXT("Through") : TEXT("Sunk"); }
	// (the best ball that counts - the closest, or the longest - an index into Balls, -1 none; and a player's)
	int32 Leader() const;
	int32 BestOf(int32 Player) const;
	bool Beats(double A, double B) const { return Game.IsLong() ? A > B : A < B; }
};

class UOTGCourseData;
class UStaticMesh;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;
class UMaterialInterface;

namespace otg::range
{
	// The range's course id (play.json's id)
	OPENTEEGOLF_API extern const TCHAR* const Id;
	// A target green: its distance (yards from the middle mat), centre and radius (course metres), flag colour
	struct FTarget { int32 Yards = 0; double X = 0, Z = 0, R = 0; FLinearColor Colour; };
	OPENTEEGOLF_API const TArray<FTarget>& Targets();
	// Target practice's rings round a target green: their radii (metres, the bullseye first - growing
	// with the distance, as the spread of shots does) and their points
	constexpr int32 NumRings = 4;
	constexpr int32 RingPoints[NumRings] = { 10, 5, 3, 1 };
	OPENTEEGOLF_API void RingRadii(const FTarget& T, double OutR[NumRings]);
	// (the points for a ball at X, Z course metres: 0 off the rings)
	OPENTEEGOLF_API int32 RingScore(const FTarget& T, double X, double Z);
	// The mown fan's half width (metres) at a distance down the range
	OPENTEEGOLF_API double HalfWidth(double Z);
	// Where the game keeps it, and writing it there if it isn't (or is an older layout)
	OPENTEEGOLF_API FString Folder();
	OPENTEEGOLF_API bool Ensure(FString& OutDir, FString* OutError = nullptr);
	OPENTEEGOLF_API bool IsRange(const UOTGCourseData* D);
}

UCLASS()
class OPENTEEGOLF_API AOTGRangeProps : public AActor
{
	GENERATED_BODY()

public:
	AOTGRangeProps();
	void Build(const UOTGCourseData* D);
	// The flags blown out downwind (Down: the way the wind blows, in the level; S 0 calm .. 1 strong)
	void SetWind(const FVector& Down, double S);
	// Target practice: the rings painted round this target green (null: none), following the ground
	void ShowRings(const UOTGCourseData* D, const otg::range::FTarget* T) { TArray<const otg::range::FTarget*> L; if (T) L.Add(T); ShowRingsOn(D, L); }
	// (exactly 21: round several at once)
	void ShowRingsOn(const UOTGCourseData* D, const TArray<const otg::range::FTarget*>& Ts);
	// Long drive: the grid painted down the range - its sides HalfM either side of the middle line, a
	// line across every 25 yards - from FromM to the bank (course metres down the range; HalfM 0: none)
	void ShowGrid(const UOTGCourseData* D, double HalfM, double FromM);
	// Closest to the pin: a disc in its player's colour where each ball stopped (the leader's bigger)
	void ShowMarks(const UOTGCourseData* D, const FOTGTargetScore& S);

private:
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Rings;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> RingMats;
	TMap<FString, UInstancedStaticMeshComponent*> MarkByLook;   // (the marks' own: cleared each time, never the props')
	UInstancedStaticMeshComponent* MarkIsm(const FLinearColor& Colour);
	UInstancedStaticMeshComponent* Ism(UStaticMesh* Mesh, const FLinearColor& Colour);
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMat;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;
	TMap<FString, UInstancedStaticMeshComponent*> ByLook;
	struct FFlag { UInstancedStaticMeshComponent* Comp = nullptr; int32 Index = 0; FVector Top; };
	TArray<FFlag> Flags;
};
