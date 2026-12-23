// How shots stop on a green: wedges and irons onto a level and a sloped green (stimp 11), with how far past
// the pitch mark each hops and where it rests. Holds them to what the landing is tuned for: every shot hops
// forward off its first bounce; about 8,000 rpm checks close to its mark; 10,000 and up spins back; and more
// spin never runs out farther. Built and run by green_check.mjs with MSVC; exits 1 when one's off.

#include "Physics/OTGBallPhysics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace otg;

// Fairway up to `from`, then a green rising at `slope` (toward the player when positive)
struct GreenAhead : Course
{
	double slope = 0, from = 0;
	double HeightAt(double, double z) const override { return z > from ? slope * (z - from) : 0; }
	V3 NormalAt(double, double z) const override
	{
		const double s = z > from ? slope : 0, l = std::sqrt(1 + s * s);
		return V3{ 0, 1 / l, -s / l };
	}
	Surface SurfaceAt(double, double z) const override { return z > from ? Surface::Green : Surface::Fairway; }
};

struct Stop { double hopFt, restFt; };

static Stop Land(double mph, double vla, double rpm, double slope)
{
	GreenAhead c;
	Shot s;
	s.speedMph = mph; s.vla = vla; s.backSpin = rpm;
	ShotOptions o;
	o.stimp = 11;
	c.from = SimulateShot(c, V3{ 0, 0, 0 }, s, o).carry - 10;
	c.slope = slope;
	const ShotResult r = SimulateShot(c, V3{ 0, 0, 0 }, s, o);
	double far = r.carryPoint.z;
	for (const PathPoint& p : r.points) if (p.t >= r.carryPoint.t) far = std::max(far, p.z);
	const double ft = 3.2808399;
	return { (far - r.carryPoint.z) * ft, (r.rest.z - r.carryPoint.z) * ft };
}

int main()
{
	int bad = 0;
	auto check = [&bad](bool ok) { if (!ok) bad++; return ok ? "" : "  <-- off"; };
	std::printf("feet from the pitch mark        level: hop   rest | 4%% toward you: hop   rest\n");
	const struct { const char* name; double mph, vla; } clubs[] = { { "7 iron", 120, 16.3 }, { "9 iron", 109, 20.4 }, { "gap wedge", 92, 27 }, { "lob wedge", 72, 33 } };
	for (const auto& c : clubs)
	{
		double last = 1e9;
		for (double rpm = 5000; rpm <= 11000; rpm += 1000)
		{
			const Stop flat = Land(c.mph, c.vla, rpm, 0), up = Land(c.mph, c.vla, rpm, 0.04);
			bool ok = flat.hopFt > 0.5 && up.hopFt > 0.3 && flat.restFt <= last + 0.05;
			if (rpm == 8000) ok = ok && flat.restFt > 0 && flat.restFt < 4 && up.restFt > -3;
			if (rpm >= 10000 && c.vla >= 27) ok = ok && flat.restFt < 0 && up.restFt < flat.restFt && up.restFt > -20;
			last = flat.restFt;
			std::printf("%-10s %6.0f rpm %17.1f %6.1f | %18.1f %6.1f%s\n", c.name, rpm, flat.hopFt, flat.restFt, up.hopFt, up.restFt, check(ok));
		}
	}
	std::printf(bad ? "\n%d off\n" : "\nevery shot stops as tuned\n", bad);
	return bad ? 1 : 0;
}
