// See OTGSplash.h (from uopengolf's OpenGolfWaterEffects.cpp, MIT).

#include "Round/OTGSplash.h"
#include <cmath>

namespace
{
	// (a drop's height T seconds after it leaves the water upward at Vz)
	double HeightAt(double Vz, double T)
	{
		using namespace otg::splash;
		const double K = DropDragPerS, G = GravityCmS2;
		return (Vz + G / K) * (1.0 - FMath::Exp(-K * T)) / K - G * T / K;
	}

	// (the hole a ball opens in the water: a few of its own radii, wider the faster it comes in)
	double CavityCm(double Mps) { return otg::splash::BallRadiusCm * (1.5 + 0.55 * FMath::Sqrt(FMath::Max(Mps, 0.0))); }
}

otg::splash::FShape otg::splash::ShapeFor(double Mps, double AngleDeg)
{
	const double V = FMath::Max(Mps, 0.1);
	FShape S;
	S.CrownCount = FMath::Clamp(int32(14 + V * 0.8), 14, 48);
	S.CrownSpeed = 25.0 * FMath::Pow(V, 0.75) + 60.0;
	S.Lean = 0.1 + 0.3 * FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(AngleDeg, 0.0, 90.0)));
	S.FineSprayCount = 4 * S.CrownCount;
	S.FineSpraySpeed = 1.15 * S.CrownSpeed;
	S.JetCount = FMath::Clamp(int32(6 + V * 0.3), 6, 18);
	S.JetSpeed = 100.0 + 8.0 * V;
	return S;
}

double otg::splash::FlightS(double Speed, double ElevationDeg)
{
	const double Vz = Speed * FMath::Sin(FMath::DegreesToRadians(ElevationDeg));
	if (Vz <= 0.0) return 0.0;
	const double Apex = FMath::Loge(1.0 + DropDragPerS * Vz / GravityCmS2) / DropDragPerS;
	// (falling takes a little longer than rising, against the air: somewhere between once and four times the apex)
	double Up = Apex, Down = 4.0 * Apex;
	for (int32 i = 0; i < 50; i++)
	{
		const double Mid = 0.5 * (Up + Down);
		(HeightAt(Vz, Mid) > 0.0 ? Up : Down) = Mid;
	}
	return Down;
}

double otg::splash::RangeCm(double Speed, double ElevationDeg)
{
	const double Vx = Speed * FMath::Cos(FMath::DegreesToRadians(ElevationDeg));
	return Vx / DropDragPerS * (1.0 - FMath::Exp(-DropDragPerS * FlightS(Speed, ElevationDeg)));
}

otg::splash::FRings otg::splash::RingsFor(double Mps, const FShape& Shape)
{
	FRings R;
	R.Radius = CavityCm(Mps);
	R.Hollow = FMath::Min(2.9 * R.Radius, 25.0);   // (most shots come down at about 20 m/s: 23 cm)
	R.Strength = FMath::Clamp(2.0 * FMath::Pow(FMath::Max(Mps, 0.5) / 12.0, 0.6), 0.3, 4.5);
	if (Mps < SplashMinMps) return R;
	// (the slowest, lowest of the crown's drops land first, the jet's last)
	R.DropStart = FlightS(0.6 * Shape.CrownSpeed, 55.0);
	R.DropLife = FMath::Max(FMath::Max(FlightS(Shape.CrownSpeed, 80.0), 0.12 + FlightS(Shape.JetSpeed, 90.0)) - R.DropStart, 0.1);
	R.DropRadius = RangeCm(Shape.CrownSpeed, 55.0) + R.Radius;
	R.Drops = (Shape.CrownCount + Shape.JetCount) / 7;   // (the biggest: the rest leave no mark)
	return R;
}

// The water after a hollow opens in it, exactly as small waves on deep water go: the hollow and its rim are a sum of
// rings of every wavelength (Bessel functions), and each rises and falls at its own rate, the long ones slower and
// travelling faster. Added up again T seconds later: the hollow fills, throws up a hump, and a swell rolls out from it.
void otg::splash::WaveAt(double T, double HollowCm, double FarCm, TArray<double>& OutCm)
{
	constexpr int32 Waves = 56;
	constexpr double Step = 0.05, Most = 260.0;
	static const TArray<double> J0 = [] {
		TArray<double> J;
		for (double X = 0; X <= Most; X += Step) J.Add(std::cyl_bessel_j(0.0, X));
		return J;
	}();
	const int32 Num = OutCm.Num();
	for (double& H : OutCm) H = 0;
	if (T <= 0 || Num < 2) return;
	const double R = HollowCm, DK = 7.0 / R / Waves;
	const double Deep = 0.6 * R * FMath::SmoothStep(0.0, 0.07, T);
	for (int32 w = 0; w < Waves; w++)
	{
		const double K = (w + 0.5) * DK;
		// (the short ones die first)
		const double A = -Deep * (K * K * R * R * R * R / 8.0) * FMath::Exp(-K * K * R * R / 4.0) * FMath::Cos(FMath::Sqrt(GravityCmS2 * K) * T) * FMath::Exp(-RippleDamping * K * K * T) * K * DK;
		for (int32 i = 0; i < Num; i++)
		{
			const double X = K * FarCm * i / (Num - 1) / Step;
			const int32 I = int32(X);
			if (I + 1 < J0.Num()) OutCm[i] += A * FMath::Lerp(J0[I], J0[I + 1], X - I);
		}
	}
}
