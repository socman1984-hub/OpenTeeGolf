// Meshes made in code for the range games' props (OTGRangeTargets.cpp: the boats and the pond's stone
// edge; OTGKnockdown.cpp: the blocks' faces - planks, stone, brick, windows): triangles with a colour
// at each corner, made a static mesh drawn with one of the game's prop materials (M_Prop_car, glossy
// paint; M_Prop_building, matt), which read a vertex's colour from its UVs (red and green in the
// first, blue in the second). Colours here are given as they should look on screen, 0..1: the range's
// sun shows an albedo about four times brighter than that, so Make scales them by Gain.
#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Materials/MaterialInterface.h"

namespace otg::propmesh
{
	struct FMesh
	{
		TArray<FVector3f> P, N;
		TArray<FLinearColor> C;
		TArray<int32> I;
		float Gain = 0.27f;   // (what's drawn: the colours given times this - see the top)

		int32 Vtx(const FVector& At, const FVector& Nm, const FLinearColor& Col)
		{
			P.Add(FVector3f(At));
			N.Add(FVector3f(Nm.GetSafeNormal()));
			C.Add(Col);
			return P.Num() - 1;
		}
		// (a triangle facing Facing: wound so Unreal takes that side as its front - its normal (C-A)x(B-A))
		void Tri(int32 A, int32 B, int32 Cc, const FVector& Facing)
		{
			const FVector Pa(P[A]), Pb(P[B]), Pc(P[Cc]);
			const FVector X = FVector::CrossProduct(Pc - Pa, Pb - Pa);
			if (X.SizeSquared() < 1e-12) return;
			if (FVector::DotProduct(X, Facing) >= 0) I.Append({ A, B, Cc });
			else I.Append({ A, Cc, B });
		}
		// (a flat four-sided face A B C D, round its edge, facing Out - its own corners, so its colour and
		// normal are its own)
		void Quad(const FVector& A, const FVector& B, const FVector& Cc, const FVector& D, const FVector& Out, const FLinearColor& Col)
		{
			FVector Nm = FVector::CrossProduct(Cc - A, D - B).GetSafeNormal();
			if (Nm.IsNearlyZero()) Nm = Out.GetSafeNormal();
			if (FVector::DotProduct(Nm, Out) < 0) Nm = -Nm;
			const int32 a = Vtx(A, Nm, Col), b = Vtx(B, Nm, Col), c = Vtx(Cc, Nm, Col), d = Vtx(D, Nm, Col);
			Tri(a, b, c, Nm);
			Tri(a, c, d, Nm);
		}
		// A raised tile on a face: its foot the rectangle O + [0,Du] U + [0,Dv] V, its top Up higher along
		// Out and drawn in by Inset all round (a bevel) - the top and four sides
		void Tile(const FVector& O, const FVector& U, const FVector& V, const FVector& Out, double Du, double Dv, double Up, double Inset, const FLinearColor& Col, const FLinearColor& SideCol)
		{
			const FVector F0 = O, F1 = O + U * Du, F2 = O + U * Du + V * Dv, F3 = O + V * Dv;
			const double In = FMath::Min(Inset, FMath::Min(Du, Dv) * 0.3);
			const FVector Lift = Out * Up;
			const FVector T0 = F0 + U * In + V * In + Lift, T1 = F1 - U * In + V * In + Lift, T2 = F2 - U * In - V * In + Lift, T3 = F3 + U * In - V * In + Lift;
			Quad(T0, T1, T2, T3, Out, Col);
			Quad(F0, F1, T1, T0, (Out - V).GetSafeNormal(), SideCol);
			Quad(F1, F2, T2, T1, (Out + U).GetSafeNormal(), SideCol);
			Quad(F2, F3, T3, T2, (Out + V).GetSafeNormal(), SideCol);
			Quad(F3, F0, T0, T3, (Out - U).GetSafeNormal(), SideCol);
		}
		// A box from eight corners (the bottom four round, then the top four above them), every face
		void Box(const FVector K[8], const FLinearColor& Col, bool bBottom = true)
		{
			FVector Mid = FVector::ZeroVector;
			for (int32 k = 0; k < 8; k++) Mid += K[k] / 8;
			auto Face = [&](int32 a, int32 b, int32 c, int32 d) { const FVector M = (K[a] + K[b] + K[c] + K[d]) / 4; Quad(K[a], K[b], K[c], K[d], M - Mid, Col); };
			Face(4, 5, 6, 7);
			if (bBottom) Face(0, 1, 2, 3);
			Face(0, 1, 5, 4); Face(1, 2, 6, 5); Face(2, 3, 7, 6); Face(3, 0, 4, 7);
		}
		// A round tube from A to B, R across, Sides sides (masts, booms, wires)
		void Tube(const FVector& A, const FVector& B, double R, const FLinearColor& Col, int32 Sides = 8)
		{
			const FVector Ax = (B - A).GetSafeNormal();
			if (Ax.IsNearlyZero()) return;
			const FVector U = FVector::CrossProduct(Ax, FMath::Abs(Ax.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
			const FVector V = FVector::CrossProduct(Ax, U);
			TArray<int32> Ia, Ib;
			for (int32 k = 0; k < Sides; k++)
			{
				const double Ang = 2 * UE_DOUBLE_PI * k / Sides;
				const FVector Rad = U * FMath::Cos(Ang) + V * FMath::Sin(Ang);
				Ia.Add(Vtx(A + Rad * R, Rad, Col));
				Ib.Add(Vtx(B + Rad * R, Rad, Col));
			}
			for (int32 k = 0; k < Sides; k++)
			{
				const int32 n = (k + 1) % Sides;
				const FVector Out = FVector(N[Ia[k]] + N[Ia[n]]);
				Tri(Ia[k], Ia[n], Ib[n], Out);
				Tri(Ia[k], Ib[n], Ib[k], Out);
			}
		}

		// The mesh as a static mesh drawn with Mat (positions as they are: cm)
		UStaticMesh* Make(UObject* Outer, UMaterialInterface* Mat) const
		{
			FMeshDescription MD;
			FStaticMeshAttributes Attr(MD);
			Attr.Register();
			auto Pos = Attr.GetVertexPositions();
			auto Nrm = Attr.GetVertexInstanceNormals();
			auto Tan = Attr.GetVertexInstanceTangents();
			auto Sign = Attr.GetVertexInstanceBinormalSigns();
			auto UV = Attr.GetVertexInstanceUVs();
			UV.SetNumChannels(2);
			auto Slot = Attr.GetPolygonGroupMaterialSlotNames();
			const FPolygonGroupID Grp = MD.CreatePolygonGroup();
			Slot[Grp] = TEXT("Main");
			TArray<FVertexInstanceID> Inst;
			Inst.SetNum(P.Num());
			for (int32 i = 0; i < P.Num(); i++)
			{
				const FVertexID V = MD.CreateVertex();
				Pos[V] = P[i];
				const FVertexInstanceID VI = MD.CreateVertexInstance(V);
				FVector3f N3 = N[i].IsNearlyZero() ? FVector3f(0, 0, 1) : N[i];
				FVector3f T3 = (FVector3f(1, 0, 0) - N3 * N3.X).GetSafeNormal();
				if (T3.IsNearlyZero()) T3 = (FVector3f(0, 1, 0) - N3 * N3.Y).GetSafeNormal();
				Nrm[VI] = N3;
				Tan[VI] = T3;
				Sign[VI] = 1.f;
				UV.Set(VI, 0, FVector2f(C[i].R * Gain, C[i].G * Gain));
				UV.Set(VI, 1, FVector2f(C[i].B * Gain, 0));
				Inst[i] = VI;
			}
			for (int32 t = 0; t + 2 < I.Num(); t += 3) MD.CreateTriangle(Grp, { Inst[I[t]], Inst[I[t + 1]], Inst[I[t + 2]] });
			UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer);
			Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat, TEXT("Main")));
			UStaticMesh::FBuildMeshDescriptionsParams Params;
			Params.bBuildSimpleCollision = false;
			Params.bFastBuild = true;
			Mesh->BuildFromMeshDescriptions({ &MD }, Params);
			return Mesh;
		}
	};

	// (the prop materials, made by build_course.py: glossy paint, and matt)
	inline UMaterialInterface* Paint() { return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/Runtime/M_Prop_car.M_Prop_car")); }
	inline UMaterialInterface* Matt() { return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/Runtime/M_Prop_building.M_Prop_building")); }

	// (a colour a little lighter or darker, and a touch warmer or cooler, at random)
	inline FLinearColor Vary(FRandomStream& R, const FLinearColor& Col, float By = 0.1f, float Hue = 0.03f)
	{
		const float K = 1.f + R.FRandRange(-By, By), W = R.FRandRange(-Hue, Hue);
		return FLinearColor(FMath::Clamp(Col.R * K * (1 + W), 0.f, 1.f), FMath::Clamp(Col.G * K, 0.f, 1.f), FMath::Clamp(Col.B * K * (1 - W), 0.f, 1.f), 1.f);
	}
}
