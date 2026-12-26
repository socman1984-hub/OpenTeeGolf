// The course's sounds as a round is played (the weather's own are FOTGRoundScene's): the club on the
// ball, the ball coming down and into the cup (recordings: OTGBallRecordings.h), into a tree, the
// flagstick and the water (made in code: OTGBallSounds.h), and birds singing on a dry day (the sky pack's recordings; without it, none).
// The ball's are worked out from its path, so a replay, an online player's shot and the range all have
// them, at the speed they're shown at. How loud each is: Settings > Game > Sound (otg::prefs).

#pragma once

#include "CoreMinimal.h"
#include "UObject/GCObject.h"
#include "Physics/OTGBallPhysics.h"
#include "Round/OTGBallSounds.h"

class AOTGRound;
class UAudioComponent;
class USoundAttenuation;
class USoundWaveProcedural;

struct FOTGRoundSounds
{
	AOTGRound* Round = nullptr;

	void Follow(const otg::ShotResult& Res, double T);          // (each frame of a flight, T seconds into it)
	void Splash(const FVector& At, double Mps);                 // (from the splash itself: FOTGRoundWaterFx::AddRipple)
	void Tick(float Dt);                                        // (the birds, and the clips that are over put away)
	void Stop();                                                // (as the round ends)
	void AddReferencedObjects(FReferenceCollector& Collector);
	void Test();                                                // (OTG.Sound.Test: every one in turn)

private:
	// What's heard along a path: worked out as it sets off (and again if a fast shot is corrected in the air)
	enum class EWhat : uint8 { Strike, Land, Knock, Cup };
	struct FCue { double T = 0; EWhat What = EWhat::Land; FVector At = FVector::ZeroVector; double Mps = 0; otg::sound::EGround Ground = otg::sound::EGround::Short; otg::sound::EObject Object = otg::sound::EObject::Leaves; };
	void Plan(const otg::ShotResult& Res);
	void PlayCue(const FCue& C);
	void Play(const otg::sound::Clip& Clip, const FVector& At, float Volume);
	void Birds(float Dt);
	USoundAttenuation* Around();
	float Near(const FVector& At) const;                        // (quieter further from the camera)
	bool Quiet() const;

	TArray<FCue> Cues;
	uint32 Planned = 0;          // (the path they're for)
	double LastT = 1e9;

	struct FPlaying { TObjectPtr<USoundWaveProcedural> Wave; TObjectPtr<UAudioComponent> Sound; double Until = 0; };
	TArray<FPlaying> Playing;
	TObjectPtr<USoundAttenuation> Surround;   // (a sound comes from its side; how loud is worked out here)

	double NextBird = 3;         // (seconds to the next call)
	int32 Bird = 0, BirdCalls = 0;
	FVector BirdWay = FVector::ForwardVector;
	float BirdFar = 1;
	TWeakObjectPtr<UAudioComponent> BirdSound;
};
