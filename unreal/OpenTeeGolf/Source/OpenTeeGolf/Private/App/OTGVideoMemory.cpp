// See OTGVideoMemory.h.

#include "App/OTGVideoMemory.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "StaticMeshResources.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogOTGVideoMemory, Log, All);

namespace
{
	// (a null: left as the graphics quality has it)
	struct FSetting { const TCHAR* Name; const TCHAR* Less; const TCHAR* Least; };
	const FSetting Settings[] = {
		{ TEXT("r.Shadow.Virtual.MaxPhysicalPages"), TEXT("2048"), TEXT("2048") },   // (as High has: fewer and a wooded course overflows them)
		{ TEXT("r.LumenScene.SurfaceCache.AtlasSize"), TEXT("2048"), TEXT("2048") },
		{ TEXT("r.TSR.History.ScreenPercentage"), TEXT("100"), TEXT("100") },        // (Epic keeps it at twice the screen's)
		{ TEXT("r.Streaming.PoolSize"), TEXT("900"), TEXT("500") },                  // (MB)
		{ TEXT("r.RayTracing.Enable"), nullptr, TEXT("0") },                         // (Lumen traces distance fields instead)
	};

	// The meshes ReleaseUndrawn has been through, while they're loaded
	TSet<TWeakObjectPtr<UStaticMesh>> Released;

	// (the engine's own answer to whether Nanite draws a component, protected there: reached as a component's own)
	struct FNaniteAsk : UStaticMeshComponent
	{
		static bool Draws(const UStaticMeshComponent* C) { return (C->*(&FNaniteAsk::ShouldCreateNaniteProxy))(nullptr); }
	};

	// (ray tracing has a copy of its own to trace: it doesn't use the levels of detail that go)
	bool OwnRayTracing(const FStaticMeshRenderData& D)
	{
		return !D.RayTracingProxy || !D.RayTracingProxy->bUsingRenderingLODs;
	}
}

TArray<FString> otg::vram::Keys() { return { TEXT("normal"), TEXT("less"), TEXT("least") }; }

FString otg::vram::Key()
{
	FString S;
	if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("VideoMemory"), S, GGameUserSettingsIni);
	return S == TEXT("less") || S == TEXT("least") ? S : FString(TEXT("normal"));
}

FString otg::vram::Label(const FString& K)
{
	return K == TEXT("less") ? TEXT("Use less") : K == TEXT("least") ? TEXT("Use the least") : TEXT("Normal");
}

void otg::vram::Set(const FString& K)
{
	if (GConfig)
	{
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("VideoMemory"), *K, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Apply();
}

void otg::vram::Apply()
{
	const FString K = Key();
	static FString Now = TEXT("normal");
	if (K == Now) return;
	Now = K;
	FString Said;
	for (const FSetting& S : Settings)
	{
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(S.Name);
		if (!V) continue;
		// (taken back first, so what's under it - the graphics quality's own - shows again)
		static const FName Tag(TEXT("OTGVideoMemory"));
		V->Unset(ECVF_SetByCode, Tag);
		if (const TCHAR* To = K == TEXT("less") ? S.Less : K == TEXT("least") ? S.Least : nullptr)
			// (never more than the quality has already)
			if (FCString::Atof(To) < V->GetFloat()) V->Set(To, ECVF_SetByCode, Tag);
		Said += FString::Printf(TEXT(" %s=%s"), S.Name, *V->GetString());
	}
	UE_LOG(LogOTGVideoMemory, Display, TEXT("Video memory: %s:%s"), *K, *Said);
}

bool otg::vram::CanDraw(const UStaticMeshComponent* C)
{
	return C && (!Released.Contains(C->GetStaticMesh()) || FNaniteAsk::Draws(C));
}

bool otg::vram::ByNanite(const UStaticMeshComponent* C)
{
	return C && FNaniteAsk::Draws(C);
}

void otg::vram::ReleaseUndrawn(const TArray<UStaticMesh*>& Meshes, const TArray<UStaticMeshComponent*>& Drawn)
{
	if (GIsEditor || !Drawn.Num() || FParse::Param(FCommandLine::Get(), TEXT("keepundrawn"))) return;   // (-keepundrawn: to compare)
	for (const UStaticMeshComponent* C : Drawn)
		if (!C || !FNaniteAsk::Draws(C))
		{
			UE_LOG(LogOTGVideoMemory, Display, TEXT("Trees: %s isn't drawn by Nanite: their ordinary meshes kept"), C ? *GetNameSafe(C->GetStaticMesh()) : TEXT("one"));
			return;
		}
	int32 Count = 0, Kept = 0;
	int64 Bytes = 0;
	TSet<UTexture*> Pictures;
	for (UStaticMesh* M : Meshes)
	{
		if (!M || Released.Contains(M)) continue;
		FStaticMeshRenderData* D = M->HasValidNaniteData() ? M->GetRenderData() : nullptr;
		if (!D || !D->IsInitialized() || !OwnRayTracing(*D)) { Kept++; continue; }
		for (int32 i = 0; i < D->LODResources.Num(); i++)
		{
			FStaticMeshLODResources& L = D->LODResources[i];
			FStaticMeshVertexBuffers& B = L.VertexBuffers;
			if (B.StaticMeshVertexBuffer.GetNumVertices() == 0) continue;   // (stripped)
			Bytes += int64(B.StaticMeshVertexBuffer.GetResourceSize()) + int64(B.PositionVertexBuffer.GetStride()) * B.PositionVertexBuffer.GetNumVertices()
				+ int64(B.ColorVertexBuffer.GetStride()) * B.ColorVertexBuffer.GetNumVertices() + int64(L.IndexBuffer.GetNumIndices()) * (L.IndexBuffer.Is32Bit() ? 4 : 2);
			// (the vertex factories hold on to the buffers: they go first)
			D->LODVertexFactories[i].ReleaseResources();
			BeginReleaseResource(&L.IndexBuffer);
			BeginReleaseResource(&L.DepthOnlyIndexBuffer);
			BeginReleaseResource(&B.StaticMeshVertexBuffer);
			BeginReleaseResource(&B.PositionVertexBuffer);
			BeginReleaseResource(&B.ColorVertexBuffer);
			if (L.AdditionalIndexBuffers)
			{
				BeginReleaseResource(&L.AdditionalIndexBuffers->ReversedIndexBuffer);
				BeginReleaseResource(&L.AdditionalIndexBuffers->WireframeIndexBuffer);
				BeginReleaseResource(&L.AdditionalIndexBuffers->ReversedDepthOnlyIndexBuffer);
			}
		}
		Released.Add(M);
		Count++;
		for (const FStaticMaterial& S : M->GetStaticMaterials())
			if (S.MaterialInterface && S.MaterialInterface->GetName().Contains(TEXT("Impostor")))
			{
				// (its parameters: its master isn't in the game, so the engine says it uses none; and only the
				// impostor's own, not a texture it shares with something drawn)
				if (const UMaterialInstance* MI = Cast<UMaterialInstance>(S.MaterialInterface))
					for (const FTextureParameterValue& P : MI->TextureParameterValues)
						if (UTexture* T = P.ParameterValue; T && T->GetName().Contains(TEXT("Impostor"))) Pictures.Add(T);
			}
	}
#if WITH_EDITOR
	// (a development run: still being made ready, they'd come back)
	FTextureCompilingManager::Get().FinishCompilation(Pictures.Array());
#endif
	int64 PictureBytes = 0;
	for (UTexture* T : Pictures)
	{
		if (!T->GetResource()) continue;
		PictureBytes += T->CalcTextureMemorySizeEnum(TMC_ResidentMips);
		T->ReleaseResource();
	}
	if (Count || Kept)
		UE_LOG(LogOTGVideoMemory, Display, TEXT("Trees drawn by Nanite: %.0f MB of ordinary meshes (%d models, %d kept) and %.0f MB of impostor pictures (%d) freed"),
			Bytes / 1048576.0, Count, Kept, PictureBytes / 1048576.0, Pictures.Num());
}
