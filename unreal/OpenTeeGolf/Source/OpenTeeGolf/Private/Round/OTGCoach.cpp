// See OTGCoach.h.

#include "Round/OTGCoach.h"
#include "Round/OTGHistory.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

namespace
{
	using namespace otg::coach;

	// ---- the clubs as the coach sees them

	enum class EKind : uint8 { Driver, Wood, Hybrid, Iron, Wedge };
	EKind KindOf(const FString& C)
	{
		if (C == TEXT("DR")) return EKind::Driver;
		if (C == TEXT("MD") || C.StartsWith(TEXT("W"))) return EKind::Wood;
		if (C.StartsWith(TEXT("H"))) return EKind::Hybrid;
		if (C.StartsWith(TEXT("I"))) return EKind::Iron;
		return EKind::Wedge;
	}
	struct FClubCoach { const TCHAR* Code; double SpinLoft, FaceShare, SmashBest; };
	// (a typical spin loft - dynamic loft less attack angle - the face's share of the start line, and
	// the best smash factor the club gives)
	const FClubCoach ClubTable[] = {
		{ TEXT("DR"), 13, 0.85, 1.49 }, { TEXT("W3"), 16, 0.83, 1.47 }, { TEXT("W5"), 18, 0.82, 1.45 }, { TEXT("H4"), 20, 0.80, 1.42 },
		{ TEXT("I4"), 21, 0.77, 1.38 }, { TEXT("I5"), 23, 0.76, 1.37 }, { TEXT("I6"), 25, 0.75, 1.35 }, { TEXT("I7"), 27, 0.75, 1.33 },
		{ TEXT("I8"), 30, 0.74, 1.31 }, { TEXT("I9"), 33, 0.73, 1.29 }, { TEXT("PW"), 36, 0.72, 1.25 }, { TEXT("GW"), 39, 0.71, 1.22 },
		{ TEXT("SW"), 42, 0.70, 1.18 }, { TEXT("LW"), 45, 0.70, 1.15 },
		{ TEXT("MD"), 14.5, 0.84, 1.48 }, { TEXT("W4"), 17, 0.825, 1.46 }, { TEXT("W7"), 20, 0.81, 1.43 }, { TEXT("W9"), 22, 0.80, 1.41 },
		{ TEXT("H2"), 17.5, 0.81, 1.45 }, { TEXT("H3"), 19, 0.805, 1.43 }, { TEXT("H5"), 22, 0.79, 1.40 }, { TEXT("H6"), 24, 0.78, 1.38 }, { TEXT("H7"), 26, 0.77, 1.36 },
		{ TEXT("I2"), 18, 0.79, 1.42 }, { TEXT("I3"), 19.5, 0.78, 1.40 }, { TEXT("AW"), 37.5, 0.715, 1.235 },
	};
	const FClubCoach& CoachOf(const FString& Code)
	{
		for (const FClubCoach& C : ClubTable) if (Code == C.Code) return C;
		return ClubTable[7];   // (7 iron)
	}
	// (how much curve is fine: a gentle fade or draw is a shape, not a fault)
	double CurveLimit(EKind K) { return K == EKind::Driver || K == EKind::Wood ? 3.0 : K == EKind::Wedge ? 2.0 : 2.5; }
	double StartLimit(EKind K) { return K == EKind::Driver || K == EKind::Wood ? 2.5 : 2.0; }

	bool Has(double V) { return FMath::IsFinite(V); }
	double Mean(const TArray<double>& V) { double S = 0; for (double X : V) S += X; return V.Num() ? S / V.Num() : 0; }
	double Sd(const TArray<double>& V)
	{
		if (V.Num() < 2) return 0;
		const double M = Mean(V);
		double S = 0;
		for (double X : V) S += FMath::Square(X - M);
		return FMath::Sqrt(S / (V.Num() - 1));
	}
	double Rad(double D) { return FMath::DegreesToRadians(D); }
	double Deg(double R) { return FMath::RadiansToDegrees(R); }

	// "right" or "left" for a right-hander's + side, as the player sees it
	FString Dir(double RhSign, bool bLefty) { return (RhSign > 0) != bLefty ? TEXT("right") : TEXT("left"); }
	FString Num(double V, int32 Places = 1) { return Places ? FString::Printf(TEXT("%.1f"), V) : FString::Printf(TEXT("%.0f"), V); }
}

// ------------------------------------------------------------------ a shot read

FRead otg::coach::Read(const FSwing& S)
{
	FRead R;
	const double M = S.bLefty ? -1 : 1;
	const FClubCoach& C = CoachOf(S.Club);
	R.Start = M * S.Hla;
	R.Curve = M * S.Axis;
	R.SpinLoft = Has(S.Loft) && Has(S.Aoa) ? FMath::Clamp(S.Loft - S.Aoa, 5.0, 60.0) : C.SpinLoft;
	R.Aoa = S.Aoa;
	if (Has(S.Face) && Has(S.Path))
	{
		R.Face = M * S.Face;
		R.Path = M * S.Path;
		R.FaceToPath = R.Face - R.Path;
		R.bMeasured = true;
	}
	else
	{
		// (the D-plane: the axis tilts by the face to the path against the spin loft)
		R.FaceToPath = Deg(FMath::Atan(FMath::Tan(Rad(FMath::Clamp(R.Curve, -60.0, 60.0))) * FMath::Tan(Rad(R.SpinLoft))));
		if (Has(S.Path))
		{
			R.Path = M * S.Path;
			R.Face = R.Path + R.FaceToPath;
		}
		else
		{
			// (the start: the face's share, and the path's for the rest - start = face - (1 - share) * face to path)
			R.Face = R.Start + (1 - C.FaceShare) * R.FaceToPath;
			R.Path = R.Face - R.FaceToPath;
		}
	}
	R.SmashBest = C.SmashBest;
	if (Has(S.Smash) && S.Smash > 0.5) R.Smash = S.Smash;
	else if (Has(S.ClubMph) && S.ClubMph > 20) R.Smash = S.Mph / S.ClubMph;
	R.StartYd = S.CarryYd * FMath::Tan(Rad(R.Start));
	R.CurveYd = M * S.OfflineYd - R.StartYd;
	// the shape, in golf's words (the same for either hand: a left-hander's fade curves left)
	const double Lim = CurveLimit(KindOf(S.Club));
	const FString Start = FMath::Abs(R.Start) < 1.5 ? FString() : R.Start > 0 ? FString(TEXT("push")) : FString(TEXT("pull"));
	const FString Curve = FMath::Abs(R.FaceToPath) < 1.0 ? FString()
		: R.FaceToPath > 0 ? FString(R.FaceToPath > Lim * 1.6 ? TEXT("slice") : TEXT("fade")) : FString(R.FaceToPath < -Lim * 1.6 ? TEXT("hook") : TEXT("draw"));
	R.Shape = Start.IsEmpty() && Curve.IsEmpty() ? FString(TEXT("straight")) : Start.IsEmpty() ? Curve : Curve.IsEmpty() ? Start : Start + TEXT(" ") + Curve;
	return R;
}

FString otg::coach::MetricName(EMetric M)
{
	switch (M)
	{
	case EMetric::Start: return TEXT("Start line");
	case EMetric::Curve: return TEXT("Spin axis");
	case EMetric::FaceToPath: return TEXT("Face to path");
	case EMetric::Face: return TEXT("Face to target");
	case EMetric::Path: return TEXT("Club path");
	case EMetric::Smash: return TEXT("Smash factor");
	case EMetric::SpeedPct: return TEXT("Ball speed");
	case EMetric::Aoa: return TEXT("Attack angle");
	case EMetric::Launch: return TEXT("Launch");
	case EMetric::Spin: return TEXT("Spin");
	case EMetric::Offline: return TEXT("Offline");
	default: return FString();
	}
}

FString otg::coach::MetricValue(EMetric M, double V, bool bLefty)
{
	auto Side = [bLefty](double X) { return FMath::Abs(X) < 0.05 ? FString(TEXT("0°")) : FString::Printf(TEXT("%.1f° %s"), FMath::Abs(X), *Dir(X, bLefty)); };
	switch (M)
	{
	case EMetric::Start: case EMetric::Curve: return Side(V);
	case EMetric::FaceToPath: return FMath::Abs(V) < 0.05 ? FString(TEXT("0°")) : FString::Printf(TEXT("%.1f° %s"), FMath::Abs(V), V > 0 ? TEXT("open") : TEXT("closed"));
	case EMetric::Face: return FMath::Abs(V) < 0.05 ? FString(TEXT("square")) : FString::Printf(TEXT("%.1f° %s"), FMath::Abs(V), V > 0 ? TEXT("open") : TEXT("closed"));
	case EMetric::Path: return FMath::Abs(V) < 0.05 ? FString(TEXT("0°")) : FString::Printf(TEXT("%.1f° %s"), FMath::Abs(V), V > 0 ? TEXT("in-to-out") : TEXT("out-to-in"));
	case EMetric::Smash: return FString::Printf(TEXT("%.2f"), V);
	case EMetric::SpeedPct: return FString::Printf(TEXT("%.0f%%"), V);
	case EMetric::Aoa: return FString::Printf(TEXT("%+.1f° %s"), V, V < 0 ? TEXT("down") : TEXT("up"));
	case EMetric::Launch: return FString::Printf(TEXT("%.1f°"), V);
	case EMetric::Spin: return FString::Printf(TEXT("%.0f rpm"), V);
	case EMetric::Offline: return FMath::Abs(V) < 0.5 ? FString(TEXT("on line")) : FString::Printf(TEXT("%.0f yd %s"), FMath::Abs(V), *Dir(V, bLefty));
	default: return FString();
	}
}

bool otg::coach::Value(EMetric M, const FSwing& S, const FRead& R, double BestMph, double& Out)
{
	switch (M)
	{
	case EMetric::Start: Out = R.Start; return true;
	case EMetric::Curve: Out = R.Curve; return true;
	case EMetric::FaceToPath: Out = R.FaceToPath; return true;
	case EMetric::Face: Out = R.Face; return true;
	case EMetric::Path: Out = R.Path; return true;
	case EMetric::Smash: Out = R.Smash; return Has(R.Smash);
	case EMetric::SpeedPct: Out = BestMph > 0 ? S.Mph / BestMph * 100 : 0; return BestMph > 0;
	case EMetric::Aoa: Out = R.Aoa; return Has(R.Aoa);
	case EMetric::Launch: Out = S.Vla; return true;
	case EMetric::Spin: Out = S.TotalSpin > 0 ? S.TotalSpin : FMath::Sqrt(FMath::Square(S.BackSpin) + FMath::Square(S.SideSpin)); return true;
	case EMetric::Offline: Out = (S.bLefty ? -1 : 1) * S.OfflineYd; return true;
	default: return false;
	}
}

// ------------------------------------------------------------------ a club's shots together

FString FReport::Line() const
{
	if (const FFault* P = Priority()) return P->Title;
	if (Shots < 5) return FString::Printf(TEXT("Hit %d more with the %s for the coach to read your swing"), 5 - Shots, Club.IsEmpty() ? TEXT("same club") : *otg::history::ClubName(Club));
	if (Faults.Num()) return FString::Printf(TEXT("Nothing big yet: maybe %s - a few more shots will tell"), *Faults[0].Title.ToLower());
	return FString::Printf(TEXT("Your %s is in good shape: a %s, on line"), *otg::history::ClubName(Club), *Shape);
}

FReport otg::coach::Analyse(const TArray<FSwing>& All)
{
	FReport P;
	TArray<FSwing> Shots;
	for (int32 i = FMath::Max(0, All.Num() - 20); i < All.Num(); i++) Shots.Add(All[i]);
	if (!Shots.Num()) return P;
	P.Club = Shots.Last().Club;
	P.Shots = Shots.Num();
	P.bLefty = Shots.Last().bLefty;
	const bool L = P.bLefty;
	const EKind K = KindOf(P.Club);
	const FString Club = otg::history::ClubName(P.Club);
	TArray<double> Start, Curve, Face, Path, Ftp, Smash, Aoa, Launch, Spin, Mph, Carry, Offline, StartYd, CurveYd;
	int32 Measured = 0;
	for (const FSwing& S : Shots)
	{
		const FRead R = Read(S);
		Start.Add(R.Start); Curve.Add(R.Curve); Face.Add(R.Face); Path.Add(R.Path); Ftp.Add(R.FaceToPath);
		if (Has(R.Smash)) Smash.Add(R.Smash);
		if (Has(R.Aoa)) Aoa.Add(R.Aoa);
		if (R.bMeasured) Measured++;
		Launch.Add(S.Vla);
		double Sp;
		Value(EMetric::Spin, S, R, 0, Sp);
		Spin.Add(Sp);
		Mph.Add(S.Mph);
		Carry.Add(S.CarryYd);
		Offline.Add((L ? -1 : 1) * S.OfflineYd);
		StartYd.Add(R.StartYd);
		CurveYd.Add(R.CurveYd);
		P.SmashBest = R.SmashBest;
	}
	P.bClubData = Measured * 2 >= Shots.Num();
	P.Start = Mean(Start); P.StartSd = Sd(Start);
	P.Curve = Mean(Curve); P.CurveSd = Sd(Curve);
	P.Face = Mean(Face); P.FaceSd = Sd(Face);
	P.Path = Mean(Path); P.PathSd = Sd(Path);
	P.FaceToPath = Mean(Ftp); P.FaceToPathSd = Sd(Ftp);
	P.Smash = Smash.Num() ? Mean(Smash) : NAN;
	P.Aoa = Aoa.Num() ? Mean(Aoa) : NAN;
	P.Launch = Mean(Launch); P.Spin = Mean(Spin); P.Mph = Mean(Mph);
	for (double X : Mph) P.BestMph = FMath::Max(P.BestMph, X);
	P.Carry = Mean(Carry); P.CarrySd = Sd(Carry);
	P.Offline = Mean(Offline); P.OfflineSd = Sd(Offline);
	{
		FSwing Typical = Shots.Last();
		Typical.Hla = (L ? -1 : 1) * P.Start;
		Typical.Axis = (L ? -1 : 1) * P.Curve;
		Typical.Face = Typical.Path = NAN;   // (the shape from the averages: worked out as from the ball)
		if (P.bClubData) { Typical.Face = (L ? -1 : 1) * P.Face; Typical.Path = (L ? -1 : 1) * P.Path; }
		P.Shape = Read(Typical).Shape;
	}

	const int32 N = Shots.Num();
	const double CLim = CurveLimit(K), SLim = StartLimit(K);
	const FString How = P.bClubData ? TEXT("measured") : TEXT("worked out from the ball's flight");
	auto Add = [&](FFault F) {
		F.Shots = N;
		P.Faults.Add(MoveTemp(F));
	};

	// the ball curving: the face open or closed to the path
	if (FMath::Abs(P.FaceToPath) > CLim)
	{
		const bool bOpen = P.FaceToPath > 0;
		const bool bBig = FMath::Abs(P.FaceToPath) > CLim * 1.8;
		FFault F;
		F.Id = bOpen ? TEXT("curve_open") : TEXT("curve_closed");
		F.Title = bOpen ? (bBig ? TEXT("A slice: the face is open to the path") : TEXT("Too much fade: the face is open to the path"))
			: (bBig ? TEXT("A hook: the face is closed to the path") : TEXT("Too much draw: the face is closed to the path"));
		F.Seen = FString::Printf(TEXT("Your %s curves %s about %.0f yards on average."), *Club, *Dir(P.FaceToPath, L), FMath::Abs(Mean(CurveYd)));
		const FString PathWords = FMath::Abs(P.Path) < 1.5 ? FString(TEXT("close to straight down the line"))
			: FString::Printf(TEXT("%.1f° %s (toward the %s)"), FMath::Abs(P.Path), P.Path > 0 ? TEXT("in-to-out") : TEXT("out-to-in"), *Dir(P.Path, L));
		F.Why = FString::Printf(TEXT("The ball curves away from the path, toward where the face points. Your face is %.1f° %s to the path (%s), and the path is %s."),
			FMath::Abs(P.FaceToPath), bOpen ? TEXT("open") : TEXT("closed"), *How, *PathWords);
		if (bOpen && P.Path < -2) F.Why += TEXT(" Swinging across the ball like that, the face is almost always open to it: fix the path and the curve comes with it.");
		if (!bOpen && P.Path > 3) F.Why += TEXT(" Swinging that far out, the face closes on it: a path nearer the target line takes the hook away.");
		F.Cue = bOpen && P.Path < -2 ? FString::Printf(TEXT("Send the clubhead out toward the %s field after impact, as if there were a second ball a foot past the first, just %s of the line."), *Dir(1, L), *Dir(1, L))
			: bOpen ? FString::Printf(TEXT("Start the ball at the target and make it land %s of where it started."), *Dir(-1, L))
			: FString::Printf(TEXT("Hold the finish facing the target, and make the ball land on the line it started on."));
		F.Metric = EMetric::FaceToPath;
		F.Value = P.FaceToPath; F.Lo = -CLim; F.Hi = CLim;
		F.CostYd = FMath::Abs(Mean(CurveYd));
		F.bSure = N >= 5;
		F.Drills = { TEXT("curve_window") };
		if (bOpen && P.Path < -2) F.Drills.Insert(TEXT("path_out"), 0);
		if (!bOpen && P.Path > 3) F.Drills.Insert(TEXT("path_line"), 0);
		Add(F);
	}
	// the ball starting off line: the face open or closed to the target
	if (FMath::Abs(P.Start) > SLim)
	{
		const bool bRight = P.Start > 0;
		FFault F;
		F.Id = bRight ? TEXT("start_push") : TEXT("start_pull");
		F.Title = FString::Printf(TEXT("Starting %s of the target"), *Dir(P.Start, L));
		F.Seen = FString::Printf(TEXT("Your %s starts %.1f° %s on average - about %.0f yards off by the time it lands."), *Club, FMath::Abs(P.Start), *Dir(P.Start, L), FMath::Abs(Mean(StartYd)));
		F.Why = FString::Printf(TEXT("The ball starts mostly where the face points at impact. Yours points about %.1f° %s (%s)%s"), FMath::Abs(P.Face), P.Face > 0 ? TEXT("open") : TEXT("closed"), *How,
			FMath::Abs(P.Path) > 3 ? *FString::Printf(TEXT(", and the path, %.1f° %s, takes it further."), FMath::Abs(P.Path), P.Path > 0 ? TEXT("in-to-out") : TEXT("out-to-in")) : TEXT("."));
		F.Cue = TEXT("Pick a spot a foot in front of the ball, right on the target line, and roll the ball's start over it.");
		F.Metric = EMetric::Start;
		F.Value = P.Start; F.Lo = -SLim; F.Hi = SLim;
		F.CostYd = FMath::Abs(Mean(StartYd));
		F.bSure = N >= 5;
		F.Drills = { TEXT("gate_start") };
		Add(F);
	}
	// the start line all over: the face not the same twice
	const double FaceSdLim = K == EKind::Driver || K == EKind::Wood ? 3.0 : 2.5;
	if (N >= 6 && P.StartSd > FaceSdLim)
	{
		FFault F;
		F.Id = TEXT("start_spread");
		F.Title = TEXT("Start lines all over: the face isn't the same twice");
		F.Seen = FString::Printf(TEXT("Your %s starts anywhere from %s to %s - a spread of %.1f° either way."), *Club, *MetricValue(EMetric::Start, P.Start - P.StartSd, L), *MetricValue(EMetric::Start, P.Start + P.StartSd, L), P.StartSd);
		F.Why = TEXT("The face at impact sets the start. When it changes from swing to swing, so does the start - often from grip pressure, or from trying to steer it.");
		F.Cue = TEXT("Same target, same gate, every ball: let the ball start through it and don't watch where it finishes.");
		F.Metric = EMetric::Start;
		F.Value = P.StartSd; F.Lo = 0; F.Hi = FaceSdLim;
		F.CostYd = P.Carry * FMath::Tan(Rad(P.StartSd));
		F.bSure = true;
		F.Drills = { TEXT("gate_start") };
		Add(F);
	}
	// the curve all over
	if (N >= 6 && P.FaceToPathSd > CLim)
	{
		FFault F;
		F.Id = TEXT("curve_spread");
		F.Title = TEXT("Curving both ways: the face to the path changes");
		F.Seen = FString::Printf(TEXT("Some %s shots curve %s, others %s - the curve spreads %.0f yards."), *Club, *Dir(1, L), *Dir(-1, L), Sd(CurveYd));
		F.Why = FString::Printf(TEXT("How much the ball curves is the face against the path. Yours swings %.1f° either way from one shot to the next, so the curve does too."), P.FaceToPathSd);
		F.Cue = TEXT("Pick one shape - a little fade or a little draw - and make every ball bend the same way, however little.");
		F.Metric = EMetric::FaceToPath;
		F.Value = P.FaceToPathSd; F.Lo = 0; F.Hi = CLim;
		F.CostYd = Sd(CurveYd);
		F.bSure = true;
		F.Drills = { TEXT("curve_window") };
		Add(F);
	}
	// the strike: off the centre of the face
	if (Smash.Num() >= 4 && P.Smash < P.SmashBest - 0.05)
	{
		FFault F;
		F.Id = TEXT("strike");
		F.Title = TEXT("Off-centre strikes: ball speed left on the face");
		F.Seen = FString::Printf(TEXT("Your smash factor averages %.2f with the %s; the middle of the face gives about %.2f."), P.Smash, *Club, P.SmashBest);
		F.Why = TEXT("Smash factor is ball speed over club speed. It drops when the ball is hit off the heel, toe, high or low on the face - the same swing goes shorter, and off-centre hits curve too (gear effect).");
		F.Cue = TEXT("Make the ball come off the middle: listen for the solid sound, and swing at 80% until you hear it every time.");
		F.Metric = EMetric::Smash;
		F.Value = P.Smash; F.Lo = P.SmashBest - 0.04; F.Hi = 2;
		F.CostYd = P.Carry * (P.SmashBest - P.Smash) / P.SmashBest;
		F.bSure = true;
		F.Drills = { TEXT("centre_strike") };
		Add(F);
	}
	else if (!Smash.Num() && N >= 5 && P.BestMph > 0)
	{
		// (no club speed: the ball speed against the session's best with the club)
		int32 Low = 0;
		double Lost = 0;
		for (const FSwing& S : Shots) if (S.Mph < P.BestMph * 0.94) { Low++; Lost += (1 - S.Mph / P.BestMph) * S.CarryYd; }
		if (Low * 10 >= N * 3)
		{
			FFault F;
			F.Id = TEXT("strike");
			F.Title = TEXT("The strike comes and goes: ball speed drops on some");
			F.Seen = FString::Printf(TEXT("%d of %d shots came off more than 6%% slower than your best with the %s."), Low, N, *Club);
			F.Why = TEXT("With no club speed measured, a big drop in ball speed on the same swing is almost always the strike: off the heel, toe, thin or heavy.");
			F.Cue = TEXT("Make the ball come off the middle: listen for the solid sound, and swing at 80% until you hear it every time.");
			F.Metric = EMetric::SpeedPct;
			F.Value = P.Mph / P.BestMph * 100; F.Lo = 96; F.Hi = 101;
			F.CostYd = Lost / N;
			F.bSure = true;
			F.Drills = { TEXT("centre_strike") };
			Add(F);
		}
	}
	// the angle of attack: down on the driver, up on the irons
	if (Has(P.Aoa) && Aoa.Num() >= 3)
	{
		if (K == EKind::Driver && P.Aoa < -2)
		{
			FFault F;
			F.Id = TEXT("driver_down");
			F.Title = TEXT("Hitting down on the driver");
			F.Seen = FString::Printf(TEXT("Your attack angle with the driver is %.1f° down."), -P.Aoa);
			F.Why = TEXT("Off a tee the driver goes furthest hit level or slightly up: hitting down adds spin and takes launch away. Each degree is worth roughly two or three yards.");
			F.Cue = TEXT("Tee it high and hit the ball on the way up, as if it were sitting on a step.");
			F.Metric = EMetric::Aoa;
			F.Value = P.Aoa; F.Lo = -1; F.Hi = 6;
			F.CostYd = (-1 - P.Aoa) * 2.5;
			F.bSure = true;
			F.Drills = { TEXT("driver_up"), TEXT("launch_window") };
			Add(F);
		}
		else if ((K == EKind::Iron || K == EKind::Wedge) && P.Aoa > -0.5)
		{
			FFault F;
			F.Id = TEXT("iron_up");
			F.Title = TEXT("Hitting up on the irons");
			F.Seen = FString::Printf(TEXT("Your attack angle with the %s is %s."), *Club, *MetricValue(EMetric::Aoa, P.Aoa, L));
			F.Why = TEXT("Off the ground an iron wants to hit the ball first and the turf after, a few degrees down. Level or up, the bottom of the swing is behind the ball - thin and heavy shots, and loft added.");
			F.Cue = TEXT("Take the turf after the ball: make the club's mark start on the target side of where the ball sat.");
			F.Metric = EMetric::Aoa;
			F.Value = P.Aoa; F.Lo = -8; F.Hi = -2;
			F.CostYd = (P.Aoa + 2) * 2.5;
			F.bSure = true;
			F.Drills = { TEXT("ball_first") };
			Add(F);
		}
	}
	// the driver's launch and spin
	if (K == EKind::Driver && N >= 4)
	{
		if (P.Launch < 9)
		{
			FFault F;
			F.Id = TEXT("driver_low");
			F.Title = TEXT("The driver launches low");
			F.Seen = FString::Printf(TEXT("Your drives launch at %.1f° on average; 11° to 15° carries furthest for most."), P.Launch);
			F.Why = TEXT("Launch comes from the loft at impact and the attack angle. Low launch means the ball sits back, the shaft leans forward, or the strike is low on the face.");
			F.Cue = TEXT("Send the ball out on a high line over a spot far down the range, and land it like a plane rather than drop it.");
			F.Metric = EMetric::Launch;
			F.Value = P.Launch; F.Lo = 11; F.Hi = 16;
			F.CostYd = (11 - P.Launch) * 3;
			F.bSure = true;
			F.Drills = { TEXT("launch_window"), TEXT("driver_up") };
			Add(F);
		}
		if (P.Spin > 3300)
		{
			FFault F;
			F.Id = TEXT("driver_spin");
			F.Title = TEXT("Too much spin on the driver");
			F.Seen = FString::Printf(TEXT("Your drives spin %.0f rpm on average; 2,200 to 2,800 goes furthest."), P.Spin);
			F.Why = TEXT("Spin comes from the spin loft - the loft at impact against the attack angle - and the strike: hitting down, or low on the face, adds it. Too much and the ball climbs and falls short.");
			F.Cue = TEXT("Hit the ball on the way up, a touch higher on the face.");
			F.Metric = EMetric::Spin;
			F.Value = P.Spin; F.Lo = 2000; F.Hi = 3000;
			F.CostYd = (P.Spin - 2800) / 100 * 1.5;
			F.bSure = true;
			F.Drills = { TEXT("driver_up"), TEXT("launch_window") };
			Add(F);
		}
	}
	// most costly first, the sure ones before the rest
	P.Faults.Sort([](const FFault& A, const FFault& B) {
		const bool a = A.bSure && A.CostYd >= 3, b = B.bSure && B.CostYd >= 3;
		if (a != b) return a;
		return A.CostYd > B.CostYd;
	});
	for (FFault& F : P.Faults) F.bSure = F.bSure && F.CostYd >= 3;
	return P;
}

// ------------------------------------------------------------------ drills

const TArray<FDrill>& otg::coach::Drills()
{
	static const TArray<FDrill> L = []() {
		TArray<FDrill> D;
		auto Add = [&D](const TCHAR* Id, const TCHAR* Name, const TCHAR* For, const TCHAR* Setup, const TCHAR* How, const TCHAR* Cue, EMetric M,
			std::initializer_list<double> Lo, std::initializer_list<double> Hi, bool bAbs, const TCHAR* Clubs, bool bClub) {
			FDrill X;
			X.Id = Id; X.Name = Name; X.For = For; X.Setup = Setup; X.How = How; X.Cue = Cue; X.Metric = M; X.bAbs = bAbs; X.Clubs = Clubs; X.bNeedsClubData = bClub;
			int32 i = 0; for (double V : Lo) X.Lo[i++] = V;
			i = 0; for (double V : Hi) X.Hi[i++] = V;
			D.Add(X);
		};
		Add(TEXT("gate_start"), TEXT("Start-line gate"), TEXT("start_push start_pull start_spread"),
			TEXT("Pick a target. Picture a gate two club-lengths in front of the ball, right on the line to it (two tees or a pair of alignment sticks on a real mat)."),
			TEXT("Hit ten balls through the gate. Only the start counts: ignore where they finish."),
			TEXT("Start it through the gate."), EMetric::Start, { 0, 0, 0 }, { 3, 2, 1.2 }, true, TEXT(""), false);
		Add(TEXT("curve_window"), TEXT("Curve window"), TEXT("curve_open curve_closed curve_spread"),
			TEXT("Aim at a flag. A gentle bend either way is fine; a big one isn't."),
			TEXT("Hit ten balls trying to make each one land on the line it started on."),
			TEXT("Land it on the line it started on."), EMetric::FaceToPath, { 0, 0, 0 }, { 3, 2, 1.2 }, true, TEXT(""), false);
		Add(TEXT("path_out"), TEXT("Swing to the outfield"), TEXT("curve_open"),
			TEXT("Put a headcover or towel just outside the ball and a few inches behind it, on the far side of the line, so a swing across the ball would hit it."),
			TEXT("Hit ten, missing the headcover and sending the club out past the ball toward the far side of the target."),
			TEXT("Send the clubhead out toward the outfield after impact."), EMetric::Path, { -1, 0, 1 }, { 7, 6, 5 }, false, TEXT(""), false);
		Add(TEXT("path_line"), TEXT("Swing down the line"), TEXT("curve_closed"),
			TEXT("Lay a club on the ground just outside the ball, pointing at the target."),
			TEXT("Hit ten, the club travelling along the one on the ground through the ball, not out past it."),
			TEXT("Swing along the line on the ground, toward the target."), EMetric::Path, { 0, 0, 0 }, { 4, 3, 2 }, true, TEXT(""), false);
		Add(TEXT("centre_strike"), TEXT("Centre strike"), TEXT("strike"),
			TEXT("Spray the face with foot powder or draw on the ball with a marker: it shows where each one was hit."),
			TEXT("Hit ten at 80% effort, aiming for the middle of the face. Speed comes later."),
			TEXT("Make the ball come off the middle: listen for the solid sound."), EMetric::Smash, { -0.06, -0.04, -0.025 }, { 1, 1, 1 }, false, TEXT(""), false);
		Add(TEXT("driver_up"), TEXT("Sweep it off the tee"), TEXT("driver_down driver_spin driver_low"),
			TEXT("Tee the ball so half of it sits above the driver's top edge, the ball off your front heel."),
			TEXT("Hit ten drivers, catching the ball on the way up."),
			TEXT("Hit the ball on the way up, as if it sat on a step."), EMetric::Aoa, { -1.5, -0.5, 1 }, { 8, 8, 8 }, false, TEXT("DR"), true);
		Add(TEXT("ball_first"), TEXT("Ball first, then turf"), TEXT("iron_up"),
			TEXT("Picture a line across the mat (or draw one with chalk) at the front of the ball."),
			TEXT("Hit ten irons, the strike starting the turf on the target side of the line."),
			TEXT("Take the turf after the ball."), EMetric::Aoa, { -10, -10, -10 }, { -1, -2, -3 }, false, TEXT("irons"), true);
		Add(TEXT("launch_window"), TEXT("Driver launch window"), TEXT("driver_low driver_spin"),
			TEXT("Tee it high, the ball forward."),
			TEXT("Hit ten drivers on a high line, every one into the launch window."),
			TEXT("Send it out on a high line over a spot far down the range."), EMetric::Launch, { 10, 11, 12 }, { 16, 15, 14 }, false, TEXT("DR"), false);
		return D;
	}();
	return L;
}

const FDrill* otg::coach::FindDrill(const FString& Id)
{
	return Drills().FindByPredicate([&Id](const FDrill& D) { return D.Id == Id; });
}

bool otg::coach::ClubFits(const FDrill& D, const FString& Club)
{
	if (D.Clubs.IsEmpty()) return Club != TEXT("PT");
	if (D.Clubs == TEXT("irons")) { const EKind K = KindOf(Club); return K == EKind::Iron || K == EKind::Wedge; }
	return D.Clubs == Club;
}

bool otg::coach::Grade(const FDrill& D, int32 Level, const FSwing& S, const FRead& R, double BestMph, bool& bIn, double& V)
{
	Level = FMath::Clamp(Level, 0, Levels - 1);
	if (D.Metric == EMetric::Smash)
	{
		// (the smash against the club's best; with no club speed, the ball speed against the player's best)
		if (Has(R.Smash)) { V = R.Smash; bIn = R.Smash >= R.SmashBest + D.Lo[Level]; return true; }
		if (BestMph <= 0) return false;
		V = S.Mph / BestMph * 100;
		bIn = V >= 100 + D.Lo[Level] * 60;   // (-0.06 -> 96.4%, -0.04 -> 97.6%, -0.025 -> 98.5%)
		return true;
	}
	if (D.bNeedsClubData && D.Metric == EMetric::Aoa && !Has(R.Aoa)) return false;
	if (!Value(D.Metric, S, R, BestMph, V)) return false;
	bIn = D.bAbs ? FMath::Abs(V) <= D.Hi[Level] : V >= D.Lo[Level] && V <= D.Hi[Level];
	return true;
}

FString otg::coach::Window(const FDrill& D, int32 Level, bool bLefty)
{
	Level = FMath::Clamp(Level, 0, Levels - 1);
	const double Lo = D.Lo[Level], Hi = D.Hi[Level];
	switch (D.Metric)
	{
	case EMetric::Start: return FString::Printf(TEXT("start within %s° of the target line"), *Num(Hi));
	case EMetric::FaceToPath: return FString::Printf(TEXT("face within %s° of the path"), *Num(Hi));
	case EMetric::Path: return D.bAbs ? FString::Printf(TEXT("path within %s° of the target line"), *Num(Hi)) : FString::Printf(TEXT("path %s° to %s° in-to-out"), *Num(Lo, 0), *Num(Hi, 0));
	case EMetric::Smash: return FString::Printf(TEXT("smash within %.2f of the club's best (no club speed: ball speed %.1f%% of your best)"), -Lo, 100 + Lo * 60);
	case EMetric::Aoa: return D.Hi[Level] < 0 ? FString::Printf(TEXT("attack angle %s° or more down"), *Num(-Hi)) : FString::Printf(TEXT("attack angle %s or higher"), *MetricValue(EMetric::Aoa, Lo, bLefty));
	case EMetric::Launch: return FString::Printf(TEXT("launch %s° to %s°"), *Num(Lo, 0), *Num(Hi, 0));
	default: return FString();
	}
}

// ------------------------------------------------------------------ the skills test

int32 otg::coach::TestPoints(const FSwing& S, const FRead& R, double BestMph, double StockYd, FString* Why)
{
	const double St = FMath::Abs(R.Start), Cv = FMath::Abs(R.FaceToPath);
	const int32 PStart = St <= 2 ? 3 : St <= 4 ? 2 : St <= 6 ? 1 : 0;
	const int32 PCurve = Cv <= 2 ? 3 : Cv <= 4 ? 2 : Cv <= 6 ? 1 : 0;
	int32 PStrike = 1;
	if (Has(R.Smash)) PStrike = R.Smash >= R.SmashBest - 0.04 ? 2 : R.Smash >= R.SmashBest - 0.08 ? 1 : 0;
	else if (BestMph > 0) { const double Pct = S.Mph / BestMph; PStrike = Pct >= 0.97 ? 2 : Pct >= 0.93 ? 1 : 0; }
	int32 PCarry = 1;
	if (StockYd > 0) { const double Off = FMath::Abs(S.CarryYd - StockYd) / StockYd; PCarry = Off <= 0.04 ? 2 : Off <= 0.08 ? 1 : 0; }
	if (Why) *Why = FString::Printf(TEXT("start %d/3  ·  curve %d/3  ·  strike %d/2  ·  carry %d/2"), PStart, PCurve, PStrike, PCarry);
	return PStart + PCurve + PStrike + PCarry;
}

// ------------------------------------------------------------------ progress

namespace
{
	FString FileOf(const FString& Key)
	{
		FString Safe;
		for (TCHAR C : Key) Safe.AppendChar(FChar::IsAlnum(C) || C == TEXT('-') || C == TEXT('_') ? C : TEXT('_'));
		return FProgress::Folder() / (Safe.IsEmpty() ? FString(TEXT("player")) : Safe.Left(80)) + TEXT(".json");
	}
	double NumOr(const TSharedPtr<FJsonObject>& O, const TCHAR* F, double Or = 0) { double V; return O->TryGetNumberField(F, V) ? V : Or; }
	FDateTime When(const TSharedPtr<FJsonObject>& O)
	{
		FString S;
		FDateTime T;
		return O->TryGetStringField(TEXT("at"), S) && FDateTime::ParseIso8601(*S, T) ? T : FDateTime();
	}
}

FString FProgress::Folder()
{
	return FPaths::ProjectSavedDir() / TEXT("Coach");
}

FProgress FProgress::Load(const FString& Key, const FString& Name)
{
	FProgress P;
	P.Key = Key;
	P.Name = Name;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FileOf(Key))) return P;
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) return P;
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (J->TryGetArrayField(TEXT("sessions"), A))
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			FSession S;
			S.At = When(O);
			O->TryGetStringField(TEXT("club"), S.Club);
			O->TryGetStringField(TEXT("priority"), S.Priority);
			S.Shots = int32(NumOr(O, TEXT("shots")));
			S.Start = NumOr(O, TEXT("start")); S.StartSd = NumOr(O, TEXT("startSd"));
			S.FaceToPath = NumOr(O, TEXT("faceToPath")); S.FaceToPathSd = NumOr(O, TEXT("faceToPathSd"));
			S.Smash = NumOr(O, TEXT("smash"), NAN);
			S.Carry = NumOr(O, TEXT("carry")); S.CarrySd = NumOr(O, TEXT("carrySd")); S.OfflineSd = NumOr(O, TEXT("offlineSd"));
			P.Sessions.Add(S);
		}
	const TSharedPtr<FJsonObject>* D = nullptr;
	if (J->TryGetObjectField(TEXT("drills"), D))
		for (const auto& It : (*D)->Values)
		{
			const TSharedPtr<FJsonObject> O = It.Value->AsObject();
			if (!O) continue;
			FDrillDone X;
			X.Level = FMath::Clamp(int32(NumOr(O, TEXT("level"))), 0, Levels - 1);
			X.Sets = int32(NumOr(O, TEXT("sets")));
			X.BestSet = int32(NumOr(O, TEXT("bestSet")));
			X.Last = When(O);
			P.DrillsDone.Add(FString(It.Key), X);
		}
	if (J->TryGetArrayField(TEXT("tests"), A))
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			FTest T;
			T.At = When(O);
			T.Score = int32(NumOr(O, TEXT("score")));
			const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
			if (O->TryGetArrayField(TEXT("points"), Pts)) for (const TSharedPtr<FJsonValue>& X : *Pts) T.Points.Add(int32(X->AsNumber()));
			P.Tests.Add(T);
		}
	return P;
}

bool FProgress::Save() const
{
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetStringField(TEXT("key"), Key);
	J->SetStringField(TEXT("name"), Name);
	TArray<TSharedPtr<FJsonValue>> Ss;
	for (const FSession& S : Sessions)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("at"), S.At.ToIso8601());
		O->SetStringField(TEXT("club"), S.Club);
		O->SetStringField(TEXT("priority"), S.Priority);
		O->SetNumberField(TEXT("shots"), S.Shots);
		O->SetNumberField(TEXT("start"), S.Start); O->SetNumberField(TEXT("startSd"), S.StartSd);
		O->SetNumberField(TEXT("faceToPath"), S.FaceToPath); O->SetNumberField(TEXT("faceToPathSd"), S.FaceToPathSd);
		if (Has(S.Smash)) O->SetNumberField(TEXT("smash"), S.Smash);
		O->SetNumberField(TEXT("carry"), S.Carry); O->SetNumberField(TEXT("carrySd"), S.CarrySd); O->SetNumberField(TEXT("offlineSd"), S.OfflineSd);
		Ss.Add(MakeShared<FJsonValueObject>(O));
	}
	J->SetArrayField(TEXT("sessions"), Ss);
	TSharedRef<FJsonObject> Ds = MakeShared<FJsonObject>();
	for (const auto& It : DrillsDone)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("level"), It.Value.Level);
		O->SetNumberField(TEXT("sets"), It.Value.Sets);
		O->SetNumberField(TEXT("bestSet"), It.Value.BestSet);
		O->SetStringField(TEXT("at"), It.Value.Last.ToIso8601());
		Ds->SetObjectField(It.Key, O);
	}
	J->SetObjectField(TEXT("drills"), Ds);
	TArray<TSharedPtr<FJsonValue>> Ts;
	for (const FTest& T : Tests)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("at"), T.At.ToIso8601());
		O->SetNumberField(TEXT("score"), T.Score);
		TArray<TSharedPtr<FJsonValue>> Pts;
		for (int32 X : T.Points) Pts.Add(MakeShared<FJsonValueNumber>(X));
		O->SetArrayField(TEXT("points"), Pts);
		Ts.Add(MakeShared<FJsonValueObject>(O));
	}
	J->SetArrayField(TEXT("tests"), Ts);
	FString Out;
	if (!FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Out))) return false;
	IFileManager::Get().MakeDirectory(*Folder(), true);
	return FFileHelper::SaveStringToFile(Out, *FileOf(Key), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void FProgress::Note(const FReport& R)
{
	if (R.Shots < 3) return;
	FSession S;
	S.At = FDateTime::Now();
	S.Club = R.Club;
	S.Priority = R.Priority() ? R.Priority()->Id : FString();
	S.Shots = R.Shots;
	S.Start = R.Start; S.StartSd = R.StartSd;
	S.FaceToPath = R.FaceToPath; S.FaceToPathSd = R.FaceToPathSd;
	S.Smash = R.Smash;
	S.Carry = R.Carry; S.CarrySd = R.CarrySd; S.OfflineSd = R.OfflineSd;
	// (the same club today: the newest summary replaces it)
	for (int32 i = Sessions.Num() - 1; i >= 0; i--)
		if (Sessions[i].Club == S.Club && Sessions[i].At.GetDate() == S.At.GetDate()) { Sessions[i] = S; return; }
	Sessions.Add(S);
	if (Sessions.Num() > 100) Sessions.RemoveAt(0, Sessions.Num() - 100);
}

// ------------------------------------------------------------------ on the course

FString FOnCourse::Line(bool) const
{
	if (!Rounds) return FString();
	TArray<FString> P;
	if (Drives >= 5)
		P.Add(FString::Printf(TEXT("drives: %d%% fairways, %d%% miss left, %d%% miss right"), FMath::RoundToInt(100.0 * Fairways / Drives), FMath::RoundToInt(100.0 * MissLeft / Drives), FMath::RoundToInt(100.0 * MissRight / Drives)));
	if (GirChances >= 5) P.Add(FString::Printf(TEXT("%d%% greens"), FMath::RoundToInt(100.0 * Gir / GirChances)));
	if (!Weakest.IsEmpty())
	{
		const double V = Weakest == TEXT("tee") ? SgTee : Weakest == TEXT("approach") ? SgApproach : Weakest == TEXT("short") ? SgShort : SgPutt;
		const TCHAR* Name = Weakest == TEXT("tee") ? TEXT("off the tee") : Weakest == TEXT("approach") ? TEXT("approach shots") : Weakest == TEXT("short") ? TEXT("the short game") : TEXT("putting");
		P.Add(FString::Printf(TEXT("most strokes lost %s (%.1f a round against a tour player)"), Name, V / FMath::Max(1, SgRounds)));
	}
	return P.Num() ? FString::Printf(TEXT("Your last %d round%s: %s"), Rounds, Rounds == 1 ? TEXT("") : TEXT("s"), *FString::Join(P, TEXT("; "))) : FString();
}

FOnCourse otg::coach::OnCourse(const FString& Key, int32 MaxRounds)
{
	FOnCourse O;
	for (const otg::history::FSaved& S : otg::history::List())
	{
		if (O.Rounds >= MaxRounds) break;
		if (!S.Rec) continue;
		const int32 Pi = S.Rec->PlayerOf(Key);
		if (Pi < 0) continue;
		const otg::history::FStats St = otg::history::Stats(*S.Rec, Pi);
		if (St.Holes < 9) continue;
		O.Rounds++;
		O.Drives += St.FairwayChances; O.Fairways += St.Fairways; O.MissLeft += St.MissLeft; O.MissRight += St.MissRight;
		O.GirChances += St.GirChances; O.Gir += St.Gir;
		if (St.bSg) { O.SgRounds++; O.SgTee += St.SgTee; O.SgApproach += St.SgApproach; O.SgShort += St.SgShort; O.SgPutt += St.SgPutt; }
	}
	if (O.SgRounds >= 2)
	{
		const TPair<const TCHAR*, double> Parts[] = { { TEXT("tee"), O.SgTee }, { TEXT("approach"), O.SgApproach }, { TEXT("short"), O.SgShort }, { TEXT("putt"), O.SgPutt } };
		double Worst = 1e9;
		for (const auto& X : Parts) if (X.Value < Worst) { Worst = X.Value; O.Weakest = X.Key; }
	}
	return O;
}

// ------------------------------------------------------------------ tempo from the camera

FTempo otg::coach::TempoOf(const TArray<double>& Times, const TArray<double>& Motion, double ShotT)
{
	FTempo T;
	const int32 N = FMath::Min(Times.Num(), Motion.Num());
	if (N < 12) { T.Why = TEXT("Too few pictures in the clip"); return T; }
	const double Fps = (N - 1) / FMath::Max(0.01, Times[N - 1] - Times[0]);
	if (Fps < 20) { T.Why = FString::Printf(TEXT("The camera gave %.0f pictures a second: tempo needs 20 or more"), Fps); return T; }
	// (smoothed over three pictures: a webcam's noise)
	TArray<double> M;
	M.SetNum(N);
	for (int32 i = 0; i < N; i++) M[i] = (Motion[FMath::Max(0, i - 1)] + Motion[i] * 2 + Motion[FMath::Min(N - 1, i + 1)]) / 4;
	// impact: the most motion in the two seconds before the shot came in (the launch monitor tells the
	// game some time after the ball's gone: 0.2 s to 2 s)
	int32 Imp = -1;
	for (int32 i = 0; i < N; i++)
		if (Times[i] >= ShotT - 2.2 && Times[i] <= ShotT + 0.1 && (Imp < 0 || M[i] > M[Imp])) Imp = i;
	if (Imp < 3) { T.Why = TEXT("Couldn't find the moment of impact in the clip"); return T; }
	// still: the quietest stretch before the swing
	TArray<double> Before;
	for (int32 i = 0; i < Imp; i++) Before.Add(M[i]);
	Before.Sort();
	const double Still = Before[Before.Num() / 5];
	const double Peak = M[Imp];
	if (Peak < Still + 0.002 || Peak < Still * 1.5) { T.Why = TEXT("The clip shows too little movement to read a swing"); return T; }
	// the top: the quietest moment between 0.15 s and 0.9 s before the busiest (the club changing direction)
	int32 Top = -1;
	for (int32 i = Imp - 1; i >= 0 && Times[Imp] - Times[i] <= 0.9; i--)
		if (Times[Imp] - Times[i] >= 0.15 && (Top < 0 || M[i] < M[Top])) Top = i;
	if (Top < 1) { T.Why = TEXT("Couldn't find the top of the backswing"); return T; }
	// impact: the first peak the downswing climbs to after the top - the busiest moment is often later, the
	// follow-through and the ball flying off adding their own movement
	for (int32 i = Top + 1; i < Imp; i++)
		if (M[i] >= Still + 0.5 * (Peak - Still) && M[i] >= M[i - 1] && M[i] >= M[i + 1])
		{
			// (to the far end of that peak's top: the club's quickest just as it meets the ball)
			while (i + 1 < Imp && M[i + 1] >= 0.9 * M[i]) i++;
			Imp = i;
			break;
		}
	// the backswing's own busiest moment, then back from it to where the motion falls to still: the takeaway
	int32 Back = Top;
	for (int32 i = Top - 1; i >= 0 && Times[Top] - Times[i] <= 1.6; i--) if (M[i] > M[Back]) Back = i;
	const double Level = Still + 0.1 * (M[Back] - Still);
	int32 Start = Back;
	while (Start > 0 && M[Start - 1] > Level) Start--;
	// the finish: after impact, where it falls back to still
	int32 Fin = Imp;
	const double FinLevel = Still + 0.2 * (Peak - Still);
	while (Fin + 1 < N && M[Fin + 1] > FinLevel && Times[Fin + 1] - Times[Imp] < 1.5) Fin++;
	T.Start = Times[Start]; T.Top = Times[Top]; T.Impact = Times[Imp]; T.Finish = Times[Fin];
	T.Back = T.Top - T.Start; T.Down = T.Impact - T.Top;
	T.AddressFrame = FMath::Max(0, Start - 2); T.TopFrame = Top; T.ImpactFrame = Imp; T.FinishFrame = Fin;
	if (T.Back < 0.35 || T.Back > 1.8 || T.Down < 0.12 || T.Down > 0.7) { T.Why = FString::Printf(TEXT("The swing's timing didn't read clearly (backswing %.2f s, downswing %.2f s)"), T.Back, T.Down); return T; }
	T.Ratio = T.Back / T.Down;
	T.bOk = true;
	return T;
}
