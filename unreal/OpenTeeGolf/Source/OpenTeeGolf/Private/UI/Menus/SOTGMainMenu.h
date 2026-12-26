// The game's menus, in Slate:
//
//  - SOTGMainMenu (the start level): Play (the courses - searched by name or place, sorted by name,
//    recently played or newest - and for the one picked the tees, pins, where to start, 18 or 9
//    holes, the weather, who's playing and the game), Practice (driving range, putt-putt), Course builder (find a real course on the map and build it:
//    SOTGCourseBuilder), Players (the profiles: name, colour, handicap, hand, tees), Launch monitor
//    (SOTGLaunchMonitorPanel.h), Online (host a game or join one, and its lobby: UOTGNetSubsystem),
//    Saved shots (shots saved in rounds, watched again), Settings and What's new (each version's
//    changes); and a button to join the Discord
//
// The pages are in files of their own: SOTGMainMenu.cpp (the frame, the tabs, the update bar),
// SOTGMainMenuPlay.cpp (the courses and the round's setup), SOTGMainMenuPractice.cpp (Practice and
// Players), SOTGMainMenuInfo.cpp (Settings and What's new), SOTGMainMenuOnline.cpp (Online, and the
// window that asks what to do with a different version of the host's course), SOTGMainMenuGuide.cpp
// (How to: making a course and changing it, step by step), SOTGMainMenuShots.cpp (Saved shots), SOTGMainMenuAddOns.cpp (Add-ons), SOTGMainMenuAddOnTour.cpp (the walkthrough of them), SOTGMainMenuClubs.cpp (Clubs, beside Players); their shared look:
// SOTGMenuStyle.h.

#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "Round/OTGPlayers.h"
#include "Round/OTGRange.h"
#include "LaunchMonitor/OTGLaunchMonitorTypes.h"
#include "Course/OTGCourseSubsystem.h"
#include "Round/OTGHistory.h"
#include "Widgets/SCompoundWidget.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"

class SBox;
class STextBlock;
class UOTGLaunchMonitorSubsystem;
class UOTGCourseSubsystem;

class SOTGMainMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGMainMenu) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void Start();      // the round as set up
	virtual bool SupportsKeyboardFocus() const override { return true; }
	void ShowPage(const FString& Name);   // play, practice, shots, build, howto, players, lm, settings, news
	virtual void Tick(const FGeometry& Geometry, const double Time, const float Dt) override;

	// The Practice tab's entries (Driving range, Putt-putt): each shows "Coming soon" until it's given
	// a way to start it here
	struct FPracticeMode { FString Name, About; TFunction<void()> Open; };
	void SetPracticeMode(const FString& Name, TFunction<void()> Open);

private:
	enum class EPage : uint8 { Play, Practice, Build, Edit, Studio, Players, LaunchMonitor, Settings, Keys, WhatsNew, Online, Guide, Shots, History, Caddie, Commentary, AddOns, Mods, Clubs };
	// Add-ons (SOTGMainMenuAddOns.cpp): the optional parts of the game, each on or off (OTGAddOns.h).
	// PageAddOn: the one a page belongs to (null: always there); a link to a page that's off lands on
	// Add-ons, saying which it needs
	TSharedRef<SWidget> AddOnsPage();
	TSharedRef<SWidget> ModsPage();
	const TCHAR* PageAddOn(EPage P) const;
	bool PageOn(EPage P) const;
	void AskForAddOn(const FString& Id);
	FString AddOnWanted;
	// The add-ons' walkthrough (SOTGMainMenuAddOnTour.cpp): a window over the menu, one add-on at a time -
	// all of them for a new player, the ones added since for anyone else, all again from the Add-ons page
	enum class ETour : uint8 { None, Welcome, Added, Again };
	TSharedRef<SWidget> TourWindow();
	void TourOnStart();
	void StartTour(ETour Kind);
	void RebuildTour();
	void TourAnswer(bool bOn);
	void EndTour();
	ETour Tour = ETour::None;
	TArray<FString> TourIds;     // (the add-ons it goes through)
	int32 TourAt = 0;            // (which it's on: -1 the welcome, past the last what was picked)
	TSet<FString> TourSeen;      // (answered this time)
	TSharedPtr<SBox> TourBox;
	// History (SOTGMainMenuHistory.cpp): every round played (OTGHistory.h) - the list, filtered by
	// player and course, with the space they take, deleted one or many at a time; a round's scorecard,
	// numbers and shots; a player's trends over their rounds
	TSharedRef<SWidget> HistoryPage();
	bool bHistoryOverview = false;
	TSharedRef<SWidget> HistoryOverview(const TArray<otg::history::FSaved>& All);
	TSharedRef<SWidget> HistoryRound(TSharedPtr<const struct FOTGHistoryRound> R, const FString& Path, int64 Bytes);
	TSharedRef<SWidget> HistoryTrends(const TArray<otg::history::FSaved>& Shown);
	TSharedRef<SWidget> HistoryGames(const FString& PlayerName);   // (the range's games: OTGGameHistory.h)
	void HistoryTest();          // (-historytest: made-up rounds, each view photographed)
	// (the rounds shown exported: SOTGMainMenuHistoryExport.cpp - shots or scorecards as CSV, or everything as JSON)
	static const TArray<FString>& HistoryExportKinds();
	static FString HistoryExportLabel(const FString& K);
	bool ExportHistory(const TArray<otg::history::FSaved>& Rounds, const FString& Kind, FString& Note);
	FString HistoryExportKind = TEXT("shots");
	FString HistoryExportNote;
	FString HistoryPath, HistoryPlayerKey, HistoryCourse;   // (the round picked; the filters: "" all)
	int32 HistoryView = 0;       // (0 a round, 1 trends and stats, 2 the range's games)
	int32 HistoryRoundPlayer = 0, HistoryHole = 0, HistoryShot = -1;
	int32 HistoryConfirm = 0;    // (asking: 1 delete this round, 2 delete the ticked, 3 clear the range games)
	bool bHistoryFullSwings = true;   // (Trends' launch monitor averages: full swings only)
	TSet<FString> HistoryTicked;
	TSharedPtr<class SScrollBox> HistoryScroll, HistoryListScroll;   // (the round shown, and the list of them)
	TSharedPtr<class SScrollBox> ShotsScroll, KeysScroll;            // (the saved shots' list, the key bindings: the same)
	TSharedPtr<class SScrollBox> CaddieScroll;     // (its choices rebuild the page: it stays where it was scrolled to)
	TSharedPtr<class SScrollBox> CommentaryScroll; // (the same)
	TSharedPtr<class SScrollBox> PracticeScroll;   // (a dropdown's choice rebuilds the page: it stays where it was scrolled to)
	void Rebuild();
	enum class EPlayView : uint8 { Home, Library, Setup };
	EPlayView PlayView = EPlayView::Home;
	bool bModern = true, bCourseMap = false, bFavoritesOnly = false;
	TArray<FString> Favorites;
	TSharedPtr<SBox> ModernBar, ModernScene;
	TWeakObjectPtr<UOTGCourseData> MappedCourse;
	TStrongObjectPtr<UTexture2D> MapTexture, CoverTexture;
	FSlateBrush MapBrush, CoverBrush;
	FString CoverPath, CoverCredit;
	void SetModern(bool bOn);
	void OpenPlay(EPlayView View);
	TSharedRef<SWidget> Navigation();
	const FSlateBrush* MenuArt(const FString& File);
	TSharedRef<SWidget> Scene(const FSlateBrush* Picture, bool bMap);
	const FSlateBrush* CoursePicture(const FOTGCourseInfo& Info, UOTGCourseData* Course);
	TSharedRef<SWidget> ModernPlay(const FOTGCourseInfo& Info, UOTGCourseData* Course, int32 Par, double LengthM,
		const TSharedRef<SWidget>& Browser, const TSharedRef<SWidget>& Action);
	TSharedRef<SWidget> PracticeHome();
	int32 CoursesPage = 0;
	FString StripSelection; // Follow a new library selection, but keep the page while browsing.
	int32 PracticeGamesPage = 0; // Keep our place when returning from a game's setup.
	FString PracticeFocus;
	bool bPracticeAll = false;
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	// What's new: each version's changes (WHATS_NEW.md, next to OpenTeeGolf.exe: unreal/release in the repo)
	TSharedRef<SWidget> WhatsNewPage();
	TSharedRef<SWidget> PlayPage();
	// How to (SOTGMainMenuGuide.cpp): lessons on making a course and changing it, a step at a time,
	// with a sketch of the screen each step is on and buttons that open the real screens
	TSharedRef<SWidget> GuidePage();
	void GuideDo(int32 What);   // (a step's button)
	void GuideTest();           // (-howtotest)
	int32 GuideLesson = 0, GuideStep = 0;
	FString GuideCourse;        // (the course a step's button opens in the editor or plays)
	float GuideWrap = 0;        // (the steps' words' width, as last laid out)
	FString GuideNote;          // (what a step's Copy button did: said under it)
	TSharedRef<SWidget> PracticePage();
	// Saved shots (SOTGMainMenuShots.cpp): the shots saved in rounds (OTGShotRecord.h), each drawn from
	// above and the side with its numbers, renamed, deleted, or watched on its course
	TSharedRef<SWidget> ShotsPage();
	int32 ShotPick = 0;
	bool bConfirmShotDelete = false;
	TArray<FPracticeMode> PracticeModes;
	// (each mode's card picture: a screenshot of it in the game - make_game_assets.py makes the textures
	// from unreal/practice_cards/<name>.png, practice_cards.ps1's - drawn with rounded corners)
	const FSlateBrush* PracticePicture(const FString& Name);
	TMap<FString, TSharedPtr<FSlateBrush>> PracticePictures;
	TArray<TStrongObjectPtr<class UTexture2D>> PracticePictureTextures;
	FString PracticeCourse;  // (Practice > On a course: the course picked - empty, the Play page's)
	FString PlanPlayer;      // (Practice > Your practice plan: whose - a history player's key; empty, the one who's played most lately)
	TSharedRef<SWidget> PracticePlan();
	FOTGTargetGame TargetGame;
	FOTGTargetGame ClosestGame;  // (Practice > Closest to the pin: the same, kept the same way)
	FOTGTargetGame LongGame;     // (Practice > Long drive: the same)
	FOTGTargetGame KnockGame;    // (Practice > Knock-down: the same)
	FOTGTargetGame BalloonGame, HoopGame, BoatGame, TwentyOneGame;
	int32 PuttCourse = 0;        // (Practice > Putt-putt: which of its courses, AOTGMiniGolf::LayoutNames)   // (Practice > Balloon pop, Hoops, Sink the boats, Exactly 21)
	FOTGTargetGame BocceGame;    // (Practice > Golf bocce: the same, and where - "range" or a course id - and which par 3)
	FString BocceWhere = TEXT("range");
	int32 BocceHole = 0;
	TMap<FString, TArray<int32>> Par3s;   // (each course's par 3s, read the first time it's picked)
	const TArray<int32>& Par3sOf(const FString& Id);   // (Practice > Target practice: how it's played - kept between games, GameUserSettings.ini)
	// the Play page's course list: what's typed in the search, the order, and the rows shown
	enum class ESort : uint8 { Name, Recent, Added };
	ESort Sort = ESort::Name;
	// How the course list is drawn, like a file browser's views: "large" (photo, name, place), "compact"
	// (a small photo, one line each), "list" (names only) - saved
	FString CourseView() const;
	void SetCourseView(const FString& V);
	FString Search;
	TArray<int32> ShownCourses() const;   // (indexes into CourseList: matching the search, in order)
	void FillCourseList();
	FDateTime LastPlayedOf(const FOTGCourseInfo& Info) const;
	FDateTime AddedOf(const FOTGCourseInfo& Info) const;
	mutable TMap<FString, FDateTime> AddedAt;
	TSharedPtr<class SVerticalBox> CourseRows;
	TSharedPtr<STextBlock> CourseCount;
	TSharedPtr<class SScrollBox> CourseScroll, OptionsScroll;
	TSharedPtr<SWidget> GimmeBox;   // (the gimme circle's number: -gimmetest types in it)
	// (course thumbnails load one a frame, as their rows come into view)
	const FSlateBrush* ThumbOf(const FString& Id);
	TArray<FString> ThumbsWanted;
	TSharedRef<SWidget> PlayersPage();
	TSharedRef<SWidget> ClubsPage();   // (the clubs in the bag: SOTGMainMenuClubs.cpp, OTGClubs.h)
	FString ClubsPlayer;               // (whose bag is shown: a profile id, "" everyone's)
	// Online: hosting (the Play page's course and round) or joining, then the game's lobby
	TSharedRef<SWidget> OnlinePage();
	TSharedRef<SWidget> CourseChoiceWindow();   // (joining with a different version of the host's course)
	TSharedRef<SWidget> BoostChoiceWindow();    // (someone else in the online game has club boost on: accept or leave)
	// A course built in the game with shapes the map left out - traced from the aerial photo or
	// generated - that haven't been looked over in the editor yet can't be played until they are:
	// Start the round asks for the review first (Review now opens the editor on them)
	TSharedRef<SWidget> ReviewFirstWindow();
	int32 ShapesToReview(const FString& Id) const;   // (from the course's source: real.json)
	FString ReviewFirstId;                           // (the course asked about; empty: not asking)
	int32 ReviewFirstCount = 0;
	TSharedRef<SWidget> EditorsOff();           // (in place of the course builder and editors while in an online game)
	class UOTGNetSubsystem* Net() const;
	FOTGPlayerProfile OnlineMe() const;          // (who this computer's player is)
	void LoadOnline();
	void SaveOnline() const;
	void OnlineTest();
	int32 SeenNetRev = -1;
	FString JoinAddress, OnlineProfile, OnlineName;
	bool bOnlineTogether = false;
	int32 OnlinePort = 7787;
	FString HostProblem;
	TSharedRef<SWidget> SettingsPage();
	int32 SettingsCat = 0;   // (Settings > Game: the part shown - Display, Sound, Playing, Camera, Screen layout, Updates and files)
	// The round's keys (OTGKeys.h): each action's two, a click on one then a key press to change it
	// (SOTGMainMenuKeys.cpp)
	TSharedRef<SWidget> KeysPage();
	FString KeyAction;     // (the action waiting for a key press, and which of its keys: none "")
	int32 KeySlot = 0;
	// The caddie's setup (SOTGMainMenuCaddie.cpp): on or off, who answers its questions - Claude, a
	// model on this computer, or the game's own words - with what each needs and whether it's there,
	// a check of whether this computer can run a local model before anything is downloaded, the
	// steps to install one, and a test question timed
	TSharedRef<SWidget> CaddiePage();
	TSharedRef<SWidget> CommentaryPage();   // (the commentators and the crowd: SOTGMainMenuCaddie.cpp, with the caddie's voices)
	// The sound devices (otg::audio): the microphone the caddie listens on and the speakers the game
	// plays through, as drop-downs (Settings > Sound; the microphone's on the Caddie page too)
	TSharedRef<SWidget> MicPicker();
	TSharedRef<SWidget> SpeakerPicker();
	TArray<TPair<FString, FString>> SpeakerList;   // (Windows' id, name: asked for on the audio thread)
	FString SpeakerNow;
	bool bSpeakersAsked = false;
	void CaddieRefresh();                    // (asks the helper what's there; the page again when it answers)
	TSharedPtr<class FJsonObject> CaddieState;
	FString CaddieProblem, CaddieMic, CaddieTestLine;
	bool bCaddieAsked = false, bCaddieWaiting = false, bCaddieTesting = false, bCaddieSteps = false;
	int32 CaddieTestGrade = 0;               // (1 quick, 2 fair, 3 too slow or no model answered)
	double CaddieNextPoll = 0;               // (a download going: asked again each second)
	// The caddie's voice picked from the helper's list, and a line said in it to hear (Hear it)
	// (Key: whose voice - "CaddieVoice", "CommentaryVoice1", "CommentaryVoice2": otg::prefs::Voice)
	TSharedRef<SWidget> VoicePicker(const TCHAR* Key);
	void VoiceTry(const TCHAR* Key, const FString& Words);
	FString VoiceTried;                      // (whose voice Hear it was last asked for: its note goes under that one)
	TStrongObjectPtr<USoundWaveProcedural> VoiceWave;
	TStrongObjectPtr<UAudioComponent> VoiceSound;
	FString VoiceNote;                       // (what Hear it is doing, or why it couldn't)
	bool bVoiceTrying = false;
	TSharedRef<SWidget> UpdateBar();
	// The scenery (pakchunk1 on) missing from the installed game: every course would load bare, its
	// trees plain shapes, with no turf or water. A bar on the menu says so (Download the scenery), and Start the round
	// asks first: download it, or play the course bare (asked once a run)
	TSharedRef<SWidget> SceneryBar();
	TSharedRef<SWidget> NoSceneryWindow();
	bool bNoSceneryAsking = false, bNoSceneryOk = false;
	// The unfinished round (OTGRoundKeep.h): its card at the top of the Play page (Resume round, Discard),
	// and starting another round asks first - that one would take its place
	TSharedRef<SWidget> UnfinishedCard();
	TSharedRef<SWidget> UnfinishedWindow();
	bool bUnfinishedAsking = false, bUnfinishedOk = false, bUnfinishedDiscard = false;
	TSharedRef<SWidget> StartupWindow();   // (on start: an update offered, and downloaded, before the game)
	TSharedRef<SWidget> DriverWindow();    // (on start: the graphics driver is out of date - App/OTGDriverCheck.h)
	class UOTGUpdateSubsystem* Updater() const;
	bool bUpdateLater = false;   // (the update bar put off until the game starts again)
	UOTGCourseSubsystem* Courses() const;
	void Remember() { FOTGPlayers::SaveSetup(Setup); }

	TSharedPtr<SBox> Body;
	TSharedPtr<class SOTGCourseBuilder> Builder;   // (made once: it keeps its map and searches)
	TSharedPtr<class SOTGCourseEditor> Editor;     // (the course being edited)
	TSharedPtr<class SOTGStudio> Studio;           // (the grass biomes and forests, with its preview plot: made each time it's opened)
	bool bStudioForests = false;
	void OpenStudio(bool bForests);
	void OpenEditor(const FString& Id, bool bReviewFirst = false);
	TSharedRef<SWidget> EditLink(const struct FOTGCourseInfo* Info);
	// a course's files (SOTGMainMenuCourseFiles.cpp): deleted after an are-you-sure, shared as one small
	// file, a shared one loaded (built again from the map by the course helper)
	class UOTGHelperSubsystem* Helper() const;
	FString WhyNoShare(const struct FOTGCourseInfo& Info) const;
	bool ShareCourse(const struct FOTGCourseInfo& Info, FString& Where, FString& Why);
	bool DeleteCourse(const struct FOTGCourseInfo& Info, FString& Why);
	int64 CourseBytes(const struct FOTGCourseInfo& Info) const;
	TSharedRef<SWidget> CourseFileRow(const struct FOTGCourseInfo* Info);
	TArray<FString> SharedFilesFound() const;
	bool LoadShared(const FString& File, FString& Note);
	TSharedRef<SWidget> LoadSharedPanel();
	FString ConfirmDelete;      // (the course whose Delete was pressed: the are-you-sure shown)
	FString CourseFileNote;     // (what Share or Delete did)
	bool bShowLoadShared = false;
	FString LoadSharedNote;
	void CourseFilesTest(const FString& Id);
public:
	void EditCourse(const FString& Id) { OpenEditor(Id); }
	void Resume();   // (the unfinished round carried on with)
	void SetAddOn(const FString& Id, bool b);   // (an add-on's tick box)
	void OpenGuide(int32 Lesson, int32 Step);   // (How to, on that lesson's step)
	// (a shot watched on its course: a saved one, or one of a round's - RoundFile its history file, ShotIdx
	// which - the others there to watch after it, by themselves if bAll)
	void WatchShot(const FString& Path, const FString& RoundFile = FString(), int32 ShotIdx = -1, bool bAll = false);
	void WatchRoundShot(const FOTGHistoryRound& R, const FString& RoundFile, int32 ShotIdx, bool bAll = false);
private:
	EPage Page = EPage::Play;
	EPage EditBack = EPage::Play;   // (the page the editor was opened from, and goes back to)
	TArray<FOTGCourseInfo> CourseList;
	FOTGRoundSetup Setup;
	TArray<FOTGPlayerProfile> Profiles, Draft;
	// each course's aerial photo: its row's thumbnail, the picked course's header, and the backdrop
	enum class EPhoto : uint8 { Thumb, Header, Backdrop };
	const FSlateBrush* PhotoOf(const FString& Id, EPhoto Kind);
	TMap<FString, TSharedPtr<FSlateBrush>> Photos;
	TMap<FString, TStrongObjectPtr<class UTexture2D>> FolderPhotos;   // (exported courses' photos, loaded from their folders)
	// A course's picture from the web - a photo of it, or the club's logo - beside its folder as
	// card.<png|jpg> + card.json, put there by the course helper (lib/coursephoto.js, server.js
	// putCard). Bg: what a logo is shown on (light behind a dark logo, dark behind a light one)
	struct FCard { FString File; bool bLogo = false; FString Credit; FLinearColor Bg = FLinearColor(0.06f, 0.1f, 0.07f, 1.f); };
	const FCard* CardOf(const FString& Id);
	TMap<FString, TOptional<FCard>> CourseCards;
	// The course list's picture, W x H: the web's photo, or logo (whole, on its Bg), or else the aerial
	TSharedRef<SWidget> CourseThumb(const FString& Id, float W, float H);
	// (courses put in the game before there were pictures: the helper asked once a start, and their
	// folders looked at again now and then until it has answered)
	void AskForCards();
	TSet<FString> CardsAsked;
	double CardsAskedAt = 0, CardsNextLook = 0;
	TSharedPtr<class SImage> Backdrop;
	TSharedPtr<SBox> TabBar;
	// The top bar's tabs are groups of pages (Play: a round, Online; Settings: the game, the launch
	// monitor, the keys...): a group with more than one shows its pages as chips under the bar
	// (SubBar), and opens on the one last shown in it
	TSharedPtr<SBox> SubBar;
	TMap<int32, EPage> GroupLast;
	void GoToPage(EPage P);
	int32 ConfirmRemove = -1;
};
