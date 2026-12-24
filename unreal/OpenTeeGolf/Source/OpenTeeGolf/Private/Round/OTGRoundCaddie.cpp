// The round's caddie (FOTGRoundCaddie, OTGRoundParts.h): the club for the shot in front of the player,
// from their own distances (otg::caddie, OTGCaddie.h), flown by the physics from where the ball lies.

#include "Round/OTGRound.h"
#include "Round/OTGCaddie.h"
#include "Minimap/SOTGMinimap.h"
#include "App/OTGPrefs.h"
#include "UI/OTGUnits.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

namespace
{
	FString CadKeyOf(const FOTGGamePlayer& P) { return P.Id.IsEmpty() ? TEXT("name:") + P.Name : P.Id; }   // (FOTGHistoryPlayer::Key)
	// (metres as a whole number of the units shown: yards or metres)
	int32 CadUnits(double M) { return FMath::RoundToInt(otg::units::DistanceValue(M)); }

	// The same footprint drives club selection and the on-course map. Check two
	// rings and the centre so a narrow hazard inside the perimeter also counts.
	double CadExposure(const otg::Course& Course, const otg::ShotResult& Flight, double Heading,
		const otg::caddie::FPattern& P, TArray<FVector2D>* Draw = nullptr)
	{
		if (!P.Ready() || !Flight.hasCarryPoint) return 0;
		const FVector2D Centre(Flight.carryPoint.x, Flight.carryPoint.z);
		const FVector2D Forward(FMath::Sin(Heading), FMath::Cos(Heading)), Right(Forward.Y, -Forward.X);
		double Risk = 0;
		auto Cost = [&](FVector2D Q) {
			const auto S = Course.SurfaceAt(Q.X, Q.Y);
			if (S == otg::Surface::Water || S == otg::Surface::Oob || S == otg::Surface::None) return 28.;
			return S == otg::Surface::Sand ? 9. : 0.;
		};
		Risk += Cost(Centre);
		for (int32 I = 0; I < 32; ++I)
		{
			const double T = I * UE_DOUBLE_PI / 16.;
			const FVector2D D = Forward * (P.Depth * FMath::Cos(T)) + Right * (P.Width * FMath::Sin(T));
			if (Draw) Draw->Add(Centre + D);
			if (I % 2 == 0) Risk += Cost(Centre + D) + Cost(Centre + D * .55);
		}
		if (Draw) Draw->Add((*Draw)[0]);
		return Risk / 33.;
	}

	// A club flown from the ball: how far along the line to the target it finishes, and where
	struct FCadTry
	{
		const otg::caddie::FClub* Club = nullptr;
		otg::ShotResult Res;
		double Along = 0;
		double Risk = 0;                    // (metres counted against a long club from a bad lie: it's the harder strike)
		bool bBad = false, bSand = false;   // (in the water or out of bounds; in a bunker)
		FString Bad;                        // ("reaches the water")
	};
}

bool FOTGRoundCaddie::Wanted() const
{
	const AOTGRound* R = Round;
	return R && R->Data && R->Turns.Game && otg::prefs::Caddie() && !R->bRange && !R->bMini && !R->Replay.bWatch
		&& R->Data->Holes.IsValidIndex(R->HoleIndex) && R->Turns.Game->Sides.IsValidIndex(R->Turns.SideIdx)
		&& R->Online.IsLocalSide(R->Turns.SideIdx) && !R->OnGreen();
}

const FOTGCaddieAdvice& FOTGRoundCaddie::Advise()
{
	auto Off = [this]() -> const FOTGCaddieAdvice& { Advice = FOTGCaddieAdvice(); Stamp.Reset(); return Advice; };
	if (!Wanted()) return Off();
	AOTGRound* R = Round;
	const FOTGGame& G = *R->Turns.Game;
	const int32 Pi = G.Hitter(G.Sides[R->Turns.SideIdx]);
	if (!G.Players.IsValidIndex(Pi)) return Off();
	const FString Key = CadKeyOf(G.Players[Pi]);
	// (everything the advice depends on: worked out again only when any of it changes)
	double Mps, FromDeg;
	R->HoleWind(Mps, FromDeg);
	const FOTGWeather& W = R->Weather;
	const FString Now = FString::Printf(TEXT("%s|%d|%d|%d|%d|%.2f|%.2f|%.2f|%.1f|%.0f|%.1f|%.2f|%.1f|%.3f|%d|%d|%d|%d"), *Key, R->HoleIndex, R->Turns.SideIdx, R->Strokes, int32(R->Lie),
		R->Ball.x, R->Ball.y, R->Ball.z, Mps, FromDeg, W.TempC, W.PlayWet(), W.RainMm, R->BoostFactor(), R->History.bOn ? R->History.Rec.Shots.Num() : -1, otg::units::Metric() ? 1 : 0,
		otg::prefs::SlopedLies() || R->Online.bOn ? 1 : 0, R->HitterLeftHanded() ? 1 : 0);
	if (Now != Stamp)
	{
		Stamp = Now;
		Work(Key);
	}
	return Advice;
}

void FOTGRoundCaddie::Work(const FString& Key)
{
	AOTGRound* R = Round;
	const double T0 = FPlatformTime::Seconds();
	Advice = FOTGCaddieAdvice();

	// the player's bag and today's form: again after every shot kept
	const bool bLive = R->History.bOn;
	const FString BagNow = FString::Printf(TEXT("%s|%d"), *Key, bLive ? R->History.Rec.Shots.Num() : -1);
	if (BagNow != BagStamp)
	{
		BagStamp = BagNow;
		Bag = otg::caddie::BuildBag(Key, bLive ? &R->History.Rec : nullptr, bLive ? R->History.Path : FString());
		Form = bLive ? otg::caddie::FormOf(R->History.Rec, Key, Bag) : otg::caddie::FForm();
	}
	if (!Bag.Clubs.Num()) return;

	const FOTGHole& H = R->Hole();
	const otg::V3 Pn = R->Pin();
	const double PinM = R->DistToPin();
	if (PinM < 0.5) return;

	const double Boost = R->BoostFactor();
	int32 Sims = 0;
	auto Fly = [&](const otg::caddie::FClub& C, double Power, double Heading, bool bWind, bool bLie, bool bStance)
	{
		++Sims;
		return Predict(C, Power, Heading, bWind, bLie, bStance);
	};
	auto Try = [&](const otg::caddie::FClub& C, double Power, double Heading)
	{
		FCadTry T;
		T.Club = &C;
		T.Res = Fly(C, Power, Heading, true, true, true);
		T.Risk = 60.0 * (otg::LieEffectFor(R->Lie).speed - otg::LieEffectFor(R->Lie, LieVla(ClubIndex(C.Code))).speed);
		T.Along = FMath::Sqrt(FMath::Max(0.0, FMath::Square(T.Res.total) - FMath::Square(T.Res.offline)));
		// (off a sloped lie it can start well off the line: the trouble's looked for where it finishes aimed
		// to allow for that, as the caddie says to, not where it would go aimed straight)
		otg::ShotResult End = T.Res;
		const otg::StanceSlope Sl = R->StanceAlong(Heading);
		double Aim = Heading;
		if ((Sl.uphillDeg != 0 || Sl.aboveDeg != 0 || C.Overall.Ready()) && T.Along > 1 && FMath::Abs(CadUnits(T.Res.offline)) >= 2)
		{
			Aim -= FMath::Atan2(T.Res.offline,T.Along);
			End = Fly(C, Power, Aim, true, true, true);
		}
		const otg::Surface At = R->Course.SurfaceAt(End.rest.x, End.rest.z);
		if (End.result == "water" || At == otg::Surface::Water) { T.bBad = true; T.Bad = TEXT("reaches the water"); }
		else if (End.result == "oob" || At == otg::Surface::Oob || At == otg::Surface::None) { T.bBad = true; T.Bad = TEXT("runs out of bounds"); }
		T.bSand = At == otg::Surface::Sand;
		if (Power == 1.) T.Risk += CadExposure(R->Course, End, Aim, C.Pattern(uint8(R->Lie)));
		return T;
	};

	// every club's full swing at the pin (the driver only off a tee)
	const double ToPin = HeadingTo(R->Ball, Pn.x, Pn.z);
	TArray<FCadTry> Tries;
	for (const otg::caddie::FClub& C : Bag.Clubs) if ((C.Code != TEXT("DR") && C.Code != TEXT("MD")) || R->Lie == otg::Surface::Tee) Tries.Add(Try(C, 1.0, ToPin));
	if (!Tries.Num()) return;
	double Far = 0;
	const FCadTry* Shortest = &Tries[0];
	for (const FCadTry& T : Tries)
	{
		if (!T.bBad) Far = FMath::Max(Far, T.Along);
		if (T.Along < Shortest->Along) Shortest = &T;
	}

	Advice.TargetM = PinM;
	const FCadTry* Pick = nullptr;
	FCadTry Part;
	if (PinM > Far + 3)
	{
		// out of reach: the longest club that stays in play - a par 4 or 5's tee shot down the fairway
		// (the hole's first aim point, where the aim starts: ResetAim)
		Advice.Kind = FOTGCaddieAdvice::EKind::Long;
		// (a practice drop is aimed at the pin: that aim point may be behind it)
		if (R->Strokes == 0 && !R->PracticeSpot && H.Par >= 4 && H.Aims.Num())
		{
			const double ToAim = HeadingTo(R->Ball, H.Aims[0].X, H.Aims[0].Z);
			if (FMath::Abs(FMath::FindDeltaAngleRadians(ToPin, ToAim)) > 0.01)
				for (FCadTry& T : Tries) T = Try(*T.Club, 1.0, ToAim);
		}
		const FCadTry* Longest = nullptr;
		for (const FCadTry& T : Tries)
		{
			if (!Longest || T.Along > Longest->Along) Longest = &T;
			if (!T.bBad && (!Pick || T.Along - T.Risk > Pick->Along - Pick->Risk)) Pick = &T;
		}
		if (!Pick) Pick = Longest;
		else if (Longest != Pick && Longest->bBad) Advice.Skipped = FString::Printf(TEXT("the %s %s"), *otg::history::ClubName(Longest->Club->Code).ToLower(), *Longest->Bad);
	}
	else if (PinM < Shortest->Along - 3)
	{
		// closer than the shortest club's full swing: a part swing with it, sized to finish at the pin
		Advice.Kind = FOTGCaddieAdvice::EKind::Pitch;
		const otg::caddie::FClub& C = *Shortest->Club;
		Part = *Shortest;
		double Lo = 0.08, Hi = 1.0;
		for (int32 k = 0; k < 8; k++)
		{
			const double Mid = (Lo + Hi) / 2;
			const FCadTry T = Try(C, Mid, ToPin);
			(T.Along < PinM ? Lo : Hi) = Mid;
			if (FMath::Abs(T.Along - PinM) < FMath::Abs(Part.Along - PinM)) { Part = T; Advice.Power = Mid; }
		}
		Pick = &Part;
	}
	else
	{
		// the club that finishes nearest the pin: not in the water or out of bounds, a bunker counted against it,
		// and a long club from a bad lie
		auto Err = [&](const FCadTry& T) { return FMath::Abs(T.Along - PinM) + (T.bBad ? 1000.0 : 0.0) + (T.bSand ? 8.0 : 0.0) + T.Risk; };
		const FCadTry* Second = nullptr;
		for (const FCadTry& T : Tries)
		{
			if (!Pick || Err(T) < Err(*Pick)) { Second = Pick; Pick = &T; }
			else if (!Second || Err(T) < Err(*Second)) Second = &T;
		}
		if (Second && !Second->bBad && Err(*Second) - Err(*Pick) < 4.0) Advice.Other = Second->Club->Code;
		// what the shot plays: the stock distance it's worth - the club's stock carry against its carry
		// from here - and how much of that is the wind, the lie, the slope it sits on, and the climb and the air
		const otg::caddie::FClub& C = *Pick->Club;
		const double Here = Pick->Res.carry, Still = Fly(C, 1.0, ToPin, false, true, true).carry,
			Level = Fly(C, 1.0, ToPin, false, true, false).carry, Clean = Fly(C, 1.0, ToPin, false, false, false).carry;
		double StockM = 0, StockTotal = 0;
		{
			otg::Shot S = otg::caddie::Strike(C, Form);
			S.speedMph *= Boost;
			otg::caddie::Stock(S, StockM, StockTotal);
		}
		if (Here > 1 && Still > 1 && Level > 1 && Clean > 1 && StockM > 1)
		{
			Advice.PlaysM = PinM * StockM / Here;
			Advice.WindM = PinM * (StockM / Here - StockM / Still);
			Advice.StanceM = PinM * (StockM / Still - StockM / Level);
			Advice.LieM = PinM * (StockM / Level - StockM / Clean);
			Advice.GroundM = PinM * (StockM / Clean - 1);
		}
	}

	Advice.bOn = true;
	for (const FCadTry& T : Tries) Advice.Tries.Add({ T.Club->Code, T.Res.carry, T.Res.total, T.Along, T.Res.offline, T.Bad, T.bSand });
	Advice.Club = Pick->Club->Code;
	Advice.CarryM = Pick->Res.carry;
	Advice.TotalM = Pick->Res.total;
	// (where to aim: as far the other way as it's expected to finish off the line - the wind, and the player's
	// own shape. Under 2 in the units shown, straight at it)
	if (FMath::Abs(CadUnits(Pick->Res.offline)) >= 2) Advice.AimM = -Pick->Res.offline;
	{
		const otg::StanceSlope Sl = R->StanceAlong(ToPin);
		const otg::Shot S = otg::caddie::Strike(*Pick->Club, Form, Advice.Power);
		Advice.Stance = StanceLine(Sl, otg::StanceEffectFor(Sl, S.vla, S.backSpin, R->HitterLeftHanded()));
	}
	Write();
	UE_LOG(LogOTGRound, Display, TEXT("%s%s%s (%s to the pin, expected carry %s, total %s; %d flights, %.0f ms)"), *Advice.Line1, Advice.Line2.IsEmpty() ? TEXT("") : TEXT("  |  "), *Advice.Line2,
		*R->Len(PinM), *R->Len(Advice.CarryM), *R->Len(Advice.TotalM), Sims, (FPlatformTime::Seconds() - T0) * 1000);
}

void FOTGRoundCaddie::Write()
{
	AOTGRound* R = Round;
	FOTGCaddieAdvice& A = Advice;
	const FString Name = otg::history::ClubName(A.Club);
	TArray<FString> Why;
	// (a part of what the shot plays, in the units shown: left out under 3)
	auto Add = [&](const FString& What, double M) { if (const int32 N = CadUnits(M); FMath::Abs(N) >= 3) Why.Add(FString::Printf(TEXT("%s %+d"), *What, N)); };
	switch (A.Kind)
	{
	case FOTGCaddieAdvice::EKind::Approach:
	{
		A.Line1 = FString::Printf(TEXT("%s  ·  plays like %s"), *Name, *R->Len(A.PlaysM > 0 ? A.PlaysM : A.TargetM));
		if (!A.Other.IsEmpty()) A.Line1 += FString::Printf(TEXT("  (or %s)"), *otg::history::ClubName(A.Other));
		Add(TEXT("wind"), A.WindM);
		Add(SurfaceDisplay(R->Lie).ToLower(), A.LieM);
		Add(TEXT("sloped lie"), A.StanceM);
		const double Up = R->Pin().y - R->Ball.y;
		Add(A.GroundM > 0 && Up > 1 ? TEXT("uphill") : A.GroundM < 0 && Up < -1 ? TEXT("downhill") : TEXT("air"), A.GroundM);
		break;
	}
	case FOTGCaddieAdvice::EKind::Long:
		A.Line1 = FString::Printf(TEXT("%s  ·  goes about %s"), *Name, *R->Len(A.TotalM));
		if (!A.Skipped.IsEmpty()) Why.Add(A.Skipped);
		break;
	case FOTGCaddieAdvice::EKind::Pitch:
		A.Line1 = FString::Printf(TEXT("%s  ·  land it at %s"), *Name, *R->Len(A.CarryM));
		Why.Add(TEXT("a part swing"));
		break;
	}
	// (where to aim, always said: at the pin - or, off the tee, down the line - or so far left or right of it)
	{
		const TCHAR* At = A.Kind == FOTGCaddieAdvice::EKind::Long ? TEXT("your line") : TEXT("the pin");
		Why.Add(A.AimM == 0 ? (A.Kind == FOTGCaddieAdvice::EKind::Long ? FString(TEXT("aim straight down your line")) : FString(TEXT("aim right at the pin")))
			: FString::Printf(TEXT("aim %s %s of %s"), *R->Len(FMath::Abs(A.AimM)), A.AimM > 0 ? TEXT("right") : TEXT("left"), At));
	}
	if (Form.Shots >= 3 && FMath::Abs(Form.Speed - 1) >= 0.015) Why.Add(Form.Speed < 1 ? TEXT("a little short today") : TEXT("a little long today"));
	if (const auto* C = Bag.Find(A.Club); C && A.Power == 1.)
	{
		const auto& P = C->Pattern(uint8(R->Lie));
		if (P.Ready())
		{
			if (P.Short * 4 >= P.N) Why.Add(FString::Printf(TEXT("%d/%d short of %s"), P.Short, P.N, *R->Len(.95 * P.Carry)));
			else if (FMath::Abs(P.Bias) > 2.) Why.Add(FString::Printf(TEXT("usual miss %s %s"), *R->Len(FMath::Abs(P.Bias)), P.Bias > 0 ? TEXT("right") : TEXT("left")));
			else Why.Add(FString::Printf(TEXT("%d swings, %s spread"), P.N, *R->Len(2 * P.Width)));
		}
	}
	if (Bag.Shots < 10) Why.Add(TEXT("typical distances for now"));
	A.Line2 = FString::Join(Why, TEXT("  ·  "));
}

void FOTGRoundCaddie::Report()
{
	Stamp.Reset();
	BagStamp.Reset();
	const FOTGCaddieAdvice& A = Advise();
	if (!A.bOn && !Bag.Clubs.Num())
	{
		UE_LOG(LogOTGRound, Display, TEXT("Caddie: nothing to say here (on the green, the range or the putt-putt, another player's turn, or turned off in Settings)"));
		return;
	}
	UE_LOG(LogOTGRound, Display, TEXT("Caddie bag: %d full swings%s, ball speed x%.2f of the typical strike's; today (%d swings): speed x%.3f, start %+.1f deg, side spin %+.0f rpm"),
		Bag.Shots, Bag.bRealOnly ? TEXT("") : TEXT(" (test shots counted: no real ones)"), Bag.Strength, Form.Shots, Form.Speed, Form.Hla, Form.SideSpin);
	for (const otg::caddie::FClub& C : Bag.Clubs)
		UE_LOG(LogOTGRound, Display, TEXT("Caddie bag  %-15s n=%2d  %5.1f mph  %4.1f up  %+4.1f start  %5.0f back  %+5.0f side  carry %s  total %s"), *otg::history::ClubName(C.Code), C.Shots,
			C.Mph, C.Vla, C.Hla, C.BackSpin, C.SideSpin, *Round->Len(C.CarryM), *Round->Len(C.TotalM));
	if (!A.bOn) { UE_LOG(LogOTGRound, Display, TEXT("Caddie: no club for this shot")); return; }
	UE_LOG(LogOTGRound, Display, TEXT("%s  |  %s"), *A.Line1, *A.Line2);
	UE_LOG(LogOTGRound, Display, TEXT("Caddie detail: pin %.1f m, plays %.1f m (wind %+.1f, lie %+.1f, sloped lie %+.1f, climb and air %+.1f), expected carry %.1f m, total %.1f m, aim %+.1f m, power %.2f"),
		A.TargetM, A.PlaysM, A.WindM, A.LieM, A.StanceM, A.GroundM, A.CarryM, A.TotalM, A.AimM, A.Power);
}

otg::ShotResult FOTGRoundCaddie::Predict(const otg::caddie::FClub& C, double Power, double Heading, bool bWind, bool bLie, bool bStance) const
{
	AOTGRound* R = Round;
	// the shot's conditions, as OnShot has them - the hole's wind without a gust, and no trees
	otg::ShotOptions O;
	O.altitudeM = R->Data->AltitudeM;
	R->HoleWind(O.windMps, O.windFromDeg);
	O.tempC = R->Weather.TempC;
	O.humidity = R->Weather.Humidity;
	O.pressureHpa = R->Weather.PressureHpa;
	O.wet = R->Weather.PlayWet();
	O.rainMm = R->Weather.RainMm;
	O.stimp = R->Stimp();
	const double Boost = R->BoostFactor();
	otg::Shot S = otg::caddie::Strike(C, Form, Power);
	// (what the lie takes from this club: more from a long one, as OnShot plays it)
	const otg::LieEffect Fx = otg::LieEffectFor(R->Lie, LieVla(ClubIndex(C.Code)));
	S.speedMph *= Boost * (bLie ? Fx.speed : 1.0);
	// (and what the slope the ball sits on does, aimed that way: Sloped lies)
	if (bStance)
	{
		const otg::StanceEffect St = otg::StanceEffectFor(R->StanceAlong(Heading), S.vla, S.backSpin, R->HitterLeftHanded());
		S.vla += St.vlaDeg;
		S.hla += St.hlaDeg;
		S.sideSpin += St.sideSpinRpm;
		S.backSpin *= St.spin;
	}
	if (bLie) { S.backSpin *= Fx.spin; S.sideSpin *= Fx.spin; }
	otg::ShotOptions Q = O;
	Q.heading = Heading;
	if (!bWind) Q.windMps = 0;
	return otg::SimulateShot(R->Course, R->Ball, S, Q);
}

void FOTGRoundCaddie::Landing(FOTGMapState& Map)
{
	if (!Wanted() || !Advise().bOn) return;
	const auto* C = Bag.Find(Round->Club);
	if (!C) return;
	const auto& P = C->Pattern(uint8(Round->Lie));
	if (!P.Ready()) return;
	const double Power = C->Code == Advice.Club ? Advice.Power : 1.;
	if (Power < .99) return; // no full-swing envelope on a short pitch
	const FString Key = Stamp + TEXT("|") + C->Code + FString::Printf(TEXT("|%.4f"), Round->Heading);
	if (LandingStamp != Key)
	{
		LandingStamp = Key;
		Outline.Reset();
		const auto F = Predict(*C, 1., Round->Heading, true, true, true);
		bExposed = CadExposure(Round->Course, F, Round->Heading, P, &Outline) > 0;
	}
	Map.Landing = Outline;
	Map.bExposed = bExposed;
}
