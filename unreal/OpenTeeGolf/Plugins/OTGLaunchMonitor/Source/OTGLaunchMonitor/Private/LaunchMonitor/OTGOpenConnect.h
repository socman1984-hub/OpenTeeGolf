// The OpenConnect listener (TCP 921): what FS Golf (and other connectors) send shots to, as in
// server.js. Back-to-back JSON messages; each is answered (200 received, 501 no ball speed), and on
// connecting (and when the player changes) the connector is told the player's club and handedness.
// Connectors in OpenGolfSim's dialect (help.opengolfsim.com/desktop/apis/shot-data) are told it as
// {"type":"player","data":{"club":{"id":"7I",...}}} with OpenGolfSim's club ids (3W, 4H, 7I).
// It keeps trying the port while another program has it.
// Saved/Logs/port921-log.txt (started afresh each run): the port, every connector that connects or
// leaves, every message both ways (identical heartbeats counted, not repeated) - release builds keep
// no log, so this is what a player sends when a connector says connected but no shots come.

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "HAL/ThreadSafeBool.h"
#include "OTGLMOutbox.h"

class FSocket;
class FRunnableThread;

class FOTGOpenConnectServer : public FRunnable
{
public:
	FOTGOpenConnectServer(int32 InPort, TSharedRef<FOTGLMOutbox> InOut);
	virtual ~FOTGOpenConnectServer() override;

	// The player, for the "Player Information" message (Handed RH/LH, Club DR..PT, yards)
	void SetPlayer(const FString& Handed, const FString& Club, double DistanceToTarget);

private:
	virtual uint32 Run() override;
	virtual void Stop() override { bRunning = false; }

	struct FClient
	{
		FSocket* Sock = nullptr;
		FString Addr;
		TArray<uint8> Buf;
		// Speaks OpenGolfSim's dialect ({"type":...}; rela set to "OpenGolfSim"): told the club by
		// {"type":"player"} instead of Code 201, which it ignores
		bool bOgs = false;
	};
	bool Listen();
	void Read(FClient& C);
	void Handle(FClient& C, const FString& Json);
	void Play(FClient& C, const struct FOTGBallData& D, int32 ShotNo, bool bAnswer);
	void SendJson(FClient& C, const FString& Json);
	FString PlayerJson(bool bOgs);
	void Publish();
	void Log(const FString& Line);
	void LogIn(const FClient& C, const FString& Json);
	void FlushRepeats();

	int32 Port;
	TSharedRef<FOTGLMOutbox> Out;
	FRunnableThread* Thread = nullptr;
	FThreadSafeBool bRunning = true;

	FCriticalSection PlayerLock;
	FString Handed = TEXT("RH"), Club = TEXT("DR");
	double Distance = 0;
	FThreadSafeBool bPlayerChanged = false;

	FSocket* Listener = nullptr;
	TArray<FClient> Clients;
	bool bReady = false, bBallDetected = false;
	FString Device;
	FString LastKey;
	double LastKeyAt = 0;

	TUniquePtr<FArchive> LogFile;
	FString LastIn;
	int32 Repeats = 0;
};
