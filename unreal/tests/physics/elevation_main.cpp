// The game's carry at elevation against Titleist's published rule (Steve Aoyama, Titleist golf ball R&D,
// "The Effect of Altitude on Golf Ball Performance"): the gain over sea level, in percent, is the elevation
// in feet times 0.00116 - 5.8% at 5,000 ft - and less than that for slower swings and shorter shots.
// Each shot is flown on a flat fairway with no wind at sea level and at each elevation, two ways: in the
// standard atmosphere (the air cools 6.5 C per km as it thins, pressure to match), which is what's held to
// the rule, and at the sea-level temperature through ShotOptions::altitudeM, the way the game sets a
// course's air when the weather has no measured pressure. The rule comes with no launch numbers, so it's a
// band, not a figure: a full shot with ordinary spin within a fifth of the rule's gain (0.3 points at
// least), a low-spin drive or a short wedge under the rule but over a third of it (thin air takes lift as
// well as drag, so a ball short of spin gains less). Built and run by elevation_check.mjs with MSVC; exits
// 1 when a carry is out of its band.

#include "Physics/OTGBallPhysics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace otg;

struct Flat : Course
{
	double HeightAt(double, double) const override { return 0; }
	V3 NormalAt(double, double) const override { return V3{ 0, 1, 0 }; }
	Surface SurfaceAt(double, double) const override { return Surface::Fairway; }
};

struct Club { const char* name; double mph, vla, rpm; bool onRule; };   // (onRule: held to the rule itself, else under it)

static double Carry(const Club& c, double tempC, double altitudeM, double pressureHpa)
{
	Flat course;
	Shot s;
	s.speedMph = c.mph; s.vla = c.vla; s.backSpin = c.rpm;
	ShotOptions o;
	o.tempC = tempC; o.humidity = 0; o.altitudeM = altitudeM; o.pressureHpa = pressureHpa;
	return SimulateShot(course, V3{ 0, 0, 0 }, s, o).carry * 1.0936133;
}

int main()
{
	const Club clubs[] = {
		// (full shots with ordinary spin: tour-average driver, 6 iron, 7 iron and pitching wedge, and a club golfer's drive)
		{ "driver 167", 167, 10.9, 2686, true },
		{ "driver 150", 150, 12.0, 3000, true },
		{ "6 iron", 132, 12.1, 5361, true },
		{ "7 iron", 120, 16.3, 7097, true },
		{ "pitching w", 102, 24.2, 9304, true },
		// (short of spin, or short: carry_main.cpp's low-spin drives, a slow drive and a part wedge)
		{ "low spin 150", 150, 12.5, 2335, false },
		{ "low spin 140", 140, 13.2, 2611, false },
		{ "driver 130", 130, 14.0, 2700, false },
		{ "wedge 75", 75, 30, 9000, false },
	};
	const double feet[] = { 1000, 2500, 5000, 7500 };
	const double SEA_C = 15, RULE = 0.00116;
	int bad = 0;
	std::printf("%-12s %6s | %7s %6s %6s %6s | %7s %6s\n", "shot", "feet", "carry", "gain%", "rule%", "diff", "sameT", "gain%");
	for (const Club& c : clubs)
	{
		const double sea = Carry(c, SEA_C, 0, 1013.25);
		std::printf("%-12s %6.0f | %7.1f\n", c.name, 0.0, sea);
		double last = 0;
		for (double ft : feet)
		{
			const double m = ft * 0.3048;
			const double isaC = SEA_C - 0.0065 * m, isaHpa = 1013.25 * std::pow(1 - 2.25577e-5 * m, 5.25588);
			const double std_ = Carry(c, isaC, 0, isaHpa), same = Carry(c, SEA_C, m, 0);
			const double gain = (std_ / sea - 1) * 100, gainSame = (same / sea - 1) * 100, rule = ft * RULE;
			const double band = std::max(0.3, 0.2 * rule);
			// On the rule, or under it but well over nothing; farther the higher it's hit; and the game's own
			// altitude (warmer, so thinner, than the standard air up there) carries a full shot farther still
			const bool ok = (c.onRule ? std::fabs(gain - rule) <= band && gainSame > gain : gain >= rule / 3 && gain <= rule && gainSame >= rule / 3)
				&& gain > last;
			if (!ok) bad++;
			last = gain;
			std::printf("%-12s %6.0f | %7.1f %6.2f %6.2f %+6.2f | %7.1f %6.2f%s\n", c.name, ft, std_, gain, rule, gain - rule, same, gainSame, ok ? "" : "  <-- off");
		}
	}
	std::printf(bad ? "\n%d out of the band\n" : "\nevery carry in its band\n", bad);
	return bad ? 1 : 0;
}
