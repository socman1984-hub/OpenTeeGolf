// The caddie spoken to (FOTGRoundCaddieTalk, OTGRoundParts.h): the question - typed, said with the talk
// key held, or said after "Hey Caddie" - sent with the shot's situation to the course helper
// (lib/caddie.js: /api/helper/caddie/ask, /hear, /say), the answer shown and spoken. On the driving
// range with the swing coach on, the coach is asked instead (its numbers: FOTGRoundCoach::Situation). The microphone
// is the engine's (AudioCaptureCore), brought down to 16 kHz mono here and handed to the helper as a
// WAV file in Saved/Caddie; the helper's spoken answer comes back as a WAV file too.

#include "Round/OTGRound.h"
#include "Round/OTGCaddie.h"
#include "App/OTGPrefs.h"
#include "App/OTGHelperSubsystem.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/OTGUnits.h"
#include "App/OTGAudioDevices.h"
#include "AudioCaptureCore.h"
#include "Sound/SoundWaveProcedural.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

// The microphone, and what's being said into it
struct FOTGCaddieMic
{
	// (the microphone chosen in Settings, else Windows' default: otg::audio::MicrophoneIndex)
	Audio::FAudioCapture Capture;
	FCriticalSection Lock;
	TArray<float> Incoming;        // (filled on the capture thread, taken each tick)
	int32 InRate = 48000, InChannels = 1;
	int32 Rate = 48000, Channels = 1;
	bool bOpen = false;
	~FOTGCaddieMic() { Close(); }
	bool Open(int32 DeviceIndex)
	{
		Audio::FAudioCaptureDeviceParams Params;
		Params.DeviceIndex = DeviceIndex;
		// (the float form: the engine's exported way in - its newer one isn't, outside the engine)
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		const bool bOk = Capture.OpenCaptureStream(Params, [this](const float* Audio, int32 Frames, int32 Ch, int32 SampleRate, double, bool) {
			FScopeLock L(&Lock);
			InRate = SampleRate;
			InChannels = Ch;
			// (a few seconds at most waiting: a stalled game doesn't pile it up)
			if (Incoming.Num() < 4 * 48000 * 2) Incoming.Append(Audio, Frames * Ch);
		}, 1024);
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
		if (!bOk) return false;
		if (!Capture.StartStream()) { Capture.CloseStream(); return false; }
		bOpen = true;
		return true;
	}
	void Close()
	{
		// (stopped and closed both: only stopped, the next Open's reopen asked the engine to stop it
		// again, a stream already stopped - an assertion, the game gone the second time C was held)
		if (bOpen)
		{
			Capture.AbortStream();
			Capture.CloseStream();
		}
		bOpen = false;
		FScopeLock L(&Lock);
		Incoming.Reset();
	}
	void Take(TArray<float>& Out)
	{
		FScopeLock L(&Lock);
		Out = MoveTemp(Incoming);
		Incoming.Reset();
		Rate = FMath::Max(8000, InRate);
		Channels = FMath::Max(1, InChannels);
	}
	TArray<float> Raw;             // (as it comes: the device's rate and channels)
	double Phase = 0, Acc = 0;     // (bringing it down to 16 kHz: the samples so far of the next one)
	int32 AccN = 0;
	TArray<int16> Chunk;           // (this tick's, at 16 kHz mono)
	TArray<int16> Pre;             // (the last moment before anything was said: its first sound kept)
	TArray<int16> Said;            // (what's being said)
	bool bSpeech = false;
	double LoudFor = 0, QuietFor = 0;
	double Floor = 0.004;          // (the room's own level, followed slowly)
};

namespace
{
	constexpr int32 TalkRate = 16000;

	int32 TalkUnits(double M) { return FMath::RoundToInt(otg::units::DistanceValue(M)); }
	FString TalkJson(const TSharedRef<FJsonObject>& J)
	{
		FString S;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&S);
		FJsonSerializer::Serialize(J, W);
		return S;
	}
	UOTGHelperSubsystem* TalkHelper(const AOTGRound* R)
	{
		const UGameInstance* GI = R ? R->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
	}
	// (16-bit mono samples as a WAV file's bytes)
	TArray<uint8> TalkWav(const TArray<int16>& S, int32 Rate)
	{
		TArray<uint8> B;
		const uint32 Bytes = S.Num() * 2;
		auto Tag = [&](const char* T) { B.Append(reinterpret_cast<const uint8*>(T), 4); };
		auto U32 = [&](uint32 V) { B.Append(reinterpret_cast<const uint8*>(&V), 4); };
		auto U16 = [&](uint16 V) { B.Append(reinterpret_cast<const uint8*>(&V), 2); };
		Tag("RIFF"); U32(36 + Bytes); Tag("WAVE"); Tag("fmt "); U32(16); U16(1); U16(1); U32(Rate); U32(Rate * 2); U16(2); U16(16); Tag("data"); U32(Bytes);
		B.Append(reinterpret_cast<const uint8*>(S.GetData()), Bytes);
		return B;
	}
}

void FOTGRoundCaddieTalk::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Wave);
	Collector.AddReferencedObject(Sound);
}

// ------------------------------------------------------------------ the shot, as the caddie is told it

TSharedRef<FJsonObject> FOTGRoundCaddie::Situation()
{
	AOTGRound* R = Round;
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	if (!R || !R->Data || !R->Turns.Game || !R->Data->Holes.IsValidIndex(R->HoleIndex)) return J;
	const bool bPlay = !R->bRange && !R->bMini && !R->Replay.bWatch;
	const FOTGCaddieAdvice& A = Advise();
	const FOTGHole& H = R->Hole();
	const TCHAR* Unit = otg::units::Metric() ? TEXT("metres") : TEXT("yards");
	auto Club = [](const FString& Code) { return otg::history::ClubName(Code); };

	J->SetStringField(TEXT("round"), FString::Printf(TEXT("%u"), R->GetUniqueID()));   // (one conversation a round)
	J->SetStringField(TEXT("distancesIn"), Unit);
	J->SetStringField(TEXT("playing"), R->bRange ? TEXT("the driving range") : R->bMini ? TEXT("the putt-putt course") : TEXT("a round on the course"));
	J->SetNumberField(TEXT("hole"), H.Number);
	J->SetNumberField(TEXT("par"), H.Par);
	J->SetNumberField(TEXT("nextStroke"), R->Strokes + 1);
	J->SetStringField(TEXT("lie"), SurfaceDisplay(R->Lie).ToLower());
	J->SetNumberField(TEXT("toThePin"), TalkUnits(R->DistToPin()));
	J->SetNumberField(TEXT("pinAboveTheBall"), TalkUnits(R->Pin().y - R->Ball.y));
	if (R->Phase != AOTGRound::EPhase::Ready) J->SetStringField(TEXT("rightNow"), TEXT("between shots: the last one is in the air, has just finished, or the hole is done"));

	// the wind against the line to the pin, in golf's words (as the wind box has it against the aim)
	{
		double Mps, FromDeg;
		R->HoleWind(Mps, FromDeg);
		TSharedRef<FJsonObject> W = MakeShared<FJsonObject>();
		W->SetNumberField(TEXT("mph"), FMath::RoundToInt(Mps * 2.23694));
		if (Mps > 0.2)
		{
			const otg::V3 Pn = R->Pin();
			const double Rel = FMath::DegreesToRadians(FromDeg + 180 - FMath::RadiansToDegrees(HeadingTo(R->Ball, Pn.x, Pn.z)));
			const double Along = FMath::Cos(Rel), Side = FMath::Sin(Rel);
			const FString Across = Side > 0 ? TEXT("left to right") : TEXT("right to left");
			W->SetStringField(TEXT("onTheLineToThePin"), FMath::Abs(Along) < 0.38 ? Across : FMath::Abs(Side) < 0.38 ? FString(Along > 0 ? TEXT("helping") : TEXT("into the wind"))
				: FString(Along > 0 ? TEXT("helping, ") : TEXT("into the wind, ")) + Across);
		}
		else W->SetStringField(TEXT("onTheLineToThePin"), TEXT("calm"));
		J->SetObjectField(TEXT("wind"), W);
		J->SetNumberField(TEXT("temperatureC"), FMath::RoundToInt(R->Weather.TempC));
		if (R->Weather.RainMm > 0) J->SetBoolField(TEXT("raining"), true);
		if (R->Weather.PlayWet() > 0) J->SetBoolField(TEXT("wetGround"), true);
		if (R->Weather.PlayWet() < -0.15) J->SetBoolField(TEXT("firmGround"), true);   // (a dry spell: more bounce and run)
	}

	// the score so far
	if (bPlay && R->Turns.Game->Sides.IsValidIndex(R->Turns.SideIdx))
	{
		const FOTGSide& Sd = R->Turns.Game->Sides[R->Turns.SideIdx];
		int32 Thru = 0, Strokes = 0, Par = 0;
		for (int32 i = 0; i < Sd.Scores.Num() && i < R->Data->Holes.Num(); i++)
			if (Sd.Scores[i] > 0) { Thru++; Strokes += Sd.Scores[i]; Par += R->Data->Holes[i].Par; }
		TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
		S->SetNumberField(TEXT("holesFinished"), Thru);
		S->SetNumberField(TEXT("strokes"), Strokes);
		S->SetNumberField(TEXT("againstPar"), Strokes - Par);
		J->SetObjectField(TEXT("score"), S);
	}

	// the caddie's club, and every club flown from here
	FString Plain;
	if (A.bOn)
	{
		TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
		C->SetStringField(TEXT("club"), Club(A.Club));
		C->SetStringField(TEXT("shot"), A.Kind == FOTGCaddieAdvice::EKind::Long ? TEXT("the pin is out of reach: the longest club that stays in play")
			: A.Kind == FOTGCaddieAdvice::EKind::Pitch ? TEXT("closer than a full swing of the shortest club: a part swing") : TEXT("a full swing at the pin"));
		if (A.Kind == FOTGCaddieAdvice::EKind::Approach && A.PlaysM > 0)
		{
			C->SetNumberField(TEXT("playsLike"), TalkUnits(A.PlaysM));
			C->SetNumberField(TEXT("windAdds"), TalkUnits(A.WindM));
			C->SetNumberField(TEXT("lieAdds"), TalkUnits(A.LieM));
			if (A.StanceM != 0) C->SetNumberField(TEXT("slopedLieAdds"), TalkUnits(A.StanceM));
			C->SetNumberField(TEXT("slopeAndAirAdd"), TalkUnits(A.GroundM));
		}
		if (A.Kind == FOTGCaddieAdvice::EKind::Pitch) C->SetNumberField(TEXT("swingPercentOfFull"), FMath::RoundToInt(A.Power * 100));
		C->SetNumberField(TEXT("expectedCarry"), TalkUnits(A.CarryM));
		C->SetNumberField(TEXT("expectedTotal"), TalkUnits(A.TotalM));
		C->SetStringField(TEXT("aim"), A.AimM == 0 ? FString(TEXT("at the target")) : FString::Printf(TEXT("%d %s %s of it"), FMath::Abs(TalkUnits(A.AimM)), Unit, A.AimM > 0 ? TEXT("right") : TEXT("left")));
		// (auto-aim: the marker's there already, so they aren't told to aim off it again)
		if (const auto& Am = R->Caddie.Aimed; Am.bOn)
			C->SetStringField(TEXT("aim"), FString::Printf(TEXT("already set by the game for their %s, allowing for how they hit it and the wind: they just swing at the aim marker"), *Club(Am.Club)));
		if (!A.Stance.IsEmpty()) C->SetStringField(TEXT("slopeUnderTheBall"), A.Stance);   // (the aim and the distances allow for it)
		if (!A.Other.IsEmpty()) C->SetStringField(TEXT("nearlyAsGood"), Club(A.Other));
		if (!A.Skipped.IsEmpty()) C->SetStringField(TEXT("passedOver"), A.Skipped);
		J->SetObjectField(TEXT("recommended"), C);

		TArray<TSharedPtr<FJsonValue>> From;
		for (const FOTGCaddieAdvice::FTry& T : A.Tries)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("club"), Club(T.Club));
			O->SetNumberField(TEXT("carry"), TalkUnits(T.CarryM));
			O->SetNumberField(TEXT("total"), TalkUnits(T.TotalM));
			if (A.Kind != FOTGCaddieAdvice::EKind::Long) O->SetNumberField(TEXT("finishesPastThePin"), TalkUnits(T.AlongM - A.TargetM));   // (-: short of it)
			O->SetNumberField(TEXT("finishesRightOfTheLine"), TalkUnits(T.OfflineM));
			if (!T.Bad.IsEmpty()) O->SetStringField(TEXT("trouble"), T.Bad);
			else if (T.bSand) O->SetStringField(TEXT("trouble"), TEXT("finishes in a bunker"));
			From.Add(MakeShared<FJsonValueObject>(O));
		}
		J->SetArrayField(TEXT("everyClubAFullSwingFromHere"), From);
		Plain = A.Line1.Replace(TEXT("Caddie: "), TEXT("")).Replace(TEXT("  ·  "), TEXT(", "));
		if (!A.Line2.IsEmpty()) Plain += TEXT(". ") + A.Line2.Replace(TEXT("  ·  "), TEXT(", "));
		Plain += TEXT(".");
	}
	else Plain = R->OnGreen() ? TEXT("You're on the green: this one's a putt, and I leave those to you.") : TEXT("I've no club to give you for this one.");
	J->SetStringField(TEXT("plain"), Plain);   // (said as it is when Claude can't be asked)

	// what they hit each club, and how they're hitting it today
	if (Bag.Clubs.Num())
	{
		TArray<TSharedPtr<FJsonValue>> Stock;
		for (const otg::caddie::FClub& C : Bag.Clubs)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("club"), Club(C.Code));
			O->SetNumberField(TEXT("carry"), TalkUnits(C.CarryM));
			O->SetNumberField(TEXT("total"), TalkUnits(C.TotalM));
			O->SetNumberField(TEXT("shotsRecorded"), C.Shots);
			const auto& Pattern = C.Pattern(uint8(R->Lie));
			if (Pattern.Ready())
			{
				O->SetNumberField(TEXT("measuredFullSwings"), Pattern.N);
				O->SetBoolField(TEXT("sameLieOnly"), &Pattern != &C.Overall);
				O->SetNumberField(TEXT("medianCarry"), TalkUnits(Pattern.Carry));
				O->SetNumberField(TEXT("medianRightOfAim"), TalkUnits(Pattern.Bias));
				O->SetNumberField(TEXT("landingWidth"), TalkUnits(2 * Pattern.Width));
				O->SetNumberField(TEXT("overFivePercentShortOfMedian"), Pattern.Short);
			}
			Stock.Add(MakeShared<FJsonValueObject>(O));
		}
		J->SetArrayField(TEXT("theirStockDistances"), Stock);
		if (Bag.Shots < 10) J->SetStringField(TEXT("stockDistancesNote"), TEXT("few shots recorded yet: mostly a typical player's distances scaled to theirs"));
		if (Form.Shots >= 3)
		{
			TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
			F->SetNumberField(TEXT("fullSwings"), Form.Shots);
			F->SetNumberField(TEXT("ballSpeedAgainstUsualPercent"), FMath::RoundToDouble((Form.Speed - 1) * 1000) / 10);
			F->SetNumberField(TEXT("startingRightOfUsualDegrees"), FMath::RoundToDouble(Form.Hla * 10) / 10);
			F->SetNumberField(TEXT("sideSpinAgainstUsualRpm"), FMath::RoundToInt(Form.SideSpin));   // (+: curving right more)
			J->SetObjectField(TEXT("todaySoFar"), F);
		}
	}
	return J;
}

// ------------------------------------------------------------------ asked, and answering

void FOTGRoundCaddieTalk::Show()
{
	if (!Round || !Round->Hud) return;
	// (the question, and under it a note while the answer waits on something - the voice loading)
	const FString Top = Heard.IsEmpty() ? Note : Note.IsEmpty() ? TEXT("You: ") + Heard : TEXT("You: ") + Heard + TEXT("\n") + Note;
	Round->Hud->SetCaddieTalk(Top, Said);
}

void FOTGRoundCaddieTalk::Tell(const FString& What, double Seconds)
{
	Heard.Reset();
	Said.Reset();
	Note = What;
	ShowUntil = FPlatformTime::Seconds() + Seconds;
	Show();
}

// Each shot ready (the next shot, a hole's first): the caddie's thoughts asked for straight away, when
// the player wants them unasked - the model's answer and the first of its voice made while the player
// walks up to the ball, not after. A hole's flyover is let finish first: its answer waits for it
void FOTGRoundCaddieTalk::ShotReady()
{
	AutoGen++;
	AutoHeld.Reset();
	SpeakHeld.Reset();
	if (Round && Round->Hud) Round->Hud->ClearCaddieRecall();   // (the last shot's words: not this one's)
	if (!Round || !otg::prefs::CaddieTalk() || !otg::prefs::CaddieAuto() || !Round->Caddie.Wanted()) return;
	if (Checked == 0) Check();   // (and the voice readied with it)
	AskAbout(TEXT("What's the play here? Your club and your thoughts on this shot."), true);
}

void FOTGRoundCaddieTalk::AskAbout(const FString& Question, bool bAuto)
{
	AOTGRound* R = Round;
	const FString Q = Question.TrimStartAndEnd();
	UOTGHelperSubsystem* HS = TalkHelper(R);
	if (Q.IsEmpty() || !R || !R->Data || !R->Turns.Game || !HS) return;
	// (a question of the player's own: the unasked thoughts still coming are left)
	if (!bAuto) { AutoGen++; AutoHeld.Reset(); SpeakHeld.Reset(); }
	const int32 Gen = bAuto ? AutoGen : -1;
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("question"), Q);
	// (on the range with the swing coach on, it's the coach that's asked: its numbers, and lib/caddie.js
	// answering as a coach - OTGRoundCoach.cpp)
	const bool bCoach = R->bRange && !R->RangeMode.Game && R->Coach.On();
	const TSharedRef<FJsonObject> Sit = bCoach ? R->Coach.Situation() : R->Caddie.Situation();
	const FString Plain = Sit->GetStringField(TEXT("plain"));
	Body->SetObjectField(TEXT("situation"), Sit);
	if (bCoach) Body->SetStringField(TEXT("role"), TEXT("coach"));
	const FString Brain = otg::prefs::CaddieBrain();
	Body->SetStringField(TEXT("brain"), Brain);
	// (unasked: nothing on screen till the answer's there)
	if (!bAuto)
	{
		Heard = Q;
		Said = TEXT("...");
		Note.Reset();
		ShowUntil = 0;
		Show();
	}
	UE_LOG(LogOTGRound, Display, TEXT("Caddie %s: %s"), bAuto ? TEXT("asked for its thoughts") : TEXT("asked"), *Q);
	if (Brain == TEXT("plain"))
	{
		// (the game's own words: no helper, no model)
		UE_LOG(LogOTGRound, Display, TEXT("Caddie says (numbers): %s"), *Plain);
		if (bAuto && R->Flyover.bOn) AutoHeld = Plain;
		else Answer(Plain, bAuto);
		return;
	}
	TWeakObjectPtr<AOTGRound> Weak(R);
	const double T0 = FPlatformTime::Seconds();
	HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/ask"), TalkJson(Body), [Weak, Plain, bAuto, Gen, T0](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCaddieTalk& T = R->CaddieTalk;
		// (unasked thoughts on a shot that's gone - hit, or the player asked something themselves)
		if (bAuto && (T.AutoGen != Gen || R->Phase != AOTGRound::EPhase::Ready)) { UE_LOG(LogOTGRound, Display, TEXT("Caddie: its thoughts came too late for that shot (%.1f s)"), FPlatformTime::Seconds() - T0); return; }
		FString Text, Source = TEXT("numbers"), Why;
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (Code == 200 && Json.IsValid() && Json->TryGetObject(O))
		{
			(*O)->TryGetStringField(TEXT("text"), Text);
			(*O)->TryGetStringField(TEXT("source"), Source);
			(*O)->TryGetStringField(TEXT("why"), Why);
		}
		else Why = FString::Printf(TEXT("the helper answered %d: %s"), Code, *Raw.Left(200));
		if (Text.IsEmpty()) Text = Plain;   // (no helper at all: the game's own words)
		UE_LOG(LogOTGRound, Display, TEXT("Caddie says (%s%s%s, %.1f s): %s"), *Source, Why.IsEmpty() ? TEXT("") : TEXT(" - "), *Why, FPlatformTime::Seconds() - T0, *Text);
		if (bAuto && (R->Flyover.bOn || R->bHeld)) T.AutoHeld = Text;
		else T.Answer(Text, bAuto);
	});
}

void FOTGRoundCaddieTalk::Answer(const FString& Text, bool bAuto)
{
	AOTGRound* R = Round;
	if (!R) return;
	if (bAuto) { Heard.Reset(); Note.Reset(); }
	Said = Text;
	ShowUntil = FPlatformTime::Seconds() + FMath::Clamp(6.0 + Text.Len() * 0.07, 9.0, 30.0);
	Show();
	if (R->bRange && !R->RangeMode.Game && R->Coach.On()) R->Coach.Heard(Text);   // (the coach's words kept in its panel)
	Speak(Text, bAuto);   // (unasked: after the commentators; asked for: now, the commentators quieted)
}

void FOTGRoundCaddieTalk::Speak(const FString& Text, bool bWait)
{
	AOTGRound* R = Round;
	// (the commentators talking, or about to: unasked thoughts wait their turn - Tick gives them; an answer
	// the player asked for is said now, over nobody)
	SpeakHeld.Reset();
	if (R && bWait && R->Commentary.Busy()) { SpeakHeld = Text; return; }
	if (R && !bWait) R->Commentary.Hush();
	UOTGHelperSubsystem* HS = TalkHelper(R);
	// (the helper is asked what it can do before the first answer is spoken; a typed question that
	// comes before that is answered in text only)
	if (Checked == 0) Check();
	if (!HS || !bCanSay || !otg::prefs::CaddieSpeak() || FParse::Param(FCommandLine::Get(), TEXT("nosound"))) return;
	if (!bVoiceReady)
	{
		// (a note under the answer - Tell would clear the answer itself)
		Note = TEXT("The caddie's voice is getting ready (the first time, it downloads it: about 90 MB)...");
		Show();
		ShowUntil = FMath::Max(ShowUntil, FPlatformTime::Seconds() + 60);   // (the answer kept up till it's spoken)
	}
	// Spoken a sentence at a time: the voice is made on this computer at about one and a half times
	// the speed it's heard, so a 20-second answer made whole kept the player waiting 12 seconds in
	// silence after its text was up. Now the first sentence is made (a second or two) and played while
	// the next is made, each queued on to the end of the same sound.
	SayGen++;
	SayQueue.Reset();
	bSaying = false;
	if (Sound) Sound->Stop();
	Sound = nullptr;
	Wave = nullptr;
	SpeakUntil = 0;
	SayAsked = FPlatformTime::Seconds();
	FString Cur;
	const FString Words = Text.TrimStartAndEnd();
	for (int32 i = 0; i < Words.Len(); i++)
	{
		Cur.AppendChar(Words[i]);
		const bool bEnd = (Words[i] == '.' || Words[i] == '?' || Words[i] == '!') && (i + 1 == Words.Len() || FChar::IsWhitespace(Words[i + 1]));
		// (a sentence of at least a few words: "Mr." or a lone "Yes." joins the next)
		if (bEnd && Cur.TrimStartAndEnd().Len() >= 20) { SayQueue.Add(Cur.TrimStartAndEnd()); Cur.Reset(); }
	}
	if (!Cur.TrimStartAndEnd().IsEmpty())
	{
		if (SayQueue.Num() && Cur.TrimStartAndEnd().Len() < 20) SayQueue.Last() += TEXT(" ") + Cur.TrimStartAndEnd();
		else SayQueue.Add(Cur.TrimStartAndEnd());
	}
	// (and a long sentence cut at its commas and colons: the first piece is made in a second and the
	// voice starts, each next one made while the last is heard - a 10-second first sentence took 7 s
	// before a word was said, and a long second one left a 4-second pause)
	TArray<FString> Pieces;
	for (const FString& Sentence : SayQueue)
	{
		FString Rest = Sentence;
		const int32 MinLen = Pieces.Num() ? 30 : 15;   // (the very first piece as short as it comes)
		while (Rest.Len() > 70)
		{
			int32 Cut = INDEX_NONE;
			for (int32 i = MinLen; i < Rest.Len() - 20; i++)
				if ((Rest[i] == ',' || Rest[i] == ':' || Rest[i] == ';') && FChar::IsWhitespace(Rest[i + 1])) { Cut = i; break; }
			if (Cut == INDEX_NONE) break;
			Pieces.Add(Rest.Left(Cut + 1));
			Rest = Rest.Mid(Cut + 2).TrimStartAndEnd();
		}
		Pieces.Add(Rest);
	}
	SayQueue = MoveTemp(Pieces);
	SayNext();
}

void FOTGRoundCaddieTalk::SayNext()
{
	AOTGRound* R = Round;
	UOTGHelperSubsystem* HS = TalkHelper(R);
	if (!HS || bSaying || !SayQueue.Num()) return;
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("text"), SayQueue[0]);
	Body->SetStringField(TEXT("voice"), otg::prefs::CaddieVoice());   // (the one picked; "" the helper's own)
	SayQueue.RemoveAt(0);
	bSaying = true;
	const int32 Gen = SayGen;
	TWeakObjectPtr<AOTGRound> Weak(R);
	HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/say"), TalkJson(Body), [Weak, Gen](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCaddieTalk& T = R->CaddieTalk;
		if (T.SayGen != Gen) return;   // (a newer answer's being spoken: this one's left)
		T.bSaying = false;
		const TSharedPtr<FJsonObject>* O = nullptr;
		FString File;
		if (Code != 200 || !Json.IsValid() || !Json->TryGetObject(O) || !(*O)->TryGetStringField(TEXT("file"), File))
		{
			if (Code == 501) T.bCanSay = false;
			T.SayQueue.Reset();
			UE_LOG(LogOTGRound, Warning, TEXT("Caddie: couldn't speak (%d: %s)"), Code, *Raw.Left(200));
			return;
		}
		T.bVoiceReady = true;
		if (T.Note.StartsWith(TEXT("The caddie's voice is getting ready"))) { T.Note.Reset(); T.Show(); }
		// (a 16-bit mono WAV, its 44-byte header first: lib/caddie.js writes it so)
		TArray<uint8> B;
		if (!FFileHelper::LoadFileToArray(B, *File) || B.Num() <= 44) { T.SayNext(); return; }
		uint32 Rate = 24000;
		FMemory::Memcpy(&Rate, B.GetData() + 24, 4);
		const int32 Bytes = (B.Num() - 44) & ~1;
		const double Secs = double(Bytes) / 2 / FMath::Max(1u, Rate);
		const double Now = FPlatformTime::Seconds();
		if (!T.Sound || !T.Wave)
		{
			T.Wave = NewObject<USoundWaveProcedural>(R);
			T.Wave->SetSampleRate(Rate);
			T.Wave->NumChannels = 1;
			T.Wave->Duration = INDEFINITELY_LOOPING_DURATION;
			T.Wave->SoundGroup = SOUNDGROUP_Voice;
			T.Wave->bLooping = false;
			T.Wave->QueueAudio(B.GetData() + 44, Bytes);
			T.Sound = UGameplayStatics::CreateSound2D(R, T.Wave, 1.0f, 1.0f, 0.0f, nullptr, false, false);
			if (!T.Sound) { T.SayQueue.Reset(); return; }
			T.Sound->bIsUISound = true;   // (heard with the game paused too)
			T.Sound->Play();
			T.SpeakUntil = Now + Secs + 0.4;
			UE_LOG(LogOTGRound, Display, TEXT("Caddie: speaking %.1f s after the answer%s"), Now - T.SayAsked, T.Sound->IsPlaying() ? TEXT("") : TEXT(" (but its sound isn't playing)"));
		}
		else
		{
			// (the next sentence on the end of what's playing - after a moment's quiet if it ran out first)
			T.Wave->QueueAudio(B.GetData() + 44, Bytes);
			T.SpeakUntil = FMath::Max(T.SpeakUntil - 0.4, Now) + Secs + 0.4;
		}
		// (a made-as-it-plays sound never ends by itself: stopped when its samples have run out - and
		// nothing is listened to while the caddie's own voice is in the room)
		T.ShowUntil = FMath::Max(T.ShowUntil, T.SpeakUntil + 4);
		T.SayNext();
	});
}

// The helper readies what will answer, ahead of the first question: the voice (the first time it's
// downloaded, a minute or more - left to the first answer, that answer came on screen and the voice
// never did), and the local model when it's the one that answers (loaded into memory, 7 s or so).
// Again when who answers is changed mid-round (the round menu)
void FOTGRoundCaddieTalk::Warm()
{
	UOTGHelperSubsystem* HS = TalkHelper(Round);
	if (!HS || Checked != 2) return;
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("brain"), otg::prefs::CaddieBrain());
	// (the voice picked, to be loaded - a newly picked one too; false for none)
	if (bCanSay && otg::prefs::CaddieSpeak() && !FParse::Param(FCommandLine::Get(), TEXT("nosound"))) Body->SetStringField(TEXT("voice"), otg::prefs::CaddieVoice());
	else Body->SetBoolField(TEXT("voice"), false);
	TWeakObjectPtr<AOTGRound> Weak(Round);
	HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/warm"), TalkJson(Body), [Weak](int32 Code, TSharedPtr<FJsonValue> Json, const FString&) {
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (AOTGRound* R = Weak.Get(); R && Code == 200 && Json.IsValid() && Json->TryGetObject(O))
			(*O)->TryGetBoolField(TEXT("voice"), R->CaddieTalk.bVoiceReady);
	});
}

// ------------------------------------------------------------------ listening

void FOTGRoundCaddieTalk::Check()
{
	UOTGHelperSubsystem* HS = TalkHelper(Round);
	if (!HS || Checked != 0) return;
	Checked = 1;
	TWeakObjectPtr<AOTGRound> Weak(Round);
	HS->Get(TEXT("/api/helper/caddie"), [Weak](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCaddieTalk& T = R->CaddieTalk;
		T.Checked = 2;
		const TSharedPtr<FJsonObject>* O = nullptr;
		bool bAsk = false;
		if (Code == 200 && Json.IsValid() && Json->TryGetObject(O))
		{
			(*O)->TryGetBoolField(TEXT("hear"), T.bCanHear);
			(*O)->TryGetBoolField(TEXT("say"), T.bCanSay);
			(*O)->TryGetBoolField(TEXT("ask"), bAsk);
			// (the voices to pick from: the round menu's drop-down)
			const TArray<TSharedPtr<FJsonValue>>* Vs = nullptr;
			T.Voices.Reset();
			if ((*O)->TryGetArrayField(TEXT("voices"), Vs))
				for (const TSharedPtr<FJsonValue>& V : *Vs)
				{
					const TSharedPtr<FJsonObject>* VO = nullptr;
					FString Id, Label;
					if (V.IsValid() && V->TryGetObject(VO) && (*VO)->TryGetStringField(TEXT("id"), Id) && (*VO)->TryGetStringField(TEXT("label"), Label)) T.Voices.Add({ Id, Label });
				}
		}
		T.Warm();
		UE_LOG(LogOTGRound, Display, TEXT("Caddie: it can %s, %s and %s%s"), T.bCanHear ? TEXT("listen") : TEXT("not listen (speech packages not installed)"), T.bCanSay ? TEXT("speak") : TEXT("not speak"),
			bAsk ? TEXT("ask a model (Claude, or a local one)") : TEXT("not ask a model (it answers in the game's own words)"), Code == 200 ? TEXT("") : *FString::Printf(TEXT(" - the helper answered %d: %s"), Code, *Raw.Left(160)));
	});
}

void FOTGRoundCaddieTalk::Key(bool bDown)
{
	if (bDown == bKey) return;
	bKey = bDown;
	if (!otg::prefs::CaddieTalk()) return;
	if (bDown)
	{
		if (Round) Round->Commentary.Hush();   // (the player's talking: the commentators stop)
		if (Checked == 0) Check();
		if (Checked == 2 && !bCanHear)
		{
			Tell(TEXT("The caddie can't hear you yet: its listening is missing (run the installer again to repair it). In the console: OTG.Caddie.Ask <your question>"), 9);
			return;
		}
		if (Mic) { Mic->Said = Mic->Pre; Mic->bSpeech = false; }
		if (!bBusy) Tell(TEXT("Caddie: listening..."), 30);
	}
	else if (Mic && Mic->bOpen && !bBusy) Send(true);
}

void FOTGRoundCaddieTalk::Hush()
{
	SpeakHeld.Reset();
	SayGen++;
	SayQueue.Reset();
	bSaying = false;
	if (Sound) Sound->Stop();
}

void FOTGRoundCaddieTalk::Stop()
{
	if (Mic) Mic->Close();
	Mic.Reset();
	SayGen++;
	SayQueue.Reset();
	bSaying = false;
	if (Sound) Sound->Stop();
}

void FOTGRoundCaddieTalk::Tick(float Dt)
{
	if (!Round || !Round->Hud) return;
	const double Now = FPlatformTime::Seconds();
	if (ShowUntil > 0 && Now > ShowUntil)
	{
		ShowUntil = 0;
		Heard.Reset();
		Said.Reset();
		Note.Reset();
		Show();
	}
	if (!SpeakHeld.IsEmpty() && !Round->Commentary.Busy())
	{
		const FString Held = MoveTemp(SpeakHeld);
		SpeakHeld.Reset();
		Speak(Held, true);
	}
	if (SpeakUntil > 0 && Now > SpeakUntil && !bSaying && !SayQueue.Num())
	{
		SpeakUntil = 0;
		if (Sound) Sound->Stop();
	}
	// (unasked thoughts held through the hole's flyover: given as it ends, if the shot's still to play)
	if (!AutoHeld.IsEmpty() && !Round->Flyover.bOn && !Round->bHeld)
	{
		const FString Text = MoveTemp(AutoHeld);
		AutoHeld.Reset();
		if (Round->Phase == AOTGRound::EPhase::Ready) Answer(Text, true);
	}
	Listen(Dt);
}

void FOTGRoundCaddieTalk::Listen(float Dt)
{
	const bool bWake = otg::prefs::CaddieWake();
	const bool bWanted = otg::prefs::CaddieTalk() && (bKey || bWake) && !Round->bHeld;
	if (!bWanted)
	{
		// (the microphone isn't left open with nothing to listen for)
		if (Mic) Mic->Close();
		return;
	}
	if (Checked == 0) Check();
	if (Checked != 2) return;
	if (!bCanHear)
	{
		if (bWake && !bToldNoHear)
		{
			bToldNoHear = true;
			Tell(TEXT("\"Hey Caddie\" is on, but the caddie's listening is missing (run the installer again to repair it)"), 9);
		}
		return;
	}
	if (!Mic) Mic = MakeShared<FOTGCaddieMic>();
	FOTGCaddieMic& M = *Mic;
	if (!M.bOpen)
	{
		FString Name;
		const int32 Index = otg::audio::MicrophoneIndex(Name);
		if (Name.IsEmpty() || !M.Open(Index))
		{
			bCanHear = false;
			Tell(TEXT("The caddie can't hear you: no microphone could be opened (Settings > Sound)"), 9);
			UE_LOG(LogOTGRound, Warning, TEXT("Caddie: no microphone could be opened"));
			return;
		}
		UE_LOG(LogOTGRound, Display, TEXT("Caddie: listening on %s%s"), *Name, bWake ? TEXT(" for \"Hey Caddie\"") : TEXT(""));
	}

	// this tick's sound, at 16 kHz mono (each sample the mean of the device's that fall in it), and how loud
	M.Chunk.Reset();
	M.Take(M.Raw);
	double SumSq = 0;
	const double Step = double(TalkRate) / M.Rate;
	for (int32 i = 0; i + M.Channels <= M.Raw.Num(); i += M.Channels)
	{
		double V = 0;
		for (int32 c = 0; c < M.Channels; c++) V += M.Raw[i + c];
		M.Acc += V / M.Channels;
		M.AccN++;
		M.Phase += Step;
		if (M.Phase >= 1)
		{
			M.Phase -= 1;
			const double S = FMath::Clamp(M.Acc / M.AccN, -1.0, 1.0);
			M.Acc = 0;
			M.AccN = 0;
			SumSq += S * S;
			M.Chunk.Add(int16(S * 32767));
		}
	}
	if (!M.Chunk.Num()) return;
	const double Secs = double(M.Chunk.Num()) / TalkRate;
	const double Rms = FMath::Sqrt(SumSq / M.Chunk.Num());

	// (nothing is listened to while the last thing said is being written out, or the caddie is talking)
	const double Now = FPlatformTime::Seconds();
	if (bBusy || SpeakUntil > 0 || (Round && Round->Commentary.Speaking()))
	{
		M.Said.Reset();
		M.Pre.Reset();
		M.bSpeech = false;
		M.LoudFor = M.QuietFor = 0;
		return;
	}

	// the talk key held: all of it kept, sent when the key comes up (Key) - or after 20 seconds
	if (bKey)
	{
		M.Said.Append(M.Chunk);
		if (M.Said.Num() > 20 * TalkRate) Send(true);
		return;
	}

	// "Hey Caddie": something said - louder than the room for a moment - is kept until it's been
	// quiet for most of a second, then written out by the helper
	const bool bLoud = Rms > FMath::Max(0.012, M.Floor * 3.5);
	if (!M.bSpeech)
	{
		M.Floor = FMath::Lerp(M.Floor, Rms, FMath::Min(1.0, Secs * (Rms < M.Floor ? 2.0 : 0.3)));
		M.LoudFor = bLoud ? M.LoudFor + Secs : 0;
		M.Pre.Append(M.Chunk);
		if (M.Pre.Num() > TalkRate / 2) M.Pre.RemoveAt(0, M.Pre.Num() - TalkRate / 2, EAllowShrinking::No);
		if (M.LoudFor >= 0.09)
		{
			M.bSpeech = true;
			M.Said = M.Pre;
			M.QuietFor = 0;
		}
		return;
	}
	M.Said.Append(M.Chunk);
	M.QuietFor = bLoud ? 0 : M.QuietFor + Secs;
	const double Long = double(M.Said.Num()) / TalkRate;
	if (M.QuietFor >= (Now < ArmedUntil ? 1.1 : 0.8) || Long >= 15)
	{
		// (a club on a ball, a cough: too short to be the phrase)
		if (Long - M.QuietFor >= 0.45) Send(Now < ArmedUntil);
		else M.Said.Reset();
		M.bSpeech = false;
		M.LoudFor = M.QuietFor = 0;
		M.Pre.Reset();
	}
}

void FOTGRoundCaddieTalk::Send(bool bDirect)
{
	AOTGRound* R = Round;
	UOTGHelperSubsystem* HS = TalkHelper(R);
	if (!Mic || !HS) return;
	TArray<int16> Samples = MoveTemp(Mic->Said);
	Mic->Said.Reset();
	Mic->bSpeech = false;
	if (Samples.Num() < TalkRate * 4 / 10)
	{
		if (bDirect) Tell(TEXT("Caddie: I didn't catch that"), 4);
		return;
	}
	// (the recording, for the helper to read: the last few kept, in the game's Saved folder)
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Caddie") / FString::Printf(TEXT("heard-%d.wav"), Sent++ % 4));
	if (!FFileHelper::SaveArrayToFile(TalkWav(Samples, TalkRate), *File)) return;
	bBusy = true;
	if (bDirect) Tell(TEXT("Caddie: ..."), 20);
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("file"), File);
	TWeakObjectPtr<AOTGRound> Weak(R);
	const double Secs = double(Samples.Num()) / TalkRate;
	HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/hear"), TalkJson(Body), [Weak, bDirect, Secs](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCaddieTalk& T = R->CaddieTalk;
		T.bBusy = false;
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (Code != 200 || !Json.IsValid() || !Json->TryGetObject(O))
		{
			if (Code == 501) T.bCanHear = false;
			UE_LOG(LogOTGRound, Warning, TEXT("Caddie: couldn't make out what was said (%d: %s)"), Code, *Raw.Left(200));
			if (bDirect) T.Tell(TEXT("Caddie: I couldn't hear that"), 5);
			return;
		}
		FString Text, Rest;
		bool bWake = false;
		(*O)->TryGetStringField(TEXT("text"), Text);
		(*O)->TryGetStringField(TEXT("rest"), Rest);
		(*O)->TryGetBoolField(TEXT("wake"), bWake);
		UE_LOG(LogOTGRound, Verbose, TEXT("Caddie heard (%.1f s%s): %s"), Secs, bWake ? TEXT(", the phrase") : TEXT(""), *Text);
		const double Now = FPlatformTime::Seconds();
		const bool bArmed = Now < T.ArmedUntil;
		if (bDirect || bArmed)
		{
			// (asked outright: the key held, or straight after "Hey Caddie" by itself)
			T.ArmedUntil = 0;
			if (Rest.IsEmpty()) T.Tell(TEXT("Caddie: I didn't catch that"), 4);
			else T.Ask(Rest);
		}
		else if (bWake)
		{
			// ("Hey Caddie, what's the play?" in one go - or the phrase alone: the next thing said is the question)
			TArray<FString> Words;
			Rest.ParseIntoArrayWS(Words);
			if (Words.Num() >= 2) T.Ask(Rest);
			else
			{
				T.ArmedUntil = Now + 8;
				T.Tell(TEXT("Caddie: yes?"), 8);
			}
		}
		// (anything else said in the room: dropped)
	});
}
