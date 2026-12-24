// The ProTee VX, through the community VX Connector (github.com/zonkey-acoustic/vx-connector),
// which relays ProTee Labs' shots.

#include "Devices/OTGLMDeviceKinds.h"

class FOTGProTeeDevice : public FOTGOpenConnectDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("protee");
		I.Name = TEXT("ProTee VX");
		I.bExperimental = true;
		if (Port == 921)
		{
			I.Steps = {
				TEXT("Run VX Connector on this PC. Right-click its tray icon and choose Switch to OpenAPI Compatible."),
				TEXT("In ProTee Labs, under Game Options, set Game to the one VX Connector's instructions name, and click Connect. Dismiss the warning that OpenAPI is no longer supported."),
				TEXT("The tray icon turns green when both are connected."),
			};
			I.Note = TEXT("Not yet tried with a real VX. VX Connector is an unofficial program, not supported by ProTee, and a ProTee Labs update can stop it working.");
		}
		else I.Note = FString::Printf(TEXT("VX Connector only sends to port 921, and this game is listening on port %d: start the game without -ocport to use a ProTee VX."), Port);
		I.Link = TEXT("https://github.com/zonkey-acoustic/vx-connector");
		I.LinkText = TEXT("Get VX Connector");
		I.ClubData = EOTGLMAbility::Yes;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Sender() const override { return TEXT("VX Connector"); }
};
OTG_LAUNCH_MONITOR(FOTGProTeeDevice, 70)
