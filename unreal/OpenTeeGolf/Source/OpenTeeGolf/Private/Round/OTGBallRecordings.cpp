// See OTGBallRecordings.h.

#include "Round/OTGBallRecordings.h"

#include "Audio.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGBallRecordings, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarRecorded(TEXT("OTG.Sound.Recorded"), 1, TEXT("The ball's sounds: 1 the recordings, 0 the ones made in code (to compare)"));

	struct FTakes { TArray<otg::sound::Clip> Clips; int32 Last = -1; };

	bool ReadWav(const FString& Path, otg::sound::Clip& Out)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) return false;
		FWaveModInfo Info;
		if (!Info.ReadWaveInfo(Bytes.GetData(), Bytes.Num()) || *Info.pChannels != 1 || *Info.pBitsPerSample != 16 || *Info.pSamplesPerSec != uint32(otg::sound::Rate))
		{
			UE_LOG(LogOTGBallRecordings, Warning, TEXT("%s: not a mono 16-bit 48 kHz WAV"), *Path);
			return false;
		}
		const int32 N = Info.SampleDataSize / 2;
		Out.resize(N);
		for (int32 i = 0; i < N; i++)
		{
			int16 S;
			FMemory::Memcpy(&S, Info.SampleDataStart + i * 2, 2);
			Out[i] = S / 32768.f;
		}
		return N > 0;
	}

	// (read once: LoadRecordings, as a round opens)
	FTakes& TakesOf(const TCHAR* Kind)
	{
		static TMap<FString, FTakes> All;
		if (FTakes* Had = All.Find(Kind)) return *Had;
		FTakes& T = All.Add(Kind);
		for (int32 i = 1; ; i++)
		{
			otg::sound::Clip C;
			if (!ReadWav(FPaths::ProjectDir() / TEXT("BallSounds") / FString::Printf(TEXT("%s_%d.wav"), Kind, i), C)) break;
			T.Clips.Add(MoveTemp(C));
		}
		UE_LOG(LogOTGBallRecordings, Display, TEXT("%s: %d recordings"), Kind, T.Clips.Num());
		return T;
	}
}

namespace otg::sound
{
	void LoadRecordings()
	{
		static bool bDone = false;
		if (bDone) return;
		bDone = true;
		for (const TCHAR* Kind : { TEXT("driver"), TEXT("iron"), TEXT("wedge"), TEXT("bunker"), TEXT("putter"), TEXT("grass"), TEXT("rough"), TEXT("sand"), TEXT("hard"), TEXT("cup") }) TakesOf(Kind);
	}

	Clip Recorded(const TCHAR* Kind, double Loud, double Hard)
	{
		if (!CVarRecorded.GetValueOnGameThread()) return {};
		FTakes& T = TakesOf(Kind);
		const int32 N = T.Clips.Num();
		if (!N) return {};
		T.Last = T.Last < 0 || N == 1 ? FMath::RandHelper(N) : (T.Last + 1 + FMath::RandHelper(N - 1)) % N;
		const Clip& From = T.Clips[T.Last];
		// (a touch higher or lower, louder or quieter, each time)
		const double Step = FMath::FRandRange(0.975, 1.025), Gain = Loud * FMath::FRandRange(0.9, 1.05);
		const double K = 1 - FMath::Exp(-UE_DOUBLE_TWO_PI * FMath::Lerp(2500.0, 22000.0, FMath::Clamp(Hard, 0.0, 1.0)) / Rate);
		Clip Out(size_t((From.size() - 1) / Step));
		double Low = 0;
		for (size_t i = 0; i < Out.size(); i++)
		{
			const double At = i * Step;
			const size_t A = FMath::Min(size_t(At), From.size() - 2);
			Low += (FMath::Lerp(double(From[A]), double(From[A + 1]), At - A) - Low) * K;
			Out[i] = float(Low * Gain);
		}
		return Out;
	}

	Clip StrikeClip(EClub Club, double BallMps, bool bSand, uint32 Seed)
	{
		const bool bPutt = Club == EClub::Putter;
		// (a driver leaves at 75 m/s, a wedge at 40, a chip at 10; a long putt at 8)
		const double Hard = FMath::Clamp(BallMps / (bPutt ? 8.0 : 70.0), 0.0, 1.0);
		const TCHAR* Kind = bPutt ? TEXT("putter") : bSand ? TEXT("bunker") : Club == EClub::Driver ? TEXT("driver") : Club == EClub::Wedge ? TEXT("wedge") : TEXT("iron");
		// (an iron's click is over sooner than a driver's ring, so it's played louder to sound as loud)
		const double Loud = bPutt ? 0.25 + 0.35 * FMath::Sqrt(Hard) : FMath::Min(1.0, (0.25 + 0.7 * Hard) * (bSand || Club == EClub::Driver ? 1.0 : 1.35));
		Clip C = Recorded(Kind, Loud, bPutt ? 0.4 + 0.6 * Hard : 0.15 + 1.2 * Hard);
		return C.empty() ? Strike(Club, BallMps, bSand, Seed) : C;
	}

	Clip LandingClip(EGround Ground, double DownMps, uint32 Seed)
	{
		const double Hard = FMath::Clamp(DownMps / 28.0, 0.0, 1.0);   // (a drive comes down at 25-30 m/s; a hop at 3)
		const TCHAR* Kind = Ground == EGround::Sand ? TEXT("sand") : Ground == EGround::Hard ? TEXT("hard") : Ground == EGround::Long ? TEXT("rough") : TEXT("grass");
		Clip C = Recorded(Kind, (0.06 + 0.8 * FMath::Pow(Hard, 0.7)) * (Ground == EGround::Hard ? 1.25 : 1.0), 0.1 + 0.9 * Hard);
		return C.empty() ? Landing(Ground, DownMps, Seed) : C;
	}

	Clip CupClip(uint32 Seed)
	{
		Clip C = Recorded(TEXT("cup"), 0.7, 1);
		return C.empty() ? Cup(Seed) : C;
	}
}
