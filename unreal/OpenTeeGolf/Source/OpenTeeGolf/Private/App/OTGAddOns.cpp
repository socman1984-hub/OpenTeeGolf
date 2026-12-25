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
			TEXT("Target practice, closest to the pin, long drive, knock-down, balloon pop, hoops, boats, exactly 21, golf bocce and three putt-putt courses. On the Practice page.") },
		{ TEXT("online"), TEXT("Online play"),
			TEXT("Play a round with friends at their own computers: one hosts, the others join. Under Play > Online.") },
		{ TEXT("coach"), TEXT("Swing coach"),
			TEXT("Reads your shots on the driving range, shows the one thing to work on, and has drills and a skills test. Works best with a launch monitor that measures the club. At the top of the driving range.") },
		{ TEXT("caddie"), TEXT("Talking caddie"),
			TEXT("Ask your caddie about a shot out loud and hear the answer. Its answers can come from Claude or a model on this computer: Settings > Caddie. Club suggestions don't need this.") },
		{ TEXT("commentary"), TEXT("Commentators"),
			TEXT("One or two voices calling your round, serious, funny or mean, with a crowd. Under Settings > Commentary.") },
		{ TEXT("gamepad"), TEXT("Gamepad and stick swing"),
			TEXT("Play with a gamepad: pull the right stick back and push it through to swing, with your power, tempo and path shaping the shot. The other buttons aim, change club and more: see Settings > Key bindings. How forgiving it is: Settings > Game > Playing. No launch monitor needed."), false },
		{ TEXT("secondscreen"), TEXT("Second screen"),
			TEXT("Shot numbers, the minimap, the scorecard and more in a window on another monitor. Under Settings > Game > Screen layout.") },
		{ TEXT("livefeed"), TEXT("Live data feed"),
			TEXT("Lets other programs on this PC show your round as you play: the distance to the flag, the lie, the wind, your shots and scores, on a floor projector or a dashboard. It stays on this computer, and those programs can only read it.") },
		{ TEXT("editor"), TEXT("Course editing"),
			TEXT("Change holes, greens, bunkers, trees, grass and buildings, design grass and forests, and let your own AI assistant help. Edit this course on the Play page, and the course designer in a round. Finding and building courses doesn't need this.") },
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
