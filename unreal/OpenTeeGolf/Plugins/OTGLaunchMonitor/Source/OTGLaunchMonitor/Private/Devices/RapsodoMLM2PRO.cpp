// The Rapsodo MLM2PRO, through the community MLM2PRO Connector.

#include "Devices/OTGLMDeviceKinds.h"

class FOTGRapsodoDevice : public FOTGOpenConnectDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("rapsodo");
		I.Name = TEXT("Rapsodo MLM2PRO");
		I.Steps = {
			TEXT("Run the free MLM2PRO Connector and set it up as its own instructions say, with the authorisation in the Rapsodo app."),
			FString::Printf(TEXT("In the Connector's settings, send to this PC (127.0.0.1 if it runs here), port %d."), Port),
			TEXT("Connect the MLM2PRO: its light goes steady red."),
		};
		I.Note = TEXT("The authorisation in the Rapsodo app expires: redo it when the Connector says so.");
		I.ClubData = EOTGLMAbility::Yes;
		I.Putts = EOTGLMAbility::No;
		return I;
	}
	virtual FString Sender() const override { return TEXT("the MLM2PRO Connector"); }
};
OTG_LAUNCH_MONITOR(FOTGRapsodoDevice, 60)
