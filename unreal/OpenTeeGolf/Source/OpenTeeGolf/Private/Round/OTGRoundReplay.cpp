// The round's replays (see FOTGRoundReplay in OTGRoundParts.h): the last shot watched again, saved,
// and a saved shot watched from the main menu.

#include "Round/OTGRound.h"
#include "Round/OTGMiniGolf.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/OTGUnits.h"
#include "App/OTGKeys.h"
#include "App/OTGPrefs.h"
#include "App/OTGNetSubsystem.h"
#include "Dom/JsonObject.h"
#include "Round/OTGHistory.h"
#include "UI/OTGUi.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Misc/Base64.h"
#include "TimerManager.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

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
	S.CourseName = R->bMini ? (AOTGMiniGolf::Layout > 0 ? TEXT("Putt-putt: ") + AOTGMiniGolf::LayoutNames()[AOTGMiniGolf::Layout] : FString(TEXT("Putt-putt"))) : !R->Data->CourseName.IsEmpty() ? R->Data->CourseName : R->Data->CourseId.Replace(TEXT("_"), TEXT(" "));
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
	Last = S;
	RoundShots.Add(MoveTemp(S));
	RoundSaved.AddDefaulted();
	UE_LOG(LogOTGRound, Display, TEXT("Replay kept: %d of %d path points, %s saved"), Last->Points.Num(), int32(R->Res.points.size()), *ReplaySizeText(otg::shots::Encode(*Last).Num()));
}

bool FOTGRoundReplay::CanPlay(FString* Why) const
{
	const AOTGRound* R = Round;
	auto No = [Why](const TCHAR* S) { if (Why) *Why = S; return false; };
	if (Share != EShare::None) return No(IsFollowing() ? TEXT("Someone else's replay is on") : TEXT("Your replay's being shown to everyone"));
	if (bOn) return No(TEXT("Already playing"));
	if (bWatch) return true;
	if (R->bRange) return No(TEXT("No replays at the driving range"));
	if (R->bPaused) return No(TEXT("Paused"));
	if (R->Phase == AOTGRound::EPhase::Flying) return No(TEXT("The ball's still moving"));
	return true;
}

bool FOTGRoundReplay::CanReplay(FString* Why) const
{
	const AOTGRound* R = Round;
	auto No = [Why](const TCHAR* S) { if (Why) *Why = S; return false; };
	if (!CanPlay(Why)) return false;
	if (bWatch) return true;
	if (!Last) return No(TEXT("No shot to replay yet"));
	if (!R->Data->Holes.IsValidIndex(R->HoleIndex) || Last->Hole != R->Hole().Number) return No(TEXT("The last shot was on another hole: the replays list has it"));
	return true;
}

bool FOTGRoundReplay::BlocksShots(FString* Why) const
{
	if (Share == EShare::None) return false;
	if (Why) *Why = Share == EShare::Asking ? TEXT("Waiting for everyone's answer to your replay") : TEXT("A replay's on for everyone: hit once it's over");
	return true;
}

void FOTGRoundReplay::StartLast()
{
	FString Why;
	if (!CanReplay(&Why)) { Round->HudView.Toast(Why, 2.f); return; }
	if (bWatch) { Start(Playing); return; }
	Play(*Last, RoundShots.Num() - 1, FString());
}

void FOTGRoundReplay::Play(const FOTGShotRecord& Rec, int32 RoundIdx, const FString& File)
{
	FString Why;
	if (bOn && Share == EShare::None) Finished();   // (one already playing: this one instead)
	if (!CanPlay(&Why)) { Round->HudView.Toast(Why, 2.f); return; }
	PlayingRound = RoundIdx;
	PlayingFile = File;
	Start(Rec);
}

void FOTGRoundReplay::Again()
{
	if (IsFollowing()) return;
	if (bOn) Finished();   // (what was going on back, then put aside again from the start)
	Start(Playing);
	if (Share == EShare::Leading) SendNet(TEXT("rp_again"), [this](FJsonObject& M) { M.SetNumberField(TEXT("speed"), Speed); });
}

void FOTGRoundReplay::SetSpeed(double S)
{
	if (IsFollowing()) return;
	Speed = FMath::Clamp(S, 0.1, 1.0);
	if (bOn)
	{
		if (Round->Hud) Round->Hud->SetReplayTag(true, Playing.Describe() + (Speed < 0.99 ? TEXT("  ·  ") + ReplaySpeedName(Speed) : FString()));
		ShowBar();
		if (Share == EShare::Leading) SendSync();
	}
	else Again();
}

void FOTGRoundReplay::TogglePause()
{
	if (!bOn || IsFollowing()) return;
	bPaused = !bPaused;
	ShowBar();
	if (Share == EShare::Leading) SendSync();
}

void FOTGRoundReplay::Skip()
{
	if (!bOn || IsFollowing()) return;
	bPaused = false;
	Round->AnimT = 1e9;
	if (Share == EShare::Leading) SendSync();
}

void FOTGRoundReplay::Start(const FOTGShotRecord& Rec)
{
	AOTGRound* R = Round;
	if (bOn || !Rec.IsValid()) return;
	InstantIn = -1;
	if (bWatch) SetScene(Rec);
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
	if (InQueue() && QueueName.Contains(TEXT("highlights")) && otg::prefs::CameraGet(TEXT("Coverage")) == TEXT("full"))
		R->Commentary.Highlight(Rec, QueueAt == 0);
	bOn = true;
	bPaused = false;
	SyncIn = 0;
	QueueNextIn = -1;
	if (R->Hud)
	{
		R->Hud->HideChoice();
		R->Hud->HideReplayList();
		bListOpen = bListPaused = false;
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
	R->WaterFx.NewFlight();
	R->bCarryShown = false;
	R->BlendT0 = -1;
	R->Camera.ShotFrom = R->World(R->Ball);
	R->Camera.ResetFlight();
	R->ClearTracer();
	if (R->AimMesh) R->AimMesh->SetVisibility(false);
	R->HudView.ShowShotData(false);
	if (R->Hud) R->Hud->SetReplayTag(true, Rec.Describe() + (Speed < 0.99 ? TEXT("  ·  ") + ReplaySpeedName(Speed) : FString()));
	if (bWatch) R->HudView.UpdateHudInfo();
	ShowBar();
}

void FOTGRoundReplay::Finished()
{
	if (!bOn) return;
	bOn = false;
	bPaused = false;
	AOTGRound* R = Round;
	R->WaterFx.BallIn(R->Res);   // (skipped to its end, say: a splash all the same)
	R->Camera.ResetLens();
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
	// (shots one after another: the camera kept on this one, its ball where it stopped, till the next - LeaveQueue puts it back)
	if (InQueue()) { R->PlaceBall(otg::V3{ Playing.Rest().X, Playing.Rest().Y, Playing.Rest().Z }); if (R->AimMesh) R->AimMesh->SetVisibility(false); }
	else
	{
		if (R->Phase == AOTGRound::EPhase::Ready && !R->Camera.bFreeView && !bWatch) R->Camera.AddressView(false);
		if (bKeptAim) R->ShowAim();
	}
	if (!InQueue() && (bKeptScorecard || R->Phase == AOTGRound::EPhase::Done)) R->HudView.ShowScorecard(true);
	if (R->Penalty.bOn) R->ShowPenaltyChoice(R->Penalty.Title);
	if (bKeptHasRes || bWatch) R->HudView.ShowShotData(true);
	R->HudView.UpdateHudInfo();
	if (bWatch) R->HudView.ShowShotData(true);
	// (shots one after another, playing on by itself: the next in a moment)
	if (bInstant)
	{
		bInstant = false;
		if (R->Hud) R->Hud->HideReplayBar();
		return;
	}
	if (InQueue() && bQueueAuto && QueueAt + 1 < Queue.Num()) QueueNextIn = 2.0;
	ShowBar();
}

void FOTGRoundReplay::BackToRound()
{
	if (IsFollowing()) return;
	if (bWatch) { Round->QuitToMenu(); return; }
	if (Share == EShare::Leading) { SendNet(TEXT("rp_end")); Share = EShare::None; }
	LeaveQueue();
	if (bOn) Stop();
	if (Round->Hud) Round->Hud->HideReplayBar();
	if (Round->Phase == AOTGRound::EPhase::Ready && !Round->Camera.bFreeView) Round->Camera.AddressView(true);
}

void FOTGRoundReplay::Stop()
{
	InstantIn = -1;
	LeaveQueue();
	if (!bOn) return;
	Finished();
	Round->ClearTracer();
	if (Round->Hud) Round->Hud->HideReplayBar();
	if (Round->Phase == AOTGRound::EPhase::Ready && !Round->Camera.bFreeView) Round->Camera.AddressView(true);
}

namespace
{
	// (a shot of this round saved: its file kept with it)
	// (Said: what to tell the player)
	bool SaveRoundShot(FOTGShotRecord& Rec, FString& SavedTo, FString& Said)
	{
		if (!SavedTo.IsEmpty()) { Said = TEXT("Already saved"); return false; }
		SavedTo = otg::shots::Save(Rec);
		if (SavedTo.IsEmpty()) { Said = TEXT("The shot couldn't be saved"); return false; }
		Said = FString::Printf(TEXT("Shot saved (%s): watch it from the menu's Saved shots"), *ReplaySizeText(IFileManager::Get().FileSize(*SavedTo)));
		UE_LOG(LogOTGRound, Display, TEXT("Shot saved: %s"), *SavedTo);
		return true;
	}
}

void FOTGRoundReplay::ShowBar()
{
	AOTGRound* R = Round;
	if (!R->Hud) return;
	const FString Title = TEXT("Replay  ·  ") + Playing.Describe() + (Playing.Player.IsEmpty() ? FString() : TEXT("  ·  ") + Playing.Player);
	// (someone else's, shown to everyone: theirs to control)
	if (IsFollowing())
	{
		const FString Who = PlayerName(LeaderId);
		R->Hud->ShowReplayBar(Title, bOn ? FString::Printf(TEXT("%s is showing this to everyone, and controls it  ·  %s%s"), *Who, *ReplaySpeedName(Speed), bPaused ? TEXT("  ·  paused") : TEXT(""))
			: FString::Printf(TEXT("%s is picking: watch again, or back to the round"), *Who), {});
		return;
	}
	TWeakObjectPtr<AOTGRound> Weak(R);
	auto Do = [Weak](TFunction<void(FOTGRoundReplay&)> F) { return [Weak, F]() { if (Weak.IsValid()) F(Weak->Replay); }; };
	TArray<SOTGHud::FReplayButton> B;
	// ---- shots one after another: Back, Next, and the rest
	if (InQueue() && Share == EShare::None)
	{
		const bool bLast = QueueAt + 1 >= Queue.Num();
		if (QueueAt > 0) B.Add({ TEXT("Back"), Do([](FOTGRoundReplay& X) { X.QueueStep(-1); }) });
		if (bOn) B.Add({ bPaused ? TEXT("Play") : TEXT("Pause"), Do([](FOTGRoundReplay& X) { X.TogglePause(); }), bPaused });
		B.Add({ bOn ? TEXT("From the start") : TEXT("Watch again"), Do([](FOTGRoundReplay& X) { X.Again(); }) });
		if (!bLast) B.Add({ TEXT("Next"), Do([](FOTGRoundReplay& X) { X.QueueStep(1); }), !bOn });
		for (const double S : { 1.0, 0.5, 0.25 })
			B.Add({ S >= 0.99 ? FString(TEXT("Full speed")) : S >= 0.49 ? FString(TEXT("Half")) : FString(TEXT("Quarter")), Do([S](FOTGRoundReplay& X) { X.Speed = S; X.ShowBar(); if (X.Round->Hud && X.bOn) X.Round->Hud->SetReplayTag(true, X.Playing.Describe() + (S < 0.99 ? TEXT("  ·  ") + ReplaySpeedName(S) : FString())); }), FMath::IsNearlyEqual(Speed, S) });
		if (Queue.Num() > 1) B.Add({ TEXT("Play on by itself"), Do([](FOTGRoundReplay& X) { X.bQueueAuto = !X.bQueueAuto; if (!X.bQueueAuto) X.QueueNextIn = -1; else if (!X.bOn && X.QueueAt + 1 < X.Queue.Num()) X.QueueNextIn = 1.0; X.ShowBar(); }), bQueueAuto, true });
		if (!bOn)
		{
			if (QueueSaved.IsValidIndex(QueueAt) && QueueSaved[QueueAt].IsEmpty())
				B.Add({ TEXT("Save this shot"), Do([](FOTGRoundReplay& X) { X.SaveQueued(); }) });
			else B.Add({ TEXT("Saved"), []() {}, true });
		}
		// (watching from the menu: the list over the replay, which goes on once it's closed)
		if (bWatch) B.Add({ TEXT("More replays"), Do([](FOTGRoundReplay& X) { X.ToggleList(); }) });
		else B.Add({ TEXT("The list"), Do([](FOTGRoundReplay& X) { X.LeaveQueue(); if (X.bOn) X.Stop(); X.ShowList(); }) });
		B.Add({ bWatch ? TEXT("Back to the menu") : TEXT("Back to the round"), Do([](FOTGRoundReplay& X) { X.BackToRound(); }) });
		const FString Of = FString::Printf(TEXT("Shot %d of %d  ·  %s"), QueueAt + 1, Queue.Num(), *QueueName);
		FString Small;
		if (bOn) Small = FString::Printf(TEXT("%s     %s: to where it stops"), *Of, *otg::keys::Names(TEXT("continue")));
		else if (bLast) Small = Queue.Num() > 1 ? Of + TEXT("     The last one: Back, or Watch again") : Of;
		else if (QueueNextIn > 0) Small = FString::Printf(TEXT("%s     The next in a moment (%s: now)"), *Of, *otg::keys::Names(TEXT("continue")));
		else Small = FString::Printf(TEXT("%s     %s: the next"), *Of, *otg::keys::Names(TEXT("continue")));
		if (bWatch) Small += FString::Printf(TEXT("     %s: every replay on this course"), *otg::keys::Names(TEXT("replays")));
		R->Hud->ShowReplayBar(Title, Small, B);
		return;
	}
	if (bOn)
	{
		B.Add({ bPaused ? TEXT("Play") : TEXT("Pause"), Do([](FOTGRoundReplay& X) { X.TogglePause(); }), bPaused });
		B.Add({ TEXT("From the start"), Do([](FOTGRoundReplay& X) { X.Again(); }) });
	}
	else B.Add({ TEXT("Watch again"), Do([](FOTGRoundReplay& X) { X.Again(); }) });
	for (const double S : { 1.0, 0.5, 0.25 })
		B.Add({ S >= 0.99 ? FString(TEXT("Full speed")) : S >= 0.49 ? FString(TEXT("Half")) : FString(TEXT("Quarter")), Do([S](FOTGRoundReplay& X) { X.SetSpeed(S); }), FMath::IsNearlyEqual(Speed, S) });
	FString Small;
	if (bWatch)
	{
		B.Add({ TEXT("Back to the menu"), [Weak]() { if (Weak.IsValid()) Weak->QuitToMenu(); } });
		Small = Playing.Title.IsEmpty() ? Playing.CourseName + TEXT("  ·  ") + Playing.WhenText(true) : Playing.Title + TEXT("  ·  ") + Playing.CourseName;
	}
	else
	{
		const bool bSaved = !PlayingFile.IsEmpty() || (RoundSaved.IsValidIndex(PlayingRound) && !RoundSaved[PlayingRound].IsEmpty());
		if (!bOn)
		{
			if (!bSaved) B.Add({ TEXT("Save this shot"), Do([](FOTGRoundReplay& X) { X.SavePlaying(); }) });
			else B.Add({ TEXT("Saved"), []() {}, true });
			if (R->Online.bOn && Share == EShare::None) B.Add({ TEXT("Show everyone"), Do([](FOTGRoundReplay& X) { X.Ask(X.Playing, X.PlayingRound, X.PlayingFile); }) });
			if (Share == EShare::None) B.Add({ TEXT("More replays"), Do([](FOTGRoundReplay& X) { X.ShowList(); }) });
		}
		B.Add({ TEXT("Back to the round"), Do([](FOTGRoundReplay& X) { X.BackToRound(); }) });
		if (Share == EShare::Leading) Small = TEXT("Everyone's watching: they see what you pick here");
		else if (bOn) Small = FString::Printf(TEXT("%s: to where it stops     %s: every replay on this course"), *otg::keys::Names(TEXT("continue")), *otg::keys::Names(TEXT("replays")));
		else if (!bSaved) Small = FString::Printf(TEXT("%s: save it, to watch from the menu's Saved shots     %s: every replay on this course"), *otg::keys::Names(TEXT("save_shot")), *otg::keys::Names(TEXT("replays")));
		else Small = TEXT("Saved: watch it any time from the menu's Saved shots");
	}
	R->Hud->ShowReplayBar(Title, Small, B);
}

void FOTGRoundReplay::SaveLast()
{
	AOTGRound* R = Round;
	if (bWatch) { SaveQueued(); return; }
	if (!RoundShots.Num()) { R->HudView.Toast(TEXT("No shot to save yet"), 2.f); return; }
	FString Msg;
	const bool bOk = SaveRoundShot(RoundShots.Last(), RoundSaved.Last(), Msg);
	R->HudView.Toast(Msg, 3.f);
	if (!bOk) return;
	if (R->Hud && R->Hud->IsReplayBarShown() && !IsFollowing()) ShowBar();
	if (bListOpen) ShowList();
}

void FOTGRoundReplay::SaveQueued()
{
	if (!InQueue() || !QueueSaved.IsValidIndex(QueueAt)) return;
	FString Msg;
	SaveRoundShot(Queue[QueueAt], QueueSaved[QueueAt], Msg);
	Round->HudView.Toast(Msg, 3.f);
	ShowBar();
	if (bListOpen) ShowList();
}

void FOTGRoundReplay::SavePlaying()
{
	if (bWatch || !RoundShots.IsValidIndex(PlayingRound)) return;
	FString Msg;
	const bool bOk = SaveRoundShot(RoundShots[PlayingRound], RoundSaved[PlayingRound], Msg);
	Round->HudView.Toast(Msg, 3.f);
	if (bOk) ShowBar();
}

// ------------------------------------------------------------------ shots one after another

void FOTGRoundReplay::PlayQueue(TArray<FOTGShotRecord>&& Shots, int32 From, const FString& Name)
{
	if (!Shots.Num()) return;
	if (Share != EShare::None) { Round->HudView.Toast(TEXT("A replay's being shared: one at a time till it's done"), 2.f); return; }
	Queue = MoveTemp(Shots);
	QueueSaved.Reset();
	const TArray<otg::shots::FSaved> Kept = otg::shots::List();
	for (const FOTGShotRecord& S : Queue) QueueSaved.Add(otg::shots::SavedAs(S, Kept));
	QueueName = Name;
	QueueAt = FMath::Clamp(From, 0, Queue.Num() - 1);
	QueueNextIn = -1;
	UE_LOG(LogOTGRound, Display, TEXT("Replays one after another: %d shots (%s), from %d"), Queue.Num(), *Name, QueueAt + 1);
	Play(Queue[QueueAt], -1, FString());
	if (!bOn) QueueAt = -1;   // (it couldn't play: CanPlay said why)
}

// Done with them: the ball back where it is, the aim and the camera behind it (one playing: Finished does it)
void FOTGRoundReplay::LeaveQueue()
{
	const bool bWas = InQueue();
	if (bWas && Round->Phase == AOTGRound::EPhase::Done) Round->HudView.ShowScorecard(true);
	QueueAt = -1;
	QueueNextIn = -1;
	if (!bWas || bOn || bWatch) return;
	AOTGRound* R = Round;
	R->PlaceBall(R->Ball);
	if (R->Phase == AOTGRound::EPhase::Ready)
	{
		R->ShowAim();
		if (!R->Camera.bFreeView) R->Camera.AddressView(true);
	}
}

void FOTGRoundReplay::QueueStep(int32 By)
{
	if (!InQueue()) return;
	const int32 To = QueueAt + By;
	if (!Queue.IsValidIndex(To)) return;
	QueueNextIn = -1;
	if (bOn) Finished();
	QueueAt = To;
	Play(Queue[QueueAt], -1, FString());
}

// ------------------------------------------------------------------ the replays list (H)

void FOTGRoundReplay::ToggleList()
{
	if (bListOpen)
	{
		bListOpen = false;
		if (Round->Hud) Round->Hud->HideReplayList();
		if (bListPaused && bOn && bPaused) TogglePause();   // (the replay under it goes on)
		bListPaused = false;
		return;
	}
	ShowList();
	if (!bListOpen || !bWatch) return;
	// (watching from the menu: what's playing held, and nothing starts by itself over the list)
	QueueNextIn = -1;
	if (bOn && !bPaused) { TogglePause(); bListPaused = true; }
	else if (!bOn) ShowBar();
}

namespace
{
	// (the list's date range: from when on - FDateTime(0) for all time)
	FDateTime ReplayRangeFrom(const FString& Range)
	{
		if (Range == TEXT("today")) return FDateTime::Today();
		const int32 Days = FCString::Atoi(*Range);
		return Days > 0 ? FDateTime::Today() - FTimespan::FromDays(Days - 1) : FDateTime(0);
	}
	FString ReplayRangeName(const FString& Range)
	{
		if (Range == TEXT("today")) return TEXT("Today");
		if (Range == TEXT("7")) return TEXT("Last 7 days");
		if (Range == TEXT("30")) return TEXT("Last 30 days");
		if (Range == TEXT("90")) return TEXT("Last 3 months");
		if (Range == TEXT("365")) return TEXT("Last year");
		return TEXT("Any time");
	}
	// (a past round, as its dropdown and heading show it: "6 Dec 2026, 14:24  ·  18 holes  ·  Ryan 82")
	FString ReplayRoundName(const FOTGHistoryRound& H)
	{
		TArray<FString> P;
		P.Add(H.WhenText(true));
		P.Add(FString::Printf(TEXT("%d hole%s"), H.Holes.Num(), H.Holes.Num() == 1 ? TEXT("") : TEXT("s")));
		TArray<FString> Scores;
		for (int32 i = 0; i < H.Players.Num(); i++)
		{
			const int32 S = H.Strokes(i);
			Scores.Add(H.Players.Num() > 1 || S > 0 ? (H.Players.Num() > 1 ? H.Players[i].Name + TEXT(" ") : FString()) + (S > 0 ? FString::FromInt(S) : FString(TEXT("-"))) : FString());
		}
		Scores.RemoveAll([](const FString& X) { return X.IsEmpty(); });
		if (Scores.Num()) P.Add(FString::Join(Scores, TEXT(", ")));
		return FString::Join(P, TEXT("  ·  "));
	}
	constexpr int32 ReplayListMax = 300;   // (rows of past shots at most: the rest by a shorter range or one round)
}

void FOTGRoundReplay::ShowList()
{
	AOTGRound* R = Round;
	if (!R->Hud || !R->Data) return;
	if (R->bRange) { R->HudView.Toast(TEXT("No replays at the driving range"), 2.f); return; }
	if (bWatch && ListView == EListView::Round) ListView = EListView::Past;   // (no round being played)
	if (IsFollowing()) { R->HudView.Toast(TEXT("Someone else's replay is on"), 2.f); return; }
	bListOpen = true;
	TWeakObjectPtr<AOTGRound> Weak(R);
	const bool bOnline = R->Online.bOn;
	const FString CourseId = R->Data->CourseId;
	TArray<SOTGHud::FReplayRow> Rows;
	using FButtons = TArray<SOTGHud::FReplayButton>;
	// (a list of shots to watch one after another: made as it's asked for - the past ones read from their rounds then)
	using FMake = TFunction<TArray<FOTGShotRecord>()>;
	auto QueueButton = [Weak](const FString& Label, FMake Make, int32 From, const FString& Name) -> SOTGHud::FReplayButton {
		return { Label, [Weak, Make, From, Name]() {
			if (!Weak.IsValid()) return;
			if (Weak->Replay.bWatch) Weak->Replay.bQueueAuto = true;
			Weak->Replay.PlayQueue(Make(), From, Name);
		} };
	};
	// (one shot to watch. Watching from the menu, it's one of its run, for Back and Next, but nothing plays on by
	// itself; in a round, just it)
	auto WatchButton = [Weak](FMake Make, int32 From, const FString& Name, TFunction<void(FOTGRoundReplay&)> Alone) -> SOTGHud::FReplayButton {
		return { TEXT("Watch"), [Weak, Make, From, Name, Alone]() {
			if (!Weak.IsValid()) return;
			FOTGRoundReplay& X = Weak->Replay;
			if (X.bWatch) { X.bQueueAuto = false; X.PlayQueue(Make(), From, Name); return; }
			X.LeaveQueue();
			Alone(X);
		}, true };
	};
	auto WatchAll = [&](int32 N, FMake Make, const FString& Name) {
		FButtons B;
		if (N > 1) B.Add(QueueButton(FString::Printf(TEXT("Watch all %d in order"), N), Make, 0, Name));
		return B;
	};
	auto Buttons = [&](const FOTGShotRecord& Rec, int32 RoundIdx, const FString& File, bool bCanSave, FMake Make, int32 From, const FString& Name) {
		FButtons B;
		B.Add(WatchButton(Make, From, Name, [Rec, RoundIdx, File](FOTGRoundReplay& X) { X.Play(Rec, RoundIdx, File); }));
		if (bOnline) B.Add({ TEXT("Show everyone"), [Weak, Rec, RoundIdx, File]() { if (Weak.IsValid()) Weak->Replay.Ask(Rec, RoundIdx, File); } });
		if (bCanSave)
		{
			if (RoundSaved[RoundIdx].IsEmpty())
				B.Add({ TEXT("Save"), [Weak, RoundIdx]() {
					if (!Weak.IsValid() || !Weak->Replay.RoundShots.IsValidIndex(RoundIdx)) return;
					FOTGRoundReplay& X = Weak->Replay;
					FString Msg;
					const bool bOk = SaveRoundShot(X.RoundShots[RoundIdx], X.RoundSaved[RoundIdx], Msg);
					Weak->HudView.Toast(Msg, 3.f);
					if (bOk) X.ShowList();
				} });
			else B.Add({ TEXT("Saved"), []() {} });
		}
		return B;
	};
	auto Small = [](const FOTGShotRecord& Rec, bool bDate) {
		TArray<FString> P;
		if (!Rec.Title.IsEmpty()) P.Add(Rec.Title);
		if (!Rec.Player.IsEmpty()) P.Add(Rec.Player);
		P.Add(FString::Printf(TEXT("stroke %d from the %s"), Rec.Stroke, *Rec.Lie.ToLower()));
		if (Rec.Result == TEXT("holed")) P.Add(TEXT("holed"));
		else if (Rec.Result == TEXT("water")) P.Add(TEXT("in the water"));
		else if (Rec.Result == TEXT("oob")) P.Add(TEXT("out of bounds"));
		P.Add(bDate ? Rec.WhenText(true) : Rec.When.ToString(TEXT("%H:%M")));
		return FString::Join(P, TEXT("  ·  "));
	};
	// ---- the filters: what's shown, and (saved, past) from when, (past) which round, and whose
	auto Labelled = [](const FString& Label, TSharedRef<SWidget> Pick, float Width) -> TSharedRef<SWidget> {
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)[otg::ui::Text(Label.ToUpper(), 11, otg::ui::Soft, "Bold")]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(Width)[Pick]];
	};
	TSharedRef<SHorizontalBox> Filters = SNew(SHorizontalBox);
	TArray<FString> Views = { TEXT("round"), TEXT("saved"), TEXT("past") };
	if (bWatch) Views.RemoveAt(0);
	const FString ViewKey = ListView == EListView::Saved ? TEXT("saved") : ListView == EListView::Past ? TEXT("past") : TEXT("round");
	Filters->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[Labelled(TEXT("Show"), otg::ui::Dropdown(Views, ViewKey,
		[](const FString& V) { return FString(V == TEXT("saved") ? TEXT("Saved shots on this course") : V == TEXT("past") ? TEXT("All past shots on this course") : TEXT("This round's shots")); },
		[Weak](const FString& V) {
			if (!Weak.IsValid()) return;
			FOTGRoundReplay& X = Weak->Replay;
			X.ListView = V == TEXT("saved") ? EListView::Saved : V == TEXT("past") ? EListView::Past : EListView::Round;
			X.ShowList();
		}, 13), 240)];
	const FDateTime From = ReplayRangeFrom(ListRange);
	if (ListView != EListView::Round)
		Filters->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[Labelled(TEXT("When"), otg::ui::Dropdown({ TEXT("all"), TEXT("today"), TEXT("7"), TEXT("30"), TEXT("90"), TEXT("365") }, ListRange,
			[](const FString& V) { return ReplayRangeName(V); },
			[Weak](const FString& V) { if (!Weak.IsValid()) return; Weak->Replay.ListRange = V; Weak->Replay.ShowList(); }, 13), 140)];
	// (whose: a dropdown once there's more than one player's shots to pick from)
	auto PlayerFilter = [&](const TArray<FString>& Names) {
		if (Names.Num() < 2) { ListPlayer.Reset(); return; }
		if (!ListPlayer.IsEmpty() && !Names.Contains(ListPlayer)) ListPlayer.Reset();
		TArray<FString> Keys = { FString() };
		Keys.Append(Names);
		Filters->AddSlot().AutoWidth()[Labelled(TEXT("Player"), otg::ui::Dropdown(Keys, ListPlayer,
			[](const FString& V) { return V.IsEmpty() ? FString(TEXT("Everyone")) : V; },
			[Weak](const FString& V) { if (!Weak.IsValid()) return; Weak->Replay.ListPlayer = V; Weak->Replay.ShowList(); }, 13), 150)];
	};
	auto Whose = [this](const FString& Player) { return ListPlayer.IsEmpty() || Player == ListPlayer; };

	if (ListView == EListView::Round)
	{
		TArray<FString> Names;
		for (const FOTGShotRecord& S : RoundShots) if (!S.Player.IsEmpty()) Names.AddUnique(S.Player);
		PlayerFilter(Names);
		// this round's (whose picked), newest first - watched in order, oldest first
		TArray<int32> Mine;
		for (int32 i = 0; i < RoundShots.Num(); i++) if (Whose(RoundShots[i].Player)) Mine.Add(i);
		FMake Make = [Weak, Mine]() { TArray<FOTGShotRecord> L; if (Weak.IsValid()) for (int32 i : Mine) if (Weak->Replay.RoundShots.IsValidIndex(i)) L.Add(Weak->Replay.RoundShots[i]); return L; };
		FButtons RoundHead = WatchAll(Mine.Num(), Make, TEXT("This round"));
		// (the round's best five, once there's enough to choose from: from its history, whose picked)
		if (R->History.bOn && Mine.Num() > 8)
			RoundHead.Add(QueueButton(TEXT("Highlights"), [Weak, Picked = ListPlayer]() {
				TArray<FOTGShotRecord> L;
				if (!Weak.IsValid()) return L;
				const FOTGHistoryRound& H = Weak->History.Rec;
				for (int32 i : otg::history::Highlights(H, 5, Picked)) { FOTGShotRecord X; if (H.ToShotRecord(i, X)) L.Add(MoveTemp(X)); }
				return L;
			}, 0, TEXT("This round's highlights")));
		Rows.Add({ TEXT("This round"), Mine.Num() ? FString() : FString(TEXT("No shots yet: each one played lands here")), RoundHead, true });
		for (int32 k = Mine.Num() - 1; k >= 0; k--)
		{
			const FOTGShotRecord& S = RoundShots[Mine[k]];
			FButtons B = Buttons(S, Mine[k], FString(), true, Make, k, TEXT("This round"));
			if (k + 1 < Mine.Num()) B.Insert(QueueButton(TEXT("From here"), Make, k, TEXT("This round")), 1);
			Rows.Add({ S.Describe(), Small(S, false), B });
		}
	}
	else if (ListView == EListView::Saved)
	{
		// saved on this course (this round's too), in the range, newest first - watched in order, oldest first
		TArray<otg::shots::FSaved> Saved;
		for (const otg::shots::FSaved& S : otg::shots::List()) if (S.Rec.CourseId == CourseId && S.Rec.When >= From) Saved.Add(S);
		TArray<FOTGShotRecord> InOrder;
		for (int32 i = Saved.Num() - 1; i >= 0; i--) InOrder.Add(Saved[i].Rec);
		FMake Make = [InOrder]() { return InOrder; };
		int64 Bytes = 0;
		for (const otg::shots::FSaved& S : Saved) Bytes += S.Bytes;
		Rows.Add({ TEXT("Saved on this course"), Saved.Num() ? FString::Printf(TEXT("%d saved  ·  %s"), Saved.Num(), *ReplaySizeText(Bytes))
			: ListRange == TEXT("all") ? FString(TEXT("None yet: save a shot from its replay (or This round's shots)")) : FString(TEXT("None saved in this time: try Any time")),
			WatchAll(Saved.Num(), Make, TEXT("Saved shots")), true });
		for (int32 k = 0; k < Saved.Num(); k++)
		{
			FButtons B = Buttons(Saved[k].Rec, -1, Saved[k].Path, false, Make, Saved.Num() - 1 - k, TEXT("Saved shots"));
			if (k > 0) B.Insert(QueueButton(TEXT("From here"), Make, Saved.Num() - 1 - k, TEXT("Saved shots")), 1);
			Rows.Add({ Saved[k].Rec.Describe(), Small(Saved[k].Rec, true), B });
		}
	}
	else
	{
		// every past round played here (not this one: This round's shots has it), in the range, newest first
		TArray<otg::history::FSaved> Past;
		for (const otg::history::FSaved& H : otg::history::List())
			if (H.Rec && H.Rec->CourseId == CourseId && H.Path != R->History.Path && H.Rec->Start >= From && H.Rec->Shots.Num()) Past.Add(H);
		if (!ListRound.IsEmpty() && !Past.ContainsByPredicate([&](const otg::history::FSaved& H) { return H.Path == ListRound; })) ListRound.Reset();
		TArray<FString> RoundKeys = { FString() };
		TMap<FString, FString> RoundNames;
		for (const otg::history::FSaved& H : Past) { RoundKeys.Add(H.Path); RoundNames.Add(H.Path, ReplayRoundName(*H.Rec)); }
		Filters->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[Labelled(TEXT("Round"), otg::ui::Dropdown(RoundKeys, ListRound,
			[RoundNames, N = Past.Num()](const FString& V) { if (V.IsEmpty()) return FString::Printf(TEXT("Every round (%d)"), N); const FString* S = RoundNames.Find(V); return S ? *S : V; },
			[Weak](const FString& V) { if (!Weak.IsValid()) return; Weak->Replay.ListRound = V; Weak->Replay.ShowList(); }, 13), 300)];
		Past.RemoveAll([&](const otg::history::FSaved& H) { return !ListRound.IsEmpty() && H.Path != ListRound; });
		TArray<FString> Names;
		for (const otg::history::FSaved& H : Past) if (H.Rec->Players.Num() > 1) for (const FOTGHistoryPlayer& P : H.Rec->Players) Names.AddUnique(P.Name);
		PlayerFilter(Names);
		// each round's shots (whose picked), in the order played
		using FPick = TPair<TSharedPtr<const FOTGHistoryRound>, int32>;
		const FString Picked = ListPlayer;
		auto Pick = [Picked](const TSharedPtr<const FOTGHistoryRound>& Hr) {
			TArray<FPick> L;
			for (int32 i = 0; i < Hr->Shots.Num(); i++)
			{
				const int32 P = Hr->Shots[i].Player;
				if (Picked.IsEmpty() || (Hr->Players.Num() > 1 && Hr->Players.IsValidIndex(P) && Hr->Players[P].Name == Picked)) L.Add({ Hr, i });
			}
			return L;
		};
		auto MakeOf = [](TArray<FPick> L) -> FMake { return [L]() { TArray<FOTGShotRecord> Out; for (const FPick& P : L) { FOTGShotRecord X; if (P.Key->ToShotRecord(P.Value, X)) Out.Add(MoveTemp(X)); } return Out; }; };
		// (every round's, oldest first, for the top's Watch all)
		TArray<FPick> All;
		for (int32 r = Past.Num() - 1; r >= 0; r--) All.Append(Pick(Past[r].Rec));
		int32 Shown = 0;
		const TArray<otg::shots::FSaved> Kept = otg::shots::List();
		for (const otg::history::FSaved& H : Past)
		{
			const TSharedPtr<const FOTGHistoryRound> Hr = H.Rec;
			const TArray<FPick> Mine = Pick(Hr);
			if (!Mine.Num() || Shown >= ReplayListMax) continue;
			const FString Name = ReplayRoundName(*Hr);
			const FMake Make = MakeOf(Mine);
			FButtons Head;
			if (Mine.Num() > 1) Head.Add(QueueButton(Past.Num() > 1 ? TEXT("Watch this round") : FString::Printf(TEXT("Watch all %d in order"), Mine.Num()), Make, 0, Name));
			if (Mine.Num() > 8)
				Head.Add(QueueButton(TEXT("Highlights"), [Hr, Picked]() {
					TArray<FOTGShotRecord> L;
					for (int32 i : otg::history::Highlights(*Hr, 5, Hr->Players.Num() > 1 ? Picked : FString())) { FOTGShotRecord X; if (Hr->ToShotRecord(i, X)) L.Add(MoveTemp(X)); }
					return L;
				}, 0, Name + TEXT("  ·  highlights")));
			Rows.Add({ Name, FString(), Head, true });
			for (int32 k = 0; k < Mine.Num() && Shown < ReplayListMax; k++, Shown++)
			{
				const int32 i = Mine[k].Value;
				FOTGShotRecord Rec;
				if (!Hr->ToShotRecord(i, Rec)) continue;
				FButtons B;
				B.Add(WatchButton(Make, k, Name, [Hr, i](FOTGRoundReplay& X) { FOTGShotRecord S; if (Hr->ToShotRecord(i, S)) X.Play(S, -1, FString()); }));
				if (k + 1 < Mine.Num()) B.Add(QueueButton(TEXT("From here"), Make, k, Name));
				if (bOnline) B.Add({ TEXT("Show everyone"), [Weak, Hr, i]() { FOTGShotRecord X; if (Weak.IsValid() && Hr->ToShotRecord(i, X)) Weak->Replay.Ask(X, -1, FString()); } });
				if (!otg::shots::SavedAs(Rec, Kept).IsEmpty()) B.Add({ TEXT("Saved"), []() {} });
				else B.Add({ TEXT("Save"), [Weak, Hr, i]() {
					FOTGShotRecord X;
					if (!Weak.IsValid() || !Hr->ToShotRecord(i, X)) return;
					FString SavedTo, Msg;
					const bool bOk = SaveRoundShot(X, SavedTo, Msg);
					Weak->HudView.Toast(Msg, 3.f);
					if (!bOk) return;
					FOTGRoundReplay& Rp = Weak->Replay;
					// (the run being watched has it too: its bar says Saved)
					for (int32 q = 0; q < Rp.Queue.Num() && q < Rp.QueueSaved.Num(); q++)
						if (Rp.QueueSaved[q].IsEmpty() && Rp.Queue[q].When == X.When && Rp.Queue[q].Hole == X.Hole && Rp.Queue[q].Stroke == X.Stroke) Rp.QueueSaved[q] = SavedTo;
					if (Rp.InQueue()) Rp.ShowBar();
					Rp.ShowList();
				} });
				Rows.Add({ Rec.Describe(), Small(Rec, false), B });
			}
		}
		const int32 Total = All.Num();
		Rows.Insert(SOTGHud::FReplayRow{ TEXT("Past rounds here"), !Past.Num() ? (ListRange == TEXT("all") ? FString(TEXT("None yet: every round played here is kept, its shots with it")) : FString(TEXT("No rounds here in this time: try Any time")))
			: Total > Shown ? FString::Printf(TEXT("Showing the first %d of %d shots: pick a round, or a shorter time, for the rest (Watch all plays every one)"), Shown, Total)
			: FString::Printf(TEXT("%d shot%s in %d round%s"), Total, Total == 1 ? TEXT("") : TEXT("s"), Past.Num(), Past.Num() == 1 ? TEXT("") : TEXT("s")),
			Past.Num() > 1 ? WatchAll(Total, MakeOf(All), ListRange == TEXT("all") ? FString(TEXT("Every round here")) : ReplayRangeName(ListRange)) : FButtons(), true }, 0);
	}
	const FString Course = !R->Data->CourseName.IsEmpty() ? R->Data->CourseName : R->Data->CourseId.Replace(TEXT("_"), TEXT(" "));
	R->Hud->ShowReplayList(TEXT("Replays  ·  ") + Course,
		bOnline ? FString(TEXT("Watch one yourself, or show it to everyone: they're asked first, and it plays if they all say yes"))
			: FString::Printf(TEXT("Watch one, or a run of them in order (Back and Next between them)%s     %s: close"), bWatch ? TEXT("") : TEXT(", then back to where you were"), *otg::keys::Names(TEXT("replays"))),
		Rows, [Weak]() { if (Weak.IsValid()) Weak->Replay.ToggleList(); }, Filters);
}

// Watching from the menu: the hole, the pin and the weather as they were for the shot (and none of the live
// weather's or the round's own changes). The next shot of a run is often on the same hole in the same
// weather: only what's different is set
void FOTGRoundReplay::SetScene(const FOTGShotRecord& Rec)
{
	AOTGRound* R = Round;
	const int32 At = R->Data->Holes.IndexOfByPredicate([&](const FOTGHole& H) { return H.Number == Rec.Hole; });
	const bool bHole = At != INDEX_NONE && At != R->HoleIndex, bPin = !Rec.Pin.IsEmpty() && Rec.Pin != R->PinName;
	if (bHole) R->HoleIndex = At;
	if (bPin) R->PinName = Rec.Pin;
	FOTGWeather& W = R->Weather;
	const FString Key = Rec.WeatherKey == TEXT("live") ? FString(TEXT("custom")) : Rec.WeatherKey;
	const double Gust = FMath::Max(Rec.GustMph, Rec.WindMph);
	const double Sun = Rec.SunHour < 0 ? -1.0 : FMath::Clamp(double(Rec.SunHour), 5.5, 19.5);
	auto Off = [](double A, double B) { return !FMath::IsNearlyEqual(A, B, 0.01); };
	const bool bSun = Off(R->SunHour, Sun);
	const bool bWeather = W.bLive || W.bRelative || W.Key != Key || Off(W.WindMph, Rec.WindMph) || Off(W.GustMph, Gust) || Off(W.WindFromMet, Rec.WindFromDeg)
		|| Off(W.TempC, Rec.TempC) || Off(W.Humidity, Rec.Humidity) || Off(W.Cloud, Rec.Cloud) || Off(W.RainMm, Rec.RainMm) || Off(W.Fog, Rec.Fog);
	W.Key = Key;
	W.Label = Rec.WeatherLabel;
	W.bLive = false;
	W.bRelative = false;
	W.WindMph = Rec.WindMph;
	W.GustMph = Gust;
	W.WindFromMet = Rec.WindFromDeg;
	W.TempC = Rec.TempC;
	W.Humidity = Rec.Humidity;
	W.Cloud = Rec.Cloud;
	W.RainMm = Rec.RainMm;
	W.Fog = Rec.Fog;
	if (bHole || bPin) R->PlaceHoleMarks();
	if (bSun) R->SetSunHour(Rec.SunHour);   // (and the weather on the scene)
	else if (bWeather) R->WeatherChanged();
}

bool FOTGRoundReplay::BeginWatch(const FString& Path, const FString& RoundFile, int32 ShotIdx, bool bAll)
{
	AOTGRound* R = Round;
	FOTGShotRecord Rec;
	if (!otg::shots::Load(Path, Rec)) { bWatch = false; R->HudView.Toast(TEXT("That saved shot couldn't be read"), 5.f); return false; }
	bWatch = true;
	Speed = 1.0;
	// the run it's one of: its round's shots, in the order played, or the ones saved on this course, oldest first
	Queue.Reset();
	QueueSaved.Reset();
	QueueAt = -1;
	QueueNextIn = -1;
	bQueueAuto = bAll;
	const TArray<otg::shots::FSaved> Kept = otg::shots::List();
	FOTGHistoryRound H;
	if (!RoundFile.IsEmpty() && otg::history::Load(RoundFile, H))
	{
		for (int32 i = 0; i < H.Shots.Num(); i++)
		{
			FOTGShotRecord X;
			if (!H.ToShotRecord(i, X) || !X.IsValid()) continue;
			if (i == ShotIdx) QueueAt = Queue.Num();
			QueueSaved.Add(otg::shots::SavedAs(X, Kept));
			Queue.Add(MoveTemp(X));
		}
		QueueName = ReplayRoundName(H);
		ListView = EListView::Past;
		ListRound = RoundFile;
	}
	else
	{
		for (int32 i = Kept.Num() - 1; i >= 0; i--)
		{
			if (Kept[i].Rec.CourseId != Rec.CourseId) continue;
			if (FPaths::IsSamePath(Kept[i].Path, Path)) QueueAt = Queue.Num();
			Queue.Add(Kept[i].Rec);
			QueueSaved.Add(Kept[i].Path);
		}
		QueueName = TEXT("Saved shots");
		ListView = EListView::Saved;
	}
	// (not one of them after all: on its own)
	if (!InQueue()) { Queue = { Rec }; QueueSaved = { otg::shots::SavedAs(Rec, Kept) }; QueueAt = 0; }
	Playing = Rec = Queue[QueueAt];
	SetScene(Rec);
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
		R->Hud->SetKeysLine(FString::Printf(TEXT("%s: skip / the next     %s: every replay on this course     %s: save this shot     %s: free view     %s: menu"), *otg::keys::Names(TEXT("continue")),
			*otg::keys::Names(TEXT("replays")), *otg::keys::Names(TEXT("save_shot")), *otg::keys::Names(TEXT("free_view")), *otg::keys::Names(TEXT("menu"))));
	}
	R->HudView.UpdateHudInfo();
	WatchIn = 1.5;
	UE_LOG(LogOTGRound, Display, TEXT("Watching a shot from the menu: %s (%d points), %d of %d (%s)"), *Path, Rec.Points.Num(), QueueAt + 1, Queue.Num(), *QueueName);
	return true;
}

void FOTGRoundReplay::Tick(float Dt)
{
	if (InstantIn >= 0 && !Round->bPaused)
	{
		InstantIn -= Dt;
		if (InstantIn <= 0)
		{
			InstantIn = -1;
			if (!bListOpen && !InQueue() && CanReplay() && !Round->PendingShot && Round->Phase != AOTGRound::EPhase::Ready)
			{
				StartLast();
				bInstant = bOn;
			}
		}
	}
	// (testing, -replaylisttest: a test shot played, then the replays list (H) photographed in each of
	// its views - replays_round, replays_saved, replays_past, replays_past_round (the newest past round
	// picked) - and the game closed)
	static const bool bListTest = FParse::Param(FCommandLine::Get(), TEXT("replaylisttest"));
	if (bListTest && !Round->bPaused)
	{
		static double T = 0;
		static int32 Step = 0;
		T += Dt;
		auto Shot = [](const TCHAR* Name) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), Name)); };
		AOTGRound* R = Round;
		if (Step == 0 && T > 8 && R->Phase == AOTGRound::EPhase::Ready) { R->TestShot(); Step++; }
		else if (Step == 1 && RoundShots.Num() && R->Phase != AOTGRound::EPhase::Flying) { T = 0; Step++; }
		else if (Step == 2 && T > 2) { ListView = EListView::Round; ShowList(); Step++; }
		else if (Step == 3 && T > 3.5) { Shot(TEXT("replays_round")); Step++; }
		else if (Step == 4 && T > 4.5) { ListView = EListView::Saved; ShowList(); Step++; }
		else if (Step == 5 && T > 6) { Shot(TEXT("replays_saved")); Step++; }
		else if (Step == 6 && T > 7) { ListView = EListView::Past; ListRound.Reset(); ShowList(); Step++; }
		else if (Step == 7 && T > 8.5) { Shot(TEXT("replays_past")); Step++; }
		else if (Step == 8 && T > 9.5)
		{
			// (the newest past round picked, then watched in order: the bar at its first shot, and on the second)
			for (const otg::history::FSaved& H : otg::history::List())
				if (H.Rec && R->Data && H.Rec->CourseId == R->Data->CourseId && H.Path != R->History.Path && H.Rec->Shots.Num()) { ListRound = H.Path; break; }
			ShowList();
			Step++;
		}
		else if (Step == 9 && T > 11) { Shot(TEXT("replays_past_round")); Step++; }
		else if (Step == 10 && T > 12)
		{
			TArray<FOTGShotRecord> L;
			for (const otg::history::FSaved& H : otg::history::List())
				if (H.Path == ListRound) for (int32 i = 0; i < H.Rec->Shots.Num(); i++) { FOTGShotRecord X; if (H.Rec->ToShotRecord(i, X)) L.Add(X); }
			PlayQueue(MoveTemp(L), 0, TEXT("test round"));
			Step++;
		}
		else if (Step == 11 && T > 14) { Shot(TEXT("replays_queue_playing")); Step++; }
		else if (Step == 12 && !bOn && InQueue()) { T = 0; Step++; }
		else if (Step == 13 && T > 0.5) { Shot(TEXT("replays_queue_next")); Step++; }
		else if (Step == 14 && T > 1.5 && bOn) { Shot(TEXT("replays_queue_second")); UE_LOG(LogOTGRound, Display, TEXT("Replay list test: queue at %d of %d"), QueueAt + 1, Queue.Num()); Step++; }
		else if (Step == 15) { T = 0; Step++; }
		else if (Step == 16 && T > 1) { UE_LOG(LogOTGRound, Display, TEXT("Replay list test done")); FPlatformMisc::RequestExit(false, TEXT("replaylisttest")); Step++; }
	}
	// (testing, -watchtest[=<course>]: the round it was opened on from History - SOTGMainMenu::HistoryTest - its bar,
	// the next shot, the list (H) over it, another picked from it, a shot saved and taken off again -
	// watch_first, _next, _list, _saved, _picked - and the game closed)
	static const bool bWatchTest = FCString::Strifind(FCommandLine::Get(), TEXT("-watchtest")) != nullptr;
	if (bWatchTest && bWatch && !Round->bHeld && !Round->bPaused)
	{
		static double T = 0;
		static int32 Step = 0;
		T += Dt;
		auto Shot = [&](const TCHAR* Name) {
			if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), Name));
			UE_LOG(LogOTGRound, Display, TEXT("watchtest %s: %d of %d, hole %d (course's %d), pin %s, on %d, paused %d, list %d, wind %.1f, %s"), Name, QueueAt + 1, Queue.Num(), Playing.Hole, Round->Hole().Number, *Round->PinName, bOn, bPaused, bListOpen, Round->Weather.WindMph, *Playing.Describe());
		};
		auto Next = [&]() { T = 0; Step++; };
		if (Step == 0 && bOn && T > 3) { Shot(TEXT("watch_first")); Next(); }
		else if (Step == 1 && T > 1) { Round->Continue(); Next(); }                    // (Enter: to where it stops)
		else if (Step == 2 && !bOn && T > 1) { Shot(TEXT("watch_stopped")); Next(); }
		else if (Step == 3 && T > 1) { Round->Continue(); Next(); }                    // (Enter: the next)
		else if (Step == 4 && T > 1.5) { Shot(TEXT("watch_next")); Next(); }
		else if (Step == 5 && T > 0.5) { ToggleList(); Next(); }                        // (H)
		else if (Step == 6 && T > 1.5) { Shot(TEXT("watch_list")); Next(); }
		else if (Step == 7 && T > 1)
		{
			SaveLast();                                                                 // (K)
			UE_LOG(LogOTGRound, Display, TEXT("watchtest saved: %s; found again: %s"), *QueueSaved[QueueAt], *otg::shots::SavedAs(Queue[QueueAt], otg::shots::List()));
			Next();
		}
		else if (Step == 8 && T > 1.5)
		{
			Shot(TEXT("watch_saved"));
			if (!QueueSaved[QueueAt].IsEmpty()) IFileManager::Get().Delete(*QueueSaved[QueueAt]);
			Next();
		}
		else if (Step == 9 && T > 1) { ToggleList(); UE_LOG(LogOTGRound, Display, TEXT("watchtest list closed: on %d, paused %d"), bOn, bPaused); Next(); }
		else if (Step == 10 && T > 1) { TArray<FOTGShotRecord> L = Queue; PlayQueue(MoveTemp(L), Queue.Num() - 1, QueueName); Next(); }   // (the last shot: another hole)
		else if (Step == 11 && T > 2) { Shot(TEXT("watch_picked")); Next(); }
		else if (Step == 12 && T > 1) { UE_LOG(LogOTGRound, Display, TEXT("watchtest done")); FPlatformMisc::RequestExit(false, TEXT("watchtest")); Next(); }
	}
	// ---- a replay shown to everyone
	if (Share != EShare::None)
	{
		UOTGNetSubsystem* N = UOTGNetSubsystem::Get(Round);
		auto Here = [N](int32 Id) { const FOTGNetPlayer* P = N ? N->Player(Id) : nullptr; return P && P->bConnected; };
		if (!N || !N->InSession() || !Round->Online.bOn) { Share = EShare::None; if (Round->Hud) Round->Hud->HideReplayBar(); }
		else if (Share == EShare::Asking)
		{
			// (anyone who's left isn't waited for)
			for (auto It = Wanted.CreateIterator(); It; ++It) if (!Here(*It)) It.RemoveCurrent();
			AskLeft -= Dt;
			const TSet<int32> Missing = Wanted.Difference(Said);
			if (!Missing.Num())
			{
				SendNet(TEXT("rp_go"), [this](FJsonObject& M) { M.SetNumberField(TEXT("speed"), Speed); });
				Share = Wanted.Num() ? EShare::Leading : EShare::None;
				PlayingRound = AskedRound;
				PlayingFile = AskedFile;
				Start(Asked);
				Round->HudView.Toast(Wanted.Num() ? TEXT("Everyone said yes: they're watching with you") : TEXT("Nobody else is here: just you watching"), 3.f);
			}
			else if (AskLeft <= 0)
			{
				TArray<FString> Names;
				for (int32 Id : Missing) Names.Add(PlayerName(Id));
				EndShare(FString::Join(Names, TEXT(", ")) + (Missing.Num() > 1 ? TEXT(" didn't answer") : TEXT(" didn't answer")) + TEXT(": no replay"));
			}
			else if (Round->Hud)
			{
				TArray<FString> Names;
				for (int32 Id : Missing) Names.Add(PlayerName(Id));
				TWeakObjectPtr<AOTGRound> Weak(Round);
				Round->Hud->ShowReplayBar(TEXT("Asking everyone to watch  ·  ") + Asked.Describe(),
					FString::Printf(TEXT("Waiting for %s  (%d s)"), *FString::Join(Names, TEXT(", ")), FMath::CeilToInt(AskLeft)),
					{ { TEXT("Cancel"), [Weak]() { if (Weak.IsValid()) Weak->Replay.EndShare(TEXT("")); } } });
			}
		}
		else if (Share == EShare::Leading)
		{
			// (the others kept in step: where it's up to, twice a second)
			if (bOn && (SyncIn -= Dt) <= 0) { SyncIn = 0.5; SendSync(); }
		}
		else if (!Here(LeaderId)) EndShare(PlayerName(LeaderId) + TEXT(" has left: the replay's over"));
	}
	if (!bOn && InQueue() && bQueueAuto && QueueAt + 1 == Queue.Num() && Round->Phase == AOTGRound::EPhase::Done)
	{
		if (QueueNextIn < 0) QueueNextIn = 2.;
		if (!Round->bPaused && (QueueNextIn -= Dt) <= 0) BackToRound();
		return;
	}
	if (QueueNextIn > 0 && !bOn && InQueue() && !Round->bPaused)
	{
		QueueNextIn -= Dt;
		if (QueueNextIn <= 0) QueueStep(1);
	}
	if (!bWatch || bOn || WatchIn < 0 || Round->bHeld || Round->bPaused) return;
	// (once the course is shown: behind the ball at once, not the hole's fly-over, then the shot)
	if (Round->Camera.OverviewLeft > 0 || WatchIn >= 1.5)
	{
		Round->Camera.OverviewLeft = 0;
		Round->Flyover.Stop(false);
		if (!Round->Camera.bFreeView) Round->Camera.AddressView(true);
	}
	WatchIn -= Dt;
	if (WatchIn < 0) Start(Playing);
}

// ------------------------------------------------------------------ shown to everyone (online)

FString FOTGRoundReplay::PlayerName(int32 Id) const
{
	const UOTGNetSubsystem* N = UOTGNetSubsystem::Get(Round);
	const FOTGNetPlayer* P = N ? N->Player(Id) : nullptr;
	return P ? P->Name : FString(TEXT("Someone"));
}

void FOTGRoundReplay::SendNet(const TCHAR* Kind, TFunction<void(FJsonObject&)> Fill) const
{
	UOTGNetSubsystem* N = UOTGNetSubsystem::Get(Round);
	if (!N || !N->InSession()) return;
	TSharedRef<FJsonObject> M = MakeShared<FJsonObject>();
	M->SetStringField(TEXT("k"), Kind);
	M->SetNumberField(TEXT("rid"), ShareId);
	M->SetNumberField(TEXT("hole"), Round->HoleIndex);
	if (Fill) Fill(*M);
	N->SendGame(M);
}

void FOTGRoundReplay::SendSync() const
{
	SendNet(TEXT("rp_sync"), [this](FJsonObject& M) {
		M.SetNumberField(TEXT("t"), Round->AnimT);
		M.SetNumberField(TEXT("speed"), Speed);
		M.SetBoolField(TEXT("paused"), bPaused);
		M.SetBoolField(TEXT("on"), bOn);
	});
}

// Asked: every other player's yes wanted (Tick waits for it)
void FOTGRoundReplay::Ask(const FOTGShotRecord& Rec, int32 RoundIdx, const FString& File)
{
	AOTGRound* R = Round;
	UOTGNetSubsystem* N = UOTGNetSubsystem::Get(R);
	if (!R->Online.bOn || !N || !N->InSession()) { Play(Rec, RoundIdx, File); return; }
	if (Share != EShare::None) { R->HudView.Toast(TEXT("A replay's already being shared"), 2.f); return; }
	if (bOn) Finished();
	FString Why;
	if (!CanPlay(&Why)) { R->HudView.Toast(Why, 2.f); return; }
	Wanted.Reset();
	Said.Reset();
	for (const FOTGNetPlayer& P : N->Players()) if (P.bConnected && P.Id != N->LocalId()) Wanted.Add(P.Id);
	if (!Wanted.Num()) { Play(Rec, RoundIdx, File); return; }
	ShareId = FMath::RandRange(1, 1 << 30);
	LeaderId = N->LocalId();
	Asked = Rec;
	AskedRound = RoundIdx;
	AskedFile = File;
	AskLeft = 30;
	Share = EShare::Asking;
	bListOpen = false;
	if (R->Hud) R->Hud->HideReplayList();
	const TArray<uint8> Bytes = otg::shots::Encode(Rec);
	SendNet(TEXT("rp_ask"), [&](FJsonObject& M) { M.SetStringField(TEXT("rec"), FBase64::Encode(Bytes)); });
	UE_LOG(LogOTGRound, Display, TEXT("Replay shown to everyone: asked %d player(s) (%d bytes)"), Wanted.Num(), Bytes.Num());
}

// Over for everyone (Why: told to them all; empty, cancelled)
void FOTGRoundReplay::EndShare(const FString& Why)
{
	const EShare Was = Share;
	if (Was == EShare::Asking || Was == EShare::Leading) SendNet(TEXT("rp_end"), [&](FJsonObject& M) { M.SetStringField(TEXT("why"), Why); });
	Share = EShare::None;
	if (bOn) Stop();
	if (Round->Hud) Round->Hud->HideReplayBar();
	if (Round->Phase == AOTGRound::EPhase::Ready && !Round->Camera.bFreeView && Was != EShare::Asking) Round->Camera.AddressView(true);
	if (!Why.IsEmpty()) Round->HudView.Toast(Why, 4.f);
}

void FOTGRoundReplay::AnswerAsk(bool bYes)
{
	UE_LOG(LogOTGRound, Display, TEXT("Shared replay: answered %s"), bYes ? TEXT("yes") : TEXT("no"));
	SendNet(TEXT("rp_ans"), [bYes](FJsonObject& M) { M.SetBoolField(TEXT("yes"), bYes); });
	if (!bYes) { Share = EShare::None; if (Round->Hud) Round->Hud->HideReplayBar(); return; }
	if (Round->Hud) Round->Hud->ShowReplayBar(TEXT("Waiting for everyone  ·  ") + Asked.Describe(), FString::Printf(TEXT("It plays once everyone's said yes: %s controls it"), *PlayerName(LeaderId)), {});
}

// A replay's message from another computer (FOTGRoundNet::Tick passes them straight on)
void FOTGRoundReplay::OnNet(const TSharedPtr<FJsonObject>& M)
{
	AOTGRound* R = Round;
	FString K;
	M->TryGetStringField(TEXT("k"), K);
	double D = 0;
	M->TryGetNumberField(TEXT("p"), D);
	const int32 From = int32(D);
	M->TryGetNumberField(TEXT("rid"), D);
	const int32 Id = int32(D);
	// (asked: shown to the player, who says yes or no)
	if (K == TEXT("rp_ask"))
	{
		FString B64;
		TArray<uint8> Bytes;
		FOTGShotRecord Rec;
		if (!M->TryGetStringField(TEXT("rec"), B64) || !FBase64::Decode(B64, Bytes) || !otg::shots::Decode(Bytes, Rec)) return;
		// (busy with one of their own: it's put away; another's already being shared: no)
		if (Share == EShare::Leading || Share == EShare::Following) { const int32 Keep = ShareId; ShareId = Id; SendNet(TEXT("rp_ans"), [](FJsonObject& X) { X.SetBoolField(TEXT("yes"), false); }); ShareId = Keep; return; }
		if (Share == EShare::Asking) EndShare(TEXT(""));
		ShareId = Id;
		LeaderId = From;
		Asked = Rec;
		AskedRound = -1;
		AskedFile.Reset();
		Share = EShare::Answered;
		bListOpen = false;
		UE_LOG(LogOTGRound, Display, TEXT("%s asks to show everyone a replay: %s"), *PlayerName(From), *Rec.Describe());
		if (R->Hud)
		{
			R->Hud->HideReplayList();
			TWeakObjectPtr<AOTGRound> Weak(R);
			R->Hud->ShowReplayBar(FString::Printf(TEXT("%s wants to show everyone a replay"), *PlayerName(From)),
				Rec.Describe() + (Rec.Player.IsEmpty() ? FString() : TEXT("  ·  ") + Rec.Player) + TEXT("     It plays only if everyone says yes"),
				{ { TEXT("Watch it"), [Weak]() { if (Weak.IsValid()) Weak->Replay.AnswerAsk(true); }, true },
				  { TEXT("No thanks"), [Weak]() { if (Weak.IsValid()) Weak->Replay.AnswerAsk(false); } } });
			// (testing, -netreplayanswer=yes|no: answered by itself, 3 s on - yes,no: the first time yes, then no)
			FString Auto;
			if (FParse::Value(FCommandLine::Get(), TEXT("netreplayanswer="), Auto, false))
			{
				static int32 Asks = 0;
				TArray<FString> Each;
				Auto.ParseIntoArray(Each, TEXT(","));
				Auto = Each.Num() ? Each[FMath::Min(Asks++, Each.Num() - 1)] : FString();
				FTimerHandle H;
				R->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(R, [R, Auto, Id]() {
					if (R->Replay.Share == EShare::Answered && R->Replay.ShareId == Id) R->Replay.AnswerAsk(Auto == TEXT("yes"));
				}), 3.f, false);
			}
		}
		return;
	}
	if (Id != ShareId) return;
	if (K == TEXT("rp_ans") && Share == EShare::Asking)
	{
		bool bYes = false;
		M->TryGetBoolField(TEXT("yes"), bYes);
		if (bYes) Said.Add(From);
		else EndShare(PlayerName(From) + TEXT(" doesn't want to watch: no replay for anyone"));
		return;
	}
	if (!IsFollowing() || From != LeaderId) return;
	if (K == TEXT("rp_go"))
	{
		M->TryGetNumberField(TEXT("speed"), Speed);
		Share = EShare::Following;
		UE_LOG(LogOTGRound, Display, TEXT("Replay shown by %s: watching (%s)"), *PlayerName(LeaderId), *Asked.Describe());
		if (bOn) Finished();
		PlayingRound = -1;
		PlayingFile.Reset();
		Start(Asked);
	}
	else if (K == TEXT("rp_again") && Share == EShare::Following)
	{
		M->TryGetNumberField(TEXT("speed"), Speed);
		if (bOn) Finished();
		Start(Asked);
	}
	else if (K == TEXT("rp_sync") && Share == EShare::Following)
	{
		double T = 0;
		bool bLeaderOn = true, bP = false;
		M->TryGetNumberField(TEXT("t"), T);
		M->TryGetNumberField(TEXT("speed"), Speed);
		M->TryGetBoolField(TEXT("paused"), bP);
		M->TryGetBoolField(TEXT("on"), bLeaderOn);
		const bool bWasPaused = bPaused;
		bPaused = bP;
		// (in step: more than a fifth of a second off and it's put where theirs is)
		if (bOn && bLeaderOn && FMath::Abs(R->AnimT - T) > 0.2) R->AnimT = T;
		if (bOn && (bWasPaused != bPaused || true)) ShowBar();
		if (R->Hud && bOn) R->Hud->SetReplayTag(true, Playing.Describe() + (Speed < 0.99 ? TEXT("  ·  ") + ReplaySpeedName(Speed) : FString()));
	}
	else if (K == TEXT("rp_end"))
	{
		FString Why;
		M->TryGetStringField(TEXT("why"), Why);
		UE_LOG(LogOTGRound, Display, TEXT("Shared replay over: %s"), Why.IsEmpty() ? TEXT("ended by its player") : *Why);
		Share = EShare::None;
		if (bOn) Stop();
		if (R->Hud) R->Hud->HideReplayBar();
		if (R->Phase == AOTGRound::EPhase::Ready && !R->Camera.bFreeView) R->Camera.AddressView(true);
		if (!Why.IsEmpty()) R->HudView.Toast(Why, 4.f);
		else R->HudView.Toast(FString::Printf(TEXT("%s ended the replay"), *PlayerName(LeaderId)), 2.5f);
	}
}

void AOTGRound::PlaceHudPart(const FString& Part, const FString& Place)
{
	if (Part == TEXT("reset")) { otg::prefs::ResetHudPlaces(); SOTGHud::SetShotPlace(TEXT("bottom")); }
	else if (Part == TEXT("shots")) SOTGHud::SetShotPlace(Place);
	else otg::prefs::SetHudPlace(Part, Place);
	if (Hud) Hud->ReloadLayout();
}
