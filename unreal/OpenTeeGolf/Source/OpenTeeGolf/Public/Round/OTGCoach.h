// The swing coach's numbers (the driving range's coach: FOTGRoundCoach, OTGRoundParts.h). Nothing here
// guesses: each shot is read by the ball-flight laws, and only then are words put to it.
//
// A shot read (Read): where the face pointed and where the club travelled at impact, and the face to
// the path - the launch monitor's own club numbers when it measured them, else worked out from the
// ball: it starts mostly where the face points (85% with a driver, 75% with an iron, 70% with a
// wedge), and its spin axis tilts by the face to the path against the spin loft (the D-plane:
// tan(axis) = tan(face to path) / tan(spin loft), the spin loft a club's typical one when it wasn't
// measured). The strike: smash factor against the best a club gives, or without club speed the ball
// speed against the session's best with that club. Everything is turned to a right-hander's frame
// first (a left-hander's left and right swapped) and back again only for the words.
//
// A club's shots looked at together (Analyse): the faults - the ball curving or starting off line,
// the path across the ball, the face all over, an off-centre strike, hitting down on the driver or up
// on the irons, a driver launched low or spun too much - each with what's seen, why, what to feel
// (a cue about the ball and the target, never the body: that's what learning research favours), the
// number that shows it with the window it should be in, the drills for it, and what it costs in
// yards. The priority is the one costing most, with enough shots to be sure of it.
//
// Drills (Drills): what to set up, what to do, the cue, and the number each shot is graded on with
// its window at three levels. A set is ten balls; seven in the window moves the level up.
//
// The skills test (TestPoints): mixed clubs and targets, every ball a different one - points for the
// start line, the curve, the strike and the carry against the player's own. Taken again to see the
// change; the scores are kept.
//
// Progress (FProgress): each player's file in Saved/Coach - every session's summary, each drill's
// level and best set, every test - read and written whole (a few kilobytes).

#pragma once

#include "CoreMinimal.h"

namespace otg::coach
{
	// One shot on the range, as the coach is given it (mph, degrees, rpm, yards; + right)
	struct FSwing
	{
		FString Club;
		double Mph = 0, Vla = 0, Hla = 0, BackSpin = 0, SideSpin = 0, TotalSpin = 0, Axis = 0;
		// (the launch monitor's club numbers: NaN where it didn't measure them)
		double ClubMph = NAN, Aoa = NAN, Face = NAN, Path = NAN, Loft = NAN, Smash = NAN;
		double CarryYd = 0, TotalYd = 0, OfflineYd = 0;
		FString Source;
		bool bLefty = false;
		bool bTest = false;   // (a test shot, not a real swing)
	};

	// What each shot shows (a right-hander's frame: + right, a left-hander's mirrored)
	struct FRead
	{
		double Face = 0, Path = 0, FaceToPath = 0;   // (degrees)
		bool bMeasured = false;                      // (face and path from the club, not worked out from the ball)
		double Start = 0, Curve = 0;                 // (the start line, the spin axis)
		double SpinLoft = 0;
		double Smash = NAN, SmashBest = 0;           // (NaN: no club speed)
		double Aoa = NAN;
		double StartYd = 0, CurveYd = 0;             // (the offline split: from where it started, from the curve)
		FString Shape;                               // ("push fade", "straight", "pull hook"...)
	};
	OPENTEEGOLF_API FRead Read(const FSwing& S);

	// The numbers drills grade and faults are measured by
	enum class EMetric : uint8 { Start, Curve, FaceToPath, Face, Path, Smash, SpeedPct, Aoa, Launch, Spin, Offline, Count };
	OPENTEEGOLF_API FString MetricName(EMetric M);
	OPENTEEGOLF_API FString MetricValue(EMetric M, double V, bool bLefty);   // ("2.1° right", "1.43")
	// A shot's value of a metric (BestMph: the session's best ball speed with the club, for SpeedPct)
	// - false when the shot doesn't have it (no club data)
	OPENTEEGOLF_API bool Value(EMetric M, const FSwing& S, const FRead& R, double BestMph, double& Out);

	struct FFault
	{
		FString Id, Title, Seen, Why, Cue;
		EMetric Metric = EMetric::Start;
		double Value = 0, Lo = 0, Hi = 0;     // (the player's typical value, and the window it should be in)
		double CostYd = 0;                     // (what it costs a shot: yards offline or of carry)
		int32 Shots = 0;                       // (shots it's from)
		bool bSure = false;                    // (enough shots, and clear enough, to work on)
		TArray<FString> Drills;
	};

	struct FReport
	{
		FString Club;
		int32 Shots = 0;
		bool bClubData = false, bLefty = false;
		double Start = 0, StartSd = 0, Curve = 0, CurveSd = 0, Face = 0, FaceSd = 0, Path = 0, PathSd = 0, FaceToPath = 0, FaceToPathSd = 0;
		double Smash = NAN, SmashBest = 0, Aoa = NAN, Launch = 0, Spin = 0, Mph = 0, BestMph = 0;
		double Carry = 0, CarrySd = 0, Offline = 0, OfflineSd = 0;
		FString Shape;                          // (the usual shape)
		TArray<FFault> Faults;                  // (most costly first)
		const FFault* Priority() const { return Faults.Num() && Faults[0].bSure ? &Faults[0] : nullptr; }
		FString Line() const;                   // (one line: the priority, or how it's going)
	};
	// A club's shots looked at together (newest last; the last 20 used)
	OPENTEEGOLF_API FReport Analyse(const TArray<FSwing>& Shots);

	struct FDrill
	{
		FString Id, Name, For, Setup, How, Cue;
		EMetric Metric = EMetric::Start;
		double Lo[3] = { 0, 0, 0 }, Hi[3] = { 0, 0, 0 };   // (the window at each level)
		bool bAbs = false;                                  // (graded on the size, either side)
		FString Clubs;                                      // ("" any club; "DR" the driver; "irons")
		bool bNeedsClubData = false;
	};
	OPENTEEGOLF_API const TArray<FDrill>& Drills();
	OPENTEEGOLF_API const FDrill* FindDrill(const FString& Id);
	OPENTEEGOLF_API bool ClubFits(const FDrill& D, const FString& Club);
	// A shot graded: in the window or not, and its value (false from the function: it can't be graded)
	OPENTEEGOLF_API bool Grade(const FDrill& D, int32 Level, const FSwing& S, const FRead& R, double BestMph, bool& bIn, double& V);
	OPENTEEGOLF_API FString Window(const FDrill& D, int32 Level, bool bLefty);   // ("within 2° of the target line")
	constexpr int32 SetSize = 10, LevelUpAt = 7, Levels = 3;

	// The skills test: a ball's points (0-10) - start line 3, curve 3, strike 2, carry 2 - against the
	// player's usual carry with the club (StockYd: 0 none)
	constexpr int32 TestBalls = 12;
	OPENTEEGOLF_API int32 TestPoints(const FSwing& S, const FRead& R, double BestMph, double StockYd, FString* Why = nullptr);

	// ---- progress, kept

	struct FSession
	{
		FDateTime At;
		FString Club, Priority;       // (the fault worked on: its id)
		int32 Shots = 0;
		double Start = 0, StartSd = 0, FaceToPath = 0, FaceToPathSd = 0, Smash = NAN, Carry = 0, CarrySd = 0, OfflineSd = 0;
	};
	struct FDrillDone { int32 Level = 0, Sets = 0, BestSet = 0; FDateTime Last; };
	struct FTest { FDateTime At; int32 Score = 0; TArray<int32> Points; };
	struct OPENTEEGOLF_API FProgress
	{
		FString Key, Name;
		TArray<FSession> Sessions;              // (oldest first: the last 100 kept)
		TMap<FString, FDrillDone> DrillsDone;
		TArray<FTest> Tests;                    // (oldest first)
		static FString Folder();                // (Saved/Coach)
		static FProgress Load(const FString& Key, const FString& Name);
		bool Save() const;
		// (one session's summary for a club, the newest with it today replaced)
		void Note(const FReport& R);
	};

	// How the player has been doing on the course (the newest rounds kept in History): where drives
	// miss and which part of the game costs most - so the range work goes where the strokes are
	struct FOnCourse
	{
		int32 Rounds = 0, Drives = 0, MissLeft = 0, MissRight = 0, Fairways = 0, GirChances = 0, Gir = 0;
		double SgTee = 0, SgApproach = 0, SgShort = 0, SgPutt = 0;
		int32 SgRounds = 0;
		FString Weakest;      // ("tee", "approach", "short", "putt"; "" not enough)
		FString Line(bool bLefty) const;
	};
	OPENTEEGOLF_API FOnCourse OnCourse(const FString& Key, int32 MaxRounds = 10);

	// ---- the swing on camera: its tempo, from how much each picture changes from the one before
	struct FTempo
	{
		bool bOk = false;
		double Start = 0, Top = 0, Impact = 0, Finish = 0;   // (seconds into the clip)
		double Back = 0, Down = 0, Ratio = 0;                // (backswing, downswing, backswing / downswing)
		int32 AddressFrame = -1, TopFrame = -1, ImpactFrame = -1, FinishFrame = -1;
		FString Why;                                         // (not ok: why)
	};
	// Motion: each picture's change from the last (0-1), by its time; ShotT: when the shot came in
	OPENTEEGOLF_API FTempo TempoOf(const TArray<double>& Times, const TArray<double>& Motion, double ShotT);
}
