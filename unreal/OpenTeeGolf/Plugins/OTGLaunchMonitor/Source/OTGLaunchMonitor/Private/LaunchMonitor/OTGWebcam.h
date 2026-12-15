// A webcam for the swing replay (any launch monitor): the camera's pictures read on a thread of its
// own through Windows Media Foundation, kept as JPEG for the last 8 seconds, so the subsystem can cut a
// clip round each shot (as it does from the Mevo+ camera, OTGMevoVideo.h). Windows only: elsewhere it
// lists no cameras and never has a picture.

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "HAL/Runnable.h"
#include "HAL/ThreadSafeBool.h"
#include <atomic>

class FRunnableThread;
class IImageWrapperModule;

class FOTGWebcam : public FRunnable
{
public:
	// The cameras plugged in: each one's ID (Windows' symbolic link) and name
	struct FCamera { FString Id, Name; };
	static TArray<FCamera> List();

	explicit FOTGWebcam(const FString& InId);   // (on the game thread: loads the JPEG coder)
	virtual ~FOTGWebcam() override;
	void Start();
	void Shutdown();                            // (waits for the thread)

	bool HasPictures() const { return Serial > 0; }
	FString GetError() const;
	// The pictures (as JPEG) from the last few seconds between From and To (FPlatformTime::Seconds)
	void Recent(double From, double To, TArray<TArray<uint8>>& OutJpegs, TArray<double>& OutAt) const;

private:
	virtual uint32 Run() override;
	virtual void Stop() override { bRunning = false; }
	void SetError(const FString& E);
	void Picture(const uint8* Top, int32 Pitch, int32 W, int32 H);   // (BGRA rows from the top, Pitch bytes apart - may be negative)

	FString Id;
	IImageWrapperModule* Images = nullptr;
	FRunnableThread* Thread = nullptr;
	FThreadSafeBool bRunning = true;
	mutable FCriticalSection Lock;
	struct FKept { double At = 0; TArray<uint8> Jpeg; };
	TArray<FKept> Kept;
	std::atomic<int32> Serial { 0 };
	FString Error;
};
