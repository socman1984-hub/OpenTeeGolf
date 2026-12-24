// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "FarcrestBakeLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, FarcrestEditor)

DEFINE_LOG_CATEGORY_STATIC(LogFarcrestBake, Log, All);

namespace FarcrestBake
{
	static const TCHAR* PluginRoot = TEXT("/Farcrest");

	static const TCHAR* BiomeName(EFarcrestBiome Biome)
	{
		switch (Biome)
		{
		case EFarcrestBiome::Alpine: return TEXT("Alpine");
		case EFarcrestBiome::Desert: return TEXT("Desert");
		case EFarcrestBiome::Hills: return TEXT("Hills");
		case EFarcrestBiome::Forest: return TEXT("Forest");
		case EFarcrestBiome::Volcanic: return TEXT("Volcanic");
		default: return TEXT("Arctic");
		}
	}

	template <typename T>
	static T* FindOrCreateAsset(const FString& PackagePath, bool* bOutCreated = nullptr)
	{
		const FString Name = FPackageName::GetLongPackageAssetName(PackagePath);
		T* Existing = LoadObject<T>(nullptr, *(PackagePath + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (bOutCreated) { *bOutCreated = Existing == nullptr; }
		if (Existing != nullptr)
		{
			return Existing;
		}
		UPackage* Package = CreatePackage(*PackagePath);
		Package->FullyLoad();
		T* Created = NewObject<T>(Package, *Name, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Created);
		return Created;
	}

	static bool Save(UObject* Asset)
	{
		if (Asset == nullptr)
		{
			return false;
		}
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString FileName = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bOk = UPackage::SavePackage(Package, Asset, *FileName, Args);
		if (!bOk)
		{
			UE_LOG(LogFarcrestBake, Error, TEXT("Could not save %s"), *FileName);
		}
		return bOk;
	}

	static UTexture2D* MakeTexture(const FString& PackagePath, int32 Size, const TArray<FColor>& Pixels, TextureCompressionSettings Compression,
		TextureGroup Group, TextureAddress Address)
	{
		UTexture2D* Texture = FindOrCreateAsset<UTexture2D>(PackagePath);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
		Texture->CompressionSettings = Compression;
		Texture->SRGB = false;
		Texture->LODGroup = Group;
		Texture->MipGenSettings = TMGS_FromTextureGroup;
		Texture->AddressX = Address;
		Texture->AddressY = Address;
		Texture->PostEditChange();
		return Texture;
	}

	static float SampleBilinear(const TArray<float>& Values, int32 N, float X, float Y)
	{
		X = FMath::Clamp(X, 0.0f, static_cast<float>(N - 1));
		Y = FMath::Clamp(Y, 0.0f, static_cast<float>(N - 1));
		const int32 IX = FMath::Min(N - 2, FMath::FloorToInt32(X));
		const int32 IY = FMath::Min(N - 2, FMath::FloorToInt32(Y));
		const float U = X - static_cast<float>(IX), V = Y - static_cast<float>(IY);
		const int32 I = IY * N + IX;
		return FMath::Lerp(FMath::Lerp(Values[I], Values[I + 1], U), FMath::Lerp(Values[I + N], Values[I + N + 1], U), V);
	}

	struct FMeshBuilder
	{
		FMeshDescription Description;
		TVertexAttributesRef<FVector3f> Positions;
		TVertexInstanceAttributesRef<FVector3f> Normals;
		TVertexInstanceAttributesRef<FVector3f> Tangents;
		TVertexInstanceAttributesRef<float> Signs;
		TVertexInstanceAttributesRef<FVector2f> UVs;
		FPolygonGroupID Group;

		explicit FMeshBuilder(FName Slot)
		{
			FStaticMeshAttributes Attributes(Description);
			Attributes.Register();
			Positions = Attributes.GetVertexPositions();
			Normals = Attributes.GetVertexInstanceNormals();
			Tangents = Attributes.GetVertexInstanceTangents();
			Signs = Attributes.GetVertexInstanceBinormalSigns();
			UVs = Attributes.GetVertexInstanceUVs();
			UVs.SetNumChannels(1);
			Group = Description.CreatePolygonGroup();
			Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
		}

		FVertexInstanceID Add(const FVector3f& Position, const FVector3f& Normal, const FVector2f& UV)
		{
			const FVertexID Vertex = Description.CreateVertex();
			Positions[Vertex] = Position;
			const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertex);
			Normals[Instance] = Normal;
			Tangents[Instance] = FVector3f(1.0f, 0.0f, 0.0f);
			Signs[Instance] = 1.0f;
			UVs.Set(Instance, 0, UV);
			return Instance;
		}

		/** A, B, C with (B - A) x (C - A) pointing out of the front face. */
		void Triangle(FVertexInstanceID A, FVertexInstanceID B, FVertexInstanceID C)
		{
			Description.CreateTriangle(Group, { A, C, B });
		}
	};

	static void FinishMesh(UStaticMesh* Mesh, FMeshDescription&& Description, UMaterialInterface* Material, const FFarcrestBakeSettings& Settings)
	{
		Mesh->PreEditChange(nullptr);
		const int32 NumLods = 1 + FMath::Clamp(Settings.ExtraLods, 0, 4);
		Mesh->SetNumSourceModels(NumLods);
		Mesh->SetAutoComputeLODScreenSize(false);
		const float ScreenSizes[5] = { 1.0f, 0.6f, 0.3f, 0.15f, 0.07f };
		for (int32 Lod = 0; Lod < NumLods; ++Lod)
		{
			FStaticMeshSourceModel& Source = Mesh->GetSourceModel(Lod);
			Source.BuildSettings.bRecomputeNormals = false;
			Source.BuildSettings.bRecomputeTangents = false;
			Source.BuildSettings.bUseMikkTSpace = false;
			Source.BuildSettings.bGenerateLightmapUVs = false;
			Source.BuildSettings.bRemoveDegenerates = true;
			Source.BuildSettings.bUseFullPrecisionUVs = true;
			Source.ScreenSize = FPerPlatformFloat(ScreenSizes[Lod]);
			// With Nanite the reduction of the extra LODs is relative to the fallback mesh, otherwise to the source mesh.
			const float Percent = (Settings.bEnableNanite ? 1.0f : Settings.Lod0Percent) * FMath::Pow(0.25f, static_cast<float>(Lod));
			if (Lod > 0 || !Settings.bEnableNanite)
			{
				Source.ReductionSettings.PercentTriangles = FMath::Clamp(Percent, 0.0005f, 1.0f);
				Source.ReductionSettings.TerminationCriterion = EStaticMeshReductionTerimationCriterion::Triangles;
			}
		}
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		Mesh->CommitMeshDescription(0);

		Mesh->GetStaticMaterials().Reset();
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Mountain"), TEXT("Mountain")));

		FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
		Nanite.bEnabled = Settings.bEnableNanite;
		Nanite.FallbackTarget = ENaniteFallbackTarget::PercentTriangles;
		Nanite.FallbackPercentTriangles = Settings.Lod0Percent;
		Mesh->SetNaniteSettings(Nanite);

		Mesh->bGenerateMeshDistanceField = false;
		Mesh->SetLightMapResolution(4);
		Mesh->CreateBodySetup();
		if (UBodySetup* Body = Mesh->GetBodySetup())
		{
			Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
			Body->AggGeom.EmptyElements();
		}
		Mesh->SetImportVersion(EImportStaticMeshVersion::LastVersion);
		Mesh->PostEditChange();
		FStaticMeshCompilingManager::Get().FinishCompilation({ Mesh });
	}

	// ---------------------------------------------------------------------------------------------
	// Master material

	static const TCHAR* SurfaceCode = TEXT(R"HLSL(
float flow = Mask.r;
float dep = Mask.g;
float ao = Mask.b;
float grain = DetA.b;
float blotchN = DetA.a;
float grainF = DetB.b;
float blotchF = DetB.a;
float micro = (DetC.b - 0.5) * 2.0 * MicroStrength;

float3 n = N;
n.xy *= NormalStrength;
n.x *= 1.0 + Pic2;
n.y *= 1.0 + Pic3;
n = normalize(n);
float alt = (WPos.z - BaseAltitude) * 0.01;
// Near the base everything fades to what flat ground would look like, so the foot merges with a ground plane using the same material.
float foot = smoothstep(0.0, max(GroundBlendHeight, 1.0), alt);
flow *= foot;
dep *= foot;
ao = lerp(1.0, ao, foot);
float flatness = lerp(1.0, n.z, foot);
float wob = (blotchF - 0.5) * 2.0;
float wob2 = (blotchN - 0.5) * 2.0;
float h = alt + wob * NoiseHeight;

float3 col = lerp(RockColorA.rgb, RockColorB.rgb, saturate(0.5 + wob * 0.8 + (grain - 0.5) * 0.7));
float sphase = alt * StrataScale * 0.00628 + wob * 1.2;
float band = 0.5 + 0.5 * sin(sphase + 2.2 * sin(sphase * 0.37 + 1.3));
band = smoothstep(0.3, 0.7, band);
col = lerp(col, StrataColor.rgb, StrataAmount * band);
col *= lerp(1.0, 0.72, saturate(flow * GullyDarkening));

float scree = saturate(dep * ScreeAmount) * smoothstep(0.45, 0.72, flatness);
col = lerp(col, ScreeColor.rgb * (0.85 + 0.3 * grain), scree);

float grass = smoothstep(GrassLine + VegetationFade, GrassLine - VegetationFade, h + wob2 * 60.0)
	* smoothstep(GrassMinFlatness - 0.07, GrassMinFlatness + 0.07, flatness) * GrassAmount;
grass = saturate(grass);
col = lerp(col, GrassColor.rgb * (0.8 + 0.4 * blotchN) * (0.88 + 0.24 * grain) * lerp(0.84, 1.14, blotchF) * (1.0 + 0.3 * micro), grass);

float forest = smoothstep(TreeLine + VegetationFade, TreeLine - VegetationFade, h - flow * 100.0 + wob2 * 90.0)
	* smoothstep(ForestMinFlatness - 0.06, ForestMinFlatness + 0.06, flatness);
forest *= saturate((blotchF * 0.55 + grainF * 0.3 + blotchN * 0.15 + flow * 0.3 - (1.0 - lerp(GroundForestAmount, ForestAmount, foot))) * 6.0);
forest = saturate(forest);
float3 forestCol = lerp(ForestColor.rgb, ForestColorB.rgb, smoothstep(0.35, 0.7, blotchN * 0.6 + grainF * 0.4));
col = lerp(col, forestCol * (0.65 + 0.7 * grain) * (1.0 + 0.25 * micro), forest);

float cover = saturate(SnowCover);
float snowLine = SnowLine + Pic0 - cover * SnowCoverRange;
float snow = smoothstep(snowLine - SnowFade, snowLine + SnowFade, h + (dep + flow) * SnowGullyBias - (1.0 - flatness) * SnowSlopeBias);
snow *= smoothstep(SnowMinFlatness - 0.1, SnowMinFlatness + 0.1, flatness + (grain - 0.5) * 0.12 + cover * 0.15);
col = lerp(col, SnowColor.rgb * (0.93 + 0.07 * grainF), snow);

float wet = saturate(Wetness) * (1.0 - snow);
col *= lerp(1.0, 0.62, wet);
col *= lerp(1.0, ao, AOStrength);
col *= 1.0 + Pic1;

float veg = saturate(grass + forest);
float rough = lerp(RockRoughness, VegRoughness, veg);
rough = lerp(rough, SnowRoughness, snow);
rough = lerp(rough, 0.25, wet * 0.8);

float2 dA = DetA.rg * 2.0 - 1.0;
float2 dB = DetB.rg * 2.0 - 1.0;
float2 det = (dA + dB * 0.7) * DetailStrength * (1.0 - snow * 0.75) * (1.0 - veg * 0.6);
det += dA * CanopyBump * forest;
det += (DetC.rg * 2.0 - 1.0) * MicroStrength * 0.3 * (1.0 - snow);
OutNormal = normalize(float3(n.xy + det, n.z));

float lava = LavaAmount * smoothstep(0.5, 0.85, flow) * smoothstep(0.35, 0.6, blotchF) * (1.0 - snow);
OutEmissive = LavaColor.rgb * lava;
OutRoughness = rough;
OutAO = lerp(1.0, ao, 0.85);
return col;
)HLSL");

	struct FScalarDef { const TCHAR* Name; float Value; const TCHAR* Group; };
	struct FVectorDef { const TCHAR* Name; FLinearColor Value; };

	static const FScalarDef ScalarDefs[] = {
		{ TEXT("BaseAltitude"), 0.0f, TEXT("01 General") },
		{ TEXT("NormalStrength"), 1.0f, TEXT("01 General") },
		{ TEXT("AOStrength"), 0.5f, TEXT("01 General") },
		{ TEXT("NoiseHeight"), 180.0f, TEXT("01 General") },
		{ TEXT("DetailStrength"), 0.3f, TEXT("01 General") },
		{ TEXT("GroundBlendHeight"), 70.0f, TEXT("01 General") },
		{ TEXT("MicroStrength"), 0.0f, TEXT("01 General") },
		{ TEXT("GullyDarkening"), 0.6f, TEXT("04 Rock") },
		{ TEXT("SnowLine"), 1300.0f, TEXT("02 Snow") },
		{ TEXT("SnowFade"), 220.0f, TEXT("02 Snow") },
		{ TEXT("SnowMinFlatness"), 0.5f, TEXT("02 Snow") },
		{ TEXT("SnowGullyBias"), 140.0f, TEXT("02 Snow") },
		{ TEXT("SnowSlopeBias"), 260.0f, TEXT("02 Snow") },
		{ TEXT("SnowCoverRange"), 2500.0f, TEXT("02 Snow") },
		{ TEXT("SnowRoughness"), 0.6f, TEXT("02 Snow") },
		{ TEXT("TreeLine"), 900.0f, TEXT("03 Vegetation") },
		{ TEXT("GrassLine"), 1200.0f, TEXT("03 Vegetation") },
		{ TEXT("VegetationFade"), 140.0f, TEXT("03 Vegetation") },
		{ TEXT("ForestMinFlatness"), 0.60f, TEXT("03 Vegetation") },
		{ TEXT("GrassMinFlatness"), 0.55f, TEXT("03 Vegetation") },
		{ TEXT("ForestAmount"), 0.85f, TEXT("03 Vegetation") },
		{ TEXT("GroundForestAmount"), 0.38f, TEXT("03 Vegetation") },
		{ TEXT("GrassAmount"), 1.0f, TEXT("03 Vegetation") },
		{ TEXT("CanopyBump"), 0.45f, TEXT("03 Vegetation") },
		{ TEXT("VegRoughness"), 0.9f, TEXT("03 Vegetation") },
		{ TEXT("ScreeAmount"), 1.6f, TEXT("04 Rock") },
		{ TEXT("StrataAmount"), 0.15f, TEXT("04 Rock") },
		{ TEXT("StrataScale"), 7.0f, TEXT("04 Rock") },
		{ TEXT("RockRoughness"), 0.85f, TEXT("04 Rock") },
		{ TEXT("LavaAmount"), 0.0f, TEXT("05 Lava") },
	};

	static const FVectorDef VectorDefs[] = {
		{ TEXT("RockColorA"), FLinearColor(0.085f, 0.082f, 0.08f) },
		{ TEXT("RockColorB"), FLinearColor(0.20f, 0.19f, 0.18f) },
		{ TEXT("StrataColor"), FLinearColor(0.16f, 0.14f, 0.125f) },
		{ TEXT("ScreeColor"), FLinearColor(0.21f, 0.195f, 0.175f) },
		{ TEXT("GrassColor"), FLinearColor(0.12f, 0.16f, 0.055f) },
		{ TEXT("ForestColor"), FLinearColor(0.035f, 0.07f, 0.028f) },
		{ TEXT("ForestColorB"), FLinearColor(0.06f, 0.10f, 0.032f) },
		{ TEXT("SnowColor"), FLinearColor(0.86f, 0.88f, 0.92f) },
		{ TEXT("LavaColor"), FLinearColor(30.0f, 6.0f, 0.8f) },
	};

	struct FBiomeLook
	{
		EFarcrestBiome Biome;
		TMap<FName, float> Scalars;
		TMap<FName, FLinearColor> Vectors;
	};

	static TArray<FBiomeLook> MakeBiomeLooks()
	{
		TArray<FBiomeLook> Looks;
		{
			FBiomeLook& L = Looks.AddDefaulted_GetRef();
			L.Biome = EFarcrestBiome::Alpine;
		}
		{
			FBiomeLook& L = Looks.AddDefaulted_GetRef();
			L.Biome = EFarcrestBiome::Desert;
			L.Scalars = { { TEXT("SnowLine"), 9000.0f }, { TEXT("TreeLine"), -9000.0f }, { TEXT("GrassLine"), 60.0f }, { TEXT("GrassAmount"), 0.35f },
				{ TEXT("VegetationFade"), 60.0f }, { TEXT("StrataAmount"), 0.55f }, { TEXT("StrataScale"), 22.0f }, { TEXT("ScreeAmount"), 2.2f },
				{ TEXT("NoiseHeight"), 25.0f }, { TEXT("RockRoughness"), 0.8f }, { TEXT("SnowCoverRange"), 9200.0f }, { TEXT("AOStrength"), 0.45f } };
			L.Vectors = { { TEXT("RockColorA"), FLinearColor(0.34f, 0.15f, 0.075f) }, { TEXT("RockColorB"), FLinearColor(0.50f, 0.26f, 0.13f) },
				{ TEXT("StrataColor"), FLinearColor(0.62f, 0.42f, 0.28f) }, { TEXT("ScreeColor"), FLinearColor(0.48f, 0.29f, 0.17f) },
				{ TEXT("GrassColor"), FLinearColor(0.30f, 0.27f, 0.13f) } };
		}
		{
			FBiomeLook& L = Looks.AddDefaulted_GetRef();
			L.Biome = EFarcrestBiome::Hills;
			L.Scalars = { { TEXT("SnowLine"), 4000.0f }, { TEXT("TreeLine"), 260.0f }, { TEXT("GrassLine"), 4000.0f }, { TEXT("ForestAmount"), 0.5f },
				{ TEXT("ForestMinFlatness"), 0.55f }, { TEXT("GrassMinFlatness"), 0.4f }, { TEXT("NoiseHeight"), 160.0f }, { TEXT("VegetationFade"), 110.0f },
				{ TEXT("SnowCoverRange"), 4200.0f }, { TEXT("ScreeAmount"), 0.4f }, { TEXT("AOStrength"), 0.4f } };
			L.Vectors = { { TEXT("RockColorA"), FLinearColor(0.2f, 0.19f, 0.17f) }, { TEXT("RockColorB"), FLinearColor(0.3f, 0.28f, 0.25f) },
				{ TEXT("ScreeColor"), FLinearColor(0.25f, 0.22f, 0.17f) }, { TEXT("GrassColor"), FLinearColor(0.13f, 0.19f, 0.05f) },
				{ TEXT("ForestColor"), FLinearColor(0.035f, 0.065f, 0.025f) } };
		}
		{
			FBiomeLook& L = Looks.AddDefaulted_GetRef();
			L.Biome = EFarcrestBiome::Forest;
			L.Scalars = { { TEXT("SnowLine"), 2600.0f }, { TEXT("TreeLine"), 1500.0f }, { TEXT("GrassLine"), 2000.0f }, { TEXT("ForestAmount"), 1.0f },
				{ TEXT("ForestMinFlatness"), 0.40f }, { TEXT("GrassMinFlatness"), 0.45f }, { TEXT("VegetationFade"), 200.0f },
				{ TEXT("SnowCoverRange"), 2800.0f }, { TEXT("ScreeAmount"), 0.8f }, { TEXT("CanopyBump"), 0.6f } };
			L.Vectors = { { TEXT("RockColorA"), FLinearColor(0.16f, 0.15f, 0.14f) }, { TEXT("RockColorB"), FLinearColor(0.26f, 0.25f, 0.23f) },
				{ TEXT("ScreeColor"), FLinearColor(0.24f, 0.22f, 0.19f) }, { TEXT("GrassColor"), FLinearColor(0.12f, 0.18f, 0.05f) },
				{ TEXT("ForestColor"), FLinearColor(0.04f, 0.085f, 0.028f) }, { TEXT("ForestColorB"), FLinearColor(0.075f, 0.125f, 0.035f) } };
		}
		{
			FBiomeLook& L = Looks.AddDefaulted_GetRef();
			L.Biome = EFarcrestBiome::Volcanic;
			L.Scalars = { { TEXT("SnowLine"), 2000.0f }, { TEXT("SnowFade"), 220.0f }, { TEXT("TreeLine"), 380.0f }, { TEXT("GrassLine"), 800.0f },
				{ TEXT("StrataAmount"), 0.04f }, { TEXT("ForestAmount"), 0.7f }, { TEXT("ScreeAmount"), 1.2f }, { TEXT("LavaAmount"), 0.0f },
				{ TEXT("RockRoughness"), 0.75f } };
			L.Vectors = { { TEXT("RockColorA"), FLinearColor(0.04f, 0.038f, 0.038f) }, { TEXT("RockColorB"), FLinearColor(0.11f, 0.08f, 0.065f) },
				{ TEXT("StrataColor"), FLinearColor(0.14f, 0.07f, 0.05f) }, { TEXT("ScreeColor"), FLinearColor(0.09f, 0.082f, 0.078f) },
				{ TEXT("GrassColor"), FLinearColor(0.10f, 0.14f, 0.05f) } };
		}
		{
			FBiomeLook& L = Looks.AddDefaulted_GetRef();
			L.Biome = EFarcrestBiome::Arctic;
			L.Scalars = { { TEXT("SnowLine"), -600.0f }, { TEXT("SnowMinFlatness"), 0.42f }, { TEXT("TreeLine"), -9000.0f }, { TEXT("GrassLine"), -9000.0f },
				{ TEXT("SnowSlopeBias"), 100.0f }, { TEXT("SnowRoughness"), 0.5f }, { TEXT("AOStrength"), 0.35f } };
			L.Vectors = { { TEXT("RockColorA"), FLinearColor(0.09f, 0.09f, 0.10f) }, { TEXT("RockColorB"), FLinearColor(0.19f, 0.19f, 0.20f) },
				{ TEXT("ScreeColor"), FLinearColor(0.24f, 0.24f, 0.25f) }, { TEXT("SnowColor"), FLinearColor(0.84f, 0.88f, 0.94f) } };
		}
		return Looks;
	}

	static FString MaterialPath(const FString& Name)
	{
		return FString(PluginRoot) + TEXT("/Materials/") + Name;
	}

	static UTexture2D* BuildDetailTexture()
	{
		const int32 Size = 512;
		TArray<float> Height;
		Height.SetNumUninitialized(Size * Size);
		auto Ridged = [](float X, float Y, uint32 Seed)
		{
			float Sum = 0.0f, Amp = 0.5f, Norm = 0.0f;
			int32 Period = 6;
			for (int32 Octave = 0; Octave < 6; ++Octave)
			{
				const float V = 1.0f - FMath::Abs(Farcrest::PeriodicNoise(X * static_cast<float>(Period), Y * static_cast<float>(Period), Period, Seed + Octave));
				Sum += V * V * Amp;
				Norm += Amp;
				Amp *= 0.55f;
				Period *= 2;
			}
			return Sum / Norm;
		};
		auto Fbm = [](float X, float Y, int32 Period, int32 Octaves, uint32 Seed)
		{
			float Sum = 0.0f, Amp = 0.5f, Norm = 0.0f;
			for (int32 Octave = 0; Octave < Octaves; ++Octave)
			{
				Sum += Amp * Farcrest::PeriodicNoise(X * static_cast<float>(Period), Y * static_cast<float>(Period), Period, Seed + Octave * 17);
				Norm += Amp;
				Amp *= 0.5f;
				Period *= 2;
			}
			return Sum / Norm;
		};
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				Height[Y * Size + X] = Ridged(static_cast<float>(X) / Size, static_cast<float>(Y) / Size, 901u);
			}
		}
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Size * Size);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float U = static_cast<float>(X) / Size, V = static_cast<float>(Y) / Size;
				const float DX = Height[Y * Size + ((X + 1) % Size)] - Height[Y * Size + ((X + Size - 1) % Size)];
				const float DY = Height[((Y + 1) % Size) * Size + X] - Height[((Y + Size - 1) % Size) * Size + X];
				const FVector3f Normal = FVector3f(-DX * 9.0f, -DY * 9.0f, 1.0f).GetSafeNormal();
				const float Grain = FMath::Clamp(0.5f + 0.9f * Fbm(U, V, 24, 4, 77u), 0.0f, 1.0f);
				const float Blotch = FMath::Clamp(0.5f + 1.1f * Fbm(U, V, 3, 5, 191u), 0.0f, 1.0f);
				Pixels[Y * Size + X] = FColor(
					static_cast<uint8>(FMath::Clamp(Normal.X * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f),
					static_cast<uint8>(FMath::Clamp(Normal.Y * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f),
					static_cast<uint8>(Grain * 255.0f),
					static_cast<uint8>(Blotch * 255.0f));
			}
		}
		return MakeTexture(FString(PluginRoot) + TEXT("/Textures/T_FC_Detail"), Size, Pixels, TC_BC7, TEXTUREGROUP_World, TA_Wrap);
	}

	static UMaterial* BuildMasterMaterial(UTexture2D* Detail, UTexture2D* NeutralMask, UMaterialParameterCollection* Collection)
	{
		bool bCreated = false;
		UMaterial* Material = FindOrCreateAsset<UMaterial>(MaterialPath(TEXT("M_FC_Mountain")), &bCreated);
		if (!bCreated)
		{
			// Rebuilding a saved material graph in place is not reliable; delete the asset file to regenerate it.
			UE_LOG(LogFarcrestBake, Display, TEXT("M_FC_Mountain exists, keeping it."));
			return Material;
		}

		auto Add = [Material](UClass* Class, int32 X, int32 Y)
		{
			return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y);
		};

		UMaterialExpressionCustom* Surface = Cast<UMaterialExpressionCustom>(Add(UMaterialExpressionCustom::StaticClass(), -400, 0));
		Surface->Description = TEXT("FarcrestSurface");
		Surface->Code = SurfaceCode;
		Surface->OutputType = CMOT_Float3;
		Surface->Inputs.Reset();
		Surface->AdditionalOutputs.Reset();
		auto AddOutput = [Surface](const TCHAR* Name, ECustomMaterialOutputType Type)
		{
			FCustomOutput Output;
			Output.OutputName = Name;
			Output.OutputType = Type;
			Surface->AdditionalOutputs.Add(Output);
		};
		AddOutput(TEXT("OutNormal"), CMOT_Float3);
		AddOutput(TEXT("OutRoughness"), CMOT_Float1);
		AddOutput(TEXT("OutAO"), CMOT_Float1);
		AddOutput(TEXT("OutEmissive"), CMOT_Float3);

		int32 Row = 0;
		auto Wire = [Surface](const TCHAR* Name, UMaterialExpression* From, int32 OutputIndex)
		{
			FCustomInput Input;
			Input.InputName = Name;
			Input.Input.Connect(OutputIndex, From);
			Surface->Inputs.Add(Input);
		};

		// Baked maps on UV0.
		UMaterialExpressionTextureSampleParameter2D* NormalMap = Cast<UMaterialExpressionTextureSampleParameter2D>(Add(UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1300, -700));
		NormalMap->ParameterName = TEXT("NormalMap");
		NormalMap->Group = TEXT("00 Maps");
		NormalMap->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"));
		NormalMap->SamplerType = SAMPLERTYPE_Normal;
		NormalMap->SamplerSource = SSM_Clamp_WorldGroupSettings;
		Wire(TEXT("N"), NormalMap, 0);

		UMaterialExpressionTextureSampleParameter2D* MaskMap = Cast<UMaterialExpressionTextureSampleParameter2D>(Add(UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1300, -450));
		MaskMap->ParameterName = TEXT("MaskMap");
		MaskMap->Group = TEXT("00 Maps");
		MaskMap->Texture = NeutralMask;
		MaskMap->SamplerType = SAMPLERTYPE_LinearColor;
		MaskMap->SamplerSource = SSM_Clamp_WorldGroupSettings;
		Wire(TEXT("Mask"), MaskMap, 0);

		// World-space detail at two scales.
		UMaterialExpressionWorldPosition* WorldPos = Cast<UMaterialExpressionWorldPosition>(Add(UMaterialExpressionWorldPosition::StaticClass(), -2100, -100));
		auto DetailSample = [&](const TCHAR* SizeName, float SizeMeters, const TCHAR* InputName, int32 Y)
		{
			UMaterialExpressionScalarParameter* SizeParam = Cast<UMaterialExpressionScalarParameter>(Add(UMaterialExpressionScalarParameter::StaticClass(), -2100, Y + 120));
			SizeParam->ParameterName = SizeName;
			SizeParam->DefaultValue = SizeMeters;
			SizeParam->Group = TEXT("01 General");
			UMaterialExpressionCustom* UV = Cast<UMaterialExpressionCustom>(Add(UMaterialExpressionCustom::StaticClass(), -1800, Y));
			UV->Description = TEXT("DetailUV");
			UV->Code = TEXT("return WP.xy / (max(Size, 1.0) * 100.0);");
			UV->OutputType = CMOT_Float2;
			UV->Inputs.Reset();
			FCustomInput A; A.InputName = TEXT("WP"); A.Input.Connect(0, WorldPos); UV->Inputs.Add(A);
			FCustomInput B; B.InputName = TEXT("Size"); B.Input.Connect(0, SizeParam); UV->Inputs.Add(B);
			UMaterialExpressionTextureSampleParameter2D* Sample = Cast<UMaterialExpressionTextureSampleParameter2D>(Add(UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1300, Y));
			Sample->ParameterName = TEXT("DetailMap");
			Sample->Group = TEXT("00 Maps");
			Sample->Texture = Detail;
			Sample->SamplerType = SAMPLERTYPE_LinearColor;
			Sample->SamplerSource = SSM_Wrap_WorldGroupSettings;
			Sample->Coordinates.Connect(0, UV);
			// RGBA output.
			Wire(InputName, Sample, 5);
		};
		DetailSample(TEXT("DetailSizeNear"), 350.0f, TEXT("DetA"), -200);
		DetailSample(TEXT("DetailSizeFar"), 2300.0f, TEXT("DetB"), 60);
		// Fine detail for surfaces seen up close (ground); MicroStrength is 0 on mountains.
		DetailSample(TEXT("DetailSizeMicro"), 7.0f, TEXT("DetC"), -1000);
		Wire(TEXT("WPos"), WorldPos, 0);

		for (int32 Index = 0; Index < 4; ++Index)
		{
			UMaterialExpressionPerInstanceCustomData* Data = Cast<UMaterialExpressionPerInstanceCustomData>(Add(UMaterialExpressionPerInstanceCustomData::StaticClass(), -1300, 350 + Index * 90));
			Data->DataIndex = Index;
			Data->ConstDefaultValue = 0.0f;
			Wire(*FString::Printf(TEXT("Pic%d"), Index), Data, 0);
		}

		const TCHAR* WeatherNames[2] = { TEXT("SnowCover"), TEXT("Wetness") };
		for (int32 Index = 0; Index < 2; ++Index)
		{
			UMaterialExpressionCollectionParameter* Param = Cast<UMaterialExpressionCollectionParameter>(Add(UMaterialExpressionCollectionParameter::StaticClass(), -1300, 750 + Index * 90));
			Param->Collection = Collection;
			Param->ParameterName = WeatherNames[Index];
			Param->ParameterId = Collection->GetParameterId(WeatherNames[Index]);
			Wire(WeatherNames[Index], Param, 0);
		}

		Row = 0;
		for (const FVectorDef& Def : VectorDefs)
		{
			UMaterialExpressionVectorParameter* Param = Cast<UMaterialExpressionVectorParameter>(Add(UMaterialExpressionVectorParameter::StaticClass(), -900, 1000 + Row * 200));
			Param->ParameterName = Def.Name;
			Param->DefaultValue = Def.Value;
			Param->Group = TEXT("06 Colours");
			Wire(Def.Name, Param, 0);
			++Row;
		}
		Row = 0;
		for (const FScalarDef& Def : ScalarDefs)
		{
			UMaterialExpressionScalarParameter* Param = Cast<UMaterialExpressionScalarParameter>(Add(UMaterialExpressionScalarParameter::StaticClass(), -650, 1000 + Row * 90));
			Param->ParameterName = Def.Name;
			Param->DefaultValue = Def.Value;
			Param->Group = Def.Group;
			Wire(Def.Name, Param, 0);
			++Row;
		}
		Surface->RebuildOutputs();

		UMaterialExpressionScalarParameter* Specular = Cast<UMaterialExpressionScalarParameter>(Add(UMaterialExpressionScalarParameter::StaticClass(), -400, 500));
		Specular->ParameterName = TEXT("Specular");
		Specular->DefaultValue = 0.3f;
		Specular->Group = TEXT("01 General");

		UMaterialEditingLibrary::ConnectMaterialProperty(Surface, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Surface, TEXT("OutNormal"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(Surface, TEXT("OutRoughness"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Surface, TEXT("OutAO"), MP_AmbientOcclusion);
		UMaterialEditingLibrary::ConnectMaterialProperty(Surface, TEXT("OutEmissive"), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Specular, TEXT(""), MP_Specular);

		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_Nanite, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes, bRecompile);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		Save(Material);
		return Material;
	}

	static void ApplyLook(UMaterialInstanceConstant* Instance, const FBiomeLook& Look)
	{
		for (const TPair<FName, float>& Pair : Look.Scalars)
		{
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Pair.Key), Pair.Value);
		}
		for (const TPair<FName, FLinearColor>& Pair : Look.Vectors)
		{
			Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Pair.Key), Pair.Value);
		}
	}
}

UMaterialInterface* UFarcrestBakeLibrary::BiomeMaterial(EFarcrestBiome Biome)
{
	const FString Path = FarcrestBake::MaterialPath(FString::Printf(TEXT("MI_FC_%s"), FarcrestBake::BiomeName(Biome)));
	return LoadObject<UMaterialInterface>(nullptr, *(Path + TEXT(".") + FPackageName::GetLongPackageAssetName(Path)));
}

bool UFarcrestBakeLibrary::SaveAsset(UObject* Asset)
{
	return FarcrestBake::Save(Asset);
}

bool UFarcrestBakeLibrary::BuildSharedAssets()
{
	using namespace FarcrestBake;

	UTexture2D* Detail = BuildDetailTexture();
	Save(Detail);

	TArray<FColor> Neutral;
	Neutral.Init(FColor(0, 0, 255, 255), 16);
	UTexture2D* NeutralMask = MakeTexture(FString(PluginRoot) + TEXT("/Textures/T_FC_Neutral_M"), 4, Neutral, TC_BC7, TEXTUREGROUP_World, TA_Clamp);
	Save(NeutralMask);

	bool bCollectionCreated = false;
	UMaterialParameterCollection* Collection = FindOrCreateAsset<UMaterialParameterCollection>(MaterialPath(TEXT("MPC_Farcrest")), &bCollectionCreated);
	if (bCollectionCreated)
	{
		for (const TCHAR* Name : { TEXT("SnowCover"), TEXT("Wetness") })
		{
			FCollectionScalarParameter Param;
			Param.ParameterName = Name;
			Param.DefaultValue = 0.0f;
			Param.Id = FGuid::NewGuid();
			Collection->ScalarParameters.Add(Param);
		}
		Collection->PostEditChange();
		Save(Collection);
	}

	UMaterial* Master = BuildMasterMaterial(Detail, NeutralMask, Collection);
	if (Master == nullptr)
	{
		return false;
	}

	for (const FBiomeLook& Look : MakeBiomeLooks())
	{
		const FString Name = FString::Printf(TEXT("MI_FC_%s"), BiomeName(Look.Biome));
		UMaterialInstanceConstant* Instance = FindOrCreateAsset<UMaterialInstanceConstant>(MaterialPath(Name));
		Instance->PreEditChange(nullptr);
		Instance->SetParentEditorOnly(Master);
		Instance->ClearParameterValuesEditorOnly();
		ApplyLook(Instance, Look);
		Instance->PostEditChange();
		Save(Instance);

		// Matching ground for horizon planes and demo floors: same colours, no baked maps.
		const FString GroundName = FString::Printf(TEXT("MI_FC_%s_Ground"), BiomeName(Look.Biome));
		UMaterialInstanceConstant* Ground = FindOrCreateAsset<UMaterialInstanceConstant>(MaterialPath(GroundName));
		Ground->PreEditChange(nullptr);
		Ground->SetParentEditorOnly(Instance);
		Ground->ClearParameterValuesEditorOnly();
		Ground->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("DetailStrength")), 0.12f);
		Ground->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("CanopyBump")), 0.2f);
		Ground->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("DetailSizeNear")), 60.0f);
		Ground->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("DetailSizeFar")), 2600.0f);
		Ground->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MicroStrength")), 1.0f);
		Ground->PostEditChange();
		Save(Ground);
	}
	return true;
}

UFarcrestMountainSet* UFarcrestBakeLibrary::GetOrCreateMountainSet(const FString& PackagePath, bool bClear)
{
	UFarcrestMountainSet* Set = FarcrestBake::FindOrCreateAsset<UFarcrestMountainSet>(PackagePath);
	if (Set != nullptr && bClear)
	{
		Set->Mountains.Reset();
	}
	return Set;
}

void UFarcrestBakeLibrary::AppendMountainSet(UFarcrestMountainSet* Target, const UFarcrestMountainSet* Source)
{
	if (Target != nullptr && Source != nullptr)
	{
		Target->Mountains.Append(Source->Mountains);
		Target->MarkPackageDirty();
	}
}

UStaticMesh* UFarcrestBakeLibrary::BakeMountain(const FFarcrestMountainParams& InParams, const FString& ContentRoot, const FString& Name,
	const FFarcrestBakeSettings& Settings, UFarcrestMountainSet* AddToSet)
{
	using namespace FarcrestBake;

	const FFarcrestMountainParams Params = Farcrest::ResolveParams(InParams);
	FFarcrestHeightfield Field;
	const double StartTime = FPlatformTime::Seconds();
	if (!Farcrest::GenerateHeightfield(Params, Field))
	{
		UE_LOG(LogFarcrestBake, Error, TEXT("Generation failed for %s"), *Name);
		return nullptr;
	}
	const double GenerateTime = FPlatformTime::Seconds() - StartTime;

	const int32 N = Field.Resolution;
	const float Cell = Field.SizeMeters / static_cast<float>(N);
	const FString Biome = BiomeName(Params.Biome);

	// Normal map.
	const int32 NormalSize = Settings.NormalMapSize > 0 ? FMath::Min(Settings.NormalMapSize, N) : N;
	TArray<FColor> NormalPixels;
	NormalPixels.SetNumUninitialized(NormalSize * NormalSize);
	{
		const float Ratio = static_cast<float>(N) / static_cast<float>(NormalSize);
		const float Step = FMath::Max(1.0f, Ratio);
		for (int32 Y = 0; Y < NormalSize; ++Y)
		{
			for (int32 X = 0; X < NormalSize; ++X)
			{
				const float FX = (static_cast<float>(X) + 0.5f) * Ratio - 0.5f, FY = (static_cast<float>(Y) + 0.5f) * Ratio - 0.5f;
				const float DX = (SampleBilinear(Field.Heights, N, FX + Step, FY) - SampleBilinear(Field.Heights, N, FX - Step, FY)) / (2.0f * Step * Cell);
				const float DY = (SampleBilinear(Field.Heights, N, FX, FY + Step) - SampleBilinear(Field.Heights, N, FX, FY - Step)) / (2.0f * Step * Cell);
				const FVector3f Normal = FVector3f(-DX, -DY, 1.0f).GetSafeNormal();
				NormalPixels[Y * NormalSize + X] = FColor(
					static_cast<uint8>(FMath::RoundToInt32((Normal.X * 0.5f + 0.5f) * 255.0f)),
					static_cast<uint8>(FMath::RoundToInt32((Normal.Y * 0.5f + 0.5f) * 255.0f)),
					static_cast<uint8>(FMath::RoundToInt32((Normal.Z * 0.5f + 0.5f) * 255.0f)), 255);
			}
		}
	}
	UTexture2D* NormalTexture = MakeTexture(FString::Printf(TEXT("%s/Textures/%s/T_FC_%s_N"), *ContentRoot, *Biome, *Name), NormalSize, NormalPixels,
		TC_Normalmap, TEXTUREGROUP_WorldNormalMap, TA_Clamp);

	// Mask map: R flow, G deposit, B occlusion.
	const int32 MaskSize = FMath::Clamp(Settings.MaskMapSize, 64, N);
	TArray<FColor> MaskPixels;
	MaskPixels.SetNumUninitialized(MaskSize * MaskSize);
	{
		const float Ratio = static_cast<float>(N) / static_cast<float>(MaskSize);
		for (int32 Y = 0; Y < MaskSize; ++Y)
		{
			for (int32 X = 0; X < MaskSize; ++X)
			{
				const float FX = (static_cast<float>(X) + 0.5f) * Ratio - 0.5f, FY = (static_cast<float>(Y) + 0.5f) * Ratio - 0.5f;
				auto To8 = [](float V) { return static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(V, 0.0f, 1.0f) * 255.0f)); };
				MaskPixels[Y * MaskSize + X] = FColor(To8(SampleBilinear(Field.Flow, N, FX, FY)), To8(SampleBilinear(Field.Deposit, N, FX, FY)),
					To8(SampleBilinear(Field.Occlusion, N, FX, FY)), 255);
			}
		}
	}
	UTexture2D* MaskTexture = MakeTexture(FString::Printf(TEXT("%s/Textures/%s/T_FC_%s_M"), *ContentRoot, *Biome, *Name), MaskSize, MaskPixels,
		TC_BC7, TEXTUREGROUP_World, TA_Clamp);

	// Material instance.
	UMaterialInstanceConstant* Material = FindOrCreateAsset<UMaterialInstanceConstant>(FString::Printf(TEXT("%s/Materials/Mountains/MI_FC_%s"), *ContentRoot, *Name));
	Material->PreEditChange(nullptr);
	Material->SetParentEditorOnly(BiomeMaterial(Params.Biome));
	Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("NormalMap")), NormalTexture);
	Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MaskMap")), MaskTexture);
	Material->PostEditChange();

	// Mesh.
	const int32 G = FMath::Clamp(Settings.MeshQuads, 32, 1024);
	const float Half = Field.SizeMeters * 0.5f;
	FMeshBuilder Builder(TEXT("Mountain"));
	TArray<float> VertexHeight;
	TArray<uint8> VertexOutside;
	VertexHeight.SetNumUninitialized((G + 1) * (G + 1));
	VertexOutside.SetNumUninitialized((G + 1) * (G + 1));
	for (int32 J = 0; J <= G; ++J)
	{
		for (int32 I = 0; I <= G; ++I)
		{
			const float FX = static_cast<float>(I) / static_cast<float>(G) * static_cast<float>(N) - 0.5f;
			const float FY = static_cast<float>(J) / static_cast<float>(G) * static_cast<float>(N) - 0.5f;
			VertexHeight[J * (G + 1) + I] = SampleBilinear(Field.Heights, N, FX, FY);
			const int32 CX = FMath::Clamp(FMath::RoundToInt32(FX), 0, N - 1), CY = FMath::Clamp(FMath::RoundToInt32(FY), 0, N - 1);
			VertexOutside[J * (G + 1) + I] = Field.Outside[CY * N + CX];
		}
	}
	TArray<FVertexInstanceID> VertexIds;
	VertexIds.Init(FVertexInstanceID(INDEX_NONE), (G + 1) * (G + 1));
	auto Vertex = [&](int32 I, int32 J)
	{
		FVertexInstanceID& Id = VertexIds[J * (G + 1) + I];
		if (Id == FVertexInstanceID(INDEX_NONE))
		{
			const float U = static_cast<float>(I) / static_cast<float>(G), V = static_cast<float>(J) / static_cast<float>(G);
			Id = Builder.Add(FVector3f((U * 2.0f - 1.0f) * Half * 100.0f, (V * 2.0f - 1.0f) * Half * 100.0f, VertexHeight[J * (G + 1) + I] * 100.0f),
				FVector3f(0.0f, 0.0f, 1.0f), FVector2f(U, V));
		}
		return Id;
	};
	int32 Triangles = 0;
	for (int32 J = 0; J < G; ++J)
	{
		for (int32 I = 0; I < G; ++I)
		{
			const int32 A = J * (G + 1) + I, B = A + 1, D = A + (G + 1), C = D + 1;
			if (VertexOutside[A] && VertexOutside[B] && VertexOutside[C] && VertexOutside[D])
			{
				continue;
			}
			const FVertexInstanceID VA = Vertex(I, J), VB = Vertex(I + 1, J), VC = Vertex(I + 1, J + 1), VD = Vertex(I, J + 1);
			if (FMath::Abs(VertexHeight[A] - VertexHeight[C]) <= FMath::Abs(VertexHeight[B] - VertexHeight[D]))
			{
				Builder.Triangle(VA, VB, VC);
				Builder.Triangle(VA, VC, VD);
			}
			else
			{
				Builder.Triangle(VA, VB, VD);
				Builder.Triangle(VB, VC, VD);
			}
			Triangles += 2;
		}
	}

	UStaticMesh* Mesh = FindOrCreateAsset<UStaticMesh>(FString::Printf(TEXT("%s/Meshes/%s/SM_FC_%s"), *ContentRoot, *Biome, *Name));
	FinishMesh(Mesh, MoveTemp(Builder.Description), Material, Settings);

	Save(NormalTexture);
	Save(MaskTexture);
	Save(Material);
	Save(Mesh);

	if (AddToSet != nullptr)
	{
		FFarcrestMountainEntry Entry;
		Entry.Mesh = Mesh;
		Entry.Biome = Params.Biome;
		Entry.SizeMeters = Field.SizeMeters;
		Entry.ReliefMeters = Field.ReliefMeters;
		AddToSet->Mountains.RemoveAll([Mesh](const FFarcrestMountainEntry& Existing) { return Existing.Mesh == Mesh; });
		AddToSet->Mountains.Add(Entry);
		AddToSet->MarkPackageDirty();
	}

	UE_LOG(LogFarcrestBake, Display, TEXT("Baked %s: %d source triangles, size %.0f m, relief %.0f m, generation %.1f s, total %.1f s. %s"),
		*Name, Triangles, Field.SizeMeters, Field.ReliefMeters, GenerateTime, FPlatformTime::Seconds() - StartTime, *DescribeMesh(Mesh));
	return Mesh;
}

UStaticMesh* UFarcrestBakeLibrary::BakeGroundDisc(const FString& PackagePath, float RadiusMeters, float RollHeightMeters, float SeaDirection, float SeaWidth,
	UMaterialInterface* Material)
{
	using namespace FarcrestBake;
	const int32 G = 320;
	FMeshBuilder Builder(TEXT("Mountain"));
	TArray<float> Heights;
	Heights.SetNumUninitialized((G + 1) * (G + 1));
	auto HeightAt = [&](float X, float Y)
	{
		const float R = FMath::Sqrt(X * X + Y * Y);
		// Flat in the middle (the playable area), rolling further out.
		const float Roll = FMath::SmoothStep(250.0f, 3000.0f, R);
		float H = RollHeightMeters * Roll * (0.6f + 0.6f * Farcrest::PeriodicNoise(X / 2600.0f + 40.0f, Y / 2600.0f + 40.0f, 4096, 5u)
			+ 0.3f * Farcrest::PeriodicNoise(X / 900.0f + 10.0f, Y / 900.0f + 10.0f, 4096, 6u));
		if (SeaWidth > 0.0f)
		{
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Y, X));
			const float Delta = FMath::Abs(FMath::FindDeltaAngleDegrees(Angle, SeaDirection));
			const float Wobble = 250.0f * Farcrest::PeriodicNoise(X / 1500.0f, Y / 1500.0f, 4096, 9u);
			const float Shore = FMath::SmoothStep(1600.0f, 2600.0f, R + Wobble) * (1.0f - FMath::SmoothStep(SeaWidth * 0.5f, SeaWidth * 0.5f + 22.0f, Delta));
			H = FMath::Lerp(H, -45.0f, Shore);
		}
		return H;
	};
	for (int32 J = 0; J <= G; ++J)
	{
		for (int32 I = 0; I <= G; ++I)
		{
			// Denser rings near the centre: cubic remap of the grid coordinate.
			auto Remap = [G](int32 K) { const float T = static_cast<float>(K) / static_cast<float>(G) * 2.0f - 1.0f; return FMath::Sign(T) * FMath::Pow(FMath::Abs(T), 1.8f); };
			Heights[J * (G + 1) + I] = HeightAt(Remap(I) * RadiusMeters, Remap(J) * RadiusMeters);
		}
	}
	TArray<FVertexInstanceID> Ids;
	Ids.SetNum((G + 1) * (G + 1));
	for (int32 J = 0; J <= G; ++J)
	{
		for (int32 I = 0; I <= G; ++I)
		{
			auto Remap = [G](int32 K) { const float T = static_cast<float>(K) / static_cast<float>(G) * 2.0f - 1.0f; return FMath::Sign(T) * FMath::Pow(FMath::Abs(T), 1.8f); };
			const float X = Remap(I) * RadiusMeters, Y = Remap(J) * RadiusMeters;
			const float E = 30.0f;
			const FVector3f Normal = FVector3f(HeightAt(X - E, Y) - HeightAt(X + E, Y), HeightAt(X, Y - E) - HeightAt(X, Y + E), 2.0f * E).GetSafeNormal();
			Ids[J * (G + 1) + I] = Builder.Add(FVector3f(X * 100.0f, Y * 100.0f, Heights[J * (G + 1) + I] * 100.0f), Normal,
				FVector2f(static_cast<float>(I) / G, static_cast<float>(J) / G));
		}
	}
	for (int32 J = 0; J < G; ++J)
	{
		for (int32 I = 0; I < G; ++I)
		{
			const int32 A = J * (G + 1) + I, B = A + 1, D = A + (G + 1), C = D + 1;
			Builder.Triangle(Ids[A], Ids[B], Ids[C]);
			Builder.Triangle(Ids[A], Ids[C], Ids[D]);
		}
	}
	UStaticMesh* Mesh = FindOrCreateAsset<UStaticMesh>(PackagePath);
	FFarcrestBakeSettings Settings;
	Settings.bEnableNanite = true;
	Settings.Lod0Percent = 0.25f;
	Settings.ExtraLods = 0;
	FinishMesh(Mesh, MoveTemp(Builder.Description), Material, Settings);
	Save(Mesh);
	return Mesh;
}

FString UFarcrestBakeLibrary::DescribeMesh(UStaticMesh* Mesh)
{
	if (Mesh == nullptr || Mesh->GetRenderData() == nullptr)
	{
		return TEXT("no render data");
	}
	FString Result;
	const FStaticMeshRenderData* Data = Mesh->GetRenderData();
	for (int32 Lod = 0; Lod < Data->LODResources.Num(); ++Lod)
	{
		Result += FString::Printf(TEXT("LOD%d %d tris; "), Lod, Data->LODResources[Lod].GetNumTriangles());
	}
	Result += FString::Printf(TEXT("Nanite %s (%d tris)"), Mesh->IsNaniteEnabled() ? TEXT("on") : TEXT("off"), Mesh->GetNumNaniteTriangles());
	return Result;
}
