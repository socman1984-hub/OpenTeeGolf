#include "App/OTGAudioDevices.h"

#include "App/OTGPrefs.h"
#include "AudioCaptureCore.h"
#include "AudioDevice.h"
#include "AudioMixer.h"
#include "AudioMixerDevice.h"
#include "AudioThread.h"
#include "Engine/Engine.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGAudio, Log, All);

namespace otg::audio
{
	TArray<FDevice> Microphones()
	{
		Audio::FAudioCapture Capture;
		TArray<Audio::FCaptureDeviceInfo> Found;
		Capture.GetCaptureDevicesAvailable(Found);
		Audio::FCaptureDeviceInfo Def;
		const bool bDef = Capture.GetCaptureDeviceInfo(Def);   // (no index: Windows' default)
		TArray<FDevice> Out;
		for (const Audio::FCaptureDeviceInfo& I : Found)
		{
			if (I.DeviceName.IsEmpty() || Out.ContainsByPredicate([&](const FDevice& D) { return D.Name == I.DeviceName; })) continue;
			Out.Add({ I.DeviceName, I.DeviceName, bDef && I.DeviceId == Def.DeviceId });
		}
		return Out;
	}

	int32 MicrophoneIndex(FString& Name)
	{
		const FString Want = otg::prefs::Microphone();
		Audio::FAudioCapture Capture;
		TArray<Audio::FCaptureDeviceInfo> Found;
		Capture.GetCaptureDevicesAvailable(Found);
		if (!Want.IsEmpty())
			for (int32 i = 0; i < Found.Num(); ++i)
				if (Found[i].DeviceName == Want) { Name = Want; return i; }
		Audio::FCaptureDeviceInfo Def;
		Name = Capture.GetCaptureDeviceInfo(Def) ? Def.DeviceName : FString();
		if (!Want.IsEmpty()) UE_LOG(LogOTGAudio, Warning, TEXT("The microphone chosen (%s) isn't there: Windows' default (%s) instead"), *Want, *Name);
		return INDEX_NONE;
	}

	namespace
	{
		// (the game's audio mixer's link to Windows: only on the audio thread)
		Audio::IAudioMixerPlatformInterface* Mixer()
		{
			FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
			// (every audio device is the mixer's in this engine)
			return Dev ? static_cast<Audio::FMixerDevice*>(Dev)->GetAudioMixerPlatform() : nullptr;
		}
		TArray<FDevice> OutputsNow(Audio::IAudioMixerPlatformInterface* P, FString& Current)
		{
			TArray<FDevice> Out;
			Current = P->GetPlatformDeviceInfo().DeviceId;
			TArray<Audio::FAudioPlatformDeviceInfo> All;
			if (Audio::IAudioPlatformDeviceInfoCache* Cache = P->GetDeviceInfoCache()) All = Cache->GetAllActiveOutputDevices();
			else
			{
				uint32 N = 0;
				P->GetNumOutputDevices(N);
				for (uint32 i = 0; i < N; ++i)
				{
					Audio::FAudioPlatformDeviceInfo I;
					if (P->GetOutputDeviceInfo(i, I)) All.Add(I);
				}
			}
			for (const Audio::FAudioPlatformDeviceInfo& I : All)
				if (!I.DeviceId.IsEmpty()) Out.Add({ I.DeviceId, I.Name, I.bIsSystemDefault != 0 });
			return Out;
		}
	}

	void ListSpeakers(TFunction<void(const TArray<FDevice>&, const FString&)> Done)
	{
		FAudioThread::RunCommandOnAudioThread([Done = MoveTemp(Done)]() mutable {
			TArray<FDevice> Out;
			FString Current;
			if (Audio::IAudioMixerPlatformInterface* P = Mixer()) Out = OutputsNow(P, Current);
			FAudioThread::RunCommandOnGameThread([Done = MoveTemp(Done), Out = MoveTemp(Out), Current]() { Done(Out, Current); });
		});
	}

	void UseSpeakers(const FString& Id)
	{
		FAudioThread::RunCommandOnAudioThread([Id]() {
			Audio::IAudioMixerPlatformInterface* P = Mixer();
			if (!P) return;
			const bool bOk = P->RequestDeviceSwap(Id, /*force*/ false, TEXT("Big Splash Golf: Settings > Sound"));
			UE_LOG(LogOTGAudio, Display, TEXT("Speakers: %s%s"), Id.IsEmpty() ? TEXT("Windows' default") : *Id, bOk ? TEXT("") : TEXT(" (refused)"));
		});
	}

	void ApplySpeakers()
	{
		const FString Want = otg::prefs::Speakers();
		if (Want.IsEmpty()) return;   // (the game starts on Windows' default anyway)
		FAudioThread::RunCommandOnAudioThread([Want]() {
			Audio::IAudioMixerPlatformInterface* P = Mixer();
			if (!P) return;
			FString Current;
			const TArray<FDevice> All = OutputsNow(P, Current);
			if (Current == Want) return;
			// (unplugged since it was chosen: Windows' default, the choice kept for when it's back)
			if (!All.ContainsByPredicate([&](const FDevice& D) { return D.Id == Want; }))
			{
				UE_LOG(LogOTGAudio, Warning, TEXT("The speakers chosen aren't there: Windows' default instead"));
				return;
			}
			P->RequestDeviceSwap(Want, /*force*/ false, TEXT("Big Splash Golf: the speakers chosen"));
		});
	}
}
