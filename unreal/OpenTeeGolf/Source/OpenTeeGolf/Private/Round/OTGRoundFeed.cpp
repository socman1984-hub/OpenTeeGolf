// The round as the live feed tells it (App/OTGLiveFeed.h; docs/live-feed.md says what each part means).
// Always in yards, feet, mph and degrees, whatever units the game shows; + is right, up and long.

#include "App/OTGLiveFeed.h"
#include "Round/OTGRound.h"
#include "Course/OTGCourseData.h"

#include "Round/OTGRoundShared.h"

namespace
{
	// A JSON object put together a field at a time (numbers rounded; one not measured is null)
	struct FFeedObj
	{
		FString S;
		FFeedObj& Raw(const TCHAR* K, const FString& V) { S += FString::Printf(TEXT("%s\"%s\":%s"), S.IsEmpty() ? TEXT("") : TEXT(","), K, *V); return *this; }
		static FString N(double V, int32 Places)
		{
			if (!FMath::IsFinite(V)) return TEXT("null");
			const double P = FMath::Pow(10.0, Places), R = FMath::RoundToDouble(V * P) / P;
			FString T = FString::Printf(TEXT("%.*f"), Places, R == 0 ? 0.0 : R);
			if (Places > 0) { while (T.EndsWith(TEXT("0"))) T.LeftChopInline(1); T.RemoveFromEnd(TEXT(".")); }
			return T;
		}
		static FString Q(const FString& V)
		{
			FString T = TEXT("\"");
			for (const TCHAR C : V)
			{
				if (C == '"' || C == '\\') { T += '\\'; T += C; }
				else if (C < 32) T += FString::Printf(TEXT("\\u%04x"), int32(C));
				else T += C;
			}
			return T + TEXT("\"");
		}
		FFeedObj& Num(const TCHAR* K, double V, int32 Places = 0) { return Raw(K, N(V, Places)); }
		FFeedObj& Str(const TCHAR* K, const FString& V) { return Raw(K, Q(V)); }
		FFeedObj& Bool(const TCHAR* K, bool b) { return Raw(K, b ? TEXT("true") : TEXT("false")); }
		FString Done() const { return TEXT("{") + S + TEXT("}"); }
	};
	FString FeedList(const TArray<FString>& L) { return TEXT("[") + FString::Join(L, TEXT(",")) + TEXT("]"); }

	FString FeedLie(otg::Surface S) { return UTF8_TO_TCHAR(otg::SurfaceName(S)); }

	// A player's id (their profile's, the same every round; one playing without a profile: their place in the
	// order), a side's (its player's, or a team's that plays one ball) and the tees they play
	FString FeedId(const FOTGGame& G, int32 P)
	{
		return !G.Players.IsValidIndex(P) ? FString() : G.Players[P].Id.IsEmpty() ? FString::FromInt(P + 1) : G.Players[P].Id;
	}
	FString FeedSideId(const FOTGGame& G, int32 S)
	{
		const FOTGSide& Sd = G.Sides[S];
		return Sd.Members.Num() == 1 ? FeedId(G, Sd.Members[0]) : TEXT("team-") + (Sd.Team.IsEmpty() ? FString::FromInt(S + 1) : Sd.Team);
	}
	FString FeedTee(const FOTGGame& G, int32 S, const FString& Rounds)
	{
		const FOTGSide& Sd = G.Sides[S];
		return Sd.Members.Num() == 1 && !G.Players[Sd.Members[0]].Tee.IsEmpty() ? G.Players[Sd.Members[0]].Tee : Rounds;
	}

	FString FeedBall(const FOTGShot& S)
	{
		return FFeedObj().Num(TEXT("speedMph"), S.SpeedMph, 1).Num(TEXT("launchDeg"), S.VLA, 1).Num(TEXT("directionDeg"), S.HLA, 1)
			.Num(TEXT("spinRpm"), S.TotalSpin).Num(TEXT("backSpinRpm"), S.BackSpin).Num(TEXT("sideSpinRpm"), S.SideSpin).Num(TEXT("spinAxisDeg"), S.SpinAxis, 1).Done();
	}
	FString FeedClub(const FOTGShot& S)
	{
		const FOTGClubData& C = S.Club;
		if (!C.bValid) return TEXT("null");
		const double Smash = FMath::IsFinite(C.SmashFactor) ? C.SmashFactor : FMath::IsFinite(C.SpeedMph) && C.SpeedMph > 1 ? S.SpeedMph / C.SpeedMph : NAN;
		return FFeedObj().Num(TEXT("speedMph"), C.SpeedMph, 1).Num(TEXT("attackDeg"), C.AngleOfAttack, 1).Num(TEXT("pathDeg"), C.Path, 1)
			.Num(TEXT("faceToTargetDeg"), C.FaceToTarget, 1).Num(TEXT("loftDeg"), C.Loft, 1).Num(TEXT("smash"), Smash, 2).Done();
	}
}

void FOTGRoundFeed::Watch(const AOTGRound* R, TArray<FString>& Events)
{
	const bool bPlays = R && R->Data && !R->IsHeld() && !R->Replay.bWatch;
	const FOTGGame* G = bPlays && !R->bRange ? R->Turns.Game.Get() : nullptr;
	if (R != Seen.Get() || Seen.IsStale())
	{
		// (left before the end)
		if (bRound && !bEnded) Events.Add(FFeedObj().Str(TEXT("type"), TEXT("roundEnd")).Str(TEXT("course"), Course).Bool(TEXT("finished"), false).Raw(TEXT("players"), TEXT("[]")).Done());
		*this = FOTGRoundFeed();
		Seen = R;
	}
	if (bPlays && R->Replay.bOn != bReplay)
	{
		bReplay = R->Replay.bOn;
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("replay")).Bool(TEXT("on"), bReplay).Done());
	}
	// (a replay flies the ball as a shot does: the round's own shot is as it was once it's over)
	if (!bPlays || R->Replay.bOn) return;

	const bool bNow = R->Phase == AOTGRound::EPhase::Flying;
	if (bNow && !bFlying)
	{
		Shot++;
		Who.Reset();
		WhoId.Reset();
		OutSide = R->Turns.SideIdx;
		if (G && G->Sides.IsValidIndex(R->Turns.SideIdx))
		{
			const int32 P = G->Hitter(G->Sides[R->Turns.SideIdx]);
			Who = G->Players.IsValidIndex(P) ? G->Players[P].Name : G->SideLabel(R->Turns.SideIdx);
			WhoId = FeedId(*G, P);
		}
		Club = R->Club;
		From = FeedLie(R->Lie);
		Hole = R->bRange || !R->Data->Holes.IsValidIndex(R->HoleIndex) ? 0 : R->Hole().Number;
		Stroke = R->bRange ? 0 : R->Strokes;
		bTheirs = R->Online.bRemoteShot;
	}
	auto Head = [&](const TCHAR* Type) {
		FFeedObj O;
		O.Str(TEXT("type"), Type).Num(TEXT("shot"), Shot).Str(TEXT("playerId"), WhoId).Str(TEXT("player"), Who).Raw(TEXT("hole"), Hole ? FFeedObj::N(Hole, 0) : TEXT("null"))
			.Raw(TEXT("stroke"), Stroke ? FFeedObj::N(Stroke, 0) : TEXT("null")).Str(TEXT("club"), Club).Str(TEXT("from"), From)
			.Bool(TEXT("putt"), From == TEXT("green")).Bool(TEXT("remote"), bTheirs)
			// (another computer's: its launch monitor's numbers aren't here)
			.Raw(TEXT("ball"), bTheirs ? FString(TEXT("null")) : FeedBall(R->LastShot)).Raw(TEXT("clubData"), bTheirs ? FString(TEXT("null")) : FeedClub(R->LastShot));
		return O;
	};
	if (bNow && !bFlying) Events.Add(Head(TEXT("shot")).Done());
	if (!bNow && bFlying && R->bHasRes)
	{
		const otg::ShotResult& Res = R->Res;
		const otg::Surface At = R->Course.SurfaceAt(Res.rest.x, Res.rest.z);
		Out = Res.result == "holed" ? TEXT("holed") : Res.result == "water" || (!R->bRange && At == otg::Surface::Water) ? TEXT("water")
			: !R->bRange && (Res.result == "oob" || At == otg::Surface::Oob || At == otg::Surface::None) ? TEXT("out") : TEXT("rest");
		FFeedObj O = Head(TEXT("result"));
		O.Str(TEXT("outcome"), Out).Num(TEXT("carryYd"), Res.carry * M_TO_YD, 1).Num(TEXT("totalYd"), Res.total * M_TO_YD, 1)
			.Num(TEXT("offlineYd"), Res.offline * M_TO_YD, 1).Num(TEXT("apexFt"), Res.apex * M_TO_FT, 1).Num(TEXT("flightSec"), Res.flightTime, 1)
			.Raw(TEXT("lie"), Out == TEXT("holed") || At == otg::Surface::None ? FString(TEXT("null")) : FFeedObj::Q(FeedLie(At)))
			.Raw(TEXT("toPinYd"), R->bRange || Out == TEXT("out") || Out == TEXT("water") ? FString(TEXT("null")) : FFeedObj::N(Out == TEXT("holed") ? 0 : Dist(Res.rest, R->Pin()) * M_TO_YD, 2));
		Events.Add(O.Done());
	}
	if (bNow && !bFlying) Out.Reset();
	bFlying = bNow;
	if (G && !R->RangeMode.Game.IsSet() && R->Data->Holes.IsValidIndex(R->HoleIndex)) WatchPlay(R, Events);
}

void FOTGRoundFeed::WatchPlay(const AOTGRound* R, TArray<FString>& Events)
{
	const FOTGGame* G = R->Turns.Game.Get();
	const FOTGHole& Now = R->Hole();
	auto Everyone = [&]() {
		TArray<FString> L;
		for (int32 s = 0; s < G->Sides.Num(); s++)
		{
			FFeedObj P;
			P.Str(TEXT("id"), FeedSideId(*G, s)).Str(TEXT("name"), G->SideLabel(s)).Str(TEXT("tee"), FeedTee(*G, s, R->TeeName));
			int32 Total = 0, ToPar = 0, Played = 0;
			for (int32 h = 0; h < G->Sides[s].Scores.Num() && h < R->Data->Holes.Num(); h++)
				if (const int32 X = G->Sides[s].Scores[h]; X > 0) { Total += X; ToPar += X - R->Data->Holes[h].Par; Played++; }
			L.Add(P.Num(TEXT("holesPlayed"), Played).Num(TEXT("total"), Total).Num(TEXT("toPar"), ToPar).Done());
		}
		return FeedList(L);
	};
	if (!bRound && !R->bPractice)
	{
		bRound = true;
		Course = R->Data->CourseName;
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("roundStart")).Str(TEXT("course"), Course).Str(TEXT("format"), G->F.Name).Str(TEXT("tee"), R->TeeName)
			.Num(TEXT("holes"), FMath::Max(0, FMath::Min(R->LastHole, R->Data->Holes.Num()) - R->FirstHole)).Bool(TEXT("resumed"), R->Setup_.bResume).Raw(TEXT("players"), Everyone()).Done());
	}

	// (a mulligan: always the last shot hit)
	const bool bFirstM = Mulligans.Num() != G->Sides.Num();
	if (bFirstM) Mulligans.SetNum(G->Sides.Num());
	for (int32 s = 0; s < G->Sides.Num(); s++)
	{
		const TArray<int32>& Is = G->Sides[s].Mulligans;
		if (Is == Mulligans[s]) continue;
		const int32 Were = Mulligans[s].IsValidIndex(R->HoleIndex) ? Mulligans[s][R->HoleIndex] : 0;
		if (!bFirstM && Is.IsValidIndex(R->HoleIndex) && Is[R->HoleIndex] > Were)
		{
			Events.Add(FFeedObj().Str(TEXT("type"), TEXT("mulligan")).Num(TEXT("shot"), Shot).Str(TEXT("playerId"), WhoId).Str(TEXT("player"), Who)
				.Num(TEXT("hole"), Now.Number).Num(TEXT("stroke"), R->Strokes + 1).Done());
			Turn.Reset();
		}
		Mulligans[s] = Is;
	}

	// (a score that wasn't there: that side's done with the hole. The first look at a round only notes them,
	// so one carried on with doesn't tell its old holes again)
	if (!R->bPractice)
	{
		const bool bFirst = Scores.Num() != G->Sides.Num();
		if (bFirst) Scores.SetNum(G->Sides.Num());
		for (int32 s = 0; s < G->Sides.Num(); s++)
		{
			const TArray<int32>& Is = G->Sides[s].Scores;
			if (Is == Scores[s]) continue;
			if (!bFirst)
				for (int32 h = 0; h < Is.Num(); h++)
					if (Is[h] > 0 && !(Scores[s].IsValidIndex(h) && Scores[s][h] > 0) && R->Data->Holes.IsValidIndex(h))
					{
						const FOTGHole& H = R->Data->Holes[h];
						// (how: the putts counted for them, holed, or finished from the menu. Another computer's
						// player: only that they're in)
						const bool bPicked = G->Sides[s].bPicked, bMine = s == OutSide, bGiven = DueStrokes >= 0 && bMine && !bPicked;
						const FString How = bPicked ? TEXT("pickedUp") : bGiven ? (R->AutoPutting() ? TEXT("autoPutt") : TEXT("gimme"))
							: bMine && Out == TEXT("holed") ? TEXT("holed") : R->Online.bOn && !R->Online.IsLocalSide(s) ? TEXT("other") : TEXT("finished");
						Events.Add(FFeedObj().Str(TEXT("type"), TEXT("hole")).Str(TEXT("playerId"), FeedSideId(*G, s)).Str(TEXT("player"), G->SideLabel(s)).Num(TEXT("hole"), H.Number).Num(TEXT("par"), H.Par)
							.Num(TEXT("strokes"), Is[h]).Num(TEXT("toPar"), Is[h] - H.Par).Str(TEXT("how"), How).Num(TEXT("puttsAdded"), bGiven ? Is[h] - DueStrokes : 0).Bool(TEXT("pickedUp"), bPicked).Done());
					}
			Scores[s] = Is;
		}
	}
	DueStrokes = R->bAutoPuttDue ? R->Strokes : -1;

	if (R->HoleIndex != HoleAt)
	{
		HoleAt = R->HoleIndex;
		Turn.Reset();
		Out.Reset();
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("holeStart")).Num(TEXT("hole"), Now.Number).Num(TEXT("par"), Now.Par).Num(TEXT("index"), Now.Index)
			.Num(TEXT("lengthYd"), Dist(R->TeeOf(Now, R->TeeName), R->Pin()) * M_TO_YD).Done());
	}
	if (R->Phase == AOTGRound::EPhase::Ready && G->Sides.IsValidIndex(R->Turns.SideIdx))
	{
		const int32 S = R->Turns.SideIdx, P = G->Hitter(G->Sides[S]);
		const FString T = FString::Printf(TEXT("%d|%d|%d|%d|%d"), HoleAt, S, P, R->Strokes, Shot);
		if (T != Turn)
		{
			Turn = T;
			Events.Add(FFeedObj().Str(TEXT("type"), TEXT("turn")).Str(TEXT("playerId"), FeedId(*G, P)).Str(TEXT("player"), G->Players.IsValidIndex(P) ? G->Players[P].Name : G->SideLabel(S))
				.Num(TEXT("hole"), Now.Number).Num(TEXT("stroke"), R->Strokes + 1).Done());
		}
	}
	if (bRound && !bEnded && R->Phase == AOTGRound::EPhase::Done)
	{
		bEnded = true;
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("roundEnd")).Str(TEXT("course"), Course).Bool(TEXT("finished"), true).Raw(TEXT("players"), Everyone()).Done());
	}
}

FString FOTGRoundFeed::State(AOTGRound* R)
{
	FFeedObj O;
	O.Str(TEXT("type"), TEXT("state"));
	if (!R || !R->Data) return O.Str(TEXT("screen"), TEXT("menu")).Done();
	if (R->IsHeld()) return O.Str(TEXT("screen"), TEXT("loading")).Done();
	if (R->Replay.bWatch) return O.Str(TEXT("screen"), TEXT("replay")).Done();
	const bool bGame = R->RangeMode.Game.IsSet(), bReady = R->Phase == AOTGRound::EPhase::Ready && !R->bPaused && !R->Replay.bOn;
	O.Str(TEXT("screen"), bGame ? TEXT("rangeGame") : R->bRange ? TEXT("range") : R->bMini ? TEXT("puttPutt") : R->bPractice ? TEXT("practice") : TEXT("round"));
	static const TCHAR* Phases[] = { TEXT("ready"), TEXT("flying"), TEXT("stopped"), TEXT("between"), TEXT("holeDone"), TEXT("roundDone") };
	O.Str(TEXT("phase"), R->Replay.bOn ? TEXT("replay") : Phases[int32(R->Phase)]);
	O.Bool(TEXT("ready"), bReady && R->Online.MayHit());
	O.Str(TEXT("course"), R->Data->CourseName).Str(TEXT("tee"), R->TeeName);

	const FString Name = Clubs[ClubIndex(R->Club)].Name;
	O.Raw(TEXT("club"), FFeedObj().Str(TEXT("code"), R->Club).Str(TEXT("name"), Name).Done());
	O.Str(TEXT("hand"), R->HitterLeftHanded() ? TEXT("left") : TEXT("right"));
	// (the lie of the ball waiting to be hit, or that's just stopped)
	const bool bLie = !R->bRange && !bGame && !R->bMini && (R->Phase == AOTGRound::EPhase::Ready || R->Phase == AOTGRound::EPhase::Resting);
	O.Raw(TEXT("lie"), bLie ? FFeedObj().Str(TEXT("code"), FeedLie(R->Lie)).Str(TEXT("name"), SurfaceDisplay(R->Lie)).Done() : FString(TEXT("null")));

	const bool bHole = !R->bRange && !bGame && R->Data->Holes.IsValidIndex(R->HoleIndex);
	double PinOff = NAN;
	if (bHole)
	{
		const FOTGHole& H = R->Hole();
		const otg::V3 P = R->Pin();
		O.Raw(TEXT("hole"), FFeedObj().Num(TEXT("number"), H.Number).Num(TEXT("par"), H.Par).Num(TEXT("index"), H.Index)
			.Num(TEXT("lengthYd"), Dist(R->TeeOf(H, R->TeeName), P) * M_TO_YD).Done());
		const bool bNext = R->Phase == AOTGRound::EPhase::Ready || R->Phase == AOTGRound::EPhase::Resting;
		O.Num(TEXT("stroke"), R->Strokes + (bNext ? 1 : 0));
		// (from where the ball was, while it's in the air)
		FFeedObj Pin;
		Pin.Num(TEXT("distanceYd"), R->DistToPin() * M_TO_YD, 2).Num(TEXT("elevationFt"), (P.y - R->Ball.y) * M_TO_FT, 1);
		double Plays = NAN;
		if (bReady && !R->bMini && !R->OnGreen())
			if (const FOTGCaddieAdvice& A = R->Caddie.Advise(); A.bOn && A.Kind == FOTGCaddieAdvice::EKind::Approach && A.PlaysM > 0) Plays = A.PlaysM * M_TO_YD;
		O.Raw(TEXT("pin"), Pin.Num(TEXT("playsLikeYd"), Plays).Done());
		PinOff = FMath::RadiansToDegrees(FMath::UnwindRadians(R->Heading - HeadingTo(R->Ball, P.x, P.z)));
	}
	// (the ground the ball's on, along the aim: as it is, whether or not sloped lies are on, and on the green too)
	FFeedObj Slope;
	if (bHole && !R->bMini && (R->Phase == AOTGRound::EPhase::Ready || R->Phase == AOTGRound::EPhase::Resting))
	{
		const otg::StanceSlope Sl = otg::StanceSlopeAt(R->Course, R->Ball.x, R->Ball.z, R->Heading, false);
		Slope.Num(TEXT("alongDeg"), Sl.uphillDeg, 1).Num(TEXT("acrossDeg"), Sl.aboveDeg, 1);
	}
	O.Raw(TEXT("slope"), Slope.S.IsEmpty() ? FString(TEXT("null")) : Slope.Done());
	if (!bHole) O.Raw(TEXT("hole"), TEXT("null")).Raw(TEXT("stroke"), TEXT("null")).Raw(TEXT("pin"), TEXT("null"));
	O.Raw(TEXT("aim"), FFeedObj().Num(TEXT("distanceYd"), R->AimDist * M_TO_YD, 1).Num(TEXT("offPinDeg"), PinOff, 1).Done());

	double Mps = 0, FromDeg = 0;
	R->HoleWind(Mps, FromDeg);
	const double Rel = Mps > 0 ? FMath::UnwindDegrees(FromDeg - FMath::RadiansToDegrees(R->Heading)) : 0;
	O.Raw(TEXT("wind"), FFeedObj().Num(TEXT("mph"), Mps * 2.23694).Num(TEXT("fromDeg"), Rel).Done());
	O.Raw(TEXT("weather"), FFeedObj().Str(TEXT("name"), R->Weather.Label).Num(TEXT("tempF"), R->Weather.TempC * 1.8 + 32).Num(TEXT("rainMm"), R->Weather.RainMm, 1).Done());

	// everyone's score (a team that plays one ball is one of them)
	const FOTGGame* G = bHole && !R->bPractice ? R->Turns.Game.Get() : nullptr;
	if (!G) return O.Raw(TEXT("format"), TEXT("null")).Raw(TEXT("holes"), TEXT("[]")).Raw(TEXT("players"), TEXT("[]")).Done();
	O.Str(TEXT("format"), G->F.Name);
	TArray<FString> Holes, Players;
	const int32 First = FMath::Max(0, R->FirstHole), End = FMath::Min(R->LastHole, R->Data->Holes.Num());
	for (int32 h = First; h < End; h++) Holes.Add(FFeedObj().Num(TEXT("number"), R->Data->Holes[h].Number).Num(TEXT("par"), R->Data->Holes[h].Par).Done());
	for (int32 s = 0; s < G->Sides.Num(); s++)
	{
		const FOTGSide& S = G->Sides[s];
		const bool bUp = s == R->Turns.SideIdx && R->Phase != AOTGRound::EPhase::Done;
		int32 Total = 0, ToPar = 0;
		TArray<FString> Card;
		for (int32 h = First; h < End; h++)
		{
			const int32 X = S.Scores.IsValidIndex(h) ? S.Scores[h] : -1;
			if (X > 0) { Total += X; ToPar += X - R->Data->Holes[h].Par; }
			Card.Add(X > 0 ? FString::FromInt(X) : FString(TEXT("null")));
		}
		Players.Add(FFeedObj().Str(TEXT("id"), FeedSideId(*G, s)).Str(TEXT("name"), G->SideLabel(s)).Str(TEXT("tee"), FeedTee(*G, s, R->TeeName))
			.Str(TEXT("hitterId"), FeedId(*G, G->Hitter(S))).Str(TEXT("hitter"), G->Players.IsValidIndex(G->Hitter(S)) ? G->Players[G->Hitter(S)].Name : FString())
			.Bool(TEXT("up"), bUp).Num(TEXT("strokesThisHole"), bUp ? R->Strokes : S.Strokes).Num(TEXT("total"), Total).Num(TEXT("toPar"), ToPar).Raw(TEXT("scores"), FeedList(Card)).Done());
	}
	return O.Raw(TEXT("holes"), FeedList(Holes)).Raw(TEXT("players"), FeedList(Players)).Done();
}
