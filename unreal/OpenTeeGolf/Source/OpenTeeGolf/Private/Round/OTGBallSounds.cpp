// See OTGBallSounds.h. Two things make every one of these: "modes" - the few notes a struck thing rings
// at, each dying away in its own time (a driver's face rings high for a few hundredths of a second, a
// plastic cup knocks low and hollow) - and noise through a filter, for grass, sand, leaves and spray.

#include "Round/OTGBallSounds.h"

#include <algorithm>
#include <cmath>

namespace
{
	using otg::sound::Clip;
	using otg::sound::Rate;
	constexpr double Tau = 6.283185307179586;

	struct FDice
	{
		uint32_t S;
		explicit FDice(uint32_t Seed) : S(Seed * 2654435761u + 12345u) { for (int i = 0; i < 4; i++) Unit(); }
		double Unit() { S = S * 1664525u + 1013904223u; return double(S >> 8) / double(1 << 24); }
		double In(double A, double B) { return A + (B - A) * Unit(); }
		double White() { return Unit() * 2 - 1; }
	};

	double Clamp01(double X) { return std::min(1.0, std::max(0.0, X)); }

	Clip Silence(double Seconds) { return Clip(size_t(Seconds * Rate), 0.f); }

	// A note that dies away: Tail is the time to fall to a third
	void Mode(Clip& C, double At, double Hz, double Tail, double Amp)
	{
		const size_t From = size_t(At * Rate);
		for (size_t i = From; i < C.size(); i++)
		{
			const double T = double(i - From) / Rate;
			if (T > Tail * 9) break;
			// (0.2 ms to come up: a knock, not a click of the speaker)
			C[i] += float(Amp * std::min(1.0, T / 0.0002) * std::exp(-T / Tail) * std::sin(Tau * Hz * T));
		}
	}

	// Noise between two pitches: up in Rise, then dying away
	void Noise(Clip& C, FDice& D, double At, double LoHz, double HiHz, double Rise, double Tail, double Amp)
	{
		const size_t From = size_t(At * Rate);
		// (two gentle low passes and a high pass)
		const double KH = 1 - std::exp(-Tau * HiHz / Rate), KL = 1 - std::exp(-Tau * LoHz / Rate);
		double A = 0, B = 0, L = 0;
		// (as loud whatever its band: white noise has less in a narrow one)
		const double Even = 1.0 / std::sqrt(std::max(0.002, (HiHz - LoHz) / (Rate * 0.5)));
		for (size_t i = From; i < C.size(); i++)
		{
			const double T = double(i - From) / Rate;
			if (T > Rise + Tail * 9) break;
			A += (D.White() - A) * KH;
			B += (A - B) * KH;
			L += (B - L) * KL;
			const double Env = T < Rise ? T / Rise : std::exp(-(T - Rise) / Tail);
			C[i] += float((B - L) * Env * Amp * Even);
		}
	}

	// A low thump whose pitch falls as it dies: something soft and heavy (turf) pushed in
	void Thump(Clip& C, double At, double Hz, double Tail, double Amp)
	{
		const size_t From = size_t(At * Rate);
		double Ph = 0;
		for (size_t i = From; i < C.size(); i++)
		{
			const double T = double(i - From) / Rate;
			if (T > Tail * 9) break;
			Ph += Tau * Hz * (1 + 0.9 * std::exp(-T / 0.008)) / Rate;
			C[i] += float(Amp * std::min(1.0, T / 0.001) * std::exp(-T / Tail) * std::sin(Ph));
		}
	}

	// An air bubble in water: a note that climbs as the bubble nears the surface
	void Bubble(Clip& C, double At, double Hz, double Climb, double Tail, double Amp)
	{
		const size_t From = size_t(At * Rate);
		double Ph = 0;
		for (size_t i = From; i < C.size(); i++)
		{
			const double T = double(i - From) / Rate;
			if (T > Tail * 7) break;
			Ph += Tau * Hz * (1 + Climb * T / Tail) / Rate;
			C[i] += float(Amp * std::min(1.0, T / 0.002) * std::exp(-T / Tail) * std::sin(Ph));
		}
	}

	// Brought to a loudness (its peak), and its end faded so it never stops with a click
	Clip Finish(Clip C, double Peak)
	{
		float Top = 1e-6f;
		for (float S : C) Top = std::max(Top, std::fabs(S));
		const size_t Fade = std::min(C.size(), size_t(Rate / 100));
		for (size_t i = 0; i < C.size(); i++)
		{
			const size_t Left = C.size() - 1 - i;
			C[i] *= float(Peak) / Top * (Left < Fade ? float(Left) / float(Fade) : 1.f);
		}
		return C;
	}
}

namespace otg::sound
{
	Clip Strike(EClub Club, double BallMps, bool bSand, uint32_t Seed)
	{
		FDice D(Seed);
		// (how hard: a driver leaves at 75 m/s, a wedge at 40, a chip at 10)
		const double Hard = Clamp01(BallMps / 70.0);
		const double Tune = D.In(0.97, 1.03);
		if (Club == EClub::Putter)
		{
			// a soft "tock": a solid lump of metal, damped by the hands
			Clip C = Silence(0.16);
			const double P = Clamp01(BallMps / 8.0);
			Mode(C, 0, 1180 * Tune, 0.011, 0.8);
			Mode(C, 0, 2650 * Tune, 0.007, 0.35 + 0.3 * P);
			Mode(C, 0, 4300 * Tune, 0.004, 0.12 + 0.2 * P);
			Thump(C, 0, 210, 0.012, 0.4);
			Noise(C, D, 0, 1500, 7000, 0.0003, 0.0012, 0.12);
			return Finish(C, 0.28 + 0.3 * std::sqrt(P));
		}
		if (bSand)
		{
			// the club through sand under the ball: a thud and a rush of grains, and hardly a click
			Clip C = Silence(0.6);
			Thump(C, 0, 120, 0.026, 0.5);
			Noise(C, D, 0, 500, 3800, 0.006, 0.05, 1.0);
			Noise(C, D, 0.03, 1500, 7000, 0.03, 0.09, 0.35);
			Mode(C, 0, 2300 * Tune, 0.004, 0.12);
			return Finish(C, 0.35 + 0.35 * Hard);
		}
		if (Club == EClub::Driver)
		{
			// a hollow titanium head: a hard crack, the ring of its face, and the body's knock under it
			Clip C = Silence(0.4);
			Noise(C, D, 0, 900, 11000, 0.0002, 0.0026, 1.2);
			Mode(C, 0, 3350 * Tune, 0.022, 0.42);
			Mode(C, 0, 4270 * Tune, 0.030, 0.34);
			Mode(C, 0, 5630 * Tune, 0.017, 0.24);
			Mode(C, 0, 7150 * Tune, 0.010, 0.14);
			Mode(C, 0, 1240 * Tune, 0.008, 0.40);
			Thump(C, 0, 210, 0.014, 0.42);
			return Finish(C, 0.35 + 0.5 * Hard);
		}
		// an iron: a click, then the turf; a wedge's softer, with more of the turf
		const bool bWedge = Club == EClub::Wedge;
		Clip C = Silence(0.4);
		const double Click = (bWedge ? 0.55 : 1.0) * (0.45 + 0.55 * Hard);
		Noise(C, D, 0, 1200, 9000, 0.0002, 0.0022, 1.3 * Click);
		Mode(C, 0, 2150 * Tune, 0.009, 0.65 * Click);
		Mode(C, 0, 3900 * Tune, 0.008, 0.45 * Click);
		Mode(C, 0, 6100 * Tune, 0.005, 0.22 * Click);
		Thump(C, 0.0015, 150, 0.018, 0.42);
		Noise(C, D, 0.002, 180, bWedge ? 1500 : 1000, 0.003, 0.028, 0.75 + 0.3 * Hard);
		return Finish(C, 0.22 + 0.6 * Hard);
	}

	Clip Landing(EGround Ground, double DownMps, uint32_t Seed)
	{
		FDice D(Seed);
		const double Hard = Clamp01(DownMps / 28.0);   // (a drive comes down at 25-30 m/s; a hop at 3)
		const double Loud = std::pow(Hard, 0.7);
		Clip C = Silence(0.35);
		if (Ground == EGround::Hard)
		{
			// a ball on tarmac: a bright "tock"
			Mode(C, 0, 1480 * D.In(0.96, 1.04), 0.009, 0.8);
			Mode(C, 0, 3300 * D.In(0.96, 1.04), 0.005, 0.5);
			Noise(C, D, 0, 1500, 9000, 0.0002, 0.002, 0.3);
			Thump(C, 0, 240, 0.010, 0.4);
			return Finish(C, 0.12 + 0.6 * Loud);
		}
		if (Ground == EGround::Sand)
		{
			Thump(C, 0, 110, 0.018, 0.45);
			Noise(C, D, 0, 400, 3000, 0.002, 0.03, 0.9);
			Noise(C, D, 0.015, 1800, 7000, 0.015, 0.05, 0.25);
			return Finish(C, 0.06 + 0.5 * Loud);
		}
		const bool bLong = Ground == EGround::Long;
		Thump(C, 0, (bLong ? 115 : 145) * D.In(0.92, 1.08), bLong ? 0.016 : 0.022, 0.6);
		Noise(C, D, 0, 250, 1300, 0.001, 0.012, 1.1);
		// (the grass itself: next to nothing on a green, a rustle in the rough)
		Noise(C, D, 0.001, 1800, 7000, 0.003, bLong ? 0.045 : 0.012, bLong ? 0.40 : 0.16);
		return Finish(C, 0.05 + (bLong ? 0.45 : 0.6) * Loud);
	}

	Clip Knock(EObject Object, double Mps, uint32_t Seed)
	{
		FDice D(Seed);
		const double Hard = Clamp01(Mps / 30.0), Loud = std::sqrt(Hard);
		if (Object == EObject::Leaves)
		{
			// leaves: dozens of small ticks, thick at first
			Clip C = Silence(0.7);
			const int N = 26 + int(40 * Hard);
			for (int i = 0; i < N; i++)
			{
				const double U = D.Unit(), At = 0.42 * U * U;
				const double Lo = D.In(1400, 3800);
				Noise(C, D, At, Lo, Lo * 2.2, 0.001, D.In(0.003, 0.012), D.In(0.05, 0.3) * (1 - 0.6 * U));
			}
			Noise(C, D, 0, 1200, 6000, 0.02, 0.11, 0.09);
			return Finish(C, 0.10 + 0.3 * Loud);
		}
		if (Object == EObject::Pole)
		{
			// the flagstick: a thin tube that rings
			Clip C = Silence(0.6);
			const double T = D.In(0.98, 1.02);
			Mode(C, 0, 870 * T, 0.05, 0.5);
			Mode(C, 0, 2390 * T, 0.07, 0.4);
			Mode(C, 0, 4680 * T, 0.045, 0.2);
			Noise(C, D, 0, 2000, 9000, 0.0002, 0.0015, 0.25);
			return Finish(C, 0.15 + 0.45 * Loud);
		}
		// a trunk: a hollow "tok"; a wall or a rock: shorter and higher
		const bool bWood = Object == EObject::Wood;
		Clip C = Silence(0.3);
		const double T = D.In(0.9, 1.1);
		Mode(C, 0, (bWood ? 430 : 980) * T, bWood ? 0.020 : 0.008, 0.8);
		Mode(C, 0, (bWood ? 1010 : 2200) * T, bWood ? 0.012 : 0.006, 0.5);
		Mode(C, 0, (bWood ? 1890 : 4100) * T, bWood ? 0.007 : 0.004, 0.3);
		Noise(C, D, 0, 1000, 7000, 0.0002, 0.0018, 0.3);
		return Finish(C, 0.15 + 0.6 * Loud);
	}

	Clip Cup(uint32_t Seed)
	{
		FDice D(Seed);
		// the ball knocking round a plastic cup and settling: each knock softer and sooner than the last;
		// the hole itself (a tube 10 cm deep, open at the top) hums at about 700 Hz under them
		Clip C = Silence(0.9);
		double At = 0, Gap = D.In(0.085, 0.11), Amp = 1.0;
		for (int i = 0; i < 7; i++)
		{
			const double T = D.In(0.94, 1.06);
			Mode(C, At, 690, 0.020, 0.75 * Amp);
			Mode(C, At, 1350 * T, 0.014, 0.55 * Amp);
			Mode(C, At, 2480 * T, 0.008, 0.35 * Amp);
			Mode(C, At, 3900 * T, 0.004, 0.16 * Amp);
			Thump(C, At, 170, 0.014, 0.35 * Amp);
			Noise(C, D, At, 1500, 7000, 0.0002, 0.0015, 0.16 * Amp);
			At += Gap;
			Gap *= D.In(0.60, 0.78);
			Amp *= D.In(0.50, 0.68);
		}
		return Finish(C, 0.6);
	}

	Clip Splash(double Mps, uint32_t Seed)
	{
		FDice D(Seed);
		const double Hard = Clamp01(Mps / 25.0);
		Clip C = Silence(1.3);
		// the slap of the surface and the water thrown up
		Thump(C, 0, 130, 0.028, 0.5 + 0.3 * Hard);
		Noise(C, D, 0, 500, 5000, 0.004, 0.035 + 0.06 * Hard, 0.4 + 1.3 * Hard);
		Noise(C, D, 0.05, 1500, 7000, 0.05, 0.12 + 0.12 * Hard, 0.75 * Hard);
		// the hollow behind the ball closing: the "plop"
		const double Plop = 0.045 + 0.05 * Hard;
		Bubble(C, Plop, D.In(300, 370) * (1.25 - 0.4 * Hard), 0.35, 0.045, 0.75 - 0.3 * Hard);
		Bubble(C, Plop + 0.02, D.In(560, 700), 0.4, 0.030, 0.35);
		// and the drops falling back, each with its own small bubble
		const int N = 5 + int(26 * Hard);
		for (int i = 0; i < N; i++)
		{
			const double U = D.Unit();
			Bubble(C, 0.14 + 0.75 * U, D.In(900, 3200), 0.25, D.In(0.006, 0.016), D.In(0.05, 0.22) * (1 - 0.7 * U));
		}
		return Finish(C, 0.22 + 0.5 * std::sqrt(Hard));
	}
}
