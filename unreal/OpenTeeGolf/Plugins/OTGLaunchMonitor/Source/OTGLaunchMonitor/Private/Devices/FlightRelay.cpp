// Any other device that speaks the Flight Relay Protocol, at an address the player types.

#include "Devices/OTGLMDeviceKinds.h"
#include "LaunchMonitor/OTGFrp.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

class FOTGFlightRelayDevice : public FOTGFrpDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("frp");
		I.Name = TEXT("Other (FRP)");
		I.Short = TEXT("launch monitor");
		I.Steps = {
			TEXT("Type the device's Flight Relay Protocol address (ws://...) and press Connect."),
		};
		I.bAddress = true;
		I.bCanDisconnect = true;
		return I;
	}
	virtual void Load() override
	{
		GConfig->GetString(OTGLMSection, TEXT("FrpUrl"), Url, GGameUserSettingsIni);
		FParse::Value(FCommandLine::Get(), TEXT("frp="), Url, false);
	}
	virtual void Save() const override { GConfig->SetString(OTGLMSection, TEXT("FrpUrl"), *Url, GGameUserSettingsIni); }
	virtual FString GetAddress() const override { return Url; }
	virtual void SetAddress(const FString& Address) override { Url = Address; }
	virtual void Start() override
	{
		OTGBridgeLogOpen();
		OTGBridgeLog(FString::Printf(TEXT("FRP device at %s, club %s, %s"), *Url, *Player->Club, *Player->Handed));
		Connect(Url, TEXT("frp"));
		Run();
	}

	FString Url = TEXT("ws://127.0.0.1:5880/frp");
};
OTG_LAUNCH_MONITOR(FOTGFlightRelayDevice, 90)
