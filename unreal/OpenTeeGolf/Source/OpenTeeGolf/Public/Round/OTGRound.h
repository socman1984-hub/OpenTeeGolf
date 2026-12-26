// A round on a course from a course pack: the golf the web version's main.js plays (hole flow,
// aiming, the auto club, the lie's effect, penalties, relief, holing out, the scorecard), with the
// C++ physics (OTGBallPhysics) on the course's play data and shots from the launch monitor
// (OTGLaunchMonitorSubsystem). Shows it: the ball, its tracer, the aim marker, the cameras (the
// hole from above the tee, behind the ball at address, following it in flight) and the HUD.
//
// Players take turns as in the web version (FOTGGame, OTGPlayers.h): whoever's away plays next,
// the others' balls lie where they are, and the game's format scores it.
//
// On the driving range (otg::range, OTGRange.h) it plays the range instead: one player, the ball
// teed on the middle mat, every shot's numbers in the range panel (SOTGRange.h) with the club's
// recent shots and averages, and a new ball on the mat a few seconds after each one stops (at once
// with Enter or Backspace). The club stays as picked; the aim starts straight down the range at the
// club's carry.
//
// Spawned by AOTGGameMode in a course's level; AOTGPlayerController sends it the keys.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LaunchMonitor/OTGLaunchMonitorTypes.h"
#include "Round/OTGPlayers.h"
#include "Round/OTGWeather.h"
#include "Round/OTGRange.h"
#include "Physics/OTGPlayCourse.h"
#include "Round/OTGRoundParts.h"
#include "Round/OTGRoundKeep.h"
#include "Round/OTGRoundSounds.h"
#include "Round/OTGHistory.h"
#include "OTGRound.generated.h"

class UOTGCourseData;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class ACameraActor;
class SOTGHud;
class SWidget;
class UOTGShotTracerComponent;

UCLASS()
class OPENTEEGOLF_API AOTGRound : public AActor
{
	GENERATED_BODY()

public:
	AOTGRound();
	// (the parts' objects, kept from the garbage collector: they aren't UPROPERTYs)
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);
	void Setup(UOTGCourseData* InData, const FOTGRoundSetup& InSetup);

	virtual void Tick(float Dt) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// ---- from the keys (AOTGPlayerController)
	void AimBy(double Degrees);
	void ChangeClub(int32 Step);       // +1 longer club, -1 shorter
	void TestShot();                   // a shot for the club and distance, without a launch monitor
	// The swing meter (X): a swing played on the keyboard, for a game without a launch monitor. Three
	// presses: the first starts the bar rising, the second sets the power (a tick marks what the shot
	// needs; past full is an overswing - a little more speed, much less forgiving), and the third, as the
	// marker comes back down, is the strike: on the line it flies straight, early it's pushed and
	// sliced, late pulled and hooked. Let the bar run out before the second press and nothing's hit.
	void SwingKey();
	void TickSwing(float Dt);
	struct FSwingMeter { int32 Stage = 0; double Marker = 0, Power = -1, Target = -1; bool bRising = true; };
	FSwingMeter Swing;
	bool MaySwing(bool bSay);          // (the player's own turn, with nothing else on the screen; bSay: a toast says why not)
	double SwingTarget() const;        // (the power the shot needs, on the bar)
	// (the ball struck: the power, how far off - 1 a full miss, + right - and the speed kept)
	void StrikeSwing(double Power, double Miss, double Speed, const TCHAR* Source);
	// The stick swing (OTGRoundStick.cpp): the gamepad's right stick pulled back and pushed through, given
	// every frame as it is (X right, Y forward, -1 to 1)
	void StickSwing(double X, double Y, float Dt);
	void DropStick();                  // (the swing dropped, and none begun till the stick's been in the middle)
	struct FStickSwing
	{
		struct FAt { double T, X, Y, Marker; };
		bool bOn = false, bArmed = false;
		double T = 0, Marker = 0, Target = -1, Still = 0;
		TArray<FAt> Past;
	};
	FStickSwing Stick;
	void Continue();                   // skip the flight / the next hole / back to the menu
	void ToggleScorecard();
	void Mulligan();
	double Stimp() const;              // (the greens' speed played: the settings', or the course's - OTGRoundInput.cpp)
	double BoostFactor() const;        // (Settings > Club boost on this shot's ball speed: 1 when off, putting, or in the putt-putt)
	void DropUnplayable();             // (an unplayable lie: +1 stroke, a drop within two club lengths - OTGRoundInput.cpp)
	void DropNearPin(double Yards);    // (testing)
	void TestHole(int32 Number);       // (testing: straight to that hole, 1 the first)
	void CastTest(const TArray<double>& Line = {});   // (testing)
	void SurfaceTest();                // (testing) carry and roll by landing surface, logged
	void CaddieReport() { Caddie.Report(); }   // (OTG.Caddie: the player's bag, today's form and the advice, logged)
	void CaddieAsk(const FString& Question) { CaddieTalk.Ask(Question); }   // (OTG.Caddie.Ask: a typed question)
	void CaddieKey(bool bDown) { CaddieTalk.Key(bDown); }                   // (OTG.Caddie.Key: testing the talk key)
	void CaddieTalkKey(bool bDown) { CaddieTalk.Key(bDown); }               // (the talk key, held)
	void CaddieWarm() { CaddieTalk.Warm(); }                                // (who answers changed: readied)
	void CaddieHush() { CaddieTalk.Hush(); }                                // (its voice turned off mid-round)
	void CommentaryHush() { Commentary.Hush(); }                            // (the commentary turned off or changed mid-round)
	const TArray<TPair<FString, FString>>& CaddieVoices() const { return CaddieTalk.Voices; }   // (for the round menu's picker)
	void CaddieShotReady() { CaddieTalk.ShotReady(); }                      // (its thoughts turned on mid-shot)
	void AimAt(double X, double Z);    // (course metres: the minimap, a click on the ground)
	void AimAtWorld(const FVector& W);
	void AimAlongRay(const FVector& Origin, const FVector& Dir);   // (a click: where the line meets the ground)
	void ToggleShotPanel();
	void CameraKey();                 // (X: the round's menu on its Camera tab, or closed again)
	// lining the ball on the screen up with the real one (the menu's Camera tab): a bar at the top, clear of
	// the ball, that slides the picture a little at a time (otg::prefs::BallOffset)
	void LineUpBall();
	void LineUpBy(int32 Percent);
	void LineUpTick();                // (each frame: the bar put away once a shot's hit, or something else is on)
	bool bLiningUp = false;
	void ToggleShotSettings();        // (D: which shot numbers show, and where)
	// the free view (F): fly round the course
	void ToggleFreeView() { Camera.ToggleFreeView(); }
	// The slopes (the G key): the heatmap of the fairway and green, of the green, nothing, the grid
	void ToggleSlopeGrid() { SlopeGrid.ToggleSlopeGrid(); }
	void ShowGreenSlopes(const FString& S) { SlopeGrid.SetShow(S); }
	bool IsFreeView() const { return Camera.bFreeView; }
	// the overhead view (the Ground tab): the free view looking straight down
	void SetOverhead(bool bOn) { Camera.SetOverhead(bOn); }
	bool IsOverhead() const { return Camera.bFreeView && Camera.bOverhead; }
	// Behind the loading screen: set up and looking at the first hole's top view (so the grass, trees and
	// textures there load), but standing still - no clock, no keys - until Reveal starts the top view
	void Hold() { bHeld = true; }
	void Reveal();
	bool IsHeld() const { return bHeld; }
	void FreeFly(float Dt, const FVector& Move, const FVector2D& Look, bool bFast) { Camera.FreeFly(Dt, Move, Look, bFast); }
	void FreeLookAt(const FVector& Target, double Dist, double Height, double YawDeg) { Camera.FreeLookAt(Target, Dist, Height, YawDeg); }   // (testing)
	FVector PinWorld() const;
	FVector BallWorld() const;
	void TogglePerf();                 // (P: frame rate and timings)
	// the weather panel (L): the weather changed as you play
	void ToggleWeatherPanel();
	// the course designer (R): the course's grass, trees and rocks, changed over the course itself;
	// the ball's trees made again as the designer has them, and the free view flown to a tree
	void ToggleGrassDesigner(int32 Tab = -1);   // (-1: the tab it was on)
	void RefreshTrees();
	void RefreshBridges();   // (the bridges changed in the designer: the ball's decks and rails again)
	void BuildCollider();
	void FillBallTrees();   // (the ball's trees as the course data has them, and the bushes as the course drew them)
	void ShowTree(const FString& Kind);
	void ShowGrass(const FString& Kind);
	void ShowArea(const TArray<FVector2D>& Pts);   // (the free view flown back over these course metres, all of them in sight)   // (the free view flown to where it grows thickly nearby)
	// A click on the course (the camera's line through the cursor): the course designer's, when it's
	// open on its trees tab (true: it used it), else nothing
	bool DesignClick(const FVector& Origin, const FVector& Dir);
	// (testing: a click at a point on the screen, 0..1 across and down)
	void DesignClickAt(double FX, double FY);
	void SetDesignTool(int32 Tool);
	// (testing: OTG.Bridges.* - the bridges tab's click tool, 0 pick 1 add; the picked or new bridge changed)
	void SetBridgeTool(int32 Tool);
	void EditBridge(const FString& Field, const FString& Value);
	void AddBridgeAt(double AX, double AZ, double BX, double BZ);
	void AddWallAt(double AX, double AZ, double BX, double BZ, const FString& Look);   // (testing: a wall along a pond's edge)
	// (testing: OTG.Structures.* - a building, fence, road or track put up as clicks would; the picked one changed)
	void AddStructure(const FString& What, const TArray<FVector2D>& Pts);
	void EditStructure(const FString& Field, const FString& Value);
	// The designer's Ground tab: the ground shaped (the samples and by how many units - the ball's
	// ground those samples again; bFinal, the stroke done: what it hits, the flag, tee and ball put back
	// on it), the cursor's line each frame (the brush's ring there; at work while the left button's
	// down), the mouse wheel (size; Ctrl: strength) and undo / do again (Ctrl+Z, Ctrl+Y) - false when
	// the tab isn't showing
	void GroundShaped(const TMap<int32, int32>& Changed, bool bFinal);
	void DesignHover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt);
	bool DesignWheel(int32 Dir, bool bCtrl);
	bool DesignUndo(bool bRedo);
	class SOTGGroundDesigner* GroundDesigner() const;
	// The designer's Deep rough tab: surface cells painted in the course data - the ball's surfaces those
	// again, and the lie under a ball waiting to be hit read again (the hover, wheel and undo above go to
	// whichever brush tab shows)
	void SurfacesPainted(bool bFinal);
	class SOTGRoughDesigner* RoughDesigner() const;
	class SOTGWaterDesigner* WaterDesigner() const;   // (testing: OTG.Water.*)
	void LogSurfaceAt(double X, double Z) const;   // (testing: OTG.Rough.At - the ball's surface there, the course data's, the lie now)
	double BallGroundAt(double X, double Z) const;      // (testing: the ball's ground there, course metres)   // (testing: OTG.Ground.*, the designer open on the Ground tab)
	void EditPicked(const FString& Field, const FString& Value);   // (testing: OTG.Trees.Edit)   // (testing: the trees tab's click tool, 0 pick .. 3 take out)
	// Where a line from the camera meets the course's ground (its own heights: no collision needed)
	bool GroundAlongRay(const FVector& Origin, const FVector& Dir, FVector& Out) const;
	void SetWeatherKey(const FString& Key);
	void SetWindMph(double Mph);
	void SetWindFrom(double RelDeg);
	void SetCloud(double Cloud);
	void SetRain(double Mm);
	void SetFog(double Fog);
	void SetTemp(double C);
	// the time of day (hours, local sun time): the sun where it really is then, for the course's
	// latitude on a midsummer day; below 0, lit from behind the player on every hole as golf games are
	void SetSunHour(double Hour);
	double GetSunHour() const { return SunHour; }
	double WindFromRelative() const;
	const FOTGWeather& GetWeather() const { return Weather; }
	void TogglePause();                // (Esc, or the Menu button: the round's menu - OTGRoundMenu.cpp)
	bool IsPaused() const { return bPaused; }
	void MenuKey();
	double RoundSeconds() const { return RoundTime; }   // (these three: testing, -sticktest)
	double AimHeading() const { return Heading; }
	const FString& ClubNow() const { return Club; }
	void QuitToMenu();

	// ---- the round's menu (OTGRoundMenu.cpp): the hole, settings, the launch monitor
	void ShowMenu(int32 Tab = -1);     // (shown or built again on that tab: 0 the round, 1 settings, 2 the launch monitor; -1 the one it was on)
	void SkipHole();                   // (on to the next hole, this one left unscored - online: once everyone says yes)
	void GoToHole(int32 Number);       // (that hole, 1 the first - online: once everyone says yes)
	void GoToHoleNow(int32 Index);     // (everyone's agreed: there now)
	void FinishHole();                 // (this player's hole finished for them: the strokes it would likely take, and a penalty stroke)
	int32 FinishScore(int32* ToHoleOut = nullptr) const;
	void PickTurn(int32 Side);         // (a click on a player's name: their turn now - taking turns)
	void SwitchTurn(int32 Side);       // (done: the side's ball, the view behind it)
	void WatchFlyover();               // (the hole's flyover again)
	void WatchHighlights();            // (the round so far's best five shots, one after another: otg::history::Highlights)
	void FlyoverKey();                 // (its key: the flyover again, or, while it flies, skipped to the ball)
	void EditFlyover();                // (the course designer open on its Flyover tab)
	FOTGRoundFlyover& Flyovers() { return Flyover; }
	FOTGRoundHoleVote& Votes() { return HoleVote; }
	bool IsHoleNumberInRound(int32 Number) const;

	// ---- practice on the course (OTGRoundPractice.cpp): any hole, the ball dropped anywhere, played
	// again from the same spot or on from where it finishes - nothing scored
	bool IsPractice() const { return bPractice; }
	void PracticePick(bool bOn);       // (waiting for a click - on the course or the minimap - where the ball goes)
	bool PracticeClick(const FVector& Origin, const FVector& Dir);   // (a click on the course: true, used)
	void PracticeDropAt(double X, double Z);   // (course metres: the ball there, on the nearest hole)
	void PracticeDropAlong(double Frac);
	void PracticeToTee();
	void PracticeAgain();              // (the ball back on the spot - or the tee - for another go)
	void UpdatePracticeBar();

	// ---- shots
	void OnShot(const FOTGShot& Shot);
	// Mevo+ fast shots: the full result of the shot started early - flown again from the same start
	// with it, the ball easing onto the new path (main.js onShotUpdate)
	void OnShotUpdate(const FOTGShot& Shot);

	// ---- replays (FOTGRoundReplay): the last shot again (V), saved (K)
	void ReplayLast() { Replay.StartLast(); }
	void SaveLastShot() { Replay.SaveLast(); }
	void ToggleReplays() { Replay.ToggleList(); }   // (H: this round's shots and the course's saved ones)
	void ShareLastReplay() { if (Replay.RoundShots.Num()) Replay.Ask(Replay.RoundShots.Last(), Replay.RoundShots.Num() - 1, FString()); }
	void PlaceHudPart(const FString& Part, const FString& Place);   // (OTG.Hud.Place: the settings' choice, from the console)
	void SetReplaySpeed(double S) { Replay.Speed = FMath::Clamp(S, 0.1, 1.0); }
	bool IsWatching() const { return Replay.bWatch; }

	// ---- the driving range
	bool IsRange() const { return bRange; }
	void NewBall() { RangeMode.NewBall(); }   // (the range: a new ball on the mat now)


	// a ball into water: a splash, then rings spreading over the surface (FOTGRoundWaterFx)
	void AddRipple(const FVector& WorldAt, const FVector& Mps) { WaterFx.AddRipple(WorldAt, Mps); }
	void TestSounds();   // (testing: every ball sound in turn - FOTGRoundSounds)

private:
	enum class EPhase : uint8 { Ready, Flying, Resting, Between, Holed, Done };

	// (the parts reach the round's state - and one another - through it: OTGRoundParts.h)
	friend struct FOTGRoundTurns;
	friend struct FOTGRoundCamera;
	friend struct FOTGRoundHud;
	friend struct FOTGRoundScene;
	friend struct FOTGScenery;
	friend struct FOTGRoundChanging;
	friend struct FOTGRoundRain;
	friend struct FOTGRoundWaterFx;
	friend struct FOTGRoundSounds;
	friend struct FOTGRoundFlag;
	friend struct FOTGRoundSlopeGrid;
	friend struct FOTGRoundRangeMode;
	friend struct FOTGRoundNet;
	friend struct FOTGRoundReplay;
	friend struct FOTGRoundHistory;
	friend struct FOTGRoundKeep;
	friend struct FOTGRoundCaddie;
	friend struct FOTGRoundFlyover;
	friend struct FOTGRoundHoleVote;
	friend struct FOTGRoundFeed;   // (the live feed for other programs: App/OTGLiveFeed.h)
	FOTGRoundFlyover Flyover;   // (the camera down the hole as it starts)
	FOTGRoundHoleVote HoleVote; // (online: everyone agrees before going to another hole)
	int32 MenuTab = 0, MenuHolePick = -1;
	enum class EMenuDialog : uint8 { None, Change, Finish, Exit, Turn };
	EMenuDialog MenuDialog = EMenuDialog::None;
	TSharedPtr<struct FOTGPauseArt> PauseArt;
	TSharedPtr<class SScrollBox> MenuScroll;
	void ShowModernMenu(const TSharedRef<SWidget>& Options);
	TSharedRef<SWidget> PauseHome();
	TSharedRef<SWidget> PauseConfirmation();
	void SetMenuDialog(EMenuDialog Dialog);
	bool bFinishingHole = false;   // (HoleOut from the menu's Finish this hole: the others told so)
	void HoleIntro();           // (the hole's start, as the settings have it: the flyover, the view from above the tee, or the ball)
	TSet<int32> HolesStarted;   // (the holes started this round: the next hole is the next one not yet started)
	int32 FirstHole = 0;
	const FOTGHistoryShot* DrillShot() const;
	void LoadDrill(int32 Index);
	void ScoreDrill();
	int32 DrillIndex = -1, DrillTries = 0, DrillWins = 0, DrillTotal = 0, DrillBetter = 0;
	FString DrillResult;
	bool bPractice = false, bPickingSpot = false, bQuietStart = false, bPracticeReset = false;
	TOptional<otg::V3> PracticeSpot;   // (where the ball was dropped: unset, the tee)
	FOTGRoundCaddie Caddie;     // (the club for the shot, from the player's own distances: OTGCaddie.h)
	friend struct FOTGRoundCaddieTalk;
	FOTGRoundCaddieTalk CaddieTalk;   // (the caddie asked out loud, and answering)
	friend struct FOTGRoundCommentary;
	FOTGRoundCommentary Commentary;   // (the commentators: each shot called as it's played)
	FOTGRoundTurns Turns;
	FOTGRoundCamera Camera;
	FOTGRoundHud HudView;
	FOTGRoundScene Scene;
	FOTGRoundChanging Changing;
	FOTGRoundRain RainFx;
	FOTGRoundWaterFx WaterFx;
	FOTGRoundSounds Sounds;     // (the club, the ball coming down, the splash, the cup; birds: OTGRoundSounds.h)
	FOTGRoundFlag Flag;
	FOTGRoundSlopeGrid SlopeGrid;
	FOTGRoundRangeMode RangeMode;
	friend struct FOTGRoundCoach;
	FOTGRoundCoach Coach;          // (the swing coach on the range: OTGRoundCoach.cpp)
	FOTGRoundNet Online;
	FOTGRoundReplay Replay;
	FOTGRoundHistory History;   // (the round kept to look back at: OTGHistory.h)
	FOTGRoundKeep Keep;         // (the round kept to carry on with later: OTGRoundKeep.h)

	// the golf
	void StartHole(int32 Index);
	void ResetAim(bool bToPin);
	void AutoClub();
	void CaddieAim();           // (auto-aim: the aim put where the caddie would, for the club in hand - if that's on)
	void SetClub(const FString& Code);
	void FinishShot();
	void FinishShotHere();
	// A shot flown (its lie's effect already in Play; the options' wind and air set, the course's
	// trees, collider and pin added here): this computer's player's, or an online game's other player's
	void StartShot(const otg::Shot& Play, otg::ShotOptions O, double FxSpeed, double FxSpin, int32 Seed);
	// (a Mevo+ fast shot's full result: the shot in the air flown again from the same start)
	void RefineShot(const otg::Shot& Play, int32 Seed);
	void EveryoneIn(const FString& Title, FString Small);
	void NextShot();
	double PinDist(const otg::V3& B) const;
	// the weather (main.js setupWeather, wind, shotWind)
	void SetupWeather();
	void HoleWind(double& Mps, double& FromDeg) const;
	FString WindText() const;
	void WeatherChanged();
	void HoleOut(bool bPickedUp, const FString& Note);
	// Auto-putt (the round's setup): on the green, the putts counted - 1 inside the circle, 2 outside - and the hole done
	bool AutoPutting() const { return Setup_.bAutoPutt && !bMini && !bRange; }
	double AutoPuttRadiusM() const { return FMath::Max(0.3, Setup_.AutoPuttFt * 0.3048); }
	// Gimmes (the round's setup): putting on, and stopped on the green inside the circle the next putt's given
	bool Gimmes() const { return Setup_.bGimmes && !Setup_.bAutoPutt && !bMini && !bRange; }
	double GimmeRadiusM() const { return FMath::Max(0.15, Setup_.GimmeFt * 0.3048); }
	// (the circle round the hole: auto-putt's or the gimme's)
	bool PuttCircleOn() const { return AutoPutting() || Gimmes(); }
	double PuttCircleRadiusM() const { return AutoPutting() ? AutoPuttRadiusM() : GimmeRadiusM(); }
	void AutoPutt();
	void ShowPuttCircle();
	void SetPuttCircleIn(bool bIn);
	bool bPuttCircleIn = false;          // (the circle shown green: the ball inside it)
	bool bAutoPuttDue = false;
	void NextHole();
	bool WaterDrop(otg::V3& Out) const;
	bool OutDrop(otg::V3& Out) const;   // (out of bounds: a drop near where it went out - OTGRoundShot.cpp)
	otg::V3 DryTee(const struct FOTGHole& H, const FString& Name, const otg::V3& At) const;   // (a tee out of the water: TeeOf)
	mutable TMap<FString, otg::V3> DryTees;
	// Out of bounds or the water, offline: replay or drop, the player's pick (OfferPenaltyChoice)
	struct FPenaltyOption { FString Label; otg::V3 Ball; int32 Strokes = 0; };
	struct FPenaltyChoice { bool bOn = false; TArray<FPenaltyOption> Options; int32 Picked = 0; FString Title; };
	FPenaltyChoice Penalty;
	void OfferPenaltyChoice(const FString& Title, const TArray<FPenaltyOption>& Options, int32 Default);
	void ShowPenaltyChoice(const FString& Title);
public:
	void PickPenalty(int32 I);
private:
	bool PathRelief(const otg::V3& Ball, otg::V3& Out) const;
	bool ClearOfBushes(double X, double Z, double Margin) const;   // (no bush within Margin m of the spot)
	const struct FOTGHole& Hole() const;
	otg::V3 Pin() const;
	otg::V3 TeeOf(const struct FOTGHole& H, const FString& Tee) const;
	otg::V3 OnGround(double X, double Z) const;
	otg::V3 AimPoint() const;
	double DistToPin() const;
	bool OnGreen() const { return Lie == otg::Surface::Green; }
	bool Putting() const { return OnGreen() || Club == TEXT("PT"); }   // (from the fringe too: the putter's in hand)
	int32 MaxStrokes() const;
	// The player whose turn it is plays left-handed
	bool HitterLeftHanded() const;
	// The clubs they carry, longest first, the putter last (OTGClubs.h; the range: the first player picked's),
	// and the one of them whose typical carry is nearest a distance (never the putter)
	TArray<FString> Bag() const;
	FString ClubFor(double Yards) const;
	// What the slope under the ball does to a shot struck now (Sloped lies on; not a putt, nor putt-putt):
	// none on flat ground or with the setting off
	otg::StanceSlope StanceNow() const;
	otg::StanceSlope StanceAlong(double HeadingRad) const;   // (a full shot's, aimed that way: the caddie's)
	otg::StanceEffect StanceFor(double Vla, double BackSpin) const;

	// showing it
	FVector World(const otg::V3& P) const;
	FVector BallWorld(const otg::V3& P) const;
	void PlaceBall(const otg::V3& P);
	void ShowAim();
	void UpdateTracer(int32 Upto, const FVector& Head);
	void ClearTracer();
	// (no tracer for a shot played from near the green - a chip or a putt: it only got in the way)
	bool TracerFrom(const otg::V3& Start) const;
	// (the tracer once the ball is down: drawn to where it landed, then faded out over TracerFadeS)
	double TracerLandedAt = -1;
	static constexpr double TracerFadeS = 1.5;
	void TellLaunchMonitor(bool bTurn);
	FString Len(double M) const;       // yards
	FString Putt(double M) const;      // feet

	// the putt-putt (AOTGMiniGolf): every shot a putt, off the felt is out, six strokes at most
	bool bMini = false;
	FString HoleLen(double M) const { return bMini ? Putt(M) : Len(M); }
	double PuttMps(double Extra) const;   // (a putt's pace for the test shot, m/s: to the pin, Extra beyond it)
	double FlagTopCm = 228;               // (the flag's top above the cup)
	int32 AimTurn = -1;                   // (aimed at one of the hole's turns - its aim point - not the cup)
	// (putting, Settings > Putt auto-aim: the heading that holes a putt at a good pace - one that would
	// stop about 45 cm past - allowing for the green's slopes; false if it can't find one)
	bool PuttAutoAim(double& OutHeading) const;
	void ShowPuttAimLine();

	UPROPERTY() TObjectPtr<UOTGCourseData> Data;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BallMesh;
	UPROPERTY() TObjectPtr<class UDecalComponent> BallContact;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AimMesh;      // (where the shot's aimed: holds the spot, not drawn)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AimStick;     // (a yardage stick standing there...)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AimStickTop;  // (...its coloured top)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PinMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> FlagMesh;
	// (every other hole's flagstick and cup - their flags are Flag.OtherCloth - and every hole's tee
	// markers in their tees' colours: PlaceCourseMarks)
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> MarkSticks;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> MarkCups;
	UPROPERTY() TMap<FString, TObjectPtr<class UInstancedStaticMeshComponent>> TeeMarks;
	void PlaceCourseMarks();
	void PlaceHoleMarks();   // (this hole's flag, cup and tee, and PlaceCourseMarks: on the ground as it is now)
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> PuttCircle;   // (auto-putt: the circle round the hole, painted on the green)
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> PuttAimLine;  // (putting: dashes along the green from the ball to the aim)
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> WindMPC;   // (the wind for the trees and grass)
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> FabWindMPC;   // (the Megascans plants' wind)
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> WeatherMPC;   // (MPC_Weather: Wet, Rain)
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> GsMPC;        // (MPC_Greensward: its grass's wetness)
	// (the Meridian sky's lightning: our thunder - FOTGRoundScene binds it)
	UFUNCTION() void OnSkyBolt(FVector Location, float DistanceMeters);
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TeeMesh;      // (the tee's peg...)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TeeHeadMesh;  // (...and its cup)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> CupMesh;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> PuttingCup;
	void PlaceCup(const FVector& Centre);
	// (the ball's flight drawn as a ribbon: Plugins/OTGShotTracer)
	UPROPERTY() TObjectPtr<UOTGShotTracerComponent> TracerMesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BallMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AimMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TracerMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PinMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FlagMat;
	TSharedPtr<SOTGHud> Hud;
	FDelegateHandle ShotHandle, ShotUpdateHandle, NoticeHandle;

	otg::PlayCourse Course;
	otg::PlayTrees Trees;
	otg::PlayCollider Collider;          // (the ground, trunks, buildings and the flagstick)

	// the round
	EPhase Phase = EPhase::Ready;
	int32 HoleIndex = 0, Strokes = 0;
	FOTGRoundSetup Setup_;
	FString RangePlayer;         // (the range: whose clubs - the first player picked, by profile id)
	int32 LastHole = 0;  // (one past the last to play)
	bool bPaused = false;
	FOTGWeather Weather;
	TArray<double> WindRel;             // (custom wind: its direction relative to each hole)
	double SunHour = -1;
	void SunAt(double Hour, double& ElevDeg, double& AzDeg) const;
	bool bWeatherFromCommandLine = false;

	otg::V3 Ball, PrevBall, BallShown;  // (BallShown: where it's drawn, its contact point)
	otg::Surface Lie = otg::Surface::Tee;
	double Heading = 0, AimDist = 100;  // radians (0 = north, + toward east), metres
	FString Club = TEXT("DR");
	bool bAimPicked = false;            // (the player moved the aim: no auto-aim until they change club or play the next shot)
	bool bClubPicked = false;           // (the player changed it: no auto club until the next shot)
	// The last shot's start, to take it back (a mulligan): kept on into the next player's turn, with the side
	// that hit it as it was then (its shots, a scramble's tries so far)
	struct FUndo { otg::V3 Ball; int32 Strokes; otg::Surface Lie; double Heading, AimDist; FString Club; int32 SideIdx; FOTGSide Side; };
	TOptional<FUndo> Undo;
	TOptional<FOTGShot> PendingShot;
	FString TeeName = TEXT("White"), PinName = TEXT("Saturday");

	// the shot in the air
	FOTGShot LastShot;
	otg::ShotResult Res;
	bool bHasRes = false, bCarryShown = false;
	bool bLandedMark = false;
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> TurfContact;
	double AnimT = 0;
	// (the flight camera's look, worked out after the camera moves each frame: Tick)
	bool bFlightLookDue = false;
	FVector FlightLookBall = FVector::ZeroVector;
	// (what the shot was flown with, so a fast shot's full result can fly it again; and the ease
	// from where the ball was onto the corrected path)
	otg::ShotOptions LastOpts;
	double LastFxSpeed = 1, LastFxSpin = 1, LastBoost = 1;
	otg::StanceSlope LastStance;   // (the slope the last shot was struck from: OnShotUpdate plays it again)
	otg::StanceSlope StanceShown;  // (the slope the line under the lie was last drawn for: Tick)
	FString StanceNote;            // (what it did, in words, for the shot's toast: StartShot)
	otg::V3 BlendOffset;
	double BlendT0 = -1;
	double PhaseTimer = 0;              // (Resting, Holed: seconds left)
	bool bScorecard = false, bScorecardAuto = false;
	FString ReliefNote;
	double RoundTime = 0;
	bool bHeld = false;
	FString HoleBannerTitle, HoleBannerSub;   // (the hole's banner, shown again on Reveal)
	TArray<TPair<double, FString>> ExecAt;

	// the driving range (FOTGRoundRangeMode)
	bool bRange = false;
};
