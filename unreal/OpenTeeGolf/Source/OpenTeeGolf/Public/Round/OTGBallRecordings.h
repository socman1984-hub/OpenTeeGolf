// The ball's sounds from real recordings (BallSounds/*.wav, cut by unreal/make_ball_sounds.py; NOTICE.md
// says whose they are): driver, iron, wedge, bunker, putter; grass, rough, sand, hard; cup. Several of
// each, and never the same one twice running.

#pragma once

#include "CoreMinimal.h"
#include "Round/OTGBallSounds.h"

namespace otg::sound
{
	void LoadRecordings();   // (once, behind the loading screen, so the first shot doesn't wait for them)

	// One of a kind, at a loudness (0 to 1). Hard, 0 to 1: a gentle hit is duller as well as quieter.
	// Empty when there are none (the made sounds stand in: OTGBallSounds.h)
	Clip Recorded(const TCHAR* Kind, double Loud, double Hard);

	// The recording for a hit, or the made sound without one
	Clip StrikeClip(EClub Club, double BallMps, bool bSand, uint32 Seed);
	Clip LandingClip(EGround Ground, double DownMps, uint32 Seed);
	Clip CupClip(uint32 Seed);
}
