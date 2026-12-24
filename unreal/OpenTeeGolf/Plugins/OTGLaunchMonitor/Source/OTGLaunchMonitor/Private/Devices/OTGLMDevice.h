// One launch monitor the player can choose. Each has a file of its own in this folder: its name, how
// to set it up, its settings and its connection. The subsystem (OTGLaunchMonitorSubsystem.h) runs the
// chosen one through this class, and the launch monitor page draws itself from Info() - neither names
// a device.
//
// To add one: a new .cpp here with a class made from one of the kinds in OTGLMDeviceKinds.h (a program
// that sends to the OpenConnect listener, a Flight Relay Protocol address, a bridge program the game
// runs) or straight from FOTGLMDevice, and OTG_LAUNCH_MONITOR at the end of it. Nothing else changes.

#pragma once

#include "CoreMinimal.h"
#include "LaunchMonitor/OTGLMOutbox.h"
#include "LaunchMonitor/OTGLaunchMonitorTypes.h"

// What the game says about the player, for every device
struct FOTGLMPlayer
{
	FString Club = TEXT("DR"), Handed = TEXT("RH");
	double DistanceYd = 0;
	bool bTurn = false;           // (their turn to hit)
	// full, chipping or putting: from the club and the distance (server.js mevoMode)
	FString Mode() const;
};

// The settings' section in GameUserSettings.ini (every device's, side by side)
extern const TCHAR* OTGLMSection;

class FOTGLMDevice
{
public:
	virtual ~FOTGLMDevice() {}

	// What the player reads about it, and what it can do. Port: the OpenConnect listener's
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const = 0;

	// ---- its settings (kept whether or not it's the chosen one)
	virtual void Load() {}                                   // (the saved ones, then the command line's)
	virtual void Save() const {}
	virtual FString GetAddress() const { return FString(); } // (Info().bAddress)
	virtual void SetAddress(const FString& Address) {}
	virtual double Get(const FString& Key) const { return 0; }
	virtual void Set(const TMap<FString, double>& Values) {} // (taking effect at once if it's running)

	// ---- the connection. Start is only called stopped
	virtual void Start() {}
	virtual void Stop() { Out = MakeShared<FOTGLMOutbox>(); }
	virtual void Tick(double Now) {}
	virtual void PlayerChanged() {}                          // (Player has: another club, distance or hand)
	virtual void TurnChanged() {}                            // (Player.bTurn has)
	// Its status, in S. Listener: the OpenConnect listener's
	virtual void Fill(FOTGLaunchMonitorStatus& S, const FOTGLMDeviceState& Listener, int32 Port) const = 0;

	// ---- its camera (Info().Camera is Yes)
	virtual void SetCamera(bool bOn) {}
	virtual bool HasPictures() const { return false; }
	virtual FString CameraText(bool bLiveView) const { return FString(); } // (why there's no picture yet)
	virtual bool TakeFrame(int32& InOutSerial, TArray64<uint8>& OutBgra, int32& OutW, int32& OutH) { return false; }
	virtual void Recent(double From, double To, TArray<TArray<uint8>>& OutJpegs, TArray<double>& OutAt) const {}

	const FOTGLMPlayer* Player = nullptr;                    // (the subsystem's; set before anything else)
	TSharedRef<FOTGLMOutbox> Out = MakeShared<FOTGLMOutbox>(); // (its shots and state; a new one each start)
};

// The devices there are, made afresh, in the order the page lists them
TArray<TSharedRef<FOTGLMDevice>> OTGMakeLaunchMonitors();

struct FOTGLMRegister
{
	FOTGLMRegister(int32 Order, TFunction<TSharedRef<FOTGLMDevice>()> Make);
};
// Order: its place in the page's list
#define OTG_LAUNCH_MONITOR(Class, Order) static FOTGLMRegister Register##Class(Order, []() -> TSharedRef<FOTGLMDevice> { return MakeShared<Class>(); });
