// See OTGCaddie.h.

#include "Round/OTGCaddie.h"
#include "Round/OTGClubs.h"
#include "Misc/Paths.h"

namespace
{
	constexpr int32 CadLook = 80;     // (a club's latest shots looked at)
	constexpr int32 CadKeep = 30;     // (... and the full swings among them its numbers come from)
	constexpr int32 CadFormShots = 8; // (today's form: the round's latest full swings)
	constexpr double CadLean = 3;     // (as many shots' worth of "the typical strike" / "as usual" mixed in)

	struct FCadShot { double Mph = 0, Vla = 0, Hla = 0, Back = 0, Side = 0; bool bTest = false; const FOTGHistoryShot* Record = nullptr; };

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
			if (A.Num() < CadLook) A.Add(FCadShot{ S.BallMph, S.Vla, S.Hla, S.BackSpin, S.SideSpin, S.Source == TEXT("test"), &S });
		}
	}

	// Estimate landing offsets from the recorded trajectory before roll or relief.
	// Median absolute deviations keep one bad read from dominating the ellipse.
	otg::caddie::FPattern CadPattern(const TArray<const FOTGHistoryShot*>& Samples)
	{
		otg::caddie::FPattern P;
		TArray<double> Along, Across;
		for (const auto* S : Samples)
		{
			if (S->Carry < 5 || S->CarryT <= 0 || S->Times.Num() != S->Points.Num()) continue;
			for (int32 I = 1; I < S->Times.Num(); ++I)
			{
				if (S->Times[I] + .002 < S->CarryT) continue;
				const float K = FMath::Clamp((S->CarryT - S->Times[I-1]) / FMath::Max(.001f, S->Times[I] - S->Times[I-1]), 0.f, 1.f);
				const auto D = FMath::Lerp(S->Points[I-1], S->Points[I], K) - S->Start;
				Across.Add(D.X * FMath::Cos(S->Heading) - D.Z * FMath::Sin(S->Heading));
				Along.Add(S->Carry);
				break;
			}
		}
		P.N = Along.Num();
		P.Carry = CadMedian(Along);
		P.Bias = CadMedian(Across);
		for (double& A : Along)
		{
			if (A < P.Carry * .95) ++P.Short;
			A = FMath::Abs(A - P.Carry);
		}
		for (double& A : Across) A = FMath::Abs(A - P.Bias);
		P.Width = FMath::Max(1.5, 2.2 * CadMedian(Across));
		P.Depth = FMath::Max(2.0, 2.2 * CadMedian(Along));
		return P;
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

otg::caddie::FBag otg::caddie::BuildBag(const FString& Key, const FOTGHistoryRound* Live, const FString& LivePath, const TArray<FString>& Carry)
{
	TMap<FString, TArray<FCadShot>> By;
	if (Live) CadGather(*Live, Key, By);
	const auto Saved = otg::history::List();
	for (const otg::history::FSaved& S : Saved)
		if (S.Rec && (LivePath.IsEmpty() || !FPaths::IsSamePath(S.Path, LivePath))) CadGather(*S.Rec, Key, By);

	FBag Bag;
	for (const TPair<FString, TArray<FCadShot>>& P : By) for (const FCadShot& S : P.Value) if (!S.bTest) Bag.bRealOnly = true;

	// each club's full swings (those near its fastest: the rest are part swings and mishits), and the
	// middle of them
	struct FMid { TArray<const FOTGHistoryShot*> Samples; int32 N = 0; double Mph = 0, Vla = 0, Hla = 0, Back = 0, Side = 0; };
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
		FMid M;
		TArray<double> V[5];
		for (const FCadShot& S : P.Value)
		{
			if ((Bag.bRealOnly && S.bTest) || S.Mph < Top * 0.88 || S.Mph > Top * 1.12 || V[0].Num() >= CadKeep) continue;
			if (!S.bTest && !S.Record->Source.IsEmpty()) M.Samples.Add(S.Record);
			V[0].Add(S.Mph); V[1].Add(S.Vla); V[2].Add(S.Hla); V[3].Add(S.Back); V[4].Add(S.Side);
		}
		if (!V[0].Num()) continue;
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

	// the clubs in the bag's order, with the typical strike's ball speed, and what the player's own
	// swings with each say: its speed against the typical strike's, and its shape - each pulled toward
	// "as usual" (the bag's strength, a straight ball) while there are few
	struct FSlot { FString Code; double GMph = 0, GVla = 0, GSpin = 0; const FMid* M = nullptr; double Ratio = 1, Hla = 0, Side = 0; };
	TArray<FSlot> Slots;
	for (const FString& Code : Carry.Num() ? Carry : otg::clubs::Bag(Key))
	{
		FSlot S;
		S.Code = Code;
		if (!otg::history::ClubStrike(Code, S.GMph, S.GVla, S.GSpin)) continue;
		S.M = Mid.Find(Code);
		if (S.M)
		{
			const double W = S.M->N / (S.M->N + CadLean);
			S.Ratio = FMath::Lerp(Bag.Strength, S.M->Mph / S.GMph, W);
			S.Hla = S.M->Hla * W;
			S.Side = S.M->Side * W;
		}
		Slots.Add(S);
	}
	for (int32 i = 0; i < Slots.Num(); i++)
	{
		// what the club leans on while its own swings are few: the clubs either side of it the player
		// has hit - how hard, and the shape - between the nearest longer and shorter ones, not the whole
		// bag's average and a dead straight ball (a 3 wood never hit flew straight and as far as the
		// irons said, while the driver carried the player's real miss: the driver lost every tee shot)
		int32 Up = INDEX_NONE, Down = INDEX_NONE;
		for (int32 j = i - 1; j >= 0 && Up == INDEX_NONE; j--) if (Slots[j].M) Up = j;
		for (int32 j = i + 1; j < Slots.Num() && Down == INDEX_NONE; j++) if (Slots[j].M) Down = j;
		double Ratio = Bag.Strength, Hla = 0, Side = 0;
		if (Up != INDEX_NONE && Down != INDEX_NONE)
		{
			const double T = double(i - Up) / (Down - Up);
			Ratio = FMath::Lerp(Slots[Up].Ratio, Slots[Down].Ratio, T);
			Hla = FMath::Lerp(Slots[Up].Hla, Slots[Down].Hla, T);
			Side = FMath::Lerp(Slots[Up].Side, Slots[Down].Side, T);
		}
		else if (const int32 Near = Up != INDEX_NONE ? Up : Down; Near != INDEX_NONE)
		{
			Ratio = Slots[Near].Ratio; Hla = Slots[Near].Hla; Side = Slots[Near].Side;
		}
		const FSlot& S = Slots[i];
		FClub C;
		C.Code = S.Code;
		C.Mph = S.GMph * Ratio; C.Vla = S.GVla; C.BackSpin = S.GSpin; C.Hla = Hla; C.SideSpin = Side;
		if (S.M)
		{
			const double W = S.M->N / (S.M->N + CadLean);
			C.Shots = S.M->N;
			C.Overall = CadPattern(S.M->Samples);
			TMap<uint8, TArray<const FOTGHistoryShot*>> ByLie;
			for (const auto* Shot : S.M->Samples) ByLie.FindOrAdd(Shot->Lie).Add(Shot);
			for (const auto& Pair : ByLie)
				if (Pair.Value.Num() >= 5) C.Lies.Add(Pair.Key, CadPattern(Pair.Value));
			C.Mph = FMath::Lerp(C.Mph, S.M->Mph, W);
			C.Vla = FMath::Lerp(C.Vla, S.M->Vla, W);
			C.BackSpin = FMath::Lerp(C.BackSpin, S.M->Back, W);
			C.Hla = FMath::Lerp(C.Hla, S.M->Hla, W);
			C.SideSpin = FMath::Lerp(C.SideSpin, S.M->Side, W);
		}
		Stock(Strike(C, FForm()), C.CarryM, C.TotalM);
		Bag.Clubs.Add(C);
	}

	// (a longer club carries farther: where one the player has hardly hit doesn't, against the club next
	// to it they've hit more, it's given that club's ball speed scaled by the typical strikes' - the
	// usual gap. Clubs both hit plenty of times are left as the player hits them)
	constexpr int32 CadFew = 10;
	for (int32 Pass = 0; Pass < 3; Pass++)
	{
		bool bMoved = false;
		for (int32 i = 1; i < Bag.Clubs.Num(); i++)
		{
			FClub& Long = Bag.Clubs[i - 1];
			FClub& Short = Bag.Clubs[i];
			if (Short.CarryM < Long.CarryM - 1) continue;
			const bool bShort = Short.Shots <= Long.Shots;
			FClub& Fix = bShort ? Short : Long;
			const FClub& Ref = bShort ? Long : Short;
			if (Fix.Shots >= CadFew) continue;
			Fix.Mph = Ref.Mph * Slots[bShort ? i : i - 1].GMph / Slots[bShort ? i - 1 : i].GMph;
			Stock(Strike(Fix, FForm()), Fix.CarryM, Fix.TotalM);
			bMoved = true;
		}
		if (!bMoved) break;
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

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGClubSpreadTest, "OpenTeeGolf.Round.ClubSpread",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGClubSpreadTest::RunTest(const FString&)
{
	FOTGHistoryRound R;
	const FString Key = TEXT("test-otg-club-spread");
	R.Players.AddDefaulted_GetRef().Id = Key;
	for (int32 I = 0; I < 7; ++I)
	{
		auto& S = R.Shots.AddDefaulted_GetRef();
		S.Source = I == 6 ? TEXT("test") : TEXT("mevo");
		S.Club = TEXT("I7"); S.Has = OTGShotData::Ball;
		S.Lie = uint8(I == 5 ? otg::Surface::Rough : otg::Surface::Fairway);
		S.BallMph = 110; S.Vla = 17; S.BackSpin = 5800;
		S.CarryT = 1; S.Carry = 140 + I;
		S.Times = {0,1,2};
		S.Points = {FVector3f::ZeroVector,FVector3f(1+I,0,S.Carry),FVector3f(-50,0,180)};
	}
	const auto Bag = otg::caddie::BuildBag(Key,&R);
	const auto* C = Bag.Find(TEXT("I7"));
	if (!TestNotNull(TEXT("7 iron"), C)) return false;
	TestEqual(TEXT("Test shot omitted"), C->Overall.N, 6);
	const auto& Fair = C->Pattern(uint8(otg::Surface::Fairway));
	TestEqual(TEXT("Same lie"), Fair.N, 5);
	TestEqual(TEXT("Positive right, before roll"), Fair.Bias, 3.);
	TestEqual(TEXT("Sparse rough falls back"), C->Pattern(uint8(otg::Surface::Rough)).N, 6);
	R.Shots.SetNum(4);
	const auto Sparse = otg::caddie::BuildBag(Key,&R);
	TestFalse(TEXT("Hide small samples"), Sparse.Find(TEXT("I7"))->Overall.Ready());
	return true;
}
#endif
