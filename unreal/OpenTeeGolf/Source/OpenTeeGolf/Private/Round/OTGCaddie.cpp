// See OTGCaddie.h.

#include "Round/OTGCaddie.h"
#include "Misc/Paths.h"

namespace
{
	constexpr int32 CadLook = 80;     // (a club's latest shots looked at)
	constexpr int32 CadKeep = 30;     // (... and the full swings among them its numbers come from)
	constexpr int32 CadFormShots = 8; // (today's form: the round's latest full swings)
	constexpr double CadLean = 3;     // (as many shots' worth of "the typical strike" / "as usual" mixed in)

	struct FCadShot { double Mph = 0, Vla = 0, Hla = 0, Back = 0, Side = 0; bool bTest = false; };

	double CadQuantile(TArray<double> V, double Q)
	{
		if (!V.Num()) return 0;
		V.Sort();
		const double At = Q * (V.Num() - 1);
		const int32 I = FMath::FloorToInt(At);
		return I + 1 < V.Num() ? FMath::Lerp(V[I], V[I + 1], At - I) : V.Last();
	}
	double CadMedian(const TArray<double>& V) { return CadQuantile(V, 0.5); }

	// (a swing the bag can use: not a putt, with a club, its ball speed measured)
	bool CadUsable(const FOTGHistoryShot& S)
	{
		return !S.IsPutt() && !S.Club.IsEmpty() && S.Club != TEXT("PT") && S.Sent(OTGShotData::BallSpeed) && S.BallMph >= 5;
	}

	// One round's shots by the player, newest first, each club's added to what's there
	void CadGather(const FOTGHistoryRound& R, const FString& Key, TMap<FString, TArray<FCadShot>>& Out)
	{
		const int32 P = R.PlayerOf(Key);
		if (P == INDEX_NONE) return;
		for (int32 i = R.Shots.Num() - 1; i >= 0; i--)
		{
			const FOTGHistoryShot& S = R.Shots[i];
			if (S.Player != P || !CadUsable(S)) continue;
			TArray<FCadShot>& A = Out.FindOrAdd(S.Club);
			if (A.Num() < CadLook) A.Add(FCadShot{ S.BallMph, S.Vla, S.Hla, S.BackSpin, S.SideSpin, S.Source == TEXT("test") });
		}
	}

	// Flat fairway everywhere: where a club's stock carry and total are flown
	struct FCadFlat : otg::Course
	{
		virtual double HeightAt(double, double) const override { return 0; }
		virtual otg::V3 NormalAt(double, double) const override { return otg::V3{ 0, 1, 0 }; }
		virtual otg::Surface SurfaceAt(double, double) const override { return otg::Surface::Fairway; }
	};
}

const otg::caddie::FClub* otg::caddie::FBag::Find(const FString& Code) const
{
	for (const FClub& C : Clubs) if (C.Code == Code) return &C;
	return nullptr;
}

otg::Shot otg::caddie::Strike(const FClub& C, const FForm& F, double Power)
{
	otg::Shot S;
	S.speedMph = C.Mph * F.Speed * Power;
	S.vla = C.Vla;
	S.hla = C.Hla + F.Hla;
	S.backSpin = C.BackSpin;
	S.sideSpin = C.SideSpin + F.SideSpin;
	return S;
}

void otg::caddie::Stock(const otg::Shot& S, double& CarryM, double& TotalM)
{
	static const FCadFlat Flat;
	const otg::ShotResult R = otg::SimulateShot(Flat, otg::V3{ 0, 0, 0 }, S, otg::ShotOptions());
	CarryM = R.carry;
	TotalM = R.total;
}

otg::caddie::FBag otg::caddie::BuildBag(const FString& Key, const FOTGHistoryRound* Live, const FString& LivePath)
{
	TMap<FString, TArray<FCadShot>> By;
	if (Live) CadGather(*Live, Key, By);
	for (const otg::history::FSaved& S : otg::history::List())
		if (S.Rec && (LivePath.IsEmpty() || !FPaths::IsSamePath(S.Path, LivePath))) CadGather(*S.Rec, Key, By);

	FBag Bag;
	for (const TPair<FString, TArray<FCadShot>>& P : By) for (const FCadShot& S : P.Value) if (!S.bTest) Bag.bRealOnly = true;

	// each club's full swings (those near its fastest: the rest are part swings and mishits), and the
	// middle of them
	struct FMid { int32 N = 0; double Mph = 0, Vla = 0, Hla = 0, Back = 0, Side = 0; };
	TMap<FString, FMid> Mid;
	double RatioSum = 0;
	int32 RatioN = 0;
	for (const TPair<FString, TArray<FCadShot>>& P : By)
	{
		double GMph, GVla, GSpin;
		if (!otg::history::ClubStrike(P.Key, GMph, GVla, GSpin)) continue;
		TArray<double> Speeds;
		for (const FCadShot& S : P.Value) if (!Bag.bRealOnly || !S.bTest) Speeds.Add(S.Mph);
		if (!Speeds.Num()) continue;
		const double Top = CadQuantile(Speeds, 0.8);
		TArray<double> V[5];
		for (const FCadShot& S : P.Value)
		{
			if ((Bag.bRealOnly && S.bTest) || S.Mph < Top * 0.88 || S.Mph > Top * 1.12 || V[0].Num() >= CadKeep) continue;
			V[0].Add(S.Mph); V[1].Add(S.Vla); V[2].Add(S.Hla); V[3].Add(S.Back); V[4].Add(S.Side);
		}
		if (!V[0].Num()) continue;
		FMid M;
		M.N = V[0].Num();
		M.Mph = CadMedian(V[0]); M.Vla = CadMedian(V[1]); M.Hla = CadMedian(V[2]); M.Back = CadMedian(V[3]); M.Side = CadMedian(V[4]);
		Mid.Add(P.Key, M);
		RatioSum += M.N * M.Mph / GMph;
		RatioN += M.N;
		Bag.Shots += M.N;
	}
	// (how hard the player hits it against the typical strike, across their clubs: what a club they've
	// hardly hit leans on)
	Bag.Strength = FMath::Clamp((RatioSum + CadLean) / (RatioN + CadLean), 0.5, 1.3);

	for (const FString& Code : otg::history::ClubCodes())
	{
		double GMph, GVla, GSpin;
		if (!otg::history::ClubStrike(Code, GMph, GVla, GSpin)) continue;
		FClub C;
		C.Code = Code;
		C.Mph = GMph * Bag.Strength; C.Vla = GVla; C.BackSpin = GSpin;
		if (const FMid* M = Mid.Find(Code))
		{
			const double W = M->N / (M->N + CadLean);
			C.Shots = M->N;
			C.Mph = FMath::Lerp(C.Mph, M->Mph, W);
			C.Vla = FMath::Lerp(C.Vla, M->Vla, W);
			C.BackSpin = FMath::Lerp(C.BackSpin, M->Back, W);
			C.Hla = M->Hla * W;
			C.SideSpin = M->Side * W;
		}
		Stock(Strike(C, FForm()), C.CarryM, C.TotalM);
		Bag.Clubs.Add(C);
	}
	return Bag;
}

otg::caddie::FForm otg::caddie::FormOf(const FOTGHistoryRound& Live, const FString& Key, const FBag& Bag)
{
	FForm F;
	const int32 P = Live.PlayerOf(Key);
	if (P == INDEX_NONE) return F;
	double Speed = 0, Hla = 0, Side = 0;
	for (int32 i = Live.Shots.Num() - 1; i >= 0 && F.Shots < CadFormShots; i--)
	{
		const FOTGHistoryShot& S = Live.Shots[i];
		if (S.Player != P || !CadUsable(S) || (Bag.bRealOnly && S.Source == TEXT("test"))) continue;
		const FClub* C = Bag.Find(S.Club);
		if (!C || C->Mph <= 0) continue;
		// (a full swing, struck well enough to say something: a part swing or a mishit says nothing of today's pace)
		const double R = S.BallMph / C->Mph;
		if (R < 0.85 || R > 1.15) continue;
		Speed += R; Hla += S.Hla - C->Hla; Side += S.SideSpin - C->SideSpin;
		F.Shots++;
	}
	const double D = F.Shots + CadLean;
	F.Speed = FMath::Clamp((Speed + CadLean) / D, 0.92, 1.08);
	F.Hla = FMath::Clamp(Hla / D, -4.0, 4.0);
	F.SideSpin = FMath::Clamp(Side / D, -800.0, 800.0);
	return F;
}
