// The unfinished round, written as it's played and carried on with later: see OTGRoundKeep.h.

#include "Round/OTGRoundKeep.h"
#include "Round/OTGRound.h"
#include "Round/OTGHistory.h"
#include "Course/OTGCourseData.h"
#include "UI/Hud/SOTGHud.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGKeep, Log, All);

#include "Round/OTGRoundShared.h"

namespace
{
	constexpr int32 KeepVersion = 1;

	TSharedPtr<FJsonValue> KeepNum(double V) { return MakeShared<FJsonValueNumber>(V); }

	template <class T> TArray<TSharedPtr<FJsonValue>> KeepNums(const T& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const auto V : In) Out.Add(KeepNum(double(V)));
		return Out;
	}

	TArray<double> KeepReadNums(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<double> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Key, A)) for (const TSharedPtr<FJsonValue>& V : *A) Out.Add(V->AsNumber());
		return Out;
	}

	TArray<TSharedPtr<FJsonObject>> KeepReadObjects(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<TSharedPtr<FJsonObject>> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Key, A))
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				const TSharedPtr<FJsonObject>* X = nullptr;
				if (V->TryGetObject(X)) Out.Add(*X);
			}
		return Out;
	}

	int32 KeepInt(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, int32 Or = 0) { int32 V = Or; O->TryGetNumberField(Key, V); return V; }
	double KeepDouble(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double Or = 0) { double V = Or; O->TryGetNumberField(Key, V); return V; }
	bool KeepBool(const TSharedPtr<FJsonObject>& O, const TCHAR* Key) { bool V = false; O->TryGetBoolField(Key, V); return V; }
	FString KeepString(const TSharedPtr<FJsonObject>& O, const TCHAR* Key) { FString V; O->TryGetStringField(Key, V); return V; }

	void KeepSetV3(const TSharedRef<FJsonObject>& O, const TCHAR* Key, const otg::V3& P) { O->SetArrayField(Key, { KeepNum(P.x), KeepNum(P.y), KeepNum(P.z) }); }
	otg::V3 KeepV3(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		const TArray<double> D = KeepReadNums(O, Key);
		return D.Num() == 3 ? otg::V3{ D[0], D[1], D[2] } : otg::V3{ 0, 0, 0 };
	}

	otg::Surface KeepLie(const TSharedPtr<FJsonObject>& O) { return otg::Surface(FMath::Clamp(KeepInt(O, TEXT("lie"), int32(otg::Surface::Rough)), 0, int32(otg::Surface::Oob))); }

	TSharedPtr<FJsonObject> KeepRead()
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *otg::unfinished::Path(), FFileHelper::EHashOptions::None, FILEREAD_Silent)) return nullptr;
		TSharedPtr<FJsonObject> O;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O.IsValid() || KeepInt(O, TEXT("version")) != KeepVersion)
		{
			UE_LOG(LogOTGKeep, Warning, TEXT("The unfinished round doesn't read: %s"), *otg::unfinished::Path());
			return nullptr;
		}
		return O;
	}

	bool KeepSetup(const TSharedPtr<FJsonObject>& O, FOTGRoundSetup& Out)
	{
		const TSharedPtr<FJsonObject>* S = nullptr;
		return O->TryGetObjectField(TEXT("setup"), S) && FJsonObjectConverter::JsonObjectToUStruct(S->ToSharedRef(), &Out);
	}
}

// ------------------------------------------------------------------ the file

FString otg::unfinished::Path() { return otg::history::Folder() / TEXT("unfinished.json"); }

TOptional<otg::unfinished::FInfo> otg::unfinished::Get()
{
	const TSharedPtr<FJsonObject> O = KeepRead();
	FInfo I;
	if (!O || !KeepSetup(O, I.Setup) || I.Setup.CourseId.IsEmpty()) return {};
	I.Setup.bResume = true;
	I.CourseId = I.Setup.CourseId;
	I.CourseName = KeepString(O, TEXT("courseName"));
	I.Line = KeepString(O, TEXT("line"));
	I.Players = KeepString(O, TEXT("who"));
	FDateTime::ParseIso8601(*KeepString(O, TEXT("saved")), I.SavedAt);
	return I;
}

void otg::unfinished::Discard() { IFileManager::Get().Delete(*Path(), false, true, true); }

// ------------------------------------------------------------------ writing it

bool FOTGRoundKeep::Wanted() const
{
	const AOTGRound& R = *Round;
	return R.Data && R.Turns.Game && !R.bRange && !R.bMini && !R.bPractice && !R.RangeMode.Game && !R.Online.bOn && !R.Replay.bWatch;
}

bool FOTGRoundKeep::HasPlay() const
{
	if (!Wanted() || Round->Phase == AOTGRound::EPhase::Done) return false;
	if (Round->Strokes > 0) return true;
	for (const FOTGSide& S : Round->Turns.Game->Sides)
	{
		if (S.Strokes > 0 || S.Attempts.Num()) return true;
		for (int32 X : S.Scores) if (X >= 0) return true;
	}
	return false;
}

void FOTGRoundKeep::Tick()
{
	const AOTGRound& R = *Round;
	if (R.bHeld || R.Replay.bOn || R.Phase == AOTGRound::EPhase::Flying || !Wanted()) return;
	const FString Now = FString::Printf(TEXT("%d %d %d %d %d %d"), int32(R.Phase), R.HoleIndex, R.Turns.SideIdx, R.Strokes, R.History.Rec.Shots.Num(), int32(R.Penalty.bOn));
	if (Now == Stamp) return;
	Stamp = Now;
	Save();
}

void FOTGRoundKeep::Save()
{
	const AOTGRound& R = *Round;
	// (a ball in the air, or a replay in the round's place: as it was last written)
	if (!HasPlay() || R.Replay.bOn || R.Phase == AOTGRound::EPhase::Flying) return;
	const FOTGGame& G = *R.Turns.Game;
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetNumberField(TEXT("version"), KeepVersion);
	O->SetStringField(TEXT("saved"), FDateTime::UtcNow().ToIso8601());
	O->SetStringField(TEXT("courseName"), !R.Data->CourseName.IsEmpty() ? R.Data->CourseName : R.Data->CourseId.Replace(TEXT("_"), TEXT(" ")));
	O->SetNumberField(TEXT("courseHoles"), R.Data->Holes.Num());

	// what the menu says of it
	{
		int32 Done = 0, Over = 0;
		for (int32 h = 0; h < R.Data->Holes.Num(); h++)
		{
			bool bAll = true;
			for (const FOTGSide& S : G.Sides) bAll &= S.Scores.IsValidIndex(h) && S.Scores[h] >= 0;
			if (!bAll) continue;
			Done++;
			Over += G.Sides[0].Scores[h] - R.Data->Holes[h].Par;
		}
		const bool bPart = R.Phase != AOTGRound::EPhase::Holed && R.Strokes > 0;
		FString Line = R.Phase == AOTGRound::EPhase::Holed ? FString::Printf(TEXT("Hole %d finished"), R.Hole().Number) : FString::Printf(TEXT("Hole %d"), R.Hole().Number);
		if (bPart && G.Single()) Line += FString::Printf(TEXT(", %d stroke%s played"), R.Strokes, R.Strokes == 1 ? TEXT("") : TEXT("s"));
		if (Done) Line += FString::Printf(TEXT("  ·  %d hole%s done"), Done, Done == 1 ? TEXT("") : TEXT("s"));
		if (Done && G.Single()) Line += Over ? FString::Printf(TEXT(", %+d"), Over) : FString(TEXT(", level par"));
		O->SetStringField(TEXT("line"), Line);
		TArray<FString> Names;
		for (const FOTGGamePlayer& P : G.Players) Names.Add(P.Name);
		O->SetStringField(TEXT("who"), FString::Join(Names, TEXT(", ")) + TEXT("  ·  ") + G.F.Name);
	}

	// the round as the menu set it up, and the players as they were (a profile may change or go)
	FOTGRoundSetup Setup = R.Setup_;
	Setup.LastPlayed.Reset();
	if (const TSharedPtr<FJsonObject> S = FJsonObjectConverter::UStructToJsonObject(Setup)) O->SetObjectField(TEXT("setup"), S);
	TArray<TSharedPtr<FJsonValue>> Players, Sides, Options;
	for (const FOTGGamePlayer& P : G.Players)
	{
		TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
		X->SetStringField(TEXT("id"), P.Id);
		X->SetStringField(TEXT("name"), P.Name);
		X->SetStringField(TEXT("tee"), P.Tee);
		X->SetStringField(TEXT("team"), P.Team);
		X->SetArrayField(TEXT("colour"), { KeepNum(P.Colour.R), KeepNum(P.Colour.G), KeepNum(P.Colour.B) });
		X->SetNumberField(TEXT("handicap"), P.Handicap);
		X->SetBoolField(TEXT("left"), P.bLeftHanded);
		Players.Add(MakeShared<FJsonValueObject>(X));
	}
	O->SetArrayField(TEXT("players"), Players);

	// the play
	TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
	S->SetNumberField(TEXT("phase"), int32(R.Phase));
	S->SetNumberField(TEXT("hole"), R.HoleIndex);
	S->SetArrayField(TEXT("started"), KeepNums(R.HolesStarted));
	S->SetArrayField(TEXT("order"), KeepNums(G.Order));
	S->SetNumberField(TEXT("side"), R.Turns.SideIdx);
	S->SetNumberField(TEXT("next"), R.Turns.NextSide);
	KeepSetV3(S, TEXT("pin"), R.Pin());
	KeepSetV3(S, TEXT("ball"), R.Ball);
	KeepSetV3(S, TEXT("prev"), R.PrevBall);
	S->SetNumberField(TEXT("lie"), int32(R.Lie));
	S->SetNumberField(TEXT("strokes"), R.Strokes);
	S->SetNumberField(TEXT("heading"), R.Heading);
	S->SetNumberField(TEXT("aimDist"), R.AimDist);
	S->SetStringField(TEXT("club"), R.Club);
	S->SetBoolField(TEXT("clubPicked"), R.bClubPicked);
	S->SetBoolField(TEXT("aimPicked"), R.bAimPicked);
	S->SetBoolField(TEXT("autoPutt"), R.bAutoPuttDue);
	for (const FOTGSide& Sd : G.Sides)
	{
		TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
		X->SetArrayField(TEXT("scores"), KeepNums(Sd.Scores));
		X->SetArrayField(TEXT("mulligans"), KeepNums(Sd.Mulligans));
		KeepSetV3(X, TEXT("ball"), Sd.Ball);
		KeepSetV3(X, TEXT("prev"), Sd.PrevBall);
		X->SetNumberField(TEXT("lie"), int32(Sd.Lie));
		X->SetNumberField(TEXT("strokes"), Sd.Strokes);
		X->SetNumberField(TEXT("shots"), Sd.Shots);
		X->SetBoolField(TEXT("holed"), Sd.bHoled);
		X->SetBoolField(TEXT("picked"), Sd.bPicked);
		TArray<TSharedPtr<FJsonValue>> Tries;
		for (const FOTGAttempt& A : Sd.Attempts)
		{
			TSharedRef<FJsonObject> T = MakeShared<FJsonObject>();
			KeepSetV3(T, TEXT("ball"), A.Ball);
			T->SetNumberField(TEXT("lie"), int32(A.Lie));
			T->SetNumberField(TEXT("strokes"), A.Strokes);
			T->SetBoolField(TEXT("holed"), A.bHoled);
			T->SetNumberField(TEXT("by"), A.By);
			Tries.Add(MakeShared<FJsonValueObject>(T));
		}
		X->SetArrayField(TEXT("attempts"), Tries);
		Sides.Add(MakeShared<FJsonValueObject>(X));
	}
	S->SetArrayField(TEXT("sides"), Sides);
	// (out of bounds or the water, the choice not made yet)
	if (R.Penalty.bOn)
	{
		for (const AOTGRound::FPenaltyOption& P : R.Penalty.Options)
		{
			TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
			X->SetStringField(TEXT("label"), P.Label);
			KeepSetV3(X, TEXT("ball"), P.Ball);
			X->SetNumberField(TEXT("strokes"), P.Strokes);
			Options.Add(MakeShared<FJsonValueObject>(X));
		}
		S->SetArrayField(TEXT("penalty"), Options);
		S->SetStringField(TEXT("penaltyTitle"), R.Penalty.Title);
		S->SetNumberField(TEXT("penaltyPicked"), R.Penalty.Picked);
	}
	O->SetObjectField(TEXT("play"), S);

	// the weather as it is now
	const FOTGWeather& W = R.Weather;
	TSharedRef<FJsonObject> Wx = MakeShared<FJsonObject>();
	Wx->SetStringField(TEXT("key"), W.Key);
	Wx->SetStringField(TEXT("label"), W.Label);
	Wx->SetArrayField(TEXT("numbers"), KeepNums(TArray<double>{ W.WindMph, W.GustMph, W.WindFromMet, W.TempC, W.Humidity, W.PressureHpa, W.RainMm, W.Cloud, W.Fog, W.Ground }));
	Wx->SetBoolField(TEXT("relative"), W.bRelative);
	Wx->SetBoolField(TEXT("live"), W.bLive);
	Wx->SetArrayField(TEXT("windRel"), KeepNums(R.WindRel));
	Wx->SetNumberField(TEXT("sunHour"), R.SunHour);
	Wx->SetNumberField(TEXT("stage"), R.Changing.WxStage);
	O->SetObjectField(TEXT("weather"), Wx);

	// History's record so far - the hole being played too - so it stays one round there
	if (R.History.bOn)
	{
		O->SetStringField(TEXT("history"), FBase64::Encode(otg::history::Encode(R.History.Rec)));
		O->SetStringField(TEXT("historyFile"), FPaths::GetCleanFilename(R.History.Path));
		O->SetNumberField(TEXT("seconds"), FPlatformTime::Seconds() - R.History.StartedAt);
	}

	FString Text;
	FJsonSerializer::Serialize(O, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
	// (beside it first, then in its place: never half written)
	const FString Path = otg::unfinished::Path(), Part = Path + TEXT(".part");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	if (!FFileHelper::SaveStringToFile(Text, *Part, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !IFileManager::Get().Move(*Path, *Part, true, true))
	{
		UE_LOG(LogOTGKeep, Warning, TEXT("The unfinished round couldn't be written: %s"), *Path);
		return;
	}
	UE_LOG(LogOTGKeep, Verbose, TEXT("Unfinished round written: hole %d, %d strokes, phase %d"), R.Hole().Number, R.Strokes, int32(R.Phase));
}

void FOTGRoundKeep::OnQuit()
{
	if (!Wanted()) return;
	Round->Replay.Stop();
	if (Round->Phase == AOTGRound::EPhase::Flying && Round->bHasRes) Round->FinishShot();
	if (!HasPlay()) return;
	Save();
	UE_LOG(LogOTGKeep, Display, TEXT("Round left on hole %d, %d strokes: kept to carry on with"), Round->Hole().Number, Round->Strokes);
}

void FOTGRoundKeep::OnRoundDone()
{
	if (Wanted()) otg::unfinished::Discard();
}

// ------------------------------------------------------------------ carrying on with it

bool FOTGRoundKeep::Open(FOTGRoundSetup& Setup, int32 CourseHoles)
{
	From.Reset();
	if (!Setup.bResume) return false;
	Setup.bResume = false;
	bRefused = true;
	const TSharedPtr<FJsonObject> O = KeepRead();
	const TSharedPtr<FJsonObject>* S = nullptr;
	FOTGRoundSetup Kept;
	if (!O || !O->TryGetObjectField(TEXT("play"), S) || !KeepSetup(O, Kept) || Kept.CourseId != Setup.CourseId) return false;
	// (the course built again with other holes: its scores wouldn't fit)
	const int32 H = KeepInt(*S, TEXT("hole"), -1);
	if (KeepInt(O, TEXT("courseHoles")) != CourseHoles || H < 0 || H >= CourseHoles)
	{
		UE_LOG(LogOTGKeep, Warning, TEXT("The unfinished round was on %d holes, the course has %d now: started afresh"), KeepInt(O, TEXT("courseHoles")), CourseHoles);
		return false;
	}
	From = O;
	bRefused = false;
	return true;
}

bool FOTGRoundKeep::Players(TArray<FOTGGamePlayer>& Out) const
{
	if (!From) return false;
	Out.Reset();
	for (const TSharedPtr<FJsonObject>& X : KeepReadObjects(From, TEXT("players")))
	{
		FOTGGamePlayer P;
		P.Id = KeepString(X, TEXT("id"));
		P.Name = KeepString(X, TEXT("name"));
		P.Tee = KeepString(X, TEXT("tee"));
		P.Team = KeepString(X, TEXT("team"));
		const TArray<double> C = KeepReadNums(X, TEXT("colour"));
		if (C.Num() == 3) P.Colour = FLinearColor(C[0], C[1], C[2]);
		P.Handicap = KeepDouble(X, TEXT("handicap"));
		P.bLeftHanded = KeepBool(X, TEXT("left"));
		Out.Add(P);
	}
	return Out.Num() > 0;
}

bool FOTGRoundKeep::RestoreWeather()
{
	const TSharedPtr<FJsonObject>* X = nullptr;
	if (!From || !From->TryGetObjectField(TEXT("weather"), X)) return false;
	const TArray<double> D = KeepReadNums(*X, TEXT("numbers")), Rel = KeepReadNums(*X, TEXT("windRel"));
	if (D.Num() != 10 || Rel.Num() != Round->Data->Holes.Num()) return false;
	FOTGWeather W;
	W.Key = KeepString(*X, TEXT("key"));
	W.Label = KeepString(*X, TEXT("label"));
	W.WindMph = D[0]; W.GustMph = D[1]; W.WindFromMet = D[2]; W.TempC = D[3]; W.Humidity = D[4];
	W.PressureHpa = D[5]; W.RainMm = D[6]; W.Cloud = D[7]; W.Fog = D[8]; W.Ground = D[9];
	W.bRelative = KeepBool(*X, TEXT("relative"));
	W.bLive = KeepBool(*X, TEXT("live"));   // (live: fetched again in 15 minutes and blended in, as ever)
	Round->Weather = W;
	Round->WindRel = Rel;
	Round->Changing.WxStage = KeepInt(*X, TEXT("stage"));
	const double Hour = KeepDouble(*X, TEXT("sunHour"), -1);
	if (Hour != Round->SunHour) Round->SetSunHour(Hour);
	return true;
}

// The hole isn't as it was left - the course edited since: the pin moved, or a ball now lies in the
// water, out of bounds or well above or below the ground
bool FOTGRoundKeep::HoleChanged(const TSharedPtr<FJsonObject>& S) const
{
	const AOTGRound& R = *Round;
	if (Dist(KeepV3(S, TEXT("pin")), R.Pin()) > 0.5) return true;
	auto Off = [&R](const otg::V3& B) {
		const otg::Surface At = R.Course.SurfaceAt(B.x, B.z);
		return At == otg::Surface::Water || At == otg::Surface::Oob || At == otg::Surface::None || FMath::Abs(R.OnGround(B.x, B.z).y - B.y) > 1.0;
	};
	for (const TSharedPtr<FJsonObject>& X : KeepReadObjects(S, TEXT("sides")))
		if (!KeepBool(X, TEXT("holed")) && Off(KeepV3(X, TEXT("ball")))) return true;
	const int32 Phase = KeepInt(S, TEXT("phase"));
	return (Phase == int32(AOTGRound::EPhase::Ready) || Phase == int32(AOTGRound::EPhase::Resting)) && Off(KeepV3(S, TEXT("ball")));
}

bool FOTGRoundKeep::RestorePlay()
{
	using EPhase = AOTGRound::EPhase;
	AOTGRound& R = *Round;
	const TSharedPtr<FJsonObject> O = From;
	From.Reset();
	const TSharedPtr<FJsonObject>* Play = nullptr;
	if (!O || !O->TryGetObjectField(TEXT("play"), Play)) return false;
	const TSharedPtr<FJsonObject> S = *Play;
	FOTGGame& G = *R.Turns.Game;
	const TArray<TSharedPtr<FJsonObject>> Sides = KeepReadObjects(S, TEXT("sides"));
	if (Sides.Num() != G.Sides.Num()) return false;
	const int32 Hole = KeepInt(S, TEXT("hole"));

	// the scores so far, the honour, the holes started, and History's record of it all
	for (int32 i = 0; i < Sides.Num(); i++)
	{
		const TArray<double> Scores = KeepReadNums(Sides[i], TEXT("scores"));
		for (int32 h = 0; h < Scores.Num() && h < G.Sides[i].Scores.Num(); h++) G.Sides[i].Scores[h] = int32(Scores[h]);
		const TArray<double> Mulls = KeepReadNums(Sides[i], TEXT("mulligans"));   // (none in a round left before they were kept)
		for (int32 h = 0; h < Mulls.Num() && h < G.Sides[i].Mulligans.Num(); h++) G.Sides[i].Mulligans[h] = int32(Mulls[h]);
	}
	{
		TArray<int32> Order;
		for (double X : KeepReadNums(S, TEXT("order"))) if (G.Sides.IsValidIndex(int32(X))) Order.AddUnique(int32(X));
		if (Order.Num() == G.Sides.Num()) G.Order = Order;
	}
	R.HolesStarted.Reset();
	for (double X : KeepReadNums(S, TEXT("started"))) R.HolesStarted.Add(int32(X));
	{
		TArray<uint8> Bytes;
		FOTGHistoryRound Rec;
		if (FBase64::Decode(KeepString(O, TEXT("history")), Bytes) && Bytes.Num() && otg::history::Decode(Bytes, Rec) && Rec.Players.Num() == G.Players.Num())
		{
			R.History.Rec = MoveTemp(Rec);
			R.History.bOn = true;
			const FString File = FPaths::GetCleanFilename(KeepString(O, TEXT("historyFile")));
			R.History.Path = File.IsEmpty() ? FString() : otg::history::Folder() / File;
			R.History.StartedAt = FPlatformTime::Seconds() - KeepDouble(O, TEXT("seconds"));
		}
	}

	// the hole finished: on to the next one, if there's one left
	EPhase Phase = EPhase(FMath::Clamp(KeepInt(S, TEXT("phase")), 0, int32(EPhase::Holed)));
	R.HoleIndex = Hole;
	if (Phase == EPhase::Holed)
		for (int32 h = R.FirstHole; h < R.LastHole; h++)
			if (!R.HolesStarted.Contains(h))
			{
				R.NextHole();
				UE_LOG(LogOTGKeep, Display, TEXT("Round carried on with: hole %d next"), R.Hole().Number);
				return true;
			}

	// nobody's hit on this hole yet: started as any hole is
	bool bFresh = Phase == EPhase::Ready && KeepInt(S, TEXT("strokes")) == 0;
	for (const TSharedPtr<FJsonObject>& X : Sides) bFresh &= KeepInt(X, TEXT("strokes")) == 0 && !KeepBool(X, TEXT("holed")) && !KeepReadObjects(X, TEXT("attempts")).Num();
	if (bFresh)
	{
		R.StartHole(Hole);
		UE_LOG(LogOTGKeep, Display, TEXT("Round carried on with: hole %d, from the tee"), R.Hole().Number);
		return true;
	}

	// the hole changed in the course editor since: this one again from the tee, its shots so far forgotten
	if (Phase != EPhase::Holed && HoleChanged(S))
	{
		for (FOTGSide& X : G.Sides)
		{
			if (X.Scores.IsValidIndex(Hole)) X.Scores[Hole] = -1;
			if (X.Mulligans.IsValidIndex(Hole)) X.Mulligans[Hole] = 0;
		}
		FOTGHistoryRound& Rec = R.History.Rec;
		const int32 At = Rec.Holes.IndexOfByPredicate([&](const FOTGHistoryHole& X) { return X.Number == R.Hole().Number; });
		if (At != INDEX_NONE)
		{
			Rec.Shots.RemoveAll([At](const FOTGHistoryShot& X) { return X.Hole == At; });
			for (FOTGHistoryScore& X : Rec.Holes[At].Scores) X = FOTGHistoryScore();
			const otg::V3 P = R.Pin();
			Rec.Holes[At].Pin = FVector3f(P.x, P.y, P.z);
		}
		R.StartHole(Hole);
		R.HoleBannerSub = TEXT("This hole has changed since you left it: from the tee again");
		if (!R.bHeld) R.HudView.Banner(R.HoleBannerTitle, R.HoleBannerSub, 4.f);
		UE_LOG(LogOTGKeep, Display, TEXT("Round carried on with: hole %d has changed since, from the tee again"), R.Hole().Number);
		return true;
	}

	// part way down it: everyone's ball where it lay
	bMidHole = true;
	R.bQuietStart = true;
	R.StartHole(Hole);
	R.bQuietStart = false;
	for (int32 i = 0; i < Sides.Num(); i++)
	{
		const TSharedPtr<FJsonObject>& X = Sides[i];
		FOTGSide& Sd = G.Sides[i];
		Sd.Ball = KeepV3(X, TEXT("ball"));
		Sd.PrevBall = KeepV3(X, TEXT("prev"));
		Sd.Lie = KeepLie(X);
		Sd.Strokes = KeepInt(X, TEXT("strokes"));
		Sd.Shots = KeepInt(X, TEXT("shots"));
		Sd.bHoled = KeepBool(X, TEXT("holed"));
		Sd.bPicked = KeepBool(X, TEXT("picked"));
		Sd.Attempts.Reset();
		for (const TSharedPtr<FJsonObject>& T : KeepReadObjects(X, TEXT("attempts")))
		{
			FOTGAttempt A;
			A.Ball = KeepV3(T, TEXT("ball"));
			A.Lie = KeepLie(T);
			A.Strokes = KeepInt(T, TEXT("strokes"));
			A.bHoled = KeepBool(T, TEXT("holed"));
			A.By = KeepInt(T, TEXT("by"));
			Sd.Attempts.Add(A);
		}
	}
	R.Turns.LoadSide(FMath::Clamp(KeepInt(S, TEXT("side")), 0, G.Sides.Num() - 1));
	R.Turns.NextSide = FMath::Clamp(KeepInt(S, TEXT("next")), 0, G.Sides.Num() - 1);
	// (the ball just played isn't in its side's record until the turn is over)
	R.Ball = KeepV3(S, TEXT("ball"));
	R.PrevBall = KeepV3(S, TEXT("prev"));
	R.Lie = KeepLie(S);
	R.Strokes = KeepInt(S, TEXT("strokes"));
	R.PlaceBall(R.Ball);
	R.Turns.ShowOtherBalls();
	R.ResetAim(R.Strokes > 0);
	R.Phase = Phase;
	if (Phase == EPhase::Ready)
	{
		if (KeepBool(S, TEXT("clubPicked"))) { R.SetClub(KeepString(S, TEXT("club"))); R.bClubPicked = true; }
		R.Heading = KeepDouble(S, TEXT("heading"), R.Heading);
		R.AimDist = KeepDouble(S, TEXT("aimDist"), R.AimDist);
		// (auto-aim: for the club as it is now, unless they'd moved the aim)
		R.bAimPicked = KeepBool(S, TEXT("aimPicked"));
		if (R.bAimPicked) R.Caddie.AimOff(); else R.CaddieAim();
		R.ShowAim();
	}
	else
	{
		// (a ball just stopped, or holed: the round goes on from there by itself)
		R.PhaseTimer = 1.0;
		R.bScorecardAuto = false;
		R.bAutoPuttDue = KeepBool(S, TEXT("autoPutt"));
		const TArray<TSharedPtr<FJsonObject>> Options = KeepReadObjects(S, TEXT("penalty"));
		if (Phase == EPhase::Resting && Options.Num() > 1)
		{
			R.Penalty = AOTGRound::FPenaltyChoice();
			for (const TSharedPtr<FJsonObject>& X : Options) R.Penalty.Options.Add({ KeepString(X, TEXT("label")), KeepV3(X, TEXT("ball")), KeepInt(X, TEXT("strokes")) });
			R.Penalty.bOn = true;
			R.Penalty.Picked = FMath::Clamp(KeepInt(S, TEXT("penaltyPicked")), 0, Options.Num() - 1);
			R.PhaseTimer = 1e9;
			R.ShowPenaltyChoice(KeepString(S, TEXT("penaltyTitle")));
		}
	}
	R.Camera.AddressView(true);
	R.HudView.UpdateHudInfo();
	R.TellLaunchMonitor(Phase == EPhase::Ready);
	R.HoleBannerTitle = FString::Printf(TEXT("Hole %d  ·  carrying on"), R.Hole().Number);
	R.HoleBannerSub = FString::Printf(TEXT("%s%s to the pin  ·  %s"), G.Single() ? TEXT("") : *(G.SideLabel(R.Turns.SideIdx) + TEXT("  ·  ")),
		R.OnGreen() ? *R.Putt(R.DistToPin()) : *R.Len(R.DistToPin()), *SurfaceDisplay(R.Lie));
	if (!R.bHeld) R.HudView.Banner(R.HoleBannerTitle, R.HoleBannerSub, 4.f);
	UE_LOG(LogOTGKeep, Display, TEXT("Round carried on with: hole %d, %d strokes, %.1f m to the pin, phase %d"), R.Hole().Number, R.Strokes, R.DistToPin(), int32(Phase));
	return true;
}
