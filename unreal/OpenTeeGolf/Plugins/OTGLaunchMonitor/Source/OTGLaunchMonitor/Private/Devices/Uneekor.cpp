// Uneekor's launch monitors, through the community Uneekor Connector.

#include "Devices/OTGLMDeviceKinds.h"

class FOTGUneekorDevice : public FOTGOpenConnectDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("uneekor");
		I.Name = TEXT("Uneekor");
		I.bExperimental = true;
		I.Steps = {
			TEXT("Run the free Uneekor Connector and connect your launch monitor in it, as its own instructions say."),
			FString::Printf(TEXT("In the connector, send to this PC (127.0.0.1 if it runs here), port %d."), Port),
			TEXT("Start the connection."),
		};
		I.Note = TEXT("Not yet tried with a real Uneekor. The connector is a community program, not supported by Uneekor.");
		I.ClubData = EOTGLMAbility::Unknown;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Sender() const override { return TEXT("the Uneekor Connector"); }
};
OTG_LAUNCH_MONITOR(FOTGUneekorDevice, 85)
