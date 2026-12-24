// The Garmin Approach R10, through the tenover-frp bridge program (github.com/divotmaker/10over).

#include "Devices/OTGLMDeviceKinds.h"
#include "LaunchMonitor/OTGFrp.h"

class FOTGR10Device : public FOTGBridgeDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("r10");
		I.Name = TEXT("Garmin R10");
		I.Steps = {
			TEXT("Turn the R10 on and pair it in Windows Bluetooth settings."),
			TEXT("Wait here: the game finds it by itself."),
		};
		I.bCanDisconnect = true;
		I.ClubData = EOTGLMAbility::Yes;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Source() const override { return TEXT("r10"); }
	virtual FOTGBridgeProgram Program() const override { return { TEXT("Garmin R10"), TEXT("tenover-frp-windows-x86_64.exe"), TEXT("tenover-frp-linux-x86_64") }; }
};
OTG_LAUNCH_MONITOR(FOTGR10Device, 30)
