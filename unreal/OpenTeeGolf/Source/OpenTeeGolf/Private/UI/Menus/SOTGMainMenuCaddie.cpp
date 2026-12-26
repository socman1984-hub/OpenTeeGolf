// The main menu's Caddie page (see SOTGMainMenu.h): the talking caddie set up, or turned off. Who
// answers its questions - Claude, a model on this computer (Ollama), or the game's own plain words -
// with what each needs and whether it's there (the course helper says: lib/caddie.js); whether this
// computer can run a local model at all, checked before anything is downloaded; the steps to install
// one, the model itself fetched from here; listening and the voice; and a test question, timed.
// Also the Commentary page (CommentaryPage): the commentators, their voices, the crowd - sharing the
// caddie's voices and its helper check.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGKeys.h"
#include "App/OTGPrefs.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGAudioDevices.h"
#include "AudioCaptureCore.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Sound/SoundWaveProcedural.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "DynamicRHI.h"
#include "RHI.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Notifications/SProgressBar.h"

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	const FLinearColor CadGood(0.40f, 0.86f, 0.48f, 1.f);
	const FLinearColor CadFair(1.f, 0.72f, 0.35f, 1.f);
	const FLinearColor CadBad(1.f, 0.45f, 0.40f, 1.f);
	const TCHAR* OllamaUrl = TEXT("https://ollama.com/download");
	const TCHAR* ConsoleUrl = TEXT("https://console.anthropic.com/");

	// Whether this computer can run the caddie's local model next to the game. It runs on the processor
	// (lib/caddie.js: the game keeps the graphics card busy, and a model there waited 45 s for a turn),
	// so it's the processor and memory that count, and the helper picks the model to fit them: the
	// larger Gemma 4 E4B (6 GB) on 12 threads and 16 GB or more, else E2B (4 GB)
	struct FCadPc
	{
		int32 RamGB = 0, Cores = 0, Threads = 0;
		double DiskGB = 0;
		int32 Grade = 3;          // (1 should run well, 2 will run but slowly, 3 not recommended)
		FString Verdict;
	};
	FCadPc CadCheckPc()
	{
		FCadPc P;
		P.RamGB = int32(FPlatformMemory::GetConstants().TotalPhysicalGB);
		P.Cores = FPlatformMisc::NumberOfCores();
		P.Threads = FPlatformMisc::NumberOfCoresIncludingHyperthreads();
		// (Ollama keeps its models in the user's own folder)
		uint64 Total = 0, Free = 0;
		if (FPlatformMisc::GetDiskTotalAndFreeSpace(FPlatformProcess::UserDir(), Total, Free)) P.DiskGB = Free / 1073741824.0;
		if (P.RamGB < 8) P.Verdict = TEXT("Not recommended: this computer has too little memory to run a model next to the game. Use Claude, or the game's own words.");
		else if (P.DiskGB > 0 && P.DiskGB < 10) P.Verdict = TEXT("Not for now: the model needs 4 to 6 GB of disk and Ollama about 4 GB more, and there's less than 10 GB free.");
		else if (P.Threads >= 12 && P.RamGB >= 16)
		{
			P.Grade = 1;
			P.Verdict = TEXT("Should run well: the model runs on the processor, beside the game, and this one has the room for the larger model and its better advice. Expect an answer in a few seconds - ask before each shot and it's ready as you set up.");
		}
		else if (P.Threads >= 4)
		{
			P.Grade = 2;
			P.Verdict = TEXT("It will run, a little slowly: the smaller model, on the processor beside the game. Expect several seconds an answer, and plainer advice than the larger model's. Claude would be quicker.");
		}
		else P.Verdict = TEXT("Not recommended: this processor is short of cores to run a model next to the game. Use Claude, or the game's own words.");
		return P;
	}

	TSharedRef<SWidget> CadDot(const FLinearColor& C)
	{
		return SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(C).Padding(0)];
	}
	// (a line with its light: green there, amber nearly, red not)
	TSharedRef<SWidget> CadLine(const FLinearColor& C, const FString& S, int32 Size = 14)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 5, 9, 0)[CadDot(C)]
			+ SHorizontalBox::Slot().FillWidth(1)[Para(S, Size, Ink)];
	}
	TSharedRef<SWidget> CadCheck(const FString& Label, TFunction<bool()> Get, TFunction<void(bool)> Set)
	{
		return SNew(SCheckBox)
			.IsChecked_Lambda([Get]() { return Get() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([Set](ECheckBoxState St) { Set(St == ECheckBoxState::Checked); })
			[Text(Label, 14, Ink)];
	}
}

void SOTGMainMenu::CaddieRefresh()
{
	UGameInstance* G = GameInstance();
	UOTGHelperSubsystem* H = G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
	if (!H) { CaddieProblem = TEXT("The game's helper isn't there"); return; }
	if (bCaddieWaiting) return;
	bCaddieWaiting = true;
	// (the microphone the caddie would listen on)
	{
		otg::audio::MicrophoneIndex(CaddieMic);   // (the one chosen, else Windows' default)
	}
	TWeakPtr<SOTGMainMenu> Weak = StaticCastSharedRef<SOTGMainMenu>(AsShared());
	H->Get(TEXT("/api/helper/caddie"), [Weak](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		const TSharedPtr<SOTGMainMenu> Me = Weak.Pin();
		if (!Me.IsValid()) return;
		Me->bCaddieWaiting = false;
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (Code == 200 && Json.IsValid() && Json->TryGetObject(O))
		{
			Me->CaddieState = *O;
			Me->CaddieProblem.Reset();
			// (a download going: its progress again in a second)
			const TSharedPtr<FJsonObject>* Pull = nullptr;
			if ((*O)->TryGetObjectField(TEXT("pull"), Pull) && (*Pull)->GetStringField(TEXT("state")) == TEXT("run")) Me->CaddieNextPoll = FPlatformTime::Seconds() + 1.0;
		}
		else
		{
			Me->CaddieState.Reset();
			Me->CaddieProblem = Code ? FString::Printf(TEXT("The game's helper answered %d"), Code) : Raw;
		}
		if (Me->Page == EPage::Caddie || Me->Page == EPage::Commentary) Me->Rebuild();
	});
}

TSharedRef<SWidget> SOTGMainMenu::CaddiePage()
{
	if (!bCaddieAsked) { bCaddieAsked = true; CaddieRefresh(); }
	const TSharedPtr<FJsonObject> S = CaddieState;
	auto Has = [&](const TCHAR* K) { bool b = false; if (S.IsValid()) S->TryGetBoolField(K, b); return b; };
	auto Str = [&](const TCHAR* K) { FString V; if (S.IsValid()) S->TryGetStringField(K, V); return V; };
	UGameInstance* G = GameInstance();
	UOTGHelperSubsystem* H = G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
	TWeakPtr<SOTGMainMenu> Weak = StaticCastSharedRef<SOTGMainMenu>(AsShared());
	const bool bTalk = otg::prefs::CaddieTalk();
	const FString Brain = otg::prefs::CaddieBrain();
	const FString TalkKey = otg::keys::Names(TEXT("caddie_talk"));

	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
	[
		SetHeader(TEXT("Caddie"), TEXT("Your caddie picks a club for each shot from how far you hit yours, and you can talk to it: \"what's the play?\", \"what about the six iron?\". Everything here is optional - turn off what you don't want."),
			Button(bCaddieWaiting ? TEXT("Checking...") : TEXT("Check again"), [this]() { CaddieRefresh(); Rebuild(); }, 13))
	];
	auto Section = [&](const FString& Title, const TSharedRef<SVerticalBox>& Inside) {
		V->AddSlot().AutoHeight().Padding(0, 14, 0, 0)
		[
			Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Caps(Title, 12, Accent)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Divider()]
				+ SVerticalBox::Slot().AutoHeight()[Inside], FMargin(24, 18))
		];
	};
	// (the page: no wider than reads well)
	auto Done = [this, &V]() { return SAssignNew(CaddieScroll, SScrollBox) + SScrollBox::Slot().HAlign(HAlign_Left).Padding(FMargin(0, 0, 16, 16))[SNew(SBox).MaxDesiredWidth(1100)[V]]; };

	// ---- on and off
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight()[CadCheck(TEXT("Suggest a club for each shot (shown under the club in a round)"), []() { return otg::prefs::Caddie(); }, [this](bool b) { otg::prefs::SetCaddie(b); Rebuild(); })];
		W->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[CadCheck(TEXT("Aim each shot for me, from how I hit the club in my hand"), []() { return otg::prefs::CaddieAim(); }, [this](bool b) { otg::prefs::SetCaddieAim(b); Rebuild(); })];
		W->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[CadCheck(TEXT("Let me talk to the caddie"), []() { return otg::prefs::CaddieTalk(); }, [this](bool b) { otg::prefs::SetCaddieBool(TEXT("CaddieTalk"), b); Rebuild(); })];
		W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(bTalk ? FString::Printf(TEXT("In a round, hold %s and ask - or say \"Hey Caddie\" first, if that's turned on below. Off: the microphone is never opened and nothing is sent anywhere."), *TalkKey)
			: FString(TEXT("Off: the microphone is never opened and nothing is sent anywhere. The club suggestion above is worked out by the game itself and needs none of what's below.")), 12, Dim)];
		Section(TEXT("On and off"), W);
	}
	if (!bTalk) return Done();

	if (!CaddieProblem.IsEmpty())
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[CadLine(CadBad, FString::Printf(TEXT("Couldn't check what's set up: %s. The caddie will answer in the game's own words."), *CaddieProblem))];
	else if (!S.IsValid())
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Para(TEXT("Checking what's set up on this computer..."), 14, Soft)];

	// ---- who answers
	const bool bClaude = Has(TEXT("claude")), bLocal = !Str(TEXT("local")).IsEmpty();
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		const TMap<FString, FString> Choices = { { TEXT("auto"), TEXT("Best there is") }, { TEXT("claude"), TEXT("Claude") }, { TEXT("local"), TEXT("A model on this computer") }, { TEXT("plain"), TEXT("The game's own words") } };
		W->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			otg::ui::Dropdown({ TEXT("auto"), TEXT("claude"), TEXT("local"), TEXT("plain") }, Brain,
				[Choices](const FString& Id) { const FString* N = Choices.Find(Id); return N ? *N : Id; },
				[this](const FString& Id) { otg::prefs::SetCaddieBrain(Id); CaddieTestLine.Reset(); Rebuild(); }, 14)
		];
		if (S.IsValid())
		{
			// (what will answer as things stand)
			const FString Now = Brain == TEXT("plain") ? FString(TEXT("The game's own words: the club and why, said plainly. Follow-up questions get the same answer."))
				: (Brain != TEXT("local") && bClaude) ? FString(TEXT("Claude will answer: quick, and good with follow-up questions. A few cents a round at most."))
				: (Brain != TEXT("claude") && bLocal) ? FString::Printf(TEXT("The model on this computer will answer (%s): free, and nothing leaves the computer."), *Str(TEXT("local")))
				: Brain == TEXT("auto") ? FString(TEXT("Neither Claude nor a local model is set up yet, so for now the caddie answers in the game's own words. Set up either below."))
				: FString::Printf(TEXT("%s isn't set up yet (see below), so for now the caddie answers in the game's own words."), Brain == TEXT("claude") ? TEXT("Claude") : TEXT("A local model"));
			const bool bModel = Brain != TEXT("plain") && ((Brain != TEXT("local") && bClaude) || (Brain != TEXT("claude") && bLocal));
			W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[CadLine(bModel || Brain == TEXT("plain") ? CadGood : CadFair, Now)];
		}
		W->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Para(TEXT("Whoever answers, the game works out the distances itself and hands them over: the model only puts them into words. Best there is: Claude if it's set up, else the model on this computer, else the game's own words."), 12, Dim)];
		Section(TEXT("Who answers"), W);
	}

	// ---- try it
	if (S.IsValid())
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			Button(bCaddieTesting ? TEXT("Asking...") : TEXT("Ask a test question"), [this, H, Weak, Brain]() {
				if (bCaddieTesting || !H) return;
				bCaddieTesting = true;
				CaddieTestLine.Reset();
				// (a made-up shot: 150 to the pin from the fairway, a 7 iron)
				const FString Body = FString::Printf(TEXT("{\"question\":\"What's the play here?\",\"brain\":\"%s\",\"situation\":{\"round\":\"setup-test\",\"distancesIn\":\"yards\",\"hole\":7,\"par\":4,\"nextStroke\":2,\"lie\":\"fairway\",\"toThePin\":150,")
					TEXT("\"wind\":{\"mph\":8,\"onTheLineToThePin\":\"into the wind\"},\"recommended\":{\"club\":\"7 Iron\",\"shot\":\"a full swing at the pin\",\"playsLike\":158,\"windAdds\":8,\"expectedCarry\":149,\"expectedTotal\":152,\"aim\":\"at the target\",\"nearlyAsGood\":\"6 Iron\"},")
					TEXT("\"plain\":\"7 Iron, plays 158 yd (or 6 Iron). wind +8, aim right at the pin.\"}}"), *Brain);
				const double T0 = FPlatformTime::Seconds();
				H->Request(TEXT("POST"), TEXT("/api/helper/caddie/ask"), Body, [Weak, T0](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
					const TSharedPtr<SOTGMainMenu> Me = Weak.Pin();
					if (!Me.IsValid()) return;
					Me->bCaddieTesting = false;
					const double Secs = FPlatformTime::Seconds() - T0;
					const TSharedPtr<FJsonObject>* O = nullptr;
					FString Text, Source, Model, Why;
					if (Code == 200 && Json.IsValid() && Json->TryGetObject(O))
					{
						(*O)->TryGetStringField(TEXT("text"), Text);
						(*O)->TryGetStringField(TEXT("source"), Source);
						(*O)->TryGetStringField(TEXT("model"), Model);
						(*O)->TryGetStringField(TEXT("why"), Why);
					}
					if (Source == TEXT("claude") || Source == TEXT("local"))
					{
						Me->CaddieTestGrade = Secs < 3.5 ? 1 : Secs < 8 ? 2 : 3;
						Me->CaddieTestLine = FString::Printf(TEXT("%s answered in %.1f seconds%s\n\"%s\""), Source == TEXT("claude") ? TEXT("Claude") : *FString::Printf(TEXT("The model on this computer (%s)"), *Model), Secs,
							Me->CaddieTestGrade == 1 ? TEXT(": quick enough to talk to.") : Me->CaddieTestGrade == 2 ? TEXT(": usable, a little slow. A local model's first answer is its slowest - ask again.") : TEXT(": too slow to talk to. A local model's first answer is its slowest - ask again; if it stays like this, choose Claude or the game's own words."), *Text);
					}
					else
					{
						Me->CaddieTestGrade = 3;
						Me->CaddieTestLine = Code == 200 ? FString::Printf(TEXT("No model answered, so the game's own words were used: \"%s\"%s"), *Text, Why.IsEmpty() ? TEXT("") : *(TEXT("\nWhy: ") + Why))
							: FString::Printf(TEXT("The game's helper didn't answer (%d: %s)"), Code, *Raw.Left(160));
					}
					if (Me->Page == EPage::Caddie || Me->Page == EPage::Commentary) Me->Rebuild();
				});
				Rebuild();
			}, 14)
		];
		if (!CaddieTestLine.IsEmpty()) W->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[CadLine(CaddieTestGrade == 1 ? CadGood : CaddieTestGrade == 2 ? CadFair : CadBad, CaddieTestLine)];
		else W->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Para(TEXT("Asks whoever is chosen above about a made-up shot, and times the answer: the real check of whether it's quick enough on this computer."), 12, Dim)];
		Section(TEXT("Try it"), W);
	}

	// ---- Claude
	if (S.IsValid() && Brain != TEXT("local") && Brain != TEXT("plain"))
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		if (bClaude) W->AddSlot().AutoHeight()[CadLine(CadGood, FString::Printf(TEXT("Ready (%s). Each question costs a fraction of a cent, billed to your Claude Console account."), *Str(TEXT("claudeModel"))))];
		else
		{
			// (the Claude connection comes with the game: missing only from a damaged install)
			if (!Has(TEXT("claudeSdk"))) W->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[CadLine(CadBad, TEXT("Part of the game is missing: its Claude connection. Run the Big Splash Golf installer again to repair it."))];
			W->AddSlot().AutoHeight()[CadLine(Has(TEXT("claudeCredentials")) ? CadGood : CadBad, Has(TEXT("claudeCredentials")) ? (Str(TEXT("claudeWhy")).IsEmpty() ? FString(TEXT("A key was found.")) : Str(TEXT("claudeWhy")))
				: FString(TEXT("No key found on this computer.")))];
			W->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Para(TEXT("Claude answers through Anthropic's API, which is paid for by use - separate from a Claude subscription (Free, Pro or Max don't cover it). With the model the caddie uses, expect a few cents a round at most.\n\n1.  Press the button below and make a Claude Console account (it's a different account from the Claude chat app's, though the same email works).\n2.  In the Console, open Settings, then Billing, and buy a little credit: the smallest amount lasts a long time here.\n3.  Still in Settings, open Limits and set a monthly spend limit you're comfortable with, so nothing can run away.\n4.  Open API keys and choose Create key. Give it any name. The key is a long line of letters starting \"sk-ant\". It's shown only this once: press Copy before you close that window.\n5.  In Windows, open the Start menu, type \"environment variables\" and open \"Edit environment variables for your account\" (not the \"system\" one).\n6.  In the top half, under \"User variables\", press New. Variable name: ANTHROPIC_API_KEY   Variable value: paste the key. Press OK, then OK again.\n7.  Close the game completely and start it again, then come back to this page.\n\nIt worked when the line above turns green and says Ready, and Ask a test question (above) says Claude answered. Still red? Check the name is spelt exactly ANTHROPIC_API_KEY and that the game was restarted.\n\nTreat the key like a password: don't share it or post it. The game never asks for it, shows it or saves it - it stays in Windows. To stop using Claude, delete the key in the Console."), 13, Soft)];
			W->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 8, 0, 0)[Button(TEXT("Open the Claude Console in the browser"), []() { OpenUrl(ConsoleUrl); }, 13)];
		}
		Section(TEXT("Claude"), W);
	}

	// ---- a model on this computer
	if (S.IsValid() && Brain != TEXT("claude") && Brain != TEXT("plain"))
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		const FString Want = Str(TEXT("localSuggested"));
		double WantGB = 0;
		S->TryGetNumberField(TEXT("localSuggestedGB"), WantGB);
		const FString WantSize = WantGB > 0 ? FString::Printf(TEXT(" (%.0f GB)"), WantGB) : FString();
		const TSharedPtr<FJsonObject>* Pull = nullptr;
		const bool bHasPull = S->TryGetObjectField(TEXT("pull"), Pull);
		const FString PullState = bHasPull ? (*Pull)->GetStringField(TEXT("state")) : FString();
		if (bLocal) W->AddSlot().AutoHeight()[CadLine(CadGood, FString::Printf(TEXT("Ready: Ollama is running with %s. Free, and nothing leaves this computer. Use Try it above to see how quick it is here."), *Str(TEXT("local"))))];
		else
		{
			// (can this computer run one at all: said before anything is downloaded)
			const FCadPc Pc = CadCheckPc();
			W->AddSlot().AutoHeight()[Text(TEXT("Can this computer run one?"), 14, Ink, "Bold")];
			W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[CadLine(Pc.Grade == 1 ? CadGood : Pc.Grade == 2 ? CadFair : CadBad, Pc.Verdict)];
			W->AddSlot().AutoHeight().Padding(19, 4, 0, 0)[Para(FString::Printf(TEXT("Processor: %d cores, %d threads   ·   Memory: %d GB   ·   Free disk: %.0f GB\nAn estimate from this computer's parts. The test question above is the real measure once it's installed."),
				Pc.Cores, Pc.Threads, Pc.RamGB, Pc.DiskGB), 12, Dim)];
			if (Pc.Grade == 3 && !bCaddieSteps && !Has(TEXT("localRunning")))
				W->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 6, 0, 0)[Ghost(TEXT("Show me how to install one anyway"), [this]() { bCaddieSteps = true; Rebuild(); }, 12)];
			else
			{
				const bool bRunning = Has(TEXT("localRunning"));
				W->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Text(TEXT("Setting it up"), 14, Ink, "Bold")];
				W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(TEXT("The model runs inside Ollama, a free program that runs AI models on your own computer. Two steps:"), 13, Soft)];
				// 1: Ollama itself
				W->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[CadLine(bRunning ? CadGood : CadFair, bRunning ? FString(TEXT("Step 1: Ollama is installed and running."))
					: FString(TEXT("Step 1: install Ollama. The button opens its download page: choose Download for Windows, run the file it gives you (OllamaSetup.exe) and click Install. When it's done Ollama starts by itself - a small llama appears by the clock, bottom right. You can close any window it opens. Then come back here and press Check again.\nAlready installed? Start it from the Start menu (type Ollama), then Check again.")))];
				if (!bRunning) W->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(19, 6, 0, 0)[Button(TEXT("Open Ollama's download page"), []() { OpenUrl(OllamaUrl); }, 13)];
				// 2: the model
				if (PullState == TEXT("run"))
				{
					const double Frac = (*Pull)->GetNumberField(TEXT("frac"));
					W->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[CadLine(CadFair, FString::Printf(TEXT("Step 2: downloading the model (%s)... %d%%. You can leave this page; it carries on."), *Want, FMath::RoundToInt(Frac * 100)))];
					W->AddSlot().AutoHeight().Padding(19, 6, 0, 0)[SNew(SBox).HeightOverride(8).MaxDesiredWidth(420)[SNew(SProgressBar).Percent(float(Frac))]];
				}
				else
				{
					W->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[CadLine(PullState == TEXT("failed") ? CadBad : CadFair, PullState == TEXT("failed") ? FString::Printf(TEXT("Step 2: the model's download stopped: %s"), *(*Pull)->GetStringField(TEXT("message")))
						: FString::Printf(TEXT("Step 2: download the caddie's model, picked for this computer: %s%s. Ollama fetches and keeps it; the game only asks it to, and uses it as soon as it's there."), *Want, *WantSize))];
					if (PullState != TEXT("failed") && !Str(TEXT("localSuggestedWhy")).IsEmpty())
						W->AddSlot().AutoHeight().Padding(19, 4, 0, 0)[Para(TEXT("Why this one: ") + Str(TEXT("localSuggestedWhy")) + TEXT("."), 12, Dim)];
					if (bRunning)
						W->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(19, 6, 0, 0)[Button(PullState == TEXT("failed") ? FString(TEXT("Try the download again")) : FString(TEXT("Download the model")) + WantSize, [this, H, Weak]() {
							if (!H) return;
							H->Request(TEXT("POST"), TEXT("/api/helper/caddie/pull"), TEXT("{}"), [Weak](int32, TSharedPtr<FJsonValue>, const FString&) {
								if (const TSharedPtr<SOTGMainMenu> Me = Weak.Pin()) Me->CaddieRefresh();
							});
						}, 13)];
					else W->AddSlot().AutoHeight().Padding(19, 4, 0, 0)[Para(TEXT("(The download button appears here once Ollama is running.)"), 12, Dim)];
				}
				W->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Para(TEXT("After that there's nothing to do each time: Ollama starts with Windows, and the caddie finds it. To remove it later, uninstall Ollama from Windows' Settings > Apps."), 12, Dim)];
			}
		}
		Section(TEXT("A model on this computer (free)"), W);
	}

	// ---- listening and the voice
	if (S.IsValid())
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		const bool bHear = Has(TEXT("hear")), bSay = Has(TEXT("say"));
		W->AddSlot().AutoHeight()[CadLine(bHear ? CadGood : CadBad, bHear ? FString::Printf(TEXT("Listening is ready. Hold %s in a round and ask."), *TalkKey)
			: FString(TEXT("Part of the game is missing: the caddie's listening, so it can't hear you. You can still ask in writing: in a round, open the console and type OTG.Caddie.Ask and your question.")))];
		if (CaddieMic.IsEmpty()) W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[CadLine(CadBad, TEXT("No microphone found. Plug one in, then Check again."))];
		else W->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("Microphone"), 14, Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MicPicker()]
		];
		W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[CadLine(bSay ? CadGood : CadBad, bSay ? FString(TEXT("The caddie's voice is ready. The first time a voice is used it downloads its speech model (90 MB or more).")) : FString(TEXT("Part of the game is missing: the caddie's voice, so its answers are shown on screen only.")))];
		// (which voice, and a line in it to hear: the natural ones take longer to start speaking than the fast)
		if (bSay)
		{
			W->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("Voice"), 14, Ink)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[VoicePicker(TEXT("CaddieVoice"))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(bVoiceTrying && VoiceTried == TEXT("CaddieVoice") ? FString(TEXT("Getting it ready...")) : FString(TEXT("Hear it")),
					[this]() { VoiceTry(TEXT("CaddieVoice"), TEXT("A hundred and fifty-two to the pin, a little wind helping. It's a smooth seven iron.")); }, 13)]
			];
			if (!VoiceNote.IsEmpty() && VoiceTried == TEXT("CaddieVoice")) W->AddSlot().AutoHeight().Padding(19, 4, 0, 0)[Para(VoiceNote, 12, Dim)];
			W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(TEXT("Voices marked fast start speaking sooner; the natural ones sound a little more human. In a round, the menu's Settings has the same choice."), 12, Dim)];
		}
		if (!bHear || !bSay)
			W->AddSlot().AutoHeight().Padding(19, 4, 0, 0)[Para(FString::Printf(TEXT("Both come with the game and run on this computer, free. Run the Big Splash Golf installer again to repair them.")), 12, Dim)];
		W->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[CadCheck(TEXT("Listen for \"Hey Caddie\" (the microphone stays on during a round)"), []() { return otg::prefs::CaddieWake(); }, [this](bool b) { otg::prefs::SetCaddieWake(b); Rebuild(); })];
		W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(TEXT("With this on, everything the microphone picks up is written out on this computer and dropped unless it began with \"Hey Caddie\". Only the question you ask goes any further. Off: the microphone is open only while the talk key is held."), 12, Dim)];
		W->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[CadCheck(TEXT("Say the answers out loud"), []() { return otg::prefs::CaddieSpeak(); }, [this](bool b) { otg::prefs::SetCaddieBool(TEXT("CaddieSpeak"), b); Rebuild(); })];
		W->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[CadCheck(TEXT("Give its thoughts before each shot, unasked (off: only when I ask)"), []() { return otg::prefs::CaddieAuto(); }, [this](bool b) { otg::prefs::SetCaddieBool(TEXT("CaddieAuto"), b); Rebuild(); })];
		Section(TEXT("Listening and the voice"), W);
	}

	// ---- the commentators: a page of their own
	if (PageOn(EPage::Commentary)) V->AddSlot().AutoHeight().Padding(0, 14, 0, 0).HAlign(HAlign_Left)[Ghost(TEXT("The commentators and the crowd have their own page: Commentary  >"), [this]() { GoToPage(EPage::Commentary); }, 13)];
	return Done();
}

// The commentators' page: how much they say, how many, their mood and voices; a line written by the caddie's
// model; the crowd. Its voices are the caddie's (the helper's /api/helper/caddie answer lists them)
TSharedRef<SWidget> SOTGMainMenu::CommentaryPage()
{
	if (!bCaddieAsked) { bCaddieAsked = true; CaddieRefresh(); }
	const TSharedPtr<FJsonObject> S = CaddieState;
	auto Has = [&](const TCHAR* K) { bool b = false; if (S.IsValid()) S->TryGetBoolField(K, b); return b; };

	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
	[
		SetHeader(TEXT("Commentary"), TEXT("Commentators call a round on a course as it's played: each hole introduced, where a shot is heading while it's in the air, what came of it as it stops, and the score when the ball drops - with the crowd reacting to the big moments. They and the caddie take turns."),
			Button(bCaddieWaiting ? TEXT("Checking...") : TEXT("Check again"), [this]() { CaddieRefresh(); Rebuild(); }, 13))
	];
	auto Section = [&](const FString& Title, const TSharedRef<SVerticalBox>& Inside) {
		V->AddSlot().AutoHeight().Padding(0, 14, 0, 0)
		[
			Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Caps(Title, 12, Accent)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Divider()]
				+ SVerticalBox::Slot().AutoHeight()[Inside], FMargin(24, 18))
		];
	};
	auto Done = [this, &V]() { return SAssignNew(CommentaryScroll, SScrollBox) + SScrollBox::Slot().HAlign(HAlign_Left).Padding(FMargin(0, 0, 16, 16))[SNew(SBox).MaxDesiredWidth(1100)[V]]; };

	if (!CaddieProblem.IsEmpty())
	{
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[CadLine(CadBad, FString::Printf(TEXT("Couldn't check what's set up: %s."), *CaddieProblem))];
		return Done();
	}
	if (!S.IsValid())
	{
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Para(TEXT("Checking what's set up on this computer..."), 14, Soft)];
		return Done();
	}
	if (!Has(TEXT("say")))
	{
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[CadLine(CadBad, TEXT("Part of the game is missing: the voices, so there's nobody to commentate. They come with the game and run on this computer, free - run the Big Splash Golf installer again to repair them."))];
		return Done();
	}

	const FString Level = otg::prefs::Commentary();
	const int32 Count = otg::prefs::CommentaryCount();
	const FString Mood = otg::prefs::CommentaryMood();
	// (the pairs recorded ahead of time that are on this computer: lib/recorded.js. One chosen that's gone is let go)
	TArray<TPair<FString, FString>> Pairs = { { FString(), TEXT("A voice each, picked below") } };
	TMap<FString, TArray<FString>> PairNames;
	const TArray<TSharedPtr<FJsonValue>>* Ps = nullptr;
	if (S->TryGetArrayField(TEXT("pairs"), Ps))
		for (const TSharedPtr<FJsonValue>& P : *Ps)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			FString Name;
			TArray<FString> Voices, Names;
			if (!P.IsValid() || !P->TryGetObject(O) || !(*O)->TryGetStringField(TEXT("name"), Name) || !(*O)->TryGetStringArrayField(TEXT("voices"), Voices) || !(*O)->TryGetStringArrayField(TEXT("names"), Names) || Voices.Num() != 2 || Names.Num() != 2) continue;
			const FString Id = Voices[0] + TEXT(",") + Voices[1];
			Pairs.Emplace(Id, Name + TEXT(" (recorded)"));
			PairNames.Add(Id, Names);
		}
	if (!otg::prefs::CommentaryPair().IsEmpty() && !PairNames.Contains(otg::prefs::CommentaryPair())) otg::prefs::SetCommentary(TEXT("CommentaryPair"), FString());
	const FString Pair = otg::prefs::CommentaryPair();
	// ---- the commentators
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		auto PickRow = [&](const FString& Label, const TArray<TPair<FString, FString>>& Choices, const FString& Cur, TFunction<void(const FString&)> Set) {
			TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).MinDesiredWidth(120)[Text(Label, 14, Ink)]];
			TArray<FString> Ids;
			TMap<FString, FString> Names;
			for (const TPair<FString, FString>& C : Choices) { Ids.Add(C.Key); Names.Add(C.Key, C.Value); }
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				otg::ui::Dropdown(Ids, Cur, [Names](const FString& Id) { const FString* N = Names.Find(Id); return N ? *N : Id; },
					[this, Set](const FString& Id) { Set(Id); Rebuild(); }, 14)
			];
			W->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Line];
		};
		PickRow(TEXT("How much"), { { TEXT("off"), TEXT("Off") }, { TEXT("highlights"), TEXT("Highlights only") }, { TEXT("all"), TEXT("Every shot") } }, Level, [](const FString& V) { otg::prefs::SetCommentary(TEXT("Commentary"), V); });
		if (Level != TEXT("off"))
		{
			PickRow(TEXT("Commentators"), { { TEXT("1"), TEXT("One") }, { TEXT("2"), TEXT("Two") } }, FString::FromInt(Count), [](const FString& V) { otg::prefs::SetCommentaryCount(FCString::Atoi(*V)); });
			PickRow(TEXT("Their mood"), { { TEXT("serious"), TEXT("Serious") }, { TEXT("funny"), TEXT("Funny") }, { TEXT("mean"), TEXT("Mean") } }, Mood, [](const FString& V) { otg::prefs::SetCommentary(TEXT("CommentaryMood"), V); });
			W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(Mood == TEXT("mean") ? TEXT("Mean: at your expense. Every bad shot gets what it deserves, and most good ones too.")
				: Mood == TEXT("funny") ? TEXT("Funny: a broadcast enjoying itself.") : TEXT("Serious: a broadcast's own voice."), 12, Dim)];
			// (what a good shot is, for who's playing)
			const FString Skill = otg::prefs::CommentarySkill();
			TArray<TPair<FString, FString>> Skills;
			for (const TCHAR* K : { TEXT("handicap"), TEXT("beginner"), TEXT("average"), TEXT("good"), TEXT("pro") }) Skills.Emplace(K, otg::prefs::CommentarySkillName(K));
			PickRow(TEXT("Judge me as"), Skills, Skill, [](const FString& V) { otg::prefs::SetCommentary(TEXT("CommentarySkill"), V); });
			W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(Skill == TEXT("handicap")
				? TEXT("Shots and scores are judged by each player's handicap, set on the Players page. A handicap of 0 counts as not set, and is judged as an average golfer.")
				: TEXT("Everyone who plays is judged at this level, whatever their handicap."), 12, Dim)];
			if (Pairs.Num() > 1) PickRow(TEXT("Voices"), Pairs, Pair, [this](const FString& V) { otg::prefs::SetCommentary(TEXT("CommentaryPair"), V); VoiceNote.Reset(); });
			// (a line of the mood to hear each voice by - the recorded pair's, two they've recorded)
			const FString LeadLine = Mood == TEXT("mean") ? TEXT("In the water. One stroke penalty, plus the cost of the ball.") : Mood == TEXT("funny") ? TEXT("Oh dear. That one has packed a swimsuit.") : TEXT("On the green, 12 feet away. A real chance.");
			const FString AnalystLine = Mood == TEXT("mean") ? TEXT("It was never in doubt.") : Mood == TEXT("funny") ? TEXT("I could hole that from here. I won't be asked to.") : TEXT("Perfectly judged. That's the shot of the hole.");
			const FString PairLead = Mood == TEXT("mean") ? TEXT("In the sand. This could take a few. 96 yards to the pin.") : Mood == TEXT("funny") ? TEXT("Now that's a golf shot. Putter in hand. 12 feet left.") : TEXT("On the green, and a real chance. 12 feet left.");
			const FString PairAnalyst = Mood == TEXT("mean") ? TEXT("I'm not angry. I'm not even disappointed. No, I am. I'm both.") : Mood == TEXT("funny") ? TEXT("I could hole that from here. I won't be asked to.") : TEXT("Oh, you beauty. That never wanted to be anywhere else.");
			auto Who = [&](const FString& Label, const TCHAR* Key, const FString& Line) {
				W->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).MinDesiredWidth(120)[Text(Label, 14, Ink)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Pair.IsEmpty() ? VoicePicker(Key) : StaticCastSharedRef<SWidget>(Text(PairNames[Pair][FCString::Strcmp(Key, TEXT("CommentaryVoice2")) == 0 ? 1 : 0], 14, Ink))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(bVoiceTrying && VoiceTried == Key ? FString(TEXT("Getting it ready...")) : FString(TEXT("Hear it")), [this, Key, Line]() { VoiceTry(Key, Line); }, 13)]
				];
				if (!VoiceNote.IsEmpty() && VoiceTried == Key) W->AddSlot().AutoHeight().Padding(19, 4, 0, 0)[Para(VoiceNote, 12, Dim)];
			};
			Who(Count == 2 ? TEXT("The lead") : TEXT("Their voice"), TEXT("CommentaryVoice1"), Pair.IsEmpty() ? LeadLine : PairLead);
			if (Count == 2) Who(TEXT("The analyst"), TEXT("CommentaryVoice2"), Pair.IsEmpty() ? AnalystLine : PairAnalyst);
			if (!Pair.IsEmpty()) W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(TEXT("Recorded ahead of time, so they sound more like people and there's no wait for them. They say only what they've recorded: they don't name the players, and AI can't write for them."), 12, Dim)];
			else if (Count == 2) W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(TEXT("Two talk to each other: the analyst answers the lead, and they call each other by name when their voices have one. The first time a voice is used it downloads its speech model (90 MB or more)."), 12, Dim)];
		}
		Section(TEXT("The commentators"), W);
	}
	if (Level == TEXT("off")) return Done();

	// ---- a line written as you play, by whoever answers the caddie (nothing's written for the recorded pair)
	if (Pair.IsEmpty())
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		const bool bPlain = otg::prefs::CaddieBrain() == TEXT("plain");
		const FString Writing = otg::prefs::CommentaryWriting();
		W->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).MinDesiredWidth(120)[Text(TEXT("Written by AI"), 14, Ink)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				otg::ui::Dropdown({ TEXT("talk"), TEXT("line"), TEXT("stock") }, Writing, [](const FString& Id) { return otg::prefs::CommentaryWritingName(Id); },
					[this](const FString& Id) { otg::prefs::SetCommentary(TEXT("CommentaryWriting"), Id); Rebuild(); }, 14)
			]
		];
		W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(bPlain
			? TEXT("Needs a model: with \"the game's own words\" chosen for the caddie's answers, the commentators keep to their stock lines.")
			: Writing == TEXT("talk") ? TEXT("Whoever answers the caddie is told your level and how the round has gone, and writes what's said about each hole, shot and score, so it's different every round. Claude writes the whole exchange, one small request each time; a model on this computer writes the replies to the stock calls. What isn't written in time is a stock line instead.")
			: Writing == TEXT("line") ? TEXT("Whoever answers the caddie is told your level and how the round has gone, and writes a sentence about what's just happened. Asked on the shots worth a word and about two in three of the rest; with Claude, that's a small request each time. If it isn't written before its moment has passed, a stock line is said instead.")
			: TEXT("Only the stock lines: nothing is asked of a model."), 12, Dim)];
		W->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)[Ghost(PageOn(EPage::Caddie) ? TEXT("Who answers is chosen on the Caddie page  >") : TEXT("To choose who answers, turn on the Talking caddie add-on  >"), [this]() { GoToPage(EPage::Caddie); }, 12)];
		Section(TEXT("Written as you play"), W);
	}

	// ---- the crowd
	{
		TSharedRef<SVerticalBox> W = SNew(SVerticalBox);
		W->AddSlot().AutoHeight()[CadCheck(TEXT("Cheers and groans under the commentary"), []() { return otg::prefs::CommentaryCrowd(); }, [this](bool b) { otg::prefs::SetCaddieBool(TEXT("CommentaryCrowd"), b); Rebuild(); })];
		W->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(TEXT("A roar for a hole in one, an eagle, a chip-in or a long putt dropping; applause for a close approach, a birdie or a big drive; \"aww\" for a putt that just misses, a groan for the water and a gasp for out of bounds."), 12, Dim)];
		Section(TEXT("The crowd"), W);
	}
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Para(TEXT("In a round, the menu's Settings has the same: the commentary off or how much they say, how many there are, their mood, how they judge you, and the crowd."), 12, Dim)];
	return Done();
}

// ------------------------------------------------------------------ the voice

TSharedRef<SWidget> SOTGMainMenu::VoicePicker(const TCHAR* Key)
{
	// ("" the helper's own choice; else one of its voices: lib/voice.js)
	TArray<FString> Ids = { FString() };
	TMap<FString, FString> Names;
	FString Usual;
	if (CaddieState.IsValid())
	{
		// (the caddie's usual one is the helper's to say; the commentators' are lib/commentary.js's)
		if (FCString::Strcmp(Key, TEXT("CaddieVoice")) == 0) CaddieState->TryGetStringField(TEXT("voice"), Usual);
		else Usual = FCString::Strcmp(Key, TEXT("CommentaryVoice2")) == 0 ? TEXT("kokoro:am_puck") : TEXT("kokoro:bm_george");
		const TArray<TSharedPtr<FJsonValue>>* Vs = nullptr;
		if (CaddieState->TryGetArrayField(TEXT("voices"), Vs))
			for (const TSharedPtr<FJsonValue>& V : *Vs)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				FString Id, Label;
				if (V.IsValid() && V->TryGetObject(O) && (*O)->TryGetStringField(TEXT("id"), Id) && (*O)->TryGetStringField(TEXT("label"), Label)) { Ids.Add(Id); Names.Add(Id, Label); }
			}
	}
	const FString Cur = otg::prefs::Voice(Key);
	const FString* UsualName = Names.Find(Usual);
	const FString First = UsualName ? FString::Printf(TEXT("The usual one: %s"), **UsualName) : FString(TEXT("The usual one"));
	return otg::ui::Dropdown(Ids, Ids.Contains(Cur) ? Cur : FString(),
		[Names, First](const FString& Id) { const FString* N = Names.Find(Id); return N ? *N : First; },
		[this, Key](const FString& Id) {
			otg::prefs::SetVoice(Key, Id);
			VoiceNote.Reset();
			Rebuild();
		}, 14);
}

// A line said in the voice picked: made by the helper (the first time, after the voice's download),
// played here
void SOTGMainMenu::VoiceTry(const TCHAR* Key, const FString& Words)
{
	UGameInstance* G = GameInstance();
	UOTGHelperSubsystem* H = G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
	if (!H || bVoiceTrying) return;
	bVoiceTrying = true;
	VoiceTried = Key;
	// ("" picked: the usual voice - the commentators' own, not the caddie's)
	const bool bAnalyst = FCString::Strcmp(Key, TEXT("CommentaryVoice2")) == 0;
	FString Which = FCString::Strcmp(Key, TEXT("CaddieVoice")) == 0 ? otg::prefs::Voice(Key) : otg::prefs::CommentaryVoice(bAnalyst ? 1 : 0);
	const bool bRecorded = Which.StartsWith(TEXT("recorded:"));
	if (Which.IsEmpty() && FCString::Strcmp(Key, TEXT("CaddieVoice")) != 0) Which = FCString::Strcmp(Key, TEXT("CommentaryVoice2")) == 0 ? TEXT("kokoro:am_puck") : TEXT("kokoro:bm_george");
	VoiceNote = bRecorded ? FString() : FString(TEXT("The first time a voice is used it's downloaded: a minute or more. After that, a second or two."));
	Rebuild();
	FString Asked;
	{
		TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
		J->SetStringField(TEXT("text"), Words);
		J->SetStringField(TEXT("voice"), Which);
		const TSharedRef<TJsonWriter<>> Wr = TJsonWriterFactory<>::Create(&Asked);
		FJsonSerializer::Serialize(J, Wr);
	}
	const double T0 = FPlatformTime::Seconds();
	TWeakPtr<SOTGMainMenu> Weak = StaticCastSharedRef<SOTGMainMenu>(AsShared());
	H->Request(TEXT("POST"), TEXT("/api/helper/caddie/say"), Asked, [Weak, T0, bRecorded](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		const TSharedPtr<SOTGMainMenu> Me = Weak.Pin();
		if (!Me.IsValid()) return;
		Me->bVoiceTrying = false;
		const TSharedPtr<FJsonObject>* O = nullptr;
		FString File;
		TArray<uint8> B;
		UGameInstance* GI = GameInstance();
		UWorld* World = GI ? GI->GetWorld() : nullptr;
		if (Code != 200 || !Json.IsValid() || !Json->TryGetObject(O) || !(*O)->TryGetStringField(TEXT("file"), File))
		{
			FString Why;
			if (Json.IsValid() && Json->TryGetObject(O)) (*O)->TryGetStringField(TEXT("error"), Why);
			Me->VoiceNote = TEXT("That voice couldn't be made: ") + (Why.IsEmpty() ? (Code ? FString::Printf(TEXT("the game's helper answered %d"), Code) : Raw.Left(160)) : Why);
		}
		// (a 16-bit mono WAV, its 44-byte header first: lib/voice.js writes it so)
		else if (!World || !FFileHelper::LoadFileToArray(B, *File) || B.Num() <= 44) Me->VoiceNote = TEXT("The voice was made, but its sound couldn't be played.");
		else
		{
			uint32 Rate = 24000;
			FMemory::Memcpy(&Rate, B.GetData() + 24, 4);
			const int32 Bytes = (B.Num() - 44) & ~1;
			if (Me->VoiceSound.IsValid()) Me->VoiceSound->Stop();
			USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(World);
			Wave->SetSampleRate(Rate);
			Wave->NumChannels = 1;
			Wave->Duration = INDEFINITELY_LOOPING_DURATION;
			Wave->SoundGroup = SOUNDGROUP_Voice;
			Wave->bLooping = false;
			Wave->QueueAudio(B.GetData() + 44, Bytes);
			UAudioComponent* Sound = UGameplayStatics::CreateSound2D(World, Wave, 1.0f, 1.0f, 0.0f, nullptr, false, false);
			Me->VoiceWave.Reset(Wave);
			Me->VoiceSound.Reset(Sound);
			if (Sound) { Sound->bIsUISound = true; Sound->Play(); }
			bool bKept = false;
			(*O)->TryGetBoolField(TEXT("kept"), bKept);
			Me->VoiceNote = !Sound ? FString(TEXT("The voice was made, but its sound couldn't be played."))
				: bRecorded ? FString()
				: bKept ? FString(TEXT("Said before, so kept: no wait."))
				: FString::Printf(TEXT("Made in %.1f seconds, for %.1f seconds of speech."), FPlatformTime::Seconds() - T0, double(Bytes) / 2 / FMath::Max(1u, Rate));
		}
		if (Me->Page == EPage::Caddie || Me->Page == EPage::Commentary) Me->Rebuild();
	});
}

// ------------------------------------------------------------------ the sound devices

TSharedRef<SWidget> SOTGMainMenu::MicPicker()
{
	// ("" Windows' default; else a microphone's name)
	TArray<FString> Ids = { FString() };
	TMap<FString, FString> Names;
	FString DefName;
	for (const otg::audio::FDevice& D : otg::audio::Microphones())
	{
		Ids.Add(D.Id);
		Names.Add(D.Id, D.Name);
		if (D.bDefault) DefName = D.Name;
	}
	FString Cur = otg::prefs::Microphone();
	if (!Cur.IsEmpty() && !Ids.Contains(Cur)) { Ids.Add(Cur); Names.Add(Cur, Cur + TEXT(" (not plugged in)")); }
	return otg::ui::Dropdown(Ids, Cur,
		[Names, DefName](const FString& Id) {
			if (Id.IsEmpty()) return DefName.IsEmpty() ? FString(TEXT("Windows' default")) : FString::Printf(TEXT("Windows' default (%s)"), *DefName);
			const FString* N = Names.Find(Id);
			return N ? *N : Id;
		},
		[this](const FString& Id) {
			otg::prefs::SetSoundDevice(TEXT("Microphone"), Id);
			otg::audio::MicrophoneIndex(CaddieMic);
			Rebuild();
		}, 14);
}

TSharedRef<SWidget> SOTGMainMenu::SpeakerPicker()
{
	if (!bSpeakersAsked)
	{
		bSpeakersAsked = true;
		TWeakPtr<SOTGMainMenu> Weak = StaticCastSharedRef<SOTGMainMenu>(AsShared());
		otg::audio::ListSpeakers([Weak](const TArray<otg::audio::FDevice>& All, const FString& Now) {
			const TSharedPtr<SOTGMainMenu> Me = Weak.Pin();
			if (!Me.IsValid()) return;
			Me->SpeakerList.Reset();
			for (const otg::audio::FDevice& D : All) Me->SpeakerList.Add({ D.Id, D.Name + (D.bDefault ? TEXT(" *") : TEXT("")) });
			Me->SpeakerNow = Now;
			if (Me->Page == EPage::Settings) Me->Rebuild();
		});
	}
	if (SpeakerList.IsEmpty()) return Text(TEXT("Finding the speakers..."), 13, Soft);
	TArray<FString> Ids = { FString() };
	TMap<FString, FString> Names;
	FString DefName;
	for (const TPair<FString, FString>& D : SpeakerList)
	{
		Ids.Add(D.Key);
		if (D.Value.EndsWith(TEXT(" *"))) { DefName = D.Value.LeftChop(2); Names.Add(D.Key, DefName); }
		else Names.Add(D.Key, D.Value);
	}
	FString Cur = otg::prefs::Speakers();
	if (!Cur.IsEmpty() && !Ids.Contains(Cur)) { Ids.Add(Cur); Names.Add(Cur, TEXT("The speakers chosen before (not plugged in)")); }
	return otg::ui::Dropdown(Ids, Cur,
		[Names, DefName](const FString& Id) {
			if (Id.IsEmpty()) return DefName.IsEmpty() ? FString(TEXT("Windows' default")) : FString::Printf(TEXT("Windows' default (%s)"), *DefName);
			const FString* N = Names.Find(Id);
			return N ? *N : Id;
		},
		[this](const FString& Id) {
			otg::prefs::SetSoundDevice(TEXT("Speakers"), Id);
			otg::audio::UseSpeakers(Id);
			bSpeakersAsked = false;   // (asked again: the one playing now)
			Rebuild();
		}, 14);
}
