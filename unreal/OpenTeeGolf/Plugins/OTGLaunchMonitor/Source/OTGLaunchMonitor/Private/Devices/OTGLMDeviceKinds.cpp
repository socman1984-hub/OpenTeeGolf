// See OTGLMDeviceKinds.h.

#include "Devices/OTGLMDeviceKinds.h"

#include "LaunchMonitor/OTGFrp.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// ------------------------------------------------------------------ OpenConnect

void FOTGOpenConnectDevice::Fill(FOTGLaunchMonitorStatus& S, const FOTGLMDeviceState& Listener, int32 Port) const
{
	S.bConnected = Listener.bConnected;
	S.bReady = Listener.bConnected && Listener.Ready == 1;
	S.Device = Listener.Device;
	S.State = Listener.State;
	S.Text = !Listener.PortError.IsEmpty() ? Listener.PortError : !Listener.bConnected ? FString::Printf(TEXT("Waiting for %s on port %d"), *Sender(), Port)
		: S.bReady ? TEXT("ready") : TEXT("connected, not ready");
}

// ------------------------------------------------------------------ Flight Relay Protocol

void FOTGFrpDevice::Connect(const FString& Url, const FString& Source)
{
	Frp = MakeShared<FOTGFrpController>(Url, Source, FallbackName(), Out);
	PlayerChanged();
}

void FOTGFrpDevice::Run()
{
	Frp->Start();
}

void FOTGFrpDevice::Stop()
{
	if (Frp) { Frp->Stop(); Frp.Reset(); }
	OTGBridgeLogClose();
	FOTGLMDevice::Stop();
}

void FOTGFrpDevice::Tick(double Now)
{
	if (Frp) Frp->Tick(Now);
}

void FOTGFrpDevice::PlayerChanged()
{
	// (and the club in play: the Square Golf arms for it - it putts and chips by club, not by mode)
	if (Frp) Frp->SetMode(Player->Mode(), Player->Handed == TEXT("LH") ? TEXT("lh") : TEXT("rh"), Player->Club);
}

void FOTGFrpDevice::Fill(FOTGLaunchMonitorStatus& S, const FOTGLMDeviceState&, int32) const
{
	// the bridge's own progress until it has the device; then whether the device says it's ready
	const FOTGLMDeviceState D = Out->Read();
	FOTGLMDeviceState B;
	const bool bLive = D.State == TEXT("connected");
	const bool bFound = Found(B);
	S.bConnected = bLive && bFound;
	S.bReady = bLive && bFound && D.Ready != 0;
	S.Device = !D.Model.IsEmpty() ? D.Model : FallbackName();
	S.Battery = D.Battery;
	if (!bFound) { S.State = B.State; S.Text = B.Text; }
	else if (bLive) { S.State = D.Ready == 0 ? TEXT("connected") : TEXT("ready"); S.Text = D.Ready == 0 ? TEXT("connected, not ready") : TEXT("ready"); }
	else { S.State = D.State; S.Text = D.Text; }
	S.Error = !D.Error.IsEmpty() ? D.Error : B.Error;
}

// ------------------------------------------------------------------ a bridge program

void FOTGBridgeDevice::Load()
{
	FParse::Value(FCommandLine::Get(), TEXT("bridgeport="), Port);
	FParse::Value(FCommandLine::Get(), TEXT("bridgecmd="), Command, false);
}

void FOTGBridgeDevice::Start()
{
	OTGBridgeLogOpen();
	OTGBridgeLog(FString::Printf(TEXT("%s, club %s, %s"), *Program().Name, *Player->Club, *Player->Handed));
	Bridge = MakeShared<FOTGBridgeProcess>(Program(), Port, Args(), Command, BridgeOut);
	Connect(Bridge->Url(), Source());
	Bridge->Start();
	Run();
}

void FOTGBridgeDevice::Stop()
{
	if (Frp) { Frp->Stop(); Frp.Reset(); }   // (before its program goes)
	if (Bridge) { Bridge->Stop(); Bridge.Reset(); }
	BridgeOut = MakeShared<FOTGLMOutbox>();
	FOTGFrpDevice::Stop();
}

void FOTGBridgeDevice::Tick(double Now)
{
	FOTGFrpDevice::Tick(Now);
	if (Bridge) Bridge->Tick(Now);
}

FString FOTGBridgeDevice::FallbackName() const
{
	return Program().Name;
}

bool FOTGBridgeDevice::Found(FOTGLMDeviceState& Progress) const
{
	Progress = BridgeOut->Read();
	return !Bridge || Progress.State == TEXT("ready");
}
