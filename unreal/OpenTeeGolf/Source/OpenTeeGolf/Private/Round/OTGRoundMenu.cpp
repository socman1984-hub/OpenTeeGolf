// The round's menu (Esc, or the Menu button at the top right of the HUD), and what it does to the round:
// the hole's flyover again, finishing the hole (with a penalty stroke), skipping to the next hole or going
// to any hole of the round (online: once everyone says yes - FOTGRoundHoleVote), handing the turn to
// another player (a click on their name), the settings a player changes while playing, and the launch
// monitor. See OTGRound.h.

#include "Round/OTGRound.h"
#include "App/OTGNetSubsystem.h"
#include "App/OTGKeys.h"
#include "App/OTGPrefs.h"
#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "UI/Designer/SOTGCourseDesigner.h"
#include "Dom/JsonObject.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRoundMenu, Log, All);

#include "Round/OTGRoundShared.h"

using namespace otg::ui;

// ------------------------------------------------------------------ the menu

void AOTGRound::MenuKey()
{
	if (bPaused && MenuDialog != EMenuDialog::None) SetMenuDialog(EMenuDialog::None);
	else if (IsFreeView()) ToggleFreeView();
	else TogglePause();
}

void AOTGRound::ShowMenu(int32 Tab)
{
	if (!Hud) return;
	if (Tab >= 0 && Tab != MenuTab) MenuScroll.Reset();
	if (Tab >= 0) MenuDialog = EMenuDialog::None;
	if (Tab >= 0) MenuTab = FMath::Clamp(Tab, 0, 3);
	const bool Modern = otg::menu::Modern();
	if (Modern && MenuTab == 0)
	{
		ShowModernMenu(SNullWidget::NullWidget);
		return;
	}
	TWeakObjectPtr<AOTGRound> Self(this);
	auto Do = [Self](TFunction<void(AOTGRound&)> F) { return [Self, F]() { if (Self.IsValid()) F(*Self); }; };
	// (the menu closed first: play goes on)
	auto Closed = [Self](TFunction<void(AOTGRound&)> F) { return [Self, F]() { if (!Self.IsValid()) return; if (Self->bPaused) Self->TogglePause(); F(*Self); }; };
	auto Again = [Self]() { if (Self.IsValid() && Self->bPaused) Self->ShowMenu(); };

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	auto Section = [&](const FString& S) { Body->AddSlot().AutoHeight().Padding(0, 14, 0, 6)[Text(S.ToUpper(), 12, Modern ? otg::menu::Lime : Gold, "Bold")]; };
	auto Note = [&](const FString& S, const FLinearColor& C = Soft) { Body->AddSlot().AutoHeight().Padding(0, 2, 0, 4)[SNew(STextBlock).Text(FText::FromString(S)).Font(Font(12)).ColorAndOpacity(C).AutoWrapText(true)]; };
	// (a setting: its name on the left, its dropdown or tick box on the right)
	auto Row = [&](const FString& Label, const TSharedRef<SWidget>& Control, bool bEnabled = true) {
		Body->AddSlot().AutoHeight().Padding(0, Modern ? 8 : 3)
		[
			SNew(SHorizontalBox).IsEnabled(bEnabled)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(Label, Modern ? 16 : 14, Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(250)[Control]]
		];
	};
	auto Btn = [&](const FString& Label, TFunction<void()> OnClick, bool bEnabled = true, bool bOn = false) {
		TSharedRef<SButton> B = Button(Label, OnClick, 15, bOn);
		B->SetEnabled(bEnabled);
		Body->AddSlot().AutoHeight().Padding(0, 3).HAlign(HAlign_Left)[B];
	};

	if (MenuTab == 0)
	{
		const bool bHoles = !bRange && !Replay.bWatch && Data && Data->Holes.IsValidIndex(HoleIndex);   // (watching replays from the menu: no hole being played)
		if (bHoles)
		{
			const FOTGHole& H = Hole();
			const FString Who = Turns.Game->Single() ? FString() : Turns.Game->SideLabel(Turns.SideIdx) + TEXT("  ·  ");
			Body->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
			[
				Text(FString::Printf(TEXT("Hole %d  ·  Par %d  ·  %s%d stroke%s"), H.Number, H.Par, *Who, Strokes, Strokes == 1 ? TEXT("") : TEXT("s")), 17, Ink, "Bold")
			];
			// ---- this hole
			Section(TEXT("This hole"));
			if (!bMini) Btn(otg::keys::Get(TEXT("flyover")).Num() ? FString::Printf(TEXT("Watch the hole's flyover (%s)"), *otg::keys::Names(TEXT("flyover"))) : FString(TEXT("Watch the hole's flyover")), Closed([](AOTGRound& R) { R.WatchFlyover(); }), Phase == EPhase::Ready);
			// finishing it: the strokes it would likely take from here, and a penalty stroke (practice: nothing to score)
			if (!bPractice)
			{
				const bool bMine = !Online.bOn || Online.bTogether || Online.IsLocalSide(Turns.SideIdx);
				const bool bCan = Phase == EPhase::Ready && bMine && !Replay.bOn && !Turns.Game->Sides[Turns.SideIdx].bHoled;
				int32 More = 0;
				const int32 Score = FinishScore(&More);
				const FString For = Turns.Game->Single() || Online.bTogether ? FString() : FString::Printf(TEXT(" for %s"), *Turns.Game->SideLabel(Turns.SideIdx));
				Btn(FString::Printf(TEXT("Finish this hole%s (scores %d)"), *For, Score), Closed([](AOTGRound& R) { R.FinishHole(); }), bCan);
				Note(bCan ? FString::Printf(TEXT("%d taken so far, about %d more to hole out from here, and 1 penalty stroke%s."), Strokes, More, Score >= MaxStrokes() ? TEXT(" (no more than the hole's most)") : TEXT(""))
					: Phase != EPhase::Ready ? FString(TEXT("Once the ball has stopped."))
					: FString(TEXT("Only on your own turn.")));
			}
			// ---- another hole
			Section(TEXT("Another hole"));
			const bool bVoting = HoleVote.State != FOTGRoundHoleVote::EState::None;
			const bool bAsk = Online.bOn;
			if (!bPractice) Btn(bAsk ? TEXT("Ask to skip to the next hole") : TEXT("Skip to the next hole"), Closed([](AOTGRound& R) { R.SkipHole(); }), Phase != EPhase::Done && !bVoting);
			{
				TArray<FString> Holes;
				for (int32 i = FirstHole; i < LastHole; i++) if (i != HoleIndex) Holes.Add(FString::FromInt(Data->Holes[i].Number));
				if (!Holes.Contains(FString::FromInt(MenuHolePick))) MenuHolePick = Holes.Num() ? FCString::Atoi(*Holes[0]) : -1;
				const UOTGCourseData* D = Data;
				TSharedRef<SWidget> Pick = Dropdown(Holes, FString::FromInt(MenuHolePick),
					[D](const FString& V) {
						for (const FOTGHole& X : D->Holes) if (X.Number == FCString::Atoi(*V)) return FString::Printf(TEXT("Hole %d  ·  Par %d"), X.Number, X.Par);
						return V;
					},
					[Self](const FString& V) { if (Self.IsValid()) { Self->MenuHolePick = FCString::Atoi(*V); Self->ShowMenu(); } }, 14);
				TSharedRef<SButton> Go = Button(bAsk ? TEXT("Ask to go") : TEXT("Go"), Closed([](AOTGRound& R) { R.GoToHole(R.MenuHolePick); }), 15);
				Go->SetEnabled(Holes.Num() > 0 && Phase != EPhase::Done && !bVoting);
				Body->AddSlot().AutoHeight().Padding(0, 3)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("Go to"), 14, Ink)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(200)[Pick]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Go]
				];
			}
			if (bVoting && HoleVote.IsAsking())
			{
				Note(TEXT("Waiting for ") + HoleVote.Waiting() + TEXT(" to say yes."), Gold);
				Btn(TEXT("Stop asking"), Do([Again](AOTGRound& R) { R.HoleVote.Cancel(TEXT("You stopped asking")); Again(); }));
			}
			else if (!bPractice) Note(bAsk ? TEXT("Online, everyone has to say yes first. The hole you leave isn't scored.") : TEXT("The hole you leave isn't scored. To play a skipped hole later, pick it here."));
			// ---- players
			if (!Turns.Game->Single() && !Online.bTogether)
			{
				Section(TEXT("Whose turn"));
				Note(TEXT("Click a player's name at the top left to make it their turn."));
			}
		}
		Section(TEXT("The round"));
		{
			TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
			Line->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Scorecard"), Closed([](AOTGRound& R) { R.ToggleScorecard(); }), 15)];
			if (History.bOn && History.Rec.Shots.Num() > 8) Line->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Highlights"), Closed([](AOTGRound& R) { R.WatchHighlights(); }), 15)];
			if (bHoles && !bMini)
			{
				TSharedRef<SButton> Ed = Button(TEXT("Edit this hole's flyover"), Closed([](AOTGRound& R) { R.EditFlyover(); }), 15);
				Ed->SetEnabled(!Online.bOn);
				if (!otg::addons::On(TEXT("editor"))) Ed->SetVisibility(EVisibility::Collapsed);
				Line->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Ed];
			}
			Line->AddSlot().AutoWidth()[Button(Keep.HasPlay() ? TEXT("Save and quit") : TEXT("Quit to the main menu"), Do([](AOTGRound& R) { R.QuitToMenu(); }), 15)];
			Body->AddSlot().AutoHeight().Padding(0, 3)[Line];
			if (Keep.HasPlay()) Note(TEXT("The round is saved after every shot. Carry on with it later from the Play page."));
		}
	}
	else if (MenuTab == 1)
	{
		Body->AddSlot().AutoHeight().Padding(0, 10, 0, 4)[Text(TEXT("Changes take effect at once. The keys are changed from the main menu: Settings, then Key bindings."), 13, Soft)];
		Section(TEXT("Holes"));
		Row(TEXT("Start of each hole"), Dropdown({ TEXT("flyover"), TEXT("overview"), TEXT("none") }, otg::prefs::HoleIntro(),
			[](const FString& V) {
				return V == TEXT("overview") ? FString(TEXT("Look from above the tee")) : V == TEXT("none") ? FString(TEXT("Straight to the ball")) : FString(TEXT("Fly over the hole"));
			},
			[Again](const FString& V) { otg::prefs::SetHoleIntro(V); Again(); }, 14));
		Row(TEXT("Skip the scorecard between holes"), Check(TEXT("Go straight on"), otg::prefs::SkipScorecard(), [Again](bool b) { otg::prefs::SetSkipScorecard(b); Again(); }, 14));
		Section(TEXT("How it reads and plays"));
		Row(TEXT("Units"), Dropdown({ TEXT("Imperial"), TEXT("Metric") }, otg::units::Metric() ? TEXT("Metric") : TEXT("Imperial"),
			[](const FString& U) { return U == TEXT("Metric") ? FString(TEXT("Metric (metres, km/h)")) : FString(TEXT("Imperial (yards, mph)")); },
			[Again](const FString& U) { otg::units::SetMetric(U == TEXT("Metric")); Again(); }, 14));
		{
			const TArray<FString> Speeds = { TEXT("course"), TEXT("7"), TEXT("8"), TEXT("9"), TEXT("10"), TEXT("11"), TEXT("12"), TEXT("13") };
			const float G = otg::prefs::GreenSpeed();
			const FString Cur = G > 0.f ? FString::SanitizeFloat(G, 0) : FString(TEXT("course"));
			Row(Online.bOn ? TEXT("Green speed (the course's own online)") : TEXT("Green speed"), Dropdown(Speeds, Speeds.Contains(Cur) ? Cur : FString(TEXT("course")),
				[](const FString& V) { return V == TEXT("course") ? FString(TEXT("As the course has it")) : TEXT("Stimp ") + V; },
				[Again](const FString& V) { otg::prefs::SetGreenSpeed(V == TEXT("course") ? 0.f : FCString::Atof(*V)); Again(); }, 14), !Online.bOn);
		}
		Row(Online.bOn ? TEXT("Sloped lies (always on online)") : TEXT("Sloped lies"), Check(TEXT("Slopes change the shot"), otg::prefs::SlopedLies() || Online.bOn,
			[Again](bool b) { otg::prefs::SetSlopedLies(b); Again(); }, 14), !Online.bOn);
		if (otg::addons::On(TEXT("gamepad")))
			Row(TEXT("Stick swing"), Dropdown({ TEXT("easy"), TEXT("normal"), TEXT("hard") }, otg::prefs::StickForgive(), [](const FString& V) { return otg::prefs::StickForgiveLabel(V); },
				[Again](const FString& V) { otg::prefs::SetStickForgive(V); Again(); }, 14));
		Row(TEXT("Course conditions"), Dropdown({ TEXT("weather"), TEXT("soft"), TEXT("normal"), TEXT("firm") }, otg::prefs::Ground(),
			[](const FString& V) { return V == TEXT("soft") ? FString(TEXT("Soft")) : V == TEXT("normal") ? FString(TEXT("Normal")) : V == TEXT("firm") ? FString(TEXT("Firm")) : FString(TEXT("As the weather left it")); },
			[Again](const FString& V) { otg::prefs::SetGround(V); Again(); }, 14));
		// (the look's applied again as soon as it's changed: FOTGRoundScene::LookStampNow)
		Row(TEXT("Picture brightness"), Dropdown(otg::prefs::BrightnessKeys(), otg::prefs::BrightnessKey(), [](const FString& V) { return otg::prefs::BrightnessLabel(V); },
			[Again](const FString& V) { otg::prefs::SetBrightness(V); Again(); }, 14));
		Section(TEXT("Sound"));
		auto Volume = [&](const TCHAR* Name, const TCHAR* Key, float (*Get)()) {
			Row(Name, SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[SNew(SSlider).Value_Lambda([Get]() { return Get(); }).OnValueChanged_Lambda([Key](float X) { otg::prefs::SetVolume(Key, X); })]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
				[
					SNew(SBox).WidthOverride(48)[SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink)
						.Text_Lambda([Get]() { const int32 P = FMath::RoundToInt(Get() * 100); return FText::FromString(P ? FString::Printf(TEXT("%d%%"), P) : FString(TEXT("Off"))); })]
				]);
		};
		Volume(TEXT("Ball sounds"), TEXT("BallVolume"), &otg::prefs::BallVolume);
		Row(TEXT("Club hit"), Check(TEXT("Hear the club on the ball"), otg::prefs::ClubSound(), [Again](bool b) { otg::prefs::SetClubSound(b); Again(); }, 14));
		Volume(TEXT("Birds"), TEXT("BirdVolume"), &otg::prefs::BirdVolume);
		Section(TEXT("Help while you play"));
		Row(TEXT("Ball in long grass"), Dropdown({ TEXT("outline"), TEXT("tag"), TEXT("none") }, otg::prefs::BallMarker(),
			[](const FString& M) { return M == TEXT("tag") ? FString(TEXT("A \"Ball\" tag")) : M == TEXT("none") ? FString(TEXT("Nothing")) : FString(TEXT("An outline")); },
			[Again](const FString& M) { otg::prefs::SetBallMarker(M); Again(); }, 14));
		Row(TEXT("Trees in the way"), Check(TEXT("See through them"), otg::prefs::SeeThrough(), [Again](bool b) { otg::prefs::SetSeeThrough(b); Again(); }, 14));
		// (on a putt it changes at once)
		Row(TEXT("Slopes on putts"), Dropdown({ TEXT("grid"), TEXT("heat"), TEXT("off") }, otg::prefs::PuttSlopes(), [](const FString& V) { return otg::prefs::PuttSlopesLabel(V); },
			[Self, Again](const FString& V) {
				otg::prefs::SetPuttSlopes(V);
				if (Self.IsValid()) { Self->SlopeGrid.Putting.Reset(); if (Self->OnGreen()) Self->SlopeGrid.Away = TEXT("off"); }
				Again();
			}, 14));
		Row(TEXT("Heatmap covers"), Dropdown({ TEXT("all"), TEXT("green") }, otg::prefs::HeatFairway() ? TEXT("all") : TEXT("green"),
			[](const FString& V) { return V == TEXT("all") ? FString(TEXT("Fairway and green")) : FString(TEXT("Green only")); },
			[Self, Again](const FString& V) {
				otg::prefs::SetHeatFairway(V == TEXT("all"));
				if (Self.IsValid() && Self->SlopeGrid.Wanted() == TEXT("heat") && V == TEXT("all")) Self->ShowGreenSlopes(TEXT("all"));
				Again();
			}, 14));
		// (the heatmap follows as it's dragged)
		Row(TEXT("Heatmap strength"), SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider).Value_Lambda([]() { return (otg::prefs::HeatStrength() - 0.1f) / 0.9f; })
				.OnValueChanged_Lambda([](float X) { otg::prefs::SetHeatStrength(0.1f + 0.9f * X); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(48)[SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink)
					.Text_Lambda([]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(otg::prefs::HeatStrength() * 100))); })]
			]);
		Row(TEXT("Heatmap color key"), Check(TEXT("Show it on the minimap"), otg::prefs::HeatKey(), [Again](bool b) { otg::prefs::SetHeatKey(b); Again(); }, 14));
		// (putting: aimed for the break, at once on the green while the putt's being lined up)
		Row(TEXT("Putt auto-aim"), Check(TEXT("Aim for the green's break"), otg::prefs::PuttAutoAim(), [Self, Again](bool b) {
			otg::prefs::SetPuttAutoAim(b);
			if (Self.IsValid() && Self->Phase == EPhase::Ready && Self->OnGreen() && !Self->bMini) Self->ResetAim(true);
			Again();
		}, 14));
		// (the keys along the bottom: the same as the shot data settings' "keys" part, Shown or Hidden)
		Row(TEXT("Keys along the bottom"), Check(TEXT("Show them"), otg::prefs::HudPlace(TEXT("keys"), TEXT("bc")) != TEXT("off"), [Self, Again](bool b) {
			otg::prefs::SetHudPlace(TEXT("keys"), b ? TEXT("bc") : TEXT("off"));
			if (Self.IsValid() && Self->Hud) Self->Hud->LayoutHud();
			Again();
		}, 14));
		Row(TEXT("Club suggestions"), Check(TEXT("The caddie picks"), otg::prefs::Caddie(), [Self, Again](bool b) {
			otg::prefs::SetCaddie(b);
			if (Self.IsValid() && Self->Phase == EPhase::Ready) Self->AutoClub();
			Again();
		}, 14));
		// (full shots: aimed for how the player hits the club, at once; off, back to the pin or the fairway)
		Row(TEXT("Shot auto-aim"), Check(TEXT("The caddie aims"), otg::prefs::CaddieAim(), [Self, Again](bool b) {
			otg::prefs::SetCaddieAim(b);
			if (Self.IsValid() && Self->Phase == EPhase::Ready && !Self->OnGreen() && !Self->bMini && !Self->bRange && !Self->Replay.bWatch && !Self->DrillShot()) { Self->ResetAim(Self->Strokes > 0); Self->Camera.AddressView(false); }
			Again();
		}, 14));
		// (the swing coach answers through the caddie too, so who answers and the voice are there for either)
		const bool bCaddieOn = otg::addons::On(TEXT("caddie")), bAnswers = bCaddieOn || otg::addons::On(TEXT("coach"));
		// (who answers when the caddie's asked: the main menu's Caddie page has the same, and how to set
		// each up; the next question goes to the one picked)
		if (bAnswers) Row(bCaddieOn ? TEXT("The caddie's answers") : TEXT("The coach's answers"), Dropdown({ TEXT("auto"), TEXT("claude"), TEXT("local"), TEXT("plain") }, otg::prefs::CaddieBrain(),
			[](const FString& V) {
				return V == TEXT("claude") ? FString(TEXT("Claude")) : V == TEXT("local") ? FString(TEXT("A model on this computer"))
					: V == TEXT("plain") ? FString(TEXT("The game's own words")) : FString(TEXT("Best there is"));
			},
			[Self, Again](const FString& V) {
				otg::prefs::SetCaddieBrain(V);
				if (Self.IsValid()) Self->CaddieWarm();
				Again();
			}, 14));
		if (bCaddieOn) Row(TEXT("Before each shot"), Check(TEXT("The caddie gives its thoughts unasked"), otg::prefs::CaddieAuto(), [Self, Again](bool b) {
			otg::prefs::SetCaddieBool(TEXT("CaddieAuto"), b);
			if (Self.IsValid() && b && Self->Phase == AOTGRound::EPhase::Ready) Self->CaddieShotReady();   // (this shot's at once)
			Again();
		}, 14));
		// (off: the answers only on screen; on again, the voice readied for the next one)
		if (bAnswers) Row(bCaddieOn ? TEXT("The caddie's voice") : TEXT("The coach's voice"), Check(TEXT("Say the answers out loud"), otg::prefs::CaddieSpeak(), [Self, Again](bool b) {
			otg::prefs::SetCaddieBool(TEXT("CaddieSpeak"), b);
			if (Self.IsValid()) { if (b) Self->CaddieWarm(); else Self->CaddieHush(); }
			Again();
		}, 14));
		// (which voice: the helper's list, once it's said what there is - the quicker ones marked fast.
		// What's being said stops; the next answer is in the new voice, readied now)
		if (bAnswers && CaddieVoices().Num() && otg::prefs::CaddieSpeak())
		{
			TArray<FString> Ids = { FString() };
			TMap<FString, FString> VoiceNames;
			for (const TPair<FString, FString>& V : CaddieVoices()) { Ids.Add(V.Key); VoiceNames.Add(V.Key, V.Value); }
			const FString Cur = otg::prefs::CaddieVoice();
			Row(TEXT("Which voice"), Dropdown(Ids, Ids.Contains(Cur) ? Cur : FString(),
				[VoiceNames](const FString& V) { const FString* N = VoiceNames.Find(V); return N ? *N : FString(TEXT("The usual one")); },
				[Self, Again](const FString& V) {
					otg::prefs::SetCaddieVoice(V);
					if (Self.IsValid()) { Self->CaddieHush(); Self->CaddieWarm(); }
					Again();
				}, 14));
		}
		// (the commentators: how much they say, how many, and in what mood - their voices are on the main
		// menu's Commentary page. A change takes effect from the next shot; turned off, they stop at once)
		if (!bRange && !bMini && otg::addons::On(TEXT("commentary")))
		{
			Section(TEXT("Commentary"));
			Row(TEXT("Commentary"), Dropdown({ TEXT("off"), TEXT("highlights"), TEXT("all") }, otg::prefs::Commentary(),
				[](const FString& V) { return V == TEXT("all") ? FString(TEXT("Every shot")) : V == TEXT("highlights") ? FString(TEXT("Highlights only")) : FString(TEXT("Off")); },
				[Self, Again](const FString& V) {
					otg::prefs::SetCommentary(TEXT("Commentary"), V);
					if (Self.IsValid() && V == TEXT("off")) Self->CommentaryHush();
					Again();
				}, 14));
			if (otg::prefs::Commentary() != TEXT("off"))
			{
				Row(TEXT("Commentators"), Dropdown({ TEXT("1"), TEXT("2") }, FString::FromInt(otg::prefs::CommentaryCount()),
					[](const FString& V) { return V == TEXT("1") ? FString(TEXT("One")) : FString(TEXT("Two: a lead and an analyst")); },
					[Again](const FString& V) { otg::prefs::SetCommentaryCount(FCString::Atoi(*V)); Again(); }, 14));
				Row(TEXT("Their mood"), Dropdown({ TEXT("serious"), TEXT("funny"), TEXT("mean") }, otg::prefs::CommentaryMood(),
					[](const FString& V) { return V == TEXT("funny") ? FString(TEXT("Funny")) : V == TEXT("mean") ? FString(TEXT("Mean")) : FString(TEXT("Serious")); },
					[Again](const FString& V) { otg::prefs::SetCommentary(TEXT("CommentaryMood"), V); Again(); }, 14));
				Row(TEXT("Judge me as"), Dropdown({ TEXT("handicap"), TEXT("beginner"), TEXT("average"), TEXT("good"), TEXT("pro") }, otg::prefs::CommentarySkill(),
					[](const FString& V) { return otg::prefs::CommentarySkillName(V); },
					[Again](const FString& V) { otg::prefs::SetCommentary(TEXT("CommentarySkill"), V); Again(); }, 14));
				// (a line about this round, written by whoever answers the caddie: none with "the game's own words"
				// - and none for the recorded pair)
				if (otg::prefs::CaddieBrain() != TEXT("plain") && otg::prefs::CommentaryPair().IsEmpty())
					Row(TEXT("Written by AI"), Dropdown({ TEXT("talk"), TEXT("line"), TEXT("stock") }, otg::prefs::CommentaryWriting(),
						[](const FString& V) { return otg::prefs::CommentaryWritingName(V); },
						[Again](const FString& V) { otg::prefs::SetCommentary(TEXT("CommentaryWriting"), V); Again(); }, 14));
				Row(TEXT("The crowd"), Check(TEXT("Cheers and groans under the commentary"), otg::prefs::CommentaryCrowd(), [Again](bool b) {
					otg::prefs::SetCaddieBool(TEXT("CommentaryCrowd"), b);
					Again();
				}, 14));
			}
		}
		Section(TEXT("More"));
		{
			TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
			Line->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Shot data and screen layout"), Closed([](AOTGRound& R) { R.ToggleShotSettings(); }), 15)];
			Line->AddSlot().AutoWidth()[Button(TEXT("Weather and time of day"), Closed([](AOTGRound& R) { R.ToggleWeatherPanel(); }), 15)];
			Body->AddSlot().AutoHeight().Padding(0, 3)[Line];
		}
		Note(bCaddieOn ? TEXT("Everything else - the display, sound, keys, the caddie's voice and setting up Claude or a local model - is in the main menu's Settings.")
			: TEXT("Everything else - the display, sound and keys - is in the main menu's Settings."));
	}
	else if (MenuTab == 3)
	{
		// (where the real ball is: the same as the main menu's Settings > Camera, and lined up by eye)
		Section(TEXT("Where you hit from"));
		Row(TEXT("Ball on the screen"), Dropdown(otg::prefs::BallOffsetKeys(), FString::FromInt(otg::prefs::BallOffset()),
			[](const FString& V) { return otg::prefs::BallOffsetLabel(FCString::Atoi(*V)); },
			[Again](const FString& V) { otg::prefs::SetBallOffset(FCString::Atoi(*V)); Again(); }, 14));
		Row(TEXT("Ball when putting"), Dropdown(otg::prefs::PuttOffsetKeys(), otg::prefs::PuttOffsetKey(), [](const FString& V) { return otg::prefs::PuttOffsetLabel(V); },
			[Again](const FString& V) { otg::prefs::SetPuttOffset(V); Again(); }, 14));
		Row(TEXT("Where you aim"), Dropdown(otg::prefs::AimMiddleKeys(), otg::prefs::AimMiddleKey(), [](const FString& V) { return otg::prefs::AimMiddleLabel(V); },
			[Again](const FString& V) { otg::prefs::SetAimMiddle(V == TEXT("middle")); Again(); }, 14));
		Note(TEXT("Not hitting from the middle of the screen? This moves the picture so the ball on it lines up with yours. If you putt from another spot, set Ball when putting. Set Where you aim to match where your launch monitor points."));
		Btn(TEXT("Line it up by eye"), Closed([](AOTGRound& R) { R.LineUpBall(); }), Phase == EPhase::Ready && !Replay.bOn && HoleVote.State == FOTGRoundHoleVote::EState::None);
		Section(TEXT("The flight camera"));
		// (the flight camera: the same choices as the main menu's Settings > Camera)
		Note(TEXT("How the camera follows a full shot. Changes take effect at once, even with the ball in the air."));
		for (const otg::prefs::FCameraChoice& C : otg::prefs::CameraChoices())
		{
			const FString Key = C.Key;
			TArray<FString> Ids;
			TMap<FString, FString> Shown;
			for (const TPair<FString, FString>& V : C.Values) { Ids.Add(V.Key); Shown.Add(V.Key, V.Value); }
			// (watching from where it was hit: nothing follows, so the rest don't count)
			Row(C.Label, Dropdown(Ids, otg::prefs::CameraGet(Key), [Shown](const FString& V) { return Shown.FindRef(V); },
				[Key, Again](const FString& V) { otg::prefs::CameraSet(Key, V); Again(); }, 14), Key == TEXT("Start") || otg::prefs::CameraGet(TEXT("Start")) != TEXT("stay"));
		}
		Row(TEXT("Pin in the picture"), Check(TEXT("Show it as the ball lands"), otg::prefs::CameraPin(), [Again](bool b) { otg::prefs::SetCameraPin(b); Again(); }, 14));
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		TSharedRef<SButton> See = Button(TEXT("Replay the last shot with these"), Closed([](AOTGRound& R) { R.ReplayLast(); }), 15);
		See->SetEnabled(bHasRes && Phase != EPhase::Flying);
		Line->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[See];
		Line->AddSlot().AutoWidth()[Button(TEXT("Put them all back"), [Again]() { otg::prefs::ResetCamera(); Again(); }, 15)];
		Body->AddSlot().AutoHeight().Padding(0, 12, 0, 3)[Line];
	}
	else
	{
		Body->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SOTGLaunchMonitorPanel)];
	}

	if (Modern)
	{
		ShowModernMenu(Body);
		return;
	}
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	const TCHAR* Names[] = { TEXT("This round"), TEXT("Settings"), TEXT("Launch monitor"), TEXT("Camera") };
	for (int32 t : { 0, 1, 3, 2 })
		Tabs->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(Names[t], Do([t](AOTGRound& R) { R.ShowMenu(t); }), 14, MenuTab == t)];
	auto ResumeGame = Do([](AOTGRound& R) { if (R.bPaused) R.TogglePause(); });
	Hud->ShowMenu(SNew(SBox).MinDesiredWidth(560)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[Text(TEXT("Menu"), 28, Ink, "Bold")]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Back to the game"), ResumeGame, 15, true)]
			]
			+ SVerticalBox::Slot().AutoHeight()[Tabs]
			+ SVerticalBox::Slot().AutoHeight()[Body]
		]);
}

void AOTGRound::CameraKey()
{
	if (bPaused && MenuTab == 3) { TogglePause(); return; }
	if (!bPaused) TogglePause();
	ShowMenu(3);
}

// ------------------------------------------------------------------ lining the ball up

void AOTGRound::LineUpBall()
{
	if (!Hud || Phase != EPhase::Ready || Replay.bOn || HoleVote.State != FOTGRoundHoleVote::EState::None) return;
	// (looking at the ball: that's what's lined up)
	if (Camera.bFreeView) Camera.ToggleFreeView();
	Flyover.Stop(false);
	if (!bLiningUp) Camera.AddressView(true);
	bLiningUp = true;
	const int32 Now = otg::prefs::BallOffsetFor(Putting());
	TWeakObjectPtr<AOTGRound> Self(this);
	auto By = [Self](int32 N) { return [Self, N]() { if (Self.IsValid()) Self->LineUpBy(N); }; };
	Hud->ShowVote(TEXT("Line the ball up with yours"), TEXT("Now: ") + otg::prefs::BallOffsetLabel(Now) + TEXT(". Move the picture until the ball on the screen is straight ahead of your real one.")
		+ (otg::prefs::AimMiddle() ? TEXT(" Your aim stays in the middle.") : TEXT(""))
		+ (!otg::prefs::PuttOffsetOwn() ? TEXT("") : Putting() ? TEXT(" This is for putts only.") : TEXT(" Putts have their own place.")), {
		{ TEXT("Left 5%"), By(-5) }, { TEXT("Left 1%"), By(-1) },
		{ TEXT("The middle"), By(-Now), Now == 0 },
		{ TEXT("Right 1%"), By(1) }, { TEXT("Right 5%"), By(5) },
		{ TEXT("Done"), [Self]() { if (Self.IsValid()) { Self->bLiningUp = false; if (Self->Hud) Self->Hud->HideVote(); } }, true } });
}

void AOTGRound::LineUpBy(int32 Percent)
{
	// (a putt with a place of its own: that one)
	if (Putting() && otg::prefs::PuttOffsetOwn()) otg::prefs::SetPuttOffset(FString::FromInt(otg::prefs::BallOffsetFor(true) + Percent));
	else otg::prefs::SetBallOffset(otg::prefs::BallOffset() + Percent);
	LineUpBall();
}

void AOTGRound::LineUpTick()
{
	if (!bLiningUp) return;
	const bool bVote = HoleVote.State != FOTGRoundHoleVote::EState::None;
	if (Phase == EPhase::Ready && !Replay.bOn && !Flyover.bOn && !bVote) return;
	bLiningUp = false;
	if (Hud && !bVote) Hud->HideVote();   // (a vote has the bar's place now: left to it)
}

// ------------------------------------------------------------------ the hole

bool AOTGRound::IsHoleNumberInRound(int32 Number) const
{
	if (!Data) return false;
	for (int32 i = FirstHole; i < LastHole; i++) if (Data->Holes.IsValidIndex(i) && Data->Holes[i].Number == Number) return true;
	return false;
}

void AOTGRound::SkipHole()
{
	if (bRange || !Data || Phase == EPhase::Done) return;
	// (the next hole not yet started, as NextHole goes on)
	const int32 N = FMath::Max(1, LastHole - FirstHole);
	for (int32 k = 1; k < N + 1; k++)
	{
		const int32 I = FirstHole + (HoleIndex - FirstHole + k) % N;
		if (I != HoleIndex && !HolesStarted.Contains(I)) { HoleVote.Ask(I); return; }
	}
	HudView.Toast(TEXT("Every other hole's been played: pick one from the menu to play it again"), 3.f);
}

void AOTGRound::GoToHole(int32 Number)
{
	if (bRange || !Data || Phase == EPhase::Done) return;
	for (int32 i = FirstHole; i < LastHole; i++)
		if (Data->Holes.IsValidIndex(i) && Data->Holes[i].Number == Number)
		{
			if (i == HoleIndex) { HudView.Toast(FString::Printf(TEXT("You're on hole %d"), Number), 2.f); return; }
			HoleVote.Ask(i);
			return;
		}
	HudView.Toast(FString::Printf(TEXT("Hole %d isn't in this round"), Number), 2.f);
}

void AOTGRound::GoToHoleNow(int32 Index)
{
	if (!Data || !Data->Holes.IsValidIndex(Index)) return;
	if (bPaused) TogglePause();
	if (Hud) Hud->HideVote();
	UE_LOG(LogOTGRoundMenu, Display, TEXT("To hole %d (from hole %d, %s)"), Data->Holes[Index].Number, Hole().Number, Phase == EPhase::Holed ? TEXT("finished") : TEXT("left unfinished"));
	Online.ClearWaiting();
	// (a shot in the air: done with, not scored)
	Replay.Stop();
	StartHole(Index);
}

// What finishing the hole now would score: the strokes taken, about what it would take to hole out from
// where the ball lies (a club golfer's average: from the green one to three putts, a chip and two putts
// close by, more the further off - one more from sand or deep grass), and a penalty stroke; no more
// than the hole's most
int32 AOTGRound::FinishScore(int32* ToHoleOut) const
{
	const double D = DistToPin();
	const double Yd = D * M_TO_YD;
	int32 More = 0;
	if (OnGreen() || bMini) More = D <= 0.9 ? 1 : D <= 12.0 ? 2 : 3;
	else
	{
		More = Yd <= 15 ? 2 : Yd <= 160 ? 3 : Yd <= 250 ? 4 : 4 + FMath::CeilToInt((Yd - 250) / 220.0);
		if (Lie == otg::Surface::Sand || Lie == otg::Surface::DeepRough || Lie == otg::Surface::Native) More++;
	}
	if (ToHoleOut) *ToHoleOut = More;
	return FMath::Min(Strokes + More + 1, MaxStrokes());
}

void AOTGRound::FinishHole()
{
	if (bRange || !Data) return;
	if (Phase != EPhase::Ready || Replay.bOn) { HudView.Toast(TEXT("Once the ball has stopped"), 2.f); return; }
	if (Online.bOn && !Online.bTogether && !Online.IsLocalSide(Turns.SideIdx)) { HudView.Toast(TEXT("Only on your own turn"), 2.f); return; }
	if (Turns.Game->Sides[Turns.SideIdx].bHoled) return;
	if (bPaused) TogglePause();
	Flyover.Stop(false);
	int32 More = 0;
	const int32 Total = FinishScore(&More);
	const FString Note = FString::Printf(TEXT("Finished: %d taken, about %d to hole out, +1 penalty"), Strokes, More);
	UE_LOG(LogOTGRoundMenu, Display, TEXT("Hole %d finished from the menu: %d (%d taken, %d to hole out, 1 penalty)"), Hole().Number, Total, Strokes, More);
	Strokes = Total;
	Ball = Pin();
	PlaceBall(otg::V3{ Ball.x, Ball.y - 0.06, Ball.z });
	bFinishingHole = true;
	HoleOut(false, Note);
	bFinishingHole = false;
}

// ------------------------------------------------------------------ whose turn

void AOTGRound::PickTurn(int32 Side)
{
	FOTGGame& G = *Turns.Game;
	if (G.Single() || Online.bTogether || !G.Sides.IsValidIndex(Side) || Side == Turns.SideIdx) return;
	if (G.Sides[Side].bHoled) { HudView.Toast(FString::Printf(TEXT("%s has finished this hole"), *G.SideLabel(Side)), 2.f); return; }
	if (G.F.Shared == TEXT("scramble")) { HudView.Toast(TEXT("Not in a scramble: everyone plays from the same spot in turn"), 2.5f); return; }
	if (Phase != EPhase::Ready || Replay.bOn) { HudView.Toast(TEXT("Once the ball has stopped"), 2.f); return; }
	if (Online.bOn) { Online.AskTurn(Side); return; }
	SwitchTurn(Side);
}

void AOTGRound::SwitchTurn(int32 Side)
{
	FOTGGame& G = *Turns.Game;
	if (!G.Sides.IsValidIndex(Side)) return;
	UE_LOG(LogOTGRoundMenu, Display, TEXT("Turn handed from %s to %s"), *G.SideLabel(Turns.SideIdx), *G.SideLabel(Side));
	Flyover.Stop(false);
	Camera.OverviewLeft = 0;
	Turns.SaveSide();
	Turns.BeginTurn(Side, false);
}

// ------------------------------------------------------------------ the flyover, from the menu

void AOTGRound::WatchHighlights()
{
	TArray<FOTGShotRecord> L;
	for (int32 i : otg::history::Highlights(History.Rec, 5)) { FOTGShotRecord X; if (History.Rec.ToShotRecord(i, X)) L.Add(MoveTemp(X)); }
	if (!L.Num()) { HudView.Toast(TEXT("No highlights yet: play a few holes first"), 2.f); return; }
	Replay.PlayQueue(MoveTemp(L), 0, TEXT("This round's highlights"));
}

void AOTGRound::WatchFlyover()
{
	if (bRange || bMini || Phase != EPhase::Ready) return;
	if (Camera.bFreeView) Camera.ToggleFreeView();
	if (!Flyover.Start()) HudView.Toast(TEXT("This hole has no flyover"), 2.f);
}

void AOTGRound::FlyoverKey()
{
	if (Flyover.bOn) { Flyover.Stop(true); return; }   // (flying: skipped, to the ball)
	WatchFlyover();
}

void AOTGRound::EditFlyover()
{
	if (Online.bOn) { HudView.Toast(TEXT("The course designer is off in an online game"), 2.5f); return; }
	if (!Hud) return;
	if (Hud->IsDesignerShown()) Hud->Designer()->ShowTab(8);
	else ToggleGrassDesigner(8);
}

void AOTGRound::HoleIntro()
{
	Camera.OverviewLeft = 0;
	if (bRange || bMini) { Camera.OverviewView(); return; }
	const FString How = otg::prefs::HoleIntro();
	if (How == TEXT("none")) { Camera.AddressView(true); return; }
	if ((How == TEXT("flyover") || otg::prefs::CameraGet(TEXT("Coverage")) == TEXT("full")) && Flyover.Start()) return;
	Camera.OverviewView();
}

// ------------------------------------------------------------------ going to another hole: everyone asked

FString FOTGRoundHoleVote::PlayerName(int32 Id) const
{
	if (UOTGNetSubsystem* N = UOTGNetSubsystem::Get(Round))
		for (const FOTGNetPlayer& P : N->Players()) if (P.Id == Id) return P.Name;
	return TEXT("Someone");
}

FString FOTGRoundHoleVote::Waiting() const
{
	TArray<FString> L;
	for (int32 Id : Wanted) if (!Said.Contains(Id)) L.Add(PlayerName(Id));
	return L.Num() ? FString::Join(L, TEXT(", ")) : FString(TEXT("everyone"));
}

void FOTGRoundHoleVote::Send(const TCHAR* Kind, TFunction<void(FJsonObject&)> Fill)
{
	UOTGNetSubsystem* N = UOTGNetSubsystem::Get(Round);
	if (!N || !N->InSession()) return;
	TSharedRef<FJsonObject> M = MakeShared<FJsonObject>();
	M->SetStringField(TEXT("k"), Kind);
	M->SetNumberField(TEXT("vid"), VoteId);
	M->SetNumberField(TEXT("hole"), Round->HoleIndex);
	M->SetNumberField(TEXT("to"), To);
	if (Fill) Fill(*M);
	N->SendGame(M);
}

void FOTGRoundHoleVote::Ask(int32 ToHole)
{
	AOTGRound* R = Round;
	UOTGNetSubsystem* N = UOTGNetSubsystem::Get(R);
	if (!R->Online.bOn || !N || !N->InSession()) { R->GoToHoleNow(ToHole); return; }
	if (State != EState::None) { R->HudView.Toast(TEXT("Already asking everyone about a hole"), 2.f); return; }
	Wanted.Reset();
	Said.Reset();
	for (const FOTGNetPlayer& P : N->Players()) if (P.bConnected && P.Id != N->LocalId()) Wanted.Add(P.Id);
	if (!Wanted.Num()) { R->GoToHoleNow(ToHole); return; }
	VoteId = FMath::RandRange(1, 1 << 30);
	To = ToHole;
	AskerId = N->LocalId();
	Left = 30;
	State = EState::Asking;
	Send(TEXT("hv_ask"));
	UE_LOG(LogOTGRoundMenu, Display, TEXT("Asked %d player(s) to go to hole %d"), Wanted.Num(), R->Data->Holes[To].Number);
	Show();
}

void FOTGRoundHoleVote::Show()
{
	AOTGRound* R = Round;
	if (!R->Hud || !R->Data || !R->Data->Holes.IsValidIndex(To)) return;
	const int32 Num = R->Data->Holes[To].Number;
	TWeakObjectPtr<AOTGRound> Self(R);
	if (State == EState::Asking)
		R->Hud->ShowVote(FString::Printf(TEXT("Going to hole %d?"), Num), TEXT("Waiting for ") + Waiting() + TEXT(" to say yes"),
			{ { TEXT("Stop asking"), [Self]() { if (Self.IsValid()) Self->HoleVote.Cancel(TEXT("You stopped asking")); } } });
	else if (State == EState::Asked)
		R->Hud->ShowVote(FString::Printf(TEXT("%s wants to go to hole %d"), *PlayerName(AskerId), Num),
			R->HoleIndex == To ? FString(TEXT("Everyone has to agree")) : FString::Printf(TEXT("Hole %d isn't scored for anyone still playing it. Everyone has to agree."), R->Hole().Number),
			{ { TEXT("Yes, go"), [Self]() { if (Self.IsValid()) Self->HoleVote.Answer(true); }, true },
			  { TEXT("No, stay"), [Self]() { if (Self.IsValid()) Self->HoleVote.Answer(false); } } });
	else if (State == EState::Answered)
		R->Hud->ShowVote(FString::Printf(TEXT("Going to hole %d"), Num), TEXT("Once everyone has said yes"), {});
	else R->Hud->HideVote();
}

void FOTGRoundHoleVote::Answer(bool bYes)
{
	if (State != EState::Asked) return;
	Send(TEXT("hv_ans"), [bYes](FJsonObject& M) { M.SetBoolField(TEXT("yes"), bYes); });
	UE_LOG(LogOTGRoundMenu, Display, TEXT("Going to another hole: answered %s"), bYes ? TEXT("yes") : TEXT("no"));
	State = bYes ? EState::Answered : EState::None;
	Show();
}

void FOTGRoundHoleVote::Cancel(const FString& Why)
{
	if (State == EState::Asking) Send(TEXT("hv_end"), [Why](FJsonObject& M) { M.SetStringField(TEXT("why"), Why); });
	State = EState::None;
	Show();
	if (!Why.IsEmpty()) Round->HudView.Toast(Why, 3.f);
}

void FOTGRoundHoleVote::OnNet(const TSharedPtr<FJsonObject>& M)
{
	FString K;
	M->TryGetStringField(TEXT("k"), K);
	double V = 0;
	M->TryGetNumberField(TEXT("p"), V);
	const int32 From = int32(V);
	V = 0;
	M->TryGetNumberField(TEXT("vid"), V);
	const int32 Id = int32(V);
	V = -1;
	M->TryGetNumberField(TEXT("to"), V);
	const int32 Hole = int32(V);
	if (K == TEXT("hv_ask"))
	{
		// (asking about one of our own, or answering another's already: no to this one)
		if (State != EState::None || !Round->Data || !Round->Data->Holes.IsValidIndex(Hole) || Round->Phase == AOTGRound::EPhase::Done)
		{
			const int32 KeepId = VoteId, KeepTo = To;
			VoteId = Id; To = Hole;
			Send(TEXT("hv_ans"), [](FJsonObject& X) { X.SetBoolField(TEXT("yes"), false); });
			VoteId = KeepId; To = KeepTo;
			return;
		}
		VoteId = Id;
		To = Hole;
		AskerId = From;
		Left = 45;
		State = EState::Asked;
		UE_LOG(LogOTGRoundMenu, Display, TEXT("%s asks to go to hole %d"), *PlayerName(From), Round->Data->Holes[To].Number);
		Show();
		// (testing, -netholeanswer=yes|no: answered by itself 2 s on)
		FString Auto;
		if (FParse::Value(FCommandLine::Get(), TEXT("netholeanswer="), Auto))
		{
			AOTGRound* R = Round;
			FTimerHandle H;
			R->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(R, [R, Auto, Id]() {
				if (R->HoleVote.State == EState::Asked && R->HoleVote.VoteId == Id) R->HoleVote.Answer(Auto == TEXT("yes"));
			}), 2.f, false);
		}
		return;
	}
	if (Id != VoteId) return;
	if (K == TEXT("hv_ans") && State == EState::Asking)
	{
		bool bYes = false;
		M->TryGetBoolField(TEXT("yes"), bYes);
		if (!bYes) { Cancel(PlayerName(From) + TEXT(" said no: staying on this hole")); return; }
		Said.Add(From);
		Show();
	}
	else if (K == TEXT("hv_go") && (State == EState::Answered || State == EState::Asked) && From == AskerId)
	{
		State = EState::None;
		Show();
		Round->GoToHoleNow(Hole);
	}
	else if (K == TEXT("hv_end") && From == AskerId && State != EState::None)
	{
		FString Why;
		M->TryGetStringField(TEXT("why"), Why);
		State = EState::None;
		Show();
		Round->HudView.Toast(PlayerName(From) + TEXT(" stopped asking to change hole"), 3.f);
	}
}

void FOTGRoundHoleVote::Tick(float Dt)
{
	if (State == EState::None) return;
	UOTGNetSubsystem* N = UOTGNetSubsystem::Get(Round);
	if (!N || !N->InSession()) { State = EState::None; Show(); return; }
	Left -= Dt;
	if (State == EState::Asking)
	{
		// (anyone who's left the game isn't waited for)
		for (auto It = Wanted.CreateIterator(); It; ++It) if (!N->IsConnected(*It)) It.RemoveCurrent();
		bool bAll = true;
		for (int32 Id : Wanted) bAll &= Said.Contains(Id);
		if (bAll)
		{
			Send(TEXT("hv_go"));
			State = EState::None;
			Show();
			UE_LOG(LogOTGRoundMenu, Display, TEXT("Everyone said yes: to hole %d"), Round->Data->Holes[To].Number);
			Round->GoToHoleNow(To);
			return;
		}
		if (Left <= 0) Cancel(TEXT("Not everyone answered: staying on this hole"));
		return;
	}
	// (asked: the one asking has gone, or it's taken too long)
	if (!N->IsConnected(AskerId) || Left <= -30) { State = EState::None; Show(); }
}
