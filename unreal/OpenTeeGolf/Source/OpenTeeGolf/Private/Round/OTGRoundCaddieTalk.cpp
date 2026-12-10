// The caddie spoken to (FOTGRoundCaddieTalk, OTGRoundParts.h): the question - typed, said with the talk
// key held, or said after "Hey Caddie" - sent with the shot's situation to the course helper
// (lib/caddie.js: /api/helper/caddie/ask, /hear, /say), the answer shown and spoken. The microphone
// is the engine's (AudioCaptureCore), brought down to 16 kHz mono here and handed to the helper as a
// WAV file in Saved/Caddie; the helper's spoken answer comes back as a WAV file too.

#include "Round/OTGRound.h"
#include "Round/OTGCaddie.h"
#include "App/OTGPrefs.h"
#include "App/OTGHelperSubsystem.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/OTGUnits.h"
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
	Audio::FAudioCaptureSynth Synth;
	int32 Rate = 48000, Channels = 1;
	bool bOpen = false;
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
		if (R->Weather.Wetness() > 0) J->SetBoolField(TEXT("wetGround"), true);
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
			C->SetNumberField(TEXT("slopeAndAirAdd"), TalkUnits(A.GroundM));
		}
		if (A.Kind == FOTGCaddieAdvice::EKind::Pitch) C->SetNumberField(TEXT("swingPercentOfFull"), FMath::RoundToInt(A.Power * 100));
		C->SetNumberField(TEXT("expectedCarry"), TalkUnits(A.CarryM));
		C->SetNumberField(TEXT("expectedTotal"), TalkUnits(A.TotalM));
		C->SetStringField(TEXT("aim"), A.AimM == 0 ? FString(TEXT("at the target")) : FString::Printf(TEXT("%d %s %s of it"), FMath::Abs(TalkUnits(A.AimM)), Unit, A.AimM > 0 ? TEXT("right") : TEXT("left")));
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
	Round->Hud->SetCaddieTalk(Heard.IsEmpty() ? Note : TEXT("You: ") + Heard, Said);
}

void FOTGRoundCaddieTalk::Tell(const FString& What, double Seconds)
{
	Heard.Reset();
	Said.Reset();
	Note = What;
	ShowUntil = FPlatformTime::Seconds() + Seconds;
	Show();
}

void FOTGRoundCaddieTalk::Ask(const FString& Question)
{
	AOTGRound* R = Round;
	const FString Q = Question.TrimStartAndEnd();
	UOTGHelperSubsystem* HS = TalkHelper(R);
	if (Q.IsEmpty() || !R || !R->Data || !R->Turns.Game || !HS) return;
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("question"), Q);
	const TSharedRef<FJsonObject> Sit = R->Caddie.Situation();
	const FString Plain = Sit->GetStringField(TEXT("plain"));
	Body->SetObjectField(TEXT("situation"), Sit);
	const FString Brain = otg::prefs::CaddieBrain();
	Body->SetStringField(TEXT("brain"), Brain);
	Heard = Q;
	Said = TEXT("...");
	Note.Reset();
	ShowUntil = 0;
	Show();
	UE_LOG(LogOTGRound, Display, TEXT("Caddie asked: %s"), *Q);
	if (Brain == TEXT("plain"))
	{
		// (the game's own words: no helper, no model)
		Said = Plain;
		ShowUntil = FPlatformTime::Seconds() + 12;
		Show();
		UE_LOG(LogOTGRound, Display, TEXT("Caddie says (numbers): %s"), *Plain);
		Speak(Plain);
		return;
	}
	TWeakObjectPtr<AOTGRound> Weak(R);
	HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/ask"), TalkJson(Body), [Weak, Plain](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCaddieTalk& T = R->CaddieTalk;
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
		T.Said = Text;
		T.ShowUntil = FPlatformTime::Seconds() + FMath::Clamp(6.0 + Text.Len() * 0.07, 9.0, 30.0);
		T.Show();
		UE_LOG(LogOTGRound, Display, TEXT("Caddie says (%s%s%s): %s"), *Source, Why.IsEmpty() ? TEXT("") : TEXT(" - "), *Why, *Text);
		T.Speak(Text);
	});
}

void FOTGRoundCaddieTalk::Speak(const FString& Text)
{
	AOTGRound* R = Round;
	UOTGHelperSubsystem* HS = TalkHelper(R);
	// (the helper is asked what it can do before the first answer is spoken; a typed question that
	// comes before that is answered in text only)
	if (Checked == 0) Check();
	if (!HS || !bCanSay || !otg::prefs::CaddieSpeak() || FParse::Param(FCommandLine::Get(), TEXT("nosound"))) return;
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("text"), Text);
	TWeakObjectPtr<AOTGRound> Weak(R);
	HS->Request(TEXT("POST"), TEXT("/api/helper/caddie/say"), TalkJson(Body), [Weak](int32 Code, TSharedPtr<FJsonValue> Json, const FString& Raw) {
		AOTGRound* R = Weak.Get();
		if (!R) return;
		FOTGRoundCaddieTalk& T = R->CaddieTalk;
		const TSharedPtr<FJsonObject>* O = nullptr;
		FString File;
		if (Code != 200 || !Json.IsValid() || !Json->TryGetObject(O) || !(*O)->TryGetStringField(TEXT("file"), File))
		{
			if (Code == 501) T.bCanSay = false;
			UE_LOG(LogOTGRound, Warning, TEXT("Caddie: couldn't speak (%d: %s)"), Code, *Raw.Left(200));
			return;
		}
		// (a 16-bit mono WAV, its 44-byte header first: lib/caddie.js writes it so)
		TArray<uint8> B;
		if (!FFileHelper::LoadFileToArray(B, *File) || B.Num() <= 44) return;
		uint32 Rate = 24000;
		FMemory::Memcpy(&Rate, B.GetData() + 24, 4);
		const int32 Bytes = (B.Num() - 44) & ~1;
		if (T.Sound) T.Sound->Stop();
		T.Wave = NewObject<USoundWaveProcedural>(R);
		T.Wave->SetSampleRate(Rate);
		T.Wave->NumChannels = 1;
		T.Wave->Duration = INDEFINITELY_LOOPING_DURATION;
		T.Wave->SoundGroup = SOUNDGROUP_Voice;
		T.Wave->bLooping = false;
		T.Wave->QueueAudio(B.GetData() + 44, Bytes);
		T.Sound = UGameplayStatics::CreateSound2D(R, T.Wave, 1.0f, 1.0f, 0.0f, nullptr, false, false);
		if (!T.Sound) return;
		T.Sound->bIsUISound = true;   // (heard with the game paused too)
		T.Sound->Play();
		// (a made-as-it-plays sound never ends by itself: stopped when its samples have run out - and
		// nothing is listened to while the caddie's own voice is in the room)
		T.SpeakUntil = FPlatformTime::Seconds() + double(Bytes) / 2 / FMath::Max(1u, Rate) + 0.4;
		T.ShowUntil = FMath::Max(T.ShowUntil, T.SpeakUntil + 4);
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
		}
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
		if (Checked == 0) Check();
		if (Checked == 2 && !bCanHear)
		{
			Tell(TEXT("The caddie can't hear you yet: its listening isn't installed (see the README). In the console: OTG.Caddie.Ask <your question>"), 9);
			return;
		}
		if (Mic) { Mic->Said = Mic->Pre; Mic->bSpeech = false; }
		if (!bBusy) Tell(TEXT("Caddie: listening..."), 30);
	}
	else if (Mic && Mic->bOpen && !bBusy) Send(true);
}

void FOTGRoundCaddieTalk::Stop()
{
	if (Mic && Mic->bOpen) { Mic->Synth.AbortCapturing(); Mic->bOpen = false; }
	Mic.Reset();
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
	if (SpeakUntil > 0 && Now > SpeakUntil)
	{
		SpeakUntil = 0;
		if (Sound) Sound->Stop();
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
		if (Mic && Mic->bOpen) { Mic->Synth.AbortCapturing(); Mic->bOpen = false; }
		return;
	}
	if (Checked == 0) Check();
	if (Checked != 2) return;
	if (!bCanHear)
	{
		if (bWake && !bToldNoHear)
		{
			bToldNoHear = true;
			Tell(TEXT("\"Hey Caddie\" is on, but the caddie's listening isn't installed (see the README)"), 9);
		}
		return;
	}
	if (!Mic) Mic = MakeShared<FOTGCaddieMic>();
	FOTGCaddieMic& M = *Mic;
	if (!M.bOpen)
	{
		Audio::FCaptureDeviceInfo Info;
		if (!M.Synth.GetDefaultCaptureDeviceInfo(Info) || !M.Synth.OpenDefaultStream() || !M.Synth.StartCapturing())
		{
			bCanHear = false;
			Tell(TEXT("The caddie can't hear you: no microphone could be opened"), 9);
			UE_LOG(LogOTGRound, Warning, TEXT("Caddie: no microphone could be opened"));
			return;
		}
		M.Rate = FMath::Max(8000, Info.PreferredSampleRate);
		M.Channels = FMath::Max(1, Info.InputChannels);
		M.bOpen = true;
		UE_LOG(LogOTGRound, Display, TEXT("Caddie: listening on %s (%d Hz, %d channel%s)%s"), *Info.DeviceName, M.Rate, M.Channels, M.Channels == 1 ? TEXT("") : TEXT("s"),
			bWake ? TEXT(" for \"Hey Caddie\"") : TEXT(""));
	}

	// this tick's sound, at 16 kHz mono (each sample the mean of the device's that fall in it), and how loud
	M.Chunk.Reset();
	M.Raw.Reset();
	M.Synth.GetAudioData(M.Raw);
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
	if (bBusy || SpeakUntil > 0)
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
