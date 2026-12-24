// The FlightScope Mevo+ (and Mevo Gen2) directly over its own Wi-Fi, without FS Golf: the radar
// (OTGMevoClient.h), its setup, and its camera (OTGMevoVideo.h).

#include "Devices/OTGLMDevice.h"
#include "LaunchMonitor/OTGMevoClient.h"
#include "LaunchMonitor/OTGMevoVideo.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

class FOTGMevoDevice : public FOTGLMDevice
{
public:
	virtual FOTGLaunchMonitorInfo Info(int32) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("direct");
		I.Name = TEXT("Mevo+ directly");
		I.Short = TEXT("Mevo+");
		I.Steps = {
			TEXT("Close FS Golf: only one program can use the Mevo+ at a time."),
			TEXT("Join this PC to the Mevo+'s Wi-Fi (FS M2-...)."),
			TEXT("Wait here: the game connects by itself."),
		};
		I.bAddress = true;
		I.bAddressRarely = true;
		I.bCanDisconnect = true;
		I.ClubData = EOTGLMAbility::Yes;
		I.Putts = EOTGLMAbility::Yes;
		I.Camera = EOTGLMAbility::Yes;
		I.CameraId = TEXT("mevo");
		I.CameraOf = TEXT("Mevo+");
		I.CameraHelp = TEXT("Place the ball inside the box, on the centre line, and aim the Mevo+ straight down your target line. The box is a guide only.");
		I.SettingsTitle = TEXT("Mevo+ setup");
		auto Number = [&](const TCHAR* Key, const TCHAR* Label, double Min, double Max, double Step, const TCHAR* Help = TEXT(""), bool bMore = false) {
			FOTGLMSetting S;
			S.Key = Key; S.Label = Label; S.Help = Help; S.Min = Min; S.Max = Max; S.Step = Step; S.bMore = bMore;
			I.Settings.Add(S);
		};
		auto Tick = [&](const TCHAR* Key, const TCHAR* Label, const TCHAR* Help, bool bAtOnce) {
			FOTGLMSetting S;
			S.Kind = FOTGLMSetting::EKind::Tick; S.Key = Key; S.Label = Label; S.Help = Help; S.bAtOnce = bAtOnce;
			I.Settings.Add(S);
		};
		Number(TEXT("DistanceM"), TEXT("Mevo+ to ball (m)"), 1.5, 6, 0.01);
		Number(TEXT("SurfaceIn"), TEXT("Mat height (in)"), 0, 10, 0.25);
		Number(TEXT("TeeHeightIn"), TEXT("Driver tee height (in)"), 0, 4, 0.25);
		Number(TEXT("TrackPct"), TEXT("Tracking minimum"), 0.6, 1, 0.05, TEXT("How much of the ball's flight the Mevo+ must see for a shot to count."), true);
		{
			FOTGLMSetting S;
			S.Kind = FOTGLMSetting::EKind::Choice; S.Key = TEXT("BallType"); S.Label = TEXT("Balls");
			S.Choices = { TEXT("Standard"), TEXT("RCT") };
			I.Settings.Add(S);
		}
		Tick(TEXT("ArmOnTurn"), TEXT("Arm only on my turn"), TEXT("Stays quiet between shots."), true);
		Tick(TEXT("Fast"), TEXT("Fast shots"), TEXT("Don't wait ~2 s when the spin read fails. When the Mevo+ reads the spin, a full swing is ready about 0.55 s after impact. When the read fails it takes about 2 s; with fast shots the ball takes off with the first reading (speed and angles final, spin estimated) and is corrected in flight. Chips and putts always wait."), false);
		Number(TEXT("FastWait"), TEXT("Fast shots: wait up to (s)"), 0.6, 3, 0.1, TEXT("How long to wait for the full reading before taking off with the first one (0.6-3 s; 0.7 is about right). 2 or more is the same as fast shots off."), true);
		return I;
	}

	// ---- settings

	virtual void Load() override
	{
		const FString& Ini = GGameUserSettingsIni;
		GConfig->GetString(OTGLMSection, TEXT("MevoHost"), Host, Ini);
		GConfig->GetInt(OTGLMSection, TEXT("MevoPort"), Port, Ini);
		GConfig->GetInt(OTGLMSection, TEXT("MevoVideoPort"), VideoPort, Ini); // (the camera's video; 8080 unless set by hand)
		GConfig->GetBool(OTGLMSection, TEXT("ArmOnTurn"), bArmOnTurn, Ini);
		if (GConfig->GetBool(OTGLMSection, TEXT("HasSetup"), bHasSetup, Ini) && bHasSetup)
		{
			GConfig->GetDouble(OTGLMSection, TEXT("DistanceM"), Setup.DistanceM, Ini);
			GConfig->GetDouble(OTGLMSection, TEXT("SurfaceIn"), Setup.SurfaceIn, Ini);
			GConfig->GetDouble(OTGLMSection, TEXT("TeeHeightIn"), Setup.TeeHeightIn, Ini);
			GConfig->GetDouble(OTGLMSection, TEXT("TiltTarget"), Setup.TiltTarget, Ini);
			GConfig->GetInt(OTGLMSection, TEXT("BallType"), Setup.BallType, Ini);
			GConfig->GetDouble(OTGLMSection, TEXT("TrackPct"), Setup.TrackPct, Ini);
			GConfig->GetString(OTGLMSection, TEXT("Mode"), Setup.Mode, Ini);
			GConfig->GetBool(OTGLMSection, TEXT("Fast"), Setup.bFast, Ini);
			GConfig->GetDouble(OTGLMSection, TEXT("FastWait"), Setup.FastWait, Ini);
		}
		FString S;
		if (FParse::Value(FCommandLine::Get(), TEXT("mevo="), S, false)) SetAddress(S);
	}

	virtual void Save() const override
	{
		const FString& Ini = GGameUserSettingsIni;
		GConfig->SetString(OTGLMSection, TEXT("MevoHost"), *Host, Ini);
		GConfig->SetInt(OTGLMSection, TEXT("MevoPort"), Port, Ini);
		GConfig->SetBool(OTGLMSection, TEXT("ArmOnTurn"), bArmOnTurn, Ini);
		GConfig->SetBool(OTGLMSection, TEXT("HasSetup"), bHasSetup, Ini);
		if (!bHasSetup) return;
		GConfig->SetDouble(OTGLMSection, TEXT("DistanceM"), Setup.DistanceM, Ini);
		GConfig->SetDouble(OTGLMSection, TEXT("SurfaceIn"), Setup.SurfaceIn, Ini);
		GConfig->SetDouble(OTGLMSection, TEXT("TeeHeightIn"), Setup.TeeHeightIn, Ini);
		GConfig->SetDouble(OTGLMSection, TEXT("TiltTarget"), Setup.TiltTarget, Ini);
		GConfig->SetInt(OTGLMSection, TEXT("BallType"), Setup.BallType, Ini);
		GConfig->SetDouble(OTGLMSection, TEXT("TrackPct"), Setup.TrackPct, Ini);
		GConfig->SetString(OTGLMSection, TEXT("Mode"), *Setup.Mode, Ini);
		GConfig->SetBool(OTGLMSection, TEXT("Fast"), Setup.bFast, Ini);
		GConfig->SetDouble(OTGLMSection, TEXT("FastWait"), Setup.FastWait, Ini);
	}

	virtual FString GetAddress() const override { return Host; }
	virtual void SetAddress(const FString& Address) override
	{
		FString H, P;
		if (Address.Split(TEXT(":"), &H, &P)) { Host = H; Port = FCString::Atoi(*P); }
		else Host = Address;
	}

	virtual double Get(const FString& Key) const override
	{
		if (Key == TEXT("DistanceM")) return Setup.DistanceM;
		if (Key == TEXT("SurfaceIn")) return Setup.SurfaceIn;
		if (Key == TEXT("TeeHeightIn")) return Setup.TeeHeightIn;
		if (Key == TEXT("TrackPct")) return Setup.TrackPct;
		if (Key == TEXT("BallType")) return Setup.BallType;
		if (Key == TEXT("ArmOnTurn")) return bArmOnTurn ? 1 : 0;
		if (Key == TEXT("Fast")) return Setup.bFast ? 1 : 0;
		if (Key == TEXT("FastWait")) return Setup.FastWait;
		return 0;
	}

	virtual void Set(const TMap<FString, double>& Values) override
	{
		bool bSetup = false;
		const bool bArmWas = bArmOnTurn;
		for (const TPair<FString, double>& V : Values)
		{
			if (V.Key == TEXT("ArmOnTurn")) { bArmOnTurn = V.Value != 0; continue; }
			bSetup = true;
			if (V.Key == TEXT("DistanceM")) Setup.DistanceM = V.Value;
			else if (V.Key == TEXT("SurfaceIn")) Setup.SurfaceIn = V.Value;
			else if (V.Key == TEXT("TeeHeightIn")) Setup.TeeHeightIn = V.Value;
			else if (V.Key == TEXT("TrackPct")) Setup.TrackPct = V.Value;
			else if (V.Key == TEXT("BallType")) Setup.BallType = V.Value != 0 ? 1 : 0;
			else if (V.Key == TEXT("Fast")) Setup.bFast = V.Value != 0;
			else if (V.Key == TEXT("FastWait")) Setup.FastWait = V.Value;
		}
		if (bArmOnTurn != bArmWas) TurnChanged();
		if (!bSetup) return;
		Setup.DistanceM = FMath::Clamp(Setup.DistanceM, 1.5, 6.0);
		Setup.SurfaceIn = FMath::Clamp(Setup.SurfaceIn, 0.0, 10.0);
		Setup.TeeHeightIn = FMath::Clamp(Setup.TeeHeightIn, 0.0, 4.0);
		Setup.TiltTarget = FMath::Clamp(Setup.TiltTarget, -10.0, 25.0);
		Setup.TrackPct = FMath::Clamp(Setup.TrackPct, 0.6, 1.0);
		Setup.FastWait = FMath::Clamp(Setup.FastWait, 0.6, 3.0);
		Setup.Mode = TEXT("auto"); // (by club; there's no other choice now)
		bHasSetup = true;
		if (!Radar) return;
		Radar->SetSetup(Setup);
		Radar->SetMode(Player->Mode());
	}

	// ---- the connection

	virtual void Start() override
	{
		Radar = MakeShared<FOTGMevoClient>(Host, Port, Player->Mode(), Out, FPaths::Combine(FPaths::ProjectLogDir(), TEXT("mevo-log.txt")));
		if (bHasSetup) Radar->SetSetup(Setup);
		Radar->SetHoldAfterShot(bArmOnTurn);
		Radar->SetWantArmed(!bArmOnTurn || Player->bTurn);
		Radar->Start();
	}

	virtual void Stop() override
	{
		if (Video) { Video->Shutdown(); Video.Reset(); }
		if (Radar) { Radar->Shutdown(); Radar.Reset(); } // (disarms it)
		FOTGLMDevice::Stop();
	}

	virtual void PlayerChanged() override
	{
		if (Radar) Radar->SetMode(Player->Mode());
	}

	virtual void TurnChanged() override
	{
		if (!Radar) return;
		Radar->SetHoldAfterShot(bArmOnTurn);
		if (bArmOnTurn && Player->bTurn) Radar->SetMode(Player->Mode());
		Radar->SetWantArmed(!bArmOnTurn || Player->bTurn);
	}

	virtual void Fill(FOTGLaunchMonitorStatus& S, const FOTGLMDeviceState&, int32) const override
	{
		const FOTGLMDeviceState D = Out->Read();
		S.bConnected = D.bConnected;
		S.bReady = D.State == TEXT("ready");
		S.Device = D.Model.IsEmpty() ? TEXT("Mevo+") : (D.Model + TEXT(" ") + D.Ssid).TrimEnd();
		S.Battery = D.Battery;
		S.State = D.State;
		S.Text = StateText(D.State);
		S.Error = D.Error;
		S.Mode = D.Mode;
		S.Tilt = D.Tilt; S.Roll = D.Roll; S.TempC = D.TempC;
		S.TiltTarget = Setup.TiltTarget;
		S.DeviceText = D.LastText;
	}

	// ---- the camera

	virtual void SetCamera(bool bOn) override
	{
		bOn = bOn && Radar;
		if (Radar && (bOn || Video)) Radar->SetCamera(bOn);   // (never told off when it was never on)
		if (bOn && !Video)
		{
			// (it keeps trying until the camera serves its picture: that can take up to 30 s)
			Video = MakeShared<FOTGMevoVideo>(Host, VideoPort);
			Video->Start();
		}
		else if (!bOn && Video)
		{
			Video->Shutdown();
			Video.Reset();
		}
	}
	virtual bool HasPictures() const override { return Video && Video->HasPictures(); }
	virtual FString CameraText(bool bLiveView) const override
	{
		if (HasPictures()) return FString();
		const FOTGLMDeviceState D = Out->Read();
		if (!D.bConnected) return TEXT("Waiting for the Mevo+ to connect...");
		if (!D.CameraError.IsEmpty()) return FString::Printf(TEXT("Camera: %s"), *D.CameraError) + (bLiveView ? TEXT(". Try Stop and Start again.") : TEXT(""));
		if (D.Camera != 1) return bLiveView ? TEXT("Starting the camera (10-30 s)...") : TEXT("Starting the Mevo+ camera (10-30 s)...");
		const FString E = Video ? Video->GetError() : FString();
		return E.IsEmpty() ? FString(TEXT("Connecting to the camera...")) : E;
	}
	virtual bool TakeFrame(int32& InOutSerial, TArray64<uint8>& OutBgra, int32& OutW, int32& OutH) override
	{
		return Video && Video->TakeFrame(InOutSerial, OutBgra, OutW, OutH);
	}
	virtual void Recent(double From, double To, TArray<TArray<uint8>>& OutJpegs, TArray<double>& OutAt) const override
	{
		if (Video) Video->Recent(From, To, OutJpegs, OutAt);
	}

private:
	static FString StateText(const FString& State)
	{
		if (State == TEXT("connecting")) return TEXT("Looking for the Mevo+...");
		if (State == TEXT("searching")) return TEXT("Mevo+ not found");
		if (State == TEXT("handshake")) return TEXT("Connecting to the Mevo+...");
		if (State == TEXT("arming")) return TEXT("Arming...");
		if (State == TEXT("ready")) return TEXT("ready");
		if (State == TEXT("shot")) return TEXT("Reading shot...");
		if (State == TEXT("idle")) return TEXT("disarmed");
		if (State == TEXT("off")) return TEXT("disconnected");
		return State;
	}

	FString Host = TEXT("192.168.2.1");
	int32 Port = 5100, VideoPort = 8080;
	bool bArmOnTurn = true, bHasSetup = false;
	FOTGMevoSetup Setup;
	TSharedPtr<FOTGMevoClient> Radar;
	TSharedPtr<FOTGMevoVideo> Video;
};
OTG_LAUNCH_MONITOR(FOTGMevoDevice, 20)
