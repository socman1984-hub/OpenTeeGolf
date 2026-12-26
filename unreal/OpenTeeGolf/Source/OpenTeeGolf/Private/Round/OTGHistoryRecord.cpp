// The round written to its history file as it's played (FOTGRoundHistory, OTGHistory.h): begun on the
// first hole, every shot added as it finishes, each player's hole as they hole out (with its putts,
// penalties, fairway and green worked out from the shots), and the file written after every hole and
// when the round ends or is left.

#include "Round/OTGHistory.h"
#include "Round/OTGRound.h"
#include "Course/OTGCourseData.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Containers/Ticker.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGHistory, Log, All);

namespace
{
	double HistFlat(const otg::V3& A, const otg::V3& B) { return FMath::Sqrt((A.x - B.x) * (A.x - B.x) + (A.z - B.z) * (A.z - B.z)); }
	FVector3f HistF3(const otg::V3& V) { return FVector3f(V.x, V.y, V.z); }

	// The flight thinned to the points a ball moving straight from one to the next keeps within
	// KeepM of (halving, in time): about 20 a drive
	void HistThinFlight(const otg::ShotResult& R, const otg::V3& From, TArray<FVector3f>& OutP, TArray<float>& OutT)
	{
		constexpr float KeepM = 0.10f;
		TArray<FVector3f> P;
		TArray<float> T;
		P.Add(HistF3(From));
		T.Add(0.f);
		for (const otg::PathPoint& Q : R.points)
		{
			if (Q.t <= T.Last()) continue;
			P.Add(FVector3f(Q.x, Q.y, Q.z));
			T.Add(float(Q.t));
		}
		if (P.Num() < 2) return;
		TArray<bool> Kept;
		Kept.Init(false, P.Num());
		Kept[0] = Kept.Last() = true;
		TArray<TPair<int32, int32>> Todo;
		Todo.Emplace(0, P.Num() - 1);
		while (Todo.Num())
		{
			const TPair<int32, int32> S = Todo.Pop(EAllowShrinking::No);
			if (S.Value - S.Key < 2) continue;
			float Worst = 0;
			int32 At = -1;
			const float Span = FMath::Max(1e-6f, T[S.Value] - T[S.Key]);
			for (int32 i = S.Key + 1; i < S.Value; i++)
			{
				const float D = FVector3f::Dist(FMath::Lerp(P[S.Key], P[S.Value], FMath::Clamp((T[i] - T[S.Key]) / Span, 0.f, 1.f)), P[i]);
				if (D > Worst) { Worst = D; At = i; }
			}
			if (At >= 0 && Worst > KeepM) { Kept[At] = true; Todo.Emplace(S.Key, At); Todo.Emplace(At, S.Value); }
		}
		for (int32 i = 0; i < P.Num(); i++)
			if (Kept[i])
			{
				// (a step longer than the file's 16-bit centimetres: split)
				if (OutP.Num())
				{
					const int32 Parts = FMath::CeilToInt(FVector3f::Dist(P[i], OutP.Last()) / 300.f);
					for (int32 s = 1; s < Parts; s++) { OutP.Add(FMath::Lerp(OutP.Last(), P[i], 1.f / (Parts - s + 1))); OutT.Add(FMath::Lerp(OutT.Last(), T[i], 1.f / (Parts - s + 1))); }
				}
				OutP.Add(P[i]);
				OutT.Add(T[i]);
			}
	}
}

void FOTGRoundHistory::OnHoleStart()
{
	AOTGRound* R = Round;
	if (!R || !R->Data || R->bRange || R->bMini || R->bPractice || R->Replay.bWatch || !R->Turns.Game || !R->Data->Holes.IsValidIndex(R->HoleIndex)) return;
	const FOTGGame& G = *R->Turns.Game;
	if (!bOn)
	{
		bOn = true;
		StartedAt = FPlatformTime::Seconds();
		Rec = FOTGHistoryRound();
		Rec.CourseId = R->Data->CourseId;
		Rec.CourseName = !R->Data->CourseName.IsEmpty() ? R->Data->CourseName : R->Data->CourseId.Replace(TEXT("_"), TEXT(" "));
		Rec.Tee = R->TeeName;
		Rec.Pin = R->PinName;
		Rec.Format = G.F.Key;
		Rec.FormatName = G.F.Name;
		Rec.bHandicaps = G.bHandicaps;
		Rec.bOnline = R->Online.bOn;
		Rec.bBoost = R->Online.bOn && R->Online.bAnyBoost;
		Rec.bAutoPutt = R->AutoPutting();
		Rec.bGimmes = R->Gimmes();
		Rec.Start = Rec.End = FDateTime::Now();
		Rec.HolesPlanned = FMath::Max(1, R->LastHole - R->HoleIndex);
		for (int32 i = 0; i < G.Players.Num(); i++)
		{
			const FOTGGamePlayer& P = G.Players[i];
			FOTGHistoryPlayer H;
			H.Id = P.Id; H.Name = P.Name; H.Tee = P.Tee.IsEmpty() ? R->TeeName : P.Tee; H.Team = G.bTeamed ? P.Team : FString();
			H.Colour = P.Colour; H.Handicap = P.Handicap; H.bLeftHanded = P.bLeftHanded;
			for (int32 s = 0; s < G.Sides.Num(); s++) if (G.Sides[s].Members.Contains(i)) H.Side = uint8(s);
			Rec.Players.Add(H);
		}
		Path.Reset();
		// (testing, -historyautoplay=<holes>: test shots played until that many holes are done, then
		// the game closed - the round written to Saved/HistoryTest)
		int32 AutoHoles = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("historyautoplay="), AutoHoles) && AutoHoles > 0)
		{
			TWeakObjectPtr<AOTGRound> Weak(R);
			TSharedRef<double> Next = MakeShared<double>(FPlatformTime::Seconds() + 3);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, AutoHoles, Next](float) {
				AOTGRound* X = Weak.Get();
				if (!X) return false;
				if (FPlatformTime::Seconds() < *Next) return true;
				*Next = FPlatformTime::Seconds() + 1.0;
				FOTGRoundHistory& H = X->History;
				int32 Done = 0;
				for (const FOTGHistoryHole& Hh : H.Rec.Holes) for (const FOTGHistoryScore& S : Hh.Scores) if (S.Strokes >= 0) { Done++; break; }
				if (Done >= AutoHoles || X->Phase == AOTGRound::EPhase::Done)
				{
					UE_LOG(LogOTGHistory, Display, TEXT("History autoplay: %d holes done, closing"), Done);
					FPlatformMisc::RequestExit(false, TEXT("historyautoplay"));
					return false;
				}
				if (X->Phase == AOTGRound::EPhase::Ready) X->TestShot();
				else if (X->Phase != AOTGRound::EPhase::Flying) X->Continue();
				return true;
			}));
		}
		UE_LOG(LogOTGHistory, Display, TEXT("History: recording the round at %s (%d players)"), *Rec.CourseName, Rec.Players.Num());
	}
	const FOTGHole& H = R->Hole();
	CurHoleIndex = R->HoleIndex;
	CurHole = Rec.Holes.IndexOfByPredicate([&](const FOTGHistoryHole& X) { return X.Number == H.Number; });
	if (CurHole == INDEX_NONE)
	{
		FOTGHistoryHole X;
		X.Number = uint8(H.Number);
		X.Par = uint8(H.Par);
		X.Index = uint8(H.Index);
		const otg::V3 T = R->TeeOf(H, FString()), P = R->Pin();
		X.Tee = HistF3(T);
		X.Pin = HistF3(P);
		X.LengthM = HistFlat(T, P);
		X.Scores.SetNum(Rec.Players.Num());
		CurHole = Rec.Holes.Add(X);
	}
}

void FOTGRoundHistory::OnShot()
{
	AOTGRound* R = Round;
	if (!bOn || !Rec.Holes.IsValidIndex(CurHole) || !R->bHasRes || R->Replay.bOn || R->Replay.bWatch || R->HoleIndex != CurHoleIndex) return;
	const FOTGGame& G = *R->Turns.Game;
	if (!G.Sides.IsValidIndex(R->Turns.SideIdx)) return;
	const otg::ShotResult& Res = R->Res;
	const otg::V3 Pn = R->Pin();
	FOTGHistoryShot S;
	S.Side = uint8(R->Turns.SideIdx);
	S.Player = uint8(FMath::Max(0, G.Hitter(G.Sides[R->Turns.SideIdx])));
	S.Hole = uint8(CurHole);
	S.Stroke = uint8(FMath::Clamp(R->Strokes, 1, 255));
	S.Lie = uint8(R->Lie);
	const otg::Surface At = R->Course.SurfaceAt(Res.rest.x, Res.rest.z);
	S.Ended = uint8(At);
	S.Landed = Res.hasCarryPoint ? uint8(R->Course.SurfaceAt(Res.carryPoint.x, Res.carryPoint.z)) : S.Ended;
	if (Res.result == "holed") S.End = EOTGShotEnd::Holed;
	else if (Res.result == "water" || At == otg::Surface::Water) S.End = EOTGShotEnd::Water;
	else if (Res.result == "oob" || At == otg::Surface::Oob || At == otg::Surface::None) S.End = EOTGShotEnd::Oob;
	S.Penalty = S.End == EOTGShotEnd::Water || S.End == EOTGShotEnd::Oob ? 1 : 0;
	S.Club = R->Club;
	const FOTGShot& L = R->LastShot;
	S.BallMph = L.SpeedMph; S.Vla = L.VLA; S.Hla = L.HLA; S.BackSpin = L.BackSpin; S.SideSpin = L.SideSpin; S.TotalSpin = L.TotalSpin; S.SpinAxis = L.SpinAxis;
	// only the numbers the launch monitor sent (its club numbers NaN when not measured)
	S.Has = OTGShotData::Ball;
	if (L.LmCarryYd >= 0) { S.Has |= OTGShotData::LmCarry; S.LmCarryYd = float(L.LmCarryYd); }
	auto ClubNum = [&](double V, uint16 Bit, float& Out) { if (L.Club.bValid && FMath::IsFinite(V)) { S.Has |= Bit; Out = float(V); } else Out = 0; };
	ClubNum(L.Club.SpeedMph, OTGShotData::ClubSpeed, S.ClubMph); ClubNum(L.Club.AngleOfAttack, OTGShotData::Attack, S.Aoa);
	ClubNum(L.Club.FaceToTarget, OTGShotData::Face, S.Face); ClubNum(L.Club.Path, OTGShotData::Path, S.Path);
	ClubNum(L.Club.Loft, OTGShotData::Loft, S.Loft); ClubNum(L.Club.SmashFactor, OTGShotData::Smash, S.Smash);
	S.bClubData = (S.Has & OTGShotData::Club) != 0;
	S.Source = L.Source;
	const auto& O = R->LastOpts;
	S.bConditions = true;
	S.WindMps = O.windMps; S.WindFrom = O.windFromDeg; S.TempC = O.tempC;
	S.Humidity = O.humidity; S.Pressure = O.pressureHpa; S.Rain = O.rainMm;
	S.Wet = O.wet; S.Cloud = R->Weather.Cloud; S.Fog = R->Weather.Fog; S.Stimp = O.stimp;
	S.Carry = Res.carry; S.Total = Res.total; S.Offline = Res.offline; S.Apex = Res.apex;
	S.FromPin = HistFlat(R->PrevBall, Pn);
	S.ToPin = S.End == EOTGShotEnd::Holed ? 0.f : float(HistFlat(Res.rest, Pn));
	S.Heading = R->Heading;
	S.Start = HistF3(R->PrevBall);
	S.Rest = HistF3(Res.rest);
	S.Secs = uint32(FMath::Max(0.0, FPlatformTime::Seconds() - StartedAt));
	S.CarryT = Res.hasCarryPoint ? float(Res.carryPoint.t) : -1.f;
	HistThinFlight(Res, R->PrevBall, S.Points, S.Times);
	Rec.Shots.Add(MoveTemp(S));
}

void FOTGRoundHistory::OnHoleOut(int32 Side, int32 Total, bool bPicked)
{
	if (!bOn || !Rec.Holes.IsValidIndex(CurHole) || !Round->Turns.Game) return;
	const FOTGGame& G = *Round->Turns.Game;
	if (!G.Sides.IsValidIndex(Side)) return;
	FOTGHistoryHole& H = Rec.Holes[CurHole];
	const TArray<int32>& Members = G.Sides[Side].Members;
	const bool bShared = Members.Num() > 1;
	// the side's shots on the hole, in the order played
	TArray<const FOTGHistoryShot*> Mine;
	for (const FOTGHistoryShot& S : Rec.Shots) if (S.Hole == CurHole && S.Side == Side) Mine.Add(&S);
	for (int32 M : Members)
	{
		if (!H.Scores.IsValidIndex(M)) continue;
		FOTGHistoryScore& Sc = H.Scores[M];
		Sc = FOTGHistoryScore();
		Sc.Strokes = int8(FMath::Clamp(Total, 0, 127));
		Sc.bPicked = bPicked;
		Sc.bShared = bShared;
		if (G.Sides[Side].Mulligans.IsValidIndex(CurHoleIndex)) Sc.Mulligans = uint8(FMath::Clamp(G.Sides[Side].Mulligans[CurHoleIndex], 0, 15));
		if (bShared || !Mine.Num()) continue;
		int32 Putts = 0, Pens = 0;
		for (const FOTGHistoryShot* S : Mine) { if (S->IsPutt()) Putts++; Pens += S->Penalty; }
		// (auto-putt: the putts counted for them, from where the last shot stopped on the green)
		const FOTGHistoryShot& Last = *Mine.Last();
		if (!bPicked && Last.End != EOTGShotEnd::Holed && Last.Ended == uint8(otg::Surface::Green))
			Putts += FMath::Max(0, Total - Last.Stroke - Last.Penalty);
		Sc.Putts = int8(Putts);
		Sc.Penalties = int8(Pens);
		// the fairway: the tee shot on a par 4 or 5, kept on it (or missed to the left or right)
		const FOTGHistoryShot& First = *Mine[0];
		if (H.Par >= 4 && First.Stroke == 1)
			Sc.Fairway = First.End == EOTGShotEnd::Rest && First.Ended == uint8(otg::Surface::Fairway) ? 0 : First.Offline < 0 ? 1 : 2;
		// the green in regulation: on it (or in) with two strokes left for par
		Sc.Gir = 0;
		for (const FOTGHistoryShot* S : Mine)
			if (S->End == EOTGShotEnd::Holed || (S->End == EOTGShotEnd::Rest && S->Ended == uint8(otg::Surface::Green)))
			{
				if (S->Stroke + S->Penalty <= H.Par - 2) Sc.Gir = 1;
				break;
			}
	}
	Save();
}

// A mulligan: the shot it takes back (the side's last on this hole, past the strokes it goes back to)
// isn't kept - else the shot played again would be counted twice, its putts and greens with it
void FOTGRoundHistory::OnMulligan()
{
	AOTGRound* R = Round;
	if (!bOn || !Rec.Holes.IsValidIndex(CurHole)) return;
	for (int32 i = Rec.Shots.Num() - 1; i >= 0; i--)
	{
		const FOTGHistoryShot& S = Rec.Shots[i];
		if (S.Hole != CurHole || S.Side != R->Turns.SideIdx) continue;
		if (S.Stroke > R->Strokes) Rec.Shots.RemoveAt(i);
		break;
	}
}

void FOTGRoundHistory::OnRoundDone()
{
	if (!bOn) return;
	Rec.bFinished = true;
	Save();
}

void FOTGRoundHistory::Save()
{
	AOTGRound* R = Round;
	if (!bOn || !R) return;
	// (scores the round knows but weren't holed out here - an online player's, at their own computer)
	if (R->Turns.Game && R->Data)
	{
		const FOTGGame& G = *R->Turns.Game;
		for (FOTGHistoryHole& H : Rec.Holes)
		{
			const int32 Hi = R->Data->Holes.IndexOfByPredicate([&](const FOTGHole& X) { return X.Number == H.Number; });
			if (Hi == INDEX_NONE) continue;
			for (const FOTGSide& Sd : G.Sides)
				if (Sd.Scores.IsValidIndex(Hi) && Sd.Scores[Hi] >= 0)
					for (int32 M : Sd.Members)
						if (H.Scores.IsValidIndex(M) && H.Scores[M].Strokes < 0) { H.Scores[M].Strokes = int8(FMath::Min(Sd.Scores[Hi], 127)); H.Scores[M].bShared = Sd.Members.Num() > 1; }
		}
	}
	bool bAny = false;
	for (const FOTGHistoryHole& H : Rec.Holes) for (const FOTGHistoryScore& S : H.Scores) bAny |= S.Strokes >= 0;
	if (!bAny) return;
	Rec.End = FDateTime::Now();
	const FOTGWeather& W = R->Weather;
	Rec.WeatherKey = W.bLive ? FString(TEXT("live")) : W.Key;
	Rec.WeatherLabel = W.Label;
	Rec.WindMph = W.WindMph;
	Rec.TempC = W.TempC;
	if (Path.IsEmpty()) Path = otg::history::NewPath(Rec);
	if (!otg::history::SaveAs(Rec, Path)) { UE_LOG(LogOTGHistory, Warning, TEXT("History: couldn't write %s"), *Path); }
	else { UE_LOG(LogOTGHistory, Display, TEXT("History: %d holes, %d shots written to %s (%lld bytes)"), Rec.Holes.Num(), Rec.Shots.Num(), *FPaths::GetCleanFilename(Path), IFileManager::Get().FileSize(*Path)); }
}
