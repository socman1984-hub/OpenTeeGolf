// The live feed's WebSocket server (RFC 6455): on this PC only (127.0.0.1), one way - what clients send
// is read and dropped, so nothing outside can play the game through it. Its own thread, so clients are
// still answered while a course loads. See OTGLiveFeed.h for what it carries.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "HAL/Runnable.h"
#include <atomic>

class FSocket;

class FOTGFeedServer : public FRunnable
{
public:
	// Hello: sent to each client first
	FOTGFeedServer(int32 InPort, const FString& InHello);
	virtual ~FOTGFeedServer() override;

	void Send(const FString& Json) { Out.Enqueue(Json); }
	int32 Clients() const { return Count; }
	int32 Joined() const { return Joins; }   // (goes up with each new client: time to say how things stand)

	virtual uint32 Run() override;
	virtual void Stop() override { bRunning = false; }

private:
	struct FClient { FSocket* Sock = nullptr; bool bOpen = false, bClosing = false; double Since = 0; TArray<uint8> In, Out; };
	bool Listen();
	void Read(FClient& C);
	bool Handshake(FClient& C);   // (false: not all of it here yet, or refused)
	void Frames(FClient& C);
	void Flush(FClient& C);
	void Drop(FClient& C);
	static void Frame(FClient& C, uint8 Op, const uint8* Data, int32 Num);
	static void Text(FClient& C, const FString& Json);

	int32 Port;
	FString Hello;
	FSocket* Listener = nullptr;
	TArray<FClient> List;
	TQueue<FString> Out;
	std::atomic<bool> bRunning{ true };
	std::atomic<int32> Count{ 0 }, Joins{ 0 };
	bool bSaidBusy = false;
	class FRunnableThread* Thread = nullptr;
};
