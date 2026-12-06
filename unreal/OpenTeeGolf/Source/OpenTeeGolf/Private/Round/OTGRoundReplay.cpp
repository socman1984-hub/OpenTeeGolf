// The round's replays (see FOTGRoundReplay in OTGRoundParts.h): the last shot watched again, saved,
// and a saved shot watched from the main menu.

#include "Round/OTGRound.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/OTGUnits.h"
#include "App/OTGKeys.h"
#include "App/OTGPrefs.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

namespace
{
	FString ReplaySpeedName(double S) { return S >= 0.99 ? FString(TEXT("full speed")) : S >= 0.49 ? FString(TEXT("half speed")) : FString(TEXT("quarter speed")); }
	FString ReplaySizeText(int64 Bytes) { return Bytes < 1024 ? FString::Printf(TEXT("%lld bytes"), Bytes) : FString::Printf(TEXT("%.1f KB"), Bytes / 1024.0); }
}

void FOTGRoundReplay::Record()
{
	AOTGRound* R = Round;
	if (!R->Data || !R->bHasRes || bOn || bWatch) return;
	FOTGShotRecord S;
	S.CourseId = R->Data->CourseId;
	S.CourseName = R->bMini ? FString(TEXT("Putt-putt")) : !R->Data->CourseName.IsEmpty() ? R->Data->CourseName : R->Data->CourseId.Replace(TEXT("_"), TEXT(" "));
	S.Player = R->Turns.Game && !R->Turns.Game->Single() ? R->Turns.Game->SideLabel(R->Turns.SideIdx) : FString();
	S.Club = Clubs[ClubIndex(R->Club)].Name;
	S.Lie = SurfaceDisplay(R->Lie);
	S.Tee = R->TeeName;
	S.Pin = R->PinName;
	S.Hole = R->Hole().Number;
	S.Par = R->Hole().Par;
	S.Stroke = R->Strokes;
	S.When = FDateTime::Now();
	S.Shot = R->LastShot;
	S.bPutt = R->Lie == otg::Surface::Green;
	const FOTGWeather& W = R->Weather;
	S.WeatherKey = W.bLive ? FString(TEXT("live")) : W.Key;
	S.WeatherLabel = W.Label;
	S.WindMph = W.WindMph;
	S.GustMph = W.GustMph;
	S.WindFromDeg = R->LastOpts.windFromDeg;
	S.TempC = W.TempC;
	S.Humidity = W.Humidity;
	S.Cloud = W.Cloud;
	S.RainMm = W.RainMm;
	S.Fog = W.Fog;
	S.SunHour = R->SunHour;
	S.Heading = R->Heading;
	S.SetPath(R->Res, R->PrevBall);
	Last = MoveTemp(S);
	SavedPath.Reset();
	UE_LOG(LogOTGRound, Display, TEXT("Replay kept: %d of %d path points, %s saved"), Last->Points.Num(), int32(R->Res.points.size()), *ReplaySizeText(otg::shots::Encode(*Last).Num()));
}

bool FOTGRoundReplay::CanReplay(FString* Why) const
{
	const AOTGRound* R = Round;
	auto No = [Why](const TCHAR* S) { if (Why) *Why = S; return false; };
	if (bOn) return No(TEXT("Already playing"));
	if (bWatch) return true;
	if (R->bRange) return No(TEXT("No replays at the driving range"));
	if (R->Online.bOn) return No(TEXT("No replays in an online game"));
	if (R->bPaused) return No(TEXT("Paused"));
	if (!Last) return No(TEXT("No shot to replay yet"));
	if (R->Phase == AOTGRound::EPhase::Flying) return No(TEXT("The ball's still moving"));
	if (!R->Data->Holes.IsValidIndex(R->HoleIndex) || Last->Hole != R->Hole().Number) return No(TEXT("The last shot was on another hole"));
	return true;
}

void FOTGRoundReplay::StartLast()
{
	FString Why;
	if (!CanReplay(&Why)) { Round->HudView.Toast(Why, 2.f); return; }
	Start(bWatch ? Playing : *Last);
}

void FOTGRoundReplay::Start(const FOTGShotRecord& Rec)
{
	AOTGRound* R = Round;
	if (bOn || !Rec.IsValid()) return;
	// what was going on, put aside (back as it was when it's over: Finished)
	KeptPhase = uint8(R->Phase);
	KeptTimer = R->PhaseTimer;
	KeptAnimT = R->AnimT;
	KeptRes = R->Res;
	bKeptHasRes = R->bHasRes;
	bKeptCarry = R->bCarryShown;
	bKeptScorecard = R->bScorecard;
	bKeptAim = R->AimMesh && R->AimMesh->GetVisibleFlag();
	KeptShot = R->LastShot;
	KeptBall = R->Ball;
	KeptHeading = R->Heading;
	KeptLie = uint8(R->Lie);
	Playing = Rec;
	bOn = true;
	if (R->Hud)
	{
		R->Hud->HideReplayBar();
		R->Hud->HideChoice();
	}
	if (R->bScorecard) R->HudView.ShowScorecard(false);
	// the ball back where it was hit, the camera behind it as it was then...
	const FVector3f S = Rec.Start();
	R->Ball = otg::V3{ S.X, S.Y, S.Z };
	R->Heading = Rec.Heading;
	R->Lie = Rec.bPutt ? otg::Surface::Green : otg::Surface::Fairway;
	R->PlaceBall(R->Ball);
	if (!R->Camera.bFreeView) R->Camera.AddressView(true);
	// ...and flown again along its path, as the first time (OTGRound.cpp Tick: the ball, the tracer, the camera)
	R->Res = Rec.ToResult();
	R->bHasRes = true;
	R->LastShot = Rec.Shot;
	R->Phase = AOTGRound::EPhase::Flying;
	R->AnimT = -0.5;   // (a moment behind the ball first: it waits on its first point)
	R->bCarryShown = false;
	R->BlendT0 = -1;
	R->Camera.ShotFrom = R->World(R->Ball);
	R->Camera.FlightTopZ = R->Camera.ShotFrom.Z;
	R->Camera.PinLean = 0;
	R->Camera.bChasing = false;
	R->Camera.ChaseDir = FVector::ZeroVector;
	R->Camera.ApexAt = -1;
	R->Camera.ChaseSide = 0;
	R->Camera.ChaseSideSign = 0;
	R->ClearTracer();
	if (R->AimMesh) R->AimMesh->SetVisibility(false);
	R->HudView.ShowShotData(false);
	if (R->Hud) R->Hud->SetReplayTag(true, Rec.Describe() + (Speed < 0.99 ? TEXT("  ·  ") + ReplaySpeedName(Speed) : FString()));
}

void FOTGRoundReplay::Finished()
{
	if (!bOn) return;
	bOn = false;
	AOTGRound* R = Round;
	if (R->Hud) R->Hud->SetReplayTag(false, FString());
	R->Phase = AOTGRound::EPhase(KeptPhase);
	R->PhaseTimer = KeptTimer;
	R->AnimT = KeptAnimT;
	// (watching a saved shot: it stays the shot shown - its carry and total with the rest)
	R->Res = bWatch ? Playing.ToResult() : KeptRes;
	R->bHasRes = bWatch || bKeptHasRes;
	R->bCarryShown = bKeptCarry;
	R->LastShot = KeptShot;
	R->Ball = KeptBall;
	R->Heading = KeptHeading;
	R->Lie = otg::Surface(KeptLie);
	R->PlaceBall(R->Ball);
	// (waiting to hit: the camera swings back behind the ball that's up - another player's, maybe)
	if (R->Phase == AOTGRound::EPhase::Ready && !R->Camera.bFreeView && !bWatch) R->Camera.AddressView(false);
	if (bKeptAim) R->ShowAim();
	if (bKeptScorecard) R->HudView.ShowScorecard(true);
	if (R->Penalty.bOn) R->ShowPenaltyChoice(R->Penalty.Title);
	if (bKeptHasRes || bWatch) R->HudView.ShowShotData(true);
	R->HudView.UpdateHudInfo();
	if (bWatch) R->HudView.ShowShotData(true);
	ShowBar();
}

void FOTGRoundReplay::Stop()
{
	if (!bOn) return;
	Finished();
	Round->ClearTracer();
	if (Round->Hud) Round->Hud->HideReplayBar();
	if (Round->Phase == AOTGRound::EPhase::Ready && !Round->Camera.bFreeView) Round->Camera.AddressView(true);
}

void FOTGRoundReplay::ShowBar()
{
	AOTGRound* R = Round;
	if (!R->Hud) return;
	TWeakObjectPtr<AOTGRound> Weak(R);
	TArray<SOTGHud::FReplayButton> B;
	B.Add({ TEXT("Watch again"), [Weak]() { if (Weak.IsValid()) Weak->Replay.StartLast(); } });
	for (const double S : { 1.0, 0.5, 0.25 })
		B.Add({ S >= 0.99 ? FString(TEXT("Full speed")) : S >= 0.49 ? FString(TEXT("Half")) : FString(TEXT("Quarter")), [Weak, S]() {
			if (!Weak.IsValid()) return;
			Weak->Replay.Speed = S;
			Weak->Replay.StartLast();
		}, FMath::IsNearlyEqual(Speed, S) });
	FString Small;
	if (bWatch)
	{
		B.Add({ TEXT("Back to the menu"), [Weak]() { if (Weak.IsValid()) Weak->QuitToMenu(); } });
		Small = Playing.Title.IsEmpty() ? Playing.CourseName + TEXT("  ·  ") + Playing.WhenText(true) : Playing.Title + TEXT("  ·  ") + Playing.CourseName;
	}
	else
	{
		if (SavedPath.IsEmpty()) B.Add({ TEXT("Save this shot"), [Weak]() { if (Weak.IsValid()) Weak->Replay.SaveLast(); } });
		else B.Add({ TEXT("Saved"), []() {}, true });
		B.Add({ TEXT("Close"), [Weak]() { if (Weak.IsValid() && Weak->Hud) Weak->Hud->HideReplayBar(); } });
		Small = SavedPath.IsEmpty() ? FString::Printf(TEXT("%s: save it, to watch from the menu's Saved shots     Enter: close"), *otg::keys::Names(TEXT("save_shot")))
			: FString(TEXT("Saved: watch it any time from the menu's Saved shots"));
	}
	R->Hud->ShowReplayBar(TEXT("Replay  ·  ") + Playing.Describe(), Small, B);
}

void FOTGRoundReplay::SaveLast()
{
	AOTGRound* R = Round;
	if (bWatch) return;
	if (!Last) { R->HudView.Toast(TEXT("No shot to save yet"), 2.f); return; }
	if (!SavedPath.IsEmpty()) { R->HudView.Toast(TEXT("Already saved"), 2.f); return; }
	SavedPath = otg::shots::Save(*Last);
	if (SavedPath.IsEmpty()) { R->HudView.Toast(TEXT("The shot couldn't be saved"), 3.f); return; }
	R->HudView.Toast(FString::Printf(TEXT("Shot saved (%s): watch it from the menu's Saved shots"), *ReplaySizeText(IFileManager::Get().FileSize(*SavedPath))), 3.5f);
	UE_LOG(LogOTGRound, Display, TEXT("Shot saved: %s"), *SavedPath);
	if (R->Hud && R->Hud->IsReplayBarShown()) ShowBar();
}

bool FOTGRoundReplay::BeginWatch(const FString& Path)
{
	AOTGRound* R = Round;
	FOTGShotRecord Rec;
	if (!otg::shots::Load(Path, Rec)) { R->HudView.Toast(TEXT("That saved shot couldn't be read"), 5.f); return false; }
	bWatch = true;
	Playing = Rec;
	Speed = 1.0;
	// the weather as it was (and none of the live weather's or the round's own changes)
	FOTGWeather& W = R->Weather;
	W.Key = Rec.WeatherKey == TEXT("live") ? FString(TEXT("custom")) : Rec.WeatherKey;
	W.Label = Rec.WeatherLabel;
	W.bLive = false;
	W.bRelative = false;
	W.WindMph = Rec.WindMph;
	W.GustMph = FMath::Max(Rec.GustMph, Rec.WindMph);
	W.WindFromMet = Rec.WindFromDeg;
	W.TempC = Rec.TempC;
	W.Humidity = Rec.Humidity;
	W.Cloud = Rec.Cloud;
	W.RainMm = Rec.RainMm;
	W.Fog = Rec.Fog;
	R->SetSunHour(Rec.SunHour);   // (and the weather on the scene)
	// the ball where it was hit, the aim as it was
	const FVector3f S = Rec.Start();
	R->Ball = otg::V3{ S.X, S.Y, S.Z };
	R->Heading = Rec.Heading;
	R->Lie = R->Course.SurfaceAt(S.X, S.Z);
	R->PlaceBall(R->Ball);
	if (R->AimMesh) R->AimMesh->SetVisibility(false);
	R->LastShot = Rec.Shot;
	if (R->Hud)
	{
		R->Hud->SetCourseName(Rec.CourseName);
		R->Hud->SetKeysLine(FString::Printf(TEXT("%s: watch again     %s: menu"), *otg::keys::Names(TEXT("continue")), *otg::keys::Names(TEXT("menu"))));
	}
	R->HudView.UpdateHudInfo();
	WatchIn = 1.5;
	UE_LOG(LogOTGRound, Display, TEXT("Watching a saved shot: %s (%d points)"), *Path, Rec.Points.Num());
	return true;
}

void FOTGRoundReplay::Tick(float Dt)
{
	if (!bWatch || bOn || WatchIn < 0 || Round->bHeld || Round->bPaused) return;
	// (once the course is shown: behind the ball at once, not the hole's fly-over, then the shot)
	if (Round->Camera.OverviewLeft > 0 || WatchIn >= 1.5)
	{
		Round->Camera.OverviewLeft = 0;
		if (!Round->Camera.bFreeView) Round->Camera.AddressView(true);
	}
	WatchIn -= Dt;
	if (WatchIn < 0) Start(Playing);
}

void AOTGRound::PlaceHudPart(const FString& Part, const FString& Place)
{
	if (Part == TEXT("reset")) { otg::prefs::ResetHudPlaces(); SOTGHud::SetShotPlace(TEXT("bottom")); }
	else if (Part == TEXT("shots")) SOTGHud::SetShotPlace(Place);
	else otg::prefs::SetHudPlace(Part, Place);
	if (Hud) Hud->ReloadLayout();
}
