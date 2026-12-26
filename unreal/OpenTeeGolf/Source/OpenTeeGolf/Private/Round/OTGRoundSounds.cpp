// See OTGRoundSounds.h.

#include "Round/OTGRoundSounds.h"

#include "App/OTGPrefs.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Round/OTGBallRecordings.h"
#include "Round/OTGRound.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGSounds, Log, All);

namespace
{
	using otg::sound::EClub;
	using otg::sound::EGround;
	using otg::sound::EObject;

	EGround GroundOf(otg::Surface S)
	{
		switch (S)
		{
		case otg::Surface::Sand: return EGround::Sand;
		case otg::Surface::Path: return EGround::Hard;
		case otg::Surface::FirstCut: case otg::Surface::Rough: case otg::Surface::DeepRough: case otg::Surface::Native: case otg::Surface::Oob: return EGround::Long;
		default: return EGround::Short;
		}
	}

	EObject ObjectOf(const std::string& Hit)
	{
		if (Hit == "pole") return EObject::Pole;
		if (Hit == "trunk" || Hit == "branch" || Hit == "blade") return EObject::Wood;
		if (Hit == "building" || Hit == "rock") return EObject::Solid;
		return EObject::Leaves;
	}

	const TCHAR* BirdFolder = TEXT("/Game/UltraDynamicSky/Sound/Environment/Forest_Example/Waves/Birds/");
	constexpr int32 BirdKinds = 27;
}

bool FOTGRoundSounds::Quiet() const
{
	static const bool bNone = FParse::Param(FCommandLine::Get(), TEXT("nosound"));
	return bNone || !Round || !Round->GetWorld();
}

// What's heard along a path, from the path alone (a saved shot's has nothing else): where it comes down
// and turns up again, where it's knocked aside in the air, where it drops into the cup
void FOTGRoundSounds::Plan(const otg::ShotResult& Res)
{
	Cues.Reset();
	const std::vector<otg::PathPoint>& P = Res.points;
	const int32 N = int32(P.size());
	if (N < 2) return;
	const otg::V3 Pin = Round->Pin();
	auto Way = [&](int32 i) {   // (m/s from point i to the next)
		const double Dt = FMath::Max(1e-3, P[i + 1].t - P[i].t);
		return FVector((P[i + 1].x - P[i].x) / Dt, (P[i + 1].z - P[i].z) / Dt, (P[i + 1].y - P[i].y) / Dt);
	};
	auto Add = [&](EWhat What, int32 i, double Mps) -> FCue& {
		FCue& C = Cues.AddDefaulted_GetRef();
		C.What = What; C.T = P[i].t; C.Mps = Mps;
		C.At = Round->World(otg::V3{ P[i].x, P[i].y, P[i].z });
		return C;
	};
	Add(EWhat::Strike, 0, Way(0).Size());
	// (into the cup: the path's end, dropping below the green inside the hole)
	int32 End = N - 1;
	if (Res.result == "holed")
	{
		while (End > 1 && FMath::Square(P[End - 1].x - Pin.x) + FMath::Square(P[End - 1].z - Pin.z) < 0.0036 && P[End - 1].y < Pin.y - 0.02) End--;
		Add(EWhat::Cup, End, 0);
	}
	int32 HitAt = 0;
	double LastLand = -1, LastKnock = -1;
	for (int32 i = 1; i < End - 1; i++)
	{
		const FVector In = Way(i - 1), Out = Way(i);
		const double Ground = Round->Course.HeightAt(P[i].x, P[i].z);
		const double Up = P[i].y - (FMath::IsFinite(Ground) ? Ground : P[i].y);
		const otg::Surface S = Round->Course.SurfaceAt(P[i].x, P[i].z);
		const bool bByPin = FMath::Square(P[i].x - Pin.x) + FMath::Square(P[i].z - Pin.z) < 0.04;
		if (bByPin && Up < 2.3 && (Out - In).Size2D() > 0.8 && P[i].t - LastKnock > 0.2)
		{
			for (const std::string& H : Res.treeHits)
				if (H == "pole") { Add(EWhat::Knock, i, (Out - In).Size2D()).Object = EObject::Pole; LastKnock = P[i].t; break; }
		}
		// down, and turned up again (or stopped falling): a bounce. A path has a point every 1/60 s, so a
		// ball crossing 30 m/s is within half a metre of the ground at one of them
		const double Down = -FMath::Min(In.Z, i > 1 ? Way(i - 2).Z : In.Z);
		if (Up < 0.6 && Down > 0.9 && Out.Z - In.Z > 0.35 * Down)
		{
			if (S != otg::Surface::Water && P[i].t - LastLand > 0.05) Add(EWhat::Land, i, Down).Ground = GroundOf(S);
			LastLand = P[i].t;
			continue;
		}
		// knocked off its way in the air: a tree, a building (gravity and the air change it by under 1 m/s between points)
		const double Kick = (Out - In).Size();
		if (Up > 0.6 && Kick > 2.0 && P[i].t - LastKnock > 0.12)
		{
			FCue& C = Add(EWhat::Knock, i, Kick);
			C.Object = HitAt < int32(Res.treeHits.size()) ? ObjectOf(Res.treeHits[HitAt]) : EObject::Leaves;
			HitAt++;
			LastKnock = P[i].t;
		}
	}
	Cues.StableSort([](const FCue& A, const FCue& B) { return A.T < B.T; });
}

void FOTGRoundSounds::Follow(const otg::ShotResult& Res, double T)
{
	if (Quiet() || Res.points.empty()) { LastT = T; return; }
	// (another path - a new shot, a replay, a fast shot corrected in the air: by its length and its end)
	const uint32 Now = HashCombine(GetTypeHash(int32(Res.points.size())), HashCombine(GetTypeHash(Res.points.back().x), HashCombine(GetTypeHash(Res.points.back().z), GetTypeHash(Res.points.back().t))));
	const bool bBack = T < LastT;
	if (Now != Planned || bBack) { Planned = Now; Plan(Res); }
	// (setting off: from before the strike. The frame it starts on can be a long one)
	if (bBack) LastT = T < 0.5 ? -1.0 : T;
	const double From = LastT;
	LastT = T;
	// (skipped to its end: only the cup's worth hearing)
	const bool bSkipped = T - From > 2.0;
	for (const FCue& C : Cues)
		if (C.T <= T && C.T > From && (!bSkipped || C.What == EWhat::Cup)) PlayCue(C);
}

void FOTGRoundSounds::PlayCue(const FCue& C)
{
	const uint32 Seed = FMath::Rand();
	switch (C.What)
	{
	case EWhat::Strike:
	{
		if (!otg::prefs::ClubSound()) return;
		const bool bReplay = Round->Replay.bOn;
		const FString Club = bReplay ? Round->Replay.Playing.Club : Round->Club;
		const FString Code = Club.ToUpper();
		const otg::Surface Lie = bReplay ? Round->Course.SurfaceAt(Round->Ball.x, Round->Ball.z) : Round->Lie;
		const bool bPutt = Round->bMini || Code == TEXT("PT") || Code.StartsWith(TEXT("PUTT")) || (bReplay && Round->Replay.Playing.bPutt);
		const double Vla = Round->LastShot.VLA;
		// (a wood or a driver by its code or name; a wedge by its code - PW, SW - or by leaving above 24 degrees)
		const bool bWood = Code.StartsWith(TEXT("D")) || Code.StartsWith(TEXT("MD")) || Code.StartsWith(TEXT("W")) || Code.StartsWith(TEXT("H")) || Code.Contains(TEXT("WOOD")) || Code.Contains(TEXT("HYBRID"));
		const EClub Kind = bPutt ? EClub::Putter : bWood && !Code.Contains(TEXT("WEDGE")) ? EClub::Driver : Vla > 24 || (Code.Len() == 2 && Code.EndsWith(TEXT("W"))) ? EClub::Wedge : EClub::Iron;
		UE_LOG(LogOTGSounds, Display, TEXT("Club: %s (kind %d) at %.1f m/s"), *Club, int32(Kind), C.Mps);
		// (at your feet, whichever way the camera stands)
		Play(otg::sound::StrikeClip(Kind, C.Mps, Lie == otg::Surface::Sand, Seed), C.At, FMath::Max(0.35f, Near(C.At)));
		return;
	}
	case EWhat::Land:
		UE_LOG(LogOTGSounds, Display, TEXT("Down at %.2f s on ground %d, %.1f m/s, heard at %.2f"), C.T, int32(C.Ground), C.Mps, Near(C.At));
		Play(otg::sound::LandingClip(C.Ground, C.Mps, Seed), C.At, Near(C.At));
		return;
	case EWhat::Knock:
		UE_LOG(LogOTGSounds, Display, TEXT("Knock at %.2f s off object %d, %.1f m/s, heard at %.2f"), C.T, int32(C.Object), C.Mps, Near(C.At));
		Play(otg::sound::Knock(C.Object, C.Mps, Seed), C.At, FMath::Max(0.2f, Near(C.At)));
		return;
	case EWhat::Cup:
		UE_LOG(LogOTGSounds, Display, TEXT("In the cup at %.2f s"), C.T);
		Play(otg::sound::CupClip(Seed), C.At, FMath::Max(0.5f, Near(C.At)));
		return;
	}
}

void FOTGRoundSounds::Splash(const FVector& At, double Mps)
{
	if (Quiet()) return;
	UE_LOG(LogOTGSounds, Display, TEXT("Splash: %.1f m/s, heard at %.2f"), Mps, Near(At));
	Play(otg::sound::Splash(Mps, FMath::Rand()), At, FMath::Max(0.35f, Near(At)));
}

// Full within 8 m of the camera, half at 25, a sixth at 100: gentler than out of doors, as a broadcast's
// microphones have it - by the real rule a ball landing 100 m off would never be heard
float FOTGRoundSounds::Near(const FVector& At) const
{
	const APlayerController* PC = Round->GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return 1;
	const double M = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At) / 100.0;
	return float(1.0 / (1.0 + FMath::Max(0.0, M - 8.0) / 18.0));
}

USoundAttenuation* FOTGRoundSounds::Around()
{
	if (!Surround)
	{
		Surround = NewObject<USoundAttenuation>(GetTransientPackage());
		Surround->Attenuation.bAttenuate = false;
		Surround->Attenuation.bSpatialize = true;
		Surround->Attenuation.bAttenuateWithLPF = false;
	}
	return Surround;
}

void FOTGRoundSounds::Play(const otg::sound::Clip& Clip, const FVector& At, float Volume)
{
	// (twice over: placed to its side a sound comes out a third as loud, and a strong wind covered a landing)
	Volume *= 2.f * otg::prefs::BallVolume();
	if (Volume < 0.005f || Clip.empty()) return;
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(int32(Clip.size()));
	for (int32 i = 0; i < Pcm.Num(); i++) Pcm[i] = int16(FMath::Clamp(Clip[i], -1.f, 1.f) * 32767.f);
	// (outside the round: the audio thread may still be reading it as the round's world goes)
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(GetTransientPackage());
	Wave->SetSampleRate(otg::sound::Rate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Effects;
	Wave->bLooping = false;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * int32(sizeof(int16)));
	UAudioComponent* Sound = UGameplayStatics::SpawnSoundAtLocation(Round, Wave, At, FRotator::ZeroRotator, Volume, 1.f, 0.f, Around(), nullptr, false);
	// (a made wave never says it's over: stopped a little after its last sample)
	if (Sound) Playing.Add({ Wave, Sound, FPlatformTime::Seconds() + double(Clip.size()) / otg::sound::Rate + 0.4 });
}

void FOTGRoundSounds::Tick(float Dt)
{
	otg::sound::LoadRecordings();
	const double Now = FPlatformTime::Seconds();
	for (int32 i = Playing.Num() - 1; i >= 0; i--)
	{
		FPlaying& P = Playing[i];
		if (Now < P.Until) continue;
		// (stopped, then its wave held a few seconds more while the audio thread lets go of it)
		if (P.Sound) { P.Sound->Stop(); P.Sound->DestroyComponent(); P.Sound = nullptr; P.Until = Now + 5; }
		else Playing.RemoveAtSwap(i);
	}
	if (!Quiet() && !Round->IsHeld()) Birds(Dt);   // (held: still behind the loading screen)
}

// Birds: one calls from somewhere round the camera, often two or three times from the same tree, then
// another. More of them early in the day, fewer in a wind or the cold, none in the rain or the dark
void FOTGRoundSounds::Birds(float Dt)
{
	const float Loud = otg::prefs::BirdVolume();
	const FOTGWeather& W = Round->Weather;
	double Elev = 45, Az = 0, Hour = Round->SunHour;
	if (Hour >= 0) Round->SunAt(Hour, Elev, Az);
	const double Busy = (Elev < -5 || W.RainMm > 0.1) ? 0.0
		: (Hour >= 0 && Hour < 10 ? 1.5 : 1.0) * FMath::GetMappedRangeValueClamped(FVector2D(8, 30), FVector2D(1, 0.25), W.WindMph)
			* FMath::GetMappedRangeValueClamped(FVector2D(-2, 10), FVector2D(0.2, 1), W.TempC);
	if (Loud < 0.005f || Busy <= 0) { if (BirdSound.IsValid()) BirdSound->FadeOut(1.f, 0.f); BirdSound.Reset(); NextBird = 2; return; }
	if ((NextBird -= Dt) > 0) return;
	if (BirdCalls <= 0)
	{
		Bird = 1 + FMath::RandRange(0, BirdKinds - 1);
		BirdCalls = FMath::RandRange(1, 3);
		BirdWay = FRotator(FMath::FRandRange(5.f, 25.f), FMath::FRandRange(0.f, 360.f), 0).Vector();
		BirdFar = FMath::FRandRange(0.35f, 1.f);
	}
	BirdCalls--;
	const FString Name = FString::Printf(TEXT("Bird_%02d"), Bird);
	const FString Package = BirdFolder + Name;
	// (the scenery comes down after the game: looked for again a minute later)
	USoundBase* Call = FPackageName::DoesPackageExist(Package) ? LoadObject<USoundBase>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	const APlayerController* PC = Round->GetWorld()->GetFirstPlayerController();
	if (!Call || !PC || !PC->PlayerCameraManager)
	{
		static bool bSaid = false;
		if (!Call && !bSaid) { bSaid = true; UE_LOG(LogOTGSounds, Display, TEXT("No bird calls yet (%s)"), *Package); }
		NextBird = 60;
		BirdCalls = 0;
		return;
	}
	BirdSound = UGameplayStatics::SpawnSoundAtLocation(Round, Call, PC->PlayerCameraManager->GetCameraLocation() + BirdWay * 3000.f, FRotator::ZeroRotator,
		1.4f * Loud * BirdFar, FMath::FRandRange(0.96f, 1.04f), 0.f, Around());
	UE_LOG(LogOTGSounds, Verbose, TEXT("Bird %d, %.2f loud"), Bird, Loud * BirdFar);
	NextBird = Call->GetDuration() + (BirdCalls > 0 ? FMath::FRandRange(0.8, 2.5) : FMath::FRandRange(2.0, 7.0) / Busy);
}

// The round over: everything stopped, and the made waves kept (rooted) ten seconds, as the weather's is
// (FOTGRoundScene::ReleaseWeatherSound says why)
void FOTGRoundSounds::Stop()
{
	static TArray<TPair<USoundWaveProcedural*, double>> Retired;
	const double Now = FPlatformTime::Seconds();
	for (int32 i = Retired.Num() - 1; i >= 0; i--)
		if (Now - Retired[i].Value > 10.0) { Retired[i].Key->RemoveFromRoot(); Retired.RemoveAtSwap(i); }
	for (FPlaying& P : Playing)
	{
		if (P.Sound) P.Sound->Stop();
		if (P.Wave) { P.Wave->AddToRoot(); Retired.Add({ P.Wave.Get(), Now }); }
	}
	Playing.Reset();
	if (BirdSound.IsValid()) BirdSound->Stop();
	BirdSound.Reset();
}

void FOTGRoundSounds::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Surround);
	for (FPlaying& P : Playing) { Collector.AddReferencedObject(P.Wave); Collector.AddReferencedObject(P.Sound); }
}

// ------------------------------------------------------------------ testing

void FOTGRoundSounds::Test()
{
	using namespace otg::sound;
	const APlayerController* PC = Round->GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const TArray<Clip> All = { StrikeClip(EClub::Driver, 72, false, 1), StrikeClip(EClub::Iron, 54, false, 2), StrikeClip(EClub::Wedge, 35, false, 3), StrikeClip(EClub::Wedge, 20, true, 4), StrikeClip(EClub::Putter, 4, false, 5),
		LandingClip(EGround::Short, 24, 6), LandingClip(EGround::Long, 24, 7), LandingClip(EGround::Sand, 24, 8), LandingClip(EGround::Hard, 20, 9),
		Knock(EObject::Leaves, 20, 10), Knock(EObject::Wood, 20, 11), Knock(EObject::Pole, 10, 12), CupClip(13), otg::sound::Splash(20, 14), otg::sound::Splash(6, 15) };
	TWeakObjectPtr<AOTGRound> R = Round;
	for (int32 i = 0; i < All.Num(); i++)
	{
		FTimerHandle H;
		Round->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([R, this, C = All[i]]() {
			const APlayerController* P = R.IsValid() ? R->GetWorld()->GetFirstPlayerController() : nullptr;
			if (P && P->PlayerCameraManager) Play(C, P->PlayerCameraManager->GetCameraLocation() + P->PlayerCameraManager->GetCameraRotation().Vector() * 300, 1.f);
		}), 0.05f + 1.5f * i, false);
	}
}

void AOTGRound::TestSounds() { Sounds.Test(); }

namespace
{
	FAutoConsoleCommandWithWorldAndArgs SoundTestCmd(TEXT("OTG.Sound.Test"), TEXT("(testing) Every ball sound in turn, 1.5 s apart"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { for (TActorIterator<AOTGRound> It(W); It; ++It) It->TestSounds(); }));
	// What the game plays, kept as a WAV file: Saved/Sounds/<name>.wav
	FAutoConsoleCommandWithWorldAndArgs SoundRecordCmd(TEXT("OTG.Sound.Record"), TEXT("(testing) OTG.Sound.Record <seconds> <name>: what the game plays, to Saved/Sounds/<name>.wav"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
			if (A.Num() < 2 || !W) return;
			UAudioMixerBlueprintLibrary::StartRecordingOutput(W, FCString::Atof(*A[0]));
			FTimerHandle H;
			W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Name = A[1], Weak = TWeakObjectPtr<UWorld>(W)]() {
				if (!Weak.IsValid()) return;
				UAudioMixerBlueprintLibrary::StopRecordingOutput(Weak.Get(), EAudioRecordingExportType::WavFile, Name, FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Sounds")) + TEXT("/"));
				UE_LOG(LogOTGSounds, Display, TEXT("Recorded: %s"), *Name);
			}), FCString::Atof(*A[0]), false);
		}));
}
