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
#include "App/OTGNetSubsystem.h"
#include "Dom/JsonObject.h"
#include "Misc/Base64.h"
#include "TimerManager.h"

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
	bPaused = false;
	SyncIn = 0;
	if (R->Hud)
	{
		R->Hud->HideChoice();
		R->Hud->HideReplayList();
		bListOpen = false;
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
	ShowBar();
}

void FOTGRoundReplay::Finished()
{
	if (!bOn) return;
	bOn = false;
	bPaused = false;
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

void FOTGRoundReplay::BackToRound()
{
	if (IsFollowing()) return;
	if (Share == EShare::Leading) { SendNet(TEXT("rp_end")); Share = EShare::None; }
	if (bOn) Stop();
	if (Round->Hud) Round->Hud->HideReplayBar();
	if (Round->Phase == AOTGRound::EPhase::Ready && !Round->Camera.bFreeView) Round->Camera.AddressView(true);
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

void FOTGRoundReplay::SaveLast()
{
	AOTGRound* R = Round;
	if (bWatch) return;
	if (!RoundShots.Num()) { R->HudView.Toast(TEXT("No shot to save yet"), 2.f); return; }
	FString Msg;
	const bool bOk = SaveRoundShot(RoundShots.Last(), RoundSaved.Last(), Msg);
	R->HudView.Toast(Msg, 3.f);
	if (!bOk) return;
	if (R->Hud && R->Hud->IsReplayBarShown() && !IsFollowing()) ShowBar();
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

// ------------------------------------------------------------------ the replays list (H)

void FOTGRoundReplay::ToggleList()
{
	if (bListOpen) { bListOpen = false; if (Round->Hud) Round->Hud->HideReplayList(); return; }
	ShowList();
}

void FOTGRoundReplay::ShowList()
{
	AOTGRound* R = Round;
	if (!R->Hud || !R->Data) return;
	FString Why;
	if (bWatch || R->bRange) { R->HudView.Toast(bWatch ? TEXT("Watching a saved shot: the menu has the rest") : TEXT("No replays at the driving range"), 2.f); return; }
	if (IsFollowing()) { R->HudView.Toast(TEXT("Someone else's replay is on"), 2.f); return; }
	bListOpen = true;
	TWeakObjectPtr<AOTGRound> Weak(R);
	const bool bOnline = R->Online.bOn;
	TArray<SOTGHud::FReplayRow> Rows;
	auto Buttons = [&](const FOTGShotRecord& Rec, int32 RoundIdx, const FString& File, bool bCanSave) {
		TArray<SOTGHud::FReplayButton> B;
		B.Add({ TEXT("Watch"), [Weak, Rec, RoundIdx, File]() { if (Weak.IsValid()) Weak->Replay.Play(Rec, RoundIdx, File); }, true });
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
		if (!Rec.Player.IsEmpty()) P.Add(Rec.Player);
		P.Add(FString::Printf(TEXT("stroke %d from the %s"), Rec.Stroke, *Rec.Lie.ToLower()));
		if (!Rec.Title.IsEmpty()) P.Insert(Rec.Title, 0);
		P.Add(Rec.WhenText(!bDate ? false : true));
		if (!bDate) P.Pop();
		return FString::Join(P, TEXT("  ·  "));
	};
	// this round's, newest first
	Rows.Add({ TEXT("This round"), RoundShots.Num() ? FString() : FString(TEXT("No shots yet: each one played lands here")), {}, true });
	for (int32 i = RoundShots.Num() - 1; i >= 0; i--)
		Rows.Add({ RoundShots[i].Describe(), Small(RoundShots[i], false), Buttons(RoundShots[i], i, FString(), true) });
	// saved on this course (not the ones saved from this round: they're above)
	TArray<SOTGHud::FReplayRow> SavedRows;
	int64 Bytes = 0;
	for (const otg::shots::FSaved& S : otg::shots::List())
	{
		if (S.Rec.CourseId != R->Data->CourseId || RoundSaved.Contains(S.Path)) continue;
		Bytes += S.Bytes;
		SavedRows.Add({ S.Rec.Describe(), Small(S.Rec, true), Buttons(S.Rec, -1, S.Path, false) });
	}
	Rows.Add({ TEXT("Saved on this course"), SavedRows.Num() ? FString::Printf(TEXT("%d saved  ·  %s"), SavedRows.Num(), *ReplaySizeText(Bytes)) : FString(TEXT("None yet: save a shot from its replay (or the list above)")), {}, true });
	Rows.Append(SavedRows);
	const FString Course = !R->Data->CourseName.IsEmpty() ? R->Data->CourseName : R->Data->CourseId.Replace(TEXT("_"), TEXT(" "));
	R->Hud->ShowReplayList(TEXT("Replays  ·  ") + Course,
		bOnline ? FString(TEXT("Watch one yourself, or show it to everyone: they're asked first, and it plays if they all say yes"))
			: FString::Printf(TEXT("Watch any of them now, then back to where you were     %s: close"), *otg::keys::Names(TEXT("replays"))),
		Rows, [Weak]() { if (Weak.IsValid()) Weak->Replay.ToggleList(); });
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
