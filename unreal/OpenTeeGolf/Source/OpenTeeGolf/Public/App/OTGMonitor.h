// Which monitor the course shows on (Settings > Game > Display > Monitor): the one it was last on, or
// one picked - a projector, say - which it goes back to at every start, even after a start without it.

#pragma once

#include "CoreMinimal.h"

struct FDisplayMetrics;

namespace otg::monitor
{
	// The monitors to pick from: "last" (wherever it was last), then each one's ID (Labels: how each
	// reads; the one picked too when it isn't connected now)
	TArray<FString> Choices(TArray<FString>& Labels);
	// The one picked ("last" when none is)
	FString Chosen();
	// Picks one, and moves the game there now, at its size if the game was at the old one's
	void Choose(const FString& Id);
	// As the game starts: over to the one picked, if the engine opened it on another
	void AtStart();
	// Where the course is now, in M's list (the main one when it isn't known; -1: no monitors)
	int32 Current(const FDisplayMetrics& M);
	// How a monitor reads in a list: "2: name, 1920 x 1080", and "(main)" on the main one
	FString Label(const FDisplayMetrics& M, int32 Index);
	// The current one's own size (zero when it isn't known)
	FIntPoint CurrentSize();
}
