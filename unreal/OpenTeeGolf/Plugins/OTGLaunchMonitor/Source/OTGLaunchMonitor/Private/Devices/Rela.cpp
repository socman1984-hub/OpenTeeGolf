// rēlā (docs.rela.golf): a connector for many launch monitors.

#include "Devices/OTGLMDeviceKinds.h"

class FOTGRelaDevice : public FOTGOpenConnectDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("rela");
		I.Name = TEXT("rēlā");
		I.Short = TEXT("launch monitor");
		I.Steps = {
			TEXT("Connect your launch monitor in rēlā."),
			FString::Printf(TEXT("In rēlā's Settings > Simulator Connection, set the host to this PC (127.0.0.1 if rēlā runs here) and the port to %d."), Port),
			TEXT("Start the connection."),
		};
		I.Link = TEXT("https://docs.rela.golf");
		I.LinkText = TEXT("rēlā's instructions");
		I.ClubData = EOTGLMAbility::Unknown;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Sender() const override { return TEXT("rēlā"); }
};
OTG_LAUNCH_MONITOR(FOTGRelaDevice, 50)
