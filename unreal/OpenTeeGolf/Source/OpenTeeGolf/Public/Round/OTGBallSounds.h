// The ball's sounds, made in code (no recordings, nothing to license): the club on the ball, the ball
// coming down on grass, sand or a path, off a tree or the flagstick, into the cup and into the water.
// Each is a short mono clip, worked out from how hard the ball was hit or came down, and a little
// different every time (Seed). Nothing here needs the engine; FOTGRoundSounds plays them. The club, the
// landing and the cup are heard from recordings now (OTGBallRecordings.h): these stand in without them.

#pragma once

#include <cstdint>
#include <vector>

namespace otg::sound
{
	constexpr int Rate = 48000;

	enum class EClub : uint8_t { Driver, Iron, Wedge, Putter };
	enum class EGround : uint8_t { Short, Long, Sand, Hard };         // (green to fairway; the rough; sand; a cart path)
	enum class EObject : uint8_t { Leaves, Wood, Pole, Solid };       // (branches and bushes; a trunk; the flagstick; a building or a rock)

	using Clip = std::vector<float>;   // (-1 to 1)

	Clip Strike(EClub Club, double BallMps, bool bSand, uint32_t Seed);
	Clip Landing(EGround Ground, double DownMps, uint32_t Seed);
	Clip Knock(EObject Object, double Mps, uint32_t Seed);
	Clip Cup(uint32_t Seed);
	Clip Splash(double Mps, uint32_t Seed);
}
