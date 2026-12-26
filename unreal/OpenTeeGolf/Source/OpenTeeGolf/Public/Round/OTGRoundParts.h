// The round's parts (AOTGRound, OTGRound.h): each a class of its own that the round owns and calls,
// reaching the round (the ball, the hole, the weather, the HUD) through Round. The round itself keeps
// the golf - the hole, the aim and club, the shot and where it finished, holing out.
//
//  - FOTGRoundTurns: players taking turns and the scores (OTGRoundTurns.cpp)
//  - FOTGRoundCamera: the cameras - the hole from above the tee, behind the ball, the ball's flight,
//    and the free view (OTGRoundView.cpp, OTGRoundExtras.cpp)
//  - FOTGRoundHud: what the HUD shows of the round (OTGRoundHud.cpp)
//  - FOTGRoundScene: the course's look, the weather on the sky, sun, clouds and fog, the Meridian
//    sky, storms and the weather's sound (OTGRoundLook.cpp, OTGSky.cpp, OTGRoundExtras.cpp)
//  - FOTGRoundChanging: changing weather, from one state to the next (OTGRoundExtras.cpp)
//  - FOTGRoundRain: the rain near and far, its splashes, the ground getting wet (OTGRoundRain.cpp,
//    OTGRoundExtras.cpp)
//  - FOTGRoundWaterFx: rings on the water - a ball going in, the rain (OTGRoundExtras.cpp)
//  - FOTGRoundFlag: the flag's cloth in the wind (OTGRoundExtras.cpp)
//  - FOTGRoundSlopeGrid: the slope grid on the green (OTGRoundSlopeGrid.cpp)
//  - FOTGRoundRangeMode: the driving range (OTGRoundRange.cpp)
//  - FOTGRoundCoach: the swing coach on the driving range (OTGRoundCoach.cpp; OTGCoach.h)
//  - FOTGRoundNet: an online game's other players (OTGRoundNet.cpp; UOTGNetSubsystem)
//  - FOTGRoundReplay: the last shot watched again, saved, and a saved shot watched from the menu
//    (OTGRoundReplay.cpp; OTGShotRecord.h)
//  - FOTGRoundCaddie: the club for the shot, from the player's own distances (OTGRoundCaddie.cpp;
//    OTGCaddie.h)
//  - FOTGRoundFlyover: the camera flown down the hole as it starts, and the course's own flyovers
//    made in the course designer (OTGRoundFlyover.cpp)
//  - FOTGRoundHoleVote: online, everyone asked before the game goes to another hole (OTGRoundMenu.cpp)
// The tracer is a plugin of its own (Plugins/OTGShotTracer). They're plain structs; the objects they
// hold are kept from the garbage collector by the round (AOTGRound::AddReferencedObjects).

#pragma once

#include "CoreMinimal.h"
#include "Round/OTGPlayers.h"
#include "Round/OTGWeather.h"
#include "Round/OTGRange.h"
#include "Round/OTGShotRecord.h"
#include "Round/OTGCaddie.h"
#include "Round/OTGCoach.h"

class AOTGRound;
class FReferenceCollector;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UInstancedStaticMeshComponent;
class UMaterialParameterCollection;
class ACameraActor;
class APostProcessVolume;
class AMeridianSkyActor;
class AMistwrightVolume;
class UExponentialHeightFogComponent;
class UOTGWeatherSound;
class UAudioComponent;
class SOTGRangePanel;
class AOTGRangeProps;
class AOTGKnockdown;
class AOTGRangeTargets;
class FJsonObject;
class UOTGShotTracerComponent;

// Players taking turns as in the web version (main.js loadSide, saveSide, roundAfterShot, beginTurn):
// whoever's away plays next, the others' balls lie where they are, the game's format scores it
struct FOTGRoundTurns
{
	AOTGRound* Round = nullptr;

	void LoadSide(int32 I);
	void SaveSide();
	bool RoundAfterShot();
	void BeginTurn(int32 I, bool bSameSpot);
	void RecordRound();
	void ShowOtherBalls();
	void AddReferencedObjects(FReferenceCollector& Collector);

	TUniquePtr<FOTGGame> Game;
	int32 SideIdx = 0, NextSide = 0;
	FString UpNext() const;            // ("Sam, 142 yd": who plays after this shot, for the HUD - empty with no one to name)
	FString ToPin(const otg::V3& Ball, otg::Surface Lie) const;   // (how far a ball is from the pin: a putt's length on the green)
	TArray<TObjectPtr<UStaticMeshComponent>> OtherBalls; // (one per side)
};

// The cameras: the hole from above the tee, behind the ball at address, following it in flight; and
// the free view (F), flown round the course
struct FOTGRoundCamera
{
	AOTGRound* Round = nullptr;

	void AddressView(bool bSnap);
	void OverviewView();
	void UpdateCamera(float Dt);
	bool Broadcast(const FVector& Ball, bool bPutt);
	void ResetLens();
	bool bBroadcast = false, bLow = false;
	void ResetFlight();   // (a shot setting off, or a replay of one: from ShotFrom)
	// Where to watch a ball come down from so the pin's in the picture with it, where it lands and where it
	// stops: the turn round the ball from the way it flies, how far back and how high - worked out once for
	// the shot (again if its path is corrected, or a setting changes)
	void SolveFrame(const FVector& Land, const FVector& Rest, const FVector& LandDir, double Back0, double Height0, double Side);
	void StartTest();     // (testing, -cameratest)
	double HalfViewV() const;   // (half the picture's height, radians: 60 degrees across, whatever the window's shape)
	void ToggleFreeView();
	void FreeFly(float Dt, const FVector& Move, const FVector2D& Look, bool bFast);
	// The overhead view (the course designer's Ground tab): the free view straight down over where it
	// looked, W A S D sliding it level across the course, Q / E lower and higher, the right mouse
	// button turning it round; off, it tilts back up where it is. Leaving the free view ends it.
	void SetOverhead(bool bOn);
	void FreeLookAt(const FVector& Target, double Dist, double Height, double YawDeg);
	void AddReferencedObjects(FReferenceCollector& Collector);
	// Where the view really is: the free view's own place while flown (CamPos stays with the ball)
	FVector EyePos() const { return bFreeView ? FreePos : CamPos; }

	// The picture slid sideways so the ball at address is where the real one's hit from (otg::prefs::BallOffset),
	// each frame. Only while the view is from there: gone after the ball, or watching something (a flyover, a
	// replay, the free view, a broadcast camera), it's back in the middle
	void UpdateShift(float Dt);
	double Shift = 0;          // (now: a share of the picture's width, + right)
	// (aimed at the middle of the screen instead, otg::prefs::AimMiddle: the view AddressView made for it - the
	// ball's place in it, a share of the picture's width, 0 not used; and the way it faces, degrees)
	double Aside = 0, AsideYaw = 0;
	double AsideWant() const;
	double OffsetNow() const;   // (where the ball goes for this shot, a share of the width: putts can have their own)
	// (that view turns to the ball over the shot's first second: at once, the picture jumped sideways)
	FVector EaseLook(const FVector& Look) const;
	bool bShiftSnap = true;    // (the view's just cut to the ball: no sliding there)
	bool bCutAway = false;     // (a broadcast camera's view on now, not the player's)

	TObjectPtr<ACameraActor> Cam;
	FVector CamGoal = FVector::ZeroVector, CamLook = FVector::ZeroVector, CamPos = FVector::ZeroVector, CamLookNow = FVector::ZeroVector;
	FVector ShotFrom = FVector::ZeroVector;
	double FlightTopZ = 0;   // (the highest the ball has been this shot: how far down from it the ball is)
	// (a full shot: the camera stays where it was, turning to watch the ball go up, until just after the
	// ball's top - then it goes after it, behind it along its path and a little to one side)
	bool bChasing = false;
	FVector ChaseDir = FVector::ZeroVector;   // (the way the ball's going, level: eased)
	double ApexAt = -1;   // (when the ball started down this shot: AnimT; -1 still climbing)
	double ChaseSide = 0;
	int32 ChaseSideSign = 0;   // (the side it sits: 1 right, -1 left, 0 not chosen yet this shot)   // (cm to the right of the ball's line - left if less: eased toward the side it curves to)
	double PinLean = 0;   // (how far the flight camera has turned from the ball toward the pin, 0 to 0.5)
	double FrameK = 0;    // (how far it's moved to where the pin shows too - SolveFrame's place: 0 to 1)
	bool bFrameSolved = false;
	FVector FrameLand = FVector::ZeroVector, FrameRest = FVector::ZeroVector, FrameAsk = FVector::ZeroVector;   // (what it was worked out for)
	double FrameTurn = 0, FrameBack = 0, FrameHeight = 0;            // (its answer: radians, cm, cm)
	double FrameTurnNow = 0, FrameBackNow = 0, FrameHeightNow = 0;   // (eased to it)
	double OverviewLeft = 0;
	float CamSpeed = 3.f;
	FVector OrbitCentre = FVector::ZeroVector, OrbitGoal = FVector(1e30);   // (the address view: AddressView, UpdateCamera)
	bool bFreeView = false;
	bool bOverhead = false;
	FVector FreePos = FVector::ZeroVector;
	FRotator FreeRot = FRotator::ZeroRotator;
};

// What the HUD (SOTGHud) shows of the round: the hole, the shot's numbers, the pin's yardage, the
// minimap, the wind box, banners and toasts, the scorecard
struct FOTGRoundHud
{
	AOTGRound* Round = nullptr;

	void UpdateHudInfo();
	int8 UnitsShown = -1;              // (the units the hole box and wind box were last drawn in: 1 metric; -1 not yet)
	void UpdatePinTag();               // (the pin's yardage and height over the flag, each frame)
	void UpdateTargetTags();           // (the range's games: the yardage over each target, each frame)
	void UpdateBallTag();              // (where the ball is, when it lies in grass long enough to hide it)
	void UpdateMap();
	// the green's front and back on the line from the ball to the pin (the minimap's "Front · Pin · Back"),
	// worked out again when the ball or the pin moves
	FVector2D GreenFor = FVector2D(1e30, 1e30), GreenPinFor = FVector2D(1e30, 1e30);
	bool bGreenEdges = false;
	FVector2D GreenFront = FVector2D::ZeroVector, GreenBack = FVector2D::ZeroVector;
	TArray<FVector2D> GreenNearPin;    // (the green round the pin, sampled: the fallback when the line misses it)
	void UpdateGreenEdges(const FVector2D& Ball, const FVector2D& Pin);
	void UpdateWindBox();
	void FollowViewForWind();          // (each frame: the wind box's arrow turned again when the view turns)
	double ViewHeading() const;        // (the way the camera looks, as a course heading: radians, 0 north, + east)
	double WindDrawnFor = 1e9;         // (the view heading the arrow was last turned for)
	void ShowShotData(bool bWithResult);
	void PushSecond();                  // (the second screen's own parts given the round as kept, when it's changed)
	FString SecondStamp;
	void Banner(const FString& Title, const FString& Small, float Seconds = 3.f);
	void Toast(const FString& Text, float Seconds = 2.5f);
	void ShowScorecard(bool bShow);
};

// The course's look and the weather on the scene: a clear summer day as golf games show one (the
// OTG.Look.* console variables), the weather on the sky, the sun, the clouds and the fog; one Meridian
// Sky actor (the plugin) in place of the level's sun, sky, sky light, fog and clouds, driven from the
// round's weather and time of day (-oldsky on the command line: the level's own sky, as before); a
// storm's lightning; and the weather's sound (UOTGWeatherSound: rain, wind, thunder)
struct FOTGRoundScene
{
	AOTGRound* Round = nullptr;

	void ApplyLook();                   // (the course's colour and light: OTG.Look.* console variables)
	uint32 LookStampNow() const;        // (the look's settings, the hole and the hour, hashed: ApplyLook again when it changes)
	void ApplyWeatherToScene();
	bool EnsureSky();                   // (true: Ultra Dynamic Sky or the Meridian sky's in charge - spawned the first time)
	void ApplySky();                    // (the look and the weather on it: from ApplyLook and ApplyWeatherToScene)
	void UpdateStorm(float Dt);
	void ReleaseWeatherSound();         // (as the round ends: stopped, kept alive while the audio thread lets go)
	void AddReferencedObjects(FReferenceCollector& Collector);

	float BaseFogDensity = -1, BaseSun = -1, BaseCoverage = -1, BaseDensity = -1, BaseRayleigh = -1, BaseMie = -1, BaseSkyLight = -1;
	FLinearColor BaseSkyLum = FLinearColor(-1, -1, -1);   // (the sky's own brightness, greyed under cloud)
	TObjectPtr<UMaterialInstanceDynamic> CloudMat;
	TObjectPtr<UMaterialInstanceDynamic> OwnCloudMat;   // (M_Clouds)
	TObjectPtr<APostProcessVolume> LookVolume;
	float OrigSun = -1, OrigMie = -1, OrigRayleigh = -1, OrigFog = -1, OrigSky = -1;
	FRotator OrigSunRot = FRotator::ZeroRotator;
	FLinearColor OrigSunColour = FLinearColor::White;
	uint32 LookStamp = 0;
	TObjectPtr<AMeridianSkyActor> Sky;
	bool bSkyTried = false;
	TWeakObjectPtr<UExponentialHeightFogComponent> LevelFog;   // (kept: the level's haze, not Meridian's)
	FLinearColor OrigFogLight = FLinearColor(-1, -1, -1), OrigFogSkyScale = FLinearColor::White;   // (its own light, before rain greys it)
	TObjectPtr<UOTGWeatherSound> WxSound;
	TObjectPtr<UAudioComponent> WxAudio;
	float NextBolt = 5.f, BoltAge = 99.f, BoltNear = 0.f;
	float SkyNow = -1.f;   // (the sky light as the weather set it: a flash lifts it for a moment)
	// (the level's sun and sky light settings, kept when they go: the new sky costs what they did)
	bool bLevelDfShadows = false, bLevelRealTime = true;
	float LevelShadowDist = -1, LevelDfDist = -1;
	int32 LevelCascades = -1;
	// (what both skies do around the sky itself: the level's haze, the rain's tint, the exposure, the mist)
	void ApplySkyAround(double Mm, double RainHaze, float Storm, float Dim, float Over);
	void UpdatePassingClouds(float Dt);
	TWeakObjectPtr<class UDirectionalLightComponent> Daylight;
	TObjectPtr<UMaterialInstanceDynamic> PassingCloud;
	TObjectPtr<class UMaterialInterface> SkyFunction;
	FVector2D CloudOffset = FVector2D::ZeroVector;
	FVector2D CloudVelocity = FVector2D::ZeroVector;
	float SkyFade = 0.f, SkyDisabled = 1.f;
	bool bCloudTried = false;

	// Ultra Dynamic Sky (a Fab pack, sold separately - not in the repository): used in place of Meridian
	// when it's in Content/UltraDynamicSky, driven by its Blueprint variables' names (OTGSkyUds.cpp)
	bool EnsureUds();
	void ApplyUds();
	void UpdateUds(float Dt);
	TObjectPtr<AActor> Uds;          // (Ultra_Dynamic_Sky)
	TObjectPtr<AActor> UdsWeather;   // (Ultra_Dynamic_Weather: the clouds, fog, wind and lightning)
	FVector UdsWant = FVector::ZeroVector;   // (the hour, and the sun's yaw and height as they should be)
	float UdsCheckAt = -1.f;         // (seconds since the sun was last set, for the log; below 0: not counting)
	double UdsHour = -100.0, UdsNorth = -1000.0;   // (the hour and heading UDS last had: a change rebuilds its cache)
	float UdsWet = -1.f;             // (the wetness last given UDW)

	// The ground mist (the Mistwright plugin - OTGMist.cpp): a layer over the hole at dawn and dusk, in
	// fog and in rain, from ApplySky
	void ApplyMist();
	TWeakObjectPtr<AMistwrightVolume> MistVol;
	int32 MistHole = -1;            // (the hole its ground was laid for)
	const void* MistData = nullptr; // (and the course)
	bool bMistPools = false;        // concentrate clear morning mist in depressions
};

// Changing weather ("changing": showers come and go; live: fetched again every 15 minutes) - from one
// state to the next over a minute and a half, each held a few minutes
struct FOTGRoundChanging
{
	AOTGRound* Round = nullptr;

	void UpdateChanging(float Dt);
	void BlendTo(const FOTGWeather& Next, const FString& Say);

	FOTGWeather WxFrom, WxTo;
	float WxBlend = 1.f, WxHold = 0.f, WxRefresh = 0.f, WxApplyIn = 0.f;
	int32 WxStage = 0;
};

// The rain: its streaks round the camera, the far rain and the splashes on hard ground near the
// camera (far rain is the height fog's), and the ground getting wet and drying
struct FOTGRoundRain
{
	AOTGRound* Round = nullptr;

	void UpdateRain(float Dt);
	void UpdateRainFar(float Dt, double Mm);
	void UpdateWet(float Dt);
	void AddReferencedObjects(FReferenceCollector& Collector);

	TObjectPtr<UProceduralMeshComponent> RainMesh;
	TObjectPtr<UMaterialInstanceDynamic> RainMat;
	TArray<FVector> RainDrops;
	FVector RainCentre = FVector::ZeroVector;   // (where the camera was last frame)
	int32 RainVerts = 0;
	struct FSplash { FVector P; float Age = 0, Size = 1; };
	TArray<FSplash> Splashes;
	float SplashCarry = 0;
	int32 SplashVerts = 0;
	float Wet = -1.f;   // (0 dry .. 1 soaked: rises in rain, dries slowly; -1 until the round's weather is set)
	float Dew = 0.f;    // optical only, independent of rain and the ball's rolling resistance
};

// Rings on the water: a ball into water - a splash, then rings spreading over the surface, both by how
// fast and how steeply it went in (OTGSplash.h); and rain on the water - small rings where the drops land, more the harder it rains
struct FOTGRoundWaterFx
{
	AOTGRound* Round = nullptr;

	void AddRipple(const FVector& WorldAt, const FVector& Mps);   // (Mps: the ball's velocity going in, the level's axes)
	void NewFlight() { bIn = false; }                             // (a shot or a replay setting off)
	void Follow(const otg::ShotResult& Res, double T);            // (each frame of its flight: the splash the moment it meets the water, not once it's on the bed)
	void BallIn(const otg::ShotResult& Res);                      // (a shot that ended in the water: its splash, unless Follow has made it)
	bool EndsInWater(const otg::ShotResult& Res) const;
	bool Entry(const otg::ShotResult& Res, FVector& At, double& T) const;   // (where and when its path comes down through the surface; false: where it stopped)
	FVector PathMps(const otg::ShotResult& Res, double T) const;  // (the ball's velocity T seconds into a shot, the level's axes)
	void UpdateRipples(float Dt);
	void SpawnRainRings(float Dt);
	void AddReferencedObjects(FReferenceCollector& Collector);

	struct FRainRing { FVector P; float Age = 0; float Size = 1; float Width = 1; };
	struct FRipple { FVector P; float Age = 0; float Hollow = 25; float Strength = 2; float Turn = 0; TArray<FRainRing> Drops; TArray<float> Shore; };   // (Drops: the splash's, falling back - an Age below 0 is one still in the air; Shore: how far the water goes each way, cm - none: all water)
	TArray<FRipple> Ripples;
	bool bIn = false;   // (this flight's ball has made its splash)
	TObjectPtr<UNiagaraSystem> SplashFx;   // (NS_WaterSplash: make_splash.py)
	bool bSplashAsked = false;
	TArray<FRainRing> RainRings;
	float RainRingCarry = 0;
	TObjectPtr<UProceduralMeshComponent> RippleMesh;
	TObjectPtr<UMaterialInterface> RippleMat;
};

// The flag's cloth, rippling in the wind
struct FOTGRoundFlag
{
	AOTGRound* Round = nullptr;

	void UpdateFlag(float Dt);
	void AddReferencedObjects(FReferenceCollector& Collector);
	void AddCloth(const FVector& Top, const FVector& Down, double S, double PhaseOff, TArray<FVector>& V, TArray<FVector>& N, TArray<FVector2D>& UV, TArray<int32>& Tri) const;

	TObjectPtr<UProceduralMeshComponent> FlagCloth;
	TObjectPtr<UProceduralMeshComponent> OtherCloth;   // (every other hole's flag: AOTGRound::PlaceCourseMarks)
	TArray<FVector4> Others;                           // (their poles' tops, the level's cm, and W the wind's from, degrees)
	int32 OthersMade = 0;
	double FlagTime = 0;
	double FlagPhase = 0;   // (the flag's ripples, radians: added up a frame at a time)
	bool bFlagMade = false;
};

// The slope grid on the green (the G key; the web version's putting grid): lines draped over the
// green coloured by its slope with dots sliding downhill, or a heatmap of the green or the fairway too
// (the dots again on a putt). Nothing
// shows as a round starts; on a putt the grid does, unless the player picked otherwise (otg::prefs::PuttSlopes),
// till it's hit; the rest is the G key's
struct FOTGRoundSlopeGrid
{
	AOTGRound* Round = nullptr;

	void UpdateSlopeGrid(float Dt);
	void BuildSlopeGrid(bool bWhole);        // (over the whole green, or round the putt)
	void HideSlopeGrid();
	void ClearPutt();                        // (the grid and the dots)
	void BuildHeatmap(int32 Part);           // (0 the hole's green, 1 its fairway)
	void ShowHeat(int32 Parts);              // (0 none, 1 the green, 2 the fairway too: on the course and the minimaps)
	void ToggleSlopeGrid();                  // (G: the heatmap of the fairway and green, of the green, the grid where it can be seen, nothing)
	void SetShow(const FString& S);          // ("grid", "all", "heat" or "off", for putts on a putt, else for everywhere else)
	FString Wanted() const;                  // (what's to show where the ball is now)
	void Redraw() { GridFor = HeatFor = FVector::ZeroVector; }
	void AddReferencedObjects(FReferenceCollector& Collector);

	TObjectPtr<UProceduralMeshComponent> GridMesh;
	TObjectPtr<UInstancedStaticMeshComponent> GridDots;
	TArray<TObjectPtr<UMaterialInstanceDynamic>> GridMats;
	TObjectPtr<UProceduralMeshComponent> HeatMesh;
	TObjectPtr<UMaterialInstanceDynamic> HeatMat;
	struct FHeatPicture { TObjectPtr<class UTexture2D> Tex; double X0 = 0, Z1 = 0; FVector2D SizeM = FVector2D::ZeroVector; };
	FHeatPicture HeatPictures[2];            // (the same for the minimaps)
	bool HeatMade[2] = { false, false };
	int32 HeatShown = 0;                     // (as ShowHeat last had it)
	float StrengthShown = -1;
	int32 KeyShown = -1;                     // (the minimaps' key: 1 on, 0 off, -1 not told yet)
	FVector HeatFor = FVector::ZeroVector;   // (the pin it was made for)
	struct FGridDot { double X, Z, Dx, Dz, Pct, Phase; };
	TArray<FGridDot> Dots;
	double GridSpacing = 1.0;
	FString Show = TEXT("off");              // (as Wanted last had it)
	FString Away = TEXT("off");              // (what the G key has on off the green, and carried on to it)
	FString Putting;                         // (what it has on for putts; empty: not pressed on one yet)
	FVector GridFor = FVector::ZeroVector;   // (the ball and pin it was drawn for: drawn again if either moves)
};

// The driving range (otg::range, OTGRange.h): every shot's numbers in the range panel (SOTGRange.h)
// with the club's recent shots and averages, where they stopped, and a new ball on the mat
struct FOTGRoundRangeMode
{
	AOTGRound* Round = nullptr;

	double ClubCarryM() const;
	void RangeShotDone();
	void UpdateRange();
	void NewBall();
	void AddReferencedObjects(FReferenceCollector& Collector);

	TArray<FOTGRangeShot> RangeShots;
	TSharedPtr<SOTGRangePanel> RangePanel;
	TObjectPtr<AOTGRangeProps> RangeProps;
	TObjectPtr<UInstancedStaticMeshComponent> RangeDots;   // (where the club's last shots stopped)
	TObjectPtr<UMaterialInstanceDynamic> RangeDotMat;
	int32 RangeBalls = 0;

	// target practice, closest to the pin or long drive (FOTGTargetGame, OTGRange.h): the game, how it stands, the target green this shot
	// (an index into otg::range::Targets) and whether the next ball goes to a new one
	TOptional<FOTGTargetGame> Game;
	FOTGTargetScore Score;
	int32 TargetIdx = -1;
	bool bTargetDue = false;
	void StartGame();
	void NextTarget();
	void AimAtTarget();      // (the aim turned to the target and out to it)
	FString ScoreShot();     // (the shot just stopped scored: what to say about it)
	FString ScoreClosest();  // (closest to the pin's)
	FString ScoreLong();     // (long drive's)
	FString ScoreBocce();    // (golf bocce's)
	// knock-down: the structure, the ball flying past it (P: where it is now), whether and how it hit
	// this shot, and the blocks counted once they've settled (bNow: without waiting)
	TObjectPtr<AOTGKnockdown> Knock;
	bool bKnockPrev = false, bKnockHit = false, bKnockAir = false;
	FVector KnockPrev = FVector::ZeroVector;
	FVector2D KnockAt = FVector2D::ZeroVector;   // (the structure's middle, course metres)
	double KnockHitSpeed = 0, CountBy = 0, KnockPrevT = 0;
	FTimerHandle CountTimer;
	void FlyBy(const otg::V3& P);
	FString ScoreKnock();
	void CountKnock(bool bNow = false);
	// balloon pop, hoops, sink the boats: the targets, and this shot's points from them so far; exactly 21's scoring
	TObjectPtr<AOTGRangeTargets> Targets;
	int32 ShotPts = 0;
	FString ScoreTargets();
	FString ScoreTwentyOne();
	void RecordGame();   // (the game just over, kept in History: OTGGameHistory.h)
	int32 KnockClearAt() const { return FMath::Max(1, FMath::CeilToInt32(Score.Blocks * 0.85)); }   // (as good as all down: a few left standing don't hold it up)
	int32 PickTarget() const;   // (the target for the next shot, as the game picks them)
};

// The swing coach on the driving range (OTGRoundCoach.cpp; its numbers OTGCoach.h, its part of the
// range panel SOTGCoach.h): a bar at the top picks what it does -
//  - Coach: every shot read (face, path, strike), the club's shots looked at together, and the one
//    fault costing most shown with what's seen, why, and a cue to feel
//  - Drill: a drill for that fault (or any), ten balls a set each graded in or out of its window,
//    seven in moving the level up; the numbers every shot, fading as the level goes up, or held back
//    till the set's done
//  - Skills test: twelve balls, the club and target changed for each, scored out of 100 and kept
// - and asks Claude (the caddie's helper, lib/caddie.js as the coach) to explain the priority and give a
// drill, or to look at the swing: the camera's clip (OTGWebcam, the Mevo+'s) read for its tempo and
// its four pictures (address, top, impact, finish) sent along. The talk key on the range asks the
// coach. Progress (each session, drill levels, tests) is kept in Saved/Coach per player.
struct FOTGRoundCoach
{
	AOTGRound* Round = nullptr;
	enum class EMode : uint8 { Off, Coach, Drill, Test };
	enum class EFeedback : uint8 { Every, Fading, EndOfSet };

	bool On() const { return Mode != EMode::Off; }
	void Start();                        // (the range opened: the player's progress read, the bar up)
	void OnShot();                       // (a range shot just finished: RangeShotDone)
	void Tick(float Dt);
	void Stop();                         // (the range left: the session kept)
	void UpdateBar();
	TSharedPtr<class SWidget> Panel();   // (its part of the range panel: null when off)
	bool HideNumbers() const;            // (the last shot's numbers held back for the set)
	TSharedRef<class FJsonObject> Situation();   // (what Claude is told: the coach's numbers)
	void Explain();                      // (the bar's Ask the coach)
	void LookAtSwing();                  // (the bar's Look at my swing)
	void Heard(const FString& Answer) { Answer_ = Answer; Refresh(); }
	void SetMode(EMode M);
	void SetDrill(const FString& Id);
	void AddReferencedObjects(FReferenceCollector& Collector);

	EMode Mode = EMode::Off;
	EFeedback Feedback = EFeedback::Fading;
	TArray<otg::coach::FSwing> Swings;   // (this session's, every club)

private:
	void Refresh();                      // (the panel drawn again)
	void Load();
	FString Key() const;
	bool Lefty() const;
	TArray<otg::coach::FSwing> ClubSwings(const FString& Club) const;
	double BestMph(const FString& Club) const;
	double StockYd(const FString& Club) const;
	FString DefaultDrill() const;
	void DrillShot(const otg::coach::FSwing& S);
	void TestShot(const otg::coach::FSwing& S);
	void NextTestBall();
	void ReadClip();                     // (a new swing on camera: its tempo, worked out off the game thread)
	void Ask(const FString& Question, const TArray<FString>& Frames = TArray<FString>());

	bool bLoaded = false;
	otg::coach::FProgress Progress;
	otg::coach::FOnCourse Course;
	otg::caddie::FBag Bag;
	FString DrillId;
	TArray<int8> Marks;                  // (this set's balls)
	FString DrillNote, Answer_;
	TArray<FString> TestClubs;
	TArray<int32> TestPts;
	FString TestLine;
	// the camera
	int32 ClipSerial = 0;
	bool bReading = false;
	struct FLook
	{
		otg::coach::FTempo Tempo;
		TArray<TArray<uint8>> Jpegs;     // (address, top, impact, finish)
		TArray<TSharedPtr<struct FSlateBrush>> Brushes;
		TArray<TObjectPtr<class UTexture2D>> Textures;
		int32 Points = -1;               // (how good the shot was: the best today's kept)
		FString Club;
	};
	TSharedPtr<FLook> Look, Best;
	TArray<FString> LookFiles;           // (the last look's pictures on disk, for Claude)
	bool bAskLook = false;               // (Look at my swing pressed before the clip was read)
	TArray<FString> SendFrames;          // (pictures for the next question: Situation takes them)
	double ClipCheck = 0;
	void MakeBrushes(FLook& L);
};

// An online game (UOTGNetSubsystem, OTGNetSubsystem.h): the players at the other computers, a side
// each. Taking turns, every game plays the same round: the shot of whoever's turn it is comes to all
// of them and flies on each from the same start with the same wind and the same luck (its random
// numbers seeded), and the hitter's game says where it finished. Everyone at once: your ball is
// yours to play whenever you're ready; the others' balls fly as their shots come in, each with its
// own tracer; and nobody goes on to the next hole until everyone has finished this one (someone
// who leaves counts as picked up). The host's weather is everyone's.
struct FOTGRoundNet
{
	AOTGRound* Round = nullptr;

	// (setting up: true for an online round - the players and the game from the online game's)
	bool Begin(FOTGRoundSetup& Setup, TArray<FOTGGamePlayer>& Players);
	void AfterSetup();
	void OnStartHole();
	void Tick(float Dt);
	void AddReferencedObjects(FReferenceCollector& Collector);

	bool MayHit() const;                    // (this computer's player may hit now)
	bool IsLocalSide(int32 Side) const { return !bOn || Side == LocalSide; }
	FString SideName(int32 Side) const;
	bool HoldFinish() const;                // (taking turns: the hitter's game hasn't said where it finished yet)
	bool AllDone();                         // (everyone at once: everyone's finished the hole)
	FString WaitingFor() const;
	bool FollowsWeather() const { return bOn && !bHost; }

	// what this computer's player did
	void SendShot(const struct FOTGShot& Shot, const otg::Shot& Play, const otg::ShotOptions& O, double FxSpeed, double FxSpin, int32 Seed);
	void SendUpdate(const otg::Shot& Play, int32 Seed);
	void SendRest();
	// (FinNote set: the hole finished from the menu - taking turns, the others score it as this game did)
	void SendHoled(int32 Strokes, bool bPicked, const FString& FinNote = FString());
	// (taking turns: a click on a player's name - this computer's player up: their turn now, the others
	// told; else the game of whoever's up asked to hand it over, so it happens in step with their shots)
	void AskTurn(int32 Side);
	void ClearWaiting() { Waiting.Reset(); PendingRest.Reset(); bRemoteShot = false; }   // (going to another hole: what was waiting is done with)
	void ApplyRest();                       // (taking turns: the hitter's word on where it finished)

	bool bOn = false, bTogether = false, bHost = false;
	int32 LocalSide = 0;
	TArray<int32> PlayerOfSide;             // (the online player's id, for each side)
	bool bRemoteShot = false;               // (taking turns: the shot in the air is another computer's)
	bool bWaiting = false;                  // (everyone at once: holed out, the others still playing)
	int32 ShotSeed = 0;
	double Boost = 0;                       // (this computer's club boost, percent, as the others accepted it)
	bool bAnyBoost = false;                 // (anyone in the game has club boost on: the round is marked boosted)

private:
	int32 SideOf(int32 PlayerId) const;
	bool Connected(int32 Side) const;
	void ApplyWeather(const TSharedPtr<FJsonObject>& M);
	void SendWeather();
	// (taking turns) / (everyone at once): a message dealt with now (true), or left waiting
	bool TakeTurns(const TSharedPtr<FJsonObject>& M, int32 Side, const FString& K, int32 Hole);
	bool TakeTogether(const TSharedPtr<FJsonObject>& M, int32 Side, const FString& K, int32 Hole);
	void PlaceOthers();

	TArray<TSharedPtr<FJsonObject>> Waiting;
	TSharedPtr<FJsonObject> PendingRest;
	// (everyone at once: each side's ball in the air, and its tracer)
	struct FFlight
	{
		otg::ShotResult Res;
		otg::ShotOptions Opts;
		otg::V3 From;
		double T = 0, FxSpeed = 1, FxSpin = 1;
		bool bFlying = false;
		TSharedPtr<FJsonObject> Rest;
	};
	TArray<FFlight> Flights;
	TArray<TObjectPtr<UOTGShotTracerComponent>> Tracers;
	double WxAt = 0;
	FString WxSent;
	// (testing, -netbot: a test shot whenever it's this computer's player's to hit)
	bool bBot = false;
	double BotIn = 2;
};

// The caddie (OTGRoundCaddie.cpp; the numbers: otg::caddie, OTGCaddie.h): the club for the shot in
// front of the player, from what they hit each club (their bag, from the rounds kept) and how they're
// hitting it today. Each club's usual strike is flown by the game's own physics from where the ball
// lies - its lie, the hole's wind (no gust), the air and the ground between here and the target, no
// trees - and the club picked is the one that finishes nearest the pin (not in water or out of
// bounds; a bunker counts against it). Out of reach: the longest club that stays in play (the driver
// only off a tee; from a par 4 or 5's tee, along the hole's first aim point). Closer than the
// shortest club's full swing: a part swing with it, sized to finish at the pin. With it: what the
// shot "plays" (the stock distance it's worth, and how much of that is the wind, the lie, and the
// slope and air), and where to aim to allow for the wind and the player's own shape. Shown in the
// HUD's hole box, and the club the round picks by itself (AutoClub) while the player hasn't picked
// one. Not on the green, the range or the putt-putt, nor for another computer's player. Settings >
// Caddie turns it off (otg::prefs::Caddie); OTG.Caddie logs the bag and the advice.
struct FOTGCaddieAdvice
{
	enum class EKind : uint8 { Approach, Long, Pitch };
	bool bOn = false;
	EKind Kind = EKind::Approach;
	FString Club, Other;         // (the pick's code; another that would do nearly as well, or empty)
	FString Skipped;             // (Long: a longer club passed over, and why - "Driver: reaches the water")
	double TargetM = 0;          // (to the pin)
	double PlaysM = 0;           // (Approach: the stock distance the shot's worth)
	double WindM = 0, LieM = 0, StanceM = 0, GroundM = 0;   // (... its parts: + plays longer; StanceM the slope the ball sits on)
	double CarryM = 0, TotalM = 0;   // (the pick as it's expected to fly from here)
	double AimM = 0;             // (aim this far right of the target, - left, to finish on it)
	double Power = 1;            // (Pitch: the share of a full swing's ball speed)
	FString Stance;              // (what that slope does to the pick - "Ball above your feet: starts 2 degrees left ...", or empty)
	FString Line1, Line2;        // (the HUD's)
	// every club flown from the ball (the caddie's answers to "what about the 6 iron?")
	struct FTry { FString Club; double CarryM = 0, TotalM = 0, AlongM = 0, OfflineM = 0; FString Bad; bool bSand = false; };
	TArray<FTry> Tries;
};

struct FOTGRoundCaddie
{
	AOTGRound* Round = nullptr;

	bool Wanted() const;                 // (a shot the caddie advises on)
	const FOTGCaddieAdvice& Advise();    // (worked out again only when what it depends on has changed)
	void Landing(struct FOTGMapState& Map);
	// Auto-aim (otg::prefs::CaddieAim): where to aim the club in hand so that it finishes where it should,
	// as this player hits it, in this wind and from this lie. Aimed is it, while the aim is the caddie's
	struct FAimed
	{
		bool bOn = false;
		FString Club;
		double Heading = 0, DistM = 0;   // (the aim: that way, as far out as the club carries)
		double SideM = 0;                // (the aim, right of where it should land; - left)
		FVector2D Land = FVector2D::ZeroVector;
	};
	bool Aim();                          // (Aimed worked out; false, and off, when there's no aim to give)
	void AimOff();                       // (the player aims it themself)
	FAimed Aimed;
	void Report();                       // (OTG.Caddie: the bag, today's form and the advice, in the log)
	// (the shot in front of the player as the talking caddie is told it: OTGRoundCaddieTalk.cpp)
	TSharedRef<class FJsonObject> Situation();

	FOTGCaddieAdvice Advice;
	otg::caddie::FBag Bag;
	otg::caddie::FForm Form;

private:
	bool Here() const;                   // (a full shot of this computer's player on a course)
	FString HitterKey() const;
	void UpdateBag(const FString& Key);  // (their bag and today's form: again after every shot kept)
	void Work(const FString& Key);
	void Write();                        // (Advice's lines)
	otg::ShotResult Predict(const otg::caddie::FClub& C, double Power, double Heading, bool bWind, bool bLie, bool bStance, bool bTrees = false) const;
	FString Stamp, BagStamp, LandingStamp;
	TArray<FVector2D> Outline;
	bool bExposed = false;
};

// The caddie spoken to (OTGRoundCaddieTalk.cpp): a question - typed (OTG.Caddie.Ask), said while the
// talk key is held (C), or said after "Hey Caddie" with Settings > Caddie's listening on - sent with
// the shot's situation to the course helper (lib/caddie.js), which has Claude put the caddie's numbers
// into words; the answer is shown under the caddie's lines and spoken. Listening and speaking are the
// helper's too, on this computer (Whisper, Kokoro), when their packages are installed: without them
// the caddie is typed to and answers in text; without Claude's credentials it answers in the game's
// own plain words. The microphone is open only while the key is held, or all round with "Hey Caddie"
// on - then each thing said is written out by the helper and dropped unless it began with the phrase.
struct FOTGRoundCaddieTalk
{
	AOTGRound* Round = nullptr;
	void AddReferencedObjects(FReferenceCollector& Collector);

	void Ask(const FString& Question) { AskAbout(Question, false); }   // (the answer on the HUD, and spoken)
	void ShotReady();                    // (each shot ready: its thoughts asked for at once, if wanted unasked)
	void Key(bool bDown);                // (the talk key: listening while it's held)
	void Tick(float Dt);
	void Stop();                         // (the round ending: the microphone closed)
	void Warm();                         // (the helper readies what will answer: its voice, the local model)
	void Hush();                         // (the voice turned off: what it's saying stopped, the answer stays up)
	bool Speaking() const { return SpeakUntil > 0 || bSaying || SayQueue.Num() > 0; }   // (its voice in the room, or about to be)
	bool Listening() const { return bKey || bBusy; }                                      // (the player talking to it, or just has)
	TArray<TPair<FString, FString>> Voices;   // (the voices there are to pick from - id, name - once the helper's said)

private:
	void Check();                        // (what the helper can do: asked once)
	void AskAbout(const FString& Question, bool bAuto);
	void Answer(const FString& Text, bool bAuto);   // (shown, and spoken)
	void Listen(float Dt);
	void Send(bool bDirect);             // (what was just said, to be written out)
	void Speak(const FString& Text, bool bWait = false);   // (bWait: after the commentators, if they're talking)
	void SayNext();                      // (the next sentence of what's being said, to the helper)
	void Show();
	void Tell(const FString& What, double Seconds = 6);

	TSharedPtr<struct FOTGCaddieMic> Mic;
	TObjectPtr<class USoundWaveProcedural> Wave;
	TObjectPtr<class UAudioComponent> Sound;
	FString Heard, Said, Note;           // (the HUD's: the question, the answer, a word on what it's doing)
	double ShowUntil = 0, SpeakUntil = 0, ArmedUntil = 0;
	TArray<FString> SayQueue;            // (the answer's sentences still to be made into speech)
	int32 SayGen = 0;                    // (which answer: a sentence come back for an older one is dropped)
	bool bSaying = false;                // (a sentence with the helper now)
	double SayAsked = 0;                 // (when the answer was given to be spoken: the log's wait)
	bool bKey = false, bBusy = false;
	int32 Checked = 0;                   // (0 not asked, 1 asking, 2 known)
	bool bCanHear = false, bCanSay = false, bToldNoHear = false;
	bool bVoiceReady = false;           // (its voice loaded in the helper: the first time, a download)
	int32 Sent = 0;
	int32 AutoGen = 0;                   // (which shot's unasked thoughts: an answer for an older one is dropped)
	FString AutoHeld;                    // (... come back during the hole's flyover: given when it ends)
	FString SpeakHeld;                   // (unasked thoughts to say once the commentators have finished)
};

// The commentators (OTGRoundCommentary.cpp): a hole starting, a shot struck, a ball holed - told to the
// helper (lib/commentary.js), whose lines are made into speech while the ball's in the air and said on
// time: at once, a second into the flight, or as the ball stops. One voice or two, in a mood, every shot
// or the highlights (otg::prefs::Commentary...). They and the caddie take turns.
struct FOTGRoundCommentary
{
	AOTGRound* Round = nullptr;
	void AddReferencedObjects(FReferenceCollector& Collector);

	void Highlight(const FOTGShotRecord& Shot, bool bFirst);
	void HoleStart(double LengthM);      // (the hole introduced)
	void ShotStruck();                   // (the shot's lines asked for: where it's heading, what came of it)
	void Holed(int32 Strokes);           // (the score called)
	void RangeBall(const FString& Kind, const FString& Say, bool bOver, bool bNewBest);   // (a ball in one of the range's games, as it stops)
	void Tick(float Dt);
	void Hush();                         // (stopped, and what was to come dropped)
	bool Speaking() const;               // (a commentator's voice in the room now)
	bool Busy() const;                   // (... or lines still to say)

private:
	enum class EWhen : uint8 { Now, Flight, Rest };
	struct FLine
	{
		FString Text, Voice, File;       // (File: its speech, once made)
		EWhen When = EWhen::Now;
		double Since = 0;                // (when it was asked for)
		int32 AskId = 0, Who = 0;        // (which shot's or hole's; the lead 0 or the analyst 1)
		int32 Excite = 0;                // (0 level, 1 up, 2 a big moment: a touch higher and louder)
		float Speed = 1.f;               // (how quick the voice says it)
		float Gap = 0.4f;                // (seconds after the line before's last word: a quick reply, or a beat - under 0, cutting in on it)
		float Under = 0;                 // (over 0: a word said beneath the line before, this far through it, without taking the turn)
		bool bExchange = false;          // (a turn of a written exchange: a model's line never takes its place)
		bool bTail = false;              // (what's said back to the lead's call: a model's words may stand in for it)
		bool bWhole = false;             // (Claude's likely to write the lead's call too: worth a moment's wait)
		bool bWritten = false;           // (a model's own)
		bool bFailed = false;
	};
	// (the crowd's reaction: a clip played under the commentators on its moment - lib/commentary.js crowdFor)
	struct FCrowd
	{
		FString File;
		EWhen When = EWhen::Now;
		double Delay = 0, Since = 0;     // (seconds after its moment; when it was asked for)
		float Volume = 0.5f;
	};
	bool Wanted() const;
	void Ask(const TCHAR* What, const TSharedRef<class FJsonObject>& Facts, int32 Id = 0);   // (Id: its talk's been asked for already)
	void AskTalk(const TCHAR* What, const TSharedRef<class FJsonObject>& Body, int32 Id, double WaitMs);   // (what a model writes to say instead)
	void TalkIn(int32 Id);               // (it's here, and the stock lines it stands in for)
	bool Held(const FLine& L, double Now) const;   // (a stock line not made yet: a model's may be here in time)
	TSharedRef<class FJsonObject> Telling(const TCHAR* What, const TSharedRef<class FJsonObject>& Facts, int32 Id) const;
	TSharedRef<class FJsonObject> HoledFacts(int32 Strokes) const;
	static bool ReadLine(const TSharedPtr<class FJsonValue>& V, FLine& Out);
	void DropTalk();                     // (nothing written is waited for any more)
	void MakeNext();
	void Play(const FLine& L);
	void PlayCrowd(const FCrowd& C);
	void FlyShot(const TSharedRef<class FJsonObject>& Facts, double FakeAir = -1);   // (a shot's lines asked for; FakeAir: -commentarytest's, "in the air" that long)
	void RunTest(double Now);            // (-commentarytest: a hole's worth of made-up calls, to hear without hitting a ball)
	int32 TestStep = -1;                 // (-1 not started, -2 over)
	double TestT0 = 0, FakeStopAt = 0;
	bool bTesting = false;

	TArray<FLine> Lines;                 // (still to say, in order)
	TObjectPtr<class USoundWaveProcedural> Wave;
	TObjectPtr<class UAudioComponent> Sound;
	TObjectPtr<class USoundWaveProcedural> PrevWave;   // (the line before, left to finish: the other voice may start over its last words)
	TObjectPtr<class UAudioComponent> PrevSound;
	double PrevUntil = 0;
	TObjectPtr<class USoundWaveProcedural> UnderWave;  // (the other one's word beneath a line: "Oh no.")
	TObjectPtr<class UAudioComponent> UnderSound;
	double UnderUntil = 0;
	int32 UnderWho = -1;
	TArray<FCrowd> Crowd;                // (reactions still to come)
	TObjectPtr<class USoundWaveProcedural> CrowdWave;
	TObjectPtr<class UAudioComponent> CrowdSound;
	double CrowdUntil = 0;
	int32 Event = 0;                     // (which shot or hole: lines come back for an older one are dropped)
	int32 Asking = 0;                    // (scripts asked for and not yet back)
	int32 ScoreId = 0;                   // (the last ball holed: its score's still said if the next hole starts first)
	int32 WelcomeId = 0;                 // (the round's first introduction: the voices may still be loading, so it may come late)
	int32 AskSeq = 0, LastPlayedAsk = 0; // (each thing asked about numbered; whose line was last said)
	EWhen LastPlayedWhen = EWhen::Now;   // (and which moment's it was)
	bool bLastTail = false;
	int32 LastWho = -1;                  // (who said it: only the other one can cut in on it)
	double LastSecs = 0, LineStart = 0;  // (how long it was, and when it began)
	double MakeRate = 0.06, MakeStart = 0, MakeUntil = 0;   // (the voice's own pace, seconds a letter, as it's been; and when it should be done with the line it has)
	double WaitSince = 0;                // (a line ready to say, waiting a moment for its answer to be)
	double MakeTime(const FString& Text) const { return 0.3 + MakeRate * Text.Len(); }
	bool Fits(const FLine& New, int32 Id, double Slack) const;   // (a written line: could it be made by the time it's to be said)
	TSet<int32> TalkWaiting, ScriptsIn;  // (asks whose written talk is still to come; whose stock lines are here)
	TMap<int32, TSharedPtr<class FJsonObject>> Talks;   // (written talk here before its moment)
	int32 HolingId = 0, HolingStrokes = 0;   // (a ball that's going in: the score's talk, asked for as it's struck)
	bool bMaking = false;                // (a line with the helper's voice now)
	bool bFlying = false, bStopped = false;
	double ShotAt = 0, StoppedAt = 0, PlayUntil = 0;
};

// The last shot watched again (V, or the replay bar's buttons): the ball flown along its path once
// more, the tracer and the flight camera as the first time, at full speed, half or a quarter - and
// then saved if the player wants it (OTGShotRecord.h: a kilobyte or so). Nothing of the round changes:
// whatever was going on (waiting to hit, the hole just finished) waits, then goes on as it was.
// Watching a saved shot from the main menu is the same, in a round of its own that plays nothing
// else: on its course, hole, tees and pin, in its weather (UOTGCourseSubsystem::PendingReplay).
struct FOTGRoundReplay
{
	AOTGRound* Round = nullptr;

	TOptional<FOTGShotRecord> Last;     // (the last shot played here, as it would be saved)
	// every shot of this round, kept to watch again from the replays list (H) - and the file each
	// was saved to (empty: not saved)
	TArray<FOTGShotRecord> RoundShots;
	TArray<FString> RoundSaved;
	bool bOn = false;                   // (playing now)
	bool bPaused = false;               // (held where it is: the bar's Pause)
	bool bWatch = false;                // (shots watched from the menu: the round plays only replays)
	FOTGShotRecord Playing;             // (what's playing)
	int32 PlayingRound = -1;            // (... one of RoundShots: which)
	FString PlayingFile;                // (... a saved shot: its file)
	double Speed = 1.0;                 // (1, 0.5, 0.25)

	double InstantIn = -1;
	bool bInstant = false;
	void Record();                      // (a shot just finished: kept as Last, and in RoundShots)
	bool CanReplay(FString* Why = nullptr) const;   // (the last shot, V)
	bool CanPlay(FString* Why = nullptr) const;     // (any shot: the list's)
	void Start(const FOTGShotRecord& R);
	void StartLast();                   // (V)
	void Play(const FOTGShotRecord& R, int32 RoundIdx, const FString& File);   // (one picked from the list)
	void Again();                       // (what played, from the start)
	void SetSpeed(double S);
	void TogglePause();
	void Skip();                        // (Enter while it plays: to where it stops)
	void Stop();                        // (put away at once: a new shot coming)
	void Finished();                    // (the ball's stopped: the bar)
	void BackToRound();                 // (the bar's "Back to the round": everything put away)
	void SaveLast();
	void SavePlaying();
	void ShowBar();
	double Dt(double Dt) const { return bOn ? (bPaused ? 0.0 : Dt * Speed) : Dt; }
	bool BlocksShots(FString* Why) const;   // (shared with everyone: no shots till it's done)

	// the replays list (H): this round's shots, the ones saved on this course, or every shot of the
	// past rounds played here (from their history files) - picked from its Show dropdown, the saved
	// and past ones narrowed to a date range, and the past ones to one round
	void ToggleList();
	void ShowList();
	enum class EListView : uint8 { Round, Saved, Past };
	EListView ListView = EListView::Round;
	FString ListRange = TEXT("all");    // (all, today, 7, 30, 90, 365: days back)
	FString ListRound;                  // (Past: one round's history file; empty, every round in the range)
	FString ListPlayer;                 // (Round, Past: one player's shots; empty, everyone's)

	// ---- watching shots one after another (the list's "Watch all in order", or a shot's "From
	// here"): each played as a replay, the bar's Back and Next (Enter: the next) going through them,
	// and - Play on by itself - the next starting a moment after each ends
	void PlayQueue(TArray<FOTGShotRecord>&& Shots, int32 From, const FString& Name);
	void QueueStep(int32 By);           // (-1 back, +1 next)
	void LeaveQueue();                  // (done with them: back to the round as it was)
	bool InQueue() const { return Queue.IsValidIndex(QueueAt); }
	bool bQueueAuto = true;
	TArray<FOTGShotRecord> Queue;
	TArray<FString> QueueSaved;         // (each one's file, saved from the bar: empty, not)
	int32 QueueAt = -1;
	FString QueueName;                  // ("6 Dec 2026, 17:06 · 2 holes", "This round"...)
	double QueueNextIn = -1;            // (Play on by itself: the next in this long)

	// watching a shot from the menu: set up as the round starts, and played once it's shown - one of a
	// run: its round's shots (RoundFile, its history file, and ShotIdx in it) or, with none, the ones
	// saved on this course - Back and Next go through them, and the list (H) has every other
	bool BeginWatch(const FString& Path, const FString& RoundFile = FString(), int32 ShotIdx = -1, bool bAll = false);
	void SetScene(const FOTGShotRecord& Rec);   // (bWatch: the hole, the pin and the weather as they were for it)
	void SaveQueued();                  // (the one of the run that's playing, or just has)
	void Tick(float Dt);
	double WatchIn = -1;

	// ---- online: a replay shown to everyone. The one who asks (Leading) waits for every other
	// player's yes - one no, or no answer in time, and nobody watches - then controls it: the others
	// (Following) see the same, kept in step (its time, speed and pause sent twice a second)
	enum class EShare : uint8 { None, Asking, Leading, Answered, Following };
	EShare Share = EShare::None;
	void Ask(const FOTGShotRecord& R, int32 RoundIdx, const FString& File);
	void OnNet(const TSharedPtr<class FJsonObject>& M);
	bool IsFollowing() const { return Share == EShare::Following || Share == EShare::Answered; }
	void EndShare(const FString& Why);  // (over for everyone; Why told to them all)

private:
	void SendNet(const TCHAR* Kind, TFunction<void(class FJsonObject&)> Fill = nullptr) const;
	void SendSync() const;
	void AnswerAsk(bool bYes);
	FString PlayerName(int32 Id) const;
	int32 ShareId = 0, LeaderId = 0;
	TSet<int32> Wanted, Said;           // (Asking: whose yes it waits for, and who's said it)
	double AskLeft = 0, SyncIn = 0;
	FOTGShotRecord Asked;               // (what's asked about, or will play)
	int32 AskedRound = -1;
	FString AskedFile;
	bool bListOpen = false, bListPaused = false;   // (bListPaused: watching from the menu, the replay held while the list's up)
	// (what was going on, put aside while it plays)
	otg::ShotResult KeptRes;
	bool bKeptHasRes = false, bKeptCarry = false, bKeptScorecard = false;
	uint8 KeptPhase = 0;
	double KeptTimer = 0, KeptAnimT = 0;
	bool bKeptAim = false;
	FOTGShot KeptShot;
	otg::V3 KeptBall;
	double KeptHeading = 0;
	uint8 KeptLie = 0;
};

// The flyover (OTGRoundFlyover.cpp): as a hole starts (Settings: otg::prefs::HoleIntro), the camera
// flies from behind the tee down the hole - along the tee, its aim points and the green - to look at
// the flag from in front of the green, then cuts to the ball. Enter skips it; a shot coming in ends it.
// A course can have its own for any hole, made in the course designer's Flyover tab: views picked in
// the free view, flown through in order in the seconds chosen - kept in the course's folder
// (flyover.json, beside its other designer files; a course from a pack: Saved/Flyovers/<id>.json)
struct FOTGFlyKey
{
	FVector At = FVector::ZeroVector, Look = FVector::ZeroVector;   // (course metres: x, height, z)
};
struct FOTGFlyPath
{
	TArray<FOTGFlyKey> Keys;
	double Seconds = 8;
};
struct FOTGRoundFlyover
{
	AOTGRound* Round = nullptr;

	bool Start();                       // (the hole's flyover from its start: false - none to fly)
	void Stop(bool bToBall);            // (bToBall: the view behind the ball, at once)
	bool Tick(float Dt);                // (the camera placed: true while it flies)
	bool bOn = false;
	double T = 0, Duration = 0;

	// the course's own flyovers, by hole number
	TMap<int32, FOTGFlyPath> Custom;
	bool bLoaded = false;
	void Load();
	bool Save(FString& Where) const;
	FString FilePath(bool bForSaving) const;
	const FOTGFlyPath* CustomFor(int32 HoleNumber) const;

	// the designer's Flyover tab (made here: the round knows the hole and the camera)
	TSharedRef<class SWidget> DesignerPanel();
	void RefreshDesigner();
	void AddView();                     // (where the camera is now, looking where it looks)
	bool bDirty = false;
	FString Note;

private:
	void BuildAuto();
	void BuildCustom(const FOTGFlyPath& P);
	void Finish();                      // (the samples' distances along, after a build)
	void Sample(double U, FVector& Pos, FVector& Look) const;   // (U 0..1 along: the level's cm)
	TArray<FVector> Pos, LookAt;        // (the path's points: the level's cm)
	TArray<double> Along;               // (each point's distance along, cm)
	double HoldS = 1.4;                 // (at the end, looking at the flag, before the cut)
	FVector EndLook = FVector::ZeroVector;
	TSharedPtr<class SBox> PanelBox;
};

// Online, going to another hole - the next, skipping this one, or one picked - only once everyone says
// yes (OTGRoundMenu.cpp; messages hv_ask, hv_ans, hv_go, hv_end): whoever asks waits for the others'
// answers, then everyone goes together
struct FOTGRoundHoleVote
{
	AOTGRound* Round = nullptr;

	void Ask(int32 ToHole);             // (a hole index; offline: straight there)
	void Answer(bool bYes);
	void Cancel(const FString& Why);
	void OnNet(const TSharedPtr<FJsonObject>& M);
	void Tick(float Dt);
	bool IsAsking() const { return State == EState::Asking; }
	FString Waiting() const;

	enum class EState : uint8 { None, Asking, Asked, Answered };
	EState State = EState::None;
	int32 VoteId = 0, To = -1, AskerId = -1;
	double Left = 0;
	TSet<int32> Wanted, Said;
private:
	void Send(const TCHAR* Kind, TFunction<void(FJsonObject&)> Fill = nullptr);
	FString PlayerName(int32 Id) const;
	void Show();
};
