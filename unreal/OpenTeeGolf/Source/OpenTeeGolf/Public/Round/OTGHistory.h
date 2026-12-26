// Every round played, kept to look back at: the main menu's History page (SOTGMainMenuHistory.cpp).
//
// A round is written as it's played - after every hole, and when the round ends or is left - so a
// round given up half way still keeps the holes finished. One file a round in Saved/History
// (.otground): the course, when, the tees and pins, the game, the weather and the players; each hole's
// par, stroke index and length, and each player's score, putts, penalties, fairway and green in
// regulation; and every shot: who hit it, the club, the lie, the launch monitor's numbers, how far it
// went and where it finished, how far from the pin before and after - and its flight, thinned to the
// points it needs within 10 cm (about 20 a drive), so a past shot can be drawn or watched again.
// Written small (plain numbers, then squeezed with zlib, as OTGShotRecord.h's): an 18-hole round of
// one player is about 8-15 KB.
//
// Not kept: the driving range, putt-putt, and a saved shot watched from the menu. The range's games
// (target practice, closest to the pin, long drive, golf bocce, knock-down) keep their results apart:
// OTGGameHistory.h.
//
// otg::history::Stats works out a player's numbers for a round (fairways, greens, putts, scrambling,
// sand saves, driving, proximity, scoring by par, strokes gained against a tour player's average); the
// History page adds them up across rounds.

#pragma once

#include "CoreMinimal.h"
#include "LaunchMonitor/OTGLaunchMonitorTypes.h"

class AOTGRound;
struct FOTGShotRecord;

struct FOTGHistoryPlayer
{
	FString Id, Name, Tee, Team;
	FLinearColor Colour = FLinearColor::White;
	float Handicap = 0;
	uint8 Side = 0;          // (the side whose ball they play: a team's in scramble and alternate shot)
	bool bLeftHanded = false;
	// The same player across rounds: their profile, or (no profile) their name
	FString Key() const { return Id.IsEmpty() ? TEXT("name:") + Name : Id; }
};

enum class EOTGShotEnd : uint8 { Rest, Holed, Water, Oob };

// The launch monitor's numbers a shot has (FOTGHistoryShot::Has): only those it sent
namespace OTGShotData
{
	enum : uint16
	{
		BallSpeed = 1 << 0, Launch = 1 << 1, Direction = 1 << 2, TotalSpin = 1 << 3, BackSpin = 1 << 4, SideSpin = 1 << 5, SpinAxis = 1 << 6, LmCarry = 1 << 7,
		ClubSpeed = 1 << 8, Attack = 1 << 9, Face = 1 << 10, Path = 1 << 11, Loft = 1 << 12, Smash = 1 << 13,
		Ball = BallSpeed | Launch | Direction | TotalSpin | BackSpin | SideSpin | SpinAxis,
		Club = ClubSpeed | Attack | Face | Path | Loft | Smash,
	};
}

struct FOTGHistoryShot
{
	uint8 Player = 0, Side = 0;
	uint8 Hole = 0;          // (which of the round's Holes)
	uint8 Stroke = 1;        // (its stroke on the hole, penalties before it counted)
	uint8 Penalty = 0;       // (strokes added after it: the water, out of bounds)
	uint8 Lie = 0, Landed = 0, Ended = 0;   // (otg::Surface: where it was hit from, where it came down, where it stopped)
	EOTGShotEnd End = EOTGShotEnd::Rest;
	FString Club;            // (its code: DR, I7, PT...)
	// the launch monitor's numbers
	float BallMph = 0, Vla = 0, Hla = 0, BackSpin = 0, SideSpin = 0, TotalSpin = 0, SpinAxis = 0;
	bool bClubData = false;  // (any club number sent)
	float ClubMph = 0, Aoa = 0, Face = 0, Path = 0, Smash = 0, Loft = 0;
	float LmCarryYd = 0;     // (the launch monitor's own carry)
	uint16 Has = 0;          // (which numbers the launch monitor sent: OTGShotData; older files: all the ball's, and the club's but loft if any)
	FString Source;          // (the launch monitor: mevo, r10, square, frp, launch-monitor, test)
	bool Sent(uint16 Bits) const { return (Has & Bits) == Bits; }
	// how it went (metres: Offline + right) and how far from the pin before and after
	float Carry = 0, Total = 0, Offline = 0, Apex = 0, FromPin = 0, ToPin = 0;
	float Heading = 0;       // (the aim: radians, 0 north, + east)
	FVector3f Start = FVector3f::ZeroVector, Rest = FVector3f::ZeroVector;   // (course metres)
	uint32 Secs = 0;         // (when, from the round's start)
	// its flight (course metres, seconds from the strike): thinned, may be empty
	TArray<FVector3f> Points;
	TArray<float> Times;
	float CarryT = -1;       // (when it came down: -1 none)

	// Actual wind (including the gust), air and playing surface at impact. Older files
	// have only the round's final wind speed and temperature.
	bool bConditions = false;
	float WindMps = 0, WindFrom = 0, TempC = 20, Humidity = .55f, Pressure = 0;
	float Rain = 0, Wet = 0, Cloud = 0, Fog = 0, Stimp = 0;

	bool IsPutt() const;
};

struct FOTGHistoryScore
{
	int8 Strokes = -1;       // (-1: not played)
	int8 Putts = -1;         // (-1: not known)
	int8 Penalties = 0;
	int8 Fairway = -1;       // (-1 none - a par 3, or not known; 0 hit; 1 missed left; 2 missed right)
	int8 Gir = -1;           // (-1 not known; 0 missed; 1 hit)
	bool bPicked = false;
	bool bShared = false;    // (a team's ball: the score is the team's)
	uint8 Mulligans = 0;     // (shots taken back on the hole, up to 15: not in the strokes)
};

struct FOTGHistoryHole
{
	uint8 Number = 0, Par = 4, Index = 0;
	float LengthM = 0;
	FVector3f Tee = FVector3f::ZeroVector, Pin = FVector3f::ZeroVector;
	TArray<FOTGHistoryScore> Scores;   // (one a player)
};

struct OPENTEEGOLF_API FOTGHistoryRound
{
	FString CourseId, CourseName, Tee, Pin, Format, FormatName;
	bool bHandicaps = false, bOnline = false, bFinished = false, bAutoPutt = false;
	bool bGimmes = false;     // (putts inside the gimme circle given)
	bool bBoost = false;     // (a shot played with club boost: Settings > Club boost - shown with the round wherever it's compared)
	FDateTime Start, End;    // (local time)
	int32 HolesPlanned = 18;
	FString WeatherKey, WeatherLabel;
	float WindMph = 0, TempC = 20;
	TArray<FOTGHistoryPlayer> Players;
	TArray<FOTGHistoryHole> Holes;     // (in the order played)
	TArray<FOTGHistoryShot> Shots;

	int32 PlayerOf(const FString& Key) const;
	int32 HolesPlayed(int32 Player) const;
	int32 Strokes(int32 Player) const;
	int32 Par(int32 Player) const;      // (of the holes played)
	FString WhenText(bool bTime) const;
	// A shot as a saved shot (OTGShotRecord.h), to watch on its course
	bool ToShotRecord(int32 ShotIdx, FOTGShotRecord& Out) const;
};

namespace otg::history
{
	// ---- the files
	OPENTEEGOLF_API TArray<uint8> Encode(const FOTGHistoryRound& R);
	OPENTEEGOLF_API bool Decode(const TArray<uint8>& Bytes, FOTGHistoryRound& Out);
	// Saved/History (-historytest: Saved/HistoryTest, filled with made-up rounds)
	OPENTEEGOLF_API FString Folder();
	OPENTEEGOLF_API bool SaveAs(const FOTGHistoryRound& R, const FString& Path);
	OPENTEEGOLF_API FString NewPath(const FOTGHistoryRound& R);
	OPENTEEGOLF_API bool Load(const FString& Path, FOTGHistoryRound& Out);
	struct FSaved { FString Path; int64 Bytes = 0; TSharedPtr<const FOTGHistoryRound> Rec; };
	// Every round kept, newest first (read once and remembered while the file's unchanged)
	OPENTEEGOLF_API TArray<FSaved> List();
	OPENTEEGOLF_API bool Delete(const FString& Path);
	// (testing: made-up rounds written to the folder, if it has none)
	OPENTEEGOLF_API void MakeTestRounds(const TArray<TPair<FString, FString>>& Courses);

	// ---- clubs: the name, the order in the bag (driver first), a typical full carry (yards)
	OPENTEEGOLF_API FString ClubName(const FString& Code);
	OPENTEEGOLF_API int32 ClubOrder(const FString& Code);
	OPENTEEGOLF_API double ClubCarryYd(const FString& Code);
	// A typical strike with one (ball speed mph, launch degrees, back spin rpm; false: no such club, or
	// the putter). Which clubs a player carries: OTGClubs.h
	OPENTEEGOLF_API bool ClubStrike(const FString& Code, double& Mph, double& Vla, double& Spin);

	// ---- strokes gained: what a tour player averages to hole out from there (Lie otg::Surface)
	OPENTEEGOLF_API double Expected(uint8 Lie, double Metres);

	// ---- a player's numbers for a round
	struct FStats
	{
		int32 Holes = 0, Strokes = 0, Par = 0;
		int32 FairwayChances = 0, Fairways = 0, MissLeft = 0, MissRight = 0;
		int32 GirChances = 0, Gir = 0;
		int32 PuttHoles = 0, Putts = 0, OnePutts = 0, ThreePutts = 0, PuttsOnGir = 0;
		int32 ScrambleChances = 0, Scrambles = 0;
		int32 SandChances = 0, SandSaves = 0;
		int32 Penalties = 0;
		int32 Drives = 0;
		double DriveSum = 0, LongestDrive = 0;
		int32 Approaches = 0;
		double ProxSum = 0, ClosestApproach = -1;
		int32 ParCount[3] = { 0, 0, 0 }, ParToPar[3] = { 0, 0, 0 };   // (par 3, 4, 5: holes, and strokes over par)
		int32 Eagles = 0, Birdies = 0, Pars = 0, Bogeys = 0, Doubles = 0;
		bool bSg = false;
		double SgTee = 0, SgApproach = 0, SgShort = 0, SgPutt = 0;
		int32 SgHoles = 0;
		double LongestPutt = 0;              // (holed)
		bool bDifferential = false;
		double Differential = 0;             // (an 18-hole score over par, each hole at most a net double bogey)
		int32 ToPar() const { return Strokes - Par; }
		double SgTotal() const { return SgTee + SgApproach + SgShort + SgPutt; }
	};
	OPENTEEGOLF_API FStats Stats(const FOTGHistoryRound& R, int32 Player);
	// A handicap-like index from the newest 20 differentials (the best 8 of 20 averaged, fewer for
	// fewer rounds as the World Handicap System has it; against par, not a course rating). False: not enough
	OPENTEEGOLF_API bool Index(const TArray<double>& NewestFirst, double& Out);
	// ... of one player (their Key) from the rounds kept; false: fewer than three rounds that count
	OPENTEEGOLF_API bool PlayerIndex(const TArray<FSaved>& NewestFirst, const FString& PlayerKey, double& Out);
	// ---- a practice plan: where a player's newest rounds (ten at most) lose the most strokes, and
	// what to do about each on the Practice page. Strokes are a round's worth (18 holes); Mode is the
	// Practice page's card that works on it and Arg what to set there (target practice: the target's yards)
	struct FPlanItem { FString Area, Why, Do, Mode, Arg; double PerRound = 0; };
	struct FPlan
	{
		int32 Rounds = 0, Holes = 0;
		FString Name;
		double Tee = 0, Approach = 0, Short = 0, Putt = 0;
		TArray<FPlanItem> Items;     // (the most costly first; empty with too little to go on)
		FString Note;                // (said above them, or in their place)
	};
	OPENTEEGOLF_API FPlan Plan(const TArray<FSaved>& NewestFirst, const FString& PlayerKey);
	// A round's highlights: its best shots (Max at most, in the order played) - the ones that gained the
	// most strokes, with more for a hole-out from off the green, a long putt dropping, the longest
	// drive and an approach left close. PlayerName: only theirs (empty: everyone's). Indexes into Shots
	OPENTEEGOLF_API TArray<int32> Highlights(const FOTGHistoryRound& R, int32 Max = 5, const FString& PlayerName = FString());
	// Strokes gained of each of a player's shots on a round (indexes into Shots, and the value): the
	// shots of a team's ball have none
	OPENTEEGOLF_API void ShotsGained(const FOTGHistoryRound& R, int32 Player, TMap<int32, double>& Out);
}

// Writing the round as it's played (AOTGRound's part: hooks in OTGRoundShot.cpp and OTGRound.cpp)
struct OPENTEEGOLF_API FOTGRoundHistory
{
	AOTGRound* Round = nullptr;

	void OnHoleStart();      // (the first: the record begun)
	void OnShot();           // (a shot just finished: FinishShotHere, before the ball's moved on)
	void OnHoleOut(int32 Side, int32 Total, bool bPicked);
	void OnMulligan();       // (the side's last shot taken back: out of the record too)
	void OnBoost() { Rec.bBoost = true; }   // (a shot played with club boost: the round is marked boosted)
	void OnRoundDone();
	void Save();             // (also as the round's left: EndPlay)

	bool bOn = false;
	FOTGHistoryRound Rec;
	FString Path;
	double StartedAt = 0;
	int32 CurHole = -1;      // (Rec.Holes' entry for the hole being played)
	int32 CurHoleIndex = -1; // (... and the course's)
};
