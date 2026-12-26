// See OTGAddOns.h.

#include "App/OTGAddOns.h"

#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* Section = TEXT("OpenTeeGolf.AddOns");

	// (what's on, read once: On is asked every frame)
	bool bRead = false;
	TSet<FString> OnNow;

	// The add-ons the player has been told about (AskedKey, ids with commas), and beside them the word
	// Welcome until a new player has been through the walkthrough
	const TCHAR* AskedKey = TEXT("AskedAbout");
	const TCHAR* Welcome = TEXT("welcome");
	// (0.46.0's: a player from before the walkthrough had these on their Add-ons page already)
	const TCHAR* Before[] = { TEXT("games"), TEXT("online"), TEXT("coach"), TEXT("caddie"), TEXT("commentary"), TEXT("gamepad"), TEXT("secondscreen"), TEXT("editor") };

	bool Picked()   // (testing: the add-ons picked on the command line)
	{
		FString Arg;
		return FParse::Value(FCommandLine::Get(), TEXT("addons="), Arg, false);
	}
	TArray<FString> AskedList()
	{
		TArray<FString> L;
		FString S;
		if (GConfig && GConfig->GetString(Section, AskedKey, S, GGameUserSettingsIni)) S.ParseIntoArray(L, TEXT(","));
		return L;
	}
	void KeepAsked(const TArray<FString>& L)
	{
		if (!GConfig) return;
		GConfig->SetString(Section, AskedKey, *FString::Join(L, TEXT(",")), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	void Read()
	{
		if (bRead || !GConfig) return;
		bRead = true;
		// (testing: picked on the command line)
		FString Arg;
		if (FParse::Value(FCommandLine::Get(), TEXT("addons="), Arg, false))
		{
			TArray<FString> Ids;
			Arg.ParseIntoArray(Ids, TEXT(","));
			for (const otg::addons::FAddOn& A : otg::addons::All())
				if (Arg == TEXT("all") || Ids.Contains(A.Id)) OnNow.Add(A.Id);
			return;
		}
		// (what the player picked on the Add-ons page; never picked: as the add-on comes)
		for (const otg::addons::FAddOn& A : otg::addons::All())
		{
			bool b = A.bDefault;
			GConfig->GetBool(Section, *A.Id, b, GGameUserSettingsIni);
			if (b) OnNow.Add(A.Id);
		}
		// (testing: a feature's own test switch needs the feature)
		auto Test = [](const TCHAR* Switch, const TCHAR* Id) { if (FParse::Param(FCommandLine::Get(), Switch)) OnNow.Add(Id); };
		Test(TEXT("coachtest"), TEXT("coach"));
		Test(TEXT("commentarytest"), TEXT("commentary"));
		Test(TEXT("secondscreentest"), TEXT("secondscreen"));
		Test(TEXT("heycaddie"), TEXT("caddie"));
		Test(TEXT("sticktest"), TEXT("gamepad"));
	}
}

const TArray<otg::addons::FAddOn>& otg::addons::All()
{
	static const TArray<FAddOn> L = {
		{ TEXT("games"), TEXT("Range games and putt-putt"),
			TEXT("Target practice, closest to the pin, long drive, knock-down, balloon pop, hoops, boats, exactly 21, golf bocce and three putt-putt courses. On the Practice page."),
			{ TEXT("Short games for the driving range, alone or with friends, and three putt-putt courses."),
				TEXT("Aim games: target practice, closest to the pin, knock-down and exactly 21."),
				TEXT("Just for fun: balloon pop, hoops, sink the boats and golf bocce."),
				TEXT("Long drive, for whoever hits it farthest.") },
			TEXT("The Practice page") },
		{ TEXT("online"), TEXT("Online play"),
			TEXT("Play a round with friends at their own computers: one hosts, the others join. Under Play > Online."),
			{ TEXT("Play a round with friends who are at their own computers."),
				TEXT("One of you hosts and gets a game code. The others type it in to join."),
				TEXT("Take turns and watch each other's shots, or all play at once."),
				TEXT("Anyone who doesn't have the course gets it from the host.") },
			TEXT("Play > Online") },
		{ TEXT("coach"), TEXT("Swing coach"),
			TEXT("Reads your shots on the driving range, shows the one thing to work on, and has drills and a skills test. Works best with a launch monitor that measures the club. At the top of the driving range."),
			{ TEXT("Reads your shots on the driving range and picks the one thing to work on."),
				TEXT("Hit five or more balls with a club and it tells you what it sees and how the fix should feel."),
				TEXT("It has drills to practice with, and a skills test."),
				TEXT("It works best with a launch monitor that measures the club as well as the ball.") },
			TEXT("The top of the screen on the driving range") },
		{ TEXT("caddie"), TEXT("Talking caddie"),
			TEXT("Ask your caddie about a shot out loud and hear the answer. Its answers can come from Claude or a model on this computer: Settings > Caddie. Club suggestions don't need this."),
			{ TEXT("Ask your caddie about a shot out loud and hear the answer."),
				TEXT("Hold C and talk, for example: what club should I hit here?"),
				TEXT("You need a microphone to talk to it. For fuller answers it can use Claude or an AI model on this computer."),
				TEXT("You still get club suggestions on screen with this off.") },
			TEXT("In a round. Set it up in Settings > Caddie") },
		{ TEXT("commentary"), TEXT("Commentators"),
			TEXT("One or two voices calling your round, serious, funny or mean, with a crowd. Under Settings > Commentary."),
			{ TEXT("One or two TV-style voices call your round, with a crowd that cheers and groans."),
				TEXT("Pick their mood: serious, funny or mean."),
				TEXT("They speak up for the shots worth a word. You can have them call every shot instead."),
				TEXT("The first time a voice is used, the game downloads it (90 MB or more).") },
			TEXT("In a round. Change the voices in Settings > Commentary") },
		{ TEXT("gamepad"), TEXT("Gamepad and stick swing"),
			TEXT("Play with a gamepad: pull the right stick back and push it through to swing, with your power, tempo and path shaping the shot. The other buttons aim, change club and more: see Settings > Key bindings. How forgiving it is: Settings > Game > Playing. No launch monitor needed."),
			{ TEXT("Play with a gamepad. You don't need a launch monitor."),
				TEXT("Pull the right stick back, then push it through to swing."),
				TEXT("Your power, tempo and path shape the shot, and you choose how forgiving it is."),
				TEXT("The other buttons aim, change club and more. The main menu still needs a mouse.") },
			TEXT("In a round or on the range. Buttons are in Settings > Key bindings"), false },
		{ TEXT("secondscreen"), TEXT("Second screen"),
			TEXT("Shot numbers, the minimap, the scorecard and more in a window on another monitor. Under Settings > Game > Screen layout."),
			{ TEXT("A second window for another monitor, so the main picture stays clear."),
				TEXT("It can show shot numbers, the minimap, the scorecard, your last shot's flight and more."),
				TEXT("Pick what it shows and drag the parts where you want them."),
				TEXT("With two monitors, the window opens as soon as you turn this on.") },
			TEXT("Settings > Game > Screen layout") },
		{ TEXT("livefeed"), TEXT("Live data feed"),
			TEXT("Lets other programs on this PC show your round as you play: the distance to the flag, the lie, the wind, your shots and scores, on a floor projector or a dashboard. It stays on this computer, and those programs can only read it."),
			{ TEXT("Lets other programs on this PC show your round as you play."),
				TEXT("Use it for a floor projector, a dashboard or a stream overlay."),
				TEXT("It shares the distance to the flag, the lie, the wind, your shots and your scores."),
				TEXT("The data stays on this computer, and those programs can only read it. If you don't use one, you can leave this off.") },
			TEXT("It works in the background: there's nothing to open") },
		{ TEXT("editor"), TEXT("Course editing"),
			TEXT("Change holes, greens, bunkers, trees, grass and buildings, design grass and forests, and let your own AI assistant help. Edit this course on the Play page, and the course designer in a round. Finding and building courses doesn't need this."),
			{ TEXT("Change any course you've built: holes, greens, bunkers, trees, grass and buildings."),
				TEXT("Edit it on a map, or press R during a round to change what's in front of you."),
				TEXT("You can design your own grass and forests, and let an AI assistant help."),
				TEXT("You can still find and build new courses with this off.") },
			TEXT("Edit this course on the Play page, or R in a round") },
	};
	return L;
}

bool otg::addons::On(const TCHAR* Id)
{
	Read();
	return OnNow.Contains(Id);
}

void otg::addons::Set(const FString& Id, bool b)
{
	Read();
	if (b) OnNow.Add(Id); else OnNow.Remove(Id);
	FString Arg;
	if (!GConfig || FParse::Value(FCommandLine::Get(), TEXT("addons="), Arg, false)) return;
	GConfig->SetBool(Section, *Id, b, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void otg::addons::Begin()
{
	if (!GConfig || Picked() || AskedList().Num()) return;
	// (the menu sets RenderScaleChosen on its first start ever: not there yet, a new player. Kept at once,
	// as the scenery's download starts the game again before the walkthrough can be shown)
	bool bPlayedBefore = false;
	GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("RenderScaleChosen"), bPlayedBefore, GGameUserSettingsIni);
	TArray<FString> L;
	if (bPlayedBefore) for (const TCHAR* Id : Before) L.Add(Id);
	else L.Add(Welcome);
	KeepAsked(L);
}

TArray<FString> otg::addons::NotAsked()
{
	TArray<FString> Out;
	const TArray<FString> L = AskedList();
	if (Picked() || !L.Num()) return Out;
	for (const FAddOn& A : All()) if (!L.Contains(A.Id)) Out.Add(A.Id);
	return Out;
}

bool otg::addons::Welcoming()
{
	return !Picked() && AskedList().Contains(Welcome);
}

void otg::addons::SetAsked(const TArray<FString>& Ids, bool bDone)
{
	if (Picked()) return;
	TArray<FString> L = AskedList();
	for (const FString& Id : Ids) L.AddUnique(Id);
	if (bDone) L.Remove(Welcome);
	KeepAsked(L);
}
