// The runtime course in the Simple (cartoon) quality (otg::prefs::Cartoon; see OTGCourseParts.h): its
// trees, bushes and rocks as plain shapes in flat colours - cheap to draw on a slow PC, and the trees
// exactly the trunks and crowns the ball meets (UOTGCourseData::FillTrees).

#include "World/OTGRuntimeCourse.h"
#include "App/OTGPrefs.h"

#include "Course/OTGCourseData.h"
#include "Physics/OTGPlayCourse.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"

namespace
{
	// (the engine's shape as a Nanite mesh, build_course.py build_toon_meshes - a big course has a
	// hundred thousand - or the engine's own, all full detail, if that's missing)
	UStaticMesh* Shape(const TCHAR* Name)
	{
		if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/OpenTeeGolf/Game/Runtime/SM_Toon_%s.SM_Toon_%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
			return M;
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
	}

	// (a shape's transform: its box's bottom middle at Foot, Size cm across x and y and tall)
	FTransform Stand(UStaticMesh* M, const FVector& Foot, double Across, double Tall, double Yaw = 0)
	{
		const FBox B = M->GetBoundingBox();
		const FVector Sz = B.GetSize().ComponentMax(FVector(1.0));
		const FVector Scale(Across / Sz.X, Across / Sz.Y, Tall / Sz.Z);
		const FVector Bottom(B.GetCenter().X, B.GetCenter().Y, B.Min.Z);
		const FQuat Q = FRotator(0, Yaw, 0).Quaternion();
		return FTransform(Q, Foot - Q.RotateVector(Bottom * Scale), Scale);
	}

	// (a flat colour, a little its own: Hash between A and B)
	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, double Hash)
	{
		return FLinearColor::LerpUsingHSV(A, B, float(Hash));
	}

	const FLinearColor Bark(0.075f, 0.045f, 0.025f);
	const FLinearColor LeafA(0.045f, 0.13f, 0.025f), LeafB(0.10f, 0.22f, 0.035f);
	const FLinearColor NeedleA(0.022f, 0.075f, 0.035f), NeedleB(0.04f, 0.12f, 0.05f);
	const FLinearColor BushA(0.05f, 0.15f, 0.03f), BushB(0.09f, 0.20f, 0.04f);
	const FLinearColor RockA(0.20f, 0.19f, 0.17f), RockB(0.30f, 0.29f, 0.26f);
}

UHierarchicalInstancedStaticMeshComponent* FOTGCourseTrees::ToonShapes(UStaticMesh* Mesh, const TArray<FTransform>& Xfs, const TArray<FLinearColor>& Colours, int32 CullFrom, int32 CullTo, bool bShadow)
{
	UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Toon_Solid"));
	if (!Mesh || !Xfs.Num()) return nullptr;
	UHierarchicalInstancedStaticMeshComponent* C = Course->Instances(Mesh, Xfs, CullFrom, CullTo, 3);
	if (Mat) for (int32 i = 0; i < FMath::Max(1, C->GetNumMaterials()); i++) C->SetMaterial(i, Mat);
	// (the colours are for the cartoon's own light: in the ordinary one - the tree packs missing - they
	// read as a pale mint, so darker there)
	const float K = otg::prefs::Cartoon() ? 1.f : 0.3f;
	for (int32 i = 0; i < Colours.Num() && i < Xfs.Num(); i++) C->SetCustomData(i, TArray<float>({ Colours[i].R * K, Colours[i].G * K, Colours[i].B * K }), false);
	C->SetCastShadow(bShadow);
	C->SetEvaluateWorldPositionOffset(false);
	C->bAffectDistanceFieldLighting = false;
	C->MarkRenderStateDirty();
	return C;
}

void FOTGCourseTrees::BuildToonTrees()
{
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Ball = Shape(TEXT("Sphere"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	if (!Cyl || !Ball || !Cone) { UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("Cartoon trees: no engine shapes")); return; }
	otg::PlayTrees Ball3;
	Course->Data->FillTrees(Ball3);
	TArray<FTransform> Trunks, Blobs, Cones;
	TArray<FLinearColor> TrunkCol, BlobCol, ConeCol;
	auto W = [this](double X, double Y, double Z) { return Course->Data->CourseToWorld(FVector(X, Y, Z)); };
	for (const otg::Tree& T : Ball3.all)
	{
		const double G = Course->Data->GroundAt(T.x, T.z);
		const double H1 = FOTGTreeDesign::Hash01(T.x, T.z, 61), H2 = FOTGTreeDesign::Hash01(T.x, T.z, 67);
		// the trunk: from just under the ground into the crown
		// (no thicker than a real trunk: a conifer's in the ball's trees is as wide as its lowest boughs)
		const double R = FMath::Clamp(T.trunkR, 0.12, T.cone ? FMath::Min(0.3, T.coneR * 0.12) : 0.45) * 1.15;
		const double Top = T.cone ? T.coneBase + T.coneH * 0.3 : FMath::Max(T.trunkTop, T.cy);
		if (Top > G)
		{
			Trunks.Add(Stand(Cyl, W(T.x, G - 0.2, T.z), R * 200.0, (Top - G + 0.2) * 100.0));
			TrunkCol.Add(Bark);
		}
		if (T.cone)
		{
			// two cones, the upper one smaller, together as tall and wide as the ball's
			const FLinearColor C = Mix(NeedleA, NeedleB, H1);
			Cones.Add(Stand(Cone, W(T.x, T.coneBase, T.z), T.coneR * 200.0, T.coneH * 0.62 * 100.0, H2 * 360));
			Cones.Add(Stand(Cone, W(T.x, T.coneBase + T.coneH * 0.38, T.z), T.coneR * 0.72 * 200.0, T.coneH * 0.62 * 100.0, H1 * 360));
			ConeCol.Add(C); ConeCol.Add(C * 1.12f);
			continue;
		}
		// a crown: its ball as the ball meets it, and two smaller ones off its sides (a little lighter on top)
		const FLinearColor C = Mix(LeafA, LeafB, H1);
		const double A = H2 * 2 * PI;
		Blobs.Add(Stand(Ball, W(T.x, T.cy - T.rv, T.z), T.rh * 200.0, T.rv * 200.0));
		BlobCol.Add(C);
		for (int32 k = 0; k < 2; k++)
		{
			const double Ak = A + k * PI * 0.9, S = k ? 0.62 : 0.7;
			const double Ox = FMath::Cos(Ak) * T.rh * 0.55, Oz = FMath::Sin(Ak) * T.rh * 0.55, Oy = k ? -0.15 : 0.3;
			Blobs.Add(Stand(Ball, W(T.x + Ox, T.cy + Oy * T.rv - T.rv * S, T.z + Oz), T.rh * S * 200.0, T.rv * S * 200.0));
			BlobCol.Add(k ? C * 0.9f : C * 1.12f);
		}
	}
	for (UHierarchicalInstancedStaticMeshComponent* C : { ToonShapes(Cyl, Trunks, TrunkCol, TreeCull[0], TreeCull[1]), ToonShapes(Ball, Blobs, BlobCol, TreeCull[0], TreeCull[1]), ToonShapes(Cone, Cones, ConeCol, TreeCull[0], TreeCull[1]) })
		if (C) TreeComps.Add(C);
	TreeCount = int32(Ball3.all.size());
	// (nothing to fade when a tree's in the way, nor to tint one at a time: plain shapes)
	for (FOTGCourseTrees::FDrawn& D : DrawnTrees) { D.Instance = INDEX_NONE; D.bColourable = false; }
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Trees: %d, cartoon (%d trunks, %d leaf blobs, %d cones)"), TreeCount, Trunks.Num(), Blobs.Num(), Cones.Num());
}

void FOTGCourseTrees::BuildToonBushes()
{
	UStaticMesh* Ball = Shape(TEXT("Sphere"));
	if (!Ball) return;
	TArray<FTransform> Xfs;
	TArray<FLinearColor> Cols;
	// (a dome on the ground, as the ball meets it: its reach across, its height up)
	for (const FOTGCourseTrees::FDrawn& D : DrawnBushes)
	{
		Xfs.Add(Stand(Ball, D.Base - FVector(0, 0, D.H * 0.1), D.R * 2.2, D.H * 1.1, FOTGTreeDesign::Hash01(D.X, D.Z, 71) * 360));
		Cols.Add(Mix(BushA, BushB, FOTGTreeDesign::Hash01(D.X, D.Z, 73)));
	}
	if (UHierarchicalInstancedStaticMeshComponent* C = ToonShapes(Ball, Xfs, Cols, TreeCull[0], TreeCull[1])) BushComps.Add(C);
	BushCount = Xfs.Num();
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Bushes: %d, cartoon"), BushCount);
}

TArray<FLinearColor> FOTGCourseTrees::ToonRockColours(const TArray<FTransform>& Xfs)
{
	// (the rocks keep their own shapes: each in a flat grey of its own)
	TArray<FLinearColor> Out;
	for (const FTransform& X : Xfs) Out.Add(Mix(RockA, RockB, FOTGTreeDesign::Hash01(X.GetLocation().X / 100.0, X.GetLocation().Y / 100.0, 79)));
	return Out;
}
