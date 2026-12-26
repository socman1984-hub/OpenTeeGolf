// The runtime course's grass and turf colours (see OTGRuntimeCourse.h): the grass's meshes and
// streaming, the grass designer's kinds and looks, the turf's palette on the ground and the blades,
// and the OTG.Grass console commands.

#include "World/OTGRuntimeCourse.h"

#include "Course/OTGCourseData.h"
#include "Glb/OTGGlb.h"
#include "World/OTGGrass.h"
#include "World/OTGScenery.h"
#include "World/OTGBiomes.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Course/OTGTextures.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "World/OTGKiteDemo.h"
#include "World/OTGPalette.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"
#include "App/OTGMods.h"
#include "World/OTGModModels.h"

// The grass: each kind's turf patch and its material (reading this course's pictures), grown round
// the camera as it moves (otg::FGrass): the game's kinds as the course's grass designer left them
// (grass.json in its folder)
// The rough's patch drawn nearest the blade width the designer asked for: make_turf.py's copies of it,
// SM_Turf_rough_w<pct>, its blades pct% as wide as made (ROUGH_WIDTHS) - drawn as many times as wide
// again as the patches are spread, so the copy is picked with the spread counted. "" the rough as made
static FString RoughWidthSuffix(const otg::FGrassKind& K)
{
	static const int32 Pcts[] = { 27, 40, 58, 82, 100 };
	const float Want = K.BladeWidth / FMath::Max(0.1f, K.Spread);   // (as made: 1)
	int32 Best = 100;
	float BestErr = TNumericLimits<float>::Max();
	for (int32 P : Pcts)
	{
		const float Err = FMath::Abs(FMath::Loge(P / 100.f / FMath::Max(0.01f, Want)));
		if (Err < BestErr) { BestErr = Err; Best = P; }
	}
	return Best == 100 ? FString() : FString::Printf(TEXT("_w%d"), Best);
}

TMap<FString, TArray<TPair<UStaticMesh*, UMaterialInterface*>>> FOTGCourseTurf::GrassMeshes(const TArray<otg::FGrassKind>& Kinds)
{
	TMap<FString, TArray<TPair<UStaticMesh*, UMaterialInterface*>>> Have;
	for (const otg::FGrassKind& K : Kinds)
	{
		// (each kind's meshes found once: the designer asks again whenever it changes something. The rough's by
		// its blades' width too: a copy of its patch each)
		const FString MeshName = TEXT("SM_Turf_") + K.BaseName() + (K.Name == TEXT("rough") ? RoughWidthSuffix(K) : FString());
		const FString CacheKey = K.Name + MeshName + K.TurfMod;
		if (const TArray<TPair<UStaticMesh*, UMaterialInterface*>>* Was = GrassMeshCache.Find(CacheKey)) { Have.Add(K.Name, *Was); continue; }
		TArray<TPair<UStaticMesh*, UMaterialInterface*>>& V = Have.Add(K.Name);
		if (K.IsGolfTurf())
		{
			// The golf turf pack's tufts: each its own blade material (its wind), copied to colour - its root and
			// tip colours, scaled so their mean is the palette's for the surface it grows on (TintGrass) - with
			// the pack's own mowing stripes off: the ground's are the game's (layer_mow)
			// (its colour: its first surface's - tees as fairways; the first cut, the rough and the bunker lips the rough's)
			const FString First = K.Masks.Num() ? K.Masks[0] : FString(TEXT("rough"));
			const FString S = First == TEXT("tee") ? FString(TEXT("fairway")) : (First == TEXT("green") || First == TEXT("fringe") || First == TEXT("fairway")) ? First : FString(TEXT("rough"));
			for (const FString& Tuft : K.Fab)
			{
				const FString N = Tuft.RightChop(3);
				UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/GolfTurf/Grass/SM_GT_Tuft_%s.SM_GT_Tuft_%s"), *N, *N));
				UMaterialInterface* Own = Mesh && Mesh->GetStaticMaterials().Num() ? Mesh->GetStaticMaterials()[0].MaterialInterface.Get() : nullptr;
				if (!Mesh || !Own) { UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Grass %s: the golf turf pack's %s tuft not in the game"), *K.Name, *N); continue; }
				FLinearColor Root(0.043f, 0.08f, 0.017f), Tip(0.1f, 0.186f, 0.04f);
				Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Root Color")), Root);
				Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tip Color")), Tip);
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Own, Course);
				M->SetScalarParameterValue(TEXT("Stripe Pattern"), 0.f);
				M->SetScalarParameterValue(TEXT("Stripe Contrast"), 0.f);
				TurfMats.Add(M);
				FOTGCourseTurf::FGrassTint T{ M, false, Root, Tip, FLinearColor::White };
				T.GtSurface = S;
				GrassTints.FindOrAdd(K.Name).Add(T);
				TurfMeshes.Add(Mesh);
				V.Add(TPair<UStaticMesh*, UMaterialInterface*>(Mesh, M));
			}
		}
		else if (K.IsMod())
		{
			// A mod's: every model of it, in the materials made for them (their pictures' own colours)
			for (const otg::mods::FThing* T : otg::mods::GrassOf(K.Fab[0]))
				if (UStaticMesh* Mesh = otg::ModPlantMesh(*T))
				{
					TurfMeshes.Add(Mesh);
					V.Add(TPair<UStaticMesh*, UMaterialInterface*>(Mesh, nullptr));
					for (const FStaticMaterial& SM : Mesh->GetStaticMaterials())
						if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(SM.MaterialInterface))
						{
							FOTGCourseTurf::FGrassTint X{ M };
							X.bMod = true;
							GrassTints.FindOrAdd(K.Name).Add(X);
						}
				}
			// (not here: the game's own tall wild grass in its place, as tall - FGrass::SetKinds)
			if (!V.Num())
			{
				UStaticMesh* Mesh = Find<UStaticMesh>(TEXT("SM_Turf_native"));
				UMaterialInterface* Base = Load<UMaterialInterface>(TEXT("M_Turf_native"));
				UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Grass %s isn't here: the game's tall wild grass in its place"), *K.Name);
				if (Mesh && Base)
				{
					UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Course);
					Course->SetPictures(M);
					TurfMats.Add(M);
					GrassTints.FindOrAdd(K.Name).Add(FOTGCourseTurf::FGrassTint{ M });
					TurfMeshes.Add(Mesh);
					V.Add(TPair<UStaticMesh*, UMaterialInterface*>(Mesh, M));
				}
			}
		}
		else if (K.Fab.Num())
		{
			// Megascans plants: every variant of each, with its own material (Megascans' foliage
			// material: it sways with QMPC_GlobalFoliageActor's wind, which the round sets from the
			// game's - AOTGRound::UpdateFlag)
			for (const FString& Plant : K.Fab)
			{
				// (a KiteDemo or Greenleaf plant: its meshes with their own materials - no tint to turn: its colour stays)
				if (const otgkite::FPlant* KP = otgkite::Plant(Plant))
				{
					for (const TCHAR* Path : KP->Meshes)
						if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path))
						{
							TurfMeshes.Add(Mesh);
							V.Add(TPair<UStaticMesh*, UMaterialInterface*>(Mesh, nullptr));
						}
					continue;
				}
				const FString Folder = TEXT("/Game/Fab/Megascans/Plants/") + Plant;
				for (const FAssetData& A : AssetsUnder(*Folder, UStaticMesh::StaticClass()))
				{
					UStaticMesh* Mesh = Cast<UStaticMesh>(A.GetAsset());
					if (!Mesh || !Mesh->GetStaticMaterials().Num()) continue;
					TurfMeshes.Add(Mesh);
					V.Add(TPair<UStaticMesh*, UMaterialInterface*>(Mesh, nullptr));   // (its own)
					// (each of its materials copied, to be tinted: make_game_assets.py's fab_tints set its
					// "Base Color Tint" and "Translucency Tint"; the designer's colour multiplies them)
					for (const FStaticMaterial& SM : Mesh->GetStaticMaterials())
					{
						UMaterialInterface* Own = SM.MaterialInterface;
						FLinearColor Base, Through;
						if (!Own || GrassSwaps.Contains(Own)) continue;
						if (!Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Base Color Tint")), Base))
						{
							UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Grass %s: %s has no Base Color Tint: its colour stays as it is"), *K.Name, *Own->GetName());
							continue;
						}
						if (!Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Translucency Tint")), Through)) Through = Base;
						FLinearColor Controls(1, 1, 1, 0);
						Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Base Color Controls")), Controls);
						UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Own, Course);
						TurfMats.Add(M);
						GrassSwaps.Add(Own, M);
						FOTGCourseTurf::FGrassTint T{ M, true, Base, Through, Controls };
						Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Translucency Controls")), T.ThroughControls);
						Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Base Color Controls Leaf Backside")), T.BackControls);
						GrassTints.FindOrAdd(K.Name).Add(T);
					}
				}
			}
			if (!V.Num()) UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Grass %s: none of its plants are in the game (Content/Fab, Content/KiteDemo, Content/GV_FreeShrubsPack)"), *K.Name);
		}
		else if (K.IsGreensward())
		{
			// Greensward's mats (the plugin): its static grass material (no wind). The rough one even
			// colour - make_turf.py TURF_CUTS' root and tip - with no broad variation across the ground;
			// the deep rough a greyer green with paler tips, varying (TintGrass puts them in the palette)
			const bool bDeep = K.Name.StartsWith(TEXT("deep_rough"));
			// (the deep rough a little greyer than the rough, not straw: its tips were a pale yellow-grey,
			// and beside the rough - darker low down since its blades shade each other - it stood out as
			// a pale patch)
			const FLinearColor Root = bDeep ? FLinearColor(0.024f, 0.036f, 0.012f) : FLinearColor(0.034f, 0.055f, 0.014f);
			const FLinearColor Tip = bDeep ? FLinearColor(0.078f, 0.1f, 0.036f) : FLinearColor(0.092f, 0.136f, 0.032f);
			UMaterialInterface* GsBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Greensward/Materials/MI_Greensward_Grass_Static.MI_Greensward_Grass_Static"));
			for (const FString& Mat : K.GsMats)
			{
				UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Greensward/Mats/SM_GS_%s.SM_GS_%s"), *Mat, *Mat));
				if (!Mesh) { UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Grass %s: Greensward's %s not in the game"), *K.Name, *Mat); continue; }
				UMaterialInstanceDynamic* M = GsBase ? UMaterialInstanceDynamic::Create(GsBase, Course) : nullptr;
				if (M)
				{
					// (the deep rough's less than it was, 0.35 and 0.5: its mats read as squares, some straw-yellow, some dark)
					M->SetScalarParameterValue(TEXT("MacroVariation"), bDeep ? 0.15f : 0.f);
					M->SetScalarParameterValue(TEXT("MicroVariation"), 0.3f);
					TurfMats.Add(M);
					GrassTints.FindOrAdd(K.Name).Add(FOTGCourseTurf::FGrassTint{ M, false, Root, Tip, FLinearColor::White, true });
				}
				TurfMeshes.Add(Mesh);
				V.Add(TPair<UStaticMesh*, UMaterialInterface*>(Mesh, M));
			}
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Grass %s: %d of Greensward's mats (%d material slots)"), *K.Name, V.Num(), V.Num() ? V[0].Key->GetStaticMaterials().Num() : 0);
		}
		else
		{
			// (or a mod's patch of blades, made as ours are: OTGModModels.cpp)
			const otg::mods::FThing* Modded = K.TurfMod.IsEmpty() ? nullptr : otg::mods::Thing(K.TurfMod);
			UStaticMesh* Mesh = Modded ? otg::ModPlantMesh(*Modded) : nullptr;
			if (!Mesh) Mesh = Find<UStaticMesh>(MeshName);
			if (!Mesh) Mesh = Find<UStaticMesh>(TEXT("SM_Turf_") + K.BaseName());   // (a game made before the copies)
			UMaterialInterface* Base = Load<UMaterialInterface>(TEXT("M_Turf_") + K.BaseName());
			if (!Mesh || !Base) { UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Grass %s: not in the game's content"), *K.Name); }
			else
			{
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Course);
				Course->SetPictures(M);
				TurfMats.Add(M);
				GrassTints.FindOrAdd(K.Name).Add(FOTGCourseTurf::FGrassTint{ M, false, FLinearColor::White, FLinearColor::White, FLinearColor::White });
				TurfMeshes.Add(Mesh);
				V.Add(TPair<UStaticMesh*, UMaterialInterface*>(Mesh, M));
			}
		}
		GrassMeshCache.Add(CacheKey, V);
	}
	return Have;
}

TArray<otg::FGrassKind>& FOTGCourseTurf::Own()
{
	if (!OwnKindsP.IsValid()) OwnKindsP = MakeShared<TArray<otg::FGrassKind>>();
	return *OwnKindsP;
}

TArray<otg::FGrassKind> FOTGCourseTurf::Grown() const
{
	static const TArray<otg::FGrassKind> None;
	const TArray<otg::FGrassKind>& O = OwnKindsP.IsValid() ? *OwnKindsP : None;
	TArray<otg::FGrassKind> L = Biomes.IsValid() ? Biomes->Grow(O) : O;
	// The mown cuts and the rough a mod has blades for: grown whether or not the course's designer has them on (the game's
	// own greens' and fairways' are off, their ground's texture enough), as many as cover the ground the way ours do
	for (otg::FGrassKind& K : L)
	{
		const FString Cut = K.Name == TEXT("cut1") ? FString(TEXT("first_cut")) : K.Name;
		const otg::mods::FThing* T = K.bMown || K.Name == TEXT("cut1") || K.Name == TEXT("rough") ? otg::mods::Turf(Cut) : nullptr;
		const otg::FGrassKind* D = T ? otg::FGrass::DefaultKinds().FindByPredicate([&](const otg::FGrassKind& X) { return X.Name == K.Name; }) : nullptr;
		if (!D || !otg::ModPlantMesh(*T)) continue;
		K.TurfMod = T->Type;
		K.bOn = true;
		const float Cm = T->Tile * 100.f, Asked = K.Density / FMath::Max(1.f, D->Density);
		if (K.Name == TEXT("rough"))
			K.Density = Asked * 1e6f / (Cm * Cm);   // (scattered, one to each patch's worth of ground: further apart and it stands in rows)
		else { K.TileCm = Cm; K.Density = Asked * 1e6f / (Cm * Cm); K.CellM = 8; }
		// (and not the golf turf pack's tufts among them)
		for (otg::FGrassKind& X : L) if (X.IsGolfTurf() && X.Name == TEXT("gt_") + (K.Name == TEXT("cut1") ? FString(TEXT("semirough")) : K.Name)) X.bOn = false;
	}
	return L;
}

void FOTGCourseTurf::BuildGrassFrom(const TArray<otg::FGrassKind>& Kinds)
{
	Own() = Kinds;
	otg::FGrass::Derive(Own());
	Biomes.Reset();
	if (Grass.IsValid()) { SetGrassKinds(Own()); return; }
	Grass = MakeShared<otg::FGrass>();
	Grass->Init(Course, Course->Data, Course->MaskPixels, Course->LandCm, Own(), GrassMeshes(Own()));
	Grass->SetCoast(Coast);
	Grass->SetDrawnHeights(Course->Ground.GroundHeights);
	Grass->SetPaved(Course->Pools.Quads2, Course->Pools.QuadsN, 2 * Course->Data->MetresPerSample * 100.0);   // (none on the pools' decks)
	Grass->SetSwaps(GrassSwaps);
	TintGrass();
}

void FOTGCourseTurf::BuildGrass()
{
	Own() = otg::FGrass::LoadKinds(Course->Data->ExportDir);
	// (and the course's grass biomes: the tall grass as its biome has it, areas with their own)
	Biomes = MakeShared<FOTGCourseBiomes>(FOTGCourseBiomes::Load(Course->Data->ExportDir));
	// (the Simple (cartoon) quality: no blades at all - the ground's flat colours are the grass. The
	// grass is still there to ask, growing nothing)
	const TArray<otg::FGrassKind> Kinds = otg::prefs::Cartoon() ? TArray<otg::FGrassKind>() : Grown();
	if (otg::prefs::Cartoon()) UE_LOG(LogTemp, Display, TEXT("Grass: none (Simple (cartoon) quality)"));
	const TMap<FString, TArray<TPair<UStaticMesh*, UMaterialInterface*>>> Have = GrassMeshes(Kinds);
	Grass = MakeShared<otg::FGrass>();
	Grass->Init(Course, Course->Data, Course->MaskPixels, Course->LandCm, Kinds, Have);
	if (const auto* Site=Course->Scenery.Get())
		Grass->SetClimate(Site->Profile().WildDensity,Site->IsLinks() ? 13.f : Site->IsPacific() ? 7.f : 0.f);
	Grass->SetCoast(Coast);
	{ TArray<TArray<FVector2D>> Off; Course->Data->Structures.KeepOff(Off); Grass->SetKeepOff(Off, FBox2D(ForceInit)); }   // (nor under what the player built)
	Grass->SetDrawnHeights(Course->Ground.GroundHeights);   // (on the ground as it's drawn: OTGGrass.h)
	Grass->SetPaved(Course->Pools.Quads2, Course->Pools.QuadsN, 2 * Course->Data->MetresPerSample * 100.0);   // (none on the pools' decks)
	Grass->SetSwaps(GrassSwaps);
	if (Biomes->Areas.Num())
	{
		const int32 Size = FMath::Clamp(int32(Course->LandCm / 200.0), 64, 2048);
		Grass->SetBiomeMap(Biomes->Raster(Course->Data, Course->LandCm, Size), Size);
		UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Grass biomes: the tall grass %s, %d areas (%s)"), Biomes->Default.IsEmpty() ? TEXT("the course's own") : *Biomes->Default,
			Biomes->Areas.Num(), *FString::Join(Biomes->AreaBiomes(), TEXT(", ")));
	}
	else if (!Biomes->Default.IsEmpty()) UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Grass biomes: the tall grass %s"), *Biomes->Default);
	TintGrass();
	int32 On = 0;
	for (const otg::FGrassKind& K : Kinds) On += K.bOn ? 1 : 0;
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Grass: %d kinds (%d growing)%s"), Kinds.Num(), On,
		FPaths::FileExists(FPaths::Combine(Course->Data->ExportDir, TEXT("grass.json"))) ? TEXT(", as the course's grass designer left them") : TEXT(""));
}

// The grass designer's changes from the console (testing, screenshots): OTG.Grass.List,
// OTG.Grass.Set <kind> on|surface|density|height|vary|out|patch|spread|under|far|width|cover|hue|saturation|brightness <value>, OTG.Grass.Add
// <Megascans folder>, OTG.Grass.Save, OTG.Grass.Reset (the game's own)
namespace
{
	AOTGRuntimeCourse* CourseIn(UWorld* W)
	{
		if (W) for (TActorIterator<AOTGRuntimeCourse> It(W); It; ++It) return *It;
		return nullptr;
	}
	using FGrassCmd = FConsoleCommandWithWorldAndArgsDelegate;
	FAutoConsoleCommandWithWorldAndArgs GrassListCmd(TEXT("OTG.Grass.List"), TEXT("The course's grass kinds as they grow now"), FGrassCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		if (AOTGRuntimeCourse* C = CourseIn(W))
			for (const otg::FGrassKind& K : C->GrassKinds())
				UE_LOG(LogOTGRuntimeCourse, Display, TEXT("%-22s %-3s %-6s density %6.0f scale %.2f-%.2f out to %3.0f m patch %4.1f m %.2f-%.2f%s"), *K.Name, K.bOn ? TEXT("on") : TEXT("off"),
					K.Masks.Num() ? *K.Masks[0] : TEXT("-"), K.Density, K.ScaleLo, K.ScaleHi, K.DrawTo, K.PatchM, K.PatchLo, K.PatchHi, K.FarOf.IsEmpty() ? TEXT("") : TEXT(" (follows)"));
	}));
	FAutoConsoleCommandWithWorldAndArgs GrassSetCmd(TEXT("OTG.Grass.Set"), TEXT("OTG.Grass.Set <kind> on|surface|density|height|vary|out|patch|spread|under|far|width|cover|hue|saturation|brightness <value>"), FGrassCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRuntimeCourse* C = CourseIn(W);
		if (!C || A.Num() < 3) return;
		TArray<otg::FGrassKind> K = C->GrassKinds();
		otg::FGrassKind* G = K.FindByPredicate([&](const otg::FGrassKind& X) { return X.Name == A[0]; });
		if (!G) { UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("No grass kind %s"), *A[0]); return; }
		const FString F = A[1].ToLower();
		const float V = FCString::Atof(*A[2]);
		const float Mid = (G->ScaleLo + G->ScaleHi) / 2, Spr = (G->ScaleHi - G->ScaleLo) / FMath::Max(0.01f, G->ScaleHi + G->ScaleLo);
		if (F == TEXT("on")) G->bOn = A[2] == TEXT("1") || A[2].ToLower() == TEXT("true") || A[2].ToLower() == TEXT("on");
		else if (F == TEXT("surface") && (A[2] == TEXT("native") || (A[2] == TEXT("rough") && G->bEven))) G->Masks = { A[2] };
		else if (F == TEXT("density")) G->Density = FMath::Max(0.f, V);
		else if (F == TEXT("height")) { G->ScaleLo = V * (1 - Spr); G->ScaleHi = V * (1 + Spr); }
		else if (F == TEXT("vary")) { G->ScaleLo = Mid * (1 - V); G->ScaleHi = Mid * (1 + V); }
		else if (F == TEXT("out")) { const float R = G->DrawTo > 0 ? G->DrawFrom / G->DrawTo : 0.7f; G->DrawTo = V; G->DrawFrom = V * R; }
		else if (F == TEXT("patch")) G->PatchM = V;
		else if (F == TEXT("spread")) G->Spread = FMath::Clamp(V, 0.5f, 3.f);
		else if (F == TEXT("under")) G->bUnder = V > 0.5f;
		else if (F == TEXT("far")) G->FarMul = FMath::Clamp(V, 0.f, 4.f);
		else if (F == TEXT("width")) G->BladeWidth = FMath::Clamp(V, 0.3f, 3.f);   // (grown again: each width its own copy of the rough's patch)
		else if (F == TEXT("cover")) { const float Wd = G->PatchHi - G->PatchLo, Cn = 0.27f + 0.19f * (G->bInvert ? V : 1 - V); G->PatchLo = Cn - Wd / 2; G->PatchHi = Cn + Wd / 2; }
		else if (F == TEXT("hue") || F == TEXT("saturation") || F == TEXT("brightness"))
		{
			// (the colour: tinted at once, nothing grown again)
			(F == TEXT("hue") ? G->Hue : F == TEXT("saturation") ? G->Sat : G->Bright) = V;
			C->SetGrassColours(K);
			return;
		}
		else { UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("OTG.Grass.Set: no field %s"), *F); return; }
		C->SetGrassKinds(K);
	}));
	FAutoConsoleCommandWithWorldAndArgs GrassAddCmd(TEXT("OTG.Grass.Add"), TEXT("OTG.Grass.Add <Megascans plant folder, or kite_<name>: OTGKiteDemo.h>: a plant added to the tall grass"), FGrassCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		AOTGRuntimeCourse* C = CourseIn(W);
		if (!C || !A.Num()) return;
		TArray<otg::FGrassKind> K = C->GrassKinds();
		K.Add(otg::FGrass::PlantKind(A[0]));
		C->SetGrassKinds(K);
	}));
	FAutoConsoleCommandWithWorldAndArgs GrassSaveCmd(TEXT("OTG.Grass.Save"), TEXT("Save the course's grass as it grows now (grass.json)"), FGrassCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		FString Where;
		// (saved first: a Shipping build leaves out the log, its arguments and all)
		if (AOTGRuntimeCourse* C = CourseIn(W)) { const bool bOk = C->SaveGrassKinds(&Where); UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Grass %s %s"), bOk ? TEXT("saved to") : TEXT("NOT saved to"), *Where); }
	}));
	FAutoConsoleCommandWithWorldAndArgs GrassTintsCmd(TEXT("OTG.Grass.Tints"), TEXT("(testing) the grass's tinted materials and what the grass is drawn with"), FGrassCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		if (AOTGRuntimeCourse* C = CourseIn(W)) C->DumpGrassTints();
	}));
	FAutoConsoleCommandWithWorldAndArgs GrassParamCmd(TEXT("OTG.Grass.Param"), TEXT("(testing) OTG.Grass.Param <kind> <vector parameter, _ for a space> <r> <g> <b>: on its Megascans materials"), FGrassCmd::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (AOTGRuntimeCourse* C = CourseIn(W); C && A.Num() >= 5)
			C->SetGrassParam(A[0], A[1].Replace(TEXT("_"), TEXT(" ")), FLinearColor(FCString::Atof(*A[2]), FCString::Atof(*A[3]), FCString::Atof(*A[4]), 0.f));
	}));
	FAutoConsoleCommandWithWorldAndArgs GrassResetCmd(TEXT("OTG.Grass.Reset"), TEXT("The game's own grass (not saved)"), FGrassCmd::CreateLambda([](const TArray<FString>&, UWorld* W) {
		if (AOTGRuntimeCourse* C = CourseIn(W)) C->SetGrassKinds(otg::FGrass::DefaultKinds());
	}));
}

const TArray<otg::FGrassKind>& FOTGCourseTurf::GrassKinds() const
{
	static const TArray<otg::FGrassKind> None;
	return OwnKindsP.IsValid() ? *OwnKindsP : None;
}

bool FOTGCourseTurf::CourseBiomes(FOTGCourseBiomes& Out) const
{
	if (!Biomes.IsValid()) return false;
	Out = *Biomes;
	return true;
}

void FOTGCourseTurf::SetCourseBiomes(const FOTGCourseBiomes& B)
{
	if (!Grass.IsValid()) return;
	Biomes = MakeShared<FOTGCourseBiomes>(B);
	const TArray<otg::FGrassKind> K = Grown();
	Grass->SetKinds(K, GrassMeshes(K));
	Grass->SetSwaps(GrassSwaps);
	const int32 Size = FMath::Clamp(int32(Course->LandCm / 200.0), 64, 2048);
	if (Biomes->Areas.Num()) Grass->SetBiomeMap(Biomes->Raster(Course->Data, Course->LandCm, Size), Size);
	else Grass->SetBiomeMap(TArray<uint8>(), 0);
	TintGrass();
}

bool FOTGCourseTurf::SaveCourseBiomes() const
{
	return Biomes.IsValid() && Biomes->Save(Course->Data->ExportDir);
}

void FOTGCourseTurf::SetGrassKinds(const TArray<otg::FGrassKind>& Kinds)
{
	if (!Grass.IsValid()) return;
	Own() = Kinds;
	otg::FGrass::Derive(Own());
	const TArray<otg::FGrassKind> K = Grown();
	Grass->SetKinds(K, GrassMeshes(K));
	Grass->SetSwaps(GrassSwaps);
	TintGrass();
}

void FOTGCourseTurf::SetGrassColours(const TArray<otg::FGrassKind>& Kinds)
{
	if (!Grass.IsValid()) return;
	TArray<otg::FGrassKind> K = Kinds;
	for (otg::FGrassKind& G : K) G.ClampColour();
	otg::FGrass::Derive(K);
	for (otg::FGrassKind& O : Own())
		if (const otg::FGrassKind* N = K.FindByPredicate([&](const otg::FGrassKind& X) { return X.Name == O.Name; })) { O.Hue = N->Hue; O.Sat = N->Sat; O.Bright = N->Bright; O.BladeWidth = N->BladeWidth; }
	Grass->SetColours(K);
	TintGrass();
}

// The turf's palette (OTGPalette.h), tunable live
static TAutoConsoleVariable<float> CVarPalRed(TEXT("OTG.Palette.Red"), 0.8f, TEXT("The turf's hue: red as a share of its green (0.8 with 0.28 blue: turf on screen at hue 62-68 degrees, as golf sims that read as real show it - measured 2026-12-08; 0.55 was fresher, bluer, and read as game grass)"));
static TAutoConsoleVariable<float> CVarPalBlue(TEXT("OTG.Palette.Blue"), 0.28f, TEXT("The turf's hue: blue as a share of its green"));
static TAutoConsoleVariable<float> CVarPalGreen(TEXT("OTG.Palette.Green"), 0.05f, TEXT("The greens' lightness (their linear green; their short blades, lit from above, read about 40% lighter than this)"));
static TAutoConsoleVariable<float> CVarPalFairway(TEXT("OTG.Palette.Fairway"), 0.045f, TEXT("The fairways' and tees' lightness"));
static TAutoConsoleVariable<float> CVarPalFringe(TEXT("OTG.Palette.Fringe"), 0.043f, TEXT("The collars' lightness"));
static TAutoConsoleVariable<float> CVarPalRough(TEXT("OTG.Palette.Rough"), 0.043f, TEXT("The rough's (and first cut's) lightness"));
static TAutoConsoleVariable<float> CVarPalRoughOlive(TEXT("OTG.Palette.RoughOlive"), 1.2f, TEXT("The rough's red against what it was, the palette's or the aerial photo's - above 1 an olive, as golf sims that read as real keep it: 1.2 read hue 74 at ball height on Pebble Beach 7th where 1 read 82, 1.3 69 (OTGPalette.h Of; the ground at once, the blades a new hole or OTG.Grass.Reset)"));
static TAutoConsoleVariable<float> CVarPalRoughOliveBlue(TEXT("OTG.Palette.RoughOliveBlue"), 1.1f, TEXT("The rough's blue against what it was (OTG.Palette.RoughOlive)"));
// (the rough's own blades as they're lit: standing up, low down in each other's shade, they read
// darker than the flat ground in the same colour - so the rough with its blades was a darker green
// than with them off. Their colour turned by this so they read as their ground: measured, the rough
// at 6 m with its blades and without, Majestic's first hole)
// (measured blades on and off, ShowFlag.InstancedStaticMeshes: from the tee the rough's blades read greener and
// yellower than their ground - green x1.27, blue x0.7 lit - and the deep rough's mats as yellow, blue x0.65)
static TAutoConsoleVariable<float> CVarBladeLitR(TEXT("OTG.Grass.LitR"), 1.25f, TEXT("The rough's blades' red, against their ground's, so lit they read as it (a new hole or OTG.Grass.Reset)"));
static TAutoConsoleVariable<float> CVarBladeLitG(TEXT("OTG.Grass.LitG"), 1.2f, TEXT("The rough's blades' green, against their ground's (OTG.Grass.LitR)"));
static TAutoConsoleVariable<float> CVarBladeLitB(TEXT("OTG.Grass.LitB"), 1.0f, TEXT("The rough's blades' blue, against their ground's (OTG.Grass.LitR)"));
// (and Greensward's mats in the deep rough the same way)
// (measured 2026-12-09, the deep rough's mats alone on and off from 6 m, both shots in one run so the calm weather's
// cloud shadows can't move between them, once their dry blades were their own straw (MatStraw): with these, Næstved's
// (the game's colours) and Majestic's 1st (the aerial photo's) read within 5% of their ground's lightness, the same
// red against green, a little bluer - the sky's sheen on them, which lowering their blue hardly touches. Each mode its
// own: the two grounds are drawn differently - the palette's over the turf texture, the photo as it is)
static TAutoConsoleVariable<float> CVarMatLitR(TEXT("OTG.Grass.MatLitR"), 0.55f, TEXT("The deep rough's mats' red, against their ground's, so lit they read as it (OTG.Grass.LitR; the game's colours)"));
static TAutoConsoleVariable<float> CVarMatLitG(TEXT("OTG.Grass.MatLitG"), 0.8f, TEXT("The deep rough's mats' green, against their ground's (the game's colours)"));
static TAutoConsoleVariable<float> CVarMatLitB(TEXT("OTG.Grass.MatLitB"), 0.48f, TEXT("The deep rough's mats' blue, against their ground's (the game's colours)"));
static TAutoConsoleVariable<float> CVarMatLitPhotoR(TEXT("OTG.Grass.MatLitPhotoR"), 0.42f, TEXT("The deep rough's mats' red, against their ground's, with the aerial photo's colours"));
static TAutoConsoleVariable<float> CVarMatLitPhotoG(TEXT("OTG.Grass.MatLitPhotoG"), 0.47f, TEXT("The deep rough's mats' green, against their ground's, with the aerial photo's colours"));
static TAutoConsoleVariable<float> CVarMatLitPhotoB(TEXT("OTG.Grass.MatLitPhotoB"), 0.33f, TEXT("The deep rough's mats' blue, against their ground's, with the aerial photo's colours"));
static FLinearColor MatLit(const FString& Surface)
{
	if (otg::Palette::FromPhoto().Contains(Surface))
		return FLinearColor(CVarMatLitPhotoR.GetValueOnGameThread(), CVarMatLitPhotoG.GetValueOnGameThread(), CVarMatLitPhotoB.GetValueOnGameThread(), 1.f);
	return FLinearColor(CVarMatLitR.GetValueOnGameThread(), CVarMatLitG.GetValueOnGameThread(), CVarMatLitB.GetValueOnGameThread(), 1.f);
}
// (the deep rough's Megascans plants - fescue, wild grass - in their own colours: lit tall in the sun, through their
// blades and from behind, they read far lighter than the ground they grow on: their lightness brought down, by as much
// again as the aerial photo's deep rough is darker than the game's)
static TAutoConsoleVariable<float> CVarNativePlantLight(TEXT("OTG.Grass.NativePlantLight"), 0.6f, TEXT("The deep rough's Megascans plants: their lightness (Base Color, Translucency and Leaf Backside Controls) with the game's colours"));
static TAutoConsoleVariable<float> CVarNativePlantLightPhoto(TEXT("OTG.Grass.NativePlantLightPhoto"), 1.f, TEXT("The deep rough's Megascans plants: their lightness with the aerial photo's colours, x the photo's deep rough's lightness against the game's"));
static TAutoConsoleVariable<float> CVarNativePlantSat(TEXT("OTG.Grass.NativePlantSat"), 1.f, TEXT("The deep rough's Megascans plants: how strong their own colour is (Base Color and Translucency Controls' first; under 1 paler, over it browner: their straw seed heads read grey-white lit from behind)"));
// (the same plants far off, where each clump is its billboard: a flat card, solid where the plant itself is thin
// blades with the ground between them - in the plant's own straw they read as gold blobs on the green from the
// air or a raised tee, Banff Springs 1st, 2026-12-21. Only the cards: the plants close by keep their colour)
static TAutoConsoleVariable<float> CVarFarPlantLight(TEXT("OTG.Grass.FarPlantLight"), 0.45f, TEXT("The deep rough's Megascans plants far off (their billboards): their lightness against the plants close by (a new hole or OTG.Grass.Set)"));
static TAutoConsoleVariable<float> CVarFarPlantSat(TEXT("OTG.Grass.FarPlantSat"), 1.f, TEXT("The deep rough's Megascans plants far off (their billboards): how strong their colour is against the plants close by"));
// (and their blades' backs: that control isn't a plain multiplier - under about 0.6 the back loses its colour a
// channel at a time, purple at 0.45, black by 0.3 - so with an aerial photo's dark deep rough, down at 0.2, every
// clump of wild and tundra grass seen from behind was a black tuft, Majestic Springs 1st, 2026-12-26. Kept above
// that: from this up to 1 as the fronts go from nothing to 1; at 0.6 the backs read as the fronts' straw)
static TAutoConsoleVariable<float> CVarNativePlantBack(TEXT("OTG.Grass.NativePlantBack"), 0.6f, TEXT("The deep rough's Megascans plants: the least their blades' backs are brought down to (Leaf Backside Controls; 0 as far as their fronts, which turned them black; a new hole or OTG.Grass.Set)"));
static float PlantBackLight(float Front)
{
	const float Least = FMath::Clamp(CVarNativePlantBack.GetValueOnGameThread(), 0.f, 1.f);
	return Front >= 1.f ? Front : FMath::Lerp(Least, 1.f, FMath::Max(0.f, Front));
}
static float NativePlantLight()
{
	auto Lum = [](const FLinearColor& C) { return C.R * 0.2126f + C.G * 0.7152f + C.B * 0.0722f; };
	if (!otg::Palette::FromPhoto().Contains(TEXT("native"))) return FMath::Max(0.f, CVarNativePlantLight.GetValueOnGameThread());
	return FMath::Max(0.f, CVarNativePlantLightPhoto.GetValueOnGameThread()) * Lum(otg::Palette::Of(TEXT("native"))) / FMath::Max(1e-4f, Lum(otg::Palette::Of(TEXT("native"), false)));
}
static TAutoConsoleVariable<float> CVarMatStraw(TEXT("OTG.Grass.MatStraw"), 1.2f, TEXT("The deep rough's dry blades: their red against their tips' (their green the tips', their blue 1.8 less than this)"));
static FLinearColor MatStraw() { const float S = CVarMatStraw.GetValueOnGameThread(); return FLinearColor(S, 1.f, FMath::Max(0.f, 1.8f - S), 1.f); }
static FLinearColor BladeLit() { return FLinearColor(CVarBladeLitR.GetValueOnGameThread(), CVarBladeLitG.GetValueOnGameThread(), CVarBladeLitB.GetValueOnGameThread(), 1.f); }
static TAutoConsoleVariable<float> CVarPalGreenRed(TEXT("OTG.Palette.GreenRed"), 1.f, TEXT("The greens' red against the palette's one hue (1: the same hue as every cut)"));
static TAutoConsoleVariable<float> CVarPalGreenBlue(TEXT("OTG.Palette.GreenBlue"), 1.f, TEXT("The greens' blue against the palette's one hue (1: the same hue as every cut)"));
static TAutoConsoleVariable<float> CVarPalRoughRed(TEXT("OTG.Palette.RoughRed"), 0.88f, TEXT("The rough's blades' red against the palette's (their tips are yellower than the ground they were made for)"));
static TAutoConsoleVariable<float> CVarPalNative(TEXT("OTG.Palette.Native"), 1.1f, TEXT("The deep rough's straw: its lightness against the rough's (OTGPalette.h Of)"));
static TAutoConsoleVariable<float> CVarPalNativeStraw(TEXT("OTG.Palette.NativeStraw"), 0.5f, TEXT("The deep rough: how far from the rough's green to its own straw colour (0..1; golf sims that read as real keep their fescue a gold, hue about 50 degrees, against olive turf)"));
static TAutoConsoleVariable<float> CVarPalSand(TEXT("OTG.Palette.Sand"), 0.18f, TEXT("The bunkers' sand: its lightness against as made (0.08 with SandYellow 0.4 read a flat orange-brown, hue 28, in the editor's game; 0.18, 0.85 red, 0 yellow a mid tan at hue 41; build_course.py TURF bunker; the turf is dark and exposed up to mid-grey, so the sand sat in the tone curve's shoulder - 0.6 still read near white)"));
static TAutoConsoleVariable<float> CVarPalSandRed(TEXT("OTG.Palette.SandRed"), 0.85f, TEXT("The bunkers' sand: its red against as made (1 as made; above: a redder tan, where SandYellow alone leaves it olive beside the turf)"));
static TAutoConsoleVariable<float> CVarPalSandYellow(TEXT("OTG.Palette.SandYellow"), 0.f, TEXT("The bunkers' sand: how much warmer than made (0 as made, 1 a deep tan)"));
static TAutoConsoleVariable<float> CVarPalMat(TEXT("OTG.Palette.MatLight"), 1.f, TEXT("Greensward's mats (the deep rough) against our blades in the same colour, lighter or darker (how they read lit: OTG.Grass.MatLit*)"));
static TAutoConsoleVariable<float> CVarRoughUnder(TEXT("OTG.Grass.RoughUnder"), 1.f, TEXT("The ground under the rough's blades close by, where the grass designer has it in their colour: how far (0..1)"));
static TAutoConsoleVariable<float> CVarRoughUnderLight(TEXT("OTG.Grass.RoughUnderLight"), 0.95f, TEXT("The ground under the rough's blades: how light against the blades' colour (0.7 until 2026-12-10, dark between dense blades; with fewer, thinner blades over the golf turf pack's rough grass the ground carries the look, as light as the blades)"));
static TAutoConsoleVariable<float> CVarRoughUnderFar(TEXT("OTG.Grass.RoughUnderFar"), 1.f, TEXT("The ground under the rough in its blades' colour past where they're drawn: how much of it (0..1; 0.6 until 2026-12-11 - the rest the bare ground's lime, the rough lighter the further off it was)"));
// (the rough's patches - soft areas a few metres across, lighter and yellower or darker and bluer, the ground and the
// blades on it alike: build_course.py ROUGH_PATCH_*, make_turf.py PATCH_* - how strongly)
static TAutoConsoleVariable<float> CVarRoughVary(TEXT("OTG.Grass.RoughVary"), 1.f, TEXT("The rough's patches, lighter and yellower or darker and bluer a few metres at a time, ground and blades alike: how strongly (0 one even green; a new hole or OTG.Grass.Reset)"));
static TAutoConsoleVariable<float> CVarRoughUnderGrey(TEXT("OTG.Grass.RoughUnderGrey"), 0.f, TEXT("The ground under the rough's blades: how far toward grey (the blades read greyer than their colour, with the sky's sheen on them)"));
static TAutoConsoleVariable<float> CVarPalCut1(TEXT("OTG.Palette.FirstCut"), 0.92f, TEXT("The first cut's blades against the rough's colour (darker: its short blades, lit through from the side, read lighter than their colour - at 1.04 a pale ring round every green)"));

static TAutoConsoleVariable<float> CVarPhotoCut(TEXT("OTG.Photo.FirstCut"), 0.5f, TEXT("'Aerial photo colors': the first cut's ground, how far from the rough's colour (0) to the fairways' (1); under 0 the photo's plain rough, a vivid green band between the two"));
static TAutoConsoleVariable<float> CVarPhotoCutLight(TEXT("OTG.Photo.FirstCutLight"), 0.8f, TEXT("'Aerial photo colors': the first cut's ground, lighter or darker"));

static TAutoConsoleVariable<float> CVarPhotoCutRed(TEXT("OTG.Photo.FirstCutRed"), 1.13f, TEXT("'Aerial photo colors': the first cut's red (above 1 an olive: it reads greener lit than its colour)"));

// 'Aerial photo colors': the first cut's band is the mown ground in the photo's rough, with neither the rough's
// olive (OTG.Palette.RoughOlive) nor its blades over it - it read a vivid green against both sides. Its own
// colour instead, between the rough's and the fairways', ground and blades: what turns From into it (white on
// a course in the game's colours)
static FLinearColor PhotoCutTint(const FLinearColor& From)
{
	const float T = CVarPhotoCut.GetValueOnGameThread();
	if (T < 0 || !otg::Palette::FromPhoto().Contains(TEXT("rough"))) return FLinearColor::White;
	const float L = FMath::Max(0.f, CVarPhotoCutLight.GetValueOnGameThread());
	const FLinearColor To = FMath::Lerp(otg::Palette::Of(TEXT("rough")), otg::Palette::Of(TEXT("fairway")), FMath::Min(T, 1.f));
	return FLinearColor(L * FMath::Max(0.f, CVarPhotoCutRed.GetValueOnGameThread()) * To.R / FMath::Max(From.R, 0.0005f), L * To.G / FMath::Max(From.G, 0.0005f), L * To.B / FMath::Max(From.B, 0.0005f), 1.f);
}
// (the ground's: from the photo's rough as it's drawn)
static FLinearColor PhotoCutGround()
{
	const FLinearColor* Drawn = otg::Palette::FromPhoto().Find(TEXT("rough"));
	return Drawn ? PhotoCutTint(*Drawn) : FLinearColor::White;
}

// A surface whose picture is a mod's, in that picture's own colours: a multiplier on the colour the course
// gives it (white: no mod's), for its ground (Leaf_<surface>) and its blades alike
static FLinearColor ModTurfTint(const FString& Slot)
{
	return Slot.IsEmpty() ? FLinearColor::White : otg::mods::TurfTint(Slot, otg::Palette::Of(Slot == TEXT("cut1") ? FString(TEXT("rough")) : Slot));
}

// The ground's colour on every surface: the palette's (TurfTint_<surface>) or the aerial photo's, either
// turned by the grass designer's colours (TurfLook_<surface>: build_course.py looked) - the fairways' and
// greens' looks, and the first cut's and the rough's kinds (the ground under their blades as they are)
void FOTGCourseTurf::TintGround()
{
	if (!Course->GroundMat) return;
	const FLinearColor TurfGreen(0.06f, 0.09f, 0.022f);
	auto Local=[this](const FString& Slot)
	{
		return Course->Scenery ? Course->Scenery->GrassTint(Slot) : FLinearColor::White;
	};
	for (const TCHAR* S : { TEXT("fairway"), TEXT("green") })
	{
		Course->GroundMat->SetVectorParameterValue(*(FString(TEXT("TurfTint_")) + S), otg::Palette::Factor(S)*Local(S));
		Course->GroundMat->SetVectorParameterValue(*(FString(TEXT("TurfLook_")) + S), TurfLookTint(S));
	}
	FLinearColor RoughLook = FLinearColor::White;
	if (Grass.IsValid())
		if (const otg::FGrassKind* R = Grass->Kinds().FindByPredicate([](const otg::FGrassKind& X) { return X.Name == TEXT("rough"); })) RoughLook = R->TintFor(TurfGreen);
	// (the first cut's colour from the photo: on all the rough's ground where its blades' colour covers the rest
	// of it - on the band alone, a line of the photo's green was left along the fairways)
	bool bCutAll = false;
	if (Grass.IsValid() && otg::FGrass::FirstCutM(Grass->Kinds()) > 0)
		if (const otg::FGrassKind* R = Grass->Kinds().FindByPredicate([](const otg::FGrassKind& X) { return X.Name == TEXT("rough"); }))
			bCutAll = R->bOn && R->bUnder && CVarRoughUnder.GetValueOnGameThread() >= 1.f && CVarRoughUnderFar.GetValueOnGameThread() >= 1.f;
	Course->GroundMat->SetVectorParameterValue(TEXT("TurfTint_rough"), otg::Palette::Factor(TEXT("rough"))*Local(TEXT("rough")));
	Course->GroundMat->SetVectorParameterValue(TEXT("TurfLook_rough"), RoughLook * (bCutAll ? PhotoCutGround() : FLinearColor::White));
	FLinearColor CutLook = FLinearColor::White;
	if (Grass.IsValid())
		if (const otg::FGrassKind* C = Grass->Kinds().FindByPredicate([](const otg::FGrassKind& X) { return X.Name == TEXT("cut1"); })) CutLook = C->TintFor(TurfGreen);
	Course->GroundMat->SetVectorParameterValue(TEXT("TurfLook_cut1"), CutLook * (bCutAll ? FLinearColor::White : PhotoCutGround()));
	// (the ground under the rough's blades, close by: their colour - the palette's rough, turned as the designer
	// turned them - as they read, lit: greyer and darker than the flat ground in the same colour. Over the aerial
	// photo's colours too, which are nothing like the blades')
	{
		const otg::FGrassKind* R = Grass.IsValid() ? Grass->Kinds().FindByPredicate([](const otg::FGrassKind& X) { return X.Name == TEXT("rough"); }) : nullptr;
		const FLinearColor Blade = otg::Palette::Of(TEXT("rough")) * Local(TEXT("rough")) * RoughLook * FLinearColor(CVarPalRoughRed.GetValueOnGameThread(), 1.f, 1.f);
		const float Lum = Blade.R * 0.2126f + Blade.G * 0.7152f + Blade.B * 0.0722f;
		const FLinearColor Under = FMath::Lerp(Blade, FLinearColor(Lum, Lum, Lum), CVarRoughUnderGrey.GetValueOnGameThread()) * CVarRoughUnderLight.GetValueOnGameThread() * ModTurfTint(TEXT("rough"));
		Course->GroundMat->SetVectorParameterValue(TEXT("RoughUnderColour"), FLinearColor(Under.R, Under.G, Under.B, 1.f));
		Course->GroundMat->SetScalarParameterValue(TEXT("RoughUnder"), R && R->bOn && R->bUnder ? CVarRoughUnder.GetValueOnGameThread() : 0.f);
		Course->GroundMat->SetScalarParameterValue(TEXT("RoughUnderFar"), CVarRoughUnderFar.GetValueOnGameThread());
		Course->GroundMat->SetScalarParameterValue(TEXT("RoughVary"), FMath::Max(0.f, CVarRoughVary.GetValueOnGameThread()));
	}
	Course->GroundMat->SetVectorParameterValue(TEXT("TurfTint_fringe"), otg::Palette::Factor(TEXT("fringe"))*Local(TEXT("fringe")));
	Course->GroundMat->SetVectorParameterValue(TEXT("TurfTint_native"), otg::Palette::Factor(TEXT("native"))*Local(TEXT("native")));
	// (the bunkers' sand: darker and warmer than made - golf sims that read as real keep it a mid tan, near
	// white it glared beside the turf and its grain was lost)
	{
		const float L = FMath::Max(0.f, CVarPalSand.GetValueOnGameThread()), Y = FMath::Clamp(CVarPalSandYellow.GetValueOnGameThread(), 0.f, 1.f);
		Course->GroundMat->SetVectorParameterValue(TEXT("TurfTint_bunker"), FLinearColor(L * FMath::Max(0.f, CVarPalSandRed.GetValueOnGameThread()), L * (1.f - 0.1f * Y), L * (1.f - 0.35f * Y), 1.f));
	}
	// (the first cut's band, the mown turf's ground: as wide as the grass has it, 0 when it's off)
	if (Grass.IsValid()) Course->GroundMat->SetScalarParameterValue(TEXT("FirstCutM"), otg::FGrass::FirstCutM(Grass->Kinds()));
}

// Each kind's materials tinted as its colour is: our turf by its Tint (a multiplier on the green it
// draws: the palette's colour for its cut, then the designer's hue, strength, brightness); a
// Megascans plant by its Base Color Controls (strength and brightness only)
void FOTGCourseTurf::TintGrass()
{
	TintGround();
	auto Local=[this](const FString& Slot,const otg::FGrassKind& Kind)
	{
		return Course->Scenery && Kind.Biome<0 && !Kind.bAdded ? Course->Scenery->GrassTint(Slot) : FLinearColor::White;
	};
	if (!Grass.IsValid()) return;
	const FLinearColor TurfGreen(0.06f, 0.09f, 0.022f);
	// (the first cut's width, which the rough leaves to it - 0 when it's off: the rough to the fairway)
	const float FirstCut = otg::FGrass::FirstCutM(Grass->Kinds());
	for (const otg::FGrassKind& K : Grass->Kinds())
		if (const TArray<FOTGCourseTurf::FGrassTint>* Ts = GrassTints.Find(K.Name))
			for (const FOTGCourseTurf::FGrassTint& T : *Ts)
			{
				UMaterialInstanceDynamic* M = T.M.Get();
				if (!M) continue;
				if (T.bMod)
				{
					// (its own colours, turned as the designer turned them: the material does it, whatever they are)
					M->SetVectorParameterValue(TEXT("Turn"), FLinearColor(K.Hue / 360.f, K.Sat, K.Bright, 0.f));
					continue;
				}
				if (!T.GtSurface.IsEmpty())
				{
					// (the golf turf pack's tufts: their root and tip scaled so their mean is the palette's colour for
					// their surface, turned as the designer turned the kind)
					const FLinearColor P = otg::Palette::Of(T.GtSurface)*Local(T.GtSurface,K);
					const FLinearColor Mean = (T.Base + T.BaseThrough) * 0.5f;
					const FLinearColor F = FLinearColor(P.R / FMath::Max(Mean.R, 0.002f), P.G / FMath::Max(Mean.G, 0.002f), P.B / FMath::Max(Mean.B, 0.002f), 1.f) * K.TintFor(P) * ModTurfTint(T.GtSurface);
					M->SetVectorParameterValue(TEXT("Root Color"), T.Base * F);
					M->SetVectorParameterValue(TEXT("Tip Color"), T.BaseThrough * F);
					continue;
				}
				if (T.bGs)
				{
					// (Greensward's: its root and tip in the palette's colour for its cut, lifted to read as
					// light as our blades would - its dense blades shade each other - turned as the designer
					// turned the kind)
					const FString S = otg::Palette::SurfaceOf(K.BaseName());
					const FLinearColor Tn = K.TintFor(TurfGreen) * (S.IsEmpty() ? FLinearColor::White : otg::Palette::Factor(S) * Local(S,K) * CVarPalMat.GetValueOnGameThread() * MatLit(S) * ModTurfTint(S));
					M->SetVectorParameterValue(TEXT("RootColour"), T.Base * Tn);
					M->SetVectorParameterValue(TEXT("TipColour"), T.BaseThrough * Tn);
					// (and its dry blades - a tenth of the deep rough's mats, Dry10 - a straw of the tips' own colour
					// and lightness: Greensward's own straw, 0.36 0.29 0.13, is five times as light as the palette's
					// green and twenty times the aerial photo's - the deep rough read pale and grey over its ground)
					M->SetVectorParameterValue(TEXT("DryColour"), T.BaseThrough * Tn * MatStraw());
					continue;
				}
				if (!T.bFab)
				{
					const FString S = otg::Palette::SurfaceOf(K.BaseName());
					const float Cut1 = K.Name == TEXT("cut1") ? CVarPalCut1.GetValueOnGameThread() : 1.f;
					const FLinearColor CutTint = K.Name == TEXT("cut1") ? PhotoCutTint(otg::Palette::Of(TEXT("rough"))) : FLinearColor::White;
					const FLinearColor Trim = S == TEXT("rough") ? FLinearColor(CVarPalRoughRed.GetValueOnGameThread(), 1.f, 1.f) * BladeLit() : FLinearColor::White;
					// (in a missing mod's place: as the game's own tall wild grass is coloured)
					const otg::FGrassKind* Wild = K.IsMod() ? otg::FGrass::DefaultKinds().FindByPredicate([](const otg::FGrassKind& X) { return X.Name == TEXT("native"); }) : nullptr;
					M->SetVectorParameterValue(TEXT("Tint"), (Wild ? *Wild : K).TintFor(TurfGreen) * (S.IsEmpty() ? FLinearColor::White : otg::Palette::Factor(S) * Local(S,K) * Cut1 * Trim * CutTint * ModTurfTint(K.Name == TEXT("cut1") ? K.Name : S)));
					M->SetScalarParameterValue(TEXT("FirstCutM"), FirstCut);
					M->SetScalarParameterValue(TEXT("RoughVary"), FMath::Max(0.f, CVarRoughVary.GetValueOnGameThread()));
					// (the fairways' and greens' blades take the look their ground does: SetTurfLook)
					M->SetVectorParameterValue(TEXT("TurfTint"), TurfLookTint(K.Name));
					continue;
				}
				// (Base Color Controls: the first how strong the colour is - under 1 paler, washing out;
				// the second how bright. Their tints hardly turn the hue, so a plant keeps its own: the
				// designer says so. Kept within what reads as grass)
				const float X = K.Sat < 1 ? 1.f - (1.f - K.Sat) * 0.5f : 1.f + (K.Sat - 1.f) * 0.4f;   // (0.7 .. 1.24: past it, neon)
				const float Y = K.Bright < 1 ? 1.f - (1.f - K.Bright) * 0.7f : 1.f + (K.Bright - 1.f) * 0.33f;   // (0.65 .. 1.2)
				// (in the deep rough, as light as its ground: NativePlantLight - their tints change nothing seen, lit
				// mostly through and from behind; their blades' backs and the light through them brought down too)
				const bool bNative = K.Masks.Num() && K.Masks[0] == TEXT("native");
				const bool bCard = bNative && M->Parent && M->Parent->GetName().EndsWith(TEXT("_Billboard"));
				const float L = (bNative ? NativePlantLight() : 1.f) * (bCard ? FMath::Max(0.f, CVarFarPlantLight.GetValueOnGameThread()) : 1.f);
				const float Xs = (bNative ? FMath::Max(0.f, CVarNativePlantSat.GetValueOnGameThread()) : 1.f) * (bCard ? FMath::Max(0.f, CVarFarPlantSat.GetValueOnGameThread()) : 1.f);
				M->SetVectorParameterValue(TEXT("Base Color Controls"), FLinearColor(T.Controls.R * X * Xs, T.Controls.G * Y * L, T.Controls.B, T.Controls.A));
				M->SetVectorParameterValue(TEXT("Translucency Controls"), FLinearColor(T.ThroughControls.R * Xs, T.ThroughControls.G * Y * L, T.ThroughControls.B, T.ThroughControls.A));
				M->SetVectorParameterValue(TEXT("Base Color Controls Leaf Backside"), FLinearColor(T.BackControls.R, T.BackControls.G * PlantBackLight(Y * L), T.BackControls.B, T.BackControls.A));
			}
}

bool FOTGCourseTurf::FindSurface(const FString& Mask, const FVector& From, FVector& Out, double InsideM) const
{
	return Grass.IsValid() && Grass->FindSurface(Mask, From, Out, InsideM);
}

bool FOTGCourseTurf::FindGrass(const FString& Kind, const FVector& From, FVector& Out) const
{
	return Grass.IsValid() && Grass->FindNear(Kind, From, Out);
}

bool FOTGCourseTurf::SaveGrassKinds(FString* Where, const FString& Dir) const
{
	if (!Grass.IsValid() || !Course->Data) return false;
	const FString To = Dir.IsEmpty() ? Course->Data->ExportDir : Dir;
	if (Where) *Where = FPaths::Combine(To, TEXT("grass.json"));
	IFileManager::Get().MakeDirectory(*To, true);
	return otg::FGrass::SaveKinds(To, GrassKinds());
}

TArray<FString> FOTGCourseTurf::GrassPlants() const
{
	TSet<FString> Folders;
	for (const FAssetData& A : AssetsUnder(TEXT("/Game/Fab/Megascans/Plants"), UStaticMesh::StaticClass()))
	{
		// (/Game/Fab/Megascans/Plants/<folder>/...)
		TArray<FString> Bits;
		A.PackagePath.ToString().ParseIntoArray(Bits, TEXT("/"));
		if (Bits.Num() >= 5) Folders.Add(Bits[4]);
	}
	TArray<FString> Out = Folders.Array();
	Out.Sort();
	Out.Insert(otg::mods::GrassTypes(), 0);   // (the player's own first)
	// (and KiteDemo's and Greenleaf's, where the pack is in the game)
	IAssetRegistry& AR = FAssetRegistryModule::GetRegistry();
	for (const otgkite::FPlant& P : otgkite::Plants())
		if (AR.GetAssetByObjectPath(FSoftObjectPath(P.Meshes[0])).IsValid()) Out.Add(P.Key);
	return Out;
}

float FOTGCourseTurf::GrassHeightCm(const FString& Kind) const
{
	if (!Grass.IsValid()) return 0;
	const int32 I = Grass->Kinds().IndexOfByPredicate([&](const otg::FGrassKind& K) { return K.Name == Kind; });
	return I == INDEX_NONE ? 0 : Grass->MeshHeightCm(I);
}

void FOTGCourseTurf::SetTurfLook(const FString& Surface, const FOTGTurfLook& Look)
{
	TurfLooks.Add(Surface, Look);
	if (!Course->GroundMat) return;
	ApplyTurfTexture(Surface);
	TintGrass();   // (the ground, and the blades mown on it)
}

TArray<FString> FOTGCourseTurf::TurfSlots()
{
	return { TEXT("fairway"), TEXT("tee"), TEXT("green"), TEXT("fringe"), TEXT("cut1"), TEXT("rough"), TEXT("native") };
}

// (a Fab grass surface's colour, normal and ORM maps - T_<id>_4K_B, _N, _ORM when it has all three, else
// its 2K ones (make_game_assets.py fab_turf_maps packs the same) - or none. OTG.Turf.4K 0: the 2K ones)
static TAutoConsoleVariable<int32> CVarTurf4K(TEXT("OTG.Turf.4K"), 1, TEXT("Prefer 4K grass and bunker maps when available (0 uses 2K). Read when the course loads."));
// The golf turf pack (Content/GolfTurf: a surface for each part of a hole - tee, fairway, green, fringe, the
// approach, the first cut, the rough - and the banks' sand): its colour, normal and packed occlusion /
// roughness / height maps, T_GT_<name>_BC, _N, _ORH (the ground reads only the colour and normal: its
// roughness comes from the colour - build_course.py read_r). Picked by the key "GolfTurf_<name>"
static const TCHAR* GolfTurfPrefix = TEXT("GolfTurf_");
static bool GolfTurfMaps(const FString& Name, UTexture* Out[3])
{
	static const TCHAR* Suffix[3] = { TEXT("BC"), TEXT("N"), TEXT("ORH") };
	for (int32 i = 0; i < 3; i++)
	{
		const FString A = FString::Printf(TEXT("T_GT_%s_%s"), *Name, Suffix[i]);
		Out[i] = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/GolfTurf/Textures/%s.%s"), *A, *A));
	}
	return Out[0] && Out[1] && Out[2];
}

// OpenTeeGolf's cuts (make_grass_textures.py). These are also the material's
// defaults, so the cooker includes them even when a course picks another grass.
static const TCHAR* OwnCuts[][2] = {
	{ TEXT("tee"), TEXT("Big Splash Golf tee box") }, { TEXT("fairway"), TEXT("Big Splash Golf fairway") },
	{ TEXT("fringe"), TEXT("Big Splash Golf fringe") }, { TEXT("green"), TEXT("Big Splash Golf putting green") },
	{ TEXT("rough"), TEXT("Big Splash Golf rough") }, { TEXT("native"), TEXT("Big Splash Golf deep rough") },
	{ TEXT("bentgrass"), TEXT("Creeping bentgrass (fine cut)") }, { TEXT("bermuda"), TEXT("Bermudagrass (short cut)") },
	{ TEXT("ryegrass"), TEXT("Perennial ryegrass (fairway)") }, { TEXT("fescue"), TEXT("Fine fescue (rough)") } };

// Keep colour and relief at the same resolution. Resolve both names before
// loading either texture, so missing 4K content falls back as a pair.
static bool GroundPair(const FString& Stem, UTexture** Out)
{
	IAssetRegistry& AR = FAssetRegistryModule::GetRegistry();
	static const TCHAR* Suffix[] = { TEXT("color"), TEXT("normal") };
	FAssetData Pair[2];
	for (int32 i = 0; i < 2; ++i)
	{
		const FString Name = FString::Printf(TEXT("T_%s_%s"), *Stem, Suffix[i]);
		Pair[i] = AR.GetAssetByObjectPath(FSoftObjectPath(FString::Printf(TEXT("%s/Textures/%s.%s"), Runtime, *Name, *Name)));
		if (!Pair[i].IsValid()) return false;
	}
	if (Out)
	{
		Out[0] = Cast<UTexture>(Pair[0].GetAsset());
		Out[1] = Cast<UTexture>(Pair[1].GetAsset());
		if (!Out[0] || !Out[1]) return false;
		UE_LOG(LogOTGRuntimeCourse, Verbose, TEXT("Ground texture pair: %s"), *Stem);
	}
	return true;
}

static bool OwnCutMaps(const FString& Slot, UTexture** Out = nullptr)
{
	const FString Stem = TEXT("OTG_") + Slot;
	if (Out) Out[2] = nullptr;   // the ground computes roughness from the blade colour
	return (CVarTurf4K.GetValueOnGameThread() && GroundPair(Stem + TEXT("_4K"), Out)) || GroundPair(Stem, Out);
}

static bool TurfTextureMaps(const FString& Folder, UTexture* Out[3])
{
	if (Folder.StartsWith(TEXT("OTG_")))
	{
		for (const auto& Cut : OwnCuts)
			if (Folder == FString(TEXT("OTG_")) + Cut[0]) return OwnCutMaps(Cut[0], Out);
		return false;
	}
	if (Folder.StartsWith(GolfTurfPrefix)) return GolfTurfMaps(Folder.RightChop(FCString::Strlen(GolfTurfPrefix)), Out);
	UTexture* K4[3] = { nullptr, nullptr, nullptr };
	UTexture* K2[3] = { nullptr, nullptr, nullptr };
	for (const FAssetData& A : AssetsUnder(*(TEXT("/Game/Fab/Megascans/Surfaces/") + Folder), UTexture2D::StaticClass()))
	{
		const FString N = A.AssetName.ToString();
		UTexture** Set = N.Contains(TEXT("_4K_")) ? K4 : N.Contains(TEXT("_2K_")) ? K2 : nullptr;
		if (!Set) continue;
		const int32 I = N.EndsWith(TEXT("K_B")) ? 0 : N.EndsWith(TEXT("K_N")) ? 1 : N.EndsWith(TEXT("K_ORM")) ? 2 : -1;
		if (I >= 0 && !Set[I]) Set[I] = Cast<UTexture>(A.GetAsset());
	}
	const bool b4 = CVarTurf4K.GetValueOnGameThread() != 0 && K4[0] && K4[1] && K4[2];
	for (int32 i = 0; i < 3; i++) Out[i] = b4 ? K4[i] : K2[i];
	return Out[0] && Out[1] && Out[2];
}

// The sands a bunker can have (the course editor's Grass tab, turf.json "bunker": {"texture": key}): the game's
// raked sand (key "", make_bunker_texture.py), the golf turf pack's, and the Fab sand surfaces - each with the
// metres one copy of it covers on the ground (Bunker_TileM, build_course.py). The colour is divided by the
// raked sand's mean whichever is picked, so each keeps its own colour against it (OTG.Palette.Sand still tints)
struct FOTGSand { const TCHAR* Key; const TCHAR* Name; float TileM; };
static const FOTGSand Sands[] = {
	{ TEXT("GolfTurf_Sand"), TEXT("Golf turf: sand"), 2.5f },
	{ TEXT("Bright_Desert_Sand_sjzkfega"), TEXT("Bright desert sand"), 2.f },
	{ TEXT("Rippled_Sand_vd3lecfs"), TEXT("Rippled sand"), 2.f },
	{ TEXT("Thai_Beach_Sand_tgrhebdk"), TEXT("Beach sand"), 2.f } };

TArray<TPair<FString, FString>> FOTGCourseTurf::SandTextures()
{
	TArray<TPair<FString, FString>> Out;
	for (const FOTGSand& S : Sands)
		if (SandPreview(S.Key)) Out.Emplace(S.Key, S.Name);
	return Out;
}

UTexture* FOTGCourseTurf::SandPreview(const FString& Key)
{
	if (Key.IsEmpty())
	{
		UTexture* Maps[2];
		return (CVarTurf4K.GetValueOnGameThread() && GroundPair(TEXT("bunker_4K"), Maps)) || GroundPair(TEXT("bunker"), Maps) ? Maps[0] : nullptr;
	}
	UTexture* M[3];
	return TurfTextureMaps(Key, M) ? M[0] : nullptr;
}

FString FOTGCourseTurf::SavedSand(float* Size) const
{
	FString Key;
	if (Size) *Size = 1.f;
	if (!Course->Data) return Key;
	const TSharedPtr<FJsonValue> V = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("turf.json")));
	const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
	const TSharedPtr<FJsonObject>* B = nullptr;
	if (O.IsValid() && O->TryGetObjectField(TEXT("bunker"), B) && B && B->IsValid())
	{
		(*B)->TryGetStringField(TEXT("texture"), Key);
		double D;
		if (Size && (*B)->TryGetNumberField(TEXT("size"), D)) *Size = FMath::Clamp(float(D), SandSizeLo, SandSizeHi);
	}
	return Key;
}

float FOTGCourseTurf::SandTileM(const FString& Key)
{
	for (const FOTGSand& S : Sands) if (Key == S.Key) return S.TileM;
	// (the raked sand's: the ground material's own, from bunker.json - build_course.py)
	float M = 5.4f;
	if (UMaterialInterface* G = Load<UMaterialInterface>(TEXT("M_CourseGround_Runtime")))
		G->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Bunker_TileM")), M);
	return M;
}

static TAutoConsoleVariable<int32> CVarBunkerStyle(TEXT("OTG.Bunker.Style"), 0,
	TEXT("Bunker finish on course load: 0 automatic, 1 parkland, 2 coastal, 3 links, 4 desert"));

void FOTGCourseTurf::ApplyBunkerTexture()
{
	UMaterialInstanceDynamic* M = Course->GroundMat;
	if (!M) return;
	float Size = 1.f;
	FString Key = SavedSand(&Size);
	UTexture* Maps[3] = { nullptr, nullptr, nullptr };
	const FOTGSand* Picked = nullptr;
	for (const FOTGSand& S : Sands) if (Key == S.Key) Picked = &S;
	if (Picked && TurfTextureMaps(Key, Maps))
	{
		UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Bunkers: %s, %.0f%% size"), Picked->Name, Size * 100.f);
	}
	else
	{
		if (!Key.IsEmpty()) UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Bunkers: no sand %s in the game - its own raked sand"), *Key);
		Key.Empty();
		// (the ground material already carries the raked sand's 2K pair)
		if (!CVarTurf4K.GetValueOnGameThread() || !GroundPair(TEXT("bunker_4K"), Maps)) Maps[0] = Maps[1] = nullptr;
	}
	if (Maps[0] && Maps[1])
	{
		M->SetTextureParameterValue(TEXT("Bunker_Colour"), Maps[0]);
		M->SetTextureParameterValue(TEXT("Bunker_Normal"), Maps[1]);
	}
	// (a mod's sand over any of them, with the picked one's bumps if it has none: OTGMods.h)
	if (UTexture2D* Own = otg::mods::Picture(TEXT("sand"))) M->SetTextureParameterValue(TEXT("Bunker_Colour"), Own);
	if (UTexture2D* Own = otg::mods::Picture(TEXT("sand_normal"))) M->SetTextureParameterValue(TEXT("Bunker_Normal"), Own);
	M->SetScalarParameterValue(TEXT("Bunker_TileM"), SandTileM(Key) * Size);
	int32 Style = CVarBunkerStyle.GetValueOnGameThread();
	if (Style < 1 || Style > 4)
	{
		const FString& Name = Course->Data->CourseName;
		const bool bCoastal = FPaths::FileExists(FPaths::Combine(Course->Data->ExportDir, TEXT("sea.glb")));
		if (Key.Contains(TEXT("Desert")) || Name.Contains(TEXT("Desert"))) Style = 4;
		else if (Name.Contains(TEXT("Links"))) Style = 3;
		else if (Key.IsEmpty() && Course->Scenery && Course->Scenery->IsLinks()) Style = 3;
		else if (bCoastal || Key.Contains(TEXT("Beach"))) Style = 2;
		else if (Course->Scenery && Course->Scenery->IsDry()) Style = 4;
		else if (Course->Scenery && Course->Scenery->IsLinks()) Style = 3;
		else Style = 1;
	}
	M->SetScalarParameterValue(TEXT("BunkerStyle"), float(Style));
}

// Only used for slots with no saved choice. Keep the turf pack as a fallback
// for older content and for the first cut.
static TAutoConsoleVariable<int32> CVarRoughPack(TEXT("OTG.Turf.RoughPack"), 1, TEXT("Use grass textures under rough and deep rough where a course has none picked (0 uses the baked rough instead)"));

FOTGTurfLook FOTGCourseTurf::DefaultTurfLook(const FString& Slot)
{
	static const TMap<FString, FString> Pack = {
		{ TEXT("fairway"), TEXT("Fairway") }, { TEXT("tee"), TEXT("Tee") }, { TEXT("green"), TEXT("Green") },
		{ TEXT("fringe"), TEXT("Fringe") }, { TEXT("cut1"), TEXT("SemiRough") }, { TEXT("rough"), TEXT("Rough") }, { TEXT("native"), TEXT("Rough") } };
	FOTGTurfLook L;
	const FString* N = Pack.Find(Slot);
	if (!N || ((Slot == TEXT("rough") || Slot == TEXT("native")) && CVarRoughPack.GetValueOnGameThread() == 0)) return L;
	if (OwnCutMaps(Slot))
	{
		L.Texture = TEXT("OTG_") + Slot;
		return L;
	}
	const FString Key = GolfTurfPrefix + *N;
	if (TurfPreview(Key)) L.Texture = Key;
	return L;
}

// A grass surface's colour map, the one the game uses (4K or 2K): the course editor's picture of it
UTexture* FOTGCourseTurf::TurfPreview(const FString& Folder)
{
	UTexture* M[3];
	return TurfTextureMaps(Folder, M) ? M[0] : nullptr;
}

UMaterialInterface* FOTGCourseTurf::TurfMixPreviewMaterial()
{
	return Load<UMaterialInterface>(TEXT("M_TurfMixPreview"));
}

UTexture* FOTGCourseTurf::TurfOwnPreview(const FString& Slot, FString* Folder)
{
	if (Folder) Folder->Empty();
	if (Slot == TEXT("rough") || Slot == TEXT("native"))
	{
		const FString Key = DefaultTurfLook(Slot).Texture;
		if (Key.IsEmpty()) return Find<UTexture2D>(TEXT("T_rough_baked_color"));
		if (Folder) *Folder = Key;
		return TurfPreview(Key);
	}
	UMaterialInterface* M = Load<UMaterialInterface>(TEXT("M_CourseGround_Runtime"));
	UTexture* T = nullptr;
	if (!M || !M->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(*FString::Printf(TEXT("Turf_%s_Colour"), *Slot))), T) || !T) return nullptr;
	// (/Game/Fab/Megascans/Surfaces/<folder>/..., or the golf turf pack's /Game/GolfTurf/Textures/T_GT_<name>_BC)
	TArray<FString> Bits;
	T->GetPathName().ParseIntoArray(Bits, TEXT("/"));
	if (Folder && Bits.Num() >= 5 && Bits[1] == TEXT("Fab") && Bits[3] == TEXT("Surfaces")) *Folder = Bits[4];
	const FString N = T->GetName();
	if (N == FString::Printf(TEXT("T_OTG_%s_color"), *Slot))
	{
		if (Folder) *Folder = TEXT("OTG_") + Slot;
		UTexture* Maps[3];
		if (OwnCutMaps(Slot, Maps)) return Maps[0];
	}
	if (Folder && Bits.Num() >= 3 && Bits[1] == TEXT("GolfTurf") && N.StartsWith(TEXT("T_GT_")) && N.EndsWith(TEXT("_BC")))
		*Folder = GolfTurfPrefix + N.Mid(5, N.Len() - 8);
	return T;
}

// The Fab grass surfaces the game has (Content/Fab/Megascans/Surfaces/<folder>, with their 2K or 4K maps), named for
// how each looks (picked from their colour maps); one not named here from its folder: "Grass_Cut_ogiqw0" is
// "Grass cut", a second of a name "Grass cut 2"
static const TMap<FString, FString>& TurfTextureNames()
{
	static const TMap<FString, FString> N = {
		{ TEXT("Artificial_Turf_pgbfwes0"), TEXT("Artificial turf") },
		{ TEXT("Cut_Grass_sfenffsa"), TEXT("Mown, dark olive") },
		{ TEXT("Grass_Cut_ogiqB0"), TEXT("Mown, pale and smooth") },
		{ TEXT("Grass_Cut_ogiqE0"), TEXT("Mown, pale with dark flecks") },
		{ TEXT("Grass_Cut_ogiqi0"), TEXT("Mown, olive with clippings") },
		{ TEXT("Grass_Cut_ogiqo0"), TEXT("Mown, pale with fallen leaves") },
		{ TEXT("Grass_Cut_ogiqr20"), TEXT("Mown, even olive") },
		{ TEXT("Grass_Cut_ogiqw0"), TEXT("Mown, pale lime") },
		{ TEXT("Grass_Cut_ogiqz0"), TEXT("Mown, palest lime") },
		{ TEXT("Grass_Cut_pftoA0"), TEXT("Mown, green with broad blades") },
		{ TEXT("Grass_Cut_pftoc0"), TEXT("Mown, green with worn spots") },
		{ TEXT("Grass_Cut_pftoe0"), TEXT("Mown, green with a bare patch") },
		{ TEXT("Grass_Cut_pftoh0"), TEXT("Mown, green with straw") },
		{ TEXT("Grass_Cut_pftoj0"), TEXT("Mown, green with sandy spots") },
		{ TEXT("Grass_Cut_pftom0"), TEXT("Mown, green and scuffed") },
		{ TEXT("Grass_Cut_pftoo0"), TEXT("Mown, even green") },
		{ TEXT("Grass_Cut_pftor0"), TEXT("Mown, bright green") },
		{ TEXT("Grass_Cut_pftov0"), TEXT("Mown, green and straw mix") },
		{ TEXT("Grass_Cut_pftox0"), TEXT("Mown, green with dark spots") },
		{ TEXT("Grass_Cut_pjvqk0"), TEXT("Mown, dark lush green") },
		{ TEXT("Grass_Cut_pjvtA20"), TEXT("Mown, dry and tan") },
		{ TEXT("Grass_Cut_pjvxx0"), TEXT("Mown, deep green") },
		{ TEXT("Grass_Cut_pjxmF0"), TEXT("Mown, light green with clippings") },
		{ TEXT("Grass_Cut_pjxmK0"), TEXT("Mown, dry khaki") },
		{ TEXT("Grass_Cut_pjxmz0"), TEXT("Mown, light even green") },
		{ TEXT("Grass_Cut_pkhg40"), TEXT("Mown, khaki with green tufts") },
		{ TEXT("Grass_Cut_pkhgf0"), TEXT("Mown, green with yellow leaves") },
		{ TEXT("Grass_Cut_qhCjU0"), TEXT("Dormant brown") },
		{ TEXT("Grass_pe1jvwp0"), TEXT("Grass and clover") },
		{ TEXT("Lawn_Grass_tkynejer"), TEXT("Lawn with thatch") },
		{ TEXT("Uncut_Grass_ngspM0"), TEXT("Long, muddy and stony") },
		{ TEXT("Uncut_Grass_oiloS0"), TEXT("Long, lime") },
		{ TEXT("Uncut_Grass_oilpq0"), TEXT("Long, green tufts") },
		{ TEXT("Uncut_Grass_oilpt0"), TEXT("Long, bright green") },
		{ TEXT("Uncut_Grass_oilpt20"), TEXT("Long, even green") },
		{ TEXT("Uncut_Grass_pftpn0"), TEXT("Long, olive") },
		{ TEXT("Uncut_Grass_pjvsF0"), TEXT("Sparse and dry") },
		{ TEXT("Uncut_Grass_pjwiz0"), TEXT("Long, dark with straw") },
		{ TEXT("Wild_Grass_oilo30"), TEXT("Wild, lime") },
		{ TEXT("Wild_Grass_oiloL0"), TEXT("Wild, thick blades") },
		{ TEXT("Wild_Grass_oilpd0"), TEXT("Wild, bright green") },
		{ TEXT("Wild_Grass_pjwgW0"), TEXT("Weeds and seed heads") },
		{ TEXT("Wild_Grass_rm5kpfp0"), TEXT("Clover and ivy") },
		{ TEXT("Wild_Grass_sfknaeoa"), TEXT("Wild, dark and scrubby") },
		{ TEXT("Wild_Grass_sg3jahsk"), TEXT("Wild, dark meadow") },
	};
	return N;
}

TArray<TPair<FString, FString>> FOTGCourseTurf::TurfTextures()
{
	TMap<FString, int32> Maps;
	for (const FAssetData& A : AssetsUnder(TEXT("/Game/Fab/Megascans/Surfaces"), UTexture2D::StaticClass()))
	{
		const FString N = A.AssetName.ToString();
		if (!N.EndsWith(TEXT("K_B")) && !N.EndsWith(TEXT("K_N")) && !N.EndsWith(TEXT("K_ORM"))) continue;
		if (!N.Contains(TEXT("_2K_")) && !N.Contains(TEXT("_4K_"))) continue;
		TArray<FString> Bits;
		A.PackagePath.ToString().ParseIntoArray(Bits, TEXT("/"));
		if (Bits.Num() >= 5 && (Bits[4].Contains(TEXT("Grass")) || Bits[4].Contains(TEXT("Turf")))) Maps.FindOrAdd(Bits[4])++;
	}
	TArray<FString> Folders;
	for (const auto& P : Maps) if (P.Value >= 3) Folders.Add(P.Key);   // (a full set at either size: TurfTextureMaps)
	Folders.Sort();
	TArray<TPair<FString, FString>> Out;
	TMap<FString, int32> Seen;
	for (const FString& F : Folders)
	{
		if (const FString* Named = TurfTextureNames().Find(F)) { Out.Add(TPair<FString, FString>(F, *Named)); continue; }
		FString L = F;
		int32 Us;
		if (L.FindLastChar(TEXT('_'), Us)) L = L.Left(Us);
		L = L.Replace(TEXT("_"), TEXT(" ")).ToLower();
		if (L.Len()) L[0] = FChar::ToUpper(L[0]);
		const int32 n = ++Seen.FindOrAdd(L);
		Out.Add(TPair<FString, FString>(F, n > 1 ? FString::Printf(TEXT("%s %d"), *L, n) : L));
	}
	// (in the order of their names: the mown ones together, the long ones, the wild ones)
	Out.StableSort([](const TPair<FString, FString>& A, const TPair<FString, FString>& B) { return A.Value < B.Value; });
	// The game's own cuts, then the golf turf pack, in the order of a hole.
	static const TCHAR* Golf[][2] = {
		{ TEXT("Tee"), TEXT("Golf turf: tee box") }, { TEXT("Fairway"), TEXT("Golf turf: fairway") },
		{ TEXT("ForeGreen"), TEXT("Golf turf: approach") }, { TEXT("Fringe"), TEXT("Golf turf: fringe") },
		{ TEXT("Green"), TEXT("Golf turf: green") }, { TEXT("SemiRough"), TEXT("Golf turf: first cut") },
		{ TEXT("Rough"), TEXT("Golf turf: rough") } };
	IAssetRegistry& AR = FAssetRegistryModule::GetRegistry();
	TArray<TPair<FString, FString>> G;
	for (const auto& Cut : OwnCuts)
		if (OwnCutMaps(Cut[0])) G.Emplace(FString(TEXT("OTG_")) + Cut[0], Cut[1]);
	for (const auto& X : Golf)
	{
		const FString A = FString::Printf(TEXT("T_GT_%s_BC"), X[0]);
		if (AR.GetAssetByObjectPath(FSoftObjectPath(FString::Printf(TEXT("/Game/GolfTurf/Textures/%s.%s"), *A, *A))).IsValid())
			G.Add(TPair<FString, FString>(GolfTurfPrefix + FString(X[0]), X[1]));
	}
	Out.Insert(G, 0);
	return Out;
}

// A mown surface's ground texture, as its look has it (the ground material's Turf_<slot>_Colour, _Normal,
// _ORM: build_course.py TURF_SLOTS): a Fab surface's maps, or the material's own
void FOTGCourseTurf::ApplyTurfTexture(const FString& Slot)
{
	UMaterialInstanceDynamic* M = Course->GroundMat;
	if (!M || !TurfSlots().Contains(Slot)) return;
	const FOTGTurfLook* L = TurfLooks.Find(Slot);
	UTexture* Maps[3];
	const bool bPicked = L && !L->Texture.IsEmpty() && TurfTextureMaps(L->Texture, Maps);
	if (L && !L->Texture.IsEmpty() && !bPicked)
		UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Turf %s: no grass surface %s in the game - its own texture"), *Slot, *L->Texture);
	// A saved colour adjustment can have an empty texture key. The mown
	// surfaces still use their own cut at the selected resolution.
	const bool bMapped = bPicked || (Slot != TEXT("rough") && Slot != TEXT("native") && OwnCutMaps(Slot, Maps));
	// The shader normalizes each map by its mean. Retain a little of the
	// species colour without overriding the course palette or aerial colour.
	FLinearColor Leaf = FLinearColor::White;
	if (bPicked)
	{
		if (L->Texture == TEXT("OTG_bentgrass")) Leaf = FLinearColor(.96f, 1.02f, 1.12f);
		else if (L->Texture == TEXT("OTG_bermuda")) Leaf = FLinearColor(1.09f, 1.f, .91f);
		else if (L->Texture == TEXT("OTG_ryegrass")) Leaf = FLinearColor(.88f, .94f, 1.04f);
		else if (L->Texture == TEXT("OTG_fescue")) Leaf = FLinearColor(1.16f, .99f, 1.10f);
	}
	// (a mod's picture on this surface, in its own colours, whatever the course has: OTGMods.h)
	const FString ModKey = Slot == TEXT("cut1") ? FString(TEXT("first_cut")) : Slot;
	UTexture2D* const ModMaps[2] = { otg::mods::Picture(ModKey), otg::mods::Picture(ModKey + TEXT("_normal")) };
	if (ModMaps[0]) Leaf = ModTurfTint(Slot);
	M->SetVectorParameterValue(FName(*(TEXT("Leaf_") + Slot)), Leaf);
	static const TCHAR* Suffix[3] = { TEXT("Colour"), TEXT("Normal"), TEXT("ORM") };
	for (int32 i = 0; i < 3; i++)
	{
		const FName P(*FString::Printf(TEXT("Turf_%s_%s"), *Slot, Suffix[i]));
		UTexture* T = i < 2 && ModMaps[i] ? ModMaps[i] : bMapped ? Maps[i] : nullptr;
		if (!T && M->GetBaseMaterial()) M->GetBaseMaterial()->GetTextureParameterValue(FHashedMaterialParameterInfo(P), T);
		if (T) M->SetTextureParameterValue(P, T);
	}
	// (the rough's and the tall grass's slots are only read when a texture is picked for them: their own
	// ground otherwise - build_course.py TURF_OPT_IN)
	M->SetScalarParameterValue(FName(*FString::Printf(TEXT("Turf_%s_On"), *Slot)), bPicked || ModMaps[0] ? 1.f : 0.f);
	// The grasses mixed in, in patches (build_course.py: Turf_<slot>_Colour2, _Colour3, each where its noise is over its
	// Mix threshold - 2: none), each its share of the ground (MixShares: equal ones unless set in the
	// course editor). (The rough's and the tall grass's: only over a grass picked for them)
	TArray<FString> Mixed;
	TArray<float> Saved;
	if (L && !ModMaps[0] && (bPicked || (Slot != TEXT("rough") && Slot != TEXT("native"))))
		for (int32 i = 0; i < L->Mix.Num(); i++)
		{
			const FString& X = L->Mix[i];
			UTexture* Mx[3];
			if (Mixed.Num() < 2 && X != L->Texture && TurfTextureMaps(X, Mx)) { Mixed.Add(X); Saved.Add(L->Share.IsValidIndex(i) ? L->Share[i] : -1.f); }
		}
	float Shares[2], Thr[2];
	MixShares(Mixed.Num(), Saved, Shares);
	MixThresholds(Mixed.Num(), Shares, Thr);
	for (int32 k = 0; k < 2; k++)
	{
		const FString N = FString::FromInt(k + 2);
		UTexture* Mx[3] = { nullptr, nullptr, nullptr };
		const bool bOn = Mixed.IsValidIndex(k) && TurfTextureMaps(Mixed[k], Mx);
		// (their colour only: over the main grass's normal and roughness - a shader's 64 textures)
		if (bOn) M->SetTextureParameterValue(FName(*FString::Printf(TEXT("Turf_%s_Colour%s"), *Slot, *N)), Mx[0]);
		M->SetScalarParameterValue(FName(*FString::Printf(TEXT("Turf_%s_Mix%s"), *Slot, *N)), bOn ? Thr[k] : 2.f);
	}
}

// (each grass mixed in: its share of the ground - those saved (under 0: none saved), else equal shares with
// the main grass; each at least 5%, and the main grass keeps at least 5%)
void FOTGCourseTurf::MixShares(int32 Num, const TArray<float>& Saved, float Out[2])
{
	Out[0] = Out[1] = 0;
	Num = FMath::Clamp(Num, 0, 2);
	float Sum = 0;
	for (int32 k = 0; k < Num; k++)
	{
		Out[k] = Saved.IsValidIndex(k) && Saved[k] >= 0 ? FMath::Clamp(Saved[k], 0.05f, 0.95f) : 1.f / (Num + 1);
		Sum += Out[k];
	}
	if (Sum > 0.95f) for (int32 k = 0; k < Num; k++) Out[k] *= 0.95f / Sum;
}

// The thresholds on the patch noise that give those shares. The second grass is drawn first, the third over
// it: so the third covers its share outright, the second its share of what the third leaves. The noise's
// spread (build_course.py's two octaves of value noise, both the same) measured: where it is at each 5%
void FOTGCourseTurf::MixThresholds(int32 Num, const float Shares[2], float Out[2])
{
	static const float Q[21] = { 0.02f, 0.222f, 0.273f, 0.311f, 0.344f, 0.373f, 0.4f, 0.426f, 0.451f, 0.475f, 0.499f, 0.523f, 0.548f, 0.573f, 0.599f, 0.626f, 0.655f, 0.688f, 0.727f, 0.778f, 0.976f };
	// (the threshold leaving a share C of the ground over it)
	auto At = [](float C) {
		const float X = FMath::Clamp(1.f - C, 0.f, 1.f) * 20.f;
		const int32 i = FMath::Min(int32(X), 19);
		return FMath::Lerp(Q[i], Q[i + 1], X - i);
	};
	Out[0] = Out[1] = 2.f;
	if (Num >= 2)
	{
		Out[1] = At(Shares[1]);
		Out[0] = At(Shares[0] / FMath::Max(1.f - Shares[1], 0.05f));
	}
	else if (Num == 1) Out[0] = At(Shares[0]);
}

FLinearColor FOTGCourseTurf::TurfLookTint(const FString& Kind) const
{
	// (a grass kind named for a mown surface - make_turf.py's fairway and green - takes its look)
	const FOTGTurfLook* L = TurfLooks.Find(Kind);
	if (!L || (Kind != TEXT("fairway") && Kind != TEXT("green"))) return FLinearColor::White;
	otg::FGrassKind K;
	K.Hue = L->Hue; K.Sat = L->Sat; K.Bright = L->Bright;
	return K.TintFor(otg::Palette::Of(Kind));
}

TMap<FString, FOTGTurfLook> FOTGCourseTurf::SavedTurfLooks() const
{
	return Course->Data ? ReadTurfLooks(Course->Data->ExportDir) : TMap<FString, FOTGTurfLook>();
}

TMap<FString, FOTGTurfLook> FOTGCourseTurf::ReadTurfLooks(const FString& Dir)
{
	TMap<FString, FOTGTurfLook> Out;
	const TSharedPtr<FJsonValue> V = ReadJson(FPaths::Combine(Dir, TEXT("turf.json")));
	const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
	if (!O.IsValid()) return Out;
	for (const FString& S : TurfSlots())
	{
		const TSharedPtr<FJsonObject>* Lp = nullptr;
		if (!O->TryGetObjectField(S, Lp) || !Lp || !Lp->IsValid()) continue;
		const TSharedPtr<FJsonObject> L = *Lp;
		FOTGTurfLook T;
		double D;
		if (L->TryGetNumberField(TEXT("hue"), D)) T.Hue = FMath::Clamp(float(D), -otg::FGrassKind::HueMax, otg::FGrassKind::HueMax);
		if (L->TryGetNumberField(TEXT("sat"), D)) T.Sat = FMath::Clamp(float(D), otg::FGrassKind::SatLo, otg::FGrassKind::SatHi);
		if (L->TryGetNumberField(TEXT("bright"), D)) T.Bright = FMath::Clamp(float(D), otg::FGrassKind::BrightLo, otg::FGrassKind::BrightHi);
		L->TryGetStringField(TEXT("texture"), T.Texture);
		const TArray<TSharedPtr<FJsonValue>>* M = nullptr;
		if (L->TryGetArrayField(TEXT("mix"), M))
			for (const TSharedPtr<FJsonValue>& X : *M) if (X.IsValid() && !X->AsString().IsEmpty() && T.Mix.Num() < 2) T.Mix.AddUnique(X->AsString());
		// (their shares, in percent: "share", by "mix"'s order)
		const TArray<TSharedPtr<FJsonValue>>* Sh = nullptr;
		if (L->TryGetArrayField(TEXT("share"), Sh))
			for (const TSharedPtr<FJsonValue>& X : *Sh) if (X.IsValid()) T.Share.Add(float(X->AsNumber()) / 100.f);
		Out.Add(S, T);
	}
	return Out;
}

bool FOTGCourseTurf::SaveTurfLooks(FString* Where, const FString& Dir) const
{
	if (!Course->Data) return false;
	const FString To = Dir.IsEmpty() ? Course->Data->ExportDir : Dir;
	const FString File = FPaths::Combine(To, TEXT("turf.json"));
	if (Where) *Where = File;
	IFileManager::Get().MakeDirectory(*To, true);
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	{
		// (the bunkers' sand as the course has it: the course editor picks it)
		const TSharedPtr<FJsonValue> Old = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("turf.json")));
		const TSharedPtr<FJsonObject> OldO = Old.IsValid() ? Old->AsObject() : nullptr;
		const TSharedPtr<FJsonObject>* B = nullptr;
		if (OldO.IsValid() && OldO->TryGetObjectField(TEXT("bunker"), B) && B && B->IsValid()) O->SetObjectField(TEXT("bunker"), *B);
	}
	for (const auto& P : TurfLooks)
	{
		if (P.Value.IsOwn()) continue;
		const TSharedRef<FJsonObject> L = MakeShared<FJsonObject>();
		L->SetNumberField(TEXT("hue"), P.Value.Hue);
		L->SetNumberField(TEXT("sat"), P.Value.Sat);
		L->SetNumberField(TEXT("bright"), P.Value.Bright);
		if (!P.Value.Texture.IsEmpty()) L->SetStringField(TEXT("texture"), P.Value.Texture);
		if (P.Value.Mix.Num())
		{
			TArray<TSharedPtr<FJsonValue>> M;
			for (const FString& X : P.Value.Mix) M.Add(MakeShared<FJsonValueString>(X));
			L->SetArrayField(TEXT("mix"), M);
			if (P.Value.Share.Num())
			{
				TArray<TSharedPtr<FJsonValue>> Sh;
				for (float X : P.Value.Share) Sh.Add(MakeShared<FJsonValueNumber>(FMath::RoundToInt(X * 100.f)));
				L->SetArrayField(TEXT("share"), Sh);
			}
		}
		O->SetObjectField(P.Key, L);
	}
	FString Text;
	FJsonSerializer::Serialize(O, TJsonWriterFactory<>::Create(&Text));
	return FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

TArray<otg::FGrassKind> FOTGCourseTurf::SavedGrassKinds() const
{
	return Course->Data ? otg::FGrass::LoadKinds(Course->Data->ExportDir) : otg::FGrass::DefaultKinds();
}

int32 FOTGCourseTurf::GrassInstances() const
{
	return Grass.IsValid() ? Grass->Instances() : 0;
}

void FOTGCourseTurf::DumpGrassTints() const
{
	for (const auto& KV : GrassTints)
		for (const FOTGCourseTurf::FGrassTint& T : KV.Value)
			if (UMaterialInstanceDynamic* M = T.M.Get())
			{
				FLinearColor V(0, 0, 0, 0);
				M->GetVectorParameterValue(FHashedMaterialParameterInfo(T.bFab ? TEXT("Base Color Tint") : TEXT("Tint")), V);
				UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Tint %s %s (of %s): %s"), *KV.Key, *M->GetName(), M->Parent ? *M->Parent->GetName() : TEXT("-"), *V.ToString());
			}
	TSet<FString> Seen;
	for (const UActorComponent* AC : Course->GetComponents())
		if (const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(AC))
			if (I->GetStaticMesh() && I->GetStaticMesh()->GetPathName().Contains(TEXT("/Fab/")) && !Seen.Contains(I->GetStaticMesh()->GetName()))
			{
				Seen.Add(I->GetStaticMesh()->GetName());
				for (int32 m = 0; m < I->GetNumMaterials(); m++)
					UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Drawn %s slot %d: %s"), *I->GetStaticMesh()->GetName(), m, I->GetMaterial(m) ? *I->GetMaterial(m)->GetName() : TEXT("-"));
			}
}

void FOTGCourseTurf::SetGrassParam(const FString& Kind, const FString& Param, const FLinearColor& V)
{
	if (const TArray<FOTGCourseTurf::FGrassTint>* Ts = GrassTints.Find(Kind))
		for (const FOTGCourseTurf::FGrassTint& T : *Ts) if (UMaterialInstanceDynamic* M = T.M.Get()) M->SetVectorParameterValue(*Param, V);
}

void FOTGCourseTurf::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObjects(TurfMats);
	Collector.AddReferencedObjects(TurfMeshes);
}
