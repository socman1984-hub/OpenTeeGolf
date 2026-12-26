// See OTGHistory.h: the round files, the numbers worked out from them, and made-up rounds for testing.

#include "Round/OTGHistory.h"
#include "Round/OTGClubs.h"
#include "Round/OTGShotRecord.h"
#include "Physics/OTGBallPhysics.h"

#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Math/RandomStream.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
	constexpr uint32 HistRoundMagic = 0x484754F4;   // (a round file's first bytes, once opened)
	constexpr uint8 HistRoundVersion = 3;   // 3: shot conditions   // (2: which launch monitor numbers were sent, the loft, the monitor's carry)
	constexpr uint32 HistZMagic = 0x5A47544F;      // "OTGZ": squeezed (as the shot files)

	using HistSurf = otg::Surface;
	constexpr uint8 HistSGreen = uint8(HistSurf::Green), HistSTee = uint8(HistSurf::Tee), HistSSand = uint8(HistSurf::Sand), HistSFairway = uint8(HistSurf::Fairway);

	// the standard bag, for made-up rounds
	using FHistBagClub = otg::clubs::FClub;
	const TArray<FHistBagClub>& HistStandard()
	{
		static const TArray<FHistBagClub> B = []() { TArray<FHistBagClub> L; for (const FString& C : otg::clubs::Standard()) L.Add(*otg::clubs::Find(C)); return L; }();
		return B;
	}
	const TArray<FHistBagClub>& HistBag = HistStandard();

	// ---- strokes gained: a tour player's average strokes to hole out (Mark Broadie's tables, rounded)
	struct FHistPt { double At, Strokes; };
	const FHistPt HistPuttFt[] = { {0,1.0},{2,1.01},{3,1.04},{4,1.13},{5,1.23},{6,1.34},{7,1.42},{8,1.5},{9,1.56},{10,1.61},{15,1.78},{20,1.87},{30,1.98},{40,2.06},{50,2.14},{60,2.21},{90,2.4},{150,2.7} };
	const FHistPt HistTeeYd[] = { {100,2.92},{120,2.99},{140,2.97},{160,2.99},{180,3.05},{200,3.12},{220,3.17},{240,3.25},{260,3.45},{280,3.65},{300,3.71},{320,3.79},{340,3.86},{360,3.92},{380,3.96},{400,3.99},{420,4.02},{440,4.08},{460,4.17},{480,4.28},{500,4.41},{520,4.54},{540,4.65},{560,4.74},{580,4.79},{600,4.82},{700,5.2} };
	const FHistPt HistFairwayYd[] = { {0,1.9},{5,2.1},{10,2.18},{20,2.4},{40,2.6},{60,2.7},{80,2.75},{100,2.8},{120,2.85},{140,2.91},{160,2.98},{180,3.08},{200,3.19},{220,3.32},{240,3.45},{260,3.58},{280,3.69},{300,3.78},{400,4.1},{600,4.8} };
	const FHistPt HistRoughYd[] = { {0,2.05},{5,2.25},{10,2.35},{20,2.59},{40,2.78},{60,2.91},{80,2.96},{100,3.02},{120,3.08},{140,3.15},{160,3.23},{180,3.31},{200,3.42},{220,3.53},{240,3.64},{260,3.74},{280,3.83},{300,3.9},{400,4.2},{600,4.9} };
	const FHistPt HistSandYd[] = { {0,2.2},{5,2.35},{10,2.43},{20,2.53},{40,2.82},{60,3.15},{80,3.24},{100,3.23},{120,3.21},{140,3.22},{160,3.28},{180,3.4},{200,3.55},{220,3.7},{240,3.84},{260,3.93},{280,4.0},{300,4.04},{400,4.4},{600,5.0} };
	template <int32 N> double HistLookup(const FHistPt(&T)[N], double X)
	{
		if (X <= T[0].At) return T[0].Strokes;
		for (int32 i = 1; i < N; i++)
			if (X <= T[i].At) return FMath::Lerp(T[i - 1].Strokes, T[i].Strokes, (X - T[i - 1].At) / (T[i].At - T[i - 1].At));
		return T[N - 1].Strokes;
	}

	// ---- the files' parts, both ways (the reader and the writer run the same lines)
	void HistPlayerIO(FArchive& Ar, FOTGHistoryPlayer& P)
	{
		Ar << P.Id << P.Name << P.Tee << P.Team << P.Colour << P.Handicap << P.Side << P.bLeftHanded;
	}
	void HistScoreIO(FArchive& Ar, FOTGHistoryScore& S)
	{
		uint8 Flags = (S.bPicked ? 1 : 0) | (S.bShared ? 2 : 0) | (FMath::Min<uint8>(S.Mulligans, 15) << 2);   // (the mulligans: 0 in older files)
		Ar << S.Strokes << S.Putts << S.Penalties << S.Fairway << S.Gir << Flags;
		S.bPicked = (Flags & 1) != 0;
		S.bShared = (Flags & 2) != 0;
		S.Mulligans = (Flags >> 2) & 15;
	}
	void HistHoleIO(FArchive& Ar, FOTGHistoryHole& H)
	{
		Ar << H.Number << H.Par << H.Index << H.LengthM << H.Tee << H.Pin;
		int32 N = H.Scores.Num();
		Ar << N;
		if (Ar.IsLoading()) H.Scores.SetNum(FMath::Clamp(N, 0, 64));
		for (FOTGHistoryScore& S : H.Scores) HistScoreIO(Ar, S);
	}
	void HistShotIO(FArchive& Ar, FOTGHistoryShot& S, uint8 Ver)
	{
		uint8 End = uint8(S.End);
		Ar << S.Player << S.Side << S.Hole << S.Stroke << S.Penalty << S.Lie << S.Landed << S.Ended << End << S.Club;
		S.End = EOTGShotEnd(FMath::Min<uint8>(End, 3));
		Ar << S.BallMph << S.Vla << S.Hla << S.BackSpin << S.SideSpin << S.TotalSpin << S.SpinAxis;
		Ar << S.bClubData;
		if (S.bClubData) Ar << S.ClubMph << S.Aoa << S.Face << S.Path << S.Smash;
		if (Ver >= 2) Ar << S.Has << S.Source << S.Loft << S.LmCarryYd;
		else if (Ar.IsLoading()) S.Has = OTGShotData::Ball | (S.bClubData ? uint16(OTGShotData::Club & ~OTGShotData::Loft) : 0);
		Ar << S.Carry << S.Total << S.Offline << S.Apex << S.FromPin << S.ToPin << S.Heading << S.Start << S.Rest << S.Secs << S.CarryT;
		if (Ver >= 3)
		{
			Ar << S.bConditions;
			if (S.bConditions) Ar << S.WindMps << S.WindFrom << S.TempC << S.Humidity << S.Pressure << S.Rain << S.Wet << S.Cloud << S.Fog << S.Stimp;
		}
		// the flight: the first point as it is, then centimetres and milliseconds from the one before
		// (from the one before as written, so the roundings never add up)
		uint16 N = uint16(FMath::Min(S.Points.Num(), 4000));
		Ar << N;
		if (!N) { S.Points.Reset(); S.Times.Reset(); return; }
		if (Ar.IsLoading())
		{
			FVector3f P0;
			Ar << P0;
			S.Points.Reset(N); S.Times.Reset(N);
			S.Points.Add(P0); S.Times.Add(0);
			FIntVector At(0, 0, 0);
			int32 Ms = 0;
			for (int32 i = 1; i < N && !Ar.IsError(); i++)
			{
				int16 DX = 0, DY = 0, DZ = 0;
				uint16 DT = 0;
				Ar << DX << DY << DZ << DT;
				At += FIntVector(DX, DY, DZ);
				Ms += DT;
				S.Points.Add(P0 + FVector3f(At) / 100.f);
				S.Times.Add(Ms / 1000.f);
			}
		}
		else
		{
			FVector3f P0 = S.Points[0];
			Ar << P0;
			FIntVector Was(0, 0, 0);
			int32 WasMs = 0;
			for (int32 i = 1; i < N; i++)
			{
				const FVector3f D = (S.Points[i] - P0) * 100.f;
				const FIntVector Now(FMath::RoundToInt(D.X), FMath::RoundToInt(D.Y), FMath::RoundToInt(D.Z));
				const int32 NowMs = FMath::RoundToInt(S.Times.IsValidIndex(i) ? S.Times[i] * 1000.f : WasMs);
				int16 DX = int16(FMath::Clamp(Now.X - Was.X, -32767, 32767)), DY = int16(FMath::Clamp(Now.Y - Was.Y, -32767, 32767)), DZ = int16(FMath::Clamp(Now.Z - Was.Z, -32767, 32767));
				uint16 DT = uint16(FMath::Clamp(NowMs - WasMs, 0, 65535));
				Ar << DX << DY << DZ << DT;
				Was += FIntVector(DX, DY, DZ);
				WasMs += DT;
			}
		}
	}
	void HistRoundIO(FArchive& Ar, FOTGHistoryRound& R, uint8 Ver)
	{
		Ar << R.CourseId << R.CourseName << R.Tee << R.Pin << R.Format << R.FormatName;
		uint8 Flags = (R.bHandicaps ? 1 : 0) | (R.bOnline ? 2 : 0) | (R.bFinished ? 4 : 0) | (R.bAutoPutt ? 8 : 0) | (R.bBoost ? 16 : 0) | (R.bGimmes ? 32 : 0);
		Ar << Flags;
		R.bHandicaps = Flags & 1; R.bOnline = (Flags & 2) != 0; R.bFinished = (Flags & 4) != 0; R.bAutoPutt = (Flags & 8) != 0; R.bBoost = (Flags & 16) != 0; R.bGimmes = (Flags & 32) != 0;
		int64 T0 = R.Start.GetTicks(), T1 = R.End.GetTicks();
		Ar << T0 << T1;
		R.Start = FDateTime(T0); R.End = FDateTime(T1);
		Ar << R.HolesPlanned << R.WeatherKey << R.WeatherLabel << R.WindMph << R.TempC;
		int32 NP = R.Players.Num(), NH = R.Holes.Num(), NS = R.Shots.Num();
		Ar << NP << NH << NS;
		if (Ar.IsLoading())
		{
			if (NP < 0 || NP > 64 || NH < 0 || NH > 255 || NS < 0 || NS > 20000) { Ar.SetError(); return; }
			R.Players.SetNum(NP); R.Holes.SetNum(NH); R.Shots.SetNum(NS);
		}
		for (FOTGHistoryPlayer& P : R.Players) HistPlayerIO(Ar, P);
		for (FOTGHistoryHole& H : R.Holes) HistHoleIO(Ar, H);
		for (FOTGHistoryShot& S : R.Shots) { if (Ar.IsError()) return; HistShotIO(Ar, S, Ver); }
	}

	FString HistFileStamp(const FDateTime& D) { return D.ToString(TEXT("%Y%m%d-%H%M%S")); }

	// a shot's category for strokes gained: 0 off the tee, 1 approach, 2 around the green, 3 putting
	int32 HistSgCategory(const FOTGHistoryShot& S, int32 Par)
	{
		if (S.Lie == HistSGreen) return 3;
		if (S.Lie == HistSTee && Par >= 4) return 0;
		return S.FromPin > 27.43f ? 1 : 2;   // (30 yards)
	}

	// Every strokes-gained step of a player's holes: each shot (its index) and, where the putts were
	// counted for them (auto-putt), the putts as one more (-1)
	void HistForEachSg(const FOTGHistoryRound& R, int32 Player, TFunctionRef<void(int32 Hole, int32 ShotIdx, int32 Category, double Sg)> Do)
	{
		for (int32 h = 0; h < R.Holes.Num(); h++)
		{
			const FOTGHistoryHole& H = R.Holes[h];
			if (!H.Scores.IsValidIndex(Player)) continue;
			const FOTGHistoryScore& Sc = H.Scores[Player];
			if (Sc.Strokes < 0 || Sc.bPicked || Sc.bShared) continue;
			TArray<int32> Mine;
			for (int32 i = 0; i < R.Shots.Num(); i++) if (R.Shots[i].Hole == h && R.Shots[i].Player == Player) Mine.Add(i);
			if (!Mine.Num()) continue;
			for (int32 k = 0; k < Mine.Num(); k++)
			{
				const FOTGHistoryShot& A = R.Shots[Mine[k]];
				const double E = otg::history::Expected(A.Lie, A.FromPin);
				double Sg;
				if (k + 1 < Mine.Num())
				{
					const FOTGHistoryShot& B = R.Shots[Mine[k + 1]];
					Sg = E - otg::history::Expected(B.Lie, B.FromPin) - FMath::Max(1, int32(B.Stroke) - int32(A.Stroke));
				}
				else if (A.End == EOTGShotEnd::Holed) Sg = E - 1;
				else
				{
					// (the last shot played, the rest counted: auto-putts from where it stopped)
					const double After = otg::history::Expected(A.Ended, A.ToPin);
					Sg = E - After - 1 - A.Penalty;
					const int32 Left = Sc.Strokes - A.Stroke - A.Penalty;
					if (Left > 0 && A.Ended == HistSGreen) Do(h, -1, 3, After - Left);
				}
				Do(h, Mine[k], HistSgCategory(A, H.Par), Sg);
			}
		}
	}
}

// ------------------------------------------------------------------ the round

bool FOTGHistoryShot::IsPutt() const { return Lie == HistSGreen; }

int32 FOTGHistoryRound::PlayerOf(const FString& Key) const
{
	for (int32 i = 0; i < Players.Num(); i++) if (Players[i].Key() == Key) return i;
	return INDEX_NONE;
}

int32 FOTGHistoryRound::HolesPlayed(int32 P) const
{
	int32 N = 0;
	for (const FOTGHistoryHole& H : Holes) if (H.Scores.IsValidIndex(P) && H.Scores[P].Strokes >= 0) N++;
	return N;
}

int32 FOTGHistoryRound::Strokes(int32 P) const
{
	int32 N = 0;
	for (const FOTGHistoryHole& H : Holes) if (H.Scores.IsValidIndex(P) && H.Scores[P].Strokes >= 0) N += H.Scores[P].Strokes;
	return N;
}

int32 FOTGHistoryRound::Par(int32 P) const
{
	int32 N = 0;
	for (const FOTGHistoryHole& H : Holes) if (H.Scores.IsValidIndex(P) && H.Scores[P].Strokes >= 0) N += H.Par;
	return N;
}

FString FOTGHistoryRound::WhenText(bool bTime) const
{
	static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
	const FString D = FString::Printf(TEXT("%d %s %d"), Start.GetDay(), Months[FMath::Clamp(Start.GetMonth() - 1, 0, 11)], Start.GetYear());
	return bTime ? D + FString::Printf(TEXT(", %02d:%02d"), Start.GetHour(), Start.GetMinute()) : D;
}

bool FOTGHistoryRound::ToShotRecord(int32 Idx, FOTGShotRecord& Out) const
{
	if (!Shots.IsValidIndex(Idx)) return false;
	const FOTGHistoryShot& S = Shots[Idx];
	const FOTGHistoryHole* H = Holes.IsValidIndex(S.Hole) ? &Holes[S.Hole] : nullptr;
	FOTGShotRecord R;
	R.CourseId = CourseId;
	R.CourseName = CourseName;
	R.Player = Players.IsValidIndex(S.Player) && Players.Num() > 1 ? Players[S.Player].Name : FString();
	R.Club = otg::history::ClubName(S.Club);
	static const TCHAR* Lies[] = { TEXT("None"), TEXT("Water"), TEXT("Green"), TEXT("Fringe"), TEXT("Fairway"), TEXT("Tee"), TEXT("First cut"), TEXT("Rough"), TEXT("Deep rough"), TEXT("Native"), TEXT("Path"), TEXT("Bunker"), TEXT("Out of bounds") };
	R.Lie = Lies[FMath::Min<int32>(S.Lie, UE_ARRAY_COUNT(Lies) - 1)];
	R.Result = S.End == EOTGShotEnd::Holed ? TEXT("holed") : S.End == EOTGShotEnd::Water ? TEXT("water") : S.End == EOTGShotEnd::Oob ? TEXT("oob") : TEXT("rest");
	R.Tee = Tee;
	R.Pin = Pin;
	R.Hole = H ? H->Number : 0;
	R.Par = H ? H->Par : 0;
	R.Stroke = S.Stroke;
	R.When = Start + FTimespan::FromSeconds(S.Secs);
	R.Shot.SpeedMph = S.BallMph; R.Shot.VLA = S.Vla; R.Shot.HLA = S.Hla; R.Shot.BackSpin = S.BackSpin; R.Shot.SideSpin = S.SideSpin;
	R.Shot.TotalSpin = S.TotalSpin; R.Shot.SpinAxis = S.SpinAxis;
	R.Shot.Club.bValid = S.bClubData;
	auto ClubNum = [&](float V, uint16 Bit) { return S.Sent(Bit) ? double(V) : double(NAN); };
	R.Shot.Club.SpeedMph = ClubNum(S.ClubMph, OTGShotData::ClubSpeed); R.Shot.Club.AngleOfAttack = ClubNum(S.Aoa, OTGShotData::Attack);
	R.Shot.Club.FaceToTarget = ClubNum(S.Face, OTGShotData::Face); R.Shot.Club.Path = ClubNum(S.Path, OTGShotData::Path);
	R.Shot.Club.Loft = ClubNum(S.Loft, OTGShotData::Loft); R.Shot.Club.SmashFactor = ClubNum(S.Smash, OTGShotData::Smash);
	R.Shot.LmCarryYd = S.Sent(OTGShotData::LmCarry) ? S.LmCarryYd : -1;
	R.Shot.Source = S.Source;
	R.Carry = S.Carry; R.Total = S.Total; R.Offline = S.Offline; R.Apex = S.Apex;
	R.bPutt = S.IsPutt();
	R.WeatherKey = WeatherKey; R.WeatherLabel = WeatherLabel; R.WindMph = WindMph; R.TempC = TempC;
	if (S.bConditions)
	{
		R.WindMph = R.GustMph = S.WindMps / .44704f; R.WindFromDeg = S.WindFrom;
		R.TempC = S.TempC; R.Humidity = S.Humidity; R.Cloud = S.Cloud; R.RainMm = S.Rain; R.Fog = S.Fog;
	}
	R.Heading = S.Heading;
	if (S.Points.Num() >= 2 && S.Points.Num() == S.Times.Num()) { R.Points = S.Points; R.Times = S.Times; }
	else { R.Points = { S.Start, S.Rest }; R.Times = { 0.f, 1.f }; }
	R.bHasCarry = S.CarryT >= 0 && !R.bPutt;
	R.CarryT = S.CarryT;
	if (R.bHasCarry)
	{
		R.CarryAt = R.Points.Last();
		for (int32 i = 1; i < R.Times.Num(); i++)
			if (R.Times[i] >= S.CarryT)
			{
				const float F = FMath::Clamp((S.CarryT - R.Times[i - 1]) / FMath::Max(1e-4f, R.Times[i] - R.Times[i - 1]), 0.f, 1.f);
				R.CarryAt = FMath::Lerp(R.Points[i - 1], R.Points[i], F);
				break;
			}
	}
	Out = MoveTemp(R);
	return true;
}

// ------------------------------------------------------------------ the files

TArray<uint8> otg::history::Encode(const FOTGHistoryRound& InR)
{
	FOTGHistoryRound R = InR;
	TArray<uint8> Raw;
	FMemoryWriter W(Raw);
	uint32 M = HistRoundMagic;
	uint8 V = HistRoundVersion;
	W << M << V;
	HistRoundIO(W, R, V);
	const int32 Bound = FCompression::CompressMemoryBound(NAME_Zlib, Raw.Num());
	TArray<uint8> Out;
	Out.SetNumUninitialized(8 + Bound);
	int32 Packed = Bound;
	const uint32 Z = HistZMagic;
	const int32 RawSize = Raw.Num();
	FMemory::Memcpy(Out.GetData(), &Z, 4);
	FMemory::Memcpy(Out.GetData() + 4, &RawSize, 4);
	if (!FCompression::CompressMemory(NAME_Zlib, Out.GetData() + 8, Packed, Raw.GetData(), Raw.Num(), COMPRESS_BiasSize)) return Raw;
	Out.SetNum(8 + Packed);
	return Out;
}

bool otg::history::Decode(const TArray<uint8>& Bytes, FOTGHistoryRound& Out)
{
	TArray<uint8> Raw;
	if (Bytes.Num() >= 8 && *reinterpret_cast<const uint32*>(Bytes.GetData()) == HistZMagic)
	{
		const int32 RawSize = *reinterpret_cast<const int32*>(Bytes.GetData() + 4);
		if (RawSize <= 0 || RawSize > 64 * 1024 * 1024) return false;
		Raw.SetNumUninitialized(RawSize);
		if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), RawSize, Bytes.GetData() + 8, Bytes.Num() - 8)) return false;
	}
	else Raw = Bytes;
	FMemoryReader Rd(Raw);
	uint32 M = 0;
	uint8 V = 0;
	Rd << M << V;
	if (M != HistRoundMagic || V == 0 || V > HistRoundVersion) return false;
	FOTGHistoryRound R;
	HistRoundIO(Rd, R, V);
	if (Rd.IsError()) return false;
	Out = MoveTemp(R);
	return true;
}

FString otg::history::Folder()
{
	const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("historytest")) || FParse::Param(FCommandLine::Get(), TEXT("secondscreentest")) || FString(FCommandLine::Get()).Contains(TEXT("historyautoplay="));
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / (bTest ? TEXT("HistoryTest") : TEXT("History")));
}

bool otg::history::SaveAs(const FOTGHistoryRound& R, const FString& Path)
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	return FFileHelper::SaveArrayToFile(Encode(R), *Path);
}

FString otg::history::NewPath(const FOTGHistoryRound& R)
{
	FString Course = R.CourseId;
	for (TCHAR& C : Course) if (!FChar::IsAlnum(C)) C = TEXT('_');
	FString Path = Folder() / FString::Printf(TEXT("%s_%s.otground"), *HistFileStamp(R.Start), *Course.Left(40));
	for (int32 n = 2; IFileManager::Get().FileExists(*Path); n++)
		Path = Folder() / FString::Printf(TEXT("%s_%s_%d.otground"), *HistFileStamp(R.Start), *Course.Left(40), n);
	return Path;
}

bool otg::history::Load(const FString& Path, FOTGHistoryRound& Out)
{
	TArray<uint8> Bytes;
	return FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent) && Decode(Bytes, Out);
}

namespace
{
	// (the rounds read already: read again only when the file's changed)
	struct FHistCached { FDateTime Stamp; int64 Bytes = 0; TSharedPtr<const FOTGHistoryRound> Rec; };
	TMap<FString, FHistCached>& HistCache() { static TMap<FString, FHistCached> C; return C; }
}

TArray<otg::history::FSaved> otg::history::List()
{
	TArray<FString> Files;
	const FString Dir = Folder();
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.otground")), true, false);
	TArray<FSaved> Out;
	TSet<FString> Seen;
	for (const FString& F : Files)
	{
		FSaved S;
		S.Path = Dir / F;
		Seen.Add(S.Path);
		S.Bytes = IFileManager::Get().FileSize(*S.Path);
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*S.Path);
		FHistCached* C = HistCache().Find(S.Path);
		if (!C || C->Stamp != Stamp || C->Bytes != S.Bytes)
		{
			TSharedPtr<FOTGHistoryRound> R = MakeShared<FOTGHistoryRound>();
			if (!Load(S.Path, *R)) { HistCache().Remove(S.Path); continue; }
			C = &HistCache().Add(S.Path, FHistCached{ Stamp, S.Bytes, R });
		}
		S.Rec = C->Rec;
		Out.Add(MoveTemp(S));
	}
	for (auto It = HistCache().CreateIterator(); It; ++It) if (!Seen.Contains(It.Key())) It.RemoveCurrent();
	Out.Sort([](const FSaved& A, const FSaved& B) { return A.Rec->Start > B.Rec->Start; });
	return Out;
}

bool otg::history::Delete(const FString& Path)
{
	HistCache().Remove(Path);
	return IFileManager::Get().Delete(*Path, false, true, true);
}

// ------------------------------------------------------------------ clubs and strokes gained

FString otg::history::ClubName(const FString& Code)
{
	const otg::clubs::FClub* C = otg::clubs::Find(Code);
	return C ? FString(C->Name) : Code;
}

int32 otg::history::ClubOrder(const FString& Code)
{
	const int32 I = otg::clubs::Index(Code);
	return I == INDEX_NONE ? otg::clubs::All().Num() : I;
}

double otg::history::ClubCarryYd(const FString& Code)
{
	const otg::clubs::FClub* C = otg::clubs::Find(Code);
	return C ? C->CarryYd : 0;
}

bool otg::history::ClubStrike(const FString& Code, double& Mph, double& Vla, double& Spin)
{
	const otg::clubs::FClub* C = otg::clubs::Find(Code);
	if (!C || C->Mph <= 0) return false;
	Mph = C->Mph; Vla = C->Vla; Spin = C->Spin;
	return true;
}

double otg::history::Expected(uint8 Lie, double Metres)
{
	const double Yd = Metres * 1.09361;
	switch (HistSurf(Lie))
	{
	case HistSurf::Green: return HistLookup(HistPuttFt, Metres * 3.28084);
	case HistSurf::Tee: return Yd >= 100 ? HistLookup(HistTeeYd, Yd) : HistLookup(HistFairwayYd, Yd);
	case HistSurf::Fairway: case HistSurf::Fringe: case HistSurf::FirstCut: return HistLookup(HistFairwayYd, Yd);
	case HistSurf::Sand: return HistLookup(HistSandYd, Yd);
	case HistSurf::DeepRough: return HistLookup(HistRoughYd, Yd) + 0.15;
	case HistSurf::Native: return HistLookup(HistRoughYd, Yd) + 0.35;
	case HistSurf::Water: case HistSurf::Oob: return HistLookup(HistRoughYd, Yd) + 1;
	default: return HistLookup(HistRoughYd, Yd);
	}
}

void otg::history::ShotsGained(const FOTGHistoryRound& R, int32 Player, TMap<int32, double>& Out)
{
	HistForEachSg(R, Player, [&](int32, int32 Idx, int32, double Sg) { if (Idx >= 0) Out.Add(Idx, Sg); });
}

// ------------------------------------------------------------------ highlights

TArray<int32> otg::history::Highlights(const FOTGHistoryRound& R, int32 Max, const FString& PlayerName)
{
	TMap<int32, double> Score;
	for (int32 P = 0; P < R.Players.Num(); P++)
	{
		if (!PlayerName.IsEmpty() && R.Players[P].Name != PlayerName) continue;
		// (strokes gained where the player's own shots have it; a team's ball has none: just the bonuses)
		TMap<int32, double> Sg;
		ShotsGained(R, P, Sg);
		int32 Longest = -1;
		for (int32 i = 0; i < R.Shots.Num(); i++)
		{
			const FOTGHistoryShot& S = R.Shots[i];
			if (S.Player != P || !S.Points.Num()) continue;   // (no flight kept: nothing to watch)
			double V = Sg.Contains(i) ? Sg[i] : 0.0;
			const bool bHoled = S.End == EOTGShotEnd::Holed;
			if (bHoled && !S.IsPutt()) V += 3;                                              // (holed from off the green)
			else if (bHoled && S.FromPin > 6) V += 1 + S.FromPin / 10;                       // (a long putt)
			else if (!S.IsPutt() && S.FromPin > 80 && S.End == EOTGShotEnd::Rest && S.ToPin < 2.5f) V += 1.5;   // (stiff from distance)
			if (S.End == EOTGShotEnd::Water || S.End == EOTGShotEnd::Oob) V -= 5;
			if (S.Lie == HistSTee && S.Stroke == 1 && S.End == EOTGShotEnd::Rest && S.Total > 150 && (Longest < 0 || S.Total > R.Shots[Longest].Total)) Longest = i;
			Score.Add(i, V);
		}
		if (Longest >= 0 && Score.Contains(Longest)) Score[Longest] += 1.5;                 // (their longest drive)
	}
	TArray<int32> Out;
	Score.GetKeys(Out);
	Out.Sort([&](int32 A, int32 B) { return Score[A] > Score[B]; });
	Out.SetNum(FMath::Min(Out.Num(), FMath::Max(1, Max)));
	Out.Sort();
	return Out;
}

// ------------------------------------------------------------------ a practice plan

otg::history::FPlan otg::history::Plan(const TArray<FSaved>& NewestFirst, const FString& PlayerKey)
{
	FPlan Out;
	FStats Sum;
	// (approach shots by how far out they were hit from: under 75 yards, to 125, to 175, to 225, beyond)
	const int32 Bands = 5;
	const int32 BandYd[Bands] = { 50, 100, 150, 200, 250 };
	double BandSg[Bands] = { 0, 0, 0, 0, 0 };
	int32 BandN[Bands] = { 0, 0, 0, 0, 0 };
	for (const FSaved& S : NewestFirst)
	{
		if (!S.Rec.IsValid() || Out.Rounds >= 10) continue;
		const int32 P = S.Rec->PlayerOf(PlayerKey);
		if (P == INDEX_NONE) continue;
		const FStats St = Stats(*S.Rec, P);
		if (!St.bSg || St.SgHoles < 3) continue;
		if (Out.Name.IsEmpty()) Out.Name = S.Rec->Players[P].Name;
		Out.Rounds++;
		Out.Holes += St.SgHoles;
		Out.Tee += St.SgTee; Out.Approach += St.SgApproach; Out.Short += St.SgShort; Out.Putt += St.SgPutt;
		Sum.FairwayChances += St.FairwayChances; Sum.Fairways += St.Fairways; Sum.MissLeft += St.MissLeft; Sum.MissRight += St.MissRight;
		Sum.ScrambleChances += St.ScrambleChances; Sum.Scrambles += St.Scrambles;
		Sum.PuttHoles += St.PuttHoles; Sum.Putts += St.Putts; Sum.ThreePutts += St.ThreePutts;
		Sum.GirChances += St.GirChances; Sum.Gir += St.Gir;
		HistForEachSg(*S.Rec, P, [&](int32, int32 Idx, int32 Category, double Sg) {
			if (Idx < 0 || Category != 1) return;
			const double Yd = S.Rec->Shots[Idx].FromPin * 1.09361;
			const int32 B = FMath::Clamp(FMath::RoundToInt((Yd - 50) / 50), 0, Bands - 1);
			BandSg[B] += Sg; BandN[B]++;
		});
	}
	if (Out.Holes < 9)
	{
		Out.Note = TEXT("Play nine holes or more, hitting every shot yourself, and a plan made from your own rounds shows here: where you lose the most strokes and what to practise for it.");
		return Out;
	}
	const double PerRound = 18.0 / Out.Holes;
	Out.Tee *= PerRound; Out.Approach *= PerRound; Out.Short *= PerRound; Out.Putt *= PerRound;
	auto Lost = [](double V) { return V < 0 ? FString::Printf(TEXT("You lose %.1f strokes a round here"), -V) : FString::Printf(TEXT("You gain %.1f strokes a round here"), V); };
	auto Pct = [](int32 A, int32 B) { return B > 0 ? FMath::RoundToInt(100.0 * A / B) : 0; };
	TArray<FPlanItem> All;
	{
		FPlanItem I;
		I.Area = TEXT("Off the tee"); I.PerRound = Out.Tee; I.Mode = TEXT("Long drive");
		I.Why = Lost(Out.Tee);
		if (Sum.FairwayChances >= 6)
		{
			I.Why += FString::Printf(TEXT(": %d%% of fairways hit"), Pct(Sum.Fairways, Sum.FairwayChances));
			if (Sum.MissRight >= 3 && Sum.MissRight > 1.6 * Sum.MissLeft) I.Why += TEXT(", most of the misses to the right");
			else if (Sum.MissLeft >= 3 && Sum.MissLeft > 1.6 * Sum.MissRight) I.Why += TEXT(", most of the misses to the left");
		}
		I.Why += TEXT(".");
		I.Do = TEXT("Long drive on the range: a drive only counts if it finishes inside the grid, so straight matters as much as far. Then the driving range's swing coach, Start-line gate drill, with the driver.");
		All.Add(I);
	}
	{
		FPlanItem I;
		I.Area = TEXT("Approach shots"); I.PerRound = Out.Approach; I.Mode = TEXT("Target practice");
		I.Why = Lost(Out.Approach);
		// (the distance that costs the most a shot, of those hit from often enough to say)
		int32 Worst = -1;
		for (int32 b = 0; b < Bands; b++) if (BandN[b] >= 4 && (Worst < 0 || BandSg[b] / BandN[b] < BandSg[Worst] / BandN[Worst])) Worst = b;
		if (Worst >= 0 && BandSg[Worst] < 0)
		{
			I.Arg = FString::FromInt(BandYd[Worst]);
			I.Why += FString::Printf(TEXT(", most of it from around %d yards (%.2f a shot over %d shots)"), BandYd[Worst], -BandSg[Worst] / BandN[Worst], BandN[Worst]);
		}
		if (Sum.GirChances >= 9) I.Why += FString::Printf(TEXT("; %d%% of greens hit"), Pct(Sum.Gir, Sum.GirChances));
		I.Why += TEXT(".");
		I.Do = I.Arg.IsEmpty() ? FString(TEXT("Target practice on the range, up and down the targets: ten shots, scored where the ball stops."))
			: FString::Printf(TEXT("Target practice on the range at only the %s target: ten shots, scored where the ball stops. Note your score and beat it next time."), *I.Arg);
		All.Add(I);
	}
	{
		FPlanItem I;
		I.Area = TEXT("Around the green"); I.PerRound = Out.Short; I.Mode = TEXT("On a course");
		I.Why = Lost(Out.Short);
		if (Sum.ScrambleChances >= 5) I.Why += FString::Printf(TEXT(": up and down %d%% of the time after missing a green"), Pct(Sum.Scrambles, Sum.ScrambleChances));
		I.Why += TEXT(".");
		I.Do = TEXT("Practice on a course: drop the ball 20 to 40 yards from a green, play it out, and do it ten times from the same spot. Count how many times you're down in two.");
		All.Add(I);
	}
	{
		FPlanItem I;
		I.Area = TEXT("Putting"); I.PerRound = Out.Putt; I.Mode = TEXT("On a course");
		I.Why = Lost(Out.Putt);
		if (Sum.PuttHoles >= 9) I.Why += FString::Printf(TEXT(": %.1f putts a round, %.1f of the greens three-putted"), Sum.Putts * 18.0 / Sum.PuttHoles, Sum.ThreePutts * 18.0 / Sum.PuttHoles);
		I.Why += TEXT(".");
		I.Do = TEXT("Practice on a course: drop the ball on a green about 30 feet from the hole and get down in two, ten times running. Then the putt-putt for the short ones.");
		All.Add(I);
	}
	All.Sort([](const FPlanItem& A, const FPlanItem& B) { return A.PerRound < B.PerRound; });
	// (what costs strokes, three at most; a player gaining everywhere: their weakest part alone)
	for (const FPlanItem& I : All) if (I.PerRound < -0.05 && Out.Items.Num() < 3) Out.Items.Add(I);
	if (!Out.Items.Num()) Out.Items.Add(All[0]);
	Out.Note = FString::Printf(TEXT("From %s's last %d round%s (%d holes), against what a tour player averages from the same places. The part that costs the most comes first."),
		*Out.Name, Out.Rounds, Out.Rounds == 1 ? TEXT("") : TEXT("s"), Out.Holes);
	return Out;
}

// ------------------------------------------------------------------ a player's numbers

otg::history::FStats otg::history::Stats(const FOTGHistoryRound& R, int32 P)
{
	FStats St;
	if (!R.Players.IsValidIndex(P)) return St;
	const int32 Hcp = FMath::Max(0, FMath::RoundToInt(R.Players[P].Handicap));
	int32 AdjOver = 0;
	for (int32 h = 0; h < R.Holes.Num(); h++)
	{
		const FOTGHistoryHole& H = R.Holes[h];
		if (!H.Scores.IsValidIndex(P) || H.Scores[P].Strokes < 0) continue;
		const FOTGHistoryScore& Sc = H.Scores[P];
		St.Holes++;
		St.Strokes += Sc.Strokes;
		St.Par += H.Par;
		const int32 Pi = H.Par <= 3 ? 0 : H.Par == 4 ? 1 : 2;
		St.ParCount[Pi]++;
		St.ParToPar[Pi] += Sc.Strokes - H.Par;
		const int32 D = Sc.Strokes - H.Par;
		if (D <= -2) St.Eagles++; else if (D == -1) St.Birdies++; else if (D == 0) St.Pars++; else if (D == 1) St.Bogeys++; else St.Doubles++;
		// (each hole at most a net double bogey: par, two, and the handicap's strokes there)
		const int32 Recv = Hcp / 18 + (H.Index > 0 && H.Index <= Hcp % 18 ? 1 : 0);
		AdjOver += FMath::Min<int32>(Sc.Strokes, H.Par + 2 + Recv) - H.Par;
		St.Penalties += Sc.Penalties;
		if (Sc.bShared) continue;
		if (Sc.Fairway >= 0) { St.FairwayChances++; if (Sc.Fairway == 0) St.Fairways++; else if (Sc.Fairway == 1) St.MissLeft++; else St.MissRight++; }
		if (Sc.Gir >= 0)
		{
			St.GirChances++;
			if (Sc.Gir == 1) { St.Gir++; if (Sc.Putts >= 0) St.PuttsOnGir += Sc.Putts; }
			else { St.ScrambleChances++; if (Sc.Strokes <= H.Par && !Sc.bPicked) St.Scrambles++; }
		}
		if (Sc.Putts >= 0) { St.PuttHoles++; St.Putts += Sc.Putts; if (Sc.Putts == 1) St.OnePutts++; if (Sc.Putts >= 3) St.ThreePutts++; }
		// the hole's shots
		bool bSand = false;
		for (const FOTGHistoryShot& S : R.Shots)
		{
			if (S.Hole != h || S.Player != P) continue;
			if (S.Lie == HistSTee && H.Par >= 4 && S.Stroke == 1 && S.End != EOTGShotEnd::Water && S.End != EOTGShotEnd::Oob && S.Total > 50)
			{
				St.Drives++;
				St.DriveSum += S.Total;
				St.LongestDrive = FMath::Max<double>(St.LongestDrive, S.Total);
			}
			if (S.Lie != HistSGreen && S.FromPin > 27.43f && (S.End == EOTGShotEnd::Holed || (S.End == EOTGShotEnd::Rest && S.Ended == HistSGreen)))
			{
				St.Approaches++;
				St.ProxSum += S.ToPin;
				St.ClosestApproach = St.ClosestApproach < 0 ? S.ToPin : FMath::Min<double>(St.ClosestApproach, S.ToPin);
			}
			if (S.IsPutt() && S.End == EOTGShotEnd::Holed) St.LongestPutt = FMath::Max<double>(St.LongestPutt, S.FromPin);
			// (a sand save: from a bunker within 50 yards, down in two from there)
			if (!bSand && S.Lie == HistSSand && S.FromPin < 45.7f)
			{
				bSand = true;
				St.SandChances++;
				if (!Sc.bPicked && Sc.Strokes - S.Stroke + 1 <= 2) St.SandSaves++;
			}
		}
	}
	if (St.Holes >= 9) { St.bDifferential = true; St.Differential = AdjOver * 18.0 / St.Holes; }
	TSet<int32> SgHoles;
	HistForEachSg(R, P, [&](int32 Hole, int32, int32 Cat, double Sg) {
		St.bSg = true;
		SgHoles.Add(Hole);
		(Cat == 0 ? St.SgTee : Cat == 1 ? St.SgApproach : Cat == 2 ? St.SgShort : St.SgPutt) += Sg;
	});
	St.SgHoles = SgHoles.Num();
	return St;
}

bool otg::history::PlayerIndex(const TArray<FSaved>& NewestFirst, const FString& PlayerKey, double& Out)
{
	TArray<double> Diffs;
	for (const FSaved& S : NewestFirst)
	{
		if (!S.Rec.IsValid() || Diffs.Num() >= 20) continue;
		const int32 P = S.Rec->PlayerOf(PlayerKey);
		if (P == INDEX_NONE) continue;
		const FStats St = Stats(*S.Rec, P);
		if (St.bDifferential) Diffs.Add(St.Differential);
	}
	return Index(Diffs, Out);
}

bool otg::history::Index(const TArray<double>& NewestFirst, double& Out)
{
	TArray<double> D;
	for (int32 i = 0; i < FMath::Min(20, NewestFirst.Num()); i++) D.Add(NewestFirst[i]);
	const int32 N = D.Num();
	if (N < 3) return false;
	D.Sort();
	int32 Use = 1;
	double Adj = 0;
	if (N == 3) Adj = -2; else if (N == 4) Adj = -1;
	else if (N == 6) { Use = 2; Adj = -1; }
	else if (N <= 5) Use = 1; else if (N <= 8) Use = 2; else if (N <= 11) Use = 3; else if (N <= 14) Use = 4;
	else if (N <= 16) Use = 5; else if (N <= 18) Use = 6; else if (N == 19) Use = 7; else Use = 8;
	double Sum = 0;
	for (int32 i = 0; i < Use; i++) Sum += D[i];
	Out = FMath::Max(-10.0, Sum / Use + Adj);
	return true;
}

// ------------------------------------------------------------------ made-up rounds (-historytest)

void otg::history::MakeTestRounds(const TArray<TPair<FString, FString>>& InCourses)
{
	for (const FSaved& S : List()) for (const FOTGHistoryPlayer& P : S.Rec->Players) if (P.Id.StartsWith(TEXT("test-"))) return;   // (made already)
	TArray<TPair<FString, FString>> Courses = InCourses;
	if (!Courses.Num()) Courses = { { TEXT("pebble_test"), TEXT("Pebble Test Links") }, { TEXT("pines_test"), TEXT("Old Pines") } };
	if (Courses.Num() > 3) Courses.SetNum(3);
	FRandomStream Rng(20261206);
	auto Gauss = [&Rng]() { double U = FMath::Max(1e-9, double(Rng.GetFraction())), V = Rng.GetFraction(); return FMath::Sqrt(-2 * FMath::Loge(U)) * FMath::Cos(2 * PI * V); };
	struct FGolfer { FString Id, Name; FLinearColor Colour; double Hcp, Power, Slice; };
	const FGolfer Golfers[] = {
		{ TEXT("test-alex"), TEXT("Alex"), FLinearColor(0.2f, 0.55f, 1.f), 14, 1.0, 0.035 },
		{ TEXT("test-sam"), TEXT("Sam"), FLinearColor(1.f, 0.45f, 0.2f), 22, 0.88, -0.02 },
	};
	const int32 ParsA[] = { 4, 4, 3, 5, 4, 4, 3, 4, 5, 4, 3, 4, 5, 4, 4, 3, 5, 4 };
	const int32 Index18[] = { 7, 3, 15, 11, 1, 9, 17, 5, 13, 8, 16, 2, 12, 4, 10, 18, 14, 6 };
	const FDateTime Today = FDateTime::Now();
	const int32 NumRounds = 16;
	for (int32 r = 0; r < NumRounds; r++)
	{
		FOTGHistoryRound R;
		const TPair<FString, FString>& C = Courses[r % Courses.Num()];
		R.CourseId = C.Key; R.CourseName = C.Value;
		R.Tee = TEXT("White"); R.Pin = r % 2 ? TEXT("Saturday") : TEXT("Sunday");
		R.Format = TEXT("stroke"); R.FormatName = TEXT("Stroke play");
		R.Start = Today - FTimespan::FromDays((NumRounds - r) * 6.5) + FTimespan::FromHours(Rng.RandRange(-3, 3));
		static const TCHAR* Wx[] = { TEXT("Sunny"), TEXT("Breezy"), TEXT("Overcast"), TEXT("Windy"), TEXT("Light rain") };
		R.WeatherLabel = Wx[Rng.RandRange(0, 4)];
		R.WeatherKey = R.WeatherLabel.ToLower();
		R.WindMph = Rng.FRandRange(0, 18);
		R.TempC = Rng.FRandRange(9, 27);
		const bool bBoth = r % 3 != 1;
		R.HolesPlanned = r == 5 ? 9 : 18;
		const int32 Play = r == NumRounds - 4 ? 11 : R.HolesPlanned;   // (one left half way)
		R.bFinished = Play == R.HolesPlanned;
		R.bAutoPutt = false;
		const double Progress = double(r) / NumRounds;   // (Alex gets better)
		for (int32 g = 0; g < (bBoth ? 2 : 1); g++)
		{
			FOTGHistoryPlayer P;
			P.Id = Golfers[g].Id; P.Name = Golfers[g].Name; P.Colour = Golfers[g].Colour; P.Handicap = Golfers[g].Hcp; P.Side = g;
			R.Players.Add(P);
		}
		uint32 Secs = 0;
		const int32 Salt = int32(GetTypeHash(C.Key) % 7);
		for (int32 hi = 0; hi < Play; hi++)
		{
			FOTGHistoryHole H;
			H.Number = hi + 1;
			H.Par = ParsA[(hi + Salt) % 18];
			H.Index = Index18[(hi + Salt) % 18];
			FRandomStream HoleRng(int32(GetTypeHash(C.Key)) + hi * 31);
			H.LengthM = H.Par == 3 ? HoleRng.FRandRange(125, 185) : H.Par == 4 ? HoleRng.FRandRange(300, 390) : HoleRng.FRandRange(435, 505);
			const FVector3f Origin(hi * 900.f, 0, 0);
			H.Tee = Origin;
			H.Pin = Origin + FVector3f(HoleRng.FRandRange(-6, 6), 0, H.LengthM);
			H.Scores.SetNum(R.Players.Num());
			const int32 HoleIdx = R.Holes.Add(H);
			for (int32 p = 0; p < R.Players.Num(); p++)
			{
				const FGolfer& G = Golfers[p];
				const double Skill = FMath::Clamp((G.Hcp - (p == 0 ? Progress * 6 : 0)) / 30.0, 0.0, 1.0);
				FVector2D Ball(H.Tee.X, H.Tee.Z);
				const FVector2D Pin(H.Pin.X, H.Pin.Z);
				uint8 Lie = HistSTee;
				int32 Stroke = 0, Putts = 0, Pens = 0;
				int8 Fairway = -1, Gir = 0;
				bool bHoled = false;
				while (!bHoled && Stroke < H.Par + 5)
				{
					Stroke++;
					FOTGHistoryShot S;
					S.Player = p; S.Side = p; S.Hole = HoleIdx; S.Stroke = Stroke; S.Lie = Lie;
					const double D = FVector2D::Distance(Ball, Pin);
					S.FromPin = D;
					FVector2D Dir = (Pin - Ball).GetSafeNormal();
					if (Dir.IsNearlyZero()) Dir = FVector2D(0, 1);
					const FVector2D Right(Dir.Y, -Dir.X);
					S.Heading = FMath::Atan2(Dir.X, Dir.Y);
					S.Start = FVector3f(Ball.X, 0, Ball.Y);
					double Total, Off, Carry = 0, Apex = 0;
					if (Lie == HistSGreen)
					{
						S.Club = TEXT("PT");
						Putts++;
						const double Ft = D * 3.28084 * (1 + 1.6 * Skill);
						const double Make = 1.0 / (1.0 + FMath::Pow(Ft / 6.5, 1.6));
						if (Rng.GetFraction() < Make) { Total = D; Off = 0; bHoled = true; }
						else
						{
							const double Miss = FMath::Max(0.25, D * (0.07 + 0.12 * Skill) * FMath::Abs(Gauss()) + 0.3);
							Total = D + (Rng.GetFraction() < 0.6 ? Miss * 0.7 : -Miss * 0.5);
							Off = Gauss() * Miss * 0.6;
						}
						S.BallMph = 2 + D * 0.55; S.Vla = 1.5f; S.TotalSpin = 150; S.BackSpin = 150;
						S.Has = OTGShotData::Ball; S.Source = TEXT("test");
					}
					else
					{
						// (the club: the driver off a long tee, else the one whose carry gets there)
						const double Yd = D * 1.09361 / G.Power;
						const FHistBagClub* Pick = &HistBag[1];
						if (Lie == HistSTee && H.Par >= 4) Pick = &HistBag[0];
						else for (int32 c = 13; c >= 1; c--) if (HistBag[c].CarryYd >= Yd * 0.96) { Pick = &HistBag[c]; break; }
						S.Club = Pick->Code;
						const double Full = Pick->CarryYd * G.Power / 1.09361;
						const double Want = FMath::Min(Full * 1.08, D);
						const double Lie_ = Lie == uint8(HistSurf::Rough) ? 0.92 : Lie == HistSSand ? 0.85 : 1.0;
						Carry = FMath::Min(Full, Want * 0.92) * Lie_ * (1 + Gauss() * (0.04 + 0.09 * Skill)) - (Rng.GetFraction() < 0.05 + 0.2 * Skill ? Full * 0.3 : 0);
						Carry = FMath::Max(5.0, Carry);
						Total = Carry + (Pick == &HistBag[0] ? 18 : Want < 60 ? 2 : 7) * (1 + 0.3 * Gauss());
						if (Want < Full * 0.7) { Carry = Want * 0.8; Total = Want * (1 + Gauss() * (0.06 + 0.1 * Skill)); }
						const double Bias = Pick == &HistBag[0] ? G.Slice : G.Slice * 0.4;
						Off = Total * (Bias + Gauss() * (0.03 + 0.08 * Skill));
						const double Fr = Carry / FMath::Max(1.0, Full);
						S.BallMph = Pick->Mph * FMath::Sqrt(FMath::Max(0.05, Fr)) * G.Power;
						S.Vla = Pick->Vla + Gauss(); S.TotalSpin = Pick->Spin * (0.9 + 0.2 * Rng.GetFraction());
						S.SpinAxis = Off / FMath::Max(1.0, Total) * 120; S.Hla = Off / FMath::Max(1.0, Total) * 25;
						S.BackSpin = S.TotalSpin * FMath::Cos(FMath::DegreesToRadians(S.SpinAxis)); S.SideSpin = S.TotalSpin * FMath::Sin(FMath::DegreesToRadians(S.SpinAxis));
						// (Alex's launch monitor sends the club too, and its own carry; Sam's only the ball)
						S.Has = OTGShotData::Ball; S.Source = TEXT("test");
						if (p == 0)
						{
							const int32 Ci = int32(Pick - HistBag.GetData());
							S.Smash = float(1.47 - 0.021 * Ci + 0.02 * Gauss()); S.ClubMph = S.BallMph / S.Smash;
							S.Aoa = float(Ci == 0 ? 1.5 + Gauss() : Ci <= 3 ? -1.5 + Gauss() : -3.5 - 0.15 * Ci + Gauss());
							S.Loft = S.Vla * 1.22f + 0.6f + float(Gauss() * 0.6);
							S.Face = S.Hla * 0.85f; S.Path = S.Face - S.SpinAxis / 2.4f;
							S.LmCarryYd = float(Carry * 1.09361 * (1 + 0.025 * Gauss()));
							S.Has |= OTGShotData::Club | OTGShotData::LmCarry;
						}
						S.bClubData = (S.Has & OTGShotData::Club) != 0;
						Apex = Carry * (0.06 + Pick->Vla / 400.0);
					}
					FVector2D Rest = Ball + Dir * Total + Right * Off;
					S.Carry = Carry; S.Total = Total; S.Offline = Off; S.Apex = Apex;
					// (where it finished: the green round the pin, the fairway down the middle, bunkers by the green, water and out of bounds wide)
					const double ToPin = FVector2D::Distance(Rest, Pin);
					const double Wide = FMath::Abs(Rest.X - H.Tee.X - (Pin.X - H.Tee.X) * FMath::Clamp((Rest.Y - H.Tee.Z) / H.LengthM, 0.0, 1.0));
					uint8 Ended;
					if (bHoled) Ended = HistSGreen;
					else if (ToPin < 11) Ended = HistSGreen;
					else if (ToPin < 40 && Rng.GetFraction() < 0.35) Ended = HistSSand;
					else if (Wide < 16 && Rest.Y < Pin.Y - 15) Ended = HistSFairway;
					else if (Wide > 38 && Lie != HistSGreen && Rng.GetFraction() < 0.35) Ended = Rng.GetFraction() < 0.6 ? uint8(HistSurf::Water) : uint8(HistSurf::Oob);
					else Ended = Wide > 28 ? uint8(HistSurf::DeepRough) : uint8(HistSurf::Rough);
					S.Ended = Ended;
					S.Landed = Ended;
					S.End = bHoled ? EOTGShotEnd::Holed : Ended == uint8(HistSurf::Water) ? EOTGShotEnd::Water : Ended == uint8(HistSurf::Oob) ? EOTGShotEnd::Oob : EOTGShotEnd::Rest;
					S.Rest = FVector3f(Rest.X, 0, Rest.Y);
					S.ToPin = bHoled ? 0 : ToPin;
					// (its flight: up and down to where it came down, then the roll)
					const FVector2D Land = Ball + (Dir * Total + Right * Off) * (Carry > 0 ? Carry / FMath::Max(1.0, Total) : 0);
					const double FlightT = Carry > 0 ? 1.0 + Carry / 45.0 : 0;
					for (int32 k = 0; k <= 10 && Carry > 0; k++)
					{
						const double F = k / 10.0;
						const FVector2D At = FMath::Lerp(Ball, Land, F);
						S.Points.Add(FVector3f(At.X, 4 * Apex * F * (1 - F), At.Y));
						S.Times.Add(FlightT * F);
					}
					S.CarryT = Carry > 0 ? FlightT : -1;
					S.Points.Add(S.Rest);
					S.Times.Add(FlightT + 1.5 + (Lie == HistSGreen ? D / 2.0 : 2.0));
					if (S.Points.Num() == 1) { S.Points.Insert(S.Start, 0); S.Times.Insert(0, 0); }
					Secs += Lie == HistSGreen ? 25 : 55;
					S.Secs = Secs;
					// the penalty: out of bounds from where it was hit, the water dropped where it went in
					if (S.End == EOTGShotEnd::Oob) { S.Penalty = 1; Pens++; Stroke++; Lie = Lie == HistSTee ? HistSTee : uint8(HistSurf::Rough); }
					else if (S.End == EOTGShotEnd::Water) { S.Penalty = 1; Pens++; Stroke++; Ball = Rest - Right * FMath::Sign(Off) * 10; Lie = uint8(HistSurf::Rough); }
					else { Ball = Rest; Lie = Ended; }
					if (Stroke == 1 + S.Penalty && S.Stroke == 1 && H.Par >= 4)
						Fairway = S.End == EOTGShotEnd::Rest && Ended == HistSFairway ? 0 : Off < 0 ? 1 : 2;
					if (!Gir && (Ended == HistSGreen || bHoled) && S.End != EOTGShotEnd::Water && S.End != EOTGShotEnd::Oob && Stroke <= H.Par - 2) Gir = 1;
					R.Shots.Add(MoveTemp(S));
				}
				FOTGHistoryScore& Sc = R.Holes[HoleIdx].Scores[p];
				Sc.Strokes = bHoled ? Stroke : H.Par + 5;
				Sc.bPicked = !bHoled;
				Sc.Putts = Putts;
				Sc.Penalties = Pens;
				Sc.Fairway = Fairway;
				Sc.Gir = Gir;
			}
		}
		R.End = R.Start + FTimespan::FromSeconds(Secs);
		SaveAs(R, NewPath(R));
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGDrillHistoryTest, "OpenTeeGolf.Round.DrillHistory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGDrillHistoryTest::RunTest(const FString&)
{
	FOTGHistoryRound Rec, Loaded;
	Rec.Shots.SetNum(2);
	auto& S = Rec.Shots[0];
	S.bConditions = true; S.WindMps = 3.75f; S.WindFrom = 295.f; S.Wet = -.4f;
	S.Stimp = 10; S.Start = FVector3f(32,3,-44); S.Heading = .57f;
	S.Points = {S.Start, S.Start + FVector3f(2,0,5)};
	S.Times = {0,1};
	Rec.Shots[1].Club = TEXT("PT");
	if (!TestTrue(TEXT("Loads current history"), otg::history::Decode(otg::history::Encode(Rec),Loaded)) || Loaded.Shots.Num()!=2) return false;
	TestTrue(TEXT("Conditions saved"), Loaded.Shots[0].bConditions);
	TestEqual(TEXT("Wind"), Loaded.Shots[0].WindFrom, 295.f);
	TestEqual(TEXT("Ground"), Loaded.Shots[0].Wet, -.4f);
	TestEqual(TEXT("Starting position"), Loaded.Shots[0].Start, S.Start);
	TestEqual(TEXT("Following shot"), Loaded.Shots[1].Club, FString(TEXT("PT")));
	for (uint8 Version : {1,2})
	{
		TArray<uint8> Bytes;
		FMemoryWriter W(Bytes);
		uint32 Magic = HistRoundMagic;
		W << Magic << Version;
		HistRoundIO(W, Rec, Version);
		if (!TestTrue(TEXT("Loads legacy history"), otg::history::Decode(Bytes, Loaded)) || Loaded.Shots.Num()!=2) return false;
		TestFalse(TEXT("No invented conditions"), Loaded.Shots[0].bConditions);
		TestEqual(TEXT("Legacy path preserved"), Loaded.Shots[0].Points.Num(), 2);
	}
	return true;
}
#endif
