// See OTGSplash.h (from uopengolf's OpenGolfWaterEffects.cpp, MIT).

#include "Round/OTGSplash.h"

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
	S.MistCount = V > 18.0 ? FMath::Clamp(int32((V - 18.0) / 2.5) + 1, 1, 10) : 0;
	S.FoamCm = 4.4 * CavityCm(V);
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
	R.Strength = FMath::Clamp(2.0 * FMath::Pow(FMath::Max(Mps, 0.5) / 12.0, 0.6), 0.3, 4.5);
	if (Mps < SplashMinMps) return R;
	// (the slowest, lowest of the crown's drops land first, the jet's last)
	R.DropStart = FlightS(0.6 * Shape.CrownSpeed, 55.0);
	R.DropLife = FMath::Max(FMath::Max(FlightS(Shape.CrownSpeed, 80.0), 0.12 + FlightS(Shape.JetSpeed, 90.0)) - R.DropStart, 0.1);
	R.DropRadius = RangeCm(Shape.CrownSpeed, 55.0) + R.Radius;
	R.Drops = Shape.CrownCount + Shape.JetCount;
	return R;
}
