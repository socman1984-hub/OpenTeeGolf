// The runtime course's ground shaped in the course designer's Ground tab (see OTGRuntimeCourse.h,
// OTGGroundEdits.h, SOTGGroundDesigner.h): the change put into the ball's ground and the drawn ground
// at once, only the tiles it touched drawn again, and what stands on the ground stood on it again
// when the brush is let go.

#include "World/OTGCourseShared.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGSculpt, Log, All);

void FOTGCourseGround::Offset(const TMap<int32, int32>& Applied)
{
	const UOTGCourseData* D = Course->Data;
	const int32 N = D->HeightSamples;
	auto Add = [](TArray<uint16>& Hs, int32 K, int32 U) {
		if (Hs.IsValidIndex(K)) Hs[K] = uint16(FMath::Clamp(int32(Hs[K]) + U, 0, 65535));
	};
	const bool bWalls = HeightsBeforeWalls.Num() == N * N, bDataWalls = DataHeightsBeforeWalls.Num() == N * N, bDrawn = GroundHeights.Num() == N * N;
	const int32 Q = FMath::Max(1, TileQuads);
	for (const auto& P : Applied)
	{
		if (!P.Value) continue;
		// (the drawn ground: the course's, with the ponds' banks and the walls' backs shaped - the same
		// change on it, and on what the walls are put up from, so a wall changed later keeps it)
		if (bDrawn) Add(GroundHeights, P.Key, P.Value);
		if (bWalls) Add(HeightsBeforeWalls, P.Key, P.Value);
		if (bDataWalls) Add(DataHeightsBeforeWalls, P.Key, P.Value);
		// (the tiles with this sample in them - and its neighbours, whose slope it changes)
		const int32 I = P.Key % N, J = P.Key / N;
		for (int32 b = -1; b <= 1; b++)
			for (int32 a = -1; a <= 1; a++)
			{
				const int32 Ii = I + a, Jj = J + b;
				if (Ii < 0 || Jj < 0 || Ii >= N || Jj >= N) continue;
				const int32 Tx = FMath::Min(Ii / Q, TileCount - 1), Ty = FMath::Min(Jj / Q, TileCount - 1);
				TilesToRedraw.Add(Ty * TileCount + Tx);
				// (on a tile's edge: the one before it has it too)
				if (Ii % Q == 0 && Tx > 0) TilesToRedraw.Add(Ty * TileCount + Tx - 1);
				if (Jj % Q == 0 && Ty > 0) TilesToRedraw.Add((Ty - 1) * TileCount + Tx);
			}
	}
}

int32 AOTGRuntimeCourse::ShapeGround(const TMap<int32, int32>& Want, TMap<int32, int32>& Applied)
{
	if (!Data || !Want.Num()) return 0;
	TMap<int32, int32> Now;
	const int32 Changed = Data->ChangeGround(Want, &Now);
	Ground.Offset(Now);
	for (const auto& P : Now)
	{
		int32& A = Applied.FindOrAdd(P.Key);
		A += P.Value;
		if (!A) Applied.Remove(P.Key);
	}
	return Changed;
}

void AOTGRuntimeCourse::RedrawShapedGround()
{
	if (!Ground.TilesToRedraw.Num() || Ground.TileCount <= 0) return;
	const TSet<int32> Which = MoveTemp(Ground.TilesToRedraw);
	Ground.TilesToRedraw.Reset();
	Ground.RedrawTiles(Which);
}

void AOTGRuntimeCourse::GroundShapeDone(const FBox2D& Box)
{
	if (!Data) return;
	RedrawShapedGround();
	const double T0 = FPlatformTime::Seconds();
	// the grass grown again on the new ground
	if (Turf.Grass.IsValid()) Turf.Grass->SetDrawnHeights(Ground.GroundHeights, true);
	// the player's buildings, fences, roads and tracks on it
	if (!Data->Structures.IsEmpty()) BuildStructures(true);
	// the trees, rocks and bushes drawn again standing on it - only if one's in the shaped ground (they're
	// all drawn again together)
	bool bTrees = false;
	if (Box.bIsValid)
	{
		const FBox2D Near = Box.ExpandBy(3.0);
		Data->ForEachDesignedTree([&](int32, double X, double Z, double, float, const FOTGTreeEdit*) { bTrees |= Near.IsInside(FVector2D(X, Z)); });
	}
	if (bTrees) { const FOTGTreeDesign Same = Trees.TreeDesign(); Trees.SetTreeDesign(Same); }
	UE_LOG(LogOTGSculpt, Display, TEXT("Ground shaped: grass grown again%s (%.2f s)"), bTrees ? TEXT(", trees and rocks stood on it") : TEXT(""), FPlatformTime::Seconds() - T0);
}

double AOTGRuntimeCourse::DrawnGroundCmAt(double X, double Z) const
{
	return Data ? Ground.GroundAt((X - Data->HeightX0) * 100.0, (Data->HeightZ1 - Z) * 100.0) : 0.0;
}

bool AOTGRuntimeCourse::SaveGroundEdits(FString* Where) const
{
	if (!Data) return false;
	if (Where) *Where = FOTGGroundEdits::PathIn(Data->ExportDir);
	if (!Data->GroundEdits.Save(*Data)) return false;
	Data->GroundEditsSaved = Data->GroundEdits;
	UE_LOG(LogOTGSculpt, Display, TEXT("Ground saved: %d samples shaped (%s)"), Data->GroundEdits.Units.Num(), *FOTGGroundEdits::PathIn(Data->ExportDir));
	return true;
}

bool AOTGRuntimeCourse::GroundAlong(const FVector& Origin, const FVector& Dir, FVector2D& OutXZ, FVector& OutWorld) const
{
	if (!Data || Data->HeightSamples < 2) return false;
	auto Below = [&](const FVector& W) {
		const FVector C = Data->WorldToCourse(W);
		// (as it's drawn, where MarkRing puts its beads: a pond's banks are lifted over the course's own heights)
		return W.Z <= Data->LevelOrigin.Z + DrawnGroundCmAt(C.X, C.Z);
	};
	const FVector D = Dir.GetSafeNormal();
	double A = 0, B = -1;
	for (double T = 100; T < 400000; T += 150)
	{
		if (Below(Origin + D * T)) { B = T; break; }
		A = T;
	}
	if (B < 0) return false;
	for (int32 k = 0; k < 14; k++)
	{
		const double M = (A + B) / 2;
		(Below(Origin + D * M) ? B : A) = M;
	}
	OutWorld = Origin + D * B;
	// under water: back up the line to the surface, where the cursor's seen to be. (On the bed, metres
	// further on at a low angle, the ring stood away from the cursor. A few goes: a stream's surface slopes)
	double Top = Water.OpenWaterAt(OutWorld);
	if (D.Z < -1e-4)
		for (int32 k = 0; k < 8 && Top > -1e9 && Top < Origin.Z; k++)
		{
			const FVector S = Origin + D * ((Top - Origin.Z) / D.Z);
			if (k == 0 && S.Z <= OutWorld.Z) break;   // (the ground hit is over the water)
			const double Next = Water.OpenWaterAt(S);
			if (Next < -1e9) break;   // (no water there: the last good point)
			OutWorld = S;
			if (FMath::Abs(Next - Top) < 0.5) break;
			Top = Next;
		}
	const FVector C = Data->WorldToCourse(OutWorld);
	OutXZ = FVector2D(C.X, C.Z);
	// (off the heightmap: no ground to shape)
	return C.X >= Data->HeightX0 && C.Z <= Data->HeightZ1 && C.X <= Data->HeightX0 + (Data->HeightSamples - 1) * Data->MetresPerSample && C.Z >= Data->HeightZ1 - (Data->HeightSamples - 1) * Data->MetresPerSample;
}

void AOTGRuntimeCourse::MarkRing(const FVector2D& XZ, double RadiusM, bool bAlt, TFunction<bool(double X, double Z)> CanPlace)
{
	if (!Data) return;
	RingMarkAt = FPlatformTime::Seconds();
	if (!RingMark)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Sphere || !Base) return;
		RingMat = UMaterialInstanceDynamic::Create(Base, this);
		RingMark = NewObject<UInstancedStaticMeshComponent>(this);
		RingMark->SetStaticMesh(Sphere);
		RingMark->SetMaterial(0, RingMat);
		RingMark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RingMark->SetCastShadow(false);
		RingMark->SetMobility(EComponentMobility::Movable);
		// (its beads' last places kept, so it's drawn moving: moved as if teleported, the temporal
		// upscaler took them for still and smeared old frames of the ring across the ground)
		RingMark->SetHasPerInstancePrevTransforms(true);
		RingMark->SetupAttachment(RootComponent);
		RingMark->RegisterComponent();
		// (the red beads: a copy in its own colour)
		UMaterialInstanceDynamic* No = UMaterialInstanceDynamic::Create(Base, this);
		No->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.9f, 0.06f, 0.04f));
		RingMarkNo = NewObject<UInstancedStaticMeshComponent>(this);
		RingMarkNo->SetStaticMesh(Sphere);
		RingMarkNo->SetMaterial(0, No);
		RingMarkNo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RingMarkNo->SetCastShadow(false);
		RingMarkNo->SetMobility(EComponentMobility::Movable);
		RingMarkNo->SetHasPerInstancePrevTransforms(true);
		RingMarkNo->SetupAttachment(RootComponent);
		RingMarkNo->RegisterComponent();
	}
	RingMat->SetVectorParameterValue(TEXT("Color"), bAlt ? FLinearColor(0.25f, 0.6f, 1.f) : FLinearColor(1.f, 0.72f, 0.08f));
	// beads round the edge on the ground, bigger for a bigger brush, and one in the middle
	const double R = FMath::Max(0.5, RadiusM);
	const int32 Count = FMath::Clamp(FMath::RoundToInt32(2 * PI * R / 0.9), 24, 96);
	const double Bead = FMath::Clamp(R * 0.025, 0.12, 0.45);   // (metres across)
	TArray<FTransform> Xf, XfNo;
	Xf.Reserve(Count + 1);
	auto At = [&](double X, double Z, double Size) {
		// (on the ground as it's drawn - the ponds' banks lifted - or the water over it: at the course's
		// own heights the beads sank into the bank and under the pond, and the ring went near the water)
		FVector W = Data->CourseToWorld(FVector(X, Data->GroundAt(X, Z), Z));
		W.Z = FMath::Max(Data->LevelOrigin.Z + DrawnGroundCmAt(X, Z), Water.OpenWaterAt(W)) + Size * 30.0;
		(CanPlace && !CanPlace(X, Z) ? XfNo : Xf).Add(FTransform(FQuat::Identity, W, FVector(Size)));   // (the engine's sphere: a metre across)
	};
	for (int32 k = 0; k < Count; k++)
	{
		const double A = 2 * PI * k / Count;
		At(XZ.X + FMath::Cos(A) * R, XZ.Y + FMath::Sin(A) * R, Bead);
	}
	At(XZ.X, XZ.Y, Bead * 1.4);
	auto Set = [](UInstancedStaticMeshComponent* C, const TArray<FTransform>& T) {
		if (C->GetInstanceCount() == T.Num()) { if (T.Num()) C->BatchUpdateInstancesTransforms(0, T, true, true, false); }
		else { C->ClearInstances(); if (T.Num()) C->AddInstances(T, false, true); }
		C->SetVisibility(T.Num() > 0);
	};
	Set(RingMark, Xf);
	if (RingMarkNo) Set(RingMarkNo, XfNo);
}

// ------------------------------------------------------------------ the bare ground

void AOTGRuntimeCourse::SetBareGround(bool bOn)
{
	if (bOn == bBare) return;
	bBare = bOn;
	if (bOn)
	{
		// (the houses: actors of their own)
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->GetClass()->GetName().StartsWith(TEXT("Hearthline")) && !It->IsHidden()) { It->SetActorHiddenInGame(true); BareActors.Add(*It); }
		ApplyBare();
		return;
	}
	for (const TWeakObjectPtr<UPrimitiveComponent>& C : BareHidden) if (C.IsValid()) C->SetVisibility(true);
	for (const TWeakObjectPtr<AActor>& A : BareActors) if (A.IsValid()) A->SetActorHiddenInGame(false);
	BareHidden.Reset();
	BareActors.Reset();
}

// Every instanced part of the course hidden but the designers' marks and the bridges' walls: the
// grass, turf blades, trees, bushes, rocks and cars are all instances; the ground's tiles, the water
// and the land beyond aren't
void AOTGRuntimeCourse::ApplyBare()
{
	BareAt = FPlatformTime::Seconds();
	TInlineComponentArray<UInstancedStaticMeshComponent*> All(this);
	for (UInstancedStaticMeshComponent* C : All)
	{
		if (!C || !C->IsVisible() || C == RingMark || C == RingMarkNo || C == PondMarks || C == WallMark || C == Trees.PickRing || C == Trees.ForestBeads || WallParts.Contains(C)) continue;
		C->SetVisibility(false);
		BareHidden.Add(C);
	}
}
