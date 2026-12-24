// The game mode for every level (DefaultEngine.ini GlobalDefaultGameMode). Anywhere but a course's
// level it shows the menu (UI/Menus/SOTGMainMenu.h). In a course's level
// (the course the course subsystem opened, UOTGCourseSubsystem::Current) it starts a round
// (AOTGRound) on hole 1, or the hole -hole=<n> names. No pawn: the round moves its own camera.
//
// AOTGPlayerController: the keys. Left / Right (or A / D) aim, Up / Down (W / S) change club, Space
// a test shot, Enter skip the flight or go on to the next hole, Tab the scorecard, Backspace a
// mulligan. Console: OTG.Shot <name> saves a screenshot (with the HUD) in Saved/Screenshots.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "OTGGameMode.generated.h"

class AOTGRound;

UCLASS()
class OPENTEEGOLF_API AOTGGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AOTGGameMode();
	virtual void StartPlay() override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void ShowMenu();
	TSharedPtr<class SOTGMainMenu> Menu;
};

UCLASS()
class OPENTEEGOLF_API AOTGPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AOTGPlayerController();
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float Dt) override;

private:
	AOTGRound* Round();
	TWeakObjectPtr<AOTGRound> Cached;
	TArray<FKey> HeldAimLeft, HeldAimRight, HeldFast;   // (the held keys, as the player has them: OTGKeys.h)
	TArray<FKey> HeldTalk;       // (the caddie listens while one is down)
	bool bTalkDown = false;
	// The gamepad (its add-on: OTGAddOns.h): the sticks as they are, without the engine's dead zone
	bool bPad = false;
	double PadAxis(const FKey& Key) const;
	void StickTest(float Dt);    // (testing: -sticktest)
	double StickTestT = 0, StickTestAt = -1;
	int32 StickTestStep = 0;
};
