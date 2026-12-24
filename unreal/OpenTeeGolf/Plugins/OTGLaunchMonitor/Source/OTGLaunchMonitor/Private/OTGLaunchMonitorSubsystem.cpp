// See OTGLaunchMonitorSubsystem.h.

#include "OTGLaunchMonitorSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Devices/OTGLMDevice.h"
#include "LaunchMonitor/OTGWebcam.h"
#include "LaunchMonitor/OTGOpenConnect.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY(LogOTGLM);

namespace
{
	bool SameNum(double A, double B) { return A == B || (FMath::IsNaN(A) && FMath::IsNaN(B)); }
	bool Same(const FOTGLaunchMonitorStatus& A, const FOTGLaunchMonitorStatus& B)
	{
		return A.Connection == B.Connection && A.bConnected == B.bConnected && A.bReady == B.bReady && A.Device == B.Device && A.Battery == B.Battery
			&& A.State == B.State && A.Text == B.Text && A.Error == B.Error && A.Mode == B.Mode && A.PortError == B.PortError
			&& SameNum(A.Tilt, B.Tilt) && SameNum(A.Roll, B.Roll) && SameNum(A.TempC, B.TempC) && A.TiltTarget == B.TiltTarget && A.DeviceText == B.DeviceText && A.LastShotAt == B.LastShotAt;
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
			UE_LOG(LogOTGLM, Display, TEXT("%s: %s%s%s (state %s%s%s)%s"), *St.Connection, St.bConnected ? TEXT("connected") : TEXT("not connected"), St.bReady ? TEXT(", ready") : TEXT(""),
				St.Device.IsEmpty() ? TEXT("") : *(TEXT(", ") + St.Device), *St.State, St.Mode.IsEmpty() ? TEXT("") : *(TEXT(", mode ") + St.Mode),
				St.Battery >= 0 ? *FString::Printf(TEXT(", battery %d%%"), St.Battery) : TEXT(""), St.Error.IsEmpty() ? TEXT("") : *(TEXT(": ") + St.Error));
			if (!St.PortError.IsEmpty()) UE_LOG(LogOTGLM, Display, TEXT("OpenConnect: %s"), *St.PortError);
		}
	}));
	FAutoConsoleCommandWithWorldAndArgs ConnectCmd(TEXT("OTG.LM.Connect"), TEXT("OTG.LM.Connect <launch monitor> [address]: how shots arrive (OTG.LM.List: the launch monitors)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		UOTGLaunchMonitorSubsystem* S = Of(W);
		if (!S) return;
		if (A.Num() && S->SetConnection(A[0], A.Num() > 1 ? A[1] : FString())) return;
		TArray<FString> Ids;
		for (const FOTGLaunchMonitorInfo& I : S->LaunchMonitors()) Ids.Add(I.Id);
		UE_LOG(LogOTGLM, Warning, TEXT("OTG.LM.Connect %s [address]"), *FString::Join(Ids, TEXT("|")));
	}));
	FAutoConsoleCommandWithWorldAndArgs ListCmd(TEXT("OTG.LM.List"), TEXT("The launch monitors the game knows, and what each can do"), FCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		UOTGLaunchMonitorSubsystem* S = Of(W);
		if (!S) return;
		auto Can = [](EOTGLMAbility A) { return A == EOTGLMAbility::Yes ? TEXT("yes") : A == EOTGLMAbility::No ? TEXT("no") : TEXT("depends"); };
		for (const FOTGLaunchMonitorInfo& I : S->LaunchMonitors())
			UE_LOG(LogOTGLM, Display, TEXT("%s: %s (club data %s, putts %s, camera %s, %d settings)%s"), *I.Id, *I.Name, Can(I.ClubData), Can(I.Putts), Can(I.Camera), I.Settings.Num(), I.Id == S->GetConnection() ? TEXT(" (chosen)") : TEXT(""));
		UE_LOG(LogOTGLM, Display, TEXT("%s measures: club speed %s, face and path %s, attack angle %s, putts %s"), *S->GetConnection(), Can(S->Measures(EOTGLMMeasure::ClubSpeed)),
			Can(S->Measures(EOTGLMMeasure::FaceAndPath)), Can(S->Measures(EOTGLMMeasure::AttackAngle)), Can(S->Measures(EOTGLMMeasure::Putts)));
	}));
	FAutoConsoleCommandWithWorldAndArgs SetCmd(TEXT("OTG.LM.Set"), TEXT("OTG.LM.Set <setting> <number>: one of the chosen launch monitor's settings (saved); no argument lists them"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		UOTGLaunchMonitorSubsystem* S = Of(W);
		if (!S) return;
		if (A.Num() > 1) S->SetSettings({ { A[0], FCString::Atod(*A[1]) } });
		for (const FOTGLMSetting& X : S->GetInfo().Settings) UE_LOG(LogOTGLM, Display, TEXT("%s %g (%s)"), *X.Key, S->GetSetting(X.Key), *X.Label);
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
	FAutoConsoleCommandWithWorldAndArgs LiveViewCmd(TEXT("OTG.LM.LiveView"), TEXT("OTG.LM.LiveView 1|0: the launch monitor camera's live view on or off (Mevo+ directly)"), FCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (UOTGLaunchMonitorSubsystem* S = Of(W)) S->SetLiveView(!A.Num() || A[0] != TEXT("0"));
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
	if (GConfig->GetString(OTGLMSection, TEXT("Connection"), S, GGameUserSettingsIni)) Choose(S);
	GConfig->GetBool(OTGLMSection, TEXT("SwingCamera"), bSwingCam, GGameUserSettingsIni);
	GConfig->GetString(OTGLMSection, TEXT("SwingSource"), SwingSource, GGameUserSettingsIni);
	if (SwingSource.IsEmpty()) SwingSource = TEXT("auto");
	// (for this run only)
	const TCHAR* Cmd = FCommandLine::Get();
	if (FParse::Value(Cmd, TEXT("lm="), S)) { Choose(S); bThisRunOnly = true; }
	FParse::Value(Cmd, TEXT("ocport="), OpenConnectPort);
	if (FParse::Param(Cmd, TEXT("lmturn"))) Player->bTurn = true;
	for (const TSharedPtr<FOTGLMDevice>& D : Devices) D->Load();
	Seen.SetNum(Infos.Num());
	for (int32 i = 0; i < Infos.Num(); i++)
	{
		TArray<FString> N;
		if (!GConfig->GetString(OTGLMSection, *(TEXT("Seen_") + Infos[i].Id), S, GGameUserSettingsIni) || S.ParseIntoArray(N, TEXT(" ")) != 5) continue;
		auto At = [&](int32 k) { return FCString::Atoi(*N[k]); };
		Seen[i] = { At(0), At(1) != 0, At(2) != 0, At(3) != 0, At(4) != 0 };
	}
}

void UOTGLaunchMonitorSubsystem::SaveSettings()
{
	GConfig->SetString(OTGLMSection, TEXT("Connection"), *GetConnection(), GGameUserSettingsIni);
	GConfig->SetBool(OTGLMSection, TEXT("SwingCamera"), bSwingCam, GGameUserSettingsIni);
	GConfig->SetString(OTGLMSection, TEXT("SwingSource"), *SwingSource, GGameUserSettingsIni);
	for (const TSharedPtr<FOTGLMDevice>& D : Devices) D->Save();
	GConfig->Flush(false, GGameUserSettingsIni);
}

// ------------------------------------------------------------------ lifecycle

void UOTGLaunchMonitorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Player = MakeShared<FOTGLMPlayer>();
	for (const TSharedRef<FOTGLMDevice>& D : OTGMakeLaunchMonitors())
	{
		D->Player = Player.Get();
		Devices.Add(D);
		Infos.Add(D->Info(OpenConnectPort));
	}
	check(Devices.Num());   // (their files register them: Private/Devices)
	Choose(TEXT("fsgolf"));
	LoadSettings();
	for (int32 i = 0; i < Devices.Num(); i++) Infos[i] = Devices[i]->Info(OpenConnectPort);   // (-ocport may have changed it)
	RefreshSwingCameras();
	StartedAt = FPlatformTime::Seconds();
	OcOut = MakeShared<FOTGLMOutbox>();
	OpenConnect = MakeShared<FOTGOpenConnectServer>(OpenConnectPort, OcOut.ToSharedRef());
	OpenConnect->SetPlayer(Player->Handed, Player->Club, Player->DistanceYd);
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
	UE_LOG(LogOTGLM, Display, TEXT("Launch monitor: %s"), *GetConnection());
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
	Device().Stop();
}

void UOTGLaunchMonitorSubsystem::StartDevice()
{
	StopDevice();
	if (bDeviceOff) return;
	Device().Start();
	Compose();
}

// ------------------------------------------------------------------ the game's side

FOTGLMDevice& UOTGLaunchMonitorSubsystem::Device() const
{
	return *Devices[Chosen];
}

bool UOTGLaunchMonitorSubsystem::Choose(const FString& Id)
{
	const int32 i = Infos.IndexOfByPredicate([&](const FOTGLaunchMonitorInfo& I) { return I.Id.Equals(Id, ESearchCase::IgnoreCase); });
	if (i != INDEX_NONE) Chosen = i;
	return i != INDEX_NONE;
}

bool UOTGLaunchMonitorSubsystem::SetConnection(const FString& Id, const FString& Address)
{
	const int32 Was = Chosen;
	if (!Choose(Id)) return false;
	Devices[Was]->Stop();
	if (!Address.IsEmpty()) Device().SetAddress(Address);
	bDeviceOff = false;
	SaveSettings();
	UE_LOG(LogOTGLM, Display, TEXT("Launch monitor: %s"), *GetConnection());
	StartDevice();
	ApplyCamera();
	return true;
}

FString UOTGLaunchMonitorSubsystem::GetAddress() const
{
	return Device().GetAddress();
}

double UOTGLaunchMonitorSubsystem::GetSetting(const FString& Key) const
{
	return Device().Get(Key);
}

EOTGLMAbility UOTGLaunchMonitorSubsystem::Measures(EOTGLMMeasure What) const
{
	const FOTGLaunchMonitorInfo& I = GetInfo();
	const FSeen& N = Seen[Chosen];
	if (What == EOTGLMMeasure::Putts) return I.Putts != EOTGLMAbility::Unknown ? I.Putts : N.bPutt ? EOTGLMAbility::Yes : EOTGLMAbility::Unknown;
	if (What == EOTGLMMeasure::ClubSpeed && I.ClubData != EOTGLMAbility::Unknown) return I.ClubData;
	const bool bHad = What == EOTGLMMeasure::ClubSpeed ? N.bSpeed : What == EOTGLMMeasure::FaceAndPath ? N.bFace : N.bAttack;
	return bHad ? EOTGLMAbility::Yes : N.Shots >= SeenEnough ? EOTGLMAbility::No : EOTGLMAbility::Unknown;
}

void UOTGLaunchMonitorSubsystem::Learn(const FOTGShot& Shot)
{
	// (not a test shot, nor one that came through OpenConnect while another device is chosen; and a fast
	// shot waits for its full result, with the club in it)
	if (Shot.Source == TEXT("test") || Shot.bEarly || (Shot.Source == TEXT("launch-monitor")) == GetInfo().bCanDisconnect) return;
	FSeen N = Seen[Chosen];
	if (Player->Club == TEXT("PT")) N.bPutt = true;
	else
	{
		N.Shots = FMath::Min(N.Shots + 1, SeenEnough);
		// (some send zeros for what they didn't measure)
		const FOTGClubData& C = Shot.Club;
		auto Has = [](double V) { return FMath::IsFinite(V) && V != 0; };
		N.bSpeed |= C.bValid && Has(C.SpeedMph);
		N.bFace |= C.bValid && FMath::IsFinite(C.FaceToTarget) && FMath::IsFinite(C.Path) && (C.FaceToTarget != 0 || C.Path != 0);
		N.bAttack |= C.bValid && Has(C.AngleOfAttack);
	}
	FSeen& W = Seen[Chosen];
	const bool bNew = N.Shots != W.Shots || N.bSpeed != W.bSpeed || N.bFace != W.bFace || N.bAttack != W.bAttack || N.bPutt != W.bPutt;
	W = N;
	if (!bNew || bThisRunOnly) return;
	GConfig->SetString(OTGLMSection, *(TEXT("Seen_") + GetConnection()), *FString::Printf(TEXT("%d %d %d %d %d"), N.Shots, N.bSpeed, N.bFace, N.bAttack, N.bPutt), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UOTGLaunchMonitorSubsystem::SetSettings(const TMap<FString, double>& Values)
{
	Device().Set(Values);
	SaveSettings();
}

void UOTGLaunchMonitorSubsystem::SetPlayer(const FString& InClub, double InDistanceYd, bool bLeftHanded)
{
	Player->Club = InClub;
	Player->DistanceYd = InDistanceYd;
	Player->Handed = bLeftHanded ? TEXT("LH") : TEXT("RH");
	PlayerChanged();
}

void UOTGLaunchMonitorSubsystem::PlayerChanged()
{
	if (OpenConnect) OpenConnect->SetPlayer(Player->Handed, Player->Club, Player->DistanceYd);
	Device().PlayerChanged();
}

void UOTGLaunchMonitorSubsystem::SetTurn(bool bReady)
{
	Player->bTurn = bReady;
	Device().TurnChanged();
	PlayerChanged();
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

// ------------------------------------------------------------------ the cameras

void UOTGLaunchMonitorSubsystem::SetLiveView(bool bOn)
{
	bLiveView = bOn && HasOwnCamera() && !bDeviceOff;
	ApplyCamera();
}

bool UOTGLaunchMonitorSubsystem::HasOwnCamera() const
{
	return GetInfo().Camera == EOTGLMAbility::Yes;
}

const FOTGLaunchMonitorInfo* UOTGLaunchMonitorSubsystem::CameraOwner(const FString& Source) const
{
	return Infos.FindByPredicate([&](const FOTGLaunchMonitorInfo& I) { return I.Camera == EOTGLMAbility::Yes && I.CameraId == Source; });
}

bool UOTGLaunchMonitorSubsystem::HasSwingCamera() const
{
	return HasOwnCamera() || Cams.Num() > 0;
}

void UOTGLaunchMonitorSubsystem::SetSwingCamera(bool bOn)
{
	bSwingCam = bOn;
	SaveSettings();
	ApplyCamera();
}

bool UOTGLaunchMonitorSubsystem::UseOwnCamera() const
{
	return HasOwnCamera() && (SwingSource == TEXT("auto") || SwingSource == GetInfo().CameraId);
}

FString UOTGLaunchMonitorSubsystem::WebcamId() const
{
	if (UseOwnCamera() || CameraOwner(SwingSource)) return FString();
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
	const FString Own = HasOwnCamera() ? GetInfo().CameraOf : FString();
	Labels = { !Own.IsEmpty() ? FString::Printf(TEXT("Automatic (the %s camera)"), *Own) : FString(Cams.Num() ? TEXT("Automatic (the first webcam)") : TEXT("Automatic (none found)")) };
	if (!Own.IsEmpty()) { Ids.Add(GetInfo().CameraId); Labels.Add(FString::Printf(TEXT("The %s camera"), *Own)); }
	for (const FCam& C : Cams) { Ids.Add(C.Id); Labels.Add(C.Name.IsEmpty() ? FString(TEXT("A webcam")) : C.Name); }
	// (a webcam chosen before and not plugged in now: still listed, so the choice reads as it is)
	if (!Ids.Contains(SwingSource))
	{
		const FOTGLaunchMonitorInfo* Of = CameraOwner(SwingSource);
		Ids.Add(SwingSource);
		Labels.Add(Of ? FString::Printf(TEXT("The %s camera (not connected directly)"), *Of->CameraOf) : FString(TEXT("A webcam not plugged in")));
	}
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
	if (HasOwnCamera()) Device().SetCamera(!bDeviceOff && (bLiveView || (bSwingCam && UseOwnCamera())));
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
	if (!UseOwnCamera())
	{
		if (const FOTGLaunchMonitorInfo* Of = CameraOwner(SwingSource)) return FString::Printf(TEXT("The %s camera needs the %s connected directly: pick a webcam instead."), *Of->CameraOf, *Of->CameraOf);
		if (WebcamId().IsEmpty()) return TEXT("The webcam chosen isn't plugged in: plug it in, or pick another.");
		if (Webcam && Webcam->HasPictures()) return FString();
		const FString E = Webcam ? Webcam->GetError() : FString();
		return E.IsEmpty() ? FString(TEXT("Starting the webcam...")) : FString::Printf(TEXT("Webcam: %s"), *E);
	}
	return Device().CameraText(false);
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
	C->Club = Player->Club;
	C->Serial = ++ClipSerial;
	SwingClip = C;
	UE_LOG(LogOTGLM, Display, TEXT("Swing replay: test clip made (%d pictures)"), C->Jpegs.Num());
}

FString UOTGLaunchMonitorSubsystem::GetLiveViewText() const
{
	return bLiveView ? Device().CameraText(true) : FString();
}

bool UOTGLaunchMonitorSubsystem::TakeLiveViewFrame(int32& InOutSerial, TArray64<uint8>& OutBgra, int32& OutW, int32& OutH)
{
	return bLiveView && Device().TakeFrame(InOutSerial, OutBgra, OutW, OutH);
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
	Learn(Shot);
	UE_LOG(LogOTGLM, Display, TEXT("Shot (%s%s%s): %s"), *Shot.Source, Shot.ShotNumber >= 0 ? *FString::Printf(TEXT(" #%d"), Shot.ShotNumber) : TEXT(""), Shot.bEarly ? TEXT(", early") : TEXT(""), *OTGShotLine(Shot));
	// (every number, for tests)
	UE_LOG(LogOTGLM, Log, TEXT("OTGSHOT {\"source\":\"%s\",\"device\":\"%s\",\"shotNumber\":%d,\"speedMph\":%s,\"vla\":%s,\"hla\":%s,\"backSpin\":%s,\"sideSpin\":%s,\"totalSpin\":%s,\"spinAxis\":%s,\"carryYd\":%s,\"clubSpeedMph\":%s}"),
		*Shot.Source, *Shot.Device.Replace(TEXT("\""), TEXT("'")), Shot.ShotNumber, *Num(Shot.SpeedMph), *Num(Shot.VLA), *Num(Shot.HLA), *Num(Shot.BackSpin), *Num(Shot.SideSpin),
		*Num(Shot.TotalSpin), *Num(Shot.SpinAxis), *Num(Shot.LmCarryYd >= 0 ? Shot.LmCarryYd : NAN), *Num(Shot.Club.bValid ? Shot.Club.SpeedMph : NAN));
	// (the swing replay: the camera's last seconds cut once the shot's follow-through is in)
	const bool bPictures = UseOwnCamera() ? Device().HasPictures() : Webcam && Webcam->HasPictures();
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
	S.Connection = GetConnection();
	S.LastShotAt = Status.LastShotAt;
	const FOTGLMDeviceState Oc = OcOut ? OcOut->Read() : FOTGLMDeviceState();
	S.PortError = Oc.PortError;
	if (bDeviceOff && GetInfo().bCanDisconnect)
	{
		S.State = TEXT("off");
		S.Text = TEXT("disconnected");
	}
	else Device().Fill(S, Oc, OpenConnectPort);
	if (!Same(S, Status))
	{
		const bool bReadyChanged = S.bReady != Status.bReady || S.State != Status.State;
		Status = S;
		if (bReadyChanged) UE_LOG(LogOTGLM, Display, TEXT("Launch monitor %s: %s%s"), *S.Connection, *S.Text, S.Error.IsEmpty() ? TEXT("") : *(TEXT(" (") + S.Error + TEXT(")")));
		OnStatus.Broadcast(Status);
	}
}

bool UOTGLaunchMonitorSubsystem::Tick(float)
{
	const double Now = FPlatformTime::Seconds();
	Device().Tick(Now);
	// Shots from OpenConnect always count (whatever the connection), as in the web version
	if (OcOut) for (const FOTGShot& S : OcOut->TakeShots()) Deliver(S);
	// (held here: a shot could lead the game to choose another device, which renews its own)
	const TSharedRef<FOTGLMOutbox> DevOut = Device().Out;
	for (const FOTGShot& S : DevOut->TakeShots()) Deliver(S);
	for (const FOTGShot& S : DevOut->TakeShotUpdates())
	{
		UE_LOG(LogOTGLM, Display, TEXT("Shot update (%s #%d, full result): %s"), *S.Source, S.ShotNumber, *OTGShotLine(S));
		Learn(S);
		OnShotUpdateNative.Broadcast(S);
		OnShotUpdate.Broadcast(S);
	}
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
		if (UseOwnCamera()) Device().Recent(ClipShotAt - 3.5, Now, C->Jpegs, At);
		else if (Webcam) Webcam->Recent(ClipShotAt - 3.5, Now, C->Jpegs, At);
		if (At.Num() >= 2)
		{
			for (double A : At) C->Times.Add(A - At[0]);
			C->ShotT = ClipShotAt - At[0];
			C->Club = Player->Club;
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
