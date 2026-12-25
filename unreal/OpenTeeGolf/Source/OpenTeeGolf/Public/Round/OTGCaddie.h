// The caddie's numbers: what a player hits each club, and how they're hitting it today - worked out
// from the shots the rounds keep (OTGHistory.h), with no round needed. The round's own part
// (FOTGRoundCaddie, OTGRoundParts.h) turns them into a club for the shot in front of the player.
//
// The bag (BuildBag): for each club, the player's usual full swing - the middle ball speed, launch,
// spin and start line of their latest full swings with it, as the launch monitor measured them (so
// the wind, the lie and club boost of the day they were hit don't come into it). Part swings are
// left out: a club's full swings are those near its fastest. A club with few shots leans on the
// typical strike for it, scaled to how hard the player hits the clubs either side of it and with
// their shape (start line, curve); with none, it is that. A club hardly hit that would carry past
// the longer club beside it (or short of the shorter) is given the usual gap to it. Each club's
// stock carry and total are that swing flown over flat fairway in still air.
// Test shots count only for a player with no real ones.
//
// Today's form (FormOf): the round's latest full swings against the bag - a little faster or slower,
// starting left or right, curving more or less - pulled toward "as usual" while there are few.

#pragma once

#include "CoreMinimal.h"
#include "Round/OTGHistory.h"
#include "Physics/OTGBallPhysics.h"

namespace otg::caddie
{
	// Observed carry and cross-track spread in course metres. Positive bias is right.
	struct FPattern
	{
		int32 N = 0, Short = 0;
		double Carry = 0, Bias = 0, Width = 0, Depth = 0;
		bool Ready() const { return N >= 5; }
	};
	struct FClub
	{
		FString Code;
		FPattern Overall;
		TMap<uint8, FPattern> Lies;
		const FPattern& Pattern(uint8 Lie) const
		{
			const auto* P = Lies.Find(Lie);
			return P && P->Ready() ? *P : Overall;
		}
		int32 Shots = 0;          // (the player's full swings it's from: 0, the typical strike scaled to them)
		double Mph = 0, Vla = 0, Hla = 0, BackSpin = 0, SideSpin = 0;   // (Hla, SideSpin: + right)
		double CarryM = 0, TotalM = 0;   // (stock: flat fairway, still air)
	};

	struct OPENTEEGOLF_API FBag
	{
		TArray<FClub> Clubs;      // (in the bag's order, driver first; no putter)
		int32 Shots = 0;          // (full swings it's from, all clubs)
		double Strength = 1;      // (the player's ball speed against the typical strike's, across their clubs)
		bool bRealOnly = false;   // (the player has real shots: test shots left out)
		const FClub* Find(const FString& Code) const;
	};

	struct FForm
	{
		int32 Shots = 0;          // (this round's full swings it's from)
		double Speed = 1;         // (ball speed against the bag's)
		double Hla = 0, SideSpin = 0;   // (added to the bag's: degrees, rpm; + right)
	};

	// The player's bag from every round kept (newest first), and the round being played (Live, whose
	// file - LivePath - is passed over: what's on disk is behind it). Key: FOTGHistoryPlayer::Key.
	// Carry: the clubs in it (none given: the ones the player carries, otg::clubs::Bag)
	OPENTEEGOLF_API FBag BuildBag(const FString& Key, const FOTGHistoryRound* Live = nullptr, const FString& LivePath = FString(), const TArray<FString>& Carry = {});
	OPENTEEGOLF_API FForm FormOf(const FOTGHistoryRound& Live, const FString& Key, const FBag& Bag);
	// The club as the player would strike it now (Power: a part swing's share of the ball speed)
	OPENTEEGOLF_API otg::Shot Strike(const FClub& C, const FForm& F, double Power = 1);
	// Auto-aim: which way a shot should finish. The shot as it's expected to fly - how far it carries and
	// finishes, and how it lands and spreads - tried on every line round Base, against the ground there
	struct FLineAsk
	{
		FVector2D Ball = FVector2D::ZeroVector, Pin = FVector2D::ZeroVector;
		TArray<FVector2D> Path;      // (the way the hole is played: its tee, its aim points, the pin)
		bool bAtPin = false;         // (the shot gets there: as near the pin as is safe - else down the fairway)
		double Base = 0;             // (the bearing looked round: radians, 0 north, + east)
		double CarryM = 0, FinishM = 0;
		double CarryTurn = 0;        // (the landing's bearing from the ball less the finish's)
		FPattern Spread;             // (its Width and Depth)
	};
	// Bearings to finish on, the best first
	OPENTEEGOLF_API TArray<double> Lines(const otg::Course& Course, const FLineAsk& Ask);
	// The point that far from the ball along the way the hole is played (the pin, when it's nearer)
	OPENTEEGOLF_API FVector2D AlongPath(const FVector2D& Ball, const TArray<FVector2D>& Path, double M);
	// A strike's stock carry and total (metres): flown over flat fairway in still air
	OPENTEEGOLF_API void Stock(const otg::Shot& S, double& CarryM, double& TotalM);
}
