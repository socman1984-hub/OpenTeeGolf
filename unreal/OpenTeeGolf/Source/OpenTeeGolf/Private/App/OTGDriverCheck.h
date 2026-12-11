// An out-of-date graphics driver, said on the menu before it crashes the game.
//
// The engine warns on start (its own message box) about drivers it knows are broken - for NVIDIA, older
// than May 2024 (Engine/Config/BaseHardware.ini's DriverDenyList). A driver newer than that but still
// well behind the one the engine was tested with gets no warning, and can crash the game while it
// loads: the first start, the scenery downloading, on an RTX 2070 - gone with the driver updated
// (GitHub issue 3). This compares the installed NVIDIA driver with the engine's suggested one for the
// card (SuggestedDriverVersion / SuggestedDriverList, the same file) and the menu says so once per
// driver version (SOTGMainMenu::DriverWindow).
//
// Only NVIDIA: its version reads as one number (591.86) on both sides. AMD's and Intel's suggested
// versions aren't written the way their drivers report theirs, so those are left to the engine's box.
//
// Testing: -drivertest=<version> stands in for the installed driver's (any card).

#pragma once

#include "CoreMinimal.h"

namespace otg::driver
{
	struct FNotice
	{
		bool bOld = false;     // older than the engine suggests, and not said for this version yet
		FString Card;          // "NVIDIA GeForce RTX 2070"
		FString Installed;     // "546.33"
		FString Date;          // "12-6-2023" as the driver gives it, or empty
		FString Suggested;     // "591.86"
		FString Url;           // where the new one is
	};

	// What the menu shows (worked out once)
	const FNotice& Get();
	// Seen: not shown again until the driver's version changes
	void Dismiss();
}
