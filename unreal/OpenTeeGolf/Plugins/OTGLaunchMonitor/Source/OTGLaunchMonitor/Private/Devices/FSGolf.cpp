// FS Golf (FlightScope's own program), or any other program that speaks OpenConnect.

#include "Devices/OTGLMDeviceKinds.h"

class FOTGFSGolfDevice : public FOTGOpenConnectDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("fsgolf");
		I.Name = TEXT("FS Golf (OpenConnect)");
		I.Short = TEXT("launch monitor");
		I.Steps = {
			TEXT("Connect your launch monitor to FS Golf."),
			FString::Printf(TEXT("In FS Golf, connect to this PC (OpenConnect, port %d)."), Port),
		};
		I.ClubData = EOTGLMAbility::Unknown;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Sender() const override { return TEXT("FS Golf"); }
};
OTG_LAUNCH_MONITOR(FOTGFSGolfDevice, 10)
