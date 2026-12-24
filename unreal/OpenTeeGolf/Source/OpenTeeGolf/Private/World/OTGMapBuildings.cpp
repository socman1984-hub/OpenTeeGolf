// The course's own buildings - the map's - one by one, to take out and put back in a round's designer
// (OTGStructures.h Gone). They're drawn merged: the Hearthline houses a mesh a 300 m square, the mapped
// buildings one (OTGHouses.cpp), the export's blocks left one (OTGCourseProps.cpp). Each mesh's
// triangles are known by building as it's made (TrackMesh), the engine keeping their order in the index
// buffer; one taken out is skipped by the mesh's sections, split round it - for the picture, the
// shadows and ray tracing alike.

#include "World/OTGRuntimeCourse.h"
#include "Course/OTGCourseData.h"
#include "Glb/OTGGlb.h"
#include "World/OTGStructures.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGMapBuildings, Log, All);

struct FOTGMapMesh
{
	TWeakObjectPtr<UStaticMeshComponent> Comp;
	TMap<int32, TArray<FIntPoint>> Runs;   // (building -> first triangle, how many)
	TArray<FStaticMeshSection> Whole;      // (its sections with nothing left out)
	TSet<int32> Out;
};

namespace
{
	// (0 inside the walls, else metres to them)
	double DistToWalls(const TArray<FVector2D>& Poly, const FVector2D& P)
	{
		bool bIn = false;
		double D = TNumericLimits<double>::Max();
		for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
		{
			const FVector2D& A = Poly[i];
			const FVector2D& B = Poly[j];
			if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X) bIn = !bIn;
			D = FMath::Min(D, FVector2D::Distance(P, FMath::ClosestPointOnSegment2D(P, A, B)));
		}
		return bIn ? 0 : D;
	}

	// (a triangle MeshFromGlb leaves out)
	bool Skipped(const otg::FGlbMesh& G, int32 t)
	{
		const int32 A = G.Indices[t], B = G.Indices[t + 1], C = G.Indices[t + 2], N = G.Positions.Num();
		return A == B || B == C || A == C || A < 0 || B < 0 || C < 0 || A >= N || B >= N || C >= N;
	}
}

// (a walk's number among a mesh's owners: past any building's)
static constexpr int32 WalkIds = 1 << 24;

int32 FOTGCourseProps::MapBuildingBy(const FVector2D& P, double Near) const
{
	int32 Best = INDEX_NONE;
	double D = Near;
	for (int32 b = 0; b < MapBuildings.Num(); b++)
		if (MapBuildings[b].Box.ExpandBy(Near).IsInside(P))
			if (const double E = DistToWalls(MapBuildings[b].Pts, P); E < D) { D = E; Best = b; }
	return Best;
}

TArray<int32> FOTGCourseProps::WalkOwners(const otg::FGlbMesh& G, bool bDrive) const
{
	TArray<int32> Own;
	Own.Init(INDEX_NONE, G.Indices.Num() / 3);
	for (int32 k = 0; k < MapWalks.Num(); k++)
	{
		const FIntPoint R = bDrive ? MapWalks[k].Drive : MapWalks[k].Trim;
		if (MapWalks[k].Of != INDEX_NONE) for (int32 t = R.X / 3; t < R.Y / 3 && t < Own.Num(); t++) Own[t] = WalkIds + k;
	}
	return Own;
}

void FOTGCourseProps::TrackMesh(UStaticMeshComponent* C, const TArray<int32>& Owners)
{
	const UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
	if (!Mesh || !Mesh->GetRenderData() || !Mesh->GetRenderData()->LODResources.Num()) return;
	const TSharedPtr<FOTGMapMesh> M = MakeShared<FOTGMapMesh>();
	M->Comp = C;
	int32 Tris = 0;
	for (const FStaticMeshSection& S : Mesh->GetRenderData()->LODResources[0].Sections) { M->Whole.Add(S); Tris += S.NumTriangles; }
	if (Tris != Owners.Num())
	{
		UE_LOG(LogOTGMapBuildings, Warning, TEXT("A buildings' mesh has %d triangles, %d expected: its buildings can't be taken out"), Tris, Owners.Num());
		return;
	}
	for (int32 t = 0; t < Owners.Num();)
	{
		int32 e = t + 1;
		while (e < Owners.Num() && Owners[e] == Owners[t]) e++;
		if (Owners[t] != INDEX_NONE) M->Runs.FindOrAdd(Owners[t]).Add(FIntPoint(t, e - t));
		t = e;
	}
	if (M->Runs.Num()) MapMeshes.Add(M);
}

void FOTGCourseProps::TrackGlb(UStaticMeshComponent* C, const otg::FGlbMesh& G, const TArray<int32>& Owners)
{
	TArray<int32> Kept;
	Kept.Reserve(Owners.Num());
	for (int32 t = 0; t * 3 + 2 < G.Indices.Num(); t++) if (!Skipped(G, t * 3)) Kept.Add(Owners.IsValidIndex(t) ? Owners[t] : INDEX_NONE);
	TrackMesh(C, Kept);
}

TArray<int32> FOTGCourseProps::OwnTriangles(otg::FGlbMesh& G) const
{
	const int32 N = G.Indices.Num() / 3;
	TArray<int32> Own;
	Own.Init(INDEX_NONE, N);
	if (!MapBuildings.Num() || !N) return Own;
	// (the buildings near each 16 m square)
	constexpr double Cell = 16, Near = 1.5;
	TMultiMap<FIntPoint, int32> At;
	for (int32 b = 0; b < MapBuildings.Num(); b++)
	{
		const FBox2D B = MapBuildings[b].Box.ExpandBy(Near);
		for (int32 j = FMath::FloorToInt32(B.Min.Y / Cell); j <= FMath::FloorToInt32(B.Max.Y / Cell); j++)
			for (int32 i = FMath::FloorToInt32(B.Min.X / Cell); i <= FMath::FloorToInt32(B.Max.X / Cell); i++) At.Add(FIntPoint(i, j), b);
	}
	auto Whose = [&](const FVector3f& V) {
		const FVector2D P(V.X + Course->Data->HeightX0, Course->Data->HeightZ1 - V.Z);
		int32 Best = INDEX_NONE;
		double D = Near;
		for (auto It = At.CreateConstKeyIterator(FIntPoint(FMath::FloorToInt32(P.X / Cell), FMath::FloorToInt32(P.Y / Cell))); It; ++It)
			if (const double E = DistToWalls(MapBuildings[It.Value()].Pts, P); E < D) { D = E; Best = It.Value(); }
		return Best;
	};
	TMap<FVector3f, int32> Corner;
	for (int32 t = 0; t < N; t++)
	{
		const FVector3f V[3] = { G.Positions[G.Indices[t * 3]], G.Positions[G.Indices[t * 3 + 1]], G.Positions[G.Indices[t * 3 + 2]] };
		int32 W = Whose((V[0] + V[1] + V[2]) / 3.f);
		for (int32 k = 0; k < 3 && W == INDEX_NONE; k++) W = Whose(V[k]);
		Own[t] = W;
		if (W != INDEX_NONE) for (const FVector3f& P : V) Corner.Add(P, W);
	}
	// (the eaves, wholly past the walls: whose corners they share)
	for (int32 t = 0; t < N; t++)
		for (int32 k = 0; k < 3 && Own[t] == INDEX_NONE; k++) if (const int32* W = Corner.Find(G.Positions[G.Indices[t * 3 + k]])) Own[t] = *W;
	// (a building's together)
	TArray<int32> Order, Sorted, Indices;
	for (int32 t = 0; t < N; t++) Order.Add(t);
	Order.StableSort([&](int32 A, int32 B) { return Own[A] < Own[B]; });
	Indices.Reserve(N * 3);
	Sorted.Reserve(N);
	for (int32 t : Order) { Indices.Append(&G.Indices[t * 3], 3); Sorted.Add(Own[t]); }
	G.Indices = MoveTemp(Indices);
	return Sorted;
}

void FOTGCourseProps::HideTaken()
{
	bTakenChanged = false;
	if (!Course->Data) return;
	const double T0 = FPlatformTime::Seconds();
	const FOTGStructures& S = Course->Data->Structures;
	TSet<int32> Out;
	if (S.Gone.Num()) for (int32 b = 0; b < MapBuildings.Num(); b++) if (S.IsGone(MapBuildings[b].Key)) Out.Add(b);
	TSet<int32> Hide = Out;
	for (int32 k = 0; k < MapWalks.Num() && Out.Num(); k++)
		if (Out.Contains(MapWalks[k].Of) && !S.Buildings.ContainsByPredicate([&](const FOTGPlacedBuilding& B) { return B.Over(MapWalks[k].Door, 1.6); })) Hide.Add(WalkIds + k);
	int32 Meshes = 0;
	for (const TSharedPtr<FOTGMapMesh>& M : MapMeshes)
	{
		UStaticMeshComponent* C = M->Comp.Get();
		UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
		if (!Mesh || !Mesh->GetRenderData()) continue;
		TSet<int32> Here;
		for (int32 b : Hide) if (M->Runs.Contains(b)) Here.Add(b);
		if (Here.Num() == M->Out.Num() && Here.Includes(M->Out)) continue;
		M->Out = Here;
		bTakenChanged = true;
		Meshes++;
		TArray<FIntPoint> Cut;
		for (int32 b : Here) Cut.Append(M->Runs[b]);
		Cut.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X < B.X; });
		TArray<FStaticMeshSection> Left;
		for (const FStaticMeshSection& W : M->Whole)
		{
			int32 From = W.FirstIndex / 3;
			const int32 End = From + W.NumTriangles;
			auto Add = [&](int32 To) {
				if (To <= From) return;
				FStaticMeshSection& P = Left.Add_GetRef(FStaticMeshSection(W));
				P.FirstIndex = From * 3;
				P.NumTriangles = To - From;
			};
			for (const FIntPoint& R : Cut)
			{
				if (R.X + R.Y <= From) continue;
				if (R.X >= End) break;
				Add(R.X);
				From = FMath::Min(R.X + R.Y, End);
			}
			Add(End);
		}
		// (nothing left of it: not drawn at all, its sections as they were)
		C->SetVisibility(Left.Num() > 0);
		if (!Left.Num()) continue;
		// (as UStaticMesh::BuildFromMeshDescriptions changes a mesh in use: the buffers are sent again,
		// so ray tracing's copy is made from the new sections too)
		FStaticMeshComponentRecreateRenderStateContext Again(Mesh, false, false);
		Mesh->ReleaseResources();
		Mesh->ReleaseResourcesFence.Wait();
		FStaticMeshSectionArray& Sections = Mesh->GetRenderData()->LODResources[0].Sections;
		Sections.Reset();
		for (const FStaticMeshSection& P : Left) Sections.Add(P);
#if WITH_EDITOR
		for (int32 i = 0; i < Sections.Num(); i++)
		{
			FMeshSectionInfo Info;
			Info.MaterialIndex = Sections[i].MaterialIndex;
			Info.bEnableCollision = Sections[i].bEnableCollision;
			Info.bCastShadow = Sections[i].bCastShadow;
			Mesh->GetSectionInfoMap().Set(0, i, Info);
		}
#endif
		Mesh->InitResources();
	}
	// (one of the player's moved about where one was: the shrubs there go or stay by it)
	if (!bTakenChanged && !Out.Num()) return;

	// the shrubs along their walls: gone with them, unless they're along another's too, or stand by
	// one the player put there instead
	constexpr double BedM = 7;
	for (FPlanting& P : Plantings)
	{
		UHierarchicalInstancedStaticMeshComponent* C = P.Comp.Get();
		if (!C) continue;
		TArray<FTransform> Show;
		for (const FTransform& X : P.All)
		{
			const FVector L = X.GetLocation() - Course->Data->LevelOrigin;
			const FVector2D At(L.X / 100 + Course->Data->HeightX0, Course->Data->HeightZ1 - L.Y / 100);
			auto By = [&](int32 b) { return MapBuildings[b].Box.ExpandBy(BedM).IsInside(At) && DistToWalls(MapBuildings[b].Pts, At) < BedM; };
			bool bOff = false;
			for (int32 b : Out) bOff |= By(b);
			if (bOff) for (int32 b = 0; b < MapBuildings.Num() && bOff; b++) if (!Out.Contains(b) && By(b)) bOff = false;
			if (bOff) for (const FOTGPlacedBuilding& B : S.Buildings) if (B.Over(At, BedM)) { bOff = B.Over(At, 0.8); break; }
			if (!bOff) Show.Add(X);
		}
		if (Show.Num() == P.Shown) continue;
		P.Shown = Show.Num();
		C->ClearInstances();
		C->AddInstances(Show, false, true);
	}
	if (bTakenChanged) UE_LOG(LogOTGMapBuildings, Display, TEXT("The course's own buildings: %d of %d taken out; %d meshes changed (%.0f ms)"), Out.Num(), MapBuildings.Num(), Meshes, (FPlatformTime::Seconds() - T0) * 1000);
}
