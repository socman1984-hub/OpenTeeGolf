// The Garmin R50, through the community KG2L Universal R50 Connector
// (github.com/chrisk8635/R50-Universal-Downloads).

#include "Devices/OTGLMDeviceKinds.h"

class FOTGR50Device : public FOTGOpenConnectDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("r50");
		I.Name = TEXT("Garmin R50");
		I.bExperimental = true;
		if (Port == 921)
		{
			I.Steps = {
				TEXT("Install the KG2L Universal R50 Connector on this PC, with the simulator program its instructions ask for. Keep that simulator closed."),
				TEXT("Put this PC on the same network as the R50, or on the R50's Wi-Fi hotspot."),
				TEXT("On the R50, choose Connect and pick the simulator the connector's instructions name."),
				TEXT("In the connector, choose its muni mode, point it at the program its instructions name, and press Start connector."),
			};
			I.Note = TEXT("Not yet tried with a real R50. The connector is an unofficial, unsigned program, not supported by Garmin, and an update of the R50 or of that simulator can stop it working.");
		}
		else I.Note = FString::Printf(TEXT("The R50 Connector's muni mode only sends to port 921, and this game is listening on port %d: start the game without -ocport to use a Garmin R50."), Port);
		I.Link = TEXT("https://github.com/chrisk8635/R50-Universal-Downloads");
		I.LinkText = TEXT("Get the R50 Connector");
		I.ClubData = EOTGLMAbility::Yes;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Sender() const override { return TEXT("the R50 Connector"); }
};
OTG_LAUNCH_MONITOR(FOTGR50Device, 80)
