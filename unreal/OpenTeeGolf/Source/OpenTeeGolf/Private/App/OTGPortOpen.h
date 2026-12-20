// Online games without touching the router, and without typing an address.
//
//  - otg::net::OpenPort asks the home router to send a port on to this computer (UPnP: the router is
//    found with a search on the home network, then asked for the mapping - the same thing a games
//    console does). Nothing leaves the home network. Routers with UPnP turned off, and connections
//    that share one address between homes (some mobile and fibre providers), can't do it: the host
//    then forwards the port by hand as before, and the Online page says so.
//  - A game code stands for the host's address over the internet (and its port, when it isn't the
//    usual one): seven letters and digits to read out or paste instead of the numbers. It is the
//    address written another way - no service keeps it, and anyone given the code has the address.
//
// OpenPort and ClosePort block (a few seconds at most): call them off the game thread.

#pragma once

#include "CoreMinimal.h"

namespace otg::net
{
	struct FPortResult
	{
		bool bOk = false;
		bool bMapped = false; // (the router took the request: ClosePort takes it away again)
		FString Why;          // (not ok: what to tell the host)
		FString Router;       // (the address the router says it has on the internet: may be empty)
		FString Control;      // (what ClosePort needs: the router's control address and service)
		FString Service;
	};
	FPortResult OpenPort(int32 Port, const FString& What);
	void ClosePort(const FPortResult& Opened, int32 Port);

	// The code for an address (a.b.c.d) and port; empty if the address isn't one
	OPENTEEGOLF_API FString MakeCode(const FString& Address, int32 Port, int32 DefaultPort);
	// A typed code (any case, spaces and dashes ignored) back to "a.b.c.d:port"; false: not a code
	OPENTEEGOLF_API bool ReadCode(const FString& Typed, int32 DefaultPort, FString& OutAddress);
}
