// Square Golf Omni and Home, through the allsquare-frp bridge program (github.com/divotmaker/allsquare).

#include "Devices/OTGLMDeviceKinds.h"
#include "LaunchMonitor/OTGFrp.h"

class FOTGSquareDevice : public FOTGBridgeDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("square");
		I.Name = TEXT("Square Golf");
		I.Steps = {
			TEXT("Turn the Square Golf on."),
			TEXT("Wait here: the game finds it over Bluetooth by itself."),
		};
		I.bCanDisconnect = true;
		I.ClubData = EOTGLMAbility::Unknown;
		I.Putts = EOTGLMAbility::Yes;
		return I;
	}
	virtual FString Source() const override { return TEXT("square"); }
	virtual FOTGBridgeProgram Program() const override { return { TEXT("Square Golf"), TEXT("allsquare-frp-windows-x86_64.exe"), TEXT("allsquare-frp-linux-x86_64") }; }
	// The bridge's club until the game names one over FRP (its own codes)
	virtual TArray<FString> Args() const override
	{
		static const TMap<FString, FString> Clubs = {
			{ TEXT("DR"), TEXT("driver") }, { TEXT("W3"), TEXT("3w") }, { TEXT("W5"), TEXT("3w") }, { TEXT("H4"), TEXT("3h") }, { TEXT("I4"), TEXT("4i") },
			{ TEXT("I5"), TEXT("5i") }, { TEXT("I6"), TEXT("6i") }, { TEXT("I7"), TEXT("7i") }, { TEXT("I8"), TEXT("8i") }, { TEXT("I9"), TEXT("9i") },
			{ TEXT("PW"), TEXT("pw") }, { TEXT("GW"), TEXT("gw") }, { TEXT("SW"), TEXT("sw") }, { TEXT("LW"), TEXT("lw") }, { TEXT("PT"), TEXT("putter") },
			{ TEXT("MD"), TEXT("driver") }, { TEXT("W4"), TEXT("3w") }, { TEXT("W7"), TEXT("3w") }, { TEXT("W9"), TEXT("3w") }, { TEXT("H2"), TEXT("3h") },
			{ TEXT("H3"), TEXT("3h") }, { TEXT("H5"), TEXT("3h") }, { TEXT("H6"), TEXT("3h") }, { TEXT("H7"), TEXT("3h") }, { TEXT("I2"), TEXT("4i") },
			{ TEXT("I3"), TEXT("4i") }, { TEXT("AW"), TEXT("gw") },
		};
		const FString* C = Clubs.Find(Player->Club);
		return { C ? *C : FString(TEXT("driver")) };
	}
};
OTG_LAUNCH_MONITOR(FOTGSquareDevice, 40)
