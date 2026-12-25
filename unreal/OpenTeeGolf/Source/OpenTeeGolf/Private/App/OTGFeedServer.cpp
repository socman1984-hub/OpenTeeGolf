// See OTGFeedServer.h.

#include "App/OTGFeedServer.h"

#include "HAL/PlatformProcess.h"
#include "HAL/RunnableThread.h"
#include "IPAddress.h"
#include "Misc/Base64.h"
#include "Misc/SecureHash.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGFeed, Log, All);

namespace
{
	constexpr int32 MaxFeedClients = 8, MaxFeedRequest = 8192, MaxFeedFrame = 65536, MaxFeedWaiting = 1 << 20;

	ISocketSubsystem* FeedSockets() { return ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM); }

	void FeedRaw(TArray<uint8>& To, const FString& S)
	{
		const FTCHARToUTF8 U(*S);
		To.Append((const uint8*)U.Get(), U.Length());
	}

	// Only pages served from this PC: a browser says which site a page came from, and any website could
	// otherwise read the players' names and scores. Programs that aren't browsers send no Origin
	bool FeedOriginOk(const FString& Origin)
	{
		if (Origin.IsEmpty()) return true;
		FString Scheme, Host;
		if (!Origin.Split(TEXT("://"), &Scheme, &Host)) return false;
		if (Host.StartsWith(TEXT("[::1]"))) return true;
		FString Name;
		if (!Host.Split(TEXT(":"), &Name, nullptr)) Name = Host;
		return Name.Equals(TEXT("localhost"), ESearchCase::IgnoreCase) || Name == TEXT("127.0.0.1");
	}
}

FOTGFeedServer::FOTGFeedServer(int32 InPort, const FString& InHello)
	: Port(InPort), Hello(InHello)
{
	Thread = FRunnableThread::Create(this, TEXT("OTG live feed"), 0, TPri_BelowNormal);
}

FOTGFeedServer::~FOTGFeedServer()
{
	if (Thread)
	{
		Thread->Kill(true);
		delete Thread;
	}
}

bool FOTGFeedServer::Listen()
{
	ISocketSubsystem* SS = FeedSockets();
	TSharedRef<FInternetAddr> Addr = SS->CreateInternetAddr();
	bool bOk = false;
	Addr->SetIp(TEXT("127.0.0.1"), bOk);
	Addr->SetPort(Port);
	FSocket* S = SS->CreateSocket(NAME_Stream, TEXT("OTG live feed"), Addr->GetProtocolType());
	if (!S) return false;
	if (!S->Bind(*Addr) || !S->Listen(8))
	{
		if (!bSaidBusy) { UE_LOG(LogOTGFeed, Warning, TEXT("Live feed: can't listen on port %d (%s). Trying again every few seconds."), Port, SS->GetSocketError()); }
		bSaidBusy = true;
		S->Close();
		SS->DestroySocket(S);
		return false;
	}
	S->SetNonBlocking(true);
	Listener = S;
	UE_LOG(LogOTGFeed, Display, TEXT("Live feed: ws://127.0.0.1:%d"), Port);
	return true;
}

uint32 FOTGFeedServer::Run()
{
	ISocketSubsystem* SS = FeedSockets();
	double NextTry = 0;
	while (bRunning)
	{
		const double Now = FPlatformTime::Seconds();
		if (!Listener && Now >= NextTry && !Listen()) NextTry = Now + 5;
		bool bPending = false;
		while (Listener && Listener->HasPendingConnection(bPending) && bPending)
		{
			FSocket* S = Listener->Accept(TEXT("OTG live feed client"));
			if (!S) break;
			if (List.Num() >= MaxFeedClients) { S->Close(); SS->DestroySocket(S); continue; }
			S->SetNonBlocking(true);
			S->SetNoDelay(true);
			FClient& C = List.AddDefaulted_GetRef();
			C.Sock = S;
			C.Since = Now;
		}
		for (FClient& C : List)
		{
			Read(C);
			// (never said what it wanted)
			if (C.Sock && !C.bOpen && Now - C.Since > 10) Drop(C);
		}
		FString Json;
		while (Out.Dequeue(Json))
			for (FClient& C : List) if (C.Sock && C.bOpen && !C.bClosing) Text(C, Json);
		for (FClient& C : List) Flush(C);
		List.RemoveAll([](const FClient& C) { return !C.Sock; });
		int32 N = 0;
		for (const FClient& C : List) N += C.bOpen ? 1 : 0;
		Count = N;
		FPlatformProcess::Sleep(0.01f);
	}
	for (FClient& C : List) Drop(C);
	List.Reset();
	Count = 0;
	if (Listener) { Listener->Close(); SS->DestroySocket(Listener); Listener = nullptr; }
	return 0;
}

void FOTGFeedServer::Drop(FClient& C)
{
	if (!C.Sock) return;
	C.Sock->Close();
	FeedSockets()->DestroySocket(C.Sock);
	C.Sock = nullptr;
	if (C.bOpen) { UE_LOG(LogOTGFeed, Display, TEXT("Live feed: a program disconnected")); }
}

void FOTGFeedServer::Read(FClient& C)
{
	uint8 Buf[4096];
	while (C.Sock && !C.bClosing)
	{
		int32 N = 0;
		if (!C.Sock->Recv(Buf, sizeof(Buf), N)) return Drop(C);
		if (N <= 0) break;
		C.In.Append(Buf, N);
		if (C.In.Num() > MaxFeedFrame + MaxFeedRequest) return Drop(C);
	}
	if (!C.Sock || C.bClosing) return;
	if (!C.bOpen && !Handshake(C)) return;
	Frames(C);
}

bool FOTGFeedServer::Handshake(FClient& C)
{
	int32 End = INDEX_NONE;
	for (int32 i = 0; i + 3 < C.In.Num(); i++)
		if (C.In[i] == '\r' && C.In[i + 1] == '\n' && C.In[i + 2] == '\r' && C.In[i + 3] == '\n') { End = i; break; }
	if (End == INDEX_NONE)
	{
		if (C.In.Num() > MaxFeedRequest) Drop(C);
		return false;
	}
	const FUTF8ToTCHAR U((const ANSICHAR*)C.In.GetData(), End);
	const FString Request(U.Length(), U.Get());
	C.In.RemoveAt(0, End + 4);
	TArray<FString> Lines;
	Request.ParseIntoArray(Lines, TEXT("\r\n"));
	TMap<FString, FString> H;
	for (int32 i = 1; i < Lines.Num(); i++)
	{
		FString K, V;
		if (Lines[i].Split(TEXT(":"), &K, &V)) H.Add(K.TrimStartAndEnd().ToLower(), V.TrimStartAndEnd());
	}
	auto Refuse = [&](const TCHAR* Status, const FString& Why) {
		FeedRaw(C.Out, FString::Printf(TEXT("HTTP/1.1 %s\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s"), Status, Why.Len(), *Why));
		C.bClosing = true;
		return false;
	};
	if (!FeedOriginOk(H.FindRef(TEXT("origin")))) return Refuse(TEXT("403 Forbidden"), TEXT("Only pages served from this PC can read the live feed."));
	const FString Key = H.FindRef(TEXT("sec-websocket-key"));
	if (Key.IsEmpty() || !H.FindRef(TEXT("upgrade")).Contains(TEXT("websocket")))
		return Refuse(TEXT("426 Upgrade Required"), TEXT("Big Splash Golf's live feed: connect to it with a WebSocket."));
	const FTCHARToUTF8 K(*(Key + TEXT("258EAFA5-E914-47DA-95CA-C5AB0DC85B11")));
	uint8 Hash[20];
	FSHA1::HashBuffer(K.Get(), K.Length(), Hash);
	FeedRaw(C.Out, FString::Printf(TEXT("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n"), *FBase64::Encode(Hash, 20)));
	Text(C, Hello);
	C.bOpen = true;
	Joins++;
	UE_LOG(LogOTGFeed, Display, TEXT("Live feed: a program connected"));
	return true;
}

void FOTGFeedServer::Frames(FClient& C)
{
	while (C.In.Num() >= 2)
	{
		const uint8 Op = C.In[0] & 0x0F;
		int64 Len = C.In[1] & 0x7F;
		int32 At = 2;
		if (Len == 126)
		{
			if (C.In.Num() < 4) return;
			Len = C.In[2] << 8 | C.In[3];
			At = 4;
		}
		// (a client's frames are always masked, and it has nothing long to say)
		if (!(C.In[1] & 0x80) || Len > MaxFeedFrame || (C.In[1] & 0x7F) == 127) return Drop(C);
		if (C.In.Num() < At + 4 + Len) return;
		uint8 Mask[4];
		FMemory::Memcpy(Mask, C.In.GetData() + At, 4);
		At += 4;
		TArray<uint8> Data(C.In.GetData() + At, int32(Len));
		for (int32 i = 0; i < Data.Num(); i++) Data[i] ^= Mask[i & 3];
		C.In.RemoveAt(0, At + int32(Len));
		if (Op == 0x8)
		{
			Frame(C, 0x8, Data.GetData(), FMath::Min(Data.Num(), 2));   // (its reason back, and done)
			C.bClosing = true;
			return;
		}
		if (Op == 0x9) Frame(C, 0xA, Data.GetData(), FMath::Min(Data.Num(), 125));
	}
}

void FOTGFeedServer::Frame(FClient& C, uint8 Op, const uint8* Data, int32 Num)
{
	C.Out.Add(0x80 | Op);
	if (Num < 126) C.Out.Add(uint8(Num));
	else if (Num < 65536) { C.Out.Add(126); C.Out.Add(uint8(Num >> 8)); C.Out.Add(uint8(Num)); }
	else
	{
		C.Out.Add(127);
		for (int32 i = 7; i >= 0; i--) C.Out.Add(uint8(uint64(Num) >> (8 * i)));
	}
	if (Num > 0) C.Out.Append(Data, Num);
}

void FOTGFeedServer::Text(FClient& C, const FString& Json)
{
	const FTCHARToUTF8 U(*Json);
	Frame(C, 0x1, (const uint8*)U.Get(), U.Length());
}

void FOTGFeedServer::Flush(FClient& C)
{
	while (C.Sock && C.Out.Num())
	{
		int32 Sent = 0;
		if (!C.Sock->Send(C.Out.GetData(), C.Out.Num(), Sent))
		{
			if (FeedSockets()->GetLastErrorCode() != SE_EWOULDBLOCK) return Drop(C);
			break;
		}
		if (Sent <= 0) break;
		C.Out.RemoveAt(0, Sent);
	}
	// (stopped reading: let go before it piles up)
	if (C.Out.Num() > MaxFeedWaiting || (C.bClosing && !C.Out.Num())) Drop(C);
}
