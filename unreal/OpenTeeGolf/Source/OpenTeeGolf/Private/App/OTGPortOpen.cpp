// See OTGPortOpen.h.

#include "App/OTGPortOpen.h"

#include "Common/UdpSocketBuilder.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Interfaces/IPv4/IPv4Endpoint.h"
#include "IPAddress.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGPort, Log, All);

namespace
{
	ISocketSubsystem* PortSockets() { return ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM); }

	// ------------------------------------------------------------------ the code

	// (no I, O, 0 or 1: nothing that reads as something else)
	const TCHAR* const CodeChars = TEXT("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");

	int32 CodeValue(TCHAR C)
	{
		for (int32 i = 0; i < 32; i++) if (CodeChars[i] == C) return i;
		return -1;
	}
	// (a slip of one character is caught most of the time)
	uint32 CodeCheck(uint32 Ip, uint32 Port, uint32 Mod)
	{
		return ((Ip & 0xff) * 7 + ((Ip >> 8) & 0xff) * 5 + ((Ip >> 16) & 0xff) * 3 + (Ip >> 24) + Port * 11 + (Port >> 8) * 13 + 5) % Mod;
	}

	// ------------------------------------------------------------------ the router

	// A plain HTTP request to the router (on the home network), blocking; the answer whole
	bool Http(const FIPv4Endpoint& To, const FString& Request, FString& Out, FString* OutLocal = nullptr)
	{
		ISocketSubsystem* SS = PortSockets();
		FSocket* S = SS->CreateSocket(NAME_Stream, TEXT("OpenTeeGolf router"), FNetworkProtocolTypes::IPv4);
		if (!S) return false;
		bool bOk = false;
		S->SetNonBlocking(true);
		S->Connect(*To.ToInternetAddr());
		if (S->Wait(ESocketWaitConditions::WaitForWrite, FTimespan::FromSeconds(3)) && S->GetConnectionState() != SCS_ConnectionError)
		{
			if (OutLocal)
			{
				TSharedRef<FInternetAddr> Mine = SS->CreateInternetAddr();
				S->GetAddress(*Mine);
				*OutLocal = Mine->ToString(false);
			}
			const FTCHARToUTF8 Bytes(*Request);
			int32 Sent = 0, At = 0;
			const double Until = FPlatformTime::Seconds() + 4;
			while (At < Bytes.Length() && FPlatformTime::Seconds() < Until)
			{
				if (S->Send(reinterpret_cast<const uint8*>(Bytes.Get()) + At, Bytes.Length() - At, Sent) && Sent > 0) At += Sent;
				else FPlatformProcess::Sleep(0.01f);
			}
			TArray<uint8> In;
			const double ReadUntil = FPlatformTime::Seconds() + 4;
			while (At == Bytes.Length() && FPlatformTime::Seconds() < ReadUntil && In.Num() < (1 << 20))
			{
				if (!S->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(400)))
				{
					if (In.Num() && S->GetConnectionState() != SCS_Connected) break;
					continue;
				}
				uint8 Buf[4096];
				int32 Got = 0;
				if (!S->Recv(Buf, sizeof(Buf), Got) || Got <= 0) break;   // (closed: all of it)
				In.Append(Buf, Got);
				// (an answer that says how long it is: no waiting for the router to close)
				In.Add(0);
				const FString SoFar = UTF8_TO_TCHAR(reinterpret_cast<const char*>(In.GetData()));
				In.Pop();
				const int32 Head = SoFar.Find(TEXT("\r\n\r\n"));
				const int32 Len = SoFar.Find(TEXT("content-length:"), ESearchCase::IgnoreCase);
				if (Head > 0 && Len > 0 && Len < Head && In.Num() >= Head + 4 + FCString::Atoi(*SoFar.Mid(Len + 15))) break;
			}
			In.Add(0);
			Out = UTF8_TO_TCHAR(reinterpret_cast<const char*>(In.GetData()));
			bOk = Out.StartsWith(TEXT("HTTP/"));
		}
		S->Close();
		SS->DestroySocket(S);
		return bOk;
	}

	// "http://192.168.1.1:5000/desc.xml" taken apart
	bool SplitUrl(const FString& Url, FIPv4Endpoint& Host, FString& Path)
	{
		FString Rest = Url;
		if (!Rest.RemoveFromStart(TEXT("http://"), ESearchCase::IgnoreCase)) return false;
		int32 Slash;
		FString HostPart = Rest;
		Path = TEXT("/");
		if (Rest.FindChar(TEXT('/'), Slash)) { HostPart = Rest.Left(Slash); Path = Rest.Mid(Slash); }
		if (!HostPart.Contains(TEXT(":"))) HostPart += TEXT(":80");
		return FIPv4Endpoint::Parse(HostPart, Host);
	}

	FString Tag(const FString& Xml, const TCHAR* Name, int32 From = 0)
	{
		const FString Open = FString::Printf(TEXT("<%s>"), Name), Close = FString::Printf(TEXT("</%s>"), Name);
		const int32 A = Xml.Find(Open, ESearchCase::IgnoreCase, ESearchDir::FromStart, From);
		if (A < 0) return FString();
		const int32 B = Xml.Find(Close, ESearchCase::IgnoreCase, ESearchDir::FromStart, A);
		return B < 0 ? FString() : Xml.Mid(A + Open.Len(), B - A - Open.Len()).TrimStartAndEnd();
	}

	// The router's description: where it takes port requests, and for which of its services
	bool FindControl(const FString& Location, FString& OutControl, FString& OutService, FString& OutLocal)
	{
		FIPv4Endpoint Host;
		FString Path, Answer;
		if (!SplitUrl(Location, Host, Path)) return false;
		if (!Http(Host, FString::Printf(TEXT("GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n"), *Path, *Host.ToString()), Answer, &OutLocal)) return false;
		for (const TCHAR* Service : { TEXT("urn:schemas-upnp-org:service:WANIPConnection:2"), TEXT("urn:schemas-upnp-org:service:WANIPConnection:1"), TEXT("urn:schemas-upnp-org:service:WANPPPConnection:1") })
		{
			const int32 At = Answer.Find(Service, ESearchCase::IgnoreCase);
			if (At < 0) continue;
			FString Control = Tag(Answer, TEXT("controlURL"), At);
			if (Control.IsEmpty()) continue;
			if (!Control.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase))
			{
				FString Base = Tag(Answer, TEXT("URLBase"));
				if (Base.IsEmpty()) Base = TEXT("http://") + Host.ToString();
				Base.RemoveFromEnd(TEXT("/"));
				Control = Base + (Control.StartsWith(TEXT("/")) ? TEXT("") : TEXT("/")) + Control;
			}
			OutControl = Control;
			OutService = Service;
			return true;
		}
		return false;
	}

	// One request of the router's port service; false with the router's error number (0: no answer)
	bool Soap(const FString& Control, const FString& Service, const TCHAR* Action, const FString& Args, FString& Answer, int32& Error)
	{
		FIPv4Endpoint Host;
		FString Path;
		Error = 0;
		if (!SplitUrl(Control, Host, Path)) return false;
		const FString Body = FString::Printf(TEXT("<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n"),
			Action, *Service, *Args, Action);
		const FString Req = FString::Printf(TEXT("POST %s HTTP/1.1\r\nHost: %s\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s"),
			*Path, *Host.ToString(), *Service, Action, FTCHARToUTF8(*Body).Length(), *Body);
		if (!Http(Host, Req, Answer)) return false;
		if (Answer.StartsWith(TEXT("HTTP/1.1 200")) || Answer.StartsWith(TEXT("HTTP/1.0 200"))) return true;
		Error = FCString::Atoi(*Tag(Answer, TEXT("errorCode")));
		if (!Error) Error = -1;
		return false;
	}

	// The router, asked for on the home network (SSDP): where its description is
	FString FindRouter()
	{
		FSocket* S = FUdpSocketBuilder(TEXT("OpenTeeGolf router search")).AsNonBlocking().AsReusable().WithMulticastTtl(2).Build();
		if (!S) return FString();
		FString Location;
		const FIPv4Endpoint Everyone(FIPv4Address(239, 255, 255, 250), 1900);
		const TCHAR* Kinds[] = { TEXT("urn:schemas-upnp-org:device:InternetGatewayDevice:1"), TEXT("urn:schemas-upnp-org:device:InternetGatewayDevice:2"), TEXT("urn:schemas-upnp-org:service:WANIPConnection:1") };
		for (int32 Try = 0; Try < 2 && Location.IsEmpty(); Try++)
		{
			for (const TCHAR* Kind : Kinds)
			{
				const FString Ask = FString::Printf(TEXT("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s\r\n\r\n"), Kind);
				const FTCHARToUTF8 Bytes(*Ask);
				int32 Sent = 0;
				S->SendTo(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length(), Sent, *Everyone.ToInternetAddr());
			}
			const double Until = FPlatformTime::Seconds() + 1.5;
			while (Location.IsEmpty() && FPlatformTime::Seconds() < Until)
			{
				if (!S->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(200))) continue;
				uint8 Buf[2048];
				int32 Got = 0;
				TSharedRef<FInternetAddr> From = PortSockets()->CreateInternetAddr();
				if (!S->RecvFrom(Buf, sizeof(Buf) - 1, Got, *From) || Got <= 0) continue;
				Buf[Got] = 0;
				const FString Answer = UTF8_TO_TCHAR(reinterpret_cast<const char*>(Buf));
				// (only a gateway's answer: other things on the network answer searches too)
				if (!Answer.Contains(TEXT("InternetGatewayDevice"), ESearchCase::IgnoreCase) && !Answer.Contains(TEXT("WANIPConnection"), ESearchCase::IgnoreCase)) continue;
				TArray<FString> Lines;
				Answer.ParseIntoArrayLines(Lines);
				for (const FString& L : Lines) if (L.StartsWith(TEXT("location:"), ESearchCase::IgnoreCase)) Location = L.Mid(9).TrimStartAndEnd();
			}
		}
		S->Close();
		PortSockets()->DestroySocket(S);
		return Location;
	}

	// An address only the home network (or the provider's own network) uses: not one others can reach
	bool IsPrivate(const FString& Address)
	{
		FIPv4Address A;
		if (!FIPv4Address::Parse(Address, A)) return false;
		return A.A == 10 || (A.A == 172 && A.B >= 16 && A.B <= 31) || (A.A == 192 && A.B == 168) || (A.A == 100 && A.B >= 64 && A.B <= 127) || A.A == 127 || (A.A == 169 && A.B == 254);
	}
}

otg::net::FPortResult otg::net::OpenPort(int32 Port, const FString& What)
{
	FPortResult R;
	const FString Location = FindRouter();
	if (Location.IsEmpty())
	{
		R.Why = TEXT("The router didn't answer (UPnP is off, or it has none)");
		UE_LOG(LogOTGPort, Display, TEXT("No router answered the search"));
		return R;
	}
	FString Local;
	if (!FindControl(Location, R.Control, R.Service, Local) || Local.IsEmpty())
	{
		R.Why = TEXT("The router answered but doesn't open ports for games");
		UE_LOG(LogOTGPort, Warning, TEXT("No port service in %s"), *Location);
		return R;
	}
	FString Answer;
	int32 Error = 0;
	if (Soap(R.Control, R.Service, TEXT("GetExternalIPAddress"), FString(), Answer, Error)) R.Router = Tag(Answer, TEXT("NewExternalIPAddress"));
	auto Add = [&](int32 Lease) {
		const FString Args = FString::Printf(TEXT("<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol><NewInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>%s</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>"),
			Port, Port, *Local, *What, Lease);
		return Soap(R.Control, R.Service, TEXT("AddPortMapping"), Args, Answer, Error);
	};
	// (for four hours, so a game that's closed badly doesn't leave the port open for good; a router
	// that only keeps them for good - error 725 - is asked that way, and ClosePort takes it away)
	bool bAdded = Add(4 * 3600);
	if (!bAdded && Error == 725) bAdded = Add(0);
	if (!bAdded)
	{
		R.Why = Error == 718 ? FString(TEXT("Another computer on your network already has that port: pick another port")) : FString::Printf(TEXT("The router wouldn't open the port (its answer: %d)"), Error);
		UE_LOG(LogOTGPort, Warning, TEXT("AddPortMapping %d to %s failed: %d"), Port, *Local, Error);
		return R;
	}
	R.bMapped = true;
	UE_LOG(LogOTGPort, Display, TEXT("The router sends port %d to %s (its own address: %s)"), Port, *Local, R.Router.IsEmpty() ? TEXT("not said") : *R.Router);
	if (IsPrivate(R.Router))
	{
		// (the router's own address is a private one: there's another router, or the provider's, in
		// front of it, and the port is only open as far as that)
		R.Why = TEXT("Your internet provider shares one address between homes, so players outside can't reach this computer");
		return R;
	}
	R.bOk = true;
	return R;
}

void otg::net::ClosePort(const FPortResult& Opened, int32 Port)
{
	if (!Opened.bMapped || Opened.Control.IsEmpty()) return;
	FString Answer;
	int32 Error = 0;
	Soap(Opened.Control, Opened.Service, TEXT("DeletePortMapping"), FString::Printf(TEXT("<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol>"), Port), Answer, Error);
	UE_LOG(LogOTGPort, Display, TEXT("Port %d closed on the router%s"), Port, Error ? *FString::Printf(TEXT(" (its answer: %d)"), Error) : TEXT(""));
}

FString otg::net::MakeCode(const FString& Address, int32 Port, int32 DefaultPort)
{
	FIPv4Address A;
	if (!FIPv4Address::Parse(Address, A) || Port < 1 || Port > 65535) return FString();
	// (the usual port: 32 bits of address and 3 of check, seven characters; another: the port's 16
	// bits too and 2 of check, ten)
	const bool bPort = Port != DefaultPort;
	const uint32 Ip = A.Value;
	uint64 V = bPort ? (uint64(Ip) << 18) | (uint64(Port) << 2) | CodeCheck(Ip, Port, 4) : (uint64(Ip) << 3) | CodeCheck(Ip, 0, 8);
	const int32 N = bPort ? 10 : 7;
	FString Out;
	for (int32 i = N - 1; i >= 0; i--) Out.AppendChar(CodeChars[(V >> (5 * i)) & 31]);
	Out.InsertAt(bPort ? 5 : 3, TEXT("-"));
	return Out;
}

bool otg::net::ReadCode(const FString& Typed, int32 DefaultPort, FString& OutAddress)
{
	FString S;
	for (TCHAR C : Typed.ToUpper()) if (C != TEXT(' ') && C != TEXT('-')) S.AppendChar(C);
	if (S.Len() != 7 && S.Len() != 10) return false;
	uint64 V = 0;
	for (TCHAR C : S)
	{
		const int32 X = CodeValue(C);
		if (X < 0) return false;
		V = (V << 5) | uint64(X);
	}
	uint32 Ip, Port;
	if (S.Len() == 10)
	{
		Ip = uint32(V >> 18); Port = uint32(V >> 2) & 0xffff;
		if ((V & 3) != CodeCheck(Ip, Port, 4) || Port < 1) return false;
	}
	else
	{
		Ip = uint32(V >> 3); Port = uint32(DefaultPort);
		if ((V & 7) != CodeCheck(Ip, 0, 8)) return false;
	}
	OutAddress = FString::Printf(TEXT("%s:%d"), *FIPv4Address(Ip).ToString(), Port);
	return true;
}
