// See OTGGroundEdits.h.

#include "World/OTGGroundEdits.h"

#include "Course/OTGCourseData.h"
#include "Physics/OTGBallPhysics.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const TCHAR* File = TEXT("ground_edits.json");

	// (metres to the heightmap's units, rounded at random up or down by what's left over: a slow brush's
	// fraction of a unit a frame still adds up, on average, to what it should)
	int32 Units(double M, double MetresPerUnit)
	{
		return FMath::FloorToInt32(M / MetresPerUnit + FMath::FRand());
	}

	// (the samples within R metres of (X, Z): i0..i1, j0..j1, clamped to the heightmap)
	bool Window(const UOTGCourseData& D, double X, double Z, double R, int32& I0, int32& I1, int32& J0, int32& J1)
	{
		const int32 N = D.HeightSamples;
		if (N < 2 || D.Heights.Num() != N * N || D.HeightRange <= 0) return false;
		const double S = D.MetresPerSample;
		I0 = FMath::Max(0, FMath::FloorToInt32((X - R - D.HeightX0) / S));
		I1 = FMath::Min(N - 1, FMath::CeilToInt32((X + R - D.HeightX0) / S));
		J0 = FMath::Max(0, FMath::FloorToInt32((D.HeightZ1 - (Z + R)) / S));
		J1 = FMath::Min(N - 1, FMath::CeilToInt32((D.HeightZ1 - (Z - R)) / S));
		return I0 <= I1 && J0 <= J1;
	}
}

// ------------------------------------------------------------------ the file

FString FOTGGroundEdits::PathIn(const FString& Dir)
{
	return FPaths::Combine(Dir, File);
}

FOTGGroundEdits FOTGGroundEdits::Load(const FString& Dir, const UOTGCourseData& D)
{
	FOTGGroundEdits Out;
	FString Text;
	const int32 N = D.HeightSamples;
	if (Dir.IsEmpty() || N < 2 || D.HeightRange <= 0 || !FFileHelper::LoadFileToString(Text, *PathIn(Dir))) return Out;
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) return Out;
	const TSharedPtr<FJsonObject>* Grid = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Samples = nullptr;
	if (!J->TryGetObjectField(TEXT("grid"), Grid) || !J->TryGetArrayField(TEXT("samples"), Samples)) return Out;
	const double X0 = (*Grid)->GetNumberField(TEXT("x0")), Z1 = (*Grid)->GetNumberField(TEXT("z1")), Step = (*Grid)->GetNumberField(TEXT("metresPerSample"));
	if (Step <= 0) return Out;
	// each saved change found again by where it is (the course exported again may have its heightmap
	// somewhere else, or every 2 m instead of every metre: the changes that land on one sample averaged)
	TMap<int32, TPair<double, int32>> Acc;
	for (int32 k = 0; k + 2 < Samples->Num(); k += 3)
	{
		const double X = X0 + (*Samples)[k]->AsNumber() * Step, Z = Z1 - (*Samples)[k + 1]->AsNumber() * Step;
		const double M = (*Samples)[k + 2]->AsNumber() / 1000.0;
		const int32 I = FMath::RoundToInt32((X - D.HeightX0) / D.MetresPerSample), Jj = FMath::RoundToInt32((D.HeightZ1 - Z) / D.MetresPerSample);
		if (I < 0 || Jj < 0 || I >= N || Jj >= N) continue;
		TPair<double, int32>& A = Acc.FindOrAdd(Jj * N + I, TPair<double, int32>(0.0, 0));
		A.Key += M; A.Value++;
	}
	const double MPU = D.HeightRange / 65535.0;
	for (const auto& P : Acc)
	{
		const int32 U = FMath::RoundToInt32(P.Value.Key / P.Value.Value / MPU);
		if (U) Out.Units.Add(P.Key, U);
	}
	return Out;
}

bool FOTGGroundEdits::Save(const UOTGCourseData& D) const
{
	if (D.ExportDir.IsEmpty()) return false;
	const FString Path = PathIn(D.ExportDir);
	if (Units.IsEmpty()) return !IFileManager::Get().FileExists(*Path) || IFileManager::Get().Delete(*Path);
	const int32 N = D.HeightSamples;
	const double MPU = D.HeightRange / 65535.0;
	TArray<int32> Keys;
	Units.GetKeys(Keys);
	Keys.Sort();
	// (written by hand: a big shaping is tens of thousands of samples - three numbers each, on one line)
	FString S;
	S.Reserve(Keys.Num() * 18 + 512);
	S += TEXT("{\n  \"version\": 1,\n");
	S += TEXT("  \"about\": \"The ground as the course designer's Ground tab shaped it: each changed heightmap sample i, j (at x0 + i * metresPerSample, z1 - j * metresPerSample) and how many mm it was raised (or, less than 0, lowered) from the export's own height\",\n");
	S += FString::Printf(TEXT("  \"grid\": { \"samples\": %d, \"x0\": %.4f, \"z1\": %.4f, \"metresPerSample\": %.4f },\n"), N, D.HeightX0, D.HeightZ1, D.MetresPerSample);
	S += TEXT("  \"samples\": [");
	bool bFirst = true;
	for (const int32 K : Keys)
	{
		const int32 Mm = FMath::RoundToInt32(Units[K] * MPU * 1000.0);
		if (!Mm) continue;
		S += FString::Printf(TEXT("%s%d,%d,%d"), bFirst ? TEXT("") : TEXT(","), K % N, K / N, Mm);
		bFirst = false;
	}
	S += TEXT("]\n}\n");
	return FFileHelper::SaveStringToFile(S, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

TMap<int32, int32> FOTGGroundEdits::To(const FOTGGroundEdits& Other) const
{
	TMap<int32, int32> Out;
	for (const auto& P : Units)
	{
		const int32* O = Other.Units.Find(P.Key);
		const int32 D = (O ? *O : 0) - P.Value;
		if (D) Out.Add(P.Key, D);
	}
	for (const auto& P : Other.Units)
		if (!Units.Contains(P.Key)) Out.Add(P.Key, P.Value);
	return Out;
}

// ------------------------------------------------------------------ the brushes

const TCHAR* FOTGGroundBrush::ToolName(EOTGGroundTool T)
{
	switch (T)
	{
	case EOTGGroundTool::Raise: return TEXT("Raise");
	case EOTGGroundTool::Lower: return TEXT("Lower");
	case EOTGGroundTool::Smooth: return TEXT("Smooth");
	case EOTGGroundTool::Flatten: return TEXT("Flatten");
	case EOTGGroundTool::SetHeight: return TEXT("Set height");
	case EOTGGroundTool::Ramp: return TEXT("Ramp");
	case EOTGGroundTool::Mound: return TEXT("Mound");
	case EOTGGroundTool::Hollow: return TEXT("Hollow");
	case EOTGGroundTool::Roll: return TEXT("Roll");
	case EOTGGroundTool::PutBack: return TEXT("Put back");
	default: return TEXT("");
	}
}

const TCHAR* FOTGGroundBrush::ToolKey(EOTGGroundTool T)
{
	switch (T)
	{
	case EOTGGroundTool::Raise: return TEXT("raise");
	case EOTGGroundTool::Lower: return TEXT("lower");
	case EOTGGroundTool::Smooth: return TEXT("smooth");
	case EOTGGroundTool::Flatten: return TEXT("flatten");
	case EOTGGroundTool::SetHeight: return TEXT("set");
	case EOTGGroundTool::Ramp: return TEXT("ramp");
	case EOTGGroundTool::Mound: return TEXT("mound");
	case EOTGGroundTool::Hollow: return TEXT("hollow");
	case EOTGGroundTool::Roll: return TEXT("roll");
	case EOTGGroundTool::PutBack: return TEXT("putback");
	default: return TEXT("");
	}
}

bool FOTGGroundBrush::ToolFromKey(const FString& Key, EOTGGroundTool& Out)
{
	for (int32 t = 0; t < int32(EOTGGroundTool::Count); t++)
		if (Key == ToolKey(EOTGGroundTool(t))) { Out = EOTGGroundTool(t); return true; }
	return false;
}

double FOTGGroundBrush::Weight(double DistM) const
{
	const double R = FMath::Max(0.1, RadiusM);
	if (DistM >= R) return 0;
	const double Core = R * (1.0 - FMath::Clamp(Falloff, 0.f, 1.f));
	if (DistM <= Core) return 1;
	const double T = (DistM - Core) / FMath::Max(1e-6, R - Core);
	return 1.0 - T * T * (3.0 - 2.0 * T);
}

bool FOTGGroundBrush::Allows(uint8 Code) const
{
	using otg::Surface;
	const Surface S = Surface(Code);
	if (bProtectGreens && S == Surface::Green) return false;
	if (OnlyOn.IsEmpty()) return true;
	if (OnlyOn == TEXT("green")) return S == Surface::Green;
	if (OnlyOn == TEXT("fringe")) return S == Surface::Fringe;
	if (OnlyOn == TEXT("fairway")) return S == Surface::Fairway;
	if (OnlyOn == TEXT("tee")) return S == Surface::Tee;
	if (OnlyOn == TEXT("bunker")) return S == Surface::Sand;
	if (OnlyOn == TEXT("rough")) return S == Surface::FirstCut || S == Surface::Rough || S == Surface::DeepRough || S == Surface::Native;
	if (OnlyOn == TEXT("offgreen")) return S != Surface::Green && S != Surface::Fringe;
	return true;
}

namespace otg::ground
{
	void Shape(const UOTGCourseData& D, const FOTGGroundBrush& B, double X, double Z, double Dt, bool bInvert, TMap<int32, int32>& Out)
	{
		int32 I0, I1, J0, J1;
		if (!Window(D, X, Z, B.RadiusM, I0, I1, J0, J1)) return;
		const int32 N = D.HeightSamples;
		const double S = D.MetresPerSample, MPU = D.HeightRange / 65535.0;
		const float Str = FMath::Clamp(B.Strength, 0.02f, 1.f);
		// (how far toward its aim a blending brush gets this frame, in the middle: at full strength
		// most of the way in half a second)
		const double Blend = 1.0 - FMath::Exp(-Str * 6.0 * Dt);
		// (smoothing: each sample toward the average of those round it - more of them for a bigger brush,
		// so a big one evens out big bumps, not just the small ones)
		const int32 K = FMath::Clamp(FMath::RoundToInt32(B.RadiusM / S / 5.0), 1, 4);
		auto H = [&](int32 i, int32 j) { return double(D.Heights[FMath::Clamp(j, 0, N - 1) * N + FMath::Clamp(i, 0, N - 1)]) * MPU; };
		const double Sign = bInvert ? -1.0 : 1.0;
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++)
			{
				const double SX = D.HeightX0 + i * S, SZ = D.HeightZ1 - j * S;
				const double W = B.Weight(FVector2D::Distance(FVector2D(SX, SZ), FVector2D(X, Z)));
				if (W <= 0 || !B.Allows(D.SurfaceCodeAt(SX, SZ))) continue;
				const int32 Idx = j * N + i;
				const double Cur = H(i, j);
				double Dm = 0;
				switch (B.Tool)
				{
				case EOTGGroundTool::Raise: Dm = Sign * Str * 1.5 * Dt * W; break;   // (1.5 m a second at full strength)
				case EOTGGroundTool::Lower: Dm = -Sign * Str * 1.5 * Dt * W; break;
				case EOTGGroundTool::Smooth:
				{
					double Sum = 0;
					for (int32 b = -K; b <= K; b++) for (int32 a = -K; a <= K; a++) Sum += H(i + a, j + b);
					Dm = (Sum / ((2 * K + 1) * (2 * K + 1)) - Cur) * Blend * W;
					break;
				}
				case EOTGGroundTool::Flatten:
				case EOTGGroundTool::SetHeight:
					Dm = (B.TargetM - D.HeightBase - Cur) * Blend * W;
					break;
				case EOTGGroundTool::PutBack:
				{
					const int32* E = D.GroundEdits.Units.Find(Idx);
					if (!E) continue;
					// (toward how it was - and once that's less than a unit a frame, a unit at a time where the
					// brush is strong, so it ends exactly as it was rather than stopping a few mm short)
					int32 U = FMath::RoundToInt32(-*E * Blend * W);
					if (!U && W >= 0.5) U = *E > 0 ? -1 : 1;
					if (U) Out.FindOrAdd(Idx) += U;
					continue;
				}
				case EOTGGroundTool::Roll:
				{
					// (gentle swells about 10 m apart, smaller ones over them)
					const double Nz = FMath::PerlinNoise2D(FVector2D(SX / 11.0, SZ / 11.0)) * 0.7 + FMath::PerlinNoise2D(FVector2D(SX / 4.3 + 17.1, SZ / 4.3 - 5.3)) * 0.3;
					Dm = Sign * Nz * Str * 0.8 * Dt * W;
					break;
				}
				default: continue;
				}
				const int32 U = Units(Dm, MPU);
				if (U) Out.FindOrAdd(Idx) += U;
			}
	}

	void Stamp(const UOTGCourseData& D, const FOTGGroundBrush& B, double X, double Z, TMap<int32, int32>& Out)
	{
		int32 I0, I1, J0, J1;
		if (!Window(D, X, Z, B.RadiusM, I0, I1, J0, J1)) return;
		const int32 N = D.HeightSamples;
		const double S = D.MetresPerSample, MPU = D.HeightRange / 65535.0, R = FMath::Max(0.5, B.RadiusM);
		const double H = (B.Tool == EOTGGroundTool::Hollow ? -1.0 : 1.0) * B.MoundM;
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++)
			{
				const double SX = D.HeightX0 + i * S, SZ = D.HeightZ1 - j * S;
				const double Dist = FVector2D::Distance(FVector2D(SX, SZ), FVector2D(X, Z));
				if (Dist >= R || !B.Allows(D.SurfaceCodeAt(SX, SZ))) continue;
				// (a smooth dome: flat on top, meeting the ground round it with no edge)
				const double W = 0.5 * (1.0 + FMath::Cos(PI * Dist / R));
				const int32 U = FMath::RoundToInt32(H * W / MPU);
				if (U) Out.FindOrAdd(j * N + i) += U;
			}
	}

	void Ramp(const UOTGCourseData& D, const FOTGGroundBrush& B, const FVector2D& A, const FVector2D& Bp, TMap<int32, int32>& Out)
	{
		const FVector2D Along = Bp - A;
		const double L = Along.Size();
		if (L < D.MetresPerSample) return;
		const FVector2D Dir = Along / L;
		const FVector2D Mid = (A + Bp) / 2;
		int32 I0, I1, J0, J1;
		if (!Window(D, Mid.X, Mid.Y, L / 2 + B.RadiusM, I0, I1, J0, J1)) return;
		const int32 N = D.HeightSamples;
		const double S = D.MetresPerSample, MPU = D.HeightRange / 65535.0;
		const double HA = D.GroundAt(A.X, A.Y), HB = D.GroundAt(Bp.X, Bp.Y);
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++)
			{
				const FVector2D P(D.HeightX0 + i * S, D.HeightZ1 - j * S);
				const double T = FVector2D::DotProduct(P - A, Dir) / L;
				if (T < 0 || T > 1) continue;
				const double W = B.Weight(FMath::Abs(FVector2D::CrossProduct(Dir, P - A)));
				if (W <= 0 || !B.Allows(D.SurfaceCodeAt(P.X, P.Y))) continue;
				const double Want = FMath::Lerp(HA, HB, T) - D.HeightBase;
				const double Cur = D.Heights[j * N + i] * MPU;
				const int32 U = FMath::RoundToInt32((Want - Cur) * W / MPU);
				if (U) Out.FindOrAdd(j * N + i) += U;
			}
	}
}
