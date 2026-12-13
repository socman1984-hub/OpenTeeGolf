// See OTGRoughEdits.h.

#include "World/OTGRoughEdits.h"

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
	const TCHAR* File = TEXT("rough_edits.json");
	constexpr uint8 CodeFirstCut = uint8(otg::Surface::FirstCut), CodeRough = uint8(otg::Surface::Rough),
		CodeDeep = uint8(otg::Surface::DeepRough), CodeNative = uint8(otg::Surface::Native);
}

bool otg::rough::IsDeep(uint8 Code)
{
	return Code == CodeDeep || Code == CodeNative;
}

// ------------------------------------------------------------------ the file

FString FOTGRoughEdits::PathIn(const FString& Dir)
{
	return FPaths::Combine(Dir, File);
}

FOTGRoughEdits FOTGRoughEdits::Load(const FString& Dir, const UOTGCourseData& D)
{
	FOTGRoughEdits Out;
	FString Text;
	if (Dir.IsEmpty() || D.SurfaceW <= 0 || D.SurfaceH <= 0 || D.SurfaceRes <= 0 || !FFileHelper::LoadFileToString(Text, *PathIn(Dir))) return Out;
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) return Out;
	const TSharedPtr<FJsonObject>* Grid = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Cells = nullptr;
	if (!J->TryGetObjectField(TEXT("grid"), Grid) || !J->TryGetArrayField(TEXT("cells"), Cells)) return Out;
	const double MinX = (*Grid)->GetNumberField(TEXT("minX")), MaxZ = (*Grid)->GetNumberField(TEXT("maxZ")), Res = (*Grid)->GetNumberField(TEXT("res"));
	if (Res <= 0) return Out;
	// each saved cell found again by where it is (the course exported again may have its surfaces
	// somewhere else, or finer or coarser: a saved cell paints every cell whose middle is in it)
	for (int32 k = 0; k + 2 < Cells->Num(); k += 3)
	{
		const int32 Si = int32((*Cells)[k]->AsNumber()), Sj = int32((*Cells)[k + 1]->AsNumber());
		const uint8 Code = uint8(FMath::Clamp(int32((*Cells)[k + 2]->AsNumber()), 0, 255));
		const double X0 = MinX + Si * Res, X1 = X0 + Res, Z1 = MaxZ - Sj * Res, Z0 = Z1 - Res;
		const int32 I0 = FMath::Max(0, FMath::CeilToInt32((X0 - D.SurfaceMinX) / D.SurfaceRes - 0.5)), I1 = FMath::Min(D.SurfaceW - 1, FMath::CeilToInt32((X1 - D.SurfaceMinX) / D.SurfaceRes - 0.5) - 1);
		const int32 J0 = FMath::Max(0, FMath::CeilToInt32((D.SurfaceMaxZ - Z1) / D.SurfaceRes - 0.5)), J1 = FMath::Min(D.SurfaceH - 1, FMath::CeilToInt32((D.SurfaceMaxZ - Z0) / D.SurfaceRes - 0.5) - 1);
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++) Out.Cells.Add(j * D.SurfaceW + i, Code);
	}
	return Out;
}

bool FOTGRoughEdits::Save(const UOTGCourseData& D) const
{
	if (D.ExportDir.IsEmpty()) return false;
	const FString Path = PathIn(D.ExportDir);
	if (Cells.IsEmpty()) return !IFileManager::Get().FileExists(*Path) || IFileManager::Get().Delete(*Path);
	TArray<int32> Keys;
	Cells.GetKeys(Keys);
	Keys.Sort();
	FString S;
	S.Reserve(Keys.Num() * 14 + 512);
	S += TEXT("{\n  \"version\": 1,\n");
	S += TEXT("  \"about\": \"The deep rough as the course designer's Deep rough tab painted it: each changed play-surface cell i, j (from minX + i * res to minX + (i + 1) * res east, maxZ - j * res down to maxZ - (j + 1) * res north, course metres) and its surface code now (7 rough, 8 deep rough)\",\n");
	S += FString::Printf(TEXT("  \"grid\": { \"w\": %d, \"h\": %d, \"minX\": %.4f, \"maxZ\": %.4f, \"res\": %.4f },\n"), D.SurfaceW, D.SurfaceH, D.SurfaceMinX, D.SurfaceMaxZ, D.SurfaceRes);
	S += TEXT("  \"cells\": [");
	for (int32 k = 0; k < Keys.Num(); k++)
		S += FString::Printf(TEXT("%s%d,%d,%d"), k ? TEXT(",") : TEXT(""), Keys[k] % D.SurfaceW, Keys[k] / D.SurfaceW, int32(Cells[Keys[k]]));
	S += TEXT("]\n}\n");
	return FFileHelper::SaveStringToFile(S, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

// ------------------------------------------------------------------ the brush

void otg::rough::Paint(const UOTGCourseData& D, double X, double Z, double RadiusM, bool bErase, EOTGRoughOver Over, TMap<int32, uint8>& Out)
{
	const int32 W = D.SurfaceW, H = D.SurfaceH;
	if (W <= 0 || H <= 0 || D.Surfaces.Num() != W * H || D.SurfacesBase.Num() != W * H) return;
	const double Res = D.SurfaceRes, R = FMath::Max(0.25, RadiusM);
	const int32 I0 = FMath::Max(0, FMath::FloorToInt32((X - R - D.SurfaceMinX) / Res)), I1 = FMath::Min(W - 1, FMath::CeilToInt32((X + R - D.SurfaceMinX) / Res));
	const int32 J0 = FMath::Max(0, FMath::FloorToInt32((D.SurfaceMaxZ - (Z + R)) / Res)), J1 = FMath::Min(H - 1, FMath::CeilToInt32((D.SurfaceMaxZ - (Z - R)) / Res));
	for (int32 j = J0; j <= J1; j++)
		for (int32 i = I0; i <= I1; i++)
		{
			const double Cx = D.SurfaceMinX + (i + 0.5) * Res, Cz = D.SurfaceMaxZ - (j + 0.5) * Res;
			if (FMath::Square(Cx - X) + FMath::Square(Cz - Z) > R * R) continue;
			const int32 K = j * W + i;
			const uint8 Now = D.Surfaces[K], Was = D.SurfacesBase[K];
			uint8 Want = Now;
			if (!bErase)
			{
				if (Now == CodeRough || (Now == CodeFirstCut && Over == EOTGRoughOver::RoughAndCut)) Want = CodeDeep;
			}
			else if (IsDeep(Now))
				// (painted deep here: back to what the course had - the first cut, the rough; the course's
				// own deep rough or native grass: rough)
				Want = IsDeep(Was) ? CodeRough : Was;
			if (Want != Now) Out.Add(K, Want);
		}
}
