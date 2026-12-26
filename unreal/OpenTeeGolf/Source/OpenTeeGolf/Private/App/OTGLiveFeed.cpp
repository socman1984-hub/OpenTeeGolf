// See OTGLiveFeed.h.

#include "App/OTGLiveFeed.h"
#include "App/OTGAddOns.h"
#include "App/OTGFeedServer.h"
#include "Round/OTGRound.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GeneralProjectSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

void UOTGLiveFeed::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOTGLiveFeed::Tick));
}

void UOTGLiveFeed::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Server.Reset();
	Super::Deinitialize();
}

bool UOTGLiveFeed::Tick(float)
{
	// (the add-on turned on or off as the game runs)
	if (!otg::addons::On(TEXT("livefeed")))
	{
		Server.Reset();
		return true;
	}
	if (!Server)
	{
		int32 Port = DefaultPort;
		if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf.LiveFeed"), TEXT("Port"), Port, GGameUserSettingsIni);
		FParse::Value(FCommandLine::Get(), TEXT("feedport="), Port);
		if (Port < 1 || Port > 65535) Port = DefaultPort;
		Server = MakeShared<FOTGFeedServer>(Port, FString::Printf(TEXT("{\"type\":\"hello\",\"app\":\"Big Splash Golf\",\"version\":\"%s\",\"feed\":%d,"
			"\"units\":{\"distance\":\"yd\",\"height\":\"ft\",\"speed\":\"mph\",\"angle\":\"deg\",\"spin\":\"rpm\"}}"),
			*GetDefault<UGeneralProjectSettings>()->ProjectVersion, FeedVersion));
		Last.Reset();
		Joined = 0;
	}

	const double Now = FPlatformTime::Seconds();
	UWorld* W = GetGameInstance()->GetWorld();
	if (Round.IsValid() && Round->GetWorld() != W) Round.Reset();
	if (!Round.IsValid() && W && Now >= NextLook)
	{
		NextLook = Now + 0.25;
		TActorIterator<AOTGRound> It(W);
		if (It) Round = *It;
	}

	TArray<FString> Events;
	Feed.Watch(Round.Get(), Events);
	if (Server->Clients() == 0) return true;   // (nobody listening: nothing to work out)
	for (const FString& E : Events) Server->Send(E);
	if (const int32 J = Server->Joined(); J != Joined) { Joined = J; Last.Reset(); NextState = 0; }
	// (ten times a second at most, as the aim's turned; at once after something's happened)
	if (Now < NextState && !Events.Num()) return true;
	NextState = Now + 0.1;
	FString S = FOTGRoundFeed::State(Round.Get());
	if (S != Last) { Server->Send(S); Last = MoveTemp(S); }
	return true;
}
