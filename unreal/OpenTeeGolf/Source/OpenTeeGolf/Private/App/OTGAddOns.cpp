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
		// (played before: the menu's first start marks the settings - SOTGMainMenu::Construct)
		bool bPlayedBefore = false;
		GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("RenderScaleChosen"), bPlayedBefore, GGameUserSettingsIni);
		bool bWrote = false;
		for (const otg::addons::FAddOn& A : otg::addons::All())
		{
			bool b = false;
			if (!GConfig->GetBool(Section, *A.Id, b, GGameUserSettingsIni))
			{
				// (one added in a later version is off for everyone who has already chosen theirs)
				bool bChosen = false;
				GConfig->GetBool(Section, TEXT("Chosen"), bChosen, GGameUserSettingsIni);
				b = bPlayedBefore && !bChosen;
				GConfig->SetBool(Section, *A.Id, b, GGameUserSettingsIni);
				bWrote = true;
			}
			if (b) OnNow.Add(A.Id);
		}
		if (bWrote)
		{
			UE_LOG(LogInit, Display, TEXT("Add-ons: chosen for %s"), bPlayedBefore ? TEXT("someone who has played before") : TEXT("a new player"));
			GConfig->SetBool(Section, TEXT("Chosen"), true, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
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
			TEXT("Play with a gamepad: pull the right stick back and push it through to swing, with your power, tempo and path shaping the shot. The other buttons aim, change club and more: see Settings > Key bindings. How forgiving it is: Settings > Game > Playing. No launch monitor needed.") },
		{ TEXT("secondscreen"), TEXT("Second screen"),
			TEXT("Shot numbers, the minimap, the scorecard and more in a window on another monitor. Under Settings > Game > Screen layout.") },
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

void otg::addons::Init()
{
	Read();
}
