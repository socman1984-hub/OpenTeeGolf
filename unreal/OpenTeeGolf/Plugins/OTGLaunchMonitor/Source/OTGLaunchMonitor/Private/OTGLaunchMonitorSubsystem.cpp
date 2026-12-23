// See OTGLaunchMonitorSubsystem.h.

#include "OTGLaunchMonitorSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "LaunchMonitor/OTGFrp.h"
#include "LaunchMonitor/OTGLMOutbox.h"
#include "LaunchMonitor/OTGMevoClient.h"
#include "LaunchMonitor/OTGMevoVideo.h"
#include "LaunchMonitor/OTGWebcam.h"
#include "LaunchMonitor/OTGOpenConnect.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY(LogOTGLM);

namespace
{
	const TCHAR* Section = TEXT("OpenTeeGolf.LaunchMonitor");

	const TCHAR* KindName(EOTGConnection K)
	{
		switch (K)
		{
		case EOTGConnection::Direct: return TEXT("direct");
		case EOTGConnection::R10: return TEXT("r10");
		case EOTGConnection::Square: return TEXT("square");
		case EOTGConnection::Frp: return TEXT("frp");
		case EOTGConnection::Rela: return TEXT("rela");
		case EOTGConnection::Rapsodo: return TEXT("rapsodo");
		case EOTGConnection::ProTee: return TEXT("protee");
		case EOTGConnection::R50: return TEXT("r50");
		default: return TEXT("fsgolf");
		}
	}
	// the ones that send to the OpenConnect listener (no device of the game's own to run)
	bool ViaOpenConnect(EOTGConnection K) { return K == EOTGConnection::FSGolf || K == EOTGConnection::Rela || K == EOTGConnection::Rapsodo || K == EOTGConnection::ProTee || K == EOTGConnection::R50; }
	bool KindOf(const FString& S, EOTGConnection& Out)
	{
		for (EOTGConnection K : { EOTGConnection::FSGolf, EOTGConnection::Direct, EOTGConnection::R10, EOTGConnection::Square, EOTGConnection::Frp, EOTGConnection::Rela, EOTGConnection::Rapsodo, EOTGConnection::ProTee, EOTGConnection::R50 })
			if (S.Equals(KindName(K), ESearchCase::IgnoreCase)) { Out = K; return true; }
		return false;
	}
	FString DirectText(const FString& State)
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
	bool SameNum(double A, double B) { return A == B || (FMath::IsNaN(A) && FMath::IsNaN(B)); }
	bool Same(const FOTGLaunchMonitorStatus& A, const FOTGLaunchMonitorStatus& B)
	{
		return A.Connection == B.Connection && A.bConnected == B.bConnected && A.bReady == B.bReady && A.Device == B.Device && A.Battery == B.Battery
			&& A.State == B.State && A.Text == B.Text && A.Error == B.Error && A.Mode == B.Mode && A.PortError == B.PortError
			&& SameNum(A.Tilt, B.Tilt) && SameNum(A.Roll, B.Roll) && SameNum(A.TempC, B.TempC) && A.DeviceText == B.DeviceText && A.LastShotAt == B.LastShotAt;
	}
	FString Num(double V) { return FMath::IsFinite(V) ? FString::Printf(TEXT("%.4f"), V) : TEXT("null"); }

	UOTGLaunchMonitorSubsystem* Of(UWorld* W)
	{
		UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
	}
	using FCmd = FConsoleCommandWithWorldAndArgsDelegate;
	FAutoConsoleCommandWithWorldAndArgs StatusCmd(TEXT("OTG.LM.Status"), TEXT("The launch monitor connection's status"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W))
		{
			const FOTGLaunchMonitorStatus St = S->GetStatus();
			UE_LOG(LogOTGLM, Display, TEXT("%s: %s%s%s (state %s%s%s)%s"), KindName(St.Connection), St.bConnected ? TEXT("connected") : TEXT("not connected"), St.bReady ? TEXT(", ready") : TEXT(""),
				St.Device.IsEmpty() ? TEXT("") : *(TEXT(", ") + St.Device), *St.State, St.Mode.IsEmpty() ? TEXT("") : *(TEXT(", mode ") + St.Mode),
				St.Battery >= 0 ? *FString::Printf(TEXT(", battery %d%%"), St.Battery) : TEXT(""), St.Error.IsEmpty() ? TEXT("") : *(TEXT(": ") + St.Error));
			if (!St.PortError.IsEmpty()) UE_LOG(LogOTGLM, Display, TEXT("OpenConnect: %s"), *St.PortError);
		}
	}));
	FAutoConsoleCommandWithWorldAndArgs ConnectCmd(TEXT("OTG.LM.Connect"), TEXT("OTG.LM.Connect fsgolf|direct|r10|square|frp|rela|rapsodo|protee|r50 [address]: how shots arrive"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		EOTGConnection K;
		if (UOTGLaunchMonitorSubsystem* S = Of(W); S && A.Num() && KindOf(A[0], K)) S->SetConnection(K, A.Num() > 1 ? A[1] : FString());
		else UE_LOG(LogOTGLM, Warning, TEXT("OTG.LM.Connect fsgolf|direct|r10|square|frp|rela|rapsodo|protee|r50 [address]"));
	}));
	FAutoConsoleCommandWithWorldAndArgs TurnCmd(TEXT("OTG.LM.Turn"), TEXT("OTG.LM.Turn 1|0: the player's turn to hit, or not"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W)) S->SetTurn(!A.Num() || A[0] != TEXT("0"));
	}));
	FAutoConsoleCommandWithWorldAndArgs PlayerCmd(TEXT("OTG.LM.Player"), TEXT("OTG.LM.Player <club> [yards] [RH|LH]: what the player is hitting"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W); S && A.Num())
			S->SetPlayer(A[0].ToUpper(), A.Num() > 1 ? FCString::Atod(*A[1]) : 0, A.Num() > 2 && A[2].Equals(TEXT("LH"), ESearchCase::IgnoreCase));
	}));
	FAutoConsoleCommandWithWorldAndArgs OffCmd(TEXT("OTG.LM.Disconnect"), TEXT("Disconnect the launch monitor (OTG.LM.Connect to connect again)"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W)) S->DisconnectDevice();
	}));
	FAutoConsoleCommandWithWorldAndArgs SwingCamCmd(TEXT("OTG.LM.SwingCam"), TEXT("OTG.LM.SwingCam 1|0: swing replay on or off - the Mevo+ camera (directly) or a webcam (saved)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W)) S->SetSwingCamera(!A.Num() || A[0] != TEXT("0"));
	}));
	FAutoConsoleCommandWithWorldAndArgs SwingSourceCmd(TEXT("OTG.LM.SwingSource"), TEXT("OTG.LM.SwingSource auto|mevo|<webcam id>: the swing replay's camera (saved); no argument lists the cameras"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		UOTGLaunchMonitorSubsystem* S = Of(W);
		if (!S) return;
		if (A.Num()) { S->SetSwingSource(FString::Join(A, TEXT(" "))); return; }
		S->RefreshSwingCameras();
		TArray<FString> L;
		const TArray<FString> Ids = S->SwingCameras(L);
		for (int32 i = 0; i < Ids.Num(); i++) UE_LOG(LogOTGLM, Display, TEXT("Swing camera %s: %s%s"), *Ids[i], *L[i], Ids[i] == S->GetSwingSource() ? TEXT(" (chosen)") : TEXT(""));
	}));
	FAutoConsoleCommandWithWorldAndArgs TestClipCmd(TEXT("OTG.LM.TestSwingClip"), TEXT("OTG.LM.TestSwingClip: a made-up swing clip, as if the camera had caught one"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W)) S->MakeTestSwingClip();
	}));
	FAutoConsoleCommandWithWorldAndArgs LiveViewCmd(TEXT("OTG.LM.LiveView"), TEXT("OTG.LM.LiveView 1|0: the Mevo+ camera's live view on or off (Mevo+ directly)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W)) S->SetMevoLiveView(!A.Num() || A[0] != TEXT("0"));
	}));
	FAutoConsoleCommandWithWorldAndArgs TestShotCmd(TEXT("OTG.LM.TestShot"), TEXT("OTG.LM.TestShot [mph vla hla spin axis]: a shot without a launch monitor"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		auto Arg = [&](int32 i, double D) { return A.IsValidIndex(i) ? FCString::Atod(*A[i]) : D; };
		if (UOTGLaunchMonitorSubsystem* S = Of(W)) S->InjectShot(Arg(0, 150), Arg(1, 12), Arg(2, 0), Arg(3, 2700), Arg(4, 0));
	}));
}

// ------------------------------------------------------------------ settings

void UOTGLaunchMonitorSubsystem::LoadSettings()
{
	FString S;
	if (GConfig->GetString(Section, TEXT("Connection"), S, GGameUserSettingsIni)) KindOf(S, Connection);
	GConfig->GetString(Section, TEXT("MevoHost"), MevoHost, GGameUserSettingsIni);
	GConfig->GetInt(Section, TEXT("MevoPort"), MevoPort, GGameUserSettingsIni);
	GConfig->GetInt(Section, TEXT("MevoVideoPort"), MevoVideoPort, GGameUserSettingsIni); // (the camera's video; 8080 unless set by hand)
	GConfig->GetString(Section, TEXT("FrpUrl"), FrpUrl, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("ArmOnTurn"), bArmOnTurn, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("SwingCamera"), bSwingCam, GGameUserSettingsIni);
	GConfig->GetString(Section, TEXT("SwingSource"), SwingSource, GGameUserSettingsIni);
	if (SwingSource.IsEmpty()) SwingSource = TEXT("auto");
	if (GConfig->GetBool(Section, TEXT("HasSetup"), bHasSetup, GGameUserSettingsIni) && bHasSetup)
	{
		GConfig->GetDouble(Section, TEXT("DistanceM"), MevoSetup.DistanceM, GGameUserSettingsIni);
		GConfig->GetDouble(Section, TEXT("SurfaceIn"), MevoSetup.SurfaceIn, GGameUserSettingsIni);
		GConfig->GetDouble(Section, TEXT("TeeHeightIn"), MevoSetup.TeeHeightIn, GGameUserSettingsIni);
		GConfig->GetDouble(Section, TEXT("TiltTarget"), MevoSetup.TiltTarget, GGameUserSettingsIni);
		GConfig->GetInt(Section, TEXT("BallType"), MevoSetup.BallType, GGameUserSettingsIni);
		GConfig->GetDouble(Section, TEXT("TrackPct"), MevoSetup.TrackPct, GGameUserSettingsIni);
		GConfig->GetString(Section, TEXT("Mode"), MevoSetup.Mode, GGameUserSettingsIni);
		GConfig->GetBool(Section, TEXT("Fast"), MevoSetup.bFast, GGameUserSettingsIni);
		GConfig->GetDouble(Section, TEXT("FastWait"), MevoSetup.FastWait, GGameUserSettingsIni);
	}
	// (for this run only)
	const TCHAR* Cmd = FCommandLine::Get();
	if (FParse::Value(Cmd, TEXT("lm="), S)) KindOf(S, Connection);
	if (FParse::Value(Cmd, TEXT("mevo="), S, false))
	{
		FString H, P;
		if (S.Split(TEXT(":"), &H, &P)) { MevoHost = H; MevoPort = FCString::Atoi(*P); }
		else MevoHost = S;
	}
	FParse::Value(Cmd, TEXT("frp="), FrpUrl, false);
	FParse::Value(Cmd, TEXT("ocport="), OpenConnectPort);
	FParse::Value(Cmd, TEXT("bridgeport="), BridgePort);
	FParse::Value(Cmd, TEXT("bridgecmd="), BridgeCommand, false);
	if (FParse::Param(Cmd, TEXT("lmturn"))) bTurn = true;
}

void UOTGLaunchMonitorSubsystem::SaveSettings()
{
	GConfig->SetString(Section, TEXT("Connection"), KindName(Connection), GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("MevoHost"), *MevoHost, GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("MevoPort"), MevoPort, GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("FrpUrl"), *FrpUrl, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("ArmOnTurn"), bArmOnTurn, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("SwingCamera"), bSwingCam, GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("SwingSource"), *SwingSource, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("HasSetup"), bHasSetup, GGameUserSettingsIni);
	if (bHasSetup)
	{
		GConfig->SetDouble(Section, TEXT("DistanceM"), MevoSetup.DistanceM, GGameUserSettingsIni);
		GConfig->SetDouble(Section, TEXT("SurfaceIn"), MevoSetup.SurfaceIn, GGameUserSettingsIni);
		GConfig->SetDouble(Section, TEXT("TeeHeightIn"), MevoSetup.TeeHeightIn, GGameUserSettingsIni);
		GConfig->SetDouble(Section, TEXT("TiltTarget"), MevoSetup.TiltTarget, GGameUserSettingsIni);
		GConfig->SetInt(Section, TEXT("BallType"), MevoSetup.BallType, GGameUserSettingsIni);
		GConfig->SetDouble(Section, TEXT("TrackPct"), MevoSetup.TrackPct, GGameUserSettingsIni);
		GConfig->SetString(Section, TEXT("Mode"), *MevoSetup.Mode, GGameUserSettingsIni);
		GConfig->SetBool(Section, TEXT("Fast"), MevoSetup.bFast, GGameUserSettingsIni);
		GConfig->SetDouble(Section, TEXT("FastWait"), MevoSetup.FastWait, GGameUserSettingsIni);
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

// ------------------------------------------------------------------ lifecycle

void UOTGLaunchMonitorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadSettings();
	RefreshSwingCameras();
	StartedAt = FPlatformTime::Seconds();
	OcOut = MakeShared<FOTGLMOutbox>();
	OpenConnect = MakeShared<FOTGOpenConnectServer>(OpenConnectPort, OcOut.ToSharedRef());
	OpenConnect->SetPlayer(Handed, Club, DistanceYd);
	StartDevice();
	ApplyCamera();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOTGLaunchMonitorSubsystem::Tick));

	// (-execat="2:OTG.LM.Turn 1|5:OTG.LM.Player PT 4", -quitafter=20: for checking without anyone at the game)
	FString Exec;
	if (FParse::Value(FCommandLine::Get(), TEXT("execat="), Exec, false))
	{
		TArray<FString> Items;
		Exec.ParseIntoArray(Items, TEXT("|"));
		for (const FString& I : Items)
		{
			FString At, Command;
			if (I.Split(TEXT(":"), &At, &Command)) ExecAt.Emplace(FCString::Atod(*At), Command.TrimStartAndEnd());
		}
	}
	double Quit = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("quitafter="), Quit) && Quit > 0) QuitAt = StartedAt + Quit;
	UE_LOG(LogOTGLM, Display, TEXT("Launch monitor: %s"), KindName(Connection));
}

void UOTGLaunchMonitorSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	StopDevice(); // (disarms a Mevo+)
	if (Webcam) { Webcam->Shutdown(); Webcam.Reset(); }
	OpenConnect.Reset();
	Super::Deinitialize();
}

void UOTGLaunchMonitorSubsystem::StopDevice()
{
	bLiveView = false;
	if (MevoVideo) { MevoVideo->Shutdown(); MevoVideo.Reset(); }
	if (Mevo) { Mevo->Shutdown(); Mevo.Reset(); }
	if (Frp) { Frp->Stop(); Frp.Reset(); }
	if (Bridge) { Bridge->Stop(); Bridge.Reset(); }
	OTGBridgeLogClose();
}

void UOTGLaunchMonitorSubsystem::StartDevice()
{
	StopDevice();
	DevOut = MakeShared<FOTGLMOutbox>();
	BridgeOut = MakeShared<FOTGLMOutbox>();
	if (bDeviceOff) return;
	switch (Connection)
	{
	case EOTGConnection::Direct:
		Mevo = MakeShared<FOTGMevoClient>(MevoHost, MevoPort, MevoMode(), DevOut.ToSharedRef(), FPaths::Combine(FPaths::ProjectLogDir(), TEXT("mevo-log.txt")));
		if (bHasSetup) Mevo->SetSetup(MevoSetup);
		Mevo->SetHoldAfterShot(bArmOnTurn);
		Mevo->SetWantArmed(!(bArmOnTurn && !bTurn));
		Mevo->Start();
		if (bSwingCam) ApplyCamera();   // (swing replay: the camera from the start)
		break;
	case EOTGConnection::R10:
	case EOTGConnection::Square:
	{
		const FString Kind = KindName(Connection);
		OTGBridgeLogOpen();
		OTGBridgeLog(FString::Printf(TEXT("%s, club %s, %s"), *FOTGBridgeProcess::NameOf(Kind), *Club, *Handed));
		Bridge = MakeShared<FOTGBridgeProcess>(Kind, BridgePort, Connection == EOTGConnection::Square ? SquareArgs() : TArray<FString>(), BridgeCommand, BridgeOut.ToSharedRef());
		Frp = MakeShared<FOTGFrpController>(Bridge->Url(), Kind, DevOut.ToSharedRef());
		Frp->SetMode(FrpModeName(), Handed == TEXT("LH") ? TEXT("lh") : TEXT("rh"), Club);
		Bridge->Start();
		Frp->Start();
		break;
	}
	case EOTGConnection::Frp:
		OTGBridgeLogOpen();
		OTGBridgeLog(FString::Printf(TEXT("FRP device at %s, club %s, %s"), *FrpUrl, *Club, *Handed));
		Frp = MakeShared<FOTGFrpController>(FrpUrl, TEXT("frp"), DevOut.ToSharedRef());
		Frp->SetMode(FrpModeName(), Handed == TEXT("LH") ? TEXT("lh") : TEXT("rh"), Club);
		Frp->Start();
		break;
	default:
		break;
	}
	Compose();
}

// ------------------------------------------------------------------ the game's side

void UOTGLaunchMonitorSubsystem::SetConnection(EOTGConnection Kind, const FString& Address)
{
	Connection = Kind;
	if (!Address.IsEmpty())
	{
		if (Kind == EOTGConnection::Direct)
		{
			FString H, P;
			if (Address.Split(TEXT(":"), &H, &P)) { MevoHost = H; MevoPort = FCString::Atoi(*P); }
			else MevoHost = Address;
		}
		else if (Kind == EOTGConnection::Frp) FrpUrl = Address;
	}
	bDeviceOff = false;
	SaveSettings();
	UE_LOG(LogOTGLM, Display, TEXT("Launch monitor: %s"), KindName(Connection));
	StartDevice();
	ApplyCamera();
}

FString UOTGLaunchMonitorSubsystem::MevoMode() const
{
	// The detection mode follows the club: putter -> putting; a wedge for a short shot (or any club
	// inside 25 yd) -> chipping, since full-swing mode can miss slow, low chips; else full swing (the
	// Mevo+'s mode 9, for nets and screens: OTGMevoWire ModeNumber).
	if (Club == TEXT("PT")) return TEXT("putting");
	const bool bWedge = Club == TEXT("PW") || Club == TEXT("AW") || Club == TEXT("GW") || Club == TEXT("SW") || Club == TEXT("LW");
	if (DistanceYd > 0 && (DistanceYd < 25 || (DistanceYd < 50 && bWedge))) return TEXT("chipping");
	return TEXT("full");
}

FString UOTGLaunchMonitorSubsystem::FrpModeName() const
{
	const FString M = MevoMode();
	return M == TEXT("outdoor") ? TEXT("full") : M;
}

// The Square Golf bridge's club until the game names one over FRP (its own codes)
TArray<FString> UOTGLaunchMonitorSubsystem::SquareArgs() const
{
	static const TMap<FString, FString> Clubs = {
		{ TEXT("DR"), TEXT("driver") }, { TEXT("W3"), TEXT("3w") }, { TEXT("W5"), TEXT("3w") }, { TEXT("H4"), TEXT("3h") }, { TEXT("I4"), TEXT("4i") },
		{ TEXT("I5"), TEXT("5i") }, { TEXT("I6"), TEXT("6i") }, { TEXT("I7"), TEXT("7i") }, { TEXT("I8"), TEXT("8i") }, { TEXT("I9"), TEXT("9i") },
		{ TEXT("PW"), TEXT("pw") }, { TEXT("GW"), TEXT("gw") }, { TEXT("SW"), TEXT("sw") }, { TEXT("LW"), TEXT("lw") }, { TEXT("PT"), TEXT("putter") },
		{ TEXT("MD"), TEXT("driver") }, { TEXT("W4"), TEXT("3w") }, { TEXT("W7"), TEXT("3w") }, { TEXT("W9"), TEXT("3w") }, { TEXT("H2"), TEXT("3h") },
		{ TEXT("H3"), TEXT("3h") }, { TEXT("H5"), TEXT("3h") }, { TEXT("H6"), TEXT("3h") }, { TEXT("H7"), TEXT("3h") }, { TEXT("I2"), TEXT("4i") },
		{ TEXT("I3"), TEXT("4i") }, { TEXT("AW"), TEXT("gw") },
	};
	const FString* C = Clubs.Find(Club);
	return { C ? *C : FString(TEXT("driver")) };
}

void UOTGLaunchMonitorSubsystem::SetPlayer(const FString& InClub, double InDistanceYd, bool bLeftHanded)
{
	Club = InClub;
	DistanceYd = InDistanceYd;
	Handed = bLeftHanded ? TEXT("LH") : TEXT("RH");
	PlayerChanged();
}

void UOTGLaunchMonitorSubsystem::PlayerChanged()
{
	if (OpenConnect) OpenConnect->SetPlayer(Handed, Club, DistanceYd);
	if (Mevo) Mevo->SetMode(MevoMode());
	// (and the club in play: the Square Golf arms for it - it putts and chips by club, not by mode)
	if (Frp) Frp->SetMode(FrpModeName(), Handed == TEXT("LH") ? TEXT("lh") : TEXT("rh"), Club);
}

void UOTGLaunchMonitorSubsystem::SetTurn(bool bReady)
{
	bTurn = bReady;
	ApplyTurn();
	PlayerChanged();
}

void UOTGLaunchMonitorSubsystem::ApplyTurn()
{
	if (!Mevo) return;
	Mevo->SetHoldAfterShot(bArmOnTurn);
	if (!bArmOnTurn)
	{
		Mevo->SetWantArmed(true);
		return;
	}
	if (bTurn) Mevo->SetMode(MevoMode());
	Mevo->SetWantArmed(bTurn);
}

void UOTGLaunchMonitorSubsystem::SetArmOnTurn(bool bOn)
{
	bArmOnTurn = bOn;
	SaveSettings();
	ApplyTurn();
}

void UOTGLaunchMonitorSubsystem::SetMevoSetup(const FOTGMevoSetup& Setup)
{
	MevoSetup = Setup;
	MevoSetup.DistanceM = FMath::Clamp(Setup.DistanceM, 1.5, 6.0);
	MevoSetup.SurfaceIn = FMath::Clamp(Setup.SurfaceIn, 0.0, 10.0);
	MevoSetup.TeeHeightIn = FMath::Clamp(Setup.TeeHeightIn, 0.0, 4.0);
	MevoSetup.TiltTarget = FMath::Clamp(Setup.TiltTarget, -10.0, 25.0);
	MevoSetup.BallType = Setup.BallType ? 1 : 0;
	MevoSetup.TrackPct = FMath::Clamp(Setup.TrackPct, 0.6, 1.0);
	MevoSetup.FastWait = FMath::Clamp(Setup.FastWait, 0.6, 3.0);
	MevoSetup.Mode = TEXT("auto"); // (by club; there's no other choice now)
	bHasSetup = true;
	SaveSettings();
	if (Mevo)
	{
		Mevo->SetSetup(MevoSetup);
		Mevo->SetMode(MevoMode());
	}
}

void UOTGLaunchMonitorSubsystem::DisconnectDevice()
{
	bDeviceOff = true;
	StartDevice();
	ApplyCamera();
}

void UOTGLaunchMonitorSubsystem::ConnectDevice()
{
	bDeviceOff = false;
	StartDevice();
	ApplyCamera();
}

// ------------------------------------------------------------------ Mevo+ live view

void UOTGLaunchMonitorSubsystem::SetMevoLiveView(bool bOn)
{
	bLiveView = bOn && Mevo.IsValid();
	ApplyCamera();
}

void UOTGLaunchMonitorSubsystem::SetSwingCamera(bool bOn)
{
	bSwingCam = bOn;
	SaveSettings();
	ApplyCamera();
}

bool UOTGLaunchMonitorSubsystem::UseMevoCam() const
{
	return Connection == EOTGConnection::Direct && (SwingSource == TEXT("auto") || SwingSource == TEXT("mevo"));
}

FString UOTGLaunchMonitorSubsystem::WebcamId() const
{
	if (UseMevoCam() || SwingSource == TEXT("mevo")) return FString();
	if (SwingSource == TEXT("auto")) return Cams.Num() ? Cams[0].Id : FString();
	for (const FCam& C : Cams) if (C.Id == SwingSource) return C.Id;
	return FString();
}

void UOTGLaunchMonitorSubsystem::RefreshSwingCameras()
{
	Cams.Reset();
	for (const FOTGWebcam::FCamera& C : FOTGWebcam::List()) Cams.Add({ C.Id, C.Name });
	UE_LOG(LogOTGLM, Display, TEXT("Swing replay: %d webcam%s found"), Cams.Num(), Cams.Num() == 1 ? TEXT("") : TEXT("s"));
}

TArray<FString> UOTGLaunchMonitorSubsystem::SwingCameras(TArray<FString>& Labels) const
{
	TArray<FString> Ids = { TEXT("auto") };
	Labels = { Connection == EOTGConnection::Direct ? TEXT("Automatic (the Mevo+ camera)") : Cams.Num() ? TEXT("Automatic (the first webcam)") : TEXT("Automatic (none found)") };
	if (Connection == EOTGConnection::Direct) { Ids.Add(TEXT("mevo")); Labels.Add(TEXT("The Mevo+ camera")); }
	for (const FCam& C : Cams) { Ids.Add(C.Id); Labels.Add(C.Name.IsEmpty() ? FString(TEXT("A webcam")) : C.Name); }
	// (a webcam chosen before and not plugged in now: still listed, so the choice reads as it is)
	if (!Ids.Contains(SwingSource)) { Ids.Add(SwingSource); Labels.Add(SwingSource == TEXT("mevo") ? TEXT("The Mevo+ camera (not connected directly)") : TEXT("A webcam not plugged in")); }
	return Ids;
}

void UOTGLaunchMonitorSubsystem::SetSwingSource(const FString& Source)
{
	SwingSource = Source.IsEmpty() ? FString(TEXT("auto")) : Source;
	SaveSettings();
	ApplyCamera();
}

void UOTGLaunchMonitorSubsystem::ApplyCamera()
{
	const bool bWant = Mevo.IsValid() && (bLiveView || (bSwingCam && UseMevoCam()));
	if (Mevo && (bWant || MevoVideo)) Mevo->SetCamera(bWant);   // (never told off when it was never on)
	if (bWant && !MevoVideo)
	{
		// (it keeps trying until the camera serves its picture: that can take up to 30 s)
		MevoVideo = MakeShared<FOTGMevoVideo>(MevoHost, MevoVideoPort);
		MevoVideo->Start();
	}
	else if (!bWant && MevoVideo)
	{
		MevoVideo->Shutdown();
		MevoVideo.Reset();
	}
	// the webcam: whatever the launch monitor
	const FString Cam = bSwingCam ? WebcamId() : FString();
	if (Webcam && Cam != WebcamRunning) { Webcam->Shutdown(); Webcam.Reset(); WebcamRunning.Reset(); }
	if (!Cam.IsEmpty() && !Webcam)
	{
		Webcam = MakeShared<FOTGWebcam>(Cam);
		Webcam->Start();
		WebcamRunning = Cam;
		UE_LOG(LogOTGLM, Display, TEXT("Swing replay: webcam started"));
	}
}

FString UOTGLaunchMonitorSubsystem::GetSwingCameraText() const
{
	if (!HasSwingCamera()) return TEXT("No camera for the swing replay: plug in a webcam, or connect the Mevo+ directly. The R10, Square, MLM2PRO and VX keep their video in their own apps.");
	if (!bSwingCam) return TEXT("Swing replay is off (the parts menu, top right, turns it on).");
	if (!UseMevoCam())
	{
		if (WebcamId().IsEmpty()) return SwingSource == TEXT("mevo") ? TEXT("The Mevo+ camera needs the Mevo+ connected directly: pick a webcam instead.") : TEXT("The webcam chosen isn't plugged in: plug it in, or pick another.");
		if (Webcam && Webcam->HasPictures()) return FString();
		const FString E = Webcam ? Webcam->GetError() : FString();
		return E.IsEmpty() ? FString(TEXT("Starting the webcam...")) : FString::Printf(TEXT("Webcam: %s"), *E);
	}
	if (MevoVideo && MevoVideo->HasPictures()) return FString();
	const FOTGLMDeviceState D = DevOut ? DevOut->Read() : FOTGLMDeviceState();
	if (!D.bConnected) return TEXT("Waiting for the Mevo+ to connect...");
	if (!D.CameraError.IsEmpty()) return FString::Printf(TEXT("Camera: %s"), *D.CameraError);
	if (D.Camera != 1) return TEXT("Starting the Mevo+ camera (10-30 s)...");
	const FString E = MevoVideo ? MevoVideo->GetError() : FString();
	return E.IsEmpty() ? FString(TEXT("Connecting to the camera...")) : E;
}

bool UOTGLaunchMonitorSubsystem::DecodePicture(const TArray<uint8>& Jpeg, TArray64<uint8>& OutBgra, int32& OutW, int32& OutH)
{
	IImageWrapperModule& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> J = Images.CreateImageWrapper(EImageFormat::JPEG);
	if (!J.IsValid() || !J->SetCompressed(Jpeg.GetData(), Jpeg.Num()) || !J->GetRaw(ERGBFormat::BGRA, 8, OutBgra)) return false;
	OutW = int32(J->GetWidth());
	OutH = int32(J->GetHeight());
	return OutW > 0 && OutH > 0 && OutBgra.Num() >= int64(OutW) * OutH * 4;
}

void UOTGLaunchMonitorSubsystem::MakeTestSwingClip()
{
	// (a mat, a ball and a club head swinging through it and the ball leaving, 30 pictures a second)
	IImageWrapperModule& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedRef<FOTGSwingClip> C = MakeShared<FOTGSwingClip>();
	const int32 W = 320, H = 240, N = 120;
	for (int32 f = 0; f < N; f++)
	{
		const double T = f / 30.0;
		TArray<FColor> Px;
		Px.Init(FColor(40, 52, 44), W * H);
		for (int32 y = 170; y < H; y++) for (int32 x = 0; x < W; x++) Px[y * W + x] = FColor(30, 110, 45);
		auto Disc = [&](double Cx, double Cy, double R, FColor Col) {
			for (int32 y = FMath::Max(0, int32(Cy - R)); y < FMath::Min(H, int32(Cy + R) + 1); y++)
				for (int32 x = FMath::Max(0, int32(Cx - R)); x < FMath::Min(W, int32(Cx + R) + 1); x++)
					if (FMath::Square(x - Cx) + FMath::Square(y - Cy) <= R * R) Px[y * W + x] = Col;
		};
		// (impact at 3.0 s: the club round an arc as a swing goes - away smoothly for 0.9 s, still at the
		// top, down in 0.3 s gathering speed, through to the finish - and the ball away after it: a 3 to 1
		// tempo for the swing coach's reading of it, OTGCoach.h)
		auto Smooth = [](double U) { U = FMath::Clamp(U, 0.0, 1.0); return U * U * (3 - 2 * U); };
		const double Swing = T < 1.8 ? -0.3 : T < 2.7 ? -0.3 - 2.0 * Smooth((T - 1.8) / 0.9)
			: T < 3.0 ? -2.3 + 2.3 * FMath::Square((T - 2.7) / 0.3) : 1.6 * Smooth((T - 3.0) / 0.5);
		Disc(160 + 90 * FMath::Sin(Swing), 168 - 90 * (1 - FMath::Cos(Swing)), 9, FColor(200, 200, 210));
		if (T < 3.0) Disc(160, 165, 6, FColor::White);
		else Disc(160 + (T - 3.0) * 600, 165 - (T - 3.0) * 260, 6, FColor::White);
		TSharedPtr<IImageWrapper> J = Images.CreateImageWrapper(EImageFormat::JPEG);
		if (!J.IsValid() || !J->SetRaw(Px.GetData(), Px.Num() * 4, W, H, ERGBFormat::BGRA, 8)) continue;
		const TArray64<uint8>& Bytes = J->GetCompressed(85);
		C->Jpegs.Add(TArray<uint8>(Bytes.GetData(), int32(Bytes.Num())));
		C->Times.Add(T);
	}
	C->ShotT = 3.0;
	C->Club = Club;
	C->Serial = ++ClipSerial;
	SwingClip = C;
	UE_LOG(LogOTGLM, Display, TEXT("Swing replay: test clip made (%d pictures)"), C->Jpegs.Num());
}

FString UOTGLaunchMonitorSubsystem::GetMevoLiveViewText() const
{
	if (!bLiveView) return FString();
	if (MevoVideo && MevoVideo->HasPictures()) return FString();
	const FOTGLMDeviceState D = DevOut ? DevOut->Read() : FOTGLMDeviceState();
	if (!D.bConnected) return TEXT("Waiting for the Mevo+ to connect...");
	if (!D.CameraError.IsEmpty()) return FString::Printf(TEXT("Camera: %s. Try Stop and Start again."), *D.CameraError);
	if (D.Camera != 1) return TEXT("Starting the camera (10-30 s)...");
	const FString E = MevoVideo ? MevoVideo->GetError() : FString();
	return E.IsEmpty() ? FString(TEXT("Connecting to the camera...")) : E;
}

bool UOTGLaunchMonitorSubsystem::TakeMevoLiveViewFrame(int32& InOutSerial, TArray64<uint8>& OutBgra, int32& OutW, int32& OutH)
{
	return bLiveView && MevoVideo && MevoVideo->TakeFrame(InOutSerial, OutBgra, OutW, OutH);
}

void UOTGLaunchMonitorSubsystem::InjectShot(double SpeedMph, double VLA, double HLA, double TotalSpin, double SpinAxis)
{
	FOTGBallData B;
	B.Speed = SpeedMph; B.VLA = VLA; B.HLA = HLA; B.TotalSpin = TotalSpin; B.SpinAxis = SpinAxis;
	Deliver(OTGToShot(B, TEXT("test"), TEXT("test shot")));
}

// ------------------------------------------------------------------ each frame

void UOTGLaunchMonitorSubsystem::Deliver(const FOTGShot& Shot)
{
	Status.LastShotAt = Shot.At;
	UE_LOG(LogOTGLM, Display, TEXT("Shot (%s%s%s): %s"), *Shot.Source, Shot.ShotNumber >= 0 ? *FString::Printf(TEXT(" #%d"), Shot.ShotNumber) : TEXT(""), Shot.bEarly ? TEXT(", early") : TEXT(""), *OTGShotLine(Shot));
	// (every number, for tests)
	UE_LOG(LogOTGLM, Log, TEXT("OTGSHOT {\"source\":\"%s\",\"device\":\"%s\",\"shotNumber\":%d,\"speedMph\":%s,\"vla\":%s,\"hla\":%s,\"backSpin\":%s,\"sideSpin\":%s,\"totalSpin\":%s,\"spinAxis\":%s,\"carryYd\":%s,\"clubSpeedMph\":%s}"),
		*Shot.Source, *Shot.Device.Replace(TEXT("\""), TEXT("'")), Shot.ShotNumber, *Num(Shot.SpeedMph), *Num(Shot.VLA), *Num(Shot.HLA), *Num(Shot.BackSpin), *Num(Shot.SideSpin),
		*Num(Shot.TotalSpin), *Num(Shot.SpinAxis), *Num(Shot.LmCarryYd >= 0 ? Shot.LmCarryYd : NAN), *Num(Shot.Club.bValid ? Shot.Club.SpeedMph : NAN));
	// (the swing replay: the camera's last seconds cut once the shot's follow-through is in)
	const bool bPictures = UseMevoCam() ? MevoVideo && MevoVideo->HasPictures() : Webcam && Webcam->HasPictures();
	if (bSwingCam && bPictures && !ClipDue)
	{
		ClipShotAt = FPlatformTime::Seconds();
		ClipDue = ClipShotAt + 1.2;
	}
	OnShotNative.Broadcast(Shot);
	OnShot.Broadcast(Shot);
}

void UOTGLaunchMonitorSubsystem::Compose()
{
	FOTGLaunchMonitorStatus S;
	S.Connection = Connection;
	S.LastShotAt = Status.LastShotAt;
	const FOTGLMDeviceState Oc = OcOut ? OcOut->Read() : FOTGLMDeviceState();
	S.PortError = Oc.PortError;
	const FOTGLMDeviceState D = DevOut ? DevOut->Read() : FOTGLMDeviceState();
	// (FS Golf, rēlā, the MLM2PRO Connector, VX Connector and the R50 Connector all send to the OpenConnect listener)
	if (ViaOpenConnect(Connection))
	{
		S.bConnected = Oc.bConnected;
		S.bReady = Oc.bConnected && Oc.Ready == 1;
		S.Device = Oc.Device;
		S.State = Oc.State;
		const TCHAR* Who = Connection == EOTGConnection::Rela ? TEXT("rēlā") : Connection == EOTGConnection::Rapsodo ? TEXT("the MLM2PRO Connector")
			: Connection == EOTGConnection::ProTee ? TEXT("VX Connector") : Connection == EOTGConnection::R50 ? TEXT("the R50 Connector") : TEXT("FS Golf");
		S.Text = !Oc.PortError.IsEmpty() ? Oc.PortError : !Oc.bConnected ? FString::Printf(TEXT("Waiting for %s on port %d"), Who, OpenConnectPort) : S.bReady ? TEXT("ready") : TEXT("connected, not ready");
	}
	else if (bDeviceOff)
	{
		S.State = TEXT("off");
		S.Text = TEXT("disconnected");
	}
	else if (Connection == EOTGConnection::Direct)
	{
		S.bConnected = D.bConnected;
		S.bReady = D.State == TEXT("ready");
		S.Device = D.Model.IsEmpty() ? TEXT("Mevo+") : (D.Model + TEXT(" ") + D.Ssid).TrimEnd();
		S.Battery = D.Battery;
		S.State = D.State;
		S.Text = DirectText(D.State);
		S.Error = D.Error;
		S.Mode = D.Mode;
		S.Tilt = D.Tilt; S.Roll = D.Roll; S.TempC = D.TempC;
		S.DeviceText = D.LastText;
	}
	else
	{
		// the bridge's own progress until it has the device; then whether the device says it's ready
		const FOTGLMDeviceState B = BridgeOut ? BridgeOut->Read() : FOTGLMDeviceState();
		const bool bLive = D.State == TEXT("connected");
		const bool bFound = !Bridge || B.State == TEXT("ready");
		S.bConnected = bLive && bFound;
		S.bReady = bLive && bFound && D.Ready != 0;
		S.Device = !D.Model.IsEmpty() ? D.Model : FOTGBridgeProcess::NameOf(KindName(Connection));
		S.Battery = D.Battery;
		if (!bFound) { S.State = B.State; S.Text = B.Text; }
		else if (bLive) { S.State = D.Ready == 0 ? TEXT("connected") : TEXT("ready"); S.Text = D.Ready == 0 ? TEXT("connected, not ready") : TEXT("ready"); }
		else { S.State = D.State; S.Text = D.Text; }
		S.Error = !D.Error.IsEmpty() ? D.Error : B.Error;
	}
	if (!Same(S, Status))
	{
		const bool bReadyChanged = S.bReady != Status.bReady || S.State != Status.State;
		Status = S;
		if (bReadyChanged) UE_LOG(LogOTGLM, Display, TEXT("Launch monitor %s: %s%s"), KindName(S.Connection), *S.Text, S.Error.IsEmpty() ? TEXT("") : *(TEXT(" (") + S.Error + TEXT(")")));
		OnStatus.Broadcast(Status);
	}
}

bool UOTGLaunchMonitorSubsystem::Tick(float)
{
	const double Now = FPlatformTime::Seconds();
	if (Frp) Frp->Tick(Now);
	if (Bridge) Bridge->Tick(Now);
	// Shots from OpenConnect always count (whatever the connection), as in the web version
	if (OcOut) for (const FOTGShot& S : OcOut->TakeShots()) Deliver(S);
	if (DevOut) for (const FOTGShot& S : DevOut->TakeShots()) Deliver(S);
	if (DevOut)
		for (const FOTGShot& S : DevOut->TakeShotUpdates())
		{
			UE_LOG(LogOTGLM, Display, TEXT("Shot update (%s #%d, full result): %s"), *S.Source, S.ShotNumber, *OTGShotLine(S));
			OnShotUpdateNative.Broadcast(S);
			OnShotUpdate.Broadcast(S);
		}
	if (DevOut)
		for (const FString& N : DevOut->TakeNotices())
		{
			UE_LOG(LogOTGLM, Display, TEXT("Notice: %s"), *N);
			OnNoticeNative.Broadcast(N);
		}
	if (ClipDue && Now >= ClipDue)
	{
		ClipDue = 0;
		TSharedRef<FOTGSwingClip> C = MakeShared<FOTGSwingClip>();
		TArray<double> At;
		if (UseMevoCam()) { if (MevoVideo) MevoVideo->Recent(ClipShotAt - 3.5, Now, C->Jpegs, At); }
		else if (Webcam) Webcam->Recent(ClipShotAt - 3.5, Now, C->Jpegs, At);
		if (At.Num() >= 2)
		{
			for (double A : At) C->Times.Add(A - At[0]);
			C->ShotT = ClipShotAt - At[0];
			C->Club = Club;
			C->Serial = ++ClipSerial;
			SwingClip = C;
			UE_LOG(LogOTGLM, Display, TEXT("Swing replay: %d pictures, %.1f s"), C->Jpegs.Num(), C->Length());
		}
	}
	Compose();
	for (int32 i = 0; i < ExecAt.Num();)
	{
		if (Now - StartedAt < ExecAt[i].Key) { i++; continue; }
		const FString Command = ExecAt[i].Value;
		ExecAt.RemoveAt(i);
		UE_LOG(LogOTGLM, Display, TEXT("(execat) %s"), *Command);
		if (GEngine) GEngine->Exec(GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr, *Command);
	}
	if (QuitAt && Now >= QuitAt)
	{
		QuitAt = 0;
		UE_LOG(LogOTGLM, Display, TEXT("(quitafter) quitting"));
		FPlatformMisc::RequestExit(false, TEXT("quitafter"));
	}
	return true;
}
