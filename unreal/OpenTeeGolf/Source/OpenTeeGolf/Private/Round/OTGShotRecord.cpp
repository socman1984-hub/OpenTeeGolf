// See OTGShotRecord.h.

#include "Round/OTGShotRecord.h"
#include "UI/OTGUnits.h"

#include "HAL/FileManager.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
	constexpr uint32 ShotMagic = 0x5347544F;    // "OTGS"
	constexpr uint8 ShotVersion = 1;
	constexpr float KeepWithinM = 0.015f;   // (the thinned path: never further than this from the physics')
	constexpr float MaxStepM = 300.f;       // (a step longer than a 16-bit number of centimetres holds: split)
	constexpr float MaxStepS = 60.f;        // (or than a 16-bit number of milliseconds)

	// The thinned path: the points a ball moving straight (at a steady pace) from one kept point to the
	// next would stray from by more than KeepWithinM, found by halving (Douglas-Peucker, in time)
	void ThinShotPath(const TArray<FVector3f>& P, const TArray<float>& T, TArray<int32>& Keep)
	{
		const int32 N = P.Num();
		TArray<bool> Kept;
		Kept.Init(false, N);
		Kept[0] = Kept[N - 1] = true;
		TArray<TPair<int32, int32>> Todo;
		Todo.Emplace(0, N - 1);
		while (Todo.Num())
		{
			const TPair<int32, int32> S = Todo.Pop(EAllowShrinking::No);
			const int32 A = S.Key, B = S.Value;
			if (B - A < 2) continue;
			float Worst = 0;
			int32 At = -1;
			const float Span = FMath::Max(1e-6f, T[B] - T[A]);
			for (int32 i = A + 1; i < B; i++)
			{
				const FVector3f Q = FMath::Lerp(P[A], P[B], FMath::Clamp((T[i] - T[A]) / Span, 0.f, 1.f));
				const float D = FVector3f::Dist(Q, P[i]);
				if (D > Worst) { Worst = D; At = i; }
			}
			if (At >= 0 && Worst > KeepWithinM)
			{
				Kept[At] = true;
				Todo.Emplace(A, At);
				Todo.Emplace(At, B);
			}
		}
		for (int32 i = 0; i < N; i++) if (Kept[i]) Keep.Add(i);
	}


	// Everything but the path, both ways (the reader and the writer run the same lines)
	void ShotHeader(FArchive& Ar, FOTGShotRecord& R)
	{
		Ar << R.CourseId << R.CourseName << R.Player << R.Club << R.Lie << R.Result << R.Tee << R.Pin << R.Title;
		Ar << R.Hole << R.Par << R.Stroke;
		int64 Ticks = R.When.GetTicks();
		Ar << Ticks;
		R.When = FDateTime(Ticks);
		FOTGShot& S = R.Shot;
		Ar << S.Source << S.Device << S.SpeedMph << S.VLA << S.HLA << S.BackSpin << S.SideSpin << S.TotalSpin << S.SpinAxis << S.LmCarryYd << S.EarlySpin;
		FOTGClubData& C = S.Club;
		Ar << C.bValid << C.SpeedMph << C.AngleOfAttack << C.FaceToTarget << C.Path << C.Loft << C.SmashFactor;
		Ar << R.Carry << R.Total << R.Offline << R.Apex << R.bPutt;
		Ar << R.WeatherKey << R.WeatherLabel << R.WindMph << R.GustMph << R.WindFromDeg << R.TempC << R.Humidity << R.Cloud << R.RainMm << R.Fog << R.SunHour << R.Heading;
		Ar << R.bHasCarry << R.CarryAt << R.CarryT;
	}

	FString ShotFileStamp(const FDateTime& D)
	{
		return D.ToString(TEXT("%Y%m%d-%H%M%S"));
	}
}

void FOTGShotRecord::SetPath(const otg::ShotResult& R, const otg::V3& From)
{
	TArray<FVector3f> P;
	TArray<float> T;
	P.Add(FVector3f(From.x, From.y, From.z));
	T.Add(0.f);
	for (const otg::PathPoint& Q : R.points)
	{
		if (Q.t <= T.Last() && P.Num() > 1) continue;   // (one point a moment)
		P.Add(FVector3f(Q.x, Q.y, Q.z));
		T.Add(float(Q.t));
	}
	// (where it stopped: the last point, if the path doesn't end there - a holed ball, one dropped from the water)
	if (FVector3f::Dist(P.Last(), FVector3f(R.rest.x, R.rest.y, R.rest.z)) > 0.05f && R.result == "rest")
	{
		P.Add(FVector3f(R.rest.x, R.rest.y, R.rest.z));
		T.Add(T.Last() + 0.05f);
	}
	Points.Reset();
	Times.Reset();
	if (P.Num() < 2) { Points = P; Times = T; if (Points.Num() == 1) { Points.Add(P[0]); Times.Add(0.01f); } return; }
	TArray<int32> Keep;
	ThinShotPath(P, T, Keep);
	for (int32 k = 0; k < Keep.Num(); k++)
	{
		const int32 i = Keep[k];
		// (a step too long for the file: split in even parts)
		if (k > 0)
		{
			const int32 j = Keep[k - 1];
			const int32 Parts = FMath::Max(FMath::CeilToInt(FVector3f::Dist(P[i], P[j]) / MaxStepM), FMath::CeilToInt((T[i] - T[j]) / MaxStepS));
			for (int32 s = 1; s < Parts; s++)
			{
				const float F = float(s) / Parts;
				Points.Add(FMath::Lerp(P[j], P[i], F));
				Times.Add(FMath::Lerp(T[j], T[i], F));
			}
		}
		Points.Add(P[i]);
		Times.Add(T[i]);
	}
	bHasCarry = R.hasCarryPoint;
	CarryAt = FVector3f(R.carryPoint.x, R.carryPoint.y, R.carryPoint.z);
	CarryT = float(R.carryPoint.t);
	Carry = float(R.carry);
	Total = float(R.total);
	Offline = float(R.offline);
	Apex = float(R.apex);
	Result = UTF8_TO_TCHAR(R.result.c_str());
}

otg::ShotResult FOTGShotRecord::ToResult() const
{
	otg::ShotResult R;
	for (int32 i = 0; i < Points.Num(); i++)
	{
		otg::PathPoint Q;
		Q.t = Times[i]; Q.x = Points[i].X; Q.y = Points[i].Y; Q.z = Points[i].Z;
		Q.air = bHasCarry && Times[i] < CarryT;
		R.points.push_back(Q);
	}
	R.result = TCHAR_TO_UTF8(*Result);
	const FVector3f E = Rest();
	R.rest = otg::V3{ E.X, E.Y, E.Z };
	R.hasCarryPoint = bHasCarry;
	R.carryPoint.t = CarryT; R.carryPoint.x = CarryAt.X; R.carryPoint.y = CarryAt.Y; R.carryPoint.z = CarryAt.Z;
	R.carry = Carry; R.total = Total; R.offline = Offline; R.apex = Apex;
	R.duration = Duration();
	R.flightTime = bHasCarry ? CarryT : Duration();
	return R;
}

FString FOTGShotRecord::Describe() const
{
	const FString How = bPutt ? FString::Printf(TEXT("%s putt"), *otg::units::Short(Total))
		: FString::Printf(TEXT("%s carry, %s total"), *otg::units::Distance(Carry), *otg::units::Distance(Total));
	return FString::Printf(TEXT("Hole %d  ·  %s  ·  %s"), Hole, *Club, *How);
}

FString FOTGShotRecord::WhenText(bool bTime) const
{
	static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
	const FString D = FString::Printf(TEXT("%d %s %d"), When.GetDay(), Months[FMath::Clamp(When.GetMonth() - 1, 0, 11)], When.GetYear());
	return bTime ? D + FString::Printf(TEXT(", %02d:%02d"), When.GetHour(), When.GetMinute()) : D;
}

TArray<uint8> otg::shots::Encode(const FOTGShotRecord& InR)
{
	FOTGShotRecord R = InR;
	TArray<uint8> Raw;
	FMemoryWriter W(Raw);
	uint32 M = ShotMagic;
	uint8 V = ShotVersion;
	W << M << V;
	ShotHeader(W, R);
	// the path: the start as it is, then each point as centimetres and milliseconds from the last -
	// from the last as written, so the small roundings never add up
	uint16 N = uint16(FMath::Min(R.Points.Num(), 65535));
	W << N;
	if (N)
	{
		FVector3f P0 = R.Points[0];
		W << P0;
		FIntVector Was(0, 0, 0);
		int32 WasMs = 0;
		for (int32 i = 1; i < N; i++)
		{
			const FVector3f D = (R.Points[i] - P0) * 100.f;
			const FIntVector Now(FMath::RoundToInt(D.X), FMath::RoundToInt(D.Y), FMath::RoundToInt(D.Z));
			const int32 NowMs = FMath::RoundToInt(R.Times[i] * 1000.f);
			int16 DX = int16(FMath::Clamp(Now.X - Was.X, -32767, 32767)), DY = int16(FMath::Clamp(Now.Y - Was.Y, -32767, 32767)), DZ = int16(FMath::Clamp(Now.Z - Was.Z, -32767, 32767));
			uint16 DT = uint16(FMath::Clamp(NowMs - WasMs, 0, 65535));
			W << DX << DY << DZ << DT;
			Was += FIntVector(DX, DY, DZ);
			WasMs += DT;
		}
	}
	// squeezed: "OTGZ", the size it opens to, then zlib's bytes
	int32 Bound = FCompression::CompressMemoryBound(NAME_Zlib, Raw.Num());
	TArray<uint8> Out;
	Out.SetNumUninitialized(8 + Bound);
	int32 Packed = Bound;
	uint32 ZMagic = 0x5A47544F;   // "OTGZ"
	int32 RawSize = Raw.Num();
	FMemory::Memcpy(Out.GetData(), &ZMagic, 4);
	FMemory::Memcpy(Out.GetData() + 4, &RawSize, 4);
	if (!FCompression::CompressMemory(NAME_Zlib, Out.GetData() + 8, Packed, Raw.GetData(), Raw.Num(), COMPRESS_BiasSize))
	{
		// (never expected: kept unsqueezed)
		return Raw;
	}
	Out.SetNum(8 + Packed);
	return Out;
}

bool otg::shots::Decode(const TArray<uint8>& Bytes, FOTGShotRecord& Out)
{
	TArray<uint8> Raw;
	if (Bytes.Num() >= 8 && *reinterpret_cast<const uint32*>(Bytes.GetData()) == 0x5A47544F)
	{
		const int32 RawSize = *reinterpret_cast<const int32*>(Bytes.GetData() + 4);
		if (RawSize <= 0 || RawSize > 16 * 1024 * 1024) return false;
		Raw.SetNumUninitialized(RawSize);
		if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), RawSize, Bytes.GetData() + 8, Bytes.Num() - 8)) return false;
	}
	else Raw = Bytes;
	FMemoryReader Rd(Raw);
	uint32 M = 0;
	uint8 V = 0;
	Rd << M << V;
	if (M != ShotMagic || V == 0 || V > ShotVersion) return false;
	FOTGShotRecord R;
	ShotHeader(Rd, R);
	uint16 N = 0;
	Rd << N;
	if (N)
	{
		FVector3f P0;
		Rd << P0;
		R.Points.Add(P0);
		R.Times.Add(0.f);
		FIntVector At(0, 0, 0);
		int32 Ms = 0;
		for (int32 i = 1; i < N && !Rd.IsError(); i++)
		{
			int16 DX = 0, DY = 0, DZ = 0;
			uint16 DT = 0;
			Rd << DX << DY << DZ << DT;
			At += FIntVector(DX, DY, DZ);
			Ms += DT;
			R.Points.Add(P0 + FVector3f(At) / 100.f);
			R.Times.Add(Ms / 1000.f);
		}
	}
	if (Rd.IsError() || !R.IsValid()) return false;
	Out = MoveTemp(R);
	return true;
}

FString otg::shots::Folder()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Shots"));
}

bool otg::shots::SaveAs(const FOTGShotRecord& R, const FString& Path)
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	return FFileHelper::SaveArrayToFile(Encode(R), *Path);
}

FString otg::shots::Save(const FOTGShotRecord& R)
{
	// (the time, the course and the hole: names that sort by when, and say what they are)
	FString Course = R.CourseId;
	for (TCHAR& C : Course) if (!FChar::IsAlnum(C)) C = TEXT('_');
	FString Path = Folder() / FString::Printf(TEXT("%s_%s_h%d.otgshot"), *ShotFileStamp(R.When), *Course.Left(40), R.Hole);
	for (int32 n = 2; IFileManager::Get().FileExists(*Path); n++)
		Path = Folder() / FString::Printf(TEXT("%s_%s_h%d_%d.otgshot"), *ShotFileStamp(R.When), *Course.Left(40), R.Hole, n);
	return SaveAs(R, Path) ? Path : FString();
}

bool otg::shots::Load(const FString& Path, FOTGShotRecord& Out)
{
	TArray<uint8> Bytes;
	return FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent) && Decode(Bytes, Out);
}

TArray<otg::shots::FSaved> otg::shots::List()
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder() / TEXT("*.otgshot")), true, false);
	TArray<FSaved> Out;
	for (const FString& F : Files)
	{
		FSaved S;
		S.Path = Folder() / F;
		S.Bytes = IFileManager::Get().FileSize(*S.Path);
		if (Load(S.Path, S.Rec)) Out.Add(MoveTemp(S));
	}
	Out.Sort([](const FSaved& A, const FSaved& B) { return A.Rec.When > B.Rec.When; });
	return Out;
}

FString otg::shots::SavedAs(const FOTGShotRecord& R, const TArray<FSaved>& In)
{
	// (a round's history has the time to the second, from the round's start: a few seconds' leeway - and the
	// ball's speed and spin tell a shot from the mulligan after it)
	for (const FSaved& S : In)
	{
		const FOTGShotRecord& X = S.Rec;
		if (X.CourseId == R.CourseId && X.Hole == R.Hole && X.Stroke == R.Stroke
			&& FMath::Abs((X.When - R.When).GetTotalSeconds()) < 6
			&& FMath::Abs(X.Shot.SpeedMph - R.Shot.SpeedMph) < 0.05 && FMath::Abs(X.Shot.TotalSpin - R.Shot.TotalSpin) < 1
			&& FVector3f::Dist(X.Start(), R.Start()) < 0.5f)
			return S.Path;
	}
	return FString();
}
