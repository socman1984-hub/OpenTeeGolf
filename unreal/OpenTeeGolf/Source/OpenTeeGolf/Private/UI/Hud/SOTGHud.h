// The round's HUD, in Slate (no assets): the hole and the lie at the top left, the wind and weather
// at the top middle, who's winning (players together) and the minimap at the top right - each where
// the player puts it (HudParts: Settings, or the shot data settings in the round) - the shot data's
// tiles, the launch monitor's status at the bottom right, banners and toasts in the middle, the keys,
// the scorecard, the replay's bar, and the pause menu (with the launch monitor's settings).

#pragma once

#include "CoreMinimal.h"
#include "Round/OTGPlayers.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"

class STextBlock;
class SOTGMinimap;
class SOTGWind;
class SOTGShotPanel;
class SOTGWeatherPanel;
class SOTGCourseDesigner;
class SBox;
class SBorder;
class SVerticalBox;
class FOTGSecondPanels;
struct FOTGSecondContext;

struct FOTGScoreRow
{
	int32 Number = 0, Par = 0, Yards = 0;   // (Yards 0: not shown - the putt-putt)
};

struct FOTGCard
{
	FString Course, Format, Summary;
	TArray<TPair<FString, TFunction<void()>>> Actions;
	bool bFinal = false;
	TArray<FOTGScoreRow> Holes;
	struct FSide { FString Name; FLinearColor Colour; TArray<int32> Scores, Mulligans; };
	TArray<FSide> Sides;
	TArray<FOTGStanding> Standings;
	FString Tee;                          // (the tees played: the yardage row's name)
	TFunction<float()> SecondsLeft;       // (after holing out: the countdown to the next hole; unset: none)
};

class SOTGHud : public SCompoundWidget
{

public:
	SLATE_BEGIN_ARGS(SOTGHud) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SOTGHud();
	virtual void Tick(const FGeometry& Geometry, const double Time, const float Dt) override;

	void SetInfo(const FString& Line1, const FString& Line2, const FString& ClubLine);
	void SetCourseName(const FString& Name);
	// What the ball lies on, its colour's dot beside it (empty: hidden)
	// (Effect: what the lie does to the shot about to be hit, a line under it - empty: none)
	void SetLie(const FString& Lie, const FLinearColor& Colour, const FString& Effect = FString());
	// The caddie's club for the shot and why, under the club picked (Line1 empty: hidden)
	void SetCaddie(const FString& Line1, const FString& Line2);
	// (the caddie spoken to: what it heard, what it said - or a word on what it's doing; all empty: gone)
	void SetCaddieTalk(const FString& Heard, const FString& Said);
	// (its last answer, gone from the screen, kept behind a line that's clicked to show it again: dropped
	// with the next shot)
	void ClearCaddieRecall();
	// The pin's yardage and how far above or below it is, over the flag: Screen in the HUD's own units
	// (bShow false: hidden - the flag off screen or behind the camera)
	void SetPinTag(bool bShow, const FVector2D& Screen, const FString& Yards, const FString& Elevation, const FLinearColor& ElevColour);
	// The range's games: the yardage over each target (Screen: its top, the HUD's units) - the one aimed at
	// gold, with a second line; tags that would cover each other are moved up, a line down to their target
	struct FTargetTag { FVector2D Screen = FVector2D::ZeroVector; FString Yards, Note; bool bAimed = false; };
	void SetTargetTags(const TArray<FTargetTag>& Tags);   // (the nearest first; none: hidden)
	// where the ball is when the grass hides it: a tag over it, a line down to it (Screen: the ball)
	void SetBallTag(bool bShow, const FVector2D& Screen);
	// or a ring round it (Screen: its middle, RadiusPx: its size on the screen, the HUD's units)
	void SetBallRing(bool bShow, const FVector2D& Screen, double RadiusPx);
	void SetShotData(const FString& Line1, const FString& Line2);

	// The shot data, as tiles (a launch monitor's numbers: ball speed, club speed, launch, spin...):
	// which show and where on the screen are the player's (D: ShowShotSettings), kept in the
	// game's settings. Values: by id (ShotItems), "" for one not measured; empty: hidden
	struct FShotItem { const TCHAR* Id; const TCHAR* Label; bool bDefault; };
	static const TArray<FShotItem>& ShotItems();
	static const TArray<FString>& ShotPlaces();   // bottom top left right bottomleft bottomright
	void SetShotValues(const TMap<FString, FString>& Values);
	static FString ShotPlace();                     // (the tiles' place as saved: one of ShotPlaces, or "off")
	static void SetShotPlace(const FString& Place);
	static FString ShotPlaceLabel(const FString& Place);

	// The HUD's parts the player places (otg::prefs::HudPlace): each in a corner, the top or bottom
	// middle, or hidden. Parts in one place stack in this order
	struct FHudPart { const TCHAR* Id; const TCHAR* Label; const TCHAR* Default; bool bOnOff; };
	static const TArray<FHudPart>& HudParts();
	static const TArray<FString>& HudPlaces();      // tl tc tr bl bc br off
	static FString HudPlaceLabel(const FString& Place);
	void LayoutHud();                               // (the parts put again where the settings have them)

	// Which screen each part shows on (otg::prefs::HudScreen): the course's, the second screen
	// (SOTGSecondScreen), both or neither. The second screen has its own copies of the parts
	struct FScreenPart { const TCHAR* Id; const TCHAR* Label; const TCHAR* Short; };   // (Short: its name on the second screen)
	static const TArray<FScreenPart>& ScreenParts();   // shots map hole wind standings lm
	static const TArray<FString>& Screens();            // main second both off
	static FString ScreenLabel(const FString& Screen);
	void ReloadLayout();                            // (the settings read again - changed elsewhere - and laid out)

	// A replay playing: a REPLAY tag at the top (Info under it); and once it's over, its bar - buttons
	// along the bottom (empty: hidden)
	void SetReplayTag(bool bShow, const FString& Info);
	struct FReplayButton { FString Label; TFunction<void()> OnClick; bool bOn = false; bool bTick = false; };   // (bTick: a tick box, ticked when bOn)
	void ShowReplayBar(const FString& Title, const FString& Small, const TArray<FReplayButton>& Buttons);
	void HideReplayBar();
	bool IsReplayBarShown() const;
	// The replays list (H in a round): rows of shots, each with its buttons; a row with no buttons and
	// bHeading a section's heading
	struct FReplayRow { FString Title, Small; TArray<FReplayButton> Buttons; bool bHeading = false; };
	// (Filters: a row of dropdowns above the list - what it shows)
	void ShowReplayList(const FString& Title, const FString& Small, const TArray<FReplayRow>& Rows, TFunction<void()> OnClose, TSharedPtr<SWidget> Filters = nullptr);
	void HideReplayList();
	bool IsReplayListShown() const;
	void SetKeysLine(const FString& Line);   // (watching a saved shot)
	FText KeysNow, PadNow;                   // (the bottom line for the keyboard, and for a gamepad: otg::keys::PadInUse picks)
	struct FChoice { FString Label; TFunction<void()> OnPick; bool bOn = false; };
	void ShowShotSettings(bool bShow);
	bool IsShotSettingsShown() const;
	void SetStatus(const FString& Text, bool bReady);
	void SetStandings(const FString& Title, const TArray<FOTGStanding>& Rows, const FString& Summary);
	// Players together: everyone in order of play, top left under the hole, whoever is hitting ringed.
	// OnPick set: each name a button - a click makes it that player's turn (taking turns)
	struct FPlayerRow { FString Name, Note; FLinearColor Colour; bool bUp = false; };
	void SetPlayers(const TArray<FPlayerRow>& Rows, TFunction<void(int32)> OnPick = nullptr, const FString& UpNext = FString());   // (UpNext: "Sam, 142 yd", or empty)
	void Banner(const FString& Title, const FString& Small, float Seconds);
	void Toast(const FString& Text, float Seconds);
	// The swing meter (AOTGRound::SwingKey): the marker along the bar (-0.15 past the strike line .. 1.1
	// an overswing), the power set (below 0: not yet), the power the shot needs (below 0: none), and
	// which press is next (1 the power, 2 the strike)
	void SetSwingMeter(bool bShow, float Marker, float Power, float Target, int32 Stage, const FString& Hint);
	void ShowScorecard(const FOTGCard& Card);
	void HideScorecard();
	// The round's menu (Esc, or the Menu button at the top right): its content made by the round
	// (OTGRoundMenu.cpp), over a dimmed screen; shown again with new content when it changes
	void ShowMenu(const TSharedRef<SWidget>& Content);
	bool IsMenuShown() const;
	TFunction<void()> OnMenuButton;   // (the Menu button, top right)
	// A question for everyone online (go to another hole?): its words and buttons, at the top in the
	// middle; empty Buttons: just the words (waiting for the others)
	void ShowVote(const FString& Title, const FString& Small, const TArray<FChoice>& Buttons);
	void HideVote();
	// A choice to make before play goes on (out of bounds, the water: replay or drop) - each option a
	// button, the one taken now lit; Hide when it's made (FChoice: further up)
	void ShowChoice(const FString& Title, const FString& Small, const TArray<FChoice>& Options);
	void HideChoice();
	void HidePause();
	TSharedPtr<SOTGMinimap> Minimap() const { return Map; }
	TSharedPtr<SOTGWind> Wind() const { return WindBox; }
	// (the course screen's and the second screen's: set both alike)
	TArray<TSharedPtr<SOTGMinimap>> Minimaps() const { return { Map, Map2 }; }
	TArray<TSharedPtr<SOTGWind>> Winds() const { return { WindBox, Wind2 }; }
	// What the second screen's own parts are made from (SOTGSecondPanels): the round as kept, the hole,
	// who's up and their club - given whenever it changes
	void SetSecondContext(const FOTGSecondContext& C);
	void TestSecondPose(double TracerT, double SwingT);   // (testing: the tracer and the swing replay held still)
	// The launch monitor, for the second screen's part: its name, how it is, its battery (-1: not known)
	void SetLaunchMonitor(const FString& Device, const FString& Text, bool bConnected, bool bReady, int32 Battery);
	TSharedPtr<SOTGShotPanel> ShotPanel() const { return Shots; }
	void ShowShotPanel(bool bShow);
	bool IsShotPanelShown() const;
	TSharedPtr<SOTGWeatherPanel> WeatherPanel() const { return WxPanel; }
	void ShowWeatherPanel(bool bShow);
	bool IsWeatherPanelShown() const;
	TSharedPtr<SOTGCourseDesigner> Designer() const { return DesignPanel; }
	void ShowDesigner(bool bShow);
	bool IsDesignerShown() const;
	void ShowPerf(bool bShow);
	bool IsPerfShown() const;
	// The driving range: its panel where the minimap is, and its own keys along the bottom
	void SetPractice(const TSharedRef<SWidget>& Content, const FString& KeysText);
	// Practice on a course: its bar of buttons at the top in the middle (null: none)
	void SetPracticeBar(TSharedPtr<SWidget> Content);

private:
	TSharedPtr<STextBlock> Info1, Info2, ClubText, Shot1, Shot2, Status, BannerTitle, BannerSmall, ToastText, Keys;
	TSharedPtr<SBorder> BannerBox, ToastBox, ShotBox, StandBox;
	TSharedPtr<SVerticalBox> StandList, PlayerList;
	TSharedPtr<SBox> CardSlot, PauseSlot, MapBox, ChoiceSlot, VoteSlot;
	TSharedPtr<SOverlay> PlayLayer;
	TSharedPtr<SWidget> MenuButton;
	TSharedPtr<SBox> PracticeBarBox;
	float BannerLeft = 0, ToastLeft = 0;
	TSharedPtr<SBorder> SwingBox;
	TSharedPtr<class SOTGSwingMeter> SwingMeter;
	TSharedPtr<STextBlock> SwingHint;
	TSharedPtr<SOTGMinimap> Map;
	TSharedPtr<SOTGWind> WindBox;
	TSharedPtr<SOTGShotPanel> Shots;
	TSharedPtr<SOTGWeatherPanel> WxPanel;
	TSharedPtr<SOTGCourseDesigner> DesignPanel;
	TSharedPtr<SBorder> PerfBox;
	TSharedPtr<STextBlock> PerfText;
	double PerfShown = 0;
	FString StandKey, PlayersKey;
	// the course's name, the lie, the pin's tag
	TSharedPtr<STextBlock> CourseText, LieText, LieFx, PinYards, PinElev;
	TSharedPtr<SBorder> LieDot;
	struct FTargetTagUi { TSharedPtr<SVerticalBox> Box; TSharedPtr<SBorder> Back; TSharedPtr<STextBlock> Yards, Note; TSharedPtr<SBox> Stem; };
	TArray<FTargetTagUi> TargetTags;
	TSharedPtr<SOverlay> TargetTagLayer;
	TSharedPtr<SBox> LieRow, PinTag, BallTag, BallRing;
	TSharedPtr<SVerticalBox> CaddieBox;
	TSharedPtr<STextBlock> Caddie1, Caddie2;
	TSharedPtr<SVerticalBox> TalkBox;
	TSharedPtr<STextBlock> Talk1, Talk2;
	FString RecallHeard, RecallSaid;    // (the caddie's last answer, to show again once it's gone)
	bool bTalkLive = false, bRecallOpen = false;
	void ShowTalk(const FString& Heard, const FString& Said);
	// the shot data's tiles and their settings
	TSharedPtr<SBox> TileSlot, ShotSettingsSlot, SideSlot;
	// (the places: a stack each - tl tc tr bl bc br - with the tiles' own slot at its end; and the parts)
	TSharedPtr<SVerticalBox> Stacks[6];
	TSharedPtr<SBox> StackTiles[6];
	TSharedPtr<SWidget> HoleBox;
	TSharedPtr<SBorder> ReplayTag;
	TSharedPtr<STextBlock> ReplayInfo;
	TSharedPtr<SBox> ReplaySlot;
	TSharedPtr<SBox> ListSlot;
	TSharedRef<SWidget> PartWidget(const FString& Id) const;
	TSharedRef<SWidget> LayoutSettings();
	SOverlay::FOverlaySlot* TilePlace = nullptr;
	TMap<FString, FString> ShotValues;
	TSet<FString> ShotShown;
	TArray<FString> ShotOrder;   // (every item's id, in the order the player put them: ShotItems' own at first)
	TArray<const FShotItem*> OrderedShotItems() const;
	void MoveShotItem(const FString& Id, int32 By);
	FString ShotWhere = TEXT("bottom");
	bool bSample = false;   // (the settings' sample numbers, until a shot)
	void LoadShotSettings();
	void SaveShotSettings() const;
	void BuildTiles();
	void BuildShotSettings();

	// the second screen's copies of the parts, and what it shows
	TSharedPtr<SOTGMinimap> Map2;
	TSharedPtr<SOTGWind> Wind2;
	TSharedPtr<SBorder> StandBox2;
	TSharedPtr<SVerticalBox> StandList2, PlayerList2;
	TSharedPtr<SBox> Tiles2, StatusBox;
	TSharedPtr<SWidget> Hole2, Lm2, Caddie2Box;   // (Caddie2Box: the caddie's own part on the second screen)
	FString LmDevice, LmText;
	bool bLmConnected = false, bLmReady = false, bPractice = false, bGaveSecond = false;
	bool bCaddieMain = true;   // (the caddie's words in the hole's box on the course screen: its part's screen, LayoutHud)
	int32 LmBattery = -1;
	TSharedPtr<FOTGSecondPanels> Panels2;          // (the second screen's own parts)
	TSharedRef<SWidget> SecondPart(const FString& Id) const;
	void BuildSecondTiles();
	void SyncSecond();                              // (the second screen's parts as the settings have them)
};
