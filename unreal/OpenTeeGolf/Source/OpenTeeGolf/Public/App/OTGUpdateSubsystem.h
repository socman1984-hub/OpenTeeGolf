// Keeping the game up to date from its GitHub releases, without downloading the whole game again.
//
// A release of the game lists its files - path, size, SHA-1, where to download it - in manifest.json
// (unreal/release_manifest.py writes it, unreal/publish_release.ps1 fills in the addresses). The
// installed game keeps its own copy next to OpenTeeGolf.exe. On start this asks GitHub for the
// newest release tagged unreal-v<version>, reads its manifest, and works out which files differ from
// (or are missing in) the installed game: only those are downloaded, into Update\staging, each
// checked against its SHA-1, and a download cut short carries on where it stopped. A running game
// can't replace its own files, so applying the update writes Update\apply.cmd, starts it, and quits:
// it waits for the game to close, moves the new files into place, and starts the game again.
//
// The release on GitHub is a small starter zip (everything but the tree scenery, whose files are
// too big for one zip there): the installed manifest lists the scenery, the files are missing, and
// the same download fetches them on the first start.
//
// On start the main menu holds a window over everything while this checks (a few seconds at most):
// an update found is offered there - Update now (downloaded with its progress shown, then put in
// place and the game started again) or Not now (the game as it is) - before the game starts.
//
// Testing: -updateurl=<a manifest's address> reads that manifest instead of asking GitHub;
// -updateauto downloads and restarts without asking; -noupdate turns it off; -scenerytest acts as
// if pakchunk1 were missing (the warnings photographed, Saved/Screenshots/noscenery_*.png). Nothing happens in the editor, or in a build without manifest.json.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/IHttpRequest.h"
#include "OTGUpdateSubsystem.generated.h"

UENUM()
enum class EOTGUpdateState : uint8
{
	Off,          // not an installed release (the editor, a build without manifest.json), or -noupdate
	Idle,
	Checking,
	UpToDate,
	Available,    // NewVersion, Bytes to download in Files files
	Downloading,  // Done of Bytes
	Ready,        // downloaded and checked: restart to apply
	Failed,       // Message says why
};

UCLASS()
class OPENTEEGOLF_API UOTGUpdateSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Ask for the newest release (bAsked: the player pressed the button - failures are shown)
	void Check(bool bAsked = false);
	// Fetch what's Available (bThenRestart: put it in place and start again as soon as it's in)
	void Download(bool bThenRestart = false);
	// Stop a download (what's in so far is kept: the next one carries on from there)
	void Cancel();
	// The start-up window (SOTGMainMenu): still to be shown - checking (a few seconds at most), an
	// update to offer, its download - or done with for this run
	bool StartupWindowOpen();
	void CloseStartupWindow() { bWindowDone = true; }
	// Not now: the menu's update bar left alone too until the game starts again
	void Decline() { bDeclined = true; bWindowDone = true; }
	bool WasDeclined() const { return bDeclined; }
	bool WillRestart() const { return bRestartWhenReady; }
	// Ready: quit, put the new files in place, start again
	void ApplyAndRestart();

	EOTGUpdateState GetState() const { return State; }
	FString InstalledVersion() const { return Installed.Version; }
	FString NewVersion() const { return Remote.Version; }
	int64 BytesToGet() const { return Bytes; }
	int64 BytesDone() const { return Done; }
	int32 FilesToGet() const { return Needed.Num(); }
	// (the scenery isn't there yet: the first start after installing)
	bool IsInstalling() const { return bInstalling; }
	// The scenery (pakchunk1 on: trees, turf, water, grass) missing or cut short in the installed
	// game - looked at on start, whatever GitHub answers. Without it every course loads bare: the
	// menu says so, and starting a round asks first (SOTGMainMenu::NoSceneryWindow).
	bool SceneryMissing() const { return MissingScenery > 0; }
	int32 SceneryFilesMissing() const { return MissingScenery; }
	int64 SceneryBytesMissing() const { return MissingSceneryBytes; }
	// Fetch the scenery now (and restart when it's in): asks GitHub first if it hasn't answered yet
	void GetScenery();
	bool WasAsked() const { return bAsked; }
	FString GetMessage() const { return Message; }
	// One line for the menu
	FString StatusLine() const;

private:
	struct FEntry
	{
		FString Path;   // relative to the game's folder, forward slashes
		int64 Size = 0;
		FString Sha1;
		FString Url;
	};
	struct FManifest
	{
		FString Version;
		FString Repo;   // owner/name on GitHub
		TArray<FEntry> Files;
		FString Text;   // as read
	};

	static bool Parse(const FString& Json, FManifest& Out);
	static FString Root();
	static FString Staging();
	static bool Newer(const FString& A, const FString& B);   // A newer than B
	static FString Sha1Of(const FString& File);

	// Several files download at once: a release can change thousands of small files (the Helper's
	// packages), and one at a time each costs a quarter of a second just to start - 0.41.0's 4300
	// took twenty minutes at 0% before its big files came
	static constexpr int32 Lanes = 8;
	static constexpr int32 MaxDrops = 5;
	struct FLane
	{
		int32 Item = INDEX_NONE;   // in Needed (INDEX_NONE: free)
		int64 Got = 0;             // of it so far, with what was there before
		// (a connection that drops is picked up again on its own, from where it stopped: Drops in a
		// row without a byte more since DroppedAt - only past MaxDrops is the player asked)
		int32 Drops = 0;
		int64 DroppedAt = -1;
		TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Req;
		TSharedPtr<FArchive> Writer;
	};

	void Fail(const FString& Why);
	void Get(const FString& Url, TFunction<void(int32, const FString&)> Then);
	void CheckFailed(const FString& Why);
	void ReleaseManifest(TArray<FString> Versions, int32 i);
	void GotManifest(const FString& Json);
	void StopLanes();
	void NextFile(int32 Lane);
	void StartFile(int32 Lane, bool bFresh);
	void FileDone(int32 Lane, bool bOk, int32 Code, bool bResumed);
	void Verified(int32 Lane, bool bOk);
	void CountDone();

	EOTGUpdateState State = EOTGUpdateState::Off;
	FManifest Installed, Remote;
	TArray<FEntry> Needed;
	FLane Lane[Lanes];
	int32 NextItem = 0, Finished = 0;
	uint32 Run = 0;   // (a download stopped: answers still on their way from it are ignored)
	int64 Bytes = 0, Done = 0, FinishedBytes = 0;
	bool bInstalling = false, bAsked = false;
	bool bAuto = false;   // (-updateauto: download and restart without asking - testing)
	bool bRestartWhenReady = false, bWindowDone = false, bDeclined = false;
	bool bGetWhenFound = false;   // (GetScenery before GitHub answered: downloaded when it does)
	int32 MissingScenery = 0;
	int64 MissingSceneryBytes = 0;
	void LookForScenery();
	double StartedAt = 0;
	FString Message;
	FString OverrideUrl;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Req;   // (checking)
};
