// What a ball does to the water it goes into, by its speed (m/s) and angle (degrees below the surface):
// the splash NS_WaterSplash throws up (make_splash.py) and the rings that spread from it
// (FOTGRoundWaterFx). In centimetres and seconds. The ball's flight has no part in it.
//
// The shapes and their numbers are uopengolf's OpenGolfSplash (https://github.com/digitalhand/uopengolf,
// Copyright (c) 2026 uopengolf contributors, MIT: see NOTICE.md); its rings move Epic's Water plugin's
// surface, ours are worked out here (WaveAt) and bend the picture of the pond's (M_WaterRing).

#pragma once

#include "CoreMinimal.h"

namespace otg::splash
{
	// Gravity and the air's drag, as NS_WaterSplash flies its drops (make_splash.py has the same)
	constexpr double GravityCmS2 = 981.0;
	constexpr double DropDragPerS = 0.6;
	constexpr double BallRadiusCm = 2.1335;
	// (slower than this it slips in: rings, no splash)
	constexpr double SplashMinMps = 1.5;
	// (how soon the small waves die away: cm2/s, far more than still water's own, as real ponds aren't still)
	constexpr double RippleDamping = 7.0;

	struct FShape
	{
		int32 CrownCount = 0;          // the crown's drops, 55 to 80 degrees up, at 60 to 100% of its speed
		double CrownSpeed = 0;
		double Lean = 0;               // how far it leans the way the ball was going: more, the flatter it came
		int32 FineSprayCount = 0;      // small streaks on the same cone: together a pale sheet
		double FineSpraySpeed = 0;
		int32 JetCount = 0;            // the column that rises as the hole closes, 0.12 s after
		double JetSpeed = 0;
	};
	FShape ShapeFor(double Mps, double AngleDeg);

	struct FRings
	{
		double Radius = 0;             // the hole the ball opens
		double Hollow = 0;             // the wider dip its splash leaves in the water: the waves start from it
		double Strength = 0;           // 0.3 (a ball trickling in) to 4.5 (a full shot)
		// (the drops falling back, each with a small ring of its own: how many, how far out, from when and for how long)
		int32 Drops = 0;
		double DropRadius = 0, DropStart = 0, DropLife = 0;
	};
	FRings RingsFor(double Mps, const FShape& Shape);

	// A drop thrown up at Speed, ElevationDeg above the water: how long till it's back, and how far off
	double FlightS(double Speed, double ElevationDeg);
	double RangeCm(double Speed, double ElevationDeg);

	// The water's height (cm) T seconds after a hollow HollowCm in radius opened in it, at OutCm.Num() places from its
	// middle out to FarCm
	void WaveAt(double T, double HollowCm, double FarCm, TArray<double>& OutCm);
}
