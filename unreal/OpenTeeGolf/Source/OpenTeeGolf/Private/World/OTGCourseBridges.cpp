// The runtime course's bridges (see OTGRuntimeCourse.h, OTGBridges.h): a mesh each, made here as
// the props' are, in the props' bridge material (colours per vertex); the gold posts the bridge
// designer marks points with.

#include "World/OTGCourseShared.h"
#include "World/OTGBridges.h"
#include "World/OTGKiteDemo.h"
#include "MeshDescription.h"

namespace
{
	UStaticMesh* MeshFrom(UObject* Owner, FMeshDescription& MD, UMaterialInterface* Mat)
	{
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Owner);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat, TEXT("Main")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions({ &MD }, Params);
		return Mesh;
	}
}

const FOTGBridgeDesign& AOTGRuntimeCourse::BridgeDesign() const
{
	static const FOTGBridgeDesign None;
	return Data ? Data->Bridges : None;
}

void AOTGRuntimeCourse::SetBridges(const FOTGBridgeDesign& Design)
{
	if (!Data) return;
	// (the walls at the water's edge changed: put up as they are now, the ground round them shaped and
	// drawn again, the grass grown again on it)
	const bool bWalls = !Data->Bridges.SameWalls(Design);
	Data->Bridges = Design;
	if (bWalls)
	{
		Ground.ApplyWalls(true);
		if (Turf.Grass.IsValid()) Turf.Grass->SetDrawnHeights(Ground.GroundHeights, true);
	}
	BuildBridges();
}

bool AOTGRuntimeCourse::SaveBridges(FString* Where) const
{
	if (!Data) return false;
	if (Where) *Where = FPaths::Combine(Data->ExportDir, TEXT("bridges.json"));
	return Data->Bridges.Save(Data->ExportDir);
}

FOTGBridgeDesign AOTGRuntimeCourse::SavedBridges() const
{
	return Data ? FOTGBridgeDesign::Load(Data->ExportDir) : FOTGBridgeDesign();
}

double AOTGRuntimeCourse::GroundHeightAt(double X, double Z) const
{
	return Data ? Data->GroundAt(X, Z) : 0.0;
}

FVector AOTGRuntimeCourse::CourseToWorldAt(double X, double Y, double Z) const
{
	return Data ? Data->CourseToWorld(FVector(X, Y, Z)) : FVector::ZeroVector;
}

void AOTGRuntimeCourse::BuildBridges()
{
	for (UStaticMeshComponent* C : BridgeMeshes)
		if (C) { Parts.Remove(C); C->DestroyComponent(); }
	BridgeMeshes.Reset();
	BuildWaterWalls();   // (their look is the bridge design's too)
	// (the grass kept off them - their ends sit on the ground: OTGGrass.h)
	if (Data && Turf.Grass.IsValid()) Turf.Grass->SetBridges(Data->Bridges);
	if (!Data || !Data->Bridges.Bridges.Num()) return;
	UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
	if (!Mat) Mat = Load<UMaterialInterface>(TEXT("M_Prop_building"));
	for (const FOTGBridge& B : Data->Bridges.Bridges)
	{
		// (the mesh about its first end: the level's centimetres are large numbers)
		const FVector Origin = Data->CourseToWorld(FVector(B.AX, B.AY, B.AZ));
		FMeshDescription MD;
		B.BuildMesh(MD, [this](const FVector& P) { return Data->CourseToWorld(P); }, Origin, [this](double X, double Z) { return Data->GroundAt(X, Z); });
		if (!MD.Triangles().Num()) continue;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(MeshFrom(this, MD, Mat));
		C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		C->SetWorldLocation(Origin);
		BridgeMeshes.Add(C);
		Parts.Add(C);
	}
	UE_LOG(LogTemp, Display, TEXT("Bridges: %d drawn"), BridgeMeshes.Num());
}

// The walls at the water's edge (FOTGCourseGround::PlanWaterWalls found them). Stone: the game's river
// rocks and field stones laid in courses 32 cm high from under the water to the turf, each turned and
// sized a little its own way, the wall leaning back as it rises, flatter stones along the top reaching
// back over the bank (where the rock pack isn't in the game: blocks, otg::WaterWallMesh). Wood: boards,
// posts and a cap board in the bridges' timber. Drawn as far as the trees
void AOTGRuntimeCourse::BuildWaterWalls()
{
	for (UActorComponent* C : WallParts)
		if (C) { Parts.Remove(C); C->DestroyComponent(); }
	WallParts.Reset();
	if (!Data || !Water.Walls.Num()) return;
	const FVector O = Data->LevelOrigin;
	TArray<UStaticMesh*> Rocks;
	for (const TCHAR* Model : { TEXT("river"), TEXT("field") })
		for (const TCHAR* Path : otgkite::RockMeshes(Model))
			if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Path)) Rocks.Add(M);
	UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
	if (!Mat) Mat = Load<UMaterialInterface>(TEXT("M_Prop_building"));
	TMap<UStaticMesh*, TArray<FTransform>> ByMesh;
	FRandomStream R(7331);
	int32 Stone = 0, Wood = 0, Stones = 0;
	for (const FOTGCourseWater::FWall& W : Water.Walls)
	{
		if (W.Look == TEXT("none")) continue;
		const bool bWood = W.Look == TEXT("wood");
		if (!bWood && Rocks.Num())
		{
			Stone++;
			const double Bottom = W.Level - 35.0;
			double Run = 0;
			for (int32 k = 0; k + 1 < W.Pts.Num(); k++)
			{
				const double Len = FVector::Dist2D(W.Pts[k], W.Pts[k + 1]);
				const FVector Tan = (W.Pts[k + 1] - W.Pts[k]).GetSafeNormal2D();
				const FVector In(W.In[k].X, W.In[k].Y, 0);
				for (double T = FMath::Fmod(Run, 40.0) > 0 ? 40.0 - FMath::Fmod(Run, 40.0) : 0.0; T < Len; T += 40.0)
				{
					const FVector P = W.Pts[k] + Tan * T;
					const double Top = FMath::Lerp(W.Pts[k].Z, W.Pts[k + 1].Z, T / FMath::Max(Len, 1.0));
					int32 Row = 0;
					for (double Z0 = Bottom; Z0 < Top - 2; Z0 += 32.0, Row++)
					{
						const bool bCap = Z0 + 32.0 >= Top;
						const double H = bCap ? 30.0 : 38.0, Depth = bCap ? 85.0 : 70.0;
						const double Cz = bCap ? Top + 4.0 - H / 2 : Z0 + 16.0;
						// (each course staggered half a stone, stepped back 3 cm on the one under it)
						const double Shift = (Row % 2) ? 20.0 : 0.0;
						const double Out = -45.0 + Row * 3.0 + Depth / 2 - (bCap ? 5.0 : 0.0);
						const FVector C = FVector(P.X, P.Y, 0) + Tan * Shift + In * Out + FVector(0, 0, Cz);
						UStaticMesh* Mesh = Rocks[R.RandRange(0, Rocks.Num() - 1)];
						const FBox B = Mesh->GetBoundingBox();
						const FVector Sz = B.GetSize().ComponentMax(FVector(1.0));
						const double J = R.FRandRange(0.85f, 1.15f);
						const FVector Scale(58.0 * J / Sz.X, Depth * R.FRandRange(0.9f, 1.1f) / Sz.Y, H * R.FRandRange(0.85f, 1.15f) / Sz.Z);
						const FQuat Rot = FRotator(R.FRandRange(-6.f, 6.f), FMath::RadiansToDegrees(FMath::Atan2(Tan.Y, Tan.X)) + R.FRandRange(-12.f, 12.f), R.FRandRange(-6.f, 6.f)).Quaternion();
						// (its middle where the stone goes: the mesh's own pivot is anywhere)
						const FVector At = C - Rot.RotateVector(B.GetCenter() * Scale);
						ByMesh.FindOrAdd(Mesh).Add(FTransform(Rot, At + O, Scale));
						Stones++;
					}
				}
				Run += Len;
			}
			continue;
		}
		// wood, or stone blocks where the game has no rock meshes
		bWood ? Wood++ : Stone++;
		TArray<FVector> Line, In;
		for (int32 k = 0; k < W.Pts.Num(); k++) { Line.Add(W.Pts[k] + O); In.Add(FVector(W.In[k].X, W.In[k].Y, 0)); }
		const FVector Origin = Line[0];
		FMeshDescription MD;
		otg::WaterWallMesh(MD, Line, In, W.Level - 35.0 + O.Z, Origin, bWood);
		if (!MD.Triangles().Num()) continue;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(MeshFrom(this, MD, Mat));
		C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		C->SetWorldLocation(Origin);
		WallParts.Add(C);
		Parts.Add(C);
	}
	for (auto& P : ByMesh) WallParts.Add(Instances(P.Key, P.Value, 90000, 130000));
	UE_LOG(LogTemp, Display, TEXT("Water walls drawn: %d stone (%d stones), %d wood"), Stone, Stones, Wood);
}

// The wall nearest a point on the ground (the level's cm), within 3 m of its line: its number in the
// walls as they stand, or -1
int32 AOTGRuntimeCourse::PickWaterWall(const FVector& At) const
{
	if (!Data) return -1;
	const FVector2D P(At.X - Data->LevelOrigin.X, At.Y - Data->LevelOrigin.Y);
	int32 Best = -1;
	double Bd = 300.0 * 300.0;
	for (int32 w = 0; w < Water.Walls.Num(); w++)
		for (const FVector& Q : Water.Walls[w].Pts)
		{
			const double D2 = FVector2D::DistSquared(FVector2D(Q.X, Q.Y), P);
			if (D2 < Bd) { Bd = D2; Best = w; }
		}
	return Best;
}

bool AOTGRuntimeCourse::WaterWallInfo(int32 I, FOTGWallInfo& Out) const
{
	if (!Data || !Water.Walls.IsValidIndex(I)) return false;
	const FOTGCourseWater::FWall& W = Water.Walls[I];
	Out.Added = W.Added;
	Out.Edit = W.Edit;
	Out.Look = W.Look;
	double Len = 0;
	for (int32 k = 0; k + 1 < W.Pts.Num(); k++) Len += FVector::Dist2D(W.Pts[k], W.Pts[k + 1]);
	Out.LengthM = Len / 100.0;
	const FVector& M = W.Pts[W.Pts.Num() / 2];
	Out.Mid = FVector2D(Data->HeightX0 + M.X / 100.0, Data->HeightZ1 - M.Y / 100.0);
	return true;
}

// (the wall now standing that's this one: added number Added, or the found one with a point near Mid)
int32 AOTGRuntimeCourse::FindWaterWall(int32 Added, const FVector2D& Mid) const
{
	if (!Data) return -1;
	for (int32 w = 0; w < Water.Walls.Num(); w++)
	{
		const FOTGCourseWater::FWall& W = Water.Walls[w];
		if (Added >= 0) { if (W.Added == Added) return w; continue; }
		if (W.Added >= 0) continue;
		const FVector2D At((Mid.X - Data->HeightX0) * 100.0, (Data->HeightZ1 - Mid.Y) * 100.0);
		for (const FVector& P : W.Pts) if (FVector2D::DistSquared(FVector2D(P.X, P.Y), At) < 200.0 * 200.0) return w;
	}
	return -1;
}

bool AOTGRuntimeCourse::CanWallBetween(const FVector2D& A, const FVector2D& B) const
{
	if (!Data) return false;
	FOTGWaterWall W;
	return Ground.WallBetween(FVector2D((A.X - Data->HeightX0) * 100.0, (Data->HeightZ1 - A.Y) * 100.0), FVector2D((B.X - Data->HeightX0) * 100.0, (Data->HeightZ1 - B.Y) * 100.0), W);
}

int32 AOTGRuntimeCourse::PickBridge(const FVector& Origin, const FVector& Dir, double MaxT) const
{
	if (!Data || !Data->Bridges.Bridges.Num()) return -1;
	// (along the line, 20 cm at a time, as far as 1.5 km: the first point on or just under a deck)
	const double Far = FMath::Min(MaxT + 300.0, 150000.0);
	for (double T = 0; T < Far; T += 20)
	{
		const FVector C = Data->WorldToCourse(Origin + Dir * T);
		double Top = 0;
		const int32 I = Data->Bridges.At(C.X, C.Z, &Top);
		if (I >= 0 && C.Y <= Top + 1.2 && C.Y >= Top - 1.0) return I;
	}
	return -1;
}

void AOTGRuntimeCourse::MarkPoints(const TArray<FVector>& Points)
{
	if (!PointMarkMesh)
	{
		FMeshDescription MD;
		otg::BridgeMarkerMesh(MD, 260);
		UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
		if (!Mat) Mat = Load<UMaterialInterface>(TEXT("M_Prop_building"));
		PointMarkMesh = MeshFrom(this, MD, Mat);
	}
	while (PointMarks.Num() < Points.Num())
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(PointMarkMesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCastShadow(false);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		PointMarks.Add(C);
	}
	for (int32 i = 0; i < PointMarks.Num(); i++)
	{
		PointMarks[i]->SetVisibility(i < Points.Num());
		if (i < Points.Num()) PointMarks[i]->SetWorldLocation(Points[i]);
	}
	PointMarksAt = FPlatformTime::Seconds();
}

void AOTGRuntimeCourse::MarkWall(int32 I, TArray<FVector>& Ends)
{
	if (!Data || !Water.Walls.IsValidIndex(I)) return;
	const FOTGCourseWater::FWall& W = Water.Walls[I];
	if (W.Pts.Num() < 2) return;
	const FVector O = Data->LevelOrigin;
	Ends.Add(W.Pts[0] + O);
	Ends.Add(W.Pts.Last() + O);
	WallMarkAt = FPlatformTime::Seconds();
	if (!WallMark)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Sphere || !Base) return;
		UMaterialInstanceDynamic* Gold = UMaterialInstanceDynamic::Create(Base, this);
		Gold->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.72f, 0.08f));
		WallMark = NewObject<UInstancedStaticMeshComponent>(this);
		WallMark->SetStaticMesh(Sphere);
		WallMark->SetMaterial(0, Gold);
		WallMark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WallMark->SetCastShadow(false);
		WallMark->SetMobility(EComponentMobility::Movable);
		WallMark->SetupAttachment(RootComponent);
		WallMark->RegisterComponent();
	}
	// (laid again only when it's another wall, or this one changed)
	const FString Key = FString::Printf(TEXT("%d %d %.0f %.0f"), I, W.Pts.Num(), W.Pts[0].X, W.Pts.Last().Y);
	if (Key != WallMarkKey)
	{
		WallMarkKey = Key;
		WallMark->ClearInstances();
		// (a bead every 70 cm along its top, just over it)
		for (int32 k = 0; k + 1 < W.Pts.Num(); k++)
		{
			const double Len = FVector::Dist(W.Pts[k], W.Pts[k + 1]);
			const int32 N = FMath::Max(1, FMath::RoundToInt(Len / 70.0));
			for (int32 j = 0; j < N || (k + 2 == W.Pts.Num() && j == N); j++)
				WallMark->AddInstance(FTransform(FRotator::ZeroRotator, FMath::Lerp(W.Pts[k], W.Pts[k + 1], double(j) / N) + O + FVector(0, 0, 30), FVector(0.3)), true);
		}
	}
	if (!WallMark->IsVisible()) WallMark->SetVisibility(true);
}

void AOTGRuntimeCourse::UpdateMarkPoints()
{
	if (WallMark && WallMark->IsVisible() && FPlatformTime::Seconds() - WallMarkAt > 0.25) WallMark->SetVisibility(false);
	if (RingMark && RingMark->IsVisible() && FPlatformTime::Seconds() - RingMarkAt > 0.25) RingMark->SetVisibility(false);
	if (!PointMarks.Num() || FPlatformTime::Seconds() - PointMarksAt < 0.25) return;
	for (UStaticMeshComponent* C : PointMarks) if (C && C->IsVisible()) C->SetVisibility(false);
}
