// The round's camera: an ordinary one whose whole picture can be slid sideways (a lens shift), so the ball
// on the screen lines up with a real one that isn't hit from the middle of it (otg::prefs::BallOffset). The
// view isn't turned: the line to the target stays straight ahead of the ball. The engine's own projection
// and everything worked out from it (a click on the ground, the tags over the flag and the ball) follow it.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "OTGRoundCamera.generated.h"

UCLASS()
class OPENTEEGOLF_API UOTGRoundCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	// How far right of the screen's middle the picture's own middle shows, a share of its width (-0.5 to 0.5)
	double Shift = 0;

	virtual void GetCameraView(float Dt, FMinimalViewInfo& View) override
	{
		Super::GetCameraView(Dt, View);
		// (the engine's is in half widths, and the other way: more of the right shown, the middle further left)
		View.OffCenterProjectionOffset.X -= Shift * 2.0;
	}
};

UCLASS()
class OPENTEEGOLF_API AOTGRoundCamera : public ACameraActor
{
	GENERATED_BODY()

public:
	AOTGRoundCamera(const FObjectInitializer& Init = FObjectInitializer::Get())
		: Super(Init.SetDefaultSubobjectClass<UOTGRoundCameraComponent>(TEXT("CameraComponent"))) {}
};
