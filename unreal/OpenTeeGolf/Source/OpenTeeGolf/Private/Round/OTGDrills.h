#pragma once

#include "Course/OTGCourseSubsystem.h"
#include "Round/OTGHistory.h"

namespace otg::drills
{
	inline TArray<int32> MissesFor(const FOTGHistoryRound& R, const TMap<int32, double>& Gained)
	{
		TArray<int32> Misses;
		for (const auto& Pair : Gained)
			if (Pair.Value < -0.05 && R.Holes.IsValidIndex(R.Shots[Pair.Key].Hole)) Misses.Add(Pair.Key);
		Misses.Sort([&](int32 A, int32 B) { return Gained[A] == Gained[B] ? A < B : Gained[A] < Gained[B]; });
		if (Misses.Num() > 3) Misses.SetNum(3);
		return Misses;
	}

	inline bool Open(UOTGCourseSubsystem* C, TSharedPtr<const FOTGHistoryRound> RP, TArray<int32> Picks)
	{
		if (!C || !RP || !Picks.Num() || !RP->Shots.IsValidIndex(Picks[0])) return false;
		const auto& S = RP->Shots[Picks[0]];
		if (!RP->Players.IsValidIndex(S.Player) || !RP->Holes.IsValidIndex(S.Hole)) return false;
		FOTGRoundSetup D;
		D.CourseId = RP->CourseId;
		D.Tee = RP->Players[S.Player].Tee;
		D.Pin = RP->Pin;
		D.StartHole = RP->Holes[S.Hole].Number;
		D.Weather = TEXT("calm");
		D.bPractice = true;
		D.DrillRound = RP;
		D.DrillShots = MoveTemp(Picks);
		C->PendingSetup = MoveTemp(D);
		C->bHasPendingSetup = true;
		if (C->PlayCourse(RP->CourseId)) return true;
		C->bHasPendingSetup = false;
		C->PendingSetup = FOTGRoundSetup();
		return false;
	}
}
