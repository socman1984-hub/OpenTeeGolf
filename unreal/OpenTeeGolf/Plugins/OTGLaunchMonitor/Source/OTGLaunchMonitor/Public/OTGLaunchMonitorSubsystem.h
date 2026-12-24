// Shots from the launch monitor, inside the game (what server.js does for the web version):
//
//  - OpenConnect: another program sends shots to TCP 921; always listening
//  - the launch monitor chosen: each is a file of its own in Private/Devices (its name, how to set it
//    up, what it can do, its settings and its connection); nothing here names one
//
// OnShot gets each shot (clamped; mph, degrees, rpm), OnStatus the connection's state. The game
// says what the player is hitting (SetPlayer: the Mevo+ detection mode follows the club and the
// distance) and when it's their turn (SetTurn: with "arm on turn", the Mevo+ is armed only then and
// stays disarmed after each shot until the next turn).
//
// The choice of connection and the Mevo+ setup are saved in GameUserSettings.ini
// [OpenTeeGolf.LaunchMonitor]. Command line (not saved): -lm=fsgolf|direct|r10|square|frp|rela|rapsodo|protee|r50 (OTG.LM.List),
// -mevo=host[:port], -frp=ws://..., -ocport=<n>, -bridgecmd="<program> <args>", -lmturn (start on
// the player's turn), -quitafter=<s>, -execat="<s>:<console command>|<s>:<command>...".
// Console: OTG.LM.Status, OTG.LM.List, OTG.LM.Connect <launch monitor> [address], OTG.LM.Set <setting> <number>, OTG.LM.Turn 0|1, OTG.LM.Player <club>
// [yards] [RH|LH], OTG.LM.Disconnect, OTG.LM.TestShot [mph vla hla spin axis], OTG.LM.LiveView 1|0, OTG.LM.SwingCam 1|0, OTG.LM.SwingSource auto|mevo|<webcam id>, OTG.LM.TestSwingClip.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LaunchMonitor/OTGLaunchMonitorTypes.h"
#include "OTGLaunchMonitorSubsystem.generated.h"

struct FOTGLMOutbox;
struct FOTGLMPlayer;
class FOTGLMDevice;
class FOTGOpenConnectServer;
class FOTGWebcam;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOTGShotEvent, const FOTGShot&, Shot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOTGLMStatusEvent, const FOTGLaunchMonitorStatus&, Status);

UCLASS()
class OTGLAUNCHMONITOR_API UOTGLaunchMonitorSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPROPERTY(BlueprintAssignable, Category = "OpenTeeGolf") FOTGShotEvent OnShot;
	UPROPERTY(BlueprintAssignable, Category = "OpenTeeGolf") FOTGLMStatusEvent OnStatus;
	TMulticastDelegate<void(const FOTGShot&)> OnShotNative;
	// Mevo+ fast shots: the full result of a shot that came through OnShot early (bEarly), the same
	// ShotNumber; the game flies that shot again with it
	UPROPERTY(BlueprintAssignable, Category = "OpenTeeGolf") FOTGShotEvent OnShotUpdate;
	TMulticastDelegate<void(const FOTGShot&)> OnShotUpdateNative;
	// A message for the player from the device right now (the Mevo+ saw a swing but couldn't read it)
	TMulticastDelegate<void(const FString&)> OnNoticeNative;

	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") FOTGLaunchMonitorStatus GetStatus() const { return Status; }

	// The launch monitors there are, in the page's order; and the one chosen
	const TArray<FOTGLaunchMonitorInfo>& LaunchMonitors() const { return Infos; }
	const FOTGLaunchMonitorInfo& GetInfo() const { return Infos[Chosen]; }
	// Choose one by its Id (saved). Address: where it is, if it has one (empty: keep). False: no such one
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") bool SetConnection(const FString& Id, const FString& Address = TEXT(""));
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") FString GetConnection() const { return GetInfo().Id; }
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") FString GetAddress() const;
	// Whether the chosen one measures something: what's known of it, else what its shots have had in them
	// (No after five full shots without; kept between runs). Unknown: too few shots to say
	EOTGLMAbility Measures(EOTGLMMeasure What) const;
	// The chosen one's own settings (FOTGLaunchMonitorInfo::Settings), by key; setting them saves them
	double GetSetting(const FString& Key) const;
	void SetSettings(const TMap<FString, double>& Values);

	// What the player is hitting: club (DR, W3, W5, H4, I4..I9, PW, GW, SW, LW, PT), yards to the target
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") void SetPlayer(const FString& Club, double DistanceYd, bool bLeftHanded);
	// Whether it's the player's turn to hit
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") void SetTurn(bool bReady);
	// The player disconnected the device (until ConnectDevice or a restart); and connecting again
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") void DisconnectDevice();
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") void ConnectDevice();
	// Live view (a launch monitor whose camera the game can see: the Mevo+ directly): the camera's
	// picture, for lining up the ball. Works armed or disarmed; off again when the device is
	// disconnected or changed. Not saved.
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") void SetLiveView(bool bOn);
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") bool IsLiveViewOn() const { return bLiveView; }
	// What the live view is doing while there's no picture ("Starting the camera..."), or why it
	// failed; empty once pictures arrive
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") FString GetLiveViewText() const;
	// The newest picture if it's newer than InOutSerial (BGRA, 8 bits a channel)
	bool TakeLiveViewFrame(int32& InOutSerial, TArray64<uint8>& OutBgra, int32& OutW, int32& OutH);
	// Swing replay: a camera kept running through the round and each shot's swing cut from it, ~3.5 s
	// before the shot came in to ~1.2 s after. The camera: the Mevo+'s own (connected directly - the only
	// launch monitor here that lets the game see its camera; it takes 10-30 s to start) or a webcam,
	// with any launch monitor (SetSwingSource). Saved
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") void SetSwingCamera(bool bOn);
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") bool GetSwingCamera() const { return bSwingCam; }
	// (whether there's a camera the game can use: the Mevo+ directly, or a webcam plugged in)
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") bool HasSwingCamera() const;
	// The swing camera: "auto" (the Mevo+'s own when it's connected directly, else the first webcam),
	// "mevo", or a webcam's ID. Saved. SwingCameras: the choices, and how each reads (Labels)
	void SetSwingSource(const FString& Source);
	FString GetSwingSource() const { return SwingSource; }
	TArray<FString> SwingCameras(TArray<FString>& Labels) const;
	void RefreshSwingCameras();   // (the webcams plugged in, looked for again)
	// What the swing camera is doing while it has no picture ("Starting the camera..."); empty once it has
	FString GetSwingCameraText() const;
	// The newest swing caught (null: none yet)
	TSharedPtr<const FOTGSwingClip> GetSwingClip() const { return SwingClip; }
	// One of a clip's pictures, decoded (BGRA, 8 bits a channel)
	static bool DecodePicture(const TArray<uint8>& Jpeg, TArray64<uint8>& OutBgra, int32& OutW, int32& OutH);
	// (testing: a made-up clip - a club swinging past a ball - as if the camera had caught it)
	void MakeTestSwingClip();
	// A shot as if from the launch monitor (no device needed)
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") void InjectShot(double SpeedMph, double VLA, double HLA, double TotalSpin, double SpinAxis);

	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") bool IsDeviceOff() const { return bDeviceOff; }
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf") int32 GetOpenConnectPort() const { return OpenConnectPort; }

private:
	bool Tick(float Dt);
	void LoadSettings();
	void SaveSettings();
	void StartDevice();  // the chosen launch monitor (OpenConnect runs regardless)
	void StopDevice();
	void PlayerChanged();
	void Deliver(const FOTGShot& Shot);
	void Compose();
	FOTGLMDevice& Device() const;   // (the chosen one)
	bool Choose(const FString& Id);
	void Learn(const FOTGShot& Shot);   // (what the shot had in it: Measures)

	// What each launch monitor's shots have had in them
	struct FSeen { int32 Shots = 0; bool bSpeed = false, bFace = false, bAttack = false, bPutt = false; };
	static constexpr int32 SeenEnough = 5;
	TArray<FSeen> Seen;                 // (one for each device)
	bool bThisRunOnly = false;          // (-lm=: a test's shots teach nothing lasting)

	TArray<TSharedPtr<FOTGLMDevice>> Devices;
	TArray<FOTGLaunchMonitorInfo> Infos;   // (one for each device)
	int32 Chosen = 0;
	TSharedPtr<FOTGLMPlayer> Player;
	int32 OpenConnectPort = 921;
	bool bDeviceOff = false, bLiveView = false, bSwingCam = false;
	void ApplyCamera();   // (the launch monitor's camera on while the live view or the swing replay wants it; the webcam while the swing replay does)
	bool HasOwnCamera() const;   // (the chosen launch monitor has one the game can see)
	bool UseOwnCamera() const;   // (and it's the swing replay's)
	const FOTGLaunchMonitorInfo* CameraOwner(const FString& Source) const; // (whose camera a saved swing source is; null: a webcam, or auto)
	FString WebcamId() const;
	FString SwingSource = TEXT("auto");
	struct FCam { FString Id, Name; };
	TArray<FCam> Cams;
	TSharedPtr<FOTGWebcam> Webcam;
	FString WebcamRunning;
	TSharedPtr<const FOTGSwingClip> SwingClip;
	double ClipShotAt = 0, ClipDue = 0;
	int32 ClipSerial = 0;
	TSharedPtr<FOTGLMOutbox> OcOut;
	// (shared pointers: they're only declared here)
	TSharedPtr<FOTGOpenConnectServer> OpenConnect;

	FOTGLaunchMonitorStatus Status;
	FTSTicker::FDelegateHandle TickHandle;
	double StartedAt = 0;
	TArray<TPair<double, FString>> ExecAt;
	double QuitAt = 0;
};
