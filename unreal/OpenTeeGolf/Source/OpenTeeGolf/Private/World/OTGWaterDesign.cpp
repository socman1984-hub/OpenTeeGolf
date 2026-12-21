// See OTGWaterDesign.h.

#include "World/OTGWaterDesign.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const TCHAR* File = TEXT("water_design.json");
	const TCHAR* PlantKeys[] = { TEXT("lilypads"), TEXT("cattails"), TEXT("reeds") };
}

FString FOTGWaterDesign::PathIn(const FString& Dir) { return FPaths::Combine(Dir, File); }

const TArray<FString>& FOTGWaterDesign::EdgeKeys()
{
	static const TArray<FString> K = { TEXT("mud"), TEXT("grass"), TEXT("sand"), TEXT("stones") };
	return K;
}

const TArray<FString>& FOTGWaterDesign::BottomKeys()
{
	static const TArray<FString> K = { TEXT("silt"), TEXT("mud"), TEXT("gravel"), TEXT("sand") };
	return K;
}

const TArray<FString>& FOTGWaterDesign::TypeKeys()
{
	static const TArray<FString> K = { TEXT("natural"), TEXT("clean"), TEXT("swamp") };
	return K;
}

FString FOTGWaterDesign::TypeLabel(const FString& K)
{
	if (K == TEXT("clean")) return TEXT("Clean pond, nothing growing round it");
	if (K == TEXT("swamp")) return TEXT("Swamp or marsh");
	return TEXT("Natural pond (the game's own)");
}

bool FOTGWaterDesign::HasGround() const
{
	FOTGWaterDesign D = *this;
	D.Type = FOTGWaterDesign().Type;
	D.Ponds.RemoveAll([this](const FOTGPondLook& L) { return L.Edge == Edge && L.Bottom == Bottom; });
	return D != FOTGWaterDesign();
}

FString FOTGWaterDesign::EdgeLabel(const FString& K)
{
	if (K == TEXT("grass")) return TEXT("Grass to the water");
	if (K == TEXT("sand")) return TEXT("Sandy beach");
	if (K == TEXT("stones")) return TEXT("Stones and pebbles");
	return TEXT("Wet mud (the game's own)");
}

FString FOTGWaterDesign::BottomLabel(const FString& K)
{
	if (K == TEXT("mud")) return TEXT("Soft mud");
	if (K == TEXT("gravel")) return TEXT("Gravel and pebbles");
	if (K == TEXT("sand")) return TEXT("Sand");
	return TEXT("Dark silt and stones (the game's own)");
}

const TCHAR* FOTGWaterDesign::PlantKey(EOTGWaterPlant K) { return PlantKeys[FMath::Clamp(int32(K), 0, 2)]; }

FString FOTGWaterDesign::PlantLabel(EOTGWaterPlant K)
{
	switch (K)
	{
	case EOTGWaterPlant::Cattails: return TEXT("Cattails");
	case EOTGWaterPlant::Reeds: return TEXT("Reeds");
	default: return TEXT("Lily pads");
	}
}

bool FOTGWaterDesign::PlantFromKey(const FString& Key, EOTGWaterPlant& Out)
{
	for (int32 k = 0; k < int32(EOTGWaterPlant::Count); k++)
		if (Key == PlantKeys[k]) { Out = EOTGWaterPlant(k); return true; }
	return false;
}

void FOTGWaterDesign::MaterialParams(TArray<TPair<FName, float>>& Out) const
{
	// (build_course.py: each 0 - Bank_Width, Bed_Silt, Bed_Gravel 1, Bank_Grass 0.4 - the game's own look)
	float Width = 1, Grass = 0.4f, BSand = 0, BStones = 0;
	if (Edge == TEXT("grass")) { Width = 0.5f; Grass = 1.f; }
	else if (Edge == TEXT("sand")) { Width = 3.f; Grass = 0.05f; BSand = 1.f; }
	else if (Edge == TEXT("stones")) { Width = 1.8f; Grass = 0.1f; BStones = 1.f; }
	float Silt = 1, Gravel = 1, Stones = 0, Sand = 0;
	if (Bottom == TEXT("mud")) { Silt = 0.35f; Gravel = 0; }
	else if (Bottom == TEXT("gravel")) { Silt = 0.25f; Stones = 1.f; }
	else if (Bottom == TEXT("sand")) { Silt = 0.15f; Gravel = 0.15f; Sand = 1.f; }
	Out = {
		{ TEXT("Bank_Width"), Width }, { TEXT("Bank_Grass"), Grass }, { TEXT("Bank_Sand"), BSand }, { TEXT("Bank_Stones"), BStones },
		{ TEXT("Bed_Silt"), Silt }, { TEXT("Bed_Gravel"), Gravel }, { TEXT("Bed_Stones"), Stones }, { TEXT("Bed_Sand"), Sand } };
}

void FOTGWaterDesign::LookPixel(const FString& InEdge, const FString& InBottom, uint8 Out[4])
{
	// (each a corner of a square: the edge red, green - mud, grass, sand, stones; the bottom blue,
	// 1 - alpha - silt, mud, gravel, sand)
	const int32 E = FMath::Max(0, EdgeKeys().IndexOfByKey(InEdge)), B = FMath::Max(0, BottomKeys().IndexOfByKey(InBottom));
	Out[2] = (E & 1) ? 255 : 0;          // R
	Out[1] = (E & 2) ? 255 : 0;          // G
	Out[0] = (B & 1) ? 255 : 0;          // B
	Out[3] = (B & 2) ? 0 : 255;          // A
}

FOTGWaterDesign FOTGWaterDesign::Load(const FString& Dir)
{
	FOTGWaterDesign Out;
	FString Text;
	if (Dir.IsEmpty() || !FFileHelper::LoadFileToString(Text, *PathIn(Dir))) return Out;
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) return Out;
	FString S;
	if (J->TryGetStringField(TEXT("edge"), S) && EdgeKeys().Contains(S)) Out.Edge = S;
	if (J->TryGetStringField(TEXT("bottom"), S) && BottomKeys().Contains(S)) Out.Bottom = S;
	if (J->TryGetStringField(TEXT("type"), S) && TypeKeys().Contains(S)) Out.Type = S;
	const TArray<TSharedPtr<FJsonValue>>* Plants = nullptr;
	if (J->TryGetArrayField(TEXT("plants"), Plants))
		for (const TSharedPtr<FJsonValue>& V : *Plants)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (!V.IsValid() || !V->TryGetArray(A) || A->Num() < 5) continue;
			FOTGWaterPlant P;
			if (!PlantFromKey((*A)[0]->AsString(), P.Kind)) continue;
			P.X = float((*A)[1]->AsNumber()); P.Z = float((*A)[2]->AsNumber());
			P.Yaw = float((*A)[3]->AsNumber()); P.Scale = FMath::Clamp(float((*A)[4]->AsNumber()), 0.2f, 4.f);
			Out.Plants.Add(P);
		}
	const TArray<TSharedPtr<FJsonValue>>* Ponds = nullptr;
	if (J->TryGetArrayField(TEXT("ponds"), Ponds))
		for (const TSharedPtr<FJsonValue>& V : *Ponds)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (!V.IsValid() || !V->TryGetArray(A) || A->Num() < 4) continue;
			FOTGPondLook P;
			P.X = float((*A)[0]->AsNumber()); P.Z = float((*A)[1]->AsNumber());
			P.Edge = (*A)[2]->AsString(); P.Bottom = (*A)[3]->AsString();
			// (a file from before there were types: the course's)
			P.Type = A->Num() > 4 && TypeKeys().Contains((*A)[4]->AsString()) ? (*A)[4]->AsString() : Out.Type;
			if (EdgeKeys().Contains(P.Edge) && BottomKeys().Contains(P.Bottom)) Out.Ponds.Add(P);
		}
	return Out;
}

bool FOTGWaterDesign::Save(const FString& Dir) const
{
	if (Dir.IsEmpty()) return false;
	const FString Path = PathIn(Dir);
	if (*this == FOTGWaterDesign()) return !IFileManager::Get().FileExists(*Path) || IFileManager::Get().Delete(*Path);
	FString S = TEXT("{\n  \"version\": 1,\n");
	S += TEXT("  \"about\": \"The water as the course designer's Water tab has it: the edge's and the pond bottom's look, the ponds' type (natural, clean, swamp), each plant - kind, x, z (course metres), yaw (degrees), scale - and the ponds looking otherwise - x, z (a point in the pond), edge, bottom, type\",\n");
	S += FString::Printf(TEXT("  \"edge\": \"%s\",\n  \"bottom\": \"%s\",\n  \"type\": \"%s\",\n  \"plants\": ["), *Edge, *Bottom, *Type);
	for (int32 k = 0; k < Plants.Num(); k++)
	{
		const FOTGWaterPlant& P = Plants[k];
		S += FString::Printf(TEXT("%s\n    [\"%s\",%.2f,%.2f,%.0f,%.2f]"), k ? TEXT(",") : TEXT(""), PlantKey(P.Kind), P.X, P.Z, P.Yaw, P.Scale);
	}
	S += Plants.Num() ? TEXT("\n  ],\n  \"ponds\": [") : TEXT("],\n  \"ponds\": [");
	for (int32 k = 0; k < Ponds.Num(); k++)
		S += FString::Printf(TEXT("%s\n    [%.2f,%.2f,\"%s\",\"%s\",\"%s\"]"), k ? TEXT(",") : TEXT(""), Ponds[k].X, Ponds[k].Z, *Ponds[k].Edge, *Ponds[k].Bottom, *Ponds[k].Type);
	S += Ponds.Num() ? TEXT("\n  ]\n}\n") : TEXT("]\n}\n");
	return FFileHelper::SaveStringToFile(S, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
