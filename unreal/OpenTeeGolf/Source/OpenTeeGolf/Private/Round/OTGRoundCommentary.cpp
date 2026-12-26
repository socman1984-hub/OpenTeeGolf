// The commentators (FOTGRoundCommentary, OTGRoundParts.h): what's just happened in the round - a hole
// starting, a shot struck, a ball holed - told to the course helper (lib/commentary.js:
// /api/helper/commentary/script), which answers with the lines to say, who says each, in which voice
// and when: at once, a second into the ball's flight, or as it stops. The game knows where a shot will
// finish the moment it's struck, so the lines and their voices are made while the ball is in the air
// (/api/helper/caddie/say, lib/voice.js) and said on time. One commentator or two, serious, funny or
// mean, every shot or only the ones worth a word: the menu's Commentary page and the round menu's Settings.
// A round on a course, each player named as the turn changes when there are several (here or online, taking
// turns), and the driving range's games (a word on each ball as it stops) - not the putt-putt, the range's
// plain practice or a shot watched again.
// -commentarytest: a hole's worth of made-up calls a few seconds into a round - an introduction, a drive,
// a ball in the water, an approach close, a birdie - to hear the voices and their timing (the log has each
// line and how long after it was asked for it was said) without hitting a ball.
// On top of the stock lines, a line of the moment (/api/helper/commentary/colour): the caddie's model is
// told the round so far and writes a sentence about what's just happened. It's asked for with the stock
// lines; if it's back before its place has gone by it's said in the analyst's stock line's place (or
// after the lead's, with one commentator) - too late, it's dropped and the stock lines stand.
// Or the model writes most of it (/api/helper/commentary/talk): introductions, what came of each shot, the
// score. The stock lines are asked for all the same, and said if it's too late (Held, TalkIn). A ball that's
// going in has its score's talk asked for as it's struck.
// Each shot is judged by the player's level (the "Judge me as" setting, or their handicap): sent with it.
// Under them, the crowd: applause for a good one, a roar for the big ones, a groan for the water - its
// clip said with the lines (public/sounds/crowd, CC0 recordings), played on its own on its moment. A
// setting of its own turns it off (the Commentary page, the round menu).
// The caddie and the commentators take turns: a commentator waits for the caddie to finish, the
// caddie's unasked thoughts wait for the commentators, and a question of the player's own quiets them.
// Two recorded ahead of time (Arthur and Walt, lib/recorded.js) may be chosen as a pair: the helper gives them lines of
// their own, nothing's written for them, and they name no players.
// Two commentators answer each other: each line says how soon after the one before it comes (a quick
// reply, a beat before a punchline, cutting straight in) and how big a moment it is - the big ones said
// quicker by the voice, and played a touch higher and louder here.

#include "Round/OTGRound.h"
#include "App/OTGPrefs.h"
#include "App/OTGHelperSubsystem.h"
#include "UI/OTGUnits.h"
#include "Sound/SoundWaveProcedural.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGCommentary, Log, All);

#include "Round/OTGRoundShared.h"

namespace
{
	FString CommentaryJson(const TSharedRef<FJsonObject>& J)
	{
		FString S;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&S);
		FJsonSerializer::Serialize(J, W);
		return S;
	}
	UOTGHelperSubsystem* CommentaryHelper(const AOTGRound* R)
	{
		const UGameInstance* GI = R ? R->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
	}
}

void FOTGRoundCommentary::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Wave);
	Collector.AddReferencedObject(Sound);
	Collector.AddReferencedObject(PrevWave);
	Collector.AddReferencedObject(PrevSound);
	Collector.AddReferencedObject(UnderWave);
	Collector.AddReferencedObject(UnderSound);
	Collector.AddReferencedObject(CrowdWave);
	Collector.AddReferencedObject(CrowdSound);
}

// (a round on a course, the commentary wanted, and sound there to hear it)
bool FOTGRoundCommentary::Wanted() const
{
	const AOTGRound* R = Round;
	return R && R->Data && !R->bMini && !R->Replay.bWatch && (bTesting || otg::prefs::Commentary() != TEXT("off")) && !FParse::Param(FCommandLine::Get(), TEXT("nosound"));
}

bool FOTGRoundCommentary::Speaking() const { return FPlatformTime::Seconds() < PlayUntil; }
bool FOTGRoundCommentary::Busy() const { return Speaking() || Lines.Num() > 0 || Asking > 0; }

// ------------------------------------------------------------------ what's happened

void FOTGRoundCommentary::HoleStart(double LengthM)
{
	AOTGRound* R = Round;
	if (!Wanted() || R->bRange || R->bQuietStart || !R->Data->Holes.IsValidIndex(R->HoleIndex)) return;
	// (a new hole: what was still to be said of the last is left unsaid - but its score, which comes a moment
	// before, is heard first)
	Lines.RemoveAll([this](const FLine& X) { return X.AskId != ScoreId; });
	const FOTGHole& H = R->Hole();
	TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
	F->SetNumberField(TEXT("hole"), H.Number);
	F->SetNumberField(TEXT("par"), H.Par);
	F->SetNumberField(TEXT("length"), LengthM);
	F->SetBoolField(TEXT("first"), R->HolesStarted.Num() <= 1);
	F->SetStringField(TEXT("course"), R->Data->CourseName);
	// (a model on this computer loaded now, if one's to write: the first time takes it several seconds)
	if (R->HolesStarted.Num() <= 1 && otg::prefs::CommentaryWriting() != TEXT("stock") && otg::prefs::CaddieBrain() != TEXT("plain"))
		if (UOTGHelperSubsystem* HS = CommentaryHelper(R))
		{
			TSharedRef<FJsonObject> W = MakeShared<FJsonObject>();
			W->SetStringField(TEXT("brain"), otg::prefs::CaddieBrain());
			W->SetStringField(TEXT("voice"), otg::prefs::Voice(TEXT("CommentaryVoice1")));
			HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/warm"), CommentaryJson(W), [](int32, TSharedPtr<FJsonValue>, const FString&) {});
		}
	if (R->HolesStarted.Num() <= 1) WelcomeId = AskSeq + 1;
	Ask(TEXT("intro"), F);
}

void FOTGRoundCommentary::ShotStruck()
{
	AOTGRound* R = Round;
	// (a new shot: whatever was being said of the last one stops)
	Hush();
	if (!Wanted() || R->bRange || !R->bHasRes || !R->Data->Holes.IsValidIndex(R->HoleIndex)) return;
	const otg::ShotResult& Res = R->Res;
	const otg::V3 Pn = R->Pin();
	TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
	F->SetNumberField(TEXT("hole"), R->Hole().Number);
	F->SetNumberField(TEXT("par"), R->Hole().Par);
	F->SetStringField(TEXT("from"), SurfaceDisplay(R->Lie));
	F->SetStringField(TEXT("finish"), SurfaceDisplay(R->Course.SurfaceAt(Res.rest.x, Res.rest.z)));
	F->SetStringField(TEXT("result"), UTF8_TO_TCHAR(Res.result.c_str()));
	F->SetNumberField(TEXT("toPinBefore"), Dist(R->PrevBall, Pn));
	F->SetNumberField(TEXT("toPinAfter"), Dist(Res.rest, Pn));
	F->SetNumberField(TEXT("carry"), Res.carry);
	F->SetNumberField(TEXT("total"), Res.total);
	F->SetNumberField(TEXT("flightSeconds"), Res.flightTime);
	// (off a tree, a rock, a building: a word on it - the flagstick's its own luck)
	bool bTree = false;
	for (const std::string& Hit : Res.treeHits) if (Hit != "pole" && Hit != "leaves") bTree = true;
	F->SetBoolField(TEXT("tree"), bTree);
	FlyShot(F);
	// (it's going in: what's said of the score can be written while it's on its way)
	if (Res.result == "holed" && !R->bPractice && otg::prefs::CommentaryWriting() == TEXT("talk"))
	{
		HolingId = ++AskSeq;
		HolingStrokes = R->Strokes;
		AskTalk(TEXT("holed"), Telling(TEXT("holed"), HoledFacts(R->Strokes), HolingId), HolingId, 14000);
	}
}

// (a ball holed by a shot played, or by auto-putt's counted putts: then there's no last shot to speak of)
TSharedRef<FJsonObject> FOTGRoundCommentary::HoledFacts(int32 Strokes) const
{
	const AOTGRound* R = Round;
	const bool bShot = R->bHasRes && R->Res.result == "holed";
	TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
	F->SetNumberField(TEXT("hole"), R->Hole().Number);
	F->SetNumberField(TEXT("par"), R->Hole().Par);
	F->SetNumberField(TEXT("index"), R->Hole().Index);   // (where the player's level gives a stroke)
	F->SetNumberField(TEXT("strokes"), Strokes);
	F->SetBoolField(TEXT("fromGreen"), !bShot || R->Lie == otg::Surface::Green);
	F->SetNumberField(TEXT("lastShot"), bShot ? Dist(R->PrevBall, R->Pin()) : 0.0);
	return F;
}

void FOTGRoundCommentary::FlyShot(const TSharedRef<FJsonObject>& Facts, double FakeAir)
{
	ShotAt = FPlatformTime::Seconds();
	bFlying = true;
	bStopped = false;
	FakeStopAt = FakeAir >= 0 ? ShotAt + FakeAir : 0;
	Ask(TEXT("shot"), Facts);
}

// A ball in one of the driving range's games, as it stops: what the game says of it on screen ("Bullseye!
// 10 points", "doesn't count") is what the commentators go by, and whether that ended the game
void FOTGRoundCommentary::RangeBall(const FString& Kind, const FString& Say, bool bOver, bool bNewBest)
{
	AOTGRound* R = Round;
	if (!Wanted() || !R->bRange || Say.IsEmpty()) return;
	TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
	F->SetStringField(TEXT("game"), Kind);
	F->SetStringField(TEXT("say"), Say);
	F->SetBoolField(TEXT("over"), bOver);
	F->SetBoolField(TEXT("newBest"), bNewBest);
	bStopped = true;
	Ask(TEXT("range"), F);
}

void FOTGRoundCommentary::Holed(int32 Strokes)
{
	AOTGRound* R = Round;
	if (!Wanted() || R->bRange || R->bPractice || !R->Data->Holes.IsValidIndex(R->HoleIndex)) return;
	bStopped = true;   // (the ball's in: anything waiting on its stopping can be said)
	Ask(TEXT("holed"), HoledFacts(Strokes), HolingId && HolingStrokes == Strokes ? HolingId : 0);
	HolingId = 0;
}

// What the helper's told of it: the same for the stock lines and for what a model writes
TSharedRef<FJsonObject> FOTGRoundCommentary::Telling(const TCHAR* What, const TSharedRef<FJsonObject>& Facts, int32 Id) const
{
	const AOTGRound* R = Round;
	TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
	B->SetStringField(TEXT("event"), What);
	B->SetStringField(TEXT("round"), FString::Printf(TEXT("%u"), R->GetUniqueID()));
	B->SetStringField(TEXT("id"), FString::FromInt(Id));
	B->SetStringField(TEXT("mood"), otg::prefs::CommentaryMood());
	B->SetNumberField(TEXT("count"), otg::prefs::CommentaryCount());
	B->SetStringField(TEXT("brain"), otg::prefs::CommentaryWriting() == TEXT("stock") ? FString(TEXT("plain")) : otg::prefs::CaddieBrain());
	// (-commentarytest with the commentary off: every shot, to hear it)
	B->SetStringField(TEXT("level"), bTesting && otg::prefs::Commentary() == TEXT("off") ? FString(TEXT("all")) : otg::prefs::Commentary());
	// (several players: whose shot - named as the turn changes, and each one's round kept apart)
	if (!bTesting && !R->bRange && R->Turns.Game && !R->Turns.Game->Single()) B->SetStringField(TEXT("name"), R->Turns.Game->SideLabel(R->Turns.SideIdx));
	// (the level they're judged by: one picked for everyone, or the handicap of whoever's playing)
	B->SetStringField(TEXT("skill"), otg::prefs::CommentarySkill());
	if (R->Turns.Game && R->Turns.Game->Sides.IsValidIndex(R->Turns.SideIdx)) B->SetNumberField(TEXT("handicap"), R->Turns.Game->Sides[R->Turns.SideIdx].Handicap);
	B->SetBoolField(TEXT("metric"), otg::units::Metric());
	B->SetArrayField(TEXT("voices"), { MakeShared<FJsonValueString>(otg::prefs::CommentaryVoice(0)), MakeShared<FJsonValueString>(otg::prefs::CommentaryVoice(1)) });
	B->SetObjectField(TEXT("facts"), Facts);
	return B;
}

// One line as the helper gives it
bool FOTGRoundCommentary::ReadLine(const TSharedPtr<FJsonValue>& V, FLine& Out)
{
	const TSharedPtr<FJsonObject>* L = nullptr;
	if (!V.IsValid() || !V->TryGetObject(L) || !(*L)->TryGetStringField(TEXT("text"), Out.Text) || Out.Text.IsEmpty()) return false;
	(*L)->TryGetStringField(TEXT("voice"), Out.Voice);
	double N = 0;
	if ((*L)->TryGetNumberField(TEXT("excite"), N)) Out.Excite = FMath::Clamp(int32(N), 0, 2);
	if ((*L)->TryGetNumberField(TEXT("speed"), N)) Out.Speed = FMath::Clamp(float(N), 0.7f, 1.4f);
	if ((*L)->TryGetNumberField(TEXT("gap"), N)) Out.Gap = FMath::Clamp(float(N), -0.6f, 2.f);
	if ((*L)->TryGetNumberField(TEXT("under"), N)) Out.Under = FMath::Clamp(float(N), 0.f, 0.9f);
	FString At;
	(*L)->TryGetStringField(TEXT("at"), At);
	Out.When = At == TEXT("flight") ? EWhen::Flight : At == TEXT("rest") ? EWhen::Rest : EWhen::Now;
	double W = 0;
	(*L)->TryGetNumberField(TEXT("who"), W);
	Out.Who = W > 0.5 ? 1 : 0;
	(*L)->TryGetBoolField(TEXT("exchange"), Out.bExchange);
	(*L)->TryGetBoolField(TEXT("tail"), Out.bTail);
	return true;
}

// The helper asked for the lines; each then made into speech, in order, while the ball's in the air
void FOTGRoundCommentary::Ask(const TCHAR* What, const TSharedRef<FJsonObject>& Facts, int32 AskedId)
{
	AOTGRound* R = Round;
	UOTGHelperSubsystem* HS = CommentaryHelper(R);
	if (!HS) return;
	const int32 Id = AskedId ? AskedId : ++AskSeq;
	if (FCString::Strcmp(What, TEXT("holed")) == 0) ScoreId = Id;
	const TSharedRef<FJsonObject> Body = Telling(What, Facts, Id);
	const FString Writing = otg::prefs::CaddieBrain() == TEXT("plain") ? FString(TEXT("stock")) : otg::prefs::CommentaryWriting();
	const int32 Ev = Event;
	const double Asked = FPlatformTime::Seconds();
	Asking++;
	TWeakObjectPtr<AOTGRound> Weak(R);
	HS->Request(TEXT("POST"), TEXT("/api/helper/commentary/script"), CommentaryJson(Body), [Weak, Ev, Asked, Id](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCommentary& C = R->Commentary;
		C.Asking = FMath::Max(0, C.Asking - 1);
		if (C.Event != Ev) return;   // (a newer shot or hole since: this one's lines are left)
		const TSharedPtr<FJsonObject>* O = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Ls = nullptr;
		if (Code != 200 || !Json.IsValid() || !Json->TryGetObject(O) || !(*O)->TryGetArrayField(TEXT("lines"), Ls))
		{
			UE_LOG(LogOTGCommentary, Warning, TEXT("Commentary: no lines (%d: %s)"), Code, *Raw.Left(200));
			return;
		}
		bool bWhole = false;
		(*O)->TryGetBoolField(TEXT("whole"), bWhole);
		for (const TSharedPtr<FJsonValue>& V : *Ls)
		{
			FLine Line;
			if (!ReadLine(V, Line)) continue;
			Line.bWhole = bWhole;
			Line.Since = Asked;
			Line.AskId = Id;
			C.Lines.Add(MoveTemp(Line));
		}
		// (the crowd's reaction, if it has one)
		const TArray<TSharedPtr<FJsonValue>>* Cs = nullptr;
		if ((*O)->TryGetArrayField(TEXT("crowd"), Cs))
			for (const TSharedPtr<FJsonValue>& V : *Cs)
			{
				const TSharedPtr<FJsonObject>* X = nullptr;
				FCrowd Cr;
				if (!V.IsValid() || !V->TryGetObject(X) || !(*X)->TryGetStringField(TEXT("file"), Cr.File) || Cr.File.IsEmpty()) continue;
				FString At;
				(*X)->TryGetStringField(TEXT("at"), At);
				Cr.When = At == TEXT("flight") ? EWhen::Flight : At == TEXT("rest") ? EWhen::Rest : EWhen::Now;
				double N = 0;
				if ((*X)->TryGetNumberField(TEXT("delay"), N)) Cr.Delay = FMath::Clamp(N, 0.0, 15.0);
				if ((*X)->TryGetNumberField(TEXT("volume"), N)) Cr.Volume = FMath::Clamp(float(N), 0.f, 1.f);
				Cr.Since = Asked;
				C.Crowd.Add(MoveTemp(Cr));
			}
		C.ScriptsIn.Add(Id);
		C.TalkIn(Id);
		C.MakeNext();
	});

	const bool bShot = FCString::Strcmp(What, TEXT("shot")) == 0;
	// Most of it written by the caddie's model, the stock lines kept by in case (a range ball's are stock)
	if (Writing == TEXT("talk") && FCString::Strcmp(What, TEXT("range")) != 0)
	{
		// (as long as it's any use: till the ball's down and the lead's said what came of it. One going in has its score's)
		FString Result;
		double Air = 0;
		Facts->TryGetStringField(TEXT("result"), Result);
		Facts->TryGetNumberField(TEXT("flightSeconds"), Air);
		if (!AskedId && Result != TEXT("holed")) AskTalk(What, Body, Id, bShot ? 8000 + 1000 * Air : Id == WelcomeId ? 15000 : 8000);
		return;
	}
	// A line of the moment, from the caddie's model - a shot's said as the ball stops, a holed ball's at once
	if ((!bShot && FCString::Strcmp(What, TEXT("holed")) != 0) || Writing != TEXT("line")) return;
	HS->Request(TEXT("POST"), TEXT("/api/helper/commentary/colour"), CommentaryJson(Body), [Weak, Ev, Id, bShot](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCommentary& C = R->Commentary;
		const TSharedPtr<FJsonObject>* O = nullptr;
		FLine Line;
		if (C.Event != Ev || Code != 200 || !Json.IsValid() || !Json->TryGetObject(O) || !(*O)->TryGetStringField(TEXT("text"), Line.Text) || Line.Text.IsEmpty()) return;
		(*O)->TryGetStringField(TEXT("voice"), Line.Voice);
		double Who = 0;
		(*O)->TryGetNumberField(TEXT("who"), Who);
		Line.Who = Who > 0.5 ? 1 : 0;
		Line.When = bShot ? EWhen::Rest : EWhen::Now;
		Line.Since = FPlatformTime::Seconds();
		Line.AskId = Id;
		// (where it goes: in place of the analyst's stock word on this, if that's still to be said - never a
		// turn of a written exchange, whose next turn answers it; else after
		// the last line on this still to be said; else straight after the lead's, if that's only just been
		// said - and otherwise its moment has gone)
		const int32 Stock = C.Lines.IndexOfByPredicate([Id](const FLine& X) { return X.AskId == Id && X.Who == 1 && !X.bExchange; });
		const int32 Last = C.Lines.FindLastByPredicate([Id](const FLine& X) { return X.AskId == Id; });
		if (Line.Who == 1 && Stock != INDEX_NONE)
		{
			if (!C.Lines[Stock].File.IsEmpty() && !C.Fits(Line, Id, 0.5)) return;   // (it'd keep the other waiting: the stock word's ready)
			C.Lines[Stock] = Line;
		}
		else if (Last != INDEX_NONE) C.Lines.Insert(Line, Last + 1);
		else if (C.LastPlayedAsk == Id && C.PlayUntil > 0 && Line.Since < C.PlayUntil + 2.5) C.Lines.Insert(Line, 0);
		else { UE_LOG(LogOTGCommentary, Display, TEXT("Commentary: a line of the moment came too late (\"%s\")"), *Line.Text); return; }
		C.MakeNext();
	});
}

// What's said of it written by the caddie's model: here in a few seconds, or not at all
void FOTGRoundCommentary::AskTalk(const TCHAR* What, const TSharedRef<FJsonObject>& Told, int32 Id, double WaitMs)
{
	AOTGRound* R = Round;
	UOTGHelperSubsystem* HS = CommentaryHelper(R);
	if (!HS || otg::prefs::CaddieBrain() == TEXT("plain")) return;
	Told->SetNumberField(TEXT("waitMs"), WaitMs);
	TalkWaiting.Add(Id);
	const int32 Ev = Event;
	TWeakObjectPtr<AOTGRound> Weak(R);
	HS->Request(TEXT("POST"), TEXT("/api/helper/commentary/talk"), CommentaryJson(Told), [Weak, Ev, Id](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCommentary& C = R->Commentary;
		C.TalkWaiting.Remove(Id);
		if (C.Event != Ev) return;
		const TSharedPtr<FJsonObject>* O = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Ls = nullptr;
		if (Code == 200 && Json.IsValid() && Json->TryGetObject(O) && (*O)->TryGetArrayField(TEXT("lines"), Ls) && Ls->Num()) C.Talks.Add(Id, *O);
		else if (Raw.Contains(TEXT("\"why\""))) UE_LOG(LogOTGCommentary, Display, TEXT("Commentary: nothing written, the stock lines stand (%s)"), *Raw.Right(200));
		C.TalkIn(Id);
		C.MakeNext();
	});
}

// Written talk and the stock lines it stands in for both here: the one put in the other's place. All of it
// if none of the stock lines has been said and there's time to make its first line; otherwise what
// follows the lead's call, if that's still to come or only just said
void FOTGRoundCommentary::TalkIn(int32 Id)
{
	const TSharedPtr<FJsonObject>* Found = Talks.Find(Id);
	if (!Found || !ScriptsIn.Contains(Id)) return;
	const TSharedPtr<FJsonObject> O = *Found;
	Talks.Remove(Id);
	const double Now = FPlatformTime::Seconds();
	TArray<FLine> New;
	const TArray<TSharedPtr<FJsonValue>>* Ls = nullptr;
	if (O->TryGetArrayField(TEXT("lines"), Ls))
		for (const TSharedPtr<FJsonValue>& V : *Ls)
		{
			FLine L;
			if (!ReadLine(V, L)) continue;
			L.Since = Now;
			L.AskId = Id;
			L.bWritten = true;
			New.Add(MoveTemp(L));
		}
	double Keep = 0;
	O->TryGetNumberField(TEXT("keep"), Keep);
	const bool bSaid = LastPlayedAsk == Id && LastPlayedWhen != EWhen::Flight;
	const auto Mine = [Id](const FLine& X) { return X.AskId == Id && X.When != EWhen::Flight; };
	const FLine* Lead = Lines.FindByPredicate(Mine);
	// (the whole of it: the ball still going, or the stock call not made either)
	const bool bAll = Keep < 0.5 && !bSaid && Lead && (Lead->File.IsEmpty() || (Lead->When == EWhen::Rest && !bStopped));
	if (Keep < 0.5 && !bAll) while (New.Num() && New[0].Who == 0) New.RemoveAt(0);
	const bool bStill = Lines.ContainsByPredicate([&](const FLine& X) { return Mine(X) && !X.bTail; });
	const bool bInTime = bAll || bStill || (bSaid && !bLastTail && Now < PlayUntil + 1.5);
	// (an answer that would leave the other waiting for it: the stock one, if that's ready, comes on time)
	const bool bReady = Lines.ContainsByPredicate([&](const FLine& X) { return Mine(X) && X.bTail && !X.File.IsEmpty(); });
	if (!New.Num() || !bInTime || (!bAll && !Fits(New[0], Id, bReady ? 0.5 : 1.2)))
	{
		if (New.Num()) UE_LOG(LogOTGCommentary, Display, TEXT("Commentary: written too late (\"%s\")"), *New[0].Text);
		return;
	}
	int32 At = Lines.IndexOfByPredicate([&](const FLine& X) { return Mine(X) && (bAll || X.bTail); });
	Lines.RemoveAll([&](const FLine& X) { return Mine(X) && (bAll || X.bTail); });
	if (At == INDEX_NONE) At = Lines.FindLastByPredicate([Id](const FLine& X) { return X.AskId == Id; }) + 1;
	Lines.Insert(New, FMath::Clamp(At, 0, Lines.Num()));
}

// Could this be made into speech by the time it's to be said - after what's being said now, and what the lead
// still has to say of it (Slack: how much later than that will do)
bool FOTGRoundCommentary::Fits(const FLine& New, int32 Id, double Slack) const
{
	const double Now = FPlatformTime::Seconds();
	double Due = FMath::Max(Now, PlayUntil);
	for (const FLine& X : Lines)
	{
		if (X.AskId != Id || X.bTail || X.When == EWhen::Flight) continue;
		if (X.When == EWhen::Rest && !bStopped) return true;
		Due += 0.07 * X.Text.Len() + FMath::Max(0.f, X.Gap);   // (about how long it takes to say)
	}
	return (bMaking ? FMath::Max(Now, MakeUntil) : Now) + MakeTime(New.Text) <= Due + FMath::Max(0.f, New.Gap) + Slack;
}

// A stock line whose written one may yet be here in time: not made into speech until it has to be, so the
// voice is free for the written one. Only for Claude, which writes all of it and is quick: a model on this
// computer writes just the answer and takes longer, and the stock answer has to be ready when the lead stops
bool FOTGRoundCommentary::Held(const FLine& L, double Now) const
{
	if (L.bWritten || L.When == EWhen::Flight || !TalkWaiting.Contains(L.AskId) || !L.bWhole) return false;
	if (L.When == EWhen::Rest) return !bStopped && Now < ShotAt + 4.0;
	return Now < L.Since + 2.5;
}

void FOTGRoundCommentary::DropTalk()
{
	TalkWaiting.Reset();
	ScriptsIn.Reset();
	Talks.Reset();
	HolingId = 0;
}

// The first line not yet made into speech, given to the helper (one at a time: it makes one at a time)
void FOTGRoundCommentary::MakeNext()
{
	AOTGRound* R = Round;
	UOTGHelperSubsystem* HS = CommentaryHelper(R);
	if (!HS || bMaking) return;
	FLine* Next = Lines.FindByPredicate([this, Now = FPlatformTime::Seconds()](const FLine& L) { return L.File.IsEmpty() && !L.bFailed && !Held(L, Now); });
	if (!Next) return;
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("text"), Next->Text);
	Body->SetStringField(TEXT("voice"), Next->Voice);
	Body->SetNumberField(TEXT("speed"), Next->Speed);
	Body->SetBoolField(TEXT("trim"), true);   // (the silence off each end: the gaps are ours to keep, below)
	bMaking = true;
	MakeStart = FPlatformTime::Seconds();
	MakeUntil = MakeStart + MakeTime(Next->Text);
	const int32 Ev = Event;
	const FString Text = Next->Text;
	TWeakObjectPtr<AOTGRound> Weak(R);
	HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/say"), CommentaryJson(Body), [Weak, Ev, Text](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCommentary& C = R->Commentary;
		C.bMaking = false;
		const TSharedPtr<FJsonObject>* O = nullptr;
		FString File;
		const bool bOk = Code == 200 && Json.IsValid() && Json->TryGetObject(O) && (*O)->TryGetStringField(TEXT("file"), File) && !File.IsEmpty();
		// (how quick the voice is here, by what it's just made - not by one it had kept)
		bool bKept = false;
		if (bOk && !((*O)->TryGetBoolField(TEXT("kept"), bKept) && bKept) && Text.Len())
			C.MakeRate = FMath::Lerp(C.MakeRate, FMath::Clamp((FPlatformTime::Seconds() - C.MakeStart - 0.3) / Text.Len(), 0.005, 0.3), 0.5);
		if (!bOk) UE_LOG(LogOTGCommentary, Warning, TEXT("Commentary: a line couldn't be spoken (%d: %s)"), Code, *Raw.Left(200));
		if (C.Event == Ev)
			if (FLine* L = C.Lines.FindByPredicate([&Text](const FLine& X) { return X.File.IsEmpty() && !X.bFailed && X.Text == Text; }))
			{
				if (bOk) L->File = File;
				else L->bFailed = true;
			}
		// (the voice isn't there at all: nothing more asked of it this round)
		if (Code == 501) { C.Lines.Reset(); return; }
		C.MakeNext();
	});
}

// ------------------------------------------------------------------ said, each in its turn

void FOTGRoundCommentary::Tick(float Dt)
{
	AOTGRound* R = Round;
	if (!R) return;
	const double Now = FPlatformTime::Seconds();
	// (the ball stopped, or holed: what waits on that can be said; what was for its flight is too late)
	if (TestStep >= 0 || (TestStep == -1 && FParse::Param(FCommandLine::Get(), TEXT("commentarytest")))) RunTest(Now);
	const bool bDown = FakeStopAt > 0 ? Now > FakeStopAt : R->Phase != AOTGRound::EPhase::Flying;
	if (bFlying && bDown) { bFlying = false; bStopped = true; StoppedAt = Now; FakeStopAt = 0; }
	// (a sound made as it plays never ends by itself: let go when its samples have run out)
	if (Sound && PlayUntil > 0 && Now > PlayUntil + 0.5) { Sound->Stop(); Sound = nullptr; Wave = nullptr; }   // (PlayUntil kept: the next line's gap counts from it)
	if (PrevSound && Now > PrevUntil + 0.5) { PrevSound->Stop(); PrevSound = nullptr; PrevWave = nullptr; }
	if (UnderSound && Now > UnderUntil + 0.5) { UnderSound->Stop(); UnderSound = nullptr; UnderWave = nullptr; }
	// (the crowd turned off: what's to come dropped, and what's playing stopped)
	const bool bCrowd = otg::prefs::CommentaryCrowd();
	if (!bCrowd) Crowd.Reset();
	if (CrowdSound && (!bCrowd || Now > CrowdUntil + 0.5)) { CrowdSound->Stop(); CrowdSound = nullptr; CrowdWave = nullptr; }
	// (the crowd: on its moment, whatever the commentators are doing; a moment gone by, dropped)
	for (int32 i = 0; i < Crowd.Num(); ++i)
	{
		const FCrowd& Cr = Crowd[i];
		const double At = Cr.When == EWhen::Flight ? ShotAt : Cr.When == EWhen::Rest ? StoppedAt : Cr.Since;
		const bool bGone = Cr.When == EWhen::Flight ? !bFlying : Cr.When == EWhen::Rest ? (bStopped && Now > StoppedAt + 3.0) : Now > Cr.Since + 5.0;
		const bool bDue = Cr.When == EWhen::Flight ? bFlying && Now > At + Cr.Delay : Cr.When == EWhen::Rest ? bStopped && Now > At + Cr.Delay : Now > At + Cr.Delay;
		if (bGone || !Wanted()) { Crowd.RemoveAt(i--); continue; }
		if (bDue) { const FCrowd Play = Cr; Crowd.RemoveAt(i--); PlayCrowd(Play); }
	}
	// (a stock line that's waited long enough for the written one)
	if (Lines.Num() && !bMaking) MakeNext();
	if (!Lines.Num()) return;
	FLine& L = Lines[0];
	// (a word beneath the line being said: part way through it, or not at all - it never holds up what follows)
	if (L.Under > 0)
	{
		const double At = LineStart + L.Under * LastSecs;
		if (L.bFailed || L.AskId != LastPlayedAsk || L.Who == LastWho || PlayUntil <= 0 || Now > FMath::Min(At + 0.5, PlayUntil - 0.1) || !Wanted()) { Lines.RemoveAt(0); return; }
		if (Now < At || L.File.IsEmpty() || R->CaddieTalk.Speaking() || R->CaddieTalk.Listening()) return;
		const FLine Say = L;
		Lines.RemoveAt(0);
		Play(Say);
		return;
	}
	// (its moment after the line before: a reply comes quick, a punchline after a beat, and the other one may cut
	// in over its last words - no more than a quarter of it, and never over their own)
	const double Gap = L.bFailed ? 0.0 : L.Gap >= 0 ? double(L.Gap) : L.Who == LastWho ? 0.1 : FMath::Max(double(L.Gap), -0.25 * LastSecs);
	if (PlayUntil > 0 && Now < PlayUntil + Gap) return;
	if (L.Who == UnderWho && Now < UnderUntil + 0.1) return;   // (their own word beneath it done with first)
	// (too late to say: a flight's line with the ball down, a line the voice couldn't make, one that's waited
	// its moment away - a slow voice on a slow computer. Counted from the line before, if that came since:
	// an exchange under way is heard to its end)
	const bool bLate = L.When == EWhen::Flight ? !bFlying : L.When == EWhen::Rest ? (bStopped && Now > FMath::Max(StoppedAt, PlayUntil) + 6.0) : Now > FMath::Max(L.Since, PlayUntil) + (L.AskId == WelcomeId ? 40.0 : 12.0);
	if (L.bFailed || bLate || !Wanted()) { Lines.RemoveAt(0); return; }
	const bool bDue = L.When == EWhen::Flight ? Now > ShotAt + 1.0 : L.When == EWhen::Rest ? bStopped : true;
	// (its turn: not over the caddie, and not while the player's talking to it)
	if (!bDue || L.File.IsEmpty() || R->CaddieTalk.Speaking() || R->CaddieTalk.Listening()) return;
	// (its answer still being made, and it'd be over first: said up to a second later, so that the two run on)
	double Ready = Now;
	bool bInHand = bMaking;   // (the first one not made yet is what the voice has now)
	for (int32 i = 1; i < Lines.Num(); ++i)
	{
		const FLine& Next = Lines[i];
		if (Next.AskId != L.AskId || Next.When != L.When) break;
		if (Next.File.IsEmpty() && !Next.bFailed)
		{
			Ready = bInHand ? FMath::Max(Now, MakeUntil) : Ready + MakeTime(Next.Text);
			bInHand = false;
		}
		if (Next.Under > 0) continue;   // (a word beneath this one: made on the way, and left out if it's late)
		if (Next.Who == L.Who || !Next.File.IsEmpty()) break;
		if (WaitSince <= 0) WaitSince = Now;
		if (Ready > Now + 0.07 * L.Text.Len() + Next.Gap && Now < WaitSince + 1.0) return;
		break;
	}
	WaitSince = 0;
	const FLine Say = L;
	Lines.RemoveAt(0);
	Play(Say);
}

void FOTGRoundCommentary::Play(const FLine& L)
{
	AOTGRound* R = Round;
	// (a 16-bit mono WAV, its 44-byte header first: lib/voice.js writes it so)
	TArray<uint8> B;
	if (!R || !FFileHelper::LoadFileToArray(B, *L.File) || B.Num() <= 44) return;
	uint32 Rate = 24000;
	FMemory::Memcpy(&Rate, B.GetData() + 24, 4);
	const int32 Bytes = (B.Num() - 44) & ~1;
	// (a word beneath the line being said: quieter, in a sound of its own, and that line's still the last one said)
	if (L.Under > 0)
	{
		if (UnderSound) UnderSound->Stop();
		UnderWave = NewObject<USoundWaveProcedural>(R);
		UnderWave->SetSampleRate(Rate);
		UnderWave->NumChannels = 1;
		UnderWave->Duration = INDEFINITELY_LOOPING_DURATION;
		UnderWave->SoundGroup = SOUNDGROUP_Voice;
		UnderWave->bLooping = false;
		UnderWave->QueueAudio(B.GetData() + 44, Bytes);
		UnderSound = UGameplayStatics::CreateSound2D(R, UnderWave, 0.6f, 1.0f, 0.0f, nullptr, false, false);
		if (!UnderSound) { UnderWave = nullptr; return; }
		UnderSound->bIsUISound = true;
		UnderSound->Play();
		const double Start = FPlatformTime::Seconds();
		UnderUntil = Start + double(Bytes) / 2 / FMath::Max(1u, Rate);
		UnderWho = L.Who;
		UE_LOG(LogOTGCommentary, Display, TEXT("Commentary: \"%s\" (%s, beneath that, %.2f s into its %.2f)"), *L.Text, L.Who ? TEXT("the analyst") : TEXT("the lead"), Start - LineStart, LastSecs);
		return;
	}
	// (each line its own sound: two commentators' voices may be made at different rates)
	// (the line before is left to finish by itself: what's heard runs a little behind the clock, and stopping it
	// here would clip its last word)
	if (PrevSound) PrevSound->Stop();
	PrevSound = Sound;
	PrevWave = Wave;
	PrevUntil = PlayUntil;
	Wave = NewObject<USoundWaveProcedural>(R);
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Voice;
	Wave->bLooping = false;
	Wave->QueueAudio(B.GetData() + 44, Bytes);
	// (a big moment a touch higher and louder: more than that and it stops sounding like the same person)
	static const float Pitch[] = { 1.f, 1.025f, 1.05f }, Volume[] = { 1.f, 1.08f, 1.15f };
	const int32 E = FMath::Clamp(L.Excite, 0, 2);
	// (a recorded voice has the excitement in it already: louder only)
	const float High = L.Voice.StartsWith(TEXT("recorded:")) ? 1.f : Pitch[E];
	Sound = UGameplayStatics::CreateSound2D(R, Wave, Volume[E], High, 0.0f, nullptr, false, false);
	if (!Sound) { Wave = nullptr; return; }
	Sound->bIsUISound = true;
	Sound->Play();
	LastPlayedAsk = L.AskId;
	LastPlayedWhen = L.When;
	bLastTail = L.bTail || L.bWritten;
	// (when it ends - higher is quicker too; the next line's own gap comes after)
	const double Now = FPlatformTime::Seconds();
	const FString After = PlayUntil > 0 && Now < PlayUntil + 10 ? FString::Printf(TEXT(", %.2f s after the line before, meant %.2f"), Now - PlayUntil, L.Gap) : FString();
	LastWho = L.Who;
	LineStart = Now;
	LastSecs = double(Bytes) / 2 / FMath::Max(1u, Rate) / High;
	// (a word said over a longer line's end doesn't bring the next one in on top of it)
	PlayUntil = FMath::Max(PlayUntil, Now + LastSecs);
	UE_LOG(LogOTGCommentary, Display, TEXT("Commentary: \"%s\" (%s%s, %.1f s after it was asked for%s)"), *L.Text, L.bWritten ? TEXT("written, ") : TEXT(""), L.Who ? TEXT("the analyst") : TEXT("the lead"), Now - L.Since, *After);
}

// -commentarytest: a few seconds into a round on a course, a hole's worth of made-up calls
void FOTGRoundCommentary::RunTest(double Now)
{
	AOTGRound* R = Round;
	if (TestStep == -1)
	{
		if (!R->Data || R->bRange || R->bMini || R->Phase != AOTGRound::EPhase::Ready) return;
		TestStep = 0;
		TestT0 = Now + 4;
		bTesting = true;
		UE_LOG(LogOTGCommentary, Display, TEXT("Commentary test: starting in a moment - %d commentator(s), %s"), otg::prefs::CommentaryCount(), *otg::prefs::CommentaryMood());
	}
	// (each call's moment, seconds in: time for its lines to be made and said before the next)
	static const double At[] = { 0, 10, 24, 38, 52, 55, 68 };
	if (Now < TestT0 + At[TestStep]) return;
	auto Shot = [](const TCHAR* From, const TCHAR* Finish, const TCHAR* Result, double Before, double After, double Total, double Air) {
		TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
		F->SetNumberField(TEXT("hole"), 1);
		F->SetNumberField(TEXT("par"), 4);
		F->SetStringField(TEXT("from"), From);
		F->SetStringField(TEXT("finish"), Finish);
		F->SetStringField(TEXT("result"), Result);
		F->SetNumberField(TEXT("toPinBefore"), Before);
		F->SetNumberField(TEXT("toPinAfter"), After);
		F->SetNumberField(TEXT("carry"), Total * 0.93);
		F->SetNumberField(TEXT("total"), Total);
		F->SetNumberField(TEXT("flightSeconds"), Air);
		F->SetBoolField(TEXT("tree"), false);
		return F;
	};
	const int32 Step = TestStep++;
	if (Step == 0)
	{
		UE_LOG(LogOTGCommentary, Display, TEXT("Commentary test: a hole introduced"));
		Lines.Reset();
		Event++;
		TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
		F->SetNumberField(TEXT("hole"), 1);
		F->SetNumberField(TEXT("par"), 4);
		F->SetNumberField(TEXT("length"), 380);
		F->SetBoolField(TEXT("first"), true);
		Ask(TEXT("intro"), F);
	}
	else if (Step == 1) { UE_LOG(LogOTGCommentary, Display, TEXT("Commentary test: a long drive into the fairway, six seconds in the air")); Hush(); FlyShot(Shot(TEXT("Tee"), TEXT("Fairway"), TEXT("rest"), 380, 150, 232, 6.2), 7.5); }
	else if (Step == 2) { UE_LOG(LogOTGCommentary, Display, TEXT("Commentary test: an approach into the water")); Hush(); FlyShot(Shot(TEXT("Fairway"), TEXT("Water"), TEXT("water"), 150, 35, 118, 5.0), 6.0); }
	else if (Step == 3) { UE_LOG(LogOTGCommentary, Display, TEXT("Commentary test: an approach to seven feet")); Hush(); FlyShot(Shot(TEXT("Fairway"), TEXT("Green"), TEXT("rest"), 140, 2.2, 139, 5.5), 7.0); }
	else if (Step == 4) { UE_LOG(LogOTGCommentary, Display, TEXT("Commentary test: the putt, holed")); Hush(); FlyShot(Shot(TEXT("Green"), TEXT("Green"), TEXT("holed"), 2.2, 0, 2.2, 0), 2.5); }
	else if (Step == 5)
	{
		TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
		F->SetNumberField(TEXT("hole"), 1);
		F->SetNumberField(TEXT("par"), 4);
		F->SetNumberField(TEXT("strokes"), 3);
		F->SetBoolField(TEXT("fromGreen"), true);
		F->SetNumberField(TEXT("lastShot"), 2.2);
		bStopped = true;
		Ask(TEXT("holed"), F);
	}
	else
	{
		UE_LOG(LogOTGCommentary, Display, TEXT("Commentary test: over"));
		TestStep = -2;
		bTesting = false;
	}
}

// The crowd's clip, under the commentators (a 16-bit mono WAV, as the voices are)
void FOTGRoundCommentary::PlayCrowd(const FCrowd& C)
{
	AOTGRound* R = Round;
	TArray<uint8> B;
	if (!R || !FFileHelper::LoadFileToArray(B, *C.File) || B.Num() <= 44)
	{
		UE_LOG(LogOTGCommentary, Warning, TEXT("Commentary: no crowd sound at %s"), *C.File);
		return;
	}
	uint32 Rate = 32000;
	FMemory::Memcpy(&Rate, B.GetData() + 24, 4);
	const int32 Bytes = (B.Num() - 44) & ~1;
	if (CrowdSound) CrowdSound->Stop();
	CrowdWave = NewObject<USoundWaveProcedural>(R);
	CrowdWave->SetSampleRate(Rate);
	CrowdWave->NumChannels = 1;
	CrowdWave->Duration = INDEFINITELY_LOOPING_DURATION;
	CrowdWave->SoundGroup = SOUNDGROUP_Effects;
	CrowdWave->bLooping = false;
	CrowdWave->QueueAudio(B.GetData() + 44, Bytes);
	CrowdSound = UGameplayStatics::CreateSound2D(R, CrowdWave, C.Volume, 1.0f, 0.0f, nullptr, false, false);
	if (!CrowdSound) { CrowdWave = nullptr; return; }
	CrowdSound->bIsUISound = true;
	CrowdSound->Play();
	CrowdUntil = FPlatformTime::Seconds() + double(Bytes) / 2 / FMath::Max(1u, Rate);
}

// What's being said stopped, and what was to come dropped: a new shot, the player talking to the caddie,
// the commentary turned off
void FOTGRoundCommentary::Hush()
{
	Event++;
	Lines.Reset();
	DropTalk();
	Crowd.Reset();
	bFlying = false;
	// (the crowd dies away rather than stopping dead)
	if (CrowdSound) CrowdSound->FadeOut(0.6f, 0.f);
	if (Sound) Sound->Stop();
	if (PrevSound) PrevSound->Stop();
	if (UnderSound) UnderSound->Stop();
	Sound = PrevSound = UnderSound = nullptr;
	Wave = PrevWave = UnderWave = nullptr;
	PlayUntil = PrevUntil = UnderUntil = 0;
	WaitSince = 0;
}

void FOTGRoundCommentary::Highlight(const FOTGShotRecord& Shot, bool bFirst)
{
	if (FParse::Param(FCommandLine::Get(), TEXT("nosound"))) return;
	if (bFirst)
	{
		// A brief original, softly struck major-ninth arpeggio. Fade out explicitly
		// since procedural sources do not signal end-of-stream on an empty buffer.
		constexpr int32 Rate = 24000;
		constexpr double Notes[] = {146.83, 220., 293.66, 369.99, 440., 659.25, 554.37};
		TArray<int16> PCM;
		PCM.SetNumZeroed(Rate * 3);
		for (int32 I = 0; I < PCM.Num(); ++I)
		{
			double V = 0;
			for (int32 J = 0; J < 7; ++J)
			{
				const double T = double(I) / Rate - .166 * J;
				if (T < 0) break;
				const double X = T * Notes[J] * 2 * UE_DOUBLE_PI;
				V += FMath::Min(1., T * 90.) * FMath::Exp(-2.7 * T) * (FMath::Sin(X) + .18 * FMath::Sin(2.01 * X));
			}
			PCM[I] = int16(3400. * V);
		}
		auto* Music = NewObject<USoundWaveProcedural>(Round);
		Music->NumChannels = 1;
		Music->SetSampleRate(Rate);
		Music->Duration = 3.f;
		Music->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()), PCM.Num() * 2);
		if (auto* Intro = UGameplayStatics::SpawnSound2D(Round, Music, .7f)) Intro->FadeOut(3.f, 0.f);
	}
	if (!Wanted()) return;
	Hush();
	FLine Line;
	Line.Voice = otg::prefs::Voice(TEXT("CommentaryVoice1"));
	Line.AskId = ++AskSeq;
	Line.Since = FPlatformTime::Seconds();
	const bool In = Shot.Result == TEXT("holed");
	const FString Distance = otg::units::Distance(Shot.Total);
	const FString Who = Shot.Player.IsEmpty() ? FString(TEXT("The shot")) : Shot.Player;
	Line.Text = FString::Printf(TEXT("Back to hole %d. %s"), Shot.Hole,
		*(In ? Shot.Stroke == 1 ? FString(TEXT("A hole in one!")) :
			FString::Printf(TEXT("%s finds the cup from %s!"), *Who, *Distance) :
			FString::Printf(TEXT("%s goes %s with the %s."), *Who, *Distance, *Shot.Club)));
	Line.Excite = In ? 2 : 1;
	Lines.Add(MoveTemp(Line));
	MakeNext();
}
