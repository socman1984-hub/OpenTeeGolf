// The ways a launch monitor usually reaches the game, for the devices in this folder to be made from.

#pragma once

#include "Devices/OTGLMDevice.h"

class FOTGFrpController;
class FOTGBridgeProcess;
struct FOTGBridgeProgram;

// Another program sends the shots to the OpenConnect listener (which always runs: the subsystem's).
// There's nothing to start or stop here
class FOTGOpenConnectDevice : public FOTGLMDevice
{
public:
	virtual void Fill(FOTGLaunchMonitorStatus& S, const FOTGLMDeviceState& Listener, int32 Port) const override;
protected:
	virtual FString Sender() const = 0;   // (the program: "Waiting for <Sender> on port 921")
};

// A device that speaks the Flight Relay Protocol
class FOTGFrpDevice : public FOTGLMDevice
{
public:
	virtual void Stop() override;
	virtual void Tick(double Now) override;
	virtual void PlayerChanged() override;
	virtual void Fill(FOTGLaunchMonitorStatus& S, const FOTGLMDeviceState& Listener, int32 Port) const override;
protected:
	void Connect(const FString& Url, const FString& Source); // (Source: what its shots are marked with)
	void Run();
	virtual FString FallbackName() const { return TEXT("Launch monitor"); } // (until it says what it is)
	virtual bool Found(FOTGLMDeviceState& Progress) const { return true; }  // (false: Progress is what the player sees)
	TSharedPtr<FOTGFrpController> Frp;
};

// ... through a bridge program that the game runs (bridges/)
class FOTGBridgeDevice : public FOTGFrpDevice
{
public:
	virtual void Load() override;
	virtual void Start() override;
	virtual void Stop() override;
	virtual void Tick(double Now) override;
protected:
	virtual FString Source() const = 0;
	virtual FOTGBridgeProgram Program() const = 0;
	virtual TArray<FString> Args() const { return {}; }
	virtual FString FallbackName() const override;
	virtual bool Found(FOTGLMDeviceState& Progress) const override;
private:
	TSharedPtr<FOTGBridgeProcess> Bridge;
	TSharedRef<FOTGLMOutbox> BridgeOut = MakeShared<FOTGLMOutbox>();
	FString Command;   // (-bridgecmd: run this instead, for tests)
	int32 Port = 5881;
};
