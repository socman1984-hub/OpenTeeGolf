// The runtime course's trees and rocks (see OTGRuntimeCourse.h): drawn from trees.json and
// boulders.json as the tree design has them, and picked and marked for the tree designer.

#include "World/OTGRuntimeCourse.h"
#include "World/OTGTreeHabitat.h"
#include "World/OTGModModels.h"
#include "App/OTGPrefs.h"

#include "Course/OTGCourseData.h"
#include "Physics/OTGPlayCourse.h"
#include "Glb/OTGGlb.h"
#include "World/OTGGrass.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Course/OTGTextures.h"
#include "HAL/IConsoleManager.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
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
#include "App/OTGVideoMemory.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"
#include "World/OTGScenery.h"
#include "World/OTGStructures.h"

// The trees (trees.json): Unreal's own models - each tree one of the three nearest its height
// (picked by its position, so the woods mix), scaled to the game's height within reason, turned
// at random; conifers the pine and spruce models (pines for the pines). As build_course.py does it.
// Then as the course's tree designer has them (UOTGCourseData::ForEachDesignedTree, as the ball's
// trees are): a species drawn with the model picked for it, larger or smaller, fewer or more.
// The woods: where trees stand together - a forest, a copse, a thick line of them - as a mask the
// grass reads ("woods": 1 among them, 0 in the open, OTGGrass Chance), so the shrubs under the trees
// (BuildBushes) fill in the space between the trunks. Made from
// the trees as they're planted (Stands: land cm x, y and the tree's height), 2 m a pixel: a spot is
// in the woods where WoodsCount trees or more stand within WoodsReachM, and near one of them (its
// crown's reach and a little more) - so a lone tree, or a pair, gets none, and the shrubs stop just
// past the woods' outer trees rather than spilling into the open rough.
static void MakeWoods(TMap<FString, otg::FPicture>& Masks, double LandCm, const TArray<FVector3f>& Stands)
{
	Masks.Remove(TEXT("woods"));
	if (Stands.Num() < 3 || LandCm <= 0) return;
	constexpr double CellCm = 200, WoodsReachM = 12, WoodsCount = 3;
	const int32 N = FMath::Clamp(FMath::CeilToInt32(LandCm / CellCm), 16, 4096);
	const double Px = LandCm / N;
	TArray<float> Count, Near;
	Count.SetNumZeroed(N * N);
	Near.SetNumZeroed(N * N);
	for (const FVector3f& S : Stands)
	{
		const double CX = S.X / Px, CY = S.Y / Px;
		// (how many trees reach here; and how near a crown - out to a fifth of its height, at least 4 m, then 2 m more fading)
		const double RCount = WoodsReachM * 100.0 / Px;
		const double RNear = FMath::Max(400.0, 0.2 * S.Z) / Px, Fade = 200.0 / Px;
		const double R = FMath::Max(RCount, RNear + Fade);
		const int32 X0 = FMath::Max(0, FMath::FloorToInt32(CX - R)), X1 = FMath::Min(N - 1, FMath::CeilToInt32(CX + R));
		const int32 Y0 = FMath::Max(0, FMath::FloorToInt32(CY - R)), Y1 = FMath::Min(N - 1, FMath::CeilToInt32(CY + R));
		for (int32 y = Y0; y <= Y1; y++)
			for (int32 x = X0; x <= X1; x++)
			{
				const double D = FMath::Sqrt(FMath::Square(x + 0.5 - CX) + FMath::Square(y + 0.5 - CY));
				const int32 I = y * N + x;
				if (D <= RCount) Count[I] += 1.f;
				Near[I] = FMath::Max(Near[I], float(FMath::Clamp((RNear + Fade - D) / Fade, 0.0, 1.0)));
			}
	}
	otg::FPicture P;
	P.W = P.H = N;
	P.Channels = 1;
	P.Pixels.SetNumUninitialized(N * N);
	int32 In = 0;
	for (int32 i = 0; i < N * N; i++)
	{
		const float W = FMath::SmoothStep(float(WoodsCount) - 1.5f, float(WoodsCount) + 1.f, Count[i]) * Near[i];
		P.Pixels[i] = uint8(FMath::RoundToInt32(W * 255.f));
		In += W > 0.5f;
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Woods (shrubs under the trees): %.1f ha, from %d trees"), In * Px * Px / 1e8, Stands.Num());
	Masks.Add(TEXT("woods"), MoveTemp(P));
}

// Made again, only the models whose trees changed are: a building put on a tree takes that tree's kind out
// and back, not five thousand trees (it stopped the game for four seconds)
void FOTGCourseTrees::BuildTrees()
{
	const double T0 = FPlatformTime::Seconds();
	// (the ones faded now, whole again first: those kept are kept as they were planted)
	SeeThroughKey = TEXT("again");
	SeeThrough(FVector::ZeroVector, FVector::ZeroVector, 0);
	Course->TreesStood = Course->Data->TreesStand();
	// (where each tree stands, for the woods: MakeWoods)
	TArray<FVector3f> Stands;
	ON_SCOPE_EXIT { MakeWoods(Course->MaskPixels, Course->LandCm, Stands); };
	if (!bTreesRead)
	{
		bTreesRead = true;
		const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("trees.json")));
		if (J.IsValid())
			for (const TSharedPtr<FJsonValue>& V : J->AsArray())
			{
				const TSharedPtr<FJsonObject> T = V->AsObject();
				if (!T.IsValid()) continue;
				FOTGCourseTrees::FTreeRec R;
				R.X = T->GetNumberField(TEXT("x")); R.Y = T->GetNumberField(TEXT("y")); R.Z = T->GetNumberField(TEXT("z")); R.H = T->GetNumberField(TEXT("h"));
				T->TryGetStringField(TEXT("kind"), R.Kind);
				TreeRecs.Add(R);
			}
	}
	const auto OldComps = MoveTemp(TreeComps);
	const auto OldMeshComps = MoveTemp(MeshComps);
	const auto OldSigs = MoveTemp(TreeSigs);
	TreeComps.Reset();
	MeshComps.Reset();
	TreeSigs.Reset();
	ON_SCOPE_EXIT { for (UHierarchicalInstancedStaticMeshComponent* C : OldComps) if (C && !TreeComps.Contains(C)) { Course->Parts.Remove(C); C->DestroyComponent(); } };
	SeeThroughMeshes.Reset();
	SeeThroughHidden.Reset();
	SeeThroughKey.Empty();
	TreeCount = 0;
	if (!TreeRecs.Num()) return;
	// (testing: -notreemodels, as if the tree packs weren't in the game)
	const bool bNoModels = FParse::Param(FCommandLine::Get(), TEXT("notreemodels"));
	const TArray<FTreeModel> Broad = bNoModels ? TArray<FTreeModel>() : TreeModels(BroadleafFolders, UE_ARRAY_COUNT(BroadleafFolders), true);
	const TArray<FTreeModel> Cones = bNoModels ? TArray<FTreeModel>() : TreeModels(ConiferFolders, UE_ARRAY_COUNT(ConiferFolders), false);
	TArray<FTreeModel> PineModels, Spruces, Beeches, Hornbeams;
	for (const FTreeModel& M : Cones) (M.Name.Contains(TEXT("pine"), ESearchCase::IgnoreCase) ? PineModels : Spruces).Add(M);
	for (const FTreeModel& M : Broad) (M.Name.Contains(TEXT("Hornbeam"), ESearchCase::IgnoreCase) ? Hornbeams : Beeches).Add(M);
	if (!PineModels.Num()) PineModels = Spruces;
	if (!Spruces.Num()) Spruces = PineModels;
	if (!Beeches.Num()) Beeches = Broad;
	if (!Hornbeams.Num()) Hornbeams = Broad;
	// (none of the tree packs here - the scenery not downloaded yet, or the game built without them: the
	// cartoon's plain shapes, which come with the game itself. The ball still meets every tree: with
	// none drawn it hit things nobody could see)
	if (!Broad.Num() && !Cones.Num())
	{
		UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("No tree models in the game: the trees drawn as plain shapes"));
		DrawnTrees.Reset();
		bTreesAsModels = false;
		BuildToonTrees();
		return;
	}
	const FOTGTreeDesign& Design = Course->Data->TreeDesign;
	// (KiteDemo's models the design uses, where the pack is in the game: else a tree drawn as one is
	// drawn as its species. The mods' trees likewise)
	TMap<FString, TArray<FTreeModel>> KiteModels;
	TSet<FString> Seasonal;   // (the mods' whose leaves turn)
	{
		TSet<FString> Used;
		for (const auto& KV : Design.Species) Used.Add(KV.Value.Model);
		for (const FOTGTreeEdit& E : Design.Trees) Used.Add(E.Model);
		for (const FOTGForest& F : Design.Forests) for (const FOTGForestSpecies& S : F.Preset.Species) Used.Add(S.Model);
		if (!otg::prefs::Cartoon())
			for (const FString& Model : Used)
				for (const otg::mods::FThing* T : otg::mods::TreesOf(Model))
					if (UStaticMesh* M = otg::ModPlantMesh(*T))
					{
						KiteModels.FindOrAdd(Model).Add({ M, double(T->Height) * 100.0 });
						if (T->bSeasons) Seasonal.Add(Model);
					}
		for (const FString& Model : Used)
			for (const TCHAR* Path : otgkite::TreeMeshes(Model))
				if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Path)) KiteModels.FindOrAdd(Model).Add({ M, M->GetBoundingBox().GetSize().Z });
	}
	struct FGroup { TArray<FTransform> Xfs; TArray<FLinearColor> Tints; bool bTinted = false; uint64 Sig = 0; };
	TMap<UStaticMesh*, FGroup> ByMesh;
	DrawnTrees.Reset();
	// (E: the tree's own changes from the designer, if it has any - its species, model, leaf colour)
	auto Place = [&](const FString& InKind, double X, double Y, double Zc, double H, double Scale, const FOTGTreeEdit* E) {
		const FString Kind = E && !E->Kind.IsEmpty() ? E->Kind : InKind;
		const FString Model = E && !E->Model.IsEmpty() ? E->Model : Design.For(Kind).Model;
		const TArray<FTreeModel>* Kite = KiteModels.Find(Model);
		const TArray<FTreeModel>& Pool = Kite && Kite->Num() ? *Kite : Model == TEXT("beech") ? Beeches : Model == TEXT("hornbeam") ? Hornbeams : Model == TEXT("spruce") ? Spruces : Model == TEXT("pine") ? PineModels
			: FOTGTreeDesign::IsConifer(Kind) ? (Pines.Contains(Kind) ? PineModels : Spruces) : Broad;
		if (!Pool.Num()) return;
		TArray<FTreeModel> Near = Pool;
		Near.Sort([H](const FTreeModel& A, const FTreeModel& B) { return FMath::Abs(A.Height - H) < FMath::Abs(B.Height - H); });
		Near.SetNum(FMath::Min(3, Near.Num()));
		const FTreeModel& M = Near[int32(Hash01(X, Y, 3.1) * Near.Num()) % Near.Num()];
		if (!M.Get()) return;
		// (scaled to its height within reason - further when the designer made it bigger or smaller)
		// (a mod's tree is often one model for every size of tree: further still)
		const bool bMod = Kite && Kite->Num() && otg::mods::IsTree(Model);
		const double S = FMath::Clamp(H / FMath::Max(1.0, M.Height), (bMod ? 0.3 : 0.7) * FMath::Min(1.0, Scale), (bMod ? 3.0 : 1.4) * FMath::Max(1.0, Scale)) * (0.92 + 0.16 * Hash01(X, Y, 5.3));
		const double Yaw = Hash01(X, Y, 2.9) * 360;
		FGroup& G = ByMesh.FindOrAdd(M.Mesh);
		const FVector Foot = Course->Data->LevelOrigin + FVector(X, Y, Zc - 10);
		const int32 Instance = G.Xfs.Num();
		G.Xfs.Add(FTransform(FRotator(0, Yaw, 0), Foot, FVector(S)));
		// Designer colours override the natural variation. RGB is a delta
		// from white and the fourth custom channel stays reserved for fading.
		FLinearColor T = E && E->HasColour() ? E->LeafTint() : Course->Scenery
			? otg::wood::FSite(FVector2D(X,Y),M.Height*S,Kind).LeafShift() : FLinearColor(0,0,0,0);
		if (Course->Scenery && (!E || !E->HasColour()))
		{
			T=(T+FLinearColor::White)*Course->Scenery->Profile().Leaf-FLinearColor::White;
			const auto& Site=*Course->Scenery;
			if (Site.SeasonMonth && !FOTGTreeDesign::IsConifer(Kind) && Model != TEXT("pine") && Model != TEXT("spruce") && (!bMod || Seasonal.Contains(Model)))
			{
				const double Stage=Hash01(X,Y,9.57);
				FLinearColor Hue=FLinearColor::White;
				if (Site.Fall())
				{
					const float K=FMath::Clamp(float((Site.SeasonMonth-9)*.42+Stage*.78-.18),0.f,1.f);
					Hue=FMath::Lerp(Hue,FLinearColor(2.35f,.55f+.55f*Stage,.38f),K);
				}
				else if (Site.SeasonMonth<3 || Site.SeasonMonth==12) Hue=FLinearColor(.96f,.73f,.76f);
				else if (Site.SeasonMonth<=5) Hue=FLinearColor(1.13f,1.15f,.89f);
				T=(T+FLinearColor::White)*Hue-FLinearColor::White;
			}
			T.A=0;
		}
		G.Tints.Add(T);
		const double Sig[] = { Foot.X, Foot.Y, Foot.Z, Yaw, S, T.R, T.G, T.B };
		G.Sig = CityHash64WithSeed(reinterpret_cast<const char*>(Sig), sizeof(Sig), G.Sig);
		G.bTinted |= Course->Scenery.IsValid() || (E && E->HasColour());
		FOTGCourseTrees::FDrawn& D = DrawnTrees.AddDefaulted_GetRef();
		Stands.Add(FVector3f(float(X), float(Y), float(M.Height * S)));
		D.Base = Foot; D.H = M.Height * S; D.R = FMath::Max(150.0, D.H * 0.22); D.Kind = Kind; D.bAdded = E && E->bAdded; D.Mesh = M.Mesh; D.Instance = Instance;
		// (how far the model reaches out from its trunk, as drawn: FitBallTrees)
		const FBox Bx = M.Mesh->GetBoundingBox();
		D.CrownR = FMath::Max(FMath::Max(FMath::Abs(Bx.Min.X), FMath::Abs(Bx.Max.X)), FMath::Max(FMath::Abs(Bx.Min.Y), FMath::Abs(Bx.Max.Y))) * S;
	};
	bTreesAsModels = false;
	if (TreeRecs.Num() == Course->Data->Trees.Num())
	{
		Course->Data->ForEachDesignedTree([&](int32 Src, double X, double Z, double Ground, float Scale, const FOTGTreeEdit* E) {
			const int32 n = DrawnTrees.Num();
			if (Src < 0)
			{
				// (added in the designer: standing on the ground where it was put, its own height)
				const double H = E->Height * E->Size * 100.0;
				Place(E->Kind, (X - Course->Data->HeightX0) * 100.0, (Course->Data->HeightZ1 - Z) * 100.0, (Ground - Course->Data->HeightBase) * 100.0, H, FMath::Max(0.3, H / 1500.0), E);
			}
			else
			{
				const FOTGCourseTrees::FTreeRec& R = TreeRecs[Src];
				const FOTGTreeShape& S = Course->Data->Trees[Src];
				const double Zc = R.Z + (Ground - Course->Data->GroundAt(S.X, S.Z)) * 100.0;
				Place(R.Kind, (X - Course->Data->HeightX0) * 100.0, (Course->Data->HeightZ1 - Z) * 100.0, Zc, R.H * Scale, Scale, E);
			}
			if (DrawnTrees.Num() > n) { DrawnTrees.Last().X = X; DrawnTrees.Last().Z = Z; }
		});
	}
	else
	{
		UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("trees.json (%d) and play.json (%d) disagree: the trees drawn as exported"), TreeRecs.Num(), Course->Data->Trees.Num());
		for (const FOTGCourseTrees::FTreeRec& R : TreeRecs) Place(R.Kind, R.X, R.Y, R.Z, R.H, 1.0, nullptr);
		DrawnTrees.Reset();   // (no designing them one at a time: they aren't the ball's trees)
	}
	// (the Simple (cartoon) quality: plain shapes from the ball's trees - OTGCourseToon.cpp)
	if (otg::prefs::Cartoon()) { BuildToonTrees(); return; }
	bTreesAsModels = DrawnTrees.Num() > 0;
	int32 Standins = 0, Kept = 0;
	TSet<UStaticMesh*> Colourable;
	auto TakesColour = [](UMaterialInterface* M) { return M && M->GetBaseMaterial() && (M->GetBaseMaterial()->GetName() == TEXT("M_TreeLeaves") || M->GetBaseMaterial()->GetName() == TEXT("M_ModTreeLeaf")); };
	// (the stand-in materials by name, looked up once: a search of the game's assets for each material of
	// each model was most of the time here)
	TMap<FString, FAssetData> StandinNamed;
	auto Standin = [&StandinNamed](const FString& Name) -> UMaterialInterface* {
		if (!StandinNamed.Num())
		{
			for (const FAssetData& A : AssetsUnder(Runtime, UMaterialInterface::StaticClass())) StandinNamed.FindOrAdd(A.AssetName.ToString(), A);
			StandinNamed.FindOrAdd(FString());   // (looked, if there were none)
		}
		const FAssetData* A = StandinNamed.Find(TEXT("MI_Standin_") + Name);
		return A ? Cast<UMaterialInterface>(A->GetAsset()) : nullptr;
	};
	for (auto& P : ByMesh)
	{
		TreeSigs.Add(P.Key, P.Value.Sig);
		TreeCount += P.Value.Xfs.Num();
		const TArray<FStaticMaterial>& Mats = P.Key->GetStaticMaterials();
		const bool bMod = otg::IsModMesh(P.Key);
		if (bMod && Mats.ContainsByPredicate([&](const FStaticMaterial& M) { return TakesColour(M.MaterialInterface); })) Colourable.Add(P.Key);
		// (its trees the same as before: left as they are)
		const uint64* Was = OldSigs.Find(P.Key);
		if (UHierarchicalInstancedStaticMeshComponent* Have = Was && *Was == P.Value.Sig ? OldMeshComps.FindRef(P.Key).Get() : nullptr; IsValid(Have) && Have->GetInstanceCount() == P.Value.Xfs.Num())
		{
			TreeComps.Add(Have);
			MeshComps.Add(P.Key, Have);
			for (int32 i = 0; i < Mats.Num(); i++)
				if (UMaterialInterface* Sub = Have->GetMaterial(i); Sub && Sub != Mats[i].MaterialInterface) { Standins++; if (TakesColour(Sub)) Colourable.Add(P.Key); }
			if (CanSeeThrough(Have)) SeeThroughMeshes.Add(P.Key);
			Kept++;
			continue;
		}
		// (every tree its own data from the start: 0-2 its leaf colour, 3 see-through)
		UHierarchicalInstancedStaticMeshComponent* C = Course->Instances(P.Key, P.Value.Xfs, TreeCull[0], TreeCull[1], 4);
		TreeComps.Add(C);
		MeshComps.Add(P.Key, C);
		// (the Fab trees' own materials need a master the game hasn't got: their stand-ins)
		for (int32 i = 0; i < Mats.Num(); i++)
			if (Mats[i].MaterialInterface)
				if (UMaterialInterface* Sub = Standin(Mats[i].MaterialInterface->GetName()))
				{
					C->SetMaterial(i, Sub);
					Standins++;
					// (the game's leaves: they take a tree's own colour - M_TreeLeaves)
					if (TakesColour(Sub)) Colourable.Add(P.Key);
				}
		if (CanSeeThrough(C)) SeeThroughMeshes.Add(P.Key);
		// (trees given their own leaf colour: the leaves' material reads it per tree - M_TreeLeaves)
		if (P.Value.bTinted)
		{
			for (int32 i = 0; i < P.Value.Tints.Num(); i++)
				if (!P.Value.Tints[i].Equals(FLinearColor(0, 0, 0, 0)))
					C->SetCustomData(i, TArray<float>({ P.Value.Tints[i].R, P.Value.Tints[i].G, P.Value.Tints[i].B, 0.f }), false);
			C->MarkRenderStateDirty();
		}
	}
	for (FOTGCourseTrees::FDrawn& D : DrawnTrees) D.bColourable = Colourable.Contains(D.Mesh);
	// (their ordinary meshes and far pictures, never drawn with Nanite, out of video memory - the models not
	// planted here too: a season's or the tree designer's change may plant them later)
	{
		TArray<UStaticMesh*> Meshes;
		for (const TArray<FTreeModel>* From : { &Broad, &Cones }) for (const FTreeModel& M : *From) if (UStaticMesh* Loaded = M.IfLoaded()) Meshes.Add(Loaded);
		TArray<UStaticMeshComponent*> Drawn;
		for (auto& P : MeshComps)
			if (Meshes.Contains(P.Key))
			{
				if (!otg::vram::CanDraw(P.Value)) { UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("%s: no longer drawn by Nanite, and its ordinary mesh was freed: hidden"), *GetNameSafe(P.Key)); P.Value->SetVisibility(false); }
				Drawn.Add(P.Value);
			}
		otg::vram::ReleaseUndrawn(Meshes, Drawn);
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Trees: %d from %d models (%d stand-in materials, %d models see-through)%s; %d models left as they were (%.0f ms)"), TreeCount, ByMesh.Num(), Standins, SeeThroughMeshes.Num(), Design.IsDefault() ? TEXT("") : TEXT(", as the course's tree designer has them"), Kept, (FPlatformTime::Seconds() - T0) * 1000);
}

// Boulders (boulders.json: [x, y, z, size cm, yaw, flat, kind]): the game's six stones (as the
// tree designer has them: there or not, how many, how big)
void FOTGCourseTrees::BuildBoulders()
{
	if (!bRocksRead)
	{
		bRocksRead = true;
		const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("boulders.json")));
		if (J.IsValid())
			for (const TSharedPtr<FJsonValue>& V : J->AsArray())
			{
				const TArray<TSharedPtr<FJsonValue>>& B = V->AsArray();
				if (B.Num() < 7) continue;
				FOTGCourseTrees::FRockRec R;
				R.P = FVector(B[0]->AsNumber(), B[1]->AsNumber(), B[2]->AsNumber());
				R.Size = B[3]->AsNumber(); R.Yaw = B[4]->AsNumber(); R.Flat = B[5]->AsNumber(); R.Kind = int32(B[6]->AsNumber()) % BoulderKinds;
				RockRecs.Add(R);
			}
	}
	for (UHierarchicalInstancedStaticMeshComponent* C : RockComps) if (C) { Course->Parts.Remove(C); C->DestroyComponent(); }
	RockComps.Reset();
	RockCount = 0;
	TArray<UStaticMesh*> Meshes;
	for (int32 k = 0; k < BoulderKinds; k++) Meshes.Add(Find<UStaticMesh>(FString::Printf(TEXT("SM_Boulder_%d"), k)));
	const FOTGTreeDesign& Design = Course->Data->TreeDesign;
	// (KiteDemo's rocks, where the pack is in the game: a look none of whose meshes are here is the game's stones)
	TMap<FString, TArray<UStaticMesh*>> KiteRocks;
	{
		TSet<FString> Used = { Design.RockModel };
		for (const FOTGRockEdit& E : Design.Rocks) Used.Add(E.Model);
		for (const FString& Model : Used)
			for (const TCHAR* Path : otgkite::RockMeshes(Model))
				if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Path)) KiteRocks.FindOrAdd(Model).Add(M);
	}
	TMap<UStaticMesh*, TArray<FTransform>> ByMesh;
	DrawnRocks.Reset();
	auto Put = [&](const FOTGCourseTrees::FRockRec& R, double Size, bool bAdded, const FString& Model) {
		const double S = R.Size / 100.0 * Size;
		// (on the ground as it's drawn - the lowest under its middle and round it: boulders.json's height
		// is the export's, and in a stream bed dug out for its water a stone stood clear of the bed)
		FVector P = R.P;
		{
			const double Rr = R.Size * Size * 0.3;
			double G = Course->Ground.GroundAt(P.X, P.Y);
			for (int32 k = 0; k < 6; k++)
			{
				const double A = k * UE_DOUBLE_PI / 3.0;
				G = FMath::Min(G, Course->Ground.GroundAt(P.X + FMath::Cos(A) * Rr, P.Y + FMath::Sin(A) * Rr));
			}
			P.Z = G;
		}
		// (a bigger stone sits a little deeper)
		const FVector At = Course->Data->LevelOrigin + P - FVector(0, 0, (Size - 1) * R.Size * 0.15);
		const TArray<UStaticMesh*>* Kite = Model.IsEmpty() ? nullptr : KiteRocks.Find(Model);
		if (Kite && Kite->Num())
		{
			// (a KiteDemo rock: scaled to the size across, its own shape - sat on the ground a fifth of its height deep)
			UStaticMesh* M = (*Kite)[int32(FOTGTreeDesign::Hash01(R.P.X, R.P.Y, 17) * Kite->Num()) % Kite->Num()];
			const FBox B = M->GetBoundingBox();
			const double K = R.Size * Size / FMath::Max(1.0, FMath::Max(B.GetSize().X, B.GetSize().Y));
			ByMesh.FindOrAdd(M).Add(FTransform(FRotator(0, R.Yaw, 0), At - FVector(0, 0, (B.Min.Z + 0.2 * B.GetSize().Z) * K), FVector(K)));
		}
		else if (Meshes[R.Kind]) ByMesh.FindOrAdd(Meshes[R.Kind]).Add(FTransform(FRotator(0, R.Yaw, 0), At, FVector(S, S, S * R.Flat)));
		FOTGCourseTrees::FDrawn& D = DrawnRocks.AddDefaulted_GetRef();
		D.Base = At; D.R = FMath::Max(60.0, R.Size * Size * 0.5); D.H = R.Size * Size; D.X = R.P.X / 100.0; D.Z = R.P.Y / 100.0; D.bAdded = bAdded;
	};
	for (const FOTGCourseTrees::FRockRec& R : RockRecs)
	{
		if (!Design.KeepRock(R.P.X / 100.0, R.P.Y / 100.0)) continue;
		const FOTGRockEdit* E = Design.Rocks.Num() ? Design.RockEditAt(R.P.X / 100.0, R.P.Y / 100.0) : nullptr;
		Put(R, Design.RockSize * (E ? E->Size : 1.f), false, E && !E->Model.IsEmpty() ? E->Model : Design.RockModel);
	}
	// (and the rocks added in the designer, on the ground where they were put: a stone of the game's
	// six picked by where it is, its size across)
	for (const FOTGRockEdit& E : Design.Rocks)
	{
		if (!E.bAdded || E.bRemoved) continue;
		FOTGCourseTrees::FRockRec R;
		const double CX = Course->Data->HeightX0 + E.X, CZ = Course->Data->HeightZ1 - E.Z;
		R.P = FVector(E.X * 100.0, E.Z * 100.0, (Course->Data->GroundAt(CX, CZ) - Course->Data->HeightBase) * 100.0);
		R.Size = 100.0;
		R.Yaw = FOTGTreeDesign::Hash01(E.X, E.Z, 7) * 360;
		R.Flat = 0.6 + 0.3 * FOTGTreeDesign::Hash01(E.X, E.Z, 11);
		R.Kind = int32(FOTGTreeDesign::Hash01(E.X, E.Z, 13) * BoulderKinds) % BoulderKinds;
		Put(R, E.Size, true, E.Model.IsEmpty() ? Design.RockModel : E.Model);
	}
	for (auto& P : ByMesh)
	{
		// (the Simple (cartoon) quality: each a flat grey - OTGCourseToon.cpp)
		if (otg::prefs::Cartoon()) { if (UHierarchicalInstancedStaticMeshComponent* C = ToonShapes(P.Key, P.Value, ToonRockColours(P.Value), BoulderCull[0], BoulderCull[1])) RockComps.Add(C); }
		else
		{
			auto* Group=Course->Instances(P.Key, P.Value, BoulderCull[0], BoulderCull[1]);
			if (Course->Scenery && Meshes.Contains(P.Key) && P.Key->GetMaterial(0))
				Group->SetMaterial(0,Course->Scenery->RegionalStone(P.Key->GetMaterial(0)));
			RockComps.Add(Group);
		}
		RockCount += P.Value.Num();
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Boulders: %d"), RockCount);
	// (and the bushes under the woods' trees: the woods are the trees' - BuildTrees made them just now)
	BuildBushes();
}

// The bushes: Greenleaf's shrubs (OTGKiteDemo.h gv_shrubs, gv_bushes: none where the pack isn't in
// the game) filling in under the trees where they stand together - the woods mask (MakeWoods) - as
// the tree designer has them: there or not, their look, size and how many, and one at a time picked,
// changed, taken out or added (FOTGTreeDesign::Bushes). Each grows on a spot of a 2.5 m grid, jittered,
// kept in patches through the woods and off the mown grass, sand, water and paths: the spots are the
// same whatever the trees do, so a bush's edit (to 15 cm, the level's metres as the rocks') stays on it.
// Drawn as the trees are (shadows, Lumen), still: their wind off.
namespace
{
	constexpr int32 BushCull[2] = { 20000, 26000 };   // (drawn with shadows this far)
	TAutoConsoleVariable<float> CVarBushFarM(TEXT("OTG.Bushes.FarM"), 1300.f, TEXT("How far the bushes are seen (m), without their shadows past 260 m; 260 or less: only that far, shadows and all (as the course is built)"));
	constexpr double BushStepCm = 250.0;
	constexpr double BushClearM = 2.0;    // (kept this far off the mown grass)

	// (a mask's value at a spot, land cm: 0..1)
	float PicAt(const otg::FPicture* P, double X, double Y, double LandCm)
	{
		if (!P || !P->W || !P->H || LandCm <= 0) return 0.f;
		const int32 I = FMath::Clamp(FMath::FloorToInt32(X / LandCm * P->W), 0, P->W - 1);
		const int32 J = FMath::Clamp(FMath::FloorToInt32(Y / LandCm * P->H), 0, P->H - 1);
		return P->Pixels[(J * P->W + I) * FMath::Max(1, P->Channels)] / 255.f;
	}
	bool IsTallBush(const FString& L) { return L != TEXT("A") && L != TEXT("B"); }
}

void AOTGRuntimeCourse::BallBushesAndRocks(TArray<FOTGBallThing>& Bushes, TArray<FOTGBallThing>& Rocks) const
{
	Bushes.Reset();
	Rocks.Reset();
	if (!Data) return;
	auto Of = [this](const FOTGCourseTrees::FDrawn& D, double RScale, double HScale) {
		const FVector C = Data->WorldToCourse(D.Base);
		FOTGBallThing T;
		T.X = C.X; T.Z = C.Z; T.R = D.R / 100.0 * RScale; T.H = D.H / 100.0 * HScale;
		return T;
	};
	// (a bush: its drawn reach and height; a rock: a little inside its size across - they're not round -
	// and about half its size high, sat a fifth into the ground)
	for (const FOTGCourseTrees::FDrawn& D : Trees.DrawnBushes) Bushes.Add(Of(D, 1.0, 1.0));
	for (const FOTGCourseTrees::FDrawn& D : Trees.DrawnRocks)
	{
		FOTGBallThing T = Of(D, 1.0, 1.0);
		T.R = D.H / 100.0 * 0.42;   // (D.H: the size across)
		T.H = D.H / 100.0 * 0.5;
		if (T.R >= 0.12) Rocks.Add(T);
	}
}

// The ball's trees made the size of the trees drawn. Their shapes come from the export, which measured
// the web version's tree models: a tree there 20 m high with a 6 m crown may be drawn here by a model
// 14 m high and 4 m across (BuildTrees scales a model 0.7 to 1.4 times at most), and the ball then met
// branches in clear air above and beside the tree on the screen. Each is scaled to its drawn height,
// its crown no wider than the drawn model reaches; one with no model to draw it isn't there for the ball
void AOTGRuntimeCourse::FitBallTrees(otg::PlayTrees& Out) const
{
	if (!Data || !Trees.bTreesAsModels) return;
	auto Key = [](double X, double Z) { return FIntPoint(FMath::RoundToInt32(X * 100.0), FMath::RoundToInt32(Z * 100.0)); };
	TMap<FIntPoint, const FOTGCourseTrees::FDrawn*> Drawn;
	Drawn.Reserve(Trees.DrawnTrees.Num());
	for (const FOTGCourseTrees::FDrawn& D : Trees.DrawnTrees) Drawn.Add(Key(D.X, D.Z), &D);
	int32 Fitted = 0, Gone = 0;
	double Taller = 0, Wider = 0;
	std::vector<otg::Tree> Kept;
	Kept.reserve(Out.all.size());
	for (otg::Tree T : Out.all)
	{
		if (T.bush) { Kept.push_back(T); continue; }
		const FOTGCourseTrees::FDrawn* const* Found = Drawn.Find(Key(T.x, T.z));
		if (!Found) { Gone++; continue; }
		const FOTGCourseTrees::FDrawn& D = **Found;
		const double G = Data->GroundAt(T.x, T.z);
		const double Hp = (T.cone ? T.coneBase + T.coneH : T.cy + T.rv) - G, Hd = D.H / 100.0;
		if (Hp > 0.5 && Hd > 0.5)
		{
			const double K = Hd / Hp;
			auto Up = [&](double Y) { return G + (Y - G) * K; };
			// (the model's reach: its bounds', within what a tree that high can be - a model with a stray
			// root or a pivot off its trunk has bounds far wider than its crown)
			const double Rd = FMath::Clamp((D.CrownR > 0 ? D.CrownR : D.R) / 100.0, 0.08 * Hd, 0.6 * Hd);
			const double Was = T.cone ? T.coneR : T.rh;
			T.trunkTop = Up(T.trunkTop);
			if (T.cone) { T.coneBase = Up(T.coneBase); T.coneH *= K; T.coneR = FMath::Min(T.coneR * FMath::Max(K, 1.0), Rd * 0.9); }
			else { T.cy = Up(T.cy); T.rv *= K; T.rh = FMath::Min(T.rh * FMath::Max(K, 1.0), Rd * 0.85); }
			T.trunkR = FMath::Min(T.trunkR, FMath::Max(0.12, 0.2 * Rd));
			Taller += Hp - Hd;
			Wider += Was - (T.cone ? T.coneR : T.rh);
			Fitted++;
		}
		Kept.push_back(T);
	}
	Out.all = MoveTemp(Kept);
	Out.Build();
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("The ball's trees fitted to the trees drawn: %d (on average %.1f m lower and %.1f m narrower than the export's), %d with no model left out"),
		Fitted, Fitted ? Taller / Fitted : 0.0, Fitted ? Wider / Fitted : 0.0, Gone);
}

// A model whose every material can draw it see-through - build_course.py see_through: they have
// SeeThroughKeep - is, with its per-instance data 3; the impostor's isn't drawn by a Nanite tree
bool FOTGCourseTrees::CanSeeThrough(UMeshComponent* C)
{
	bool bCan = C && C->GetNumMaterials() > 0;
	for (int32 i = 0; bCan && i < C->GetNumMaterials(); i++)
		if (UMaterialInterface* M = C->GetMaterial(i); M && !M->GetName().Contains(TEXT("Impostor")))
		{
			float Keep = 0;
			bCan = M->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("SeeThroughKeep")), Keep);
		}
	return bCan;
}

void FOTGCourseTrees::BuildBushes()
{
	BushMeshComps.Reset();
	BushSeeThroughMeshes.Reset();
	SeeThroughBushes.Reset();
	SeeThroughKey.Empty();
	for (UHierarchicalInstancedStaticMeshComponent* C : BushComps) if (C) { Course->Parts.Remove(C); C->DestroyComponent(); }
	BushComps.Reset();
	BushCount = 0;
	DrawnBushes.Reset();
	if (!Course->Data) return;
	// (the shrubs by their letter: GV_Vol7_Shrub_<L>_full_...)
	TMap<FString, UStaticMesh*> Shrubs;
	for (const TCHAR* Key : { TEXT("gv_shrubs"), TEXT("gv_bushes") })
		if (const otgkite::FPlant* P = otgkite::Plant(Key))
			for (const TCHAR* Path : P->Meshes)
				if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Path))
				{
					const FString L = M->GetName();
					const int32 At = L.Find(TEXT("Shrub_"));
					if (At != INDEX_NONE) Shrubs.Add(L.Mid(At + 6, 1), M);
				}
	if (!Shrubs.Num()) return;
	TArray<FString> Low, Tall;
	for (const auto& S : Shrubs) (IsTallBush(S.Key) ? Tall : Low).Add(S.Key);
	Low.Sort(); Tall.Sort();
	const FOTGTreeDesign& Design = Course->Data->TreeDesign;
	TMap<UStaticMesh*, TArray<FTransform>> ByMesh;
	// one bush at (X, Y) land cm: its shrub by its look (the game's mix: mostly low shrubs, a tall one in four)
	auto Put = [&](double X, double Y, double Size, const FString& Model, bool bAdded) {
		const double Xm = X / 100.0, Zm = Y / 100.0;
		FString L;
		if (Shrubs.Contains(Model)) L = Model;
		else
		{
			const bool bTall = Model == TEXT("tall") ? Tall.Num() > 0 : Model == TEXT("low") ? !Low.Num() : (FOTGTreeDesign::Hash01(Xm, Zm, 31) >= 0.74 && Tall.Num()) || !Low.Num();
			const TArray<FString>& From = bTall ? Tall : Low;
			L = From[int32(FOTGTreeDesign::Hash01(Xm, Zm, 37) * From.Num()) % From.Num()];
		}
		UStaticMesh* M = Shrubs[L];
		// (the pack's shrubs are 2-10 m: the low ones to 1-2.5 m, the tall ones to 2-5 m - OTGKiteDemo.h)
		const double S = (IsTallBush(L) ? FMath::Lerp(0.35, 0.55, FOTGTreeDesign::Hash01(Xm, Zm, 41)) : FMath::Lerp(0.55, 0.85, FOTGTreeDesign::Hash01(Xm, Zm, 41))) * Size;
		const FBox B = M->GetBoundingBox();
		const FVector Foot = Course->Data->LevelOrigin + FVector(X, Y, Course->Ground.GroundAt(X, Y) - 10.0);
		TArray<FTransform>& Xfs = ByMesh.FindOrAdd(M);
		Xfs.Add(FTransform(FRotator(0, FOTGTreeDesign::Hash01(Xm, Zm, 43) * 360.0, 0), Foot, FVector(S)));
		FOTGCourseTrees::FDrawn& D = DrawnBushes.AddDefaulted_GetRef();
		D.Instance = Xfs.Num() - 1;
		D.Base = Foot; D.H = B.Max.Z * S; D.R = FMath::Max(60.0, 0.4 * FMath::Max(B.GetSize().X, B.GetSize().Y) * S);
		D.X = Xm; D.Z = Zm; D.Kind = L; D.bAdded = bAdded; D.Mesh = M;
	};
	const otg::FPicture* Woods = Course->MaskPixels.Find(TEXT("woods"));
	const double Land = Course->LandCm;
	if (Design.bBushes && Design.BushDensity > 0 && Woods && Land > 0)
	{
		const TMap<FString, otg::FPicture>& Masks = Course->MaskPixels;
		auto Mk = [&](const TCHAR* K) { return Masks.Find(K); };
		const otg::FPicture* Mown[] = { Mk(TEXT("fairway")), Mk(TEXT("tee")), Mk(TEXT("green")), Mk(TEXT("fringe")) };
		const otg::FPicture* Off[] = { Mk(TEXT("water")), Mk(TEXT("path")), Mk(TEXT("road")), Mk(TEXT("bunker")), Mk(TEXT("stream")) };
		TArray<TArray<FVector2D>> Placed;   // (the player's own buildings and tracks: none in them)
		Course->Data->Structures.NoTrees(Placed);
		const int32 N = FMath::CeilToInt32(Land / BushStepCm);
		for (int32 j = 0; j < N; j++)
			for (int32 i = 0; i < N; i++)
			{
				// (the spot: its cell's middle, jittered - the cell's own, whatever else changes)
				const double Ci = (i + 0.5) * BushStepCm / 100.0, Cj = (j + 0.5) * BushStepCm / 100.0;
				const double X = (i + 0.5 + (FOTGTreeDesign::Hash01(Ci, Cj, 47) - 0.5) * 0.9) * BushStepCm;
				const double Y = (j + 0.5 + (FOTGTreeDesign::Hash01(Ci, Cj, 53) - 0.5) * 0.9) * BushStepCm;
				const float W = PicAt(Woods, X, Y, Land);
				if (W < 0.5f) continue;
				// (in patches through the woods - thick here, none there - thinning at the woods' edge)
				const double Patch = FMath::PerlinNoise2D(FVector2D(X, Y) / 1600.0) * 0.5 + 0.5;
				const double Keep = Design.BushDensity * 0.8 * FMath::SmoothStep(0.32, 0.55, Patch) * FMath::SmoothStep(0.5, 0.9, double(W));
				if (FOTGTreeDesign::Hash01(Ci, Cj, 59) >= Keep) continue;
				bool bOff = false;
				for (const otg::FPicture* P : Mown) if (PicAt(P, X, Y, Land) > 0.5f - BushClearM / 6.f) { bOff = true; break; }
				for (const otg::FPicture* P : Off) if (!bOff && PicAt(P, X, Y, Land) > 0.42f) bOff = true;
				if (bOff || (Placed.Num() && FOTGStructures::InAny(Placed, Course->Data->HeightX0 + X / 100.0, Course->Data->HeightZ1 - Y / 100.0, BushClearM))) continue;
				const FOTGBushEdit* E = Design.Bushes.Num() ? Design.BushEditAt(X / 100.0, Y / 100.0) : nullptr;
				if (E && E->bRemoved) continue;
				Put(X, Y, Design.BushSize * (E ? E->Size : 1.f), E && !E->Model.IsEmpty() ? E->Model : Design.BushModel, false);
			}
	}
	// (and the bushes added in the designer, where they were put)
	for (const FOTGBushEdit& E : Design.Bushes)
		if (E.bAdded && !E.bRemoved) Put(E.X * 100.0, E.Z * 100.0, E.Size, E.Model.IsEmpty() ? Design.BushModel : E.Model, true);
	// (seen as far as the trees, but their shadows only near: drawn out to 1.3 km with no shadow, and
	// the shadows cast by a hidden copy out to BushCull - their shadows were most of their cost, and at
	// 260 m they ended while the trees round them went on to the horizon, the woods thinning out bare)
	if (otg::prefs::Cartoon()) { BuildToonBushes(); return; }   // (the Simple (cartoon) quality: blobs - OTGCourseToon.cpp)
	const int32 FarCm = int32(FMath::Max(0.f, CVarBushFarM.GetValueOnGameThread()) * 100.f);
	for (auto& P : ByMesh)
	{
		BushCount += P.Value.Num();
		if (FarCm <= BushCull[1])
		{
			// (as before: drawn and shadowed to BushCull)
			UHierarchicalInstancedStaticMeshComponent* C = Course->Instances(P.Key, P.Value, BushCull[0], BushCull[1], 4);
			C->SetEvaluateWorldPositionOffset(false);
			BushComps.Add(C);
			BushMeshComps.Add(P.Key, C);
			if (CanSeeThrough(C)) BushSeeThroughMeshes.Add(P.Key);
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* C = Course->Instances(P.Key, P.Value, FMath::Min(TreeCull[0], FarCm), FarCm, 4);
		C->SetEvaluateWorldPositionOffset(false);   // (no wind: still)
		C->SetCastShadow(false);
		BushComps.Add(C);
		BushMeshComps.Add(P.Key, C);   // (the one drawn fades; the hidden one's shadow stays whole)
		if (CanSeeThrough(C)) BushSeeThroughMeshes.Add(P.Key);
		UHierarchicalInstancedStaticMeshComponent* S = Course->Instances(P.Key, P.Value, BushCull[0], BushCull[1]);
		S->SetEvaluateWorldPositionOffset(false);
		S->bCastHiddenShadow = true;
		S->SetHiddenInGame(true);
		S->bAffectDistanceFieldLighting = false;
		S->bAffectDynamicIndirectLighting = false;   // (Lumen sees the one drawn)
		S->MarkRenderStateDirty();
		BushComps.Add(S);
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Bushes: %d (%d of %d models see-through)"), BushCount, BushSeeThroughMeshes.Num(), BushMeshComps.Num());
}

const FOTGTreeDesign& FOTGCourseTrees::TreeDesign() const
{
	static const FOTGTreeDesign None;
	return Course->Data ? Course->Data->TreeDesign : None;
}

void FOTGCourseTrees::SetTreeDesign(const FOTGTreeDesign& Design)
{
	if (!Course->Data) return;
	Course->Data->TreeDesign = Design;
	BuildTrees();
	Course->FarLand.UpdateForestFloor();
	BuildBoulders();
	if (Course->Scenery) Course->Scenery->Replant();
}

bool FOTGCourseTrees::SaveTreeDesign(FString* Where) const
{
	if (!Course->Data) return false;
	if (Where) *Where = FPaths::Combine(Course->Data->ExportDir, TEXT("trees_design.json"));
	return Course->Data->TreeDesign.Save(Course->Data->ExportDir);
}

FOTGTreeDesign FOTGCourseTrees::SavedTreeDesign() const
{
	return Course->Data ? FOTGTreeDesign::Load(Course->Data->ExportDir) : FOTGTreeDesign();
}

TArray<TPair<FString, int32>> FOTGCourseTrees::TreeSpecies() const
{
	TMap<FString, int32> N;
	if (Course->Data) for (const FOTGTreeShape& S : Course->Data->Trees) N.FindOrAdd(S.Kind)++;
	TArray<TPair<FString, int32>> Out;
	for (const auto& KV : N) Out.Add(TPair<FString, int32>(KV.Key, KV.Value));
	Out.Sort([](const TPair<FString, int32>& A, const TPair<FString, int32>& B) { return A.Value > B.Value; });
	return Out;
}

bool FOTGCourseTrees::NearestTree(const FString& Kind, const FVector& From, FVector& OutBase, double& OutHeightCm) const
{
	double Best = TNumericLimits<double>::Max();
	if (Kind == TEXT("rock"))
	{
		// (the rocks: the nearest as drawn)
		for (const FOTGCourseTrees::FDrawn& D : DrawnRocks)
		{
			const double Dist = FVector::DistSquared2D(D.Base, From);
			if (Dist < Best && Dist > 1000.0 * 1000.0) { Best = Dist; OutBase = D.Base; OutHeightCm = D.H; }
		}
		return Best < TNumericLimits<double>::Max();
	}
	if (Kind == TEXT("bush"))
	{
		for (const FOTGCourseTrees::FDrawn& D : DrawnBushes)
		{
			const double Dist = FVector::DistSquared2D(D.Base, From);
			if (Dist < Best && Dist > 1500.0 * 1500.0) { Best = Dist; OutBase = D.Base; OutHeightCm = D.H; }
		}
		return Best < TNumericLimits<double>::Max();
	}
	if (!Course->Data || TreeRecs.Num() != Course->Data->Trees.Num()) return false;
	Course->Data->ForEachDesignedTree([&](int32 Src, double X, double Z, double Ground, float Scale, const FOTGTreeEdit* E) {
		const FString& K = E && !E->Kind.IsEmpty() ? E->Kind : Course->Data->Trees[Src].Kind;
		if (K != Kind) return;
		const FVector P = Course->Data->CourseToWorld(FVector(X, Ground, Z));
		const double D = FVector::DistSquared2D(P, From);
		// (not right on top of you: one you can see)
		if (D < Best && D > 2500.0 * 2500.0) { Best = D; OutBase = P; OutHeightCm = Src >= 0 ? TreeRecs[Src].H * Scale : E->Height * E->Size * 100.0; }
	});
	return Best < TNumericLimits<double>::Max();
}

bool FOTGCourseTrees::Pick(const FVector& Origin, const FVector& Dir, double MaxT, FOTGPicked& Out, int32 What) const
{
	const FVector D = Dir.GetSafeNormal();
	double Best = TNumericLimits<double>::Max();
	const FOTGCourseTrees::FDrawn* Hit = nullptr;
	bool bRock = false, bBush = false;
	static const TArray<FDrawn> NoTrees;
	// a tree: the line passing within its crown's reach of its trunk's line, foot to top
	for (const FOTGCourseTrees::FDrawn& T : (What & PickTrees) ? DrawnTrees : NoTrees)
	{
		const FVector W0 = Origin - T.Base;
		const double B = D.Z, Dd = FVector::DotProduct(D, W0), E = W0.Z, Den = FMath::Max(1e-6, 1 - B * B);
		const double S = FMath::Clamp((E - B * Dd) / Den, 0.0, T.H);
		const FVector Q = T.Base + FVector(0, 0, S);
		const double At = FVector::DotProduct(Q - Origin, D);
		if (At <= 0 || At > MaxT + T.R || At >= Best) continue;
		// (the trunk narrower low down, the crown wide)
		const double Reach = S < T.H * 0.3 ? FMath::Max(80.0, T.R * 0.4) : T.R;
		if (FVector::DistSquared(Origin + D * At, Q) > Reach * Reach) continue;
		Best = At; Hit = &T; bRock = false;
	}
	// a rock: within its size of its middle
	if (What & PickRocks)
		for (const FOTGCourseTrees::FDrawn& R : DrawnRocks)
		{
			const FVector C = R.Base + FVector(0, 0, R.R * 0.4);
			const double At = FVector::DotProduct(C - Origin, D);
			if (At <= 0 || At > MaxT + R.R || At >= Best) continue;
			if (FVector::DistSquared(Origin + D * At, C) > R.R * R.R * 1.2) continue;
			Best = At; Hit = &R; bRock = true;
		}
	// a bush: within its spread of its middle, half its height up
	if (What & PickBushes)
		for (const FOTGCourseTrees::FDrawn& B : DrawnBushes)
		{
			const FVector C = B.Base + FVector(0, 0, B.H * 0.45);
			const double Reach = FMath::Max(B.R, B.H * 0.5);
			const double At = FVector::DotProduct(C - Origin, D);
			if (At <= 0 || At > MaxT + Reach || At >= Best) continue;
			if (FVector::DistSquared(Origin + D * At, C) > Reach * Reach) continue;
			Best = At; Hit = &B; bRock = false; bBush = true;
		}
	if (!Hit) return false;
	Out.bBush = bBush;
	Out.bRock = bRock; Out.X = Hit->X; Out.Z = Hit->Z; Out.Kind = Hit->Kind; Out.HeightM = Hit->H / 100.0; Out.bAdded = Hit->bAdded; Out.Base = Hit->Base; Out.bColourable = Hit->bColourable; Out.RadiusM = Hit->R / 100.0;
	return true;
}

void FOTGCourseTrees::MarkPicked(const FOTGPicked& P)
{
	// (made the first time: a ring of gold beads, and a cone pointing down at it from above)
	if (!PickRing)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Sphere || !Cone || !Base) return;
		UMaterialInstanceDynamic* Gold = UMaterialInstanceDynamic::Create(Base, Course);
		Gold->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.72f, 0.08f));
		PickRing = NewObject<UInstancedStaticMeshComponent>(Course);
		PickRing->SetStaticMesh(Sphere);
		PickCone = NewObject<UStaticMeshComponent>(Course);
		PickCone->SetStaticMesh(Cone);
		for (UStaticMeshComponent* C : { static_cast<UStaticMeshComponent*>(PickRing), PickCone.Get() })
		{
			C->SetMaterial(0, Gold);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(Course->RootComponent);
			C->RegisterComponent();
		}
	}
	// (the cone: over its top)
	const FVector Top = P.Base + FVector(0, 0, (P.bRock && !P.bBush ? P.RadiusM * 100.0 : P.HeightM * 100.0) + 250.0);
	const bool bMoved = PickMarkedAt < 0 || !PickRing->IsVisible() || !PickConeAt.Equals(Top, 1.0);
	PickMarkedAt = FPlatformTime::Seconds();
	if (!bMoved) return;
	PickConeAt = Top;
	// the ring: round the crown's edge (a rock's), on the ground
	const double R = FMath::Max(P.bRock || P.bBush ? 120.0 : 220.0, P.RadiusM * 100.0 * (P.bRock || P.bBush ? 1.3 : 0.9));
	const int32 N = 32;
	PickRing->ClearInstances();
	for (int32 i = 0; i < N; i++)
	{
		const double A = 2 * PI * i / N;
		PickRing->AddInstance(FTransform(FRotator::ZeroRotator, P.Base + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 25), FVector(0.32)), true);
	}
	PickRing->SetVisibility(true);
	PickCone->SetVisibility(true);
}

void FOTGCourseTrees::SeeThrough(const FVector& From, const FVector& To, double HalfWidthCm, double HalfWidthFarCm)
{
	if (HalfWidthFarCm < 0) HalfWidthFarCm = HalfWidthCm;
	// (how see-through: the settings' - Plants in the way. Changed: every faded one drawn so at once)
	const float Amount = otg::prefs::SeeThroughAmount();
	if (!FMath::IsNearlyEqual(Amount, SeeThroughNow))
	{
		SeeThroughNow = Amount;
		TSet<UHierarchicalInstancedStaticMeshComponent*> Redo;
		for (const auto& H : SeeThroughHidden)
		{
			const FDrawn& D = DrawnTrees[H.Key];
			if (const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* C = MeshComps.Find(D.Mesh); C && *C && SeeThroughMeshes.Contains(D.Mesh))
			{ (*C)->SetCustomDataValue(D.Instance, 3, Amount, false); Redo.Add(*C); }
		}
		for (int32 i : SeeThroughBushes)
		{
			const FDrawn& D = DrawnBushes[i];
			if (const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* C = BushMeshComps.Find(D.Mesh); C && *C)
			{ (*C)->SetCustomDataValue(D.Instance, 3, Amount, false); Redo.Add(*C); }
		}
		for (UHierarchicalInstancedStaticMeshComponent* C : Redo) C->MarkRenderStateDirty();
	}
	// (worked out again only when the strip moves more than a metre)
	const FString Key = From.Equals(To, 1.0) ? FString() : FString::Printf(TEXT("%.0f %.0f %.0f %.0f %.0f %.0f"), From.X / 100, From.Y / 100, To.X / 100, To.Y / 100, HalfWidthCm / 100, HalfWidthFarCm / 100);
	if (Key == SeeThroughKey) return;
	SeeThroughKey = Key;
	const FVector2D A(From), B(To);
	auto InStrip = [&](const FDrawn& D) {
		const FVector2D P(D.Base), AB = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.0), 0.0, 1.0);
		return FVector2D::Distance(P, A + AB * T) < FMath::Lerp(HalfWidthCm, HalfWidthFarCm, T) + D.R * 0.5;
	};
	TSet<int32> Want, WantBushes;
	if (!Key.IsEmpty())
	{
		for (int32 i = 0; i < DrawnTrees.Num(); i++)
			if (DrawnTrees[i].Instance != INDEX_NONE && InStrip(DrawnTrees[i])) Want.Add(i);
		// (bushes too, those whose models can be drawn see-through - the others stay: the ball meets them)
		for (int32 i = 0; i < DrawnBushes.Num(); i++)
			if (DrawnBushes[i].Instance != INDEX_NONE && BushSeeThroughMeshes.Contains(DrawnBushes[i].Mesh) && InStrip(DrawnBushes[i])) WantBushes.Add(i);
	}
	TSet<UHierarchicalInstancedStaticMeshComponent*> Touched;
	// (those faded before and not now: back as they were)
	for (auto It = SeeThroughHidden.CreateIterator(); It; ++It)
	{
		if (Want.Contains(It.Key())) continue;
		const FDrawn& D = DrawnTrees[It.Key()];
		if (const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* C = MeshComps.Find(D.Mesh); C && *C)
		{
			if (SeeThroughMeshes.Contains(D.Mesh)) (*C)->SetCustomDataValue(D.Instance, 3, 0.f, false);
			else (*C)->UpdateInstanceTransform(D.Instance, It.Value(), true, false, true);
			Touched.Add(*C);
		}
		It.RemoveCurrent();
	}
	for (auto It = SeeThroughBushes.CreateIterator(); It; ++It)
	{
		if (WantBushes.Contains(*It)) continue;
		const FDrawn& D = DrawnBushes[*It];
		if (const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* C = BushMeshComps.Find(D.Mesh); C && *C)
		{
			(*C)->SetCustomDataValue(D.Instance, 3, 0.f, false);
			Touched.Add(*C);
		}
		It.RemoveCurrent();
	}
	// (those in the strip: see-through - their materials draw a scatter of their pixels, which the upscaler
	// blends - or, a tree model whose materials can't, shrunk to nothing where it stands)
	for (int32 i : Want)
	{
		if (SeeThroughHidden.Contains(i)) continue;
		const FDrawn& D = DrawnTrees[i];
		const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* C = MeshComps.Find(D.Mesh);
		if (!C || !*C) continue;
		FTransform Was;
		if (!(*C)->GetInstanceTransform(D.Instance, Was, true)) continue;
		SeeThroughHidden.Add(i, Was);
		if (SeeThroughMeshes.Contains(D.Mesh)) (*C)->SetCustomDataValue(D.Instance, 3, Amount, false);
		else
		{
			FTransform Gone = Was;
			Gone.SetScale3D(FVector(0.001));
			(*C)->UpdateInstanceTransform(D.Instance, Gone, true, false, true);
		}
		Touched.Add(*C);
	}
	for (int32 i : WantBushes)
	{
		if (SeeThroughBushes.Contains(i)) continue;
		const FDrawn& D = DrawnBushes[i];
		const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* C = BushMeshComps.Find(D.Mesh);
		if (!C || !*C) continue;
		(*C)->SetCustomDataValue(D.Instance, 3, Amount, false);
		SeeThroughBushes.Add(i);
		Touched.Add(*C);
	}
	for (UHierarchicalInstancedStaticMeshComponent* C : Touched) C->MarkRenderStateDirty();
	if (Touched.Num()) UE_LOG(LogTemp, Display, TEXT("See-through (%.0f%%): %d trees and %d bushes in the way"), Amount * 100, SeeThroughHidden.Num(), SeeThroughBushes.Num());
}

void FOTGCourseTrees::MarkForests(const TArray<int32>& Which)
{
	const FOTGTreeDesign& D = TreeDesign();
	FString Key;
	for (int32 i : Which)
		if (D.Forests.IsValidIndex(i))
		{
			Key += FString::Printf(TEXT("%d:%d;"), i, D.Forests[i].Pts.Num());
			for (const FVector2D& P : D.Forests[i].Pts) Key += FString::Printf(TEXT("%.1f,%.1f "), P.X, P.Y);
		}
	if (Key.IsEmpty()) return;
	// (made the first time: beads, pale green, unlit by shadows)
	if (!ForestBeads)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Sphere || !Base) return;
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Course);
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 1.f, 0.35f));
		ForestBeads = NewObject<UInstancedStaticMeshComponent>(Course);
		ForestBeads->SetStaticMesh(Sphere);
		ForestBeads->SetMaterial(0, M);
		ForestBeads->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ForestBeads->SetCastShadow(false);
		ForestBeads->SetMobility(EComponentMobility::Movable);
		ForestBeads->SetupAttachment(Course->RootComponent);
		ForestBeads->RegisterComponent();
	}
	ForestMarkedAt = FPlatformTime::Seconds();
	if (Key == ForestMarkKey && ForestBeads->IsVisible()) return;
	ForestMarkKey = Key;
	// (a bead every 4 m round each one's edge, 1 m over the ground: course metres to the level's cm as the trees are placed)
	ForestBeads->ClearInstances();
	const UOTGCourseData* Data = Course->Data;
	TArray<FTransform> Xfs;
	for (int32 i : Which)
	{
		if (!D.Forests.IsValidIndex(i)) continue;
		const TArray<FVector2D>& Pts = D.Forests[i].Pts;
		for (int32 k = 0; k < Pts.Num(); k++)
		{
			const FVector2D A = Pts[k], B = Pts[(k + 1) % Pts.Num()];
			const int32 N = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / 4.0));
			for (int32 j = 0; j < N; j++)
			{
				const FVector2D P = FMath::Lerp(A, B, double(j) / N);
				const double G = Data->GroundAt(P.X, P.Y);
				Xfs.Add(FTransform(FRotator::ZeroRotator, FVector((P.X - Data->HeightX0) * 100.0, (Data->HeightZ1 - P.Y) * 100.0, (G - Data->HeightBase) * 100.0 + 100.0), FVector(0.6)));
			}
		}
	}
	ForestBeads->AddInstances(Xfs, false, true);
	UE_LOG(LogTemp, Display, TEXT("Forests outlined: %d, %d beads"), Which.Num(), Xfs.Num());
	ForestBeads->SetVisibility(true);
}

bool FOTGCourseTrees::Picked(bool bRock, double X, double Z, FOTGPicked& Out, bool bBush) const
{
	for (const FOTGCourseTrees::FDrawn& T : bBush ? DrawnBushes : bRock ? DrawnRocks : DrawnTrees)
		if (FMath::Abs(T.X - X) < 0.15 && FMath::Abs(T.Z - Z) < 0.15)
		{
			Out.bRock = bRock; Out.bBush = bBush; Out.X = T.X; Out.Z = T.Z; Out.Kind = T.Kind; Out.HeightM = T.H / 100.0; Out.bAdded = T.bAdded; Out.Base = T.Base; Out.bColourable = T.bColourable; Out.RadiusM = T.R / 100.0;
			return true;
		}
	return false;
}

// (each frame: the picked one's marks gone once the designer stops calling; the cone bobbing)
void FOTGCourseTrees::UpdateMarks()
{
	if (ForestBeads && ForestBeads->IsVisible() && FPlatformTime::Seconds() - ForestMarkedAt > 0.3) ForestBeads->SetVisibility(false);
	if (PickRing && PickRing->IsVisible())
	{
		if (FPlatformTime::Seconds() - PickMarkedAt > 0.3) { PickRing->SetVisibility(false); PickCone->SetVisibility(false); }
		else
		{
			const double T = FPlatformTime::Seconds();
			// (bigger the farther the camera: findable from the tee)
			double S = 1.3;
			if (const APlayerController* PC = Course->GetWorld() ? Course->GetWorld()->GetFirstPlayerController() : nullptr)
				if (PC->PlayerCameraManager) S = FMath::Clamp(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), PickConeAt) / 2500.0, 1.3, 14.0);
			PickCone->SetWorldLocationAndRotation(PickConeAt + FVector(0, 0, (60 * FMath::Sin(T * 3.0) + 60 + 40) * S), FRotator(180, T * 90.0, 0));
			PickCone->SetWorldScale3D(FVector(S, S, S * 1.3));
		}
	}
}

void FOTGCourseTrees::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(PickRing);
	Collector.AddReferencedObject(PickCone);
	Collector.AddReferencedObject(ForestBeads);
	Collector.AddReferencedObjects(TreeComps);
	Collector.AddReferencedObjects(RockComps);
	Collector.AddReferencedObjects(BushComps);
}
