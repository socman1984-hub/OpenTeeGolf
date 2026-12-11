// The computer's sound devices: the microphones (the caddie listens on the one chosen) and the
// speakers or headphones the game plays through. The choices are kept in otg::prefs (Microphone,
// Speakers); Settings > Sound and the Caddie page pick them.

#pragma once

#include "CoreMinimal.h"

namespace otg::audio
{
	struct FDevice
	{
		FString Id;        // (speakers: Windows' id for them; microphones: their name, which is what's kept)
		FString Name;
		bool bDefault = false;
	};

	// The microphones there are now
	OPENTEEGOLF_API TArray<FDevice> Microphones();
	// The microphone to open: the index the engine's capture takes for the chosen one, or -1 (Windows'
	// default) when none is chosen or it isn't plugged in; its name in Name
	OPENTEEGOLF_API int32 MicrophoneIndex(FString& Name);

	// The speakers there are, and the id of the one playing now: worked out on the audio thread, the
	// answer on the game thread
	OPENTEEGOLF_API void ListSpeakers(TFunction<void(const TArray<FDevice>&, const FString& Current)> Done);
	// The game's sound moved to these speakers ("" Windows' default)
	OPENTEEGOLF_API void UseSpeakers(const FString& Id);
	// The speakers chosen in Settings, if they aren't the ones playing (as the game starts)
	OPENTEEGOLF_API void ApplySpeakers();
}
