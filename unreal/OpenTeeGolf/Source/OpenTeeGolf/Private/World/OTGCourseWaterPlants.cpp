// The runtime course's water as the course designer's Water tab has it (see OTGRuntimeCourse.h,
// OTGWaterDesign.h, SOTGWaterDesigner.h): the edge's and the pond bottom's look - the ground material's
// parameters - and the plants in and round the water, drawn as instances of a few meshes made here (the
// game has no water plants of its own): clusters of lily pads, some flowering, floating on the water;
// clumps of cattails - long blades and brown seed heads; clumps of reeds - thinner, paler, taller. All in
// the props' material (two-sided, colours per vertex in the UVs, as MeshFromGlb's bColoursInUVs).

#include "World/OTGCourseShared.h"
#include "World/OTGShoreline.h"
#include "World/OTGWaterDesign.h"
#include "Physics/OTGBallPhysics.h"
#include "Components/SplineComponent.h"
#include "Misc/PackageName.h"
#include "TidewrightRiver.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGWaterPlants, Log, All);

namespace
{
	// Older scenery packs have only the static prop material. Keep their
	// plants visible until the new runtime material has been installed.
	UMaterialInterface* MarshMaterial()
	{
		if (otg::prefs::Cartoon() || !FPackageName::DoesPackageExist(TEXT("/Game/OpenTeeGolf/Game/Runtime/M_Prop_marsh")))
			return nullptr;
		return Load<UMaterialInterface>(TEXT("M_Prop_marsh"));
	}

	void SetPlantWind(UHierarchicalInstancedStaticMeshComponent* Part, bool bWind)
	{
		Part->SetEvaluateWorldPositionOffset(bWind);
		if (!bWind) return;
		// The material fades to rest by 34 m and uses the resting mesh for
		// shadows. Keep those pages cached when only the visible tips move.
		Part->SetWorldPositionOffsetDisableDistance(3700);
		Part->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
		if (Part->IsRegistered()) Part->MarkRenderStateDirty();
	}

	// A mesh put together here: points (cm, Z up), their normals and colours (linear), triangles
	struct FBuild
	{
		TArray<FVector3f> P, N;
		TArray<FLinearColor> C;
		TArray<int32> I;
		int32 Add(const FVector3f& At, const FVector3f& Nrm, const FLinearColor& Col) { P.Add(At); N.Add(Nrm.GetSafeNormal()); C.Add(Col); return P.Num() - 1; }
		void Tri(int32 A, int32 B, int32 Cc) { I.Add(A); I.Add(B); I.Add(Cc); }
	};

	void DescribeMesh(const FBuild& B, FMeshDescription& MD)
	{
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
		for (int32 i = 0; i < B.P.Num(); i++)
		{
			const FVertexID V = MD.CreateVertex();
			Pos[V] = B.P[i];
			const FVertexInstanceID VI = MD.CreateVertexInstance(V);
			const FVector3f N3 = B.N[i].IsNearlyZero() ? FVector3f(0, 0, 1) : B.N[i];
			FVector3f T3 = (FVector3f(1, 0, 0) - N3 * N3.X).GetSafeNormal();
			if (T3.IsNearlyZero()) T3 = (FVector3f(0, 1, 0) - N3 * N3.Y).GetSafeNormal();
			Nrm[VI] = N3;
			Tan[VI] = T3;
			Sign[VI] = 1.f;
			// (the props' materials read a vertex's colour from its UVs: red and green, then blue)
			UV.Set(VI, 0, FVector2f(B.C[i].R, B.C[i].G));
			UV.Set(VI, 1, FVector2f(B.C[i].B, 0));
			Inst.Add(VI);
		}
		for (int32 t = 0; t + 2 < B.I.Num(); t += 3) MD.CreateTriangle(Grp, { Inst[B.I[t]], Inst[B.I[t + 1]], Inst[B.I[t + 2]] });
	}

	// Use the same instance transforms at every distance. The renderer picks a
	// simpler mesh once the clump occupies a smaller fraction of the screen.
	struct FPlantLOD { float ScreenSize; FBuild Geometry; };

	UStaticMesh* MakeMesh(UObject* Owner, const FBuild& B, UMaterialInterface* Mat,
		std::initializer_list<FPlantLOD> Lower = {})
	{
		TArray<FMeshDescription> Descs;
		Descs.SetNum(1 + int32(Lower.size()));
		DescribeMesh(B, Descs[0]);
		int32 Index = 1;
		for (const FPlantLOD& L : Lower) DescribeMesh(L.Geometry, Descs[Index++]);
		TArray<const FMeshDescription*> Ptrs;
		for (const FMeshDescription& MD : Descs) Ptrs.Add(&MD);
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Owner);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat, TEXT("Main")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions(Ptrs, Params);
		if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
		{
			Index = 1;
			for (const FPlantLOD& L : Lower) Data->ScreenSize[Index++].Default = L.ScreenSize;
		}
		return Mesh;
	}

	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T) { return A + (B - A) * T; }

	// A lily pad: a disc with its notch, its rim turned up a little, floating at Z
	void Pad(FBuild& B, FRandomStream& R, float X, float Y, float Rad, float Z)
	{
		const float Rot = R.FRandRange(0.f, 2 * PI), Notch = 0.22f;
		const FLinearColor Mid(0.04f, 0.09f, 0.018f), Rim = Mix(FLinearColor(0.03f, 0.068f, 0.014f), FLinearColor(0.07f, 0.06f, 0.02f), R.FRand() * 0.5f);   // (0.11, 0.22, 0.05 read lime in the sun)
		const int32 C = B.Add(FVector3f(X, Y, Z), FVector3f(0, 0, 1), Mid);
		constexpr int32 Seg = 16;
		int32 Prev = -1;
		for (int32 k = 0; k <= Seg; k++)
		{
			const float A = Rot + Notch + (2 * PI - 2 * Notch) * k / Seg;
			const int32 V = B.Add(FVector3f(X + FMath::Cos(A) * Rad, Y + FMath::Sin(A) * Rad, Z + 0.8f), FVector3f(-FMath::Cos(A) * 0.1f, -FMath::Sin(A) * 0.1f, 1), Rim);
			if (Prev >= 0) B.Tri(C, V, Prev);   // (wound to face up: the other way, two-sided shading turned the pads' normals down - black)
			Prev = V;
		}
	}

	// A water lily's flower: two rings of pointed petals, white to pink, a yellow middle
	void Flower(FBuild& B, FRandomStream& R, float X, float Y, float Z)
	{
		const FLinearColor Petal = Mix(FLinearColor(0.85f, 0.82f, 0.78f), FLinearColor(0.8f, 0.42f, 0.55f), R.FRand() < 0.4f ? 0.8f : 0.1f);
		for (int32 Ring = 0; Ring < 2; Ring++)
		{
			const int32 Count = Ring ? 7 : 9;
			const float Len = Ring ? 5.f : 7.f, Rise = Ring ? 6.f : 3.5f, W = Ring ? 1.6f : 2.2f;
			for (int32 k = 0; k < Count; k++)
			{
				const float A = 2 * PI * (k + Ring * 0.5f) / Count;
				const FVector3f D(FMath::Cos(A), FMath::Sin(A), 0), S(-D.Y, D.X, 0);
				const FVector3f Base(X, Y, Z + 1.5f), Tip = Base + D * Len + FVector3f(0, 0, Rise);
				const FVector3f Nrm = FVector3f::CrossProduct(S, Tip - Base).GetSafeNormal();
				const int32 a = B.Add(Base + S * W * 0.3f, Nrm, Petal * 0.85f), b = B.Add(Base - S * W * 0.3f, Nrm, Petal * 0.85f);
				const int32 m1 = B.Add(Base + D * Len * 0.5f + FVector3f(0, 0, Rise * 0.4f) + S * W, Nrm, Petal), m2 = B.Add(Base + D * Len * 0.5f + FVector3f(0, 0, Rise * 0.4f) - S * W, Nrm, Petal);
				const int32 t = B.Add(Tip, Nrm, Petal);
				B.Tri(a, b, m2); B.Tri(a, m2, m1); B.Tri(m1, m2, t);
			}
		}
		const FLinearColor Gold(0.75f, 0.5f, 0.05f);
		const int32 Cc = B.Add(FVector3f(X, Y, Z + 4.f), FVector3f(0, 0, 1), Gold);
		for (int32 k = 0; k < 6; k++)
		{
			const float A0 = 2 * PI * k / 6, A1 = 2 * PI * (k + 1) / 6;
		{
			const int32 P0 = B.Add(FVector3f(X + FMath::Cos(A0) * 1.5f, Y + FMath::Sin(A0) * 1.5f, Z + 2.5f), FVector3f(0, 0, 1), Gold);
			const int32 P1 = B.Add(FVector3f(X + FMath::Cos(A1) * 1.5f, Y + FMath::Sin(A1) * 1.5f, Z + 2.5f), FVector3f(0, 0, 1), Gold);
			B.Tri(Cc, P1, P0);
		}
		}
	}

	// A blade from (X, Y): leaning out along Dir as it rises H cm, W cm wide at its foot to a point,
	// coloured Foot to Tip
	void Blade(FBuild& B, float X, float Y, float Dir, float H, float W, float Lean, const FLinearColor& Foot, const FLinearColor& Tip, int32 Seg = 4)
	{
		const FVector3f D(FMath::Cos(Dir), FMath::Sin(Dir), 0), S(-D.Y, D.X, 0);
		int32 L0 = -1, R0 = -1;
		for (int32 k = 0; k <= Seg; k++)
		{
			const float T = float(k) / Seg;
			const FVector3f C = FVector3f(X, Y, 0) + D * (Lean * H * T * T) + FVector3f(0, 0, H * T * (1 - 0.15f * T * Lean / 0.35f));
			const float Hw = FMath::Max(0.08f, W * 0.5f * (1 - T * 0.92f));
			const FVector3f Up = FVector3f(0, 0, 1) - D * (2 * Lean * T);   // (along the blade)
			// (the normal tipped well up, as foliage's are: across the blade - flat, facing sideways - a clump
			// of upright blades took next to no light from a high sun or the sky, each shaded by the rest, and
			// read near black by the water. 2026-12-12)
			const FVector3f Nrm = (FVector3f::CrossProduct(S, Up).GetSafeNormal() * 0.55f + FVector3f(0, 0, 1)).GetSafeNormal();
			const FLinearColor Col = Mix(Foot, Tip, T);
			const int32 L = B.Add(C - S * Hw, Nrm, Col), Rr = B.Add(C + S * Hw, Nrm, Col);
			if (L0 >= 0) { B.Tri(L0, R0, Rr); B.Tri(L0, Rr, L); }
			L0 = L; R0 = Rr;
		}
	}

	// A cattail's seed head: a brown six-sided spike round (X, Y) from Z0, Len long, and a thin tip over it
	void Head(FBuild& B, float X, float Y, float Z0, float Len, float Rad)
	{
		const FLinearColor Brown(0.17f, 0.085f, 0.03f), Dark(0.11f, 0.055f, 0.02f);
		for (int32 k = 0; k < 6; k++)
		{
			const float A0 = 2 * PI * k / 6, A1 = 2 * PI * (k + 1) / 6, Am = (A0 + A1) / 2;
			const FVector3f N(FMath::Cos(Am), FMath::Sin(Am), 0);
			const FVector3f P0(X + FMath::Cos(A0) * Rad, Y + FMath::Sin(A0) * Rad, Z0), P1(X + FMath::Cos(A1) * Rad, Y + FMath::Sin(A1) * Rad, Z0);
			const FVector3f Up(0, 0, Len);
			const int32 a = B.Add(P0, N, Dark), b = B.Add(P1, N, Dark), c = B.Add(P1 + Up, N, Brown), d = B.Add(P0 + Up, N, Brown);
			B.Tri(a, b, c); B.Tri(a, c, d);
		}
	}

	// The meshes for each kind (a few variants each, so neighbours differ)
	FBuild LilyCluster(int32 Seed)
	{
		FRandomStream R(Seed * 7919 + 13);
		FBuild B;
		const int32 Count = 5 + Seed % 4;
		TArray<FVector3f> Placed;
		for (int32 n = 0, Tries = 0; n < Count && Tries < 80; Tries++)
		{
			const float Rad = R.FRandRange(9.f, 22.f);
			const float A = R.FRandRange(0.f, 2 * PI), D = n ? R.FRandRange(10.f, 65.f) : 0.f;
			const FVector3f C(FMath::Cos(A) * D, FMath::Sin(A) * D, Rad);
			bool bFree = true;
			for (const FVector3f& Q : Placed) bFree &= FVector2f::Distance(FVector2f(C.X, C.Y), FVector2f(Q.X, Q.Y)) > (C.Z + Q.Z) * 0.85f;
			if (!bFree) continue;
			Placed.Add(C);
			Pad(B, R, C.X, C.Y, Rad, 0.3f * n);   // (each a hair over the last: no flicker where they overlap)
			n++;
		}
		if (Seed % 3 == 0 && Placed.Num())   // (a flower on some)
		{
			const FVector3f& Q = Placed[Placed.Num() - 1];
			Flower(B, R, Q.X + Q.Z * 1.1f, Q.Y, 1.f);
		}
		return B;
	}

	FBuild CattailClump(int32 Seed)
	{
		FRandomStream R(Seed * 104729 + 7);
		FBuild B;
		const FLinearColor Foot(0.1f, 0.14f, 0.05f), Tip(0.24f, 0.29f, 0.11f), Dry(0.32f, 0.27f, 0.13f);   // (half this read near black)
		for (int32 k = 0; k < 16; k++)
		{
			const float A = R.FRandRange(0.f, 2 * PI), D = R.FRandRange(0.f, 30.f);
			Blade(B, FMath::Cos(A) * D, FMath::Sin(A) * D, A + R.FRandRange(-0.6f, 0.6f), R.FRandRange(110.f, 185.f), R.FRandRange(2.2f, 3.2f), R.FRandRange(0.08f, 0.35f),
				Foot, R.FRand() < 0.2f ? Dry : Tip);
		}
		const int32 Heads = 3 + Seed % 3;
		for (int32 k = 0; k < Heads; k++)
		{
			const float A = R.FRandRange(0.f, 2 * PI), D = R.FRandRange(0.f, 22.f), H = R.FRandRange(130.f, 175.f);
			const float X = FMath::Cos(A) * D, Y = FMath::Sin(A) * D;
			Blade(B, X, Y, A, H + 16.f, 0.9f, 0.01f, Foot, Tip);   // (the stem, through the head to its thin tip)
			Head(B, X, Y, H - 22.f, 20.f, 1.5f);
		}
		return B;
	}

	FBuild ReedClump(int32 Seed)
	{
		FRandomStream R(Seed * 15485863 + 3);
		FBuild B;
		const FLinearColor Foot(0.12f, 0.15f, 0.06f), Tip(0.3f, 0.31f, 0.14f), Plume(0.26f, 0.2f, 0.12f);   // (the plume a little down: in the sun it read near white)
		for (int32 k = 0; k < 26; k++)
		{
			const float A = R.FRandRange(0.f, 2 * PI), D = R.FRandRange(0.f, 34.f);
			Blade(B, FMath::Cos(A) * D, FMath::Sin(A) * D, A + R.FRandRange(-0.4f, 0.4f), R.FRandRange(100.f, 200.f), R.FRandRange(1.f, 1.6f), R.FRandRange(0.05f, 0.25f), Foot, Tip);
		}
		for (int32 k = 0; k < 5; k++)   // (a few feathery tops: soft brown tufts at the head of a stem)
		{
			const float A = R.FRandRange(0.f, 2 * PI), D = R.FRandRange(0.f, 25.f), H = R.FRandRange(170.f, 215.f);
			const float X = FMath::Cos(A) * D, Y = FMath::Sin(A) * D;
			Blade(B, X, Y, A, H, 0.7f, 0.02f, Foot, Tip);
			for (int32 j = 0; j < 4; j++)
			{
				const float Aj = A + j * PI / 4;
				const FVector3f Dj(FMath::Cos(Aj), FMath::Sin(Aj), 0), Sj(-Dj.Y, Dj.X, 0);
				const FVector3f Base(X, Y, H - 6.f);
				const FVector3f Nrm = FVector3f::CrossProduct(Sj, FVector3f(0, 0, 1));
				const int32 a = B.Add(Base - Sj * 2.f, Nrm, Plume * 0.8f), b = B.Add(Base + Sj * 2.f, Nrm, Plume * 0.8f);
				const int32 c = B.Add(Base + Dj * 9.f + FVector3f(0, 0, -10.f) + Sj * 1.f, Nrm, Plume), d = B.Add(Base + Dj * 9.f + FVector3f(0, 0, -10.f) - Sj * 1.f, Nrm, Plume);
				B.Tri(a, b, c); B.Tri(a, c, d);
			}
		}
		return B;
	}

	// A rolling ribbon. The blade rises out of the sheath, opens along the
	// midrib, then droops under its own weight and curls to one side.
	void MarshLeaf(FBuild& B, const FVector3f& Base, float Angle, float Reach, float Rise,
		float Arch, float Width, const FLinearColor& Root, const FLinearColor& Tip, int32 Steps)
	{
		const FVector3f D(FMath::Cos(Angle), FMath::Sin(Angle), 0), S(-D.Y, D.X, 0), Up(0, 0, 1);
		const float Curl = FMath::Sin(Angle * 3.1f + Reach);
		if (Steps == 1)
		{
			// Subpixel leaves retain the projected area of the curved blade.
			const int32 V = B.Add(Base - S * (.67f * Width), Up - D, Root);
			B.Add(Base + S * (.67f * Width), Up - D, Root);
			B.Add(Base + D * Reach + Up * (Rise + .5f * Arch), Up, Tip);
			B.Tri(V, V+1, V+2);
			return;
		}
		for (int32 K = 0; K <= Steps; ++K)
		{
			const float T = float(K) / Steps;
			const FVector3f P = Base + D * (Reach * T * (.64f + .36f * T))
				+ Up * (Rise * T + 4.f * Arch * T * (1.f - T)) + S * (.22f * Curl * Reach * T * T);
			const FVector3f Tangent = (D * (Reach * (.64f + .72f * T))
				+ Up * (Rise + 4.f * Arch * (1.f - 2.f * T)) + S * (.44f * Curl * Reach * T)).GetSafeNormal();
			// Roll around the blade's own axis so even upright leaves turn
			// towards the light. The arch and the roll vary independently.
			const FVector3f Cross = (Tangent ^ S).GetSafeNormal();
			const float Roll = FMath::Sin(Angle + Width) * (T * 1.25f - .24f);
			const FVector3f Side = (S + Cross * Roll).GetSafeNormal();
			const FVector3f N = ((Tangent ^ Side) + Up * .26f).GetSafeNormal();
			const FLinearColor Col = Mix(Root, Tip, FMath::Sqrt(T));
			if (K == Steps)
			{
				const int32 End = B.Add(P, N, Col * .86f);
				B.Tri(End-2, End-1, End);
				break;
			}
			const float Half = Width * (.23f + .34f * FMath::Sin(PI * FMath::Sqrt(T))) * (1.f - T*T);
			const int32 L = B.Add(P - Side * Half, N - Side * .56f, Col * .75f);
			B.Add(P + Side * Half, N + Side * .56f, Col);
			if (K > 0) { B.Tri(L-2, L-1, L+1); B.Tri(L-2, L+1, L); }
		}
	}

	FBuild MarshReeds(int32 Variant, int32 LOD)
	{
		FBuild B;
		FRandomStream R(46153 + Variant * 173);
		const FVector3f Up(0, 0, 1);
		const FLinearColor Root(.009f,.014f,.004f), Straw(.086f,.065f,.026f);
		for (int32 K = 0; K < 12; ++K)
		{
			const float A = K * 2.4f, Radius = 38.f * FMath::Sqrt(R.FRand());
			const FVector3f D(FMath::Cos(A), FMath::Sin(A), 0), S(-D.Y, D.X, 0);
			const FVector3f Foot = D * Radius;
			const float H = R.FRandRange(146.f, 214.f);
			const FVector3f Stem = Up * H + D * R.FRandRange(3.f, 24.f) + FVector3f(12, 0, 0);
			const FLinearColor Green = Mix(FLinearColor(.028f,.059f,.022f), FLinearColor(.068f,.089f,.027f), R.FRand());
			// A rounded, tapering cane close up. Each ring's normals follow the
			// circumference so the sunlight rolls across the stem.
			if (LOD == 0)
			{
				constexpr int32 Sides = 5;
				const int32 First = B.P.Num();
				for (int32 I = 0; I < Sides; ++I)
				{
					const float Phi = UE_TWO_PI * I / Sides;
					const FVector3f N = D * FMath::Cos(Phi) + S * FMath::Sin(Phi);
					B.Add(Foot + N * .87f, N + Up * .42f, Root);
					B.Add(Foot + Stem + N * .37f, N + Up * .42f, Green);
				}
				for (int32 I = 0; I < Sides; ++I)
				{
					const int32 V = First + 2 * I, Next = First + 2 * ((I+1) % Sides);
					B.Tri(V, V+1, Next); B.Tri(Next, V+1, Next+1);
				}
			}
			else
			{
				for (const FVector3f& Axis : { D, S })
				{
					const FVector3f N = (Up ^ Axis) + Up * .52f;
					const int32 V = B.Add(Foot - Axis, N, Root);
					B.Add(Foot + Axis, N, Root);
					B.Add(Foot + Stem + Axis * .44f, N, Green);
					B.Add(Foot + Stem - Axis * .44f, N, Green);
					B.Tri(V, V+1, V+2); B.Tri(V, V+2, V+3);
				}
			}
			for (int32 J = 0; J < 5; ++J)
			{
				const float T = .22f + .175f * J + R.FRandRange(-.04f, .04f);
				const bool Dry = J == 0 && R.FRand() < .48f;
				const float Angle = A + J * 2.93f + R.FRandRange(-.6f, .6f);
				const float Reach = R.FRandRange(28.f, 54.f) * (1.16f - .59f * T);
				const float Arch = R.FRandRange(6.f, 13.f);
				const float Width = R.FRandRange(1.85f, 3.05f);
				MarshLeaf(B, Foot + Stem * T, Angle, Reach, Dry ? -24.f : T * 41.f - 8.f,
					Arch, Width, Mix(Root, Green, T * .7f), Dry ? Straw : Green * (.6f + .66f * T),
					LOD == 0 ? 6 : LOD == 1 ? 2 : 1);
			}
			// Loose, tapering seed sprays above a few of the tallest stems.
			if (H < 183.f || R.FRand() > .47f) continue;
			const FLinearColor Seed = Mix(Straw, FLinearColor(.13f,.11f,.067f), R.FRand());
			const FVector3f Plume = Up * R.FRandRange(23.f, 34.f) + FVector3f(12, 0, 0);
			const float Spine = LOD == 0 ? .38f : 1.f;
			const int32 Spike = B.Add(Foot + Stem - S * Spine, Up, Straw);
			B.Add(Foot + Stem + S * Spine, Up, Straw);
			B.Add(Foot + Stem + Plume * 1.19f, Up, Seed);
			B.Tri(Spike, Spike+1, Spike+2);
			// Fine, uneven sprays merge into a few wider wisps at a distance.
			const int32 Wisps = LOD == 0 ? 24 : LOD == 1 ? 10 : 4;
			for (int32 J = 0; J < Wisps; ++J)
			{
				const float T = .92f * J / Wisps, Angle = A + J * 2.4f;
				const FVector3f Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0);
				const FVector3f Start = Foot + Stem + Plume * T;
				const FVector3f End = Start + Plume * (.30f + .09f * FMath::Sin(Angle)) + Dir * (7.f - 5.f * T);
				const FVector3f Across = Up ^ Dir;
				const FVector3f N = Dir + Up * .75f;
				if (LOD == 0)
				{
					const FVector3f Mid = (Start + End) * .5f + Up * 1.4f;
					const int32 V = B.Add(Start, N, Straw);
					B.Add(Mid - Across * .46f, N, Seed);
					B.Add(Mid + Across * .46f, N, Seed);
					B.Add(End, N, Seed * 1.18f);
					B.Tri(V, V+2, V+1); B.Tri(V+1, V+2, V+3);
				}
				else
				{
					const int32 V = B.Add(Start - Across * LOD, N, Straw);
					B.Add(Start + Across * LOD, N, Seed);
					B.Add(End, N, Seed);
					B.Tri(V, V+1, V+2);
				}
			}
		}
		return B;
	}

	// Small fans with space between them for the reflected sky. The mesh origin
	// is just under the surface so the tips stay visible as the bed drops away.
	FBuild WaterGrass(int32 Variant, int32 Steps)
	{
		FBuild B;
		FRandomStream R(9181 + Variant * 137);
		for (int32 K = 0; K < 7; ++K)
		{
			const float A = K * 2.4f, D = 15.f * FMath::Sqrt(float(K));
			const FVector3f Base(D * FMath::Cos(A), D * FMath::Sin(A), 0);
			const float H = R.FRandRange(24.f, 52.f);
			const FLinearColor Green = Mix(FLinearColor(.043f,.075f,.012f), FLinearColor(.14f,.16f,.035f), R.FRand());
			for (int32 J = 0; J < 7; ++J)
			{
				const float Spread = R.FRand();
				MarshLeaf(B, Base, A + 2.4f * J, 3.f + 18.f * Spread, H * (1.f - .46f * Spread),
					4.f, R.FRandRange(1.1f, 2.1f), FLinearColor(.012f,.021f,.004f), Green, Steps);
			}
		}
		return B;
	}

	// Low, arching sedges with straw mixed through the blades. The darker
	// roots sink into the bank. These are separate from the designer's reeds.
	FBuild Sedge(int32 Variant, int32 Steps = 4)
	{
		FBuild B;
		FRandomStream Seed(39679+Variant);
		const FLinearColor Root(.013f,.014f,.005f);
		const FLinearColor Tips[]={{.064f,.078f,.029f},{.085f,.080f,.034f},{.049f,.066f,.032f}};
		for (int32 K=0; K<55; ++K)
		{
			const float A=Seed.FRand()*UE_TWO_PI, D=Seed.FRandRange(0.f,23.f);
			const float H=Seed.FRandRange(32.f,81.f)*(1.f-D*.014f);
			const FLinearColor Tip=Seed.FRand()<.14f ? FLinearColor(.102f,.083f,.036f) : Tips[Variant];
			Blade(B,D*FMath::Cos(A),D*FMath::Sin(A),A+Seed.FRandRange(-.96f,.96f),
				H,Seed.FRandRange(1.1f,2.35f),Seed.FRandRange(.16f,.74f),Root,Tip*Seed.FRandRange(.62f,1.14f),Steps);
		}
		return B;
	}
	FBuild Driftwood()
	{
		FBuild B;
		auto Limb = [&](FVector3f A,FVector3f C,float Width,float End)
		{
			const FVector3f Axis=(C-A).GetSafeNormal();
			const FVector3f Y=(FVector3f(0,0,1)^Axis).GetSafeNormal(),Z=Axis^Y;
			const FLinearColor Bark(.102f,.068f,.041f), Heart(.25f,.178f,.096f);
			const int32 Root=B.Add(A,-Axis,Heart), Tip=B.Add(C,Axis,Heart);
			for (int32 I=0; I<7; ++I)
			{
				const float Angle=I*UE_TWO_PI/7;
				const FVector3f N=Y*FMath::Cos(Angle)+Z*FMath::Sin(Angle);
				B.Add(A+N*Width,N,Bark*(I%2 ? 1.26f : .72f));
				B.Add(C+N*End,N,Bark);
			}
			for (int32 I=0; I<7; ++I)
			{
				const int32 L=Tip+1+2*I,M=Tip+1+2*((I+1)%7);
				B.Tri(L,L+1,M); B.Tri(M,L+1,M+1);
				B.Tri(Root,L,M); B.Tri(Tip,M+1,L+1);
			}
		};
		Limb({-167,0,0},{28,0,4},13,9);
		Limb({24,0,4},{179,28,1},9,4);
		Limb({36,3,4},{123,-56,23},6,2);
		Limb({102,14,3},{151,70,16},4,1);
		Limb({-54,0,2},{-12,18,36},5,2);
		return B;
	}

	// Duckweed: a raft of tiny floating leaves, 3 m or so across, ragged - a mottled skin where it's
	// thick, breaking up into flecks at its edge (flat: the water shows between the flecks)
	FBuild Duckweed(int32 Variant, int32 LOD)
	{
		FBuild B;
		FRandomStream R(Variant * 6151 + 29);
		const FLinearColor Leaf[] = { {.016f,.032f,.0050f}, {.021f,.037f,.0058f}, {.011f,.023f,.0040f}, {.028f,.032f,.0070f} };
		const float Turn = R.FRandRange(0.f, 40.f);
		auto Thick = [&](float X, float Y)   // (1 the raft's middle, 0 open water)
		{
			const float D = FMath::Sqrt(X * X * 0.8f + Y * Y * 1.25f) / 165.f;
			return 1.18f - D + 0.55f * FMath::PerlinNoise2D(FVector2D(X / 62.f + Turn, Y / 62.f)) + 0.28f * FMath::PerlinNoise2D(FVector2D(X / 21.f, Y / 21.f + Turn));
		};
		const int32 Samples = LOD == 0 ? 1500 : LOD == 1 ? 750 : 180;
		for (int32 k = 0; k < Samples; k++)
		{
			const float X = R.FRandRange(-190.f, 190.f), Y = R.FRandRange(-160.f, 160.f), T = Thick(X, Y);
			if (T < 0.32f || (T < 0.62f && R.FRand() > (T - 0.32f) * 3.f)) continue;
			// (a patch of leaves together: big in the thick of it, a few leaves at the edge)
			const float Rad = T > 0.62f ? R.FRandRange(3.5f, 8.5f) : R.FRandRange(.9f, 3.1f);
			const FLinearColor C = Leaf[R.RandRange(0, 3)] * R.FRandRange(0.75f, 1.2f);
			const float Z = R.FRandRange(0.f, 0.45f), A0 = R.FRandRange(0.f, 2 * PI);
			// Spend the triangles at the ragged perimeter, with little detached
			// flecks around the central patch. Clockwise when seen from above.
			const FVector3f Up(0,0,1), Centre(X,Y,Z);
			const int32 First = B.P.Num();
			if (LOD > 0)
			{
				// Group neighbouring leaves into progressively larger patches
				// following the same noise field, preserving total cover.
				const FVector3f D(FMath::Cos(A0), FMath::Sin(A0), 0), S = Up ^ D;
				const float Extent = Rad * (LOD == 1 ? 1.72f : 3.5f);
				B.Add(Centre + D * Extent, Up, C);
				B.Add(Centre - S * Extent, Up, C * .8f);
				B.Add(Centre - D * Extent, Up, C * .94f);
				B.Add(Centre + S * Extent, Up, C);
				B.Tri(First, First+1, First+2); B.Tri(First, First+2, First+3);
				continue;
			}
			for (int32 s = 0; s < 5; s++)
			{
				const float A = A0 + 2 * PI * s / 5, Q = Rad * R.FRandRange(.72f, 1.19f);
				const int32 V = B.Add(Centre + FVector3f(FMath::Cos(A), FMath::Sin(A), 0) * Q, Up, C * R.FRandRange(.66f, 1.12f));
				if (s >= 2) B.Tri(First, V, V-1);
			}
			for (int32 s = 0; s < 3; ++s)
			{
				const float A = A0 + s * 2.4f;
				const FVector3f D(FMath::Cos(A), FMath::Sin(A), 0), S(-D.Y,D.X,0);
				const FVector3f P = Centre + D * (Rad * R.FRandRange(1.f, 1.85f));
				const float W = Rad * R.FRandRange(.15f, .46f);
				const int32 V = B.Add(P + S * W, Up, C);
				B.Add(P + D * W, Up, C * 1.25f);
				B.Add(P - (D + S) * W, Up, C * .76f);
				B.Tri(V, V+1, V+2);
			}
		}
		return B;
	}

	// Broken patches of silt and leaf litter. Leave enough mirror between
	// patches to pick up the sky at a low viewing angle.
	FBuild Scum(int32 Variant, int32 PatchScale)
	{
		FBuild B;
		FRandomStream R(Variant * 4409 + 67);
		const FLinearColor Dirt[] = { {.0125f,.0112f,.0042f}, {.0165f,.0135f,.0052f}, {.0095f,.0105f,.0036f} };
		constexpr float Half = 135.f;   // (a little over the cells it's laid in: BuildShorelines)
		// Four times fewer flecks for each doubling in size. The same random
		// sequence keeps the first flecks in place across all three levels.
		for (int32 k = 0; k < 130; k += PatchScale * PatchScale)
		{
			const float X = R.FRandRange(-Half, Half), Y = R.FRandRange(-Half, Half), Z = R.FRandRange(0.f, 0.4f);
			const float A = R.FRandRange(0.f, 2 * PI), L = R.FRandRange(1.5f, 8.f) * PatchScale, W = L * R.FRandRange(.18f, .75f);
			const FVector3f D(FMath::Cos(A), FMath::Sin(A), 0), S(-D.Y, D.X, 0), C(X, Y, Z), Up(0, 0, 1);
			const FLinearColor Col = Dirt[R.RandRange(0, 2)] * R.FRandRange(0.75f, 1.25f);
			const int32 a = B.Add(C + D * L, Up, Col), b = B.Add(C + S * W + D * L * R.FRandRange(-0.4f, 0.4f), Up, Col);
			const int32 c = B.Add(C - D * L * 0.9f, Up, Col), d = B.Add(C - S * W + D * L * R.FRandRange(-0.4f, 0.4f), Up, Col);
			B.Tri(a, c, b); B.Tri(a, d, c);   // (facing up)
		}
		return B;
	}

	// A dead tree standing in the water: a bare grey trunk, flared at its foot, snapped off at the top, a
	// few broken limbs (Variant 2: only a stump)
	FBuild Snag(int32 Variant)
	{
		FBuild B;
		FRandomStream R(Variant * 9973 + 101);
		const FLinearColor Bark(.021f, .017f, .013f), Pale(.047f, .041f, .033f), Wet(.011f, .009f, .006f);
		auto Limb = [&](const FVector3f& From, const FVector3f& To, float R0, float R1, float Bend, bool bFoot)
		{
			const int32 Rings = bFoot ? 16 : 6, Sides = bFoot ? 13 : 6;
			const FVector3f Axis = (To - From).GetSafeNormal();
			const FVector3f U = (FMath::Abs(Axis.Z) > 0.9f ? FVector3f(1, 0, 0) : FVector3f(0, 0, 1)) ^ Axis;
			const FVector3f X = U.GetSafeNormal(), Y = Axis ^ X;
			const int32 Start = B.P.Num();
			TArray<float> Ridge;   // (the bark's furrows, running up it)
			for (int32 s = 0; s < Sides; s++) Ridge.Add(R.FRandRange(-1.f, 1.f));
			for (int32 r = 0; r <= Rings; r++)
			{
				const float T = float(r) / Rings;
				const FVector3f C = From + (To - From) * T + X * (Bend * FMath::Sin(T * PI)) + Y * (Bend * 0.6f * FMath::Sin(T * 2 * PI));
				float Rad = FMath::Lerp(R0, R1, FMath::Pow(T, 0.8f));
				if (bFoot) Rad += R0 * 0.85f * FMath::Square(FMath::Max(0.f, 1.f - T * 3.2f));
				for (int32 s = 0; s < Sides; s++)
				{
					const float A = 2 * PI * s / Sides;
					const FVector3f N = X * FMath::Cos(A) + Y * FMath::Sin(A);
					const float Fold = 1.f + 0.13f * Ridge[s] * (bFoot ? 1.f + 1.6f * FMath::Max(0.f, 1.f - T * 3.f) : 1.f) + R.FRandRange(-0.07f, 0.07f);
					// (the top's rim broken off at different heights)
					const FVector3f Split = r == Rings ? Axis * R.FRandRange(-R1 * 0.7f, R1 * 0.9f) : FVector3f::ZeroVector;
					FLinearColor Col = Mix(Bark, Pale, FMath::Clamp(T * 0.8f + R.FRandRange(-0.25f, 0.3f), 0.f, 1.f)) * (0.85f + 0.42f * Ridge[s]) * R.FRandRange(0.7f, 1.25f);
					// (dark and wet to half a metre over the water)
					if (bFoot) Col = Mix(Wet, Col, FMath::SmoothStep(110.f, 190.f, C.Z));
					B.Add(C + N * Rad * Fold + Split, N, Col);
				}
			}
			for (int32 r = 0; r < Rings; r++)
				for (int32 s = 0; s < Sides; s++)
				{
					const int32 a = Start + r * Sides + s, b = Start + r * Sides + (s + 1) % Sides;
					B.Tri(a, a + Sides, b); B.Tri(b, a + Sides, b + Sides);   // (wound to face out)
				}
			const int32 Top = B.Add(To - Axis * R1 * 0.8f, Axis, Pale * 0.6f);
			for (int32 s = 0; s < Sides; s++) B.Tri(Top, Start + Rings * Sides + (s + 1) % Sides, Start + Rings * Sides + s);
		};
		// (its foot at 0, on the bed; the water up to a metre over it)
		const float H = Variant == 2 ? 215.f : R.FRandRange(400.f, 620.f), Rad = Variant == 2 ? 23.f : R.FRandRange(13.f, 17.f);
		const FVector3f Top(R.FRandRange(-0.09f, 0.09f) * H, R.FRandRange(-0.09f, 0.09f) * H, H);
		Limb(FVector3f(0, 0, 0), Top, Rad, Variant == 2 ? Rad * 0.86f : Rad * 0.36f, Variant == 2 ? 2.f : 17.f, true);
		if (Variant != 2)
			for (int32 k = 0; k < 5 + Variant; k++)
			{
				const float T = 0.42f + 0.5f * (k + R.FRand() * 0.7f) / (5 + Variant), A = k * 2.4f + R.FRandRange(-0.5f, 0.5f), L = R.FRandRange(45.f, 165.f) * (1.15f - T * 0.5f);
				const FVector3f From = Top * T, D(FMath::Cos(A), FMath::Sin(A), R.FRandRange(0.15f, 0.75f));
				Limb(From, From + D * L, Rad * 0.34f, Rad * 0.09f, R.FRandRange(-9.f, 9.f), false);
				if (L > 95.f)
				{
					const FVector3f Fork = From + D * L * 0.6f;
					Limb(Fork, Fork + FVector3f(FMath::Cos(A + 0.9f), FMath::Sin(A + 0.9f), 0.55f) * L * 0.45f, Rad * 0.15f, Rad * 0.05f, 3.f, false);
				}
			}
		return B;
	}

	constexpr int32 Variants = 3;   // (meshes a kind: the instances' parts, kind * Variants + variant)
	int32 VariantOf(const FOTGWaterPlant& P) { return int32(uint32(FMath::FloorToInt32(P.X * 7.3f) * 73856093 ^ FMath::FloorToInt32(P.Z * 7.3f) * 19349663) % Variants); }
}

// Dress the waterline of ponds and rivers. All samples use course-local
// centimetres until instancing. Never edit the lie map or collision heights.
void FOTGCourseWater::BuildShorelines(const TArray<TPair<ATidewrightRiver*, bool>>& Channels, bool bPondsOnly)
{
	const double T0=FPlatformTime::Seconds();
	// (the ponds alone again, a pond's type changed: what was round them gone first)
	for (const auto& Old : PondBanks)
		if (UActorComponent* C=Old.Get()) { Course->Parts.Remove(C); C->DestroyComponent(); }
	PondBanks.Reset();
	if (!bPondsOnly) ShoreChannels=Channels.Num();
	if (!Shore || (Channels.IsEmpty() && PondOutlines.IsEmpty())) return;
	const FOTGShoreline& Regional=*Shore;
	const FOTGShoreline SwampStyle=FOTGShoreline::Swamp();
	// Keep a clear strip around existing retaining walls and hand-placed plants.
	TSet<FIntPoint> Reserved;
	auto GridCell=[](FVector2D P){ return FIntPoint(FMath::FloorToInt(P.X/100.),FMath::FloorToInt(P.Y/100.)); };
	auto Reserve=[&](FVector2D P)
	{
		const FIntPoint At=GridCell(P);
		for (int32 Y=-2; Y<=2; ++Y)
			for (int32 X=-2; X<=2; ++X) Reserved.Add(At+FIntPoint(X,Y));
	};
	for (const auto& Wall : Walls)
		for (const FVector& P : Wall.Pts) Reserve(FVector2D(P));
	for (const auto& Plant : Course->WaterDesign().Plants)
		Reserve(FVector2D(Plant.X-Course->Data->HeightX0,Course->Data->HeightZ1-Plant.Z)*100.);
	const auto& Data=*Course->Data;
	const FVector Origin=Data.LevelOrigin;
	const auto& Ground=Course->Ground;
	const double Land=Course->LandCm;
	const otg::FPicture* Clear[]={
		Course->MaskPixels.Find(TEXT("path")),Course->MaskPixels.Find(TEXT("road")),
		Course->MaskPixels.Find(TEXT("green")),Course->MaskPixels.Find(TEXT("fairway")),
		Course->MaskPixels.Find(TEXT("fringe")),Course->MaskPixels.Find(TEXT("bunker")),Course->MaskPixels.Find(TEXT("tee"))};
	auto Natural = [&](FVector2D P)
	{
		if (Reserved.Contains(GridCell(P)) || P.X<300 || P.Y<300 || P.X>Land-300 || P.Y>Land-300 || !Ground.GroundDrawnAt(P.X,P.Y)) return false;
		const auto Lie=otg::Surface(Data.SurfaceCodeAt(Data.HeightX0+P.X*.01,Data.HeightZ1-P.Y*.01));
		if (Lie!=otg::Surface::Water && Lie!=otg::Surface::None && Lie!=otg::Surface::Oob &&
			Lie!=otg::Surface::Native && Lie!=otg::Surface::DeepRough && Lie!=otg::Surface::Rough) return false;
		for (const auto* Mask : Clear)
		{
			if (!Mask || !Mask->W || !Mask->H) continue;
			const int32 K=int32(P.Y*Mask->H/Land)*Mask->W+int32(P.X*Mask->W/Land);
			if (Mask->Pixels.IsValidIndex(K) && Mask->Pixels[K]>48) return false;
		}
		return true;
	};
	// The ground already blends its mud and turf on the dry side of its
	// water distance field. Widen this falloff on eroded reaches, before
	// RedrawPondMasks uploads it. Stay below the bed transition (0.475)
	// and off the immediate edge so the water outline doesn't shift.
	otg::FPicture* Mask=Course->MaskPixels.Find(TEXT("water"));
	auto DampBank = [&](FVector2D Edge, FVector2D Out, double Level, double Width)
	{
		if (!Mask || !Mask->W || !Mask->H || Course->WaterDesign().Edge!=TEXT("mud")) return;
		const double PixelX=Land/Mask->W, PixelY=Land/Mask->H;
		const int32 X=FMath::FloorToInt(Edge.X/PixelX), Y=FMath::FloorToInt(Edge.Y/PixelY);
		const int32 R=FMath::CeilToInt(Width/FMath::Min(PixelX,PixelY));
		for (int32 J=FMath::Max(Y-R,0); J<=FMath::Min(Y+R,Mask->H-1); ++J)
			for (int32 I=FMath::Max(X-R,0); I<=FMath::Min(X+R,Mask->W-1); ++I)
			{
				uint8& Cell=Mask->Pixels[J*Mask->W+I];
				constexpr uint8 Rim=119; // 0.467, just below the bed
				if (Cell>=Rim) continue;
				const FVector2D P((I+.5)*PixelX,(J+.5)*PixelY);
				const FVector2D Delta=P-Edge;
				const double Across=Delta|Out, Along=Delta^Out;
				const double T=FMath::Sqrt(Across*Across+1.35*Along*Along)/Width;
				if (Across<0. || T>=1. || !Natural(P)) continue;
				const double Rise=Ground.GroundAt(P.X,P.Y)-Level;
				if (Rise<0. || Rise>220.) continue;
				const double Patch=FMath::PerlinNoise2D(P/224.);
				const double Fade=FMath::SmoothStep(.22,1.,T+.21*Patch)+.24*FMath::SmoothStep(85.,200.,Rise);
				Cell=FMath::Max(Cell,uint8(Rim-37.*Fade));
			}
	};

	// The plants in a style's colours: the region's, and a swamp's when the course has one
	UMaterialInterface* WindMat=MarshMaterial();
	struct FPlants { TArray<UStaticMesh*> Sedges,Reeds,Cattails,Pads,Weed,Film,Snags,Grass; UStaticMesh* LogMesh=nullptr; };
	TArray<UStaticMesh*> Rocks;
	for (int32 I=0; I<6; ++I)
		if (auto* Mesh=Find<UStaticMesh>(FString::Printf(TEXT("SM_Boulder_%d"),I))) Rocks.Add(Mesh);
	auto Grow = [&](const FOTGShoreline& Style)
	{
		FPlants Out;
		auto& Sedges=Out.Sedges; auto& Reeds=Out.Reeds; auto& Cattails=Out.Cattails; auto& Pads=Out.Pads;
		auto* Material=Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
		if (!Material) return Out;
		auto* Foliage=WindMat ? WindMat : Material;
		for (int32 I=0; I<3; ++I)
		{
			const FLinearColor Tint=Style.Coastal() ? FLinearColor(.88f,.79f,.57f) :
				Style.Mountain() ? FLinearColor(1.f,1.f,1.f) : FLinearColor(.38f,.56f,.36f);
			auto BankSedge = [&](int32 Steps)
			{
				FBuild Clump=Sedge(I, Steps);
				for (FLinearColor& C : Clump.C) C*=Tint;
				return Clump;
			};
			if (Style.bSwamp)
				Sedges.Add(MakeMesh(Course,BankSedge(4),Foliage,{{.095f,BankSedge(2)}, {.035f,BankSedge(1)}}));
			else
				Sedges.Add(MakeMesh(Course,BankSedge(4),Foliage));
			if (!Style.Coastal() && !Style.Mountain() && !Style.Resort())
			{
				FBuild Cat=CattailClump(I);
				for (FLinearColor& C : Cat.C) C*=FLinearColor(.21f,.29f,.18f);
				Cattails.Add(MakeMesh(Course,Cat,Foliage));
				FBuild Leaves=LilyCluster(I);
				for (FLinearColor& C : Leaves.C)
					if (C.G>C.R) C*=FLinearColor(.115f,.17f,.20f);
				Pads.Add(MakeMesh(Course,Leaves,Material));
			}
			if (Style.bSwamp)
				Reeds.Add(MakeMesh(Course,MarshReeds(I,0),Foliage,{{.36f,MarshReeds(I,1)}, {.095f,MarshReeds(I,2)}}));
			else
			{
				FBuild Rush=ReedClump(I);
				for (FLinearColor& C : Rush.C) C*=Style.Mountain() ? .46f : .19f;
				Reeds.Add(MakeMesh(Course,Rush,Foliage));
			}
		}
		if (Style.Branches>0)
		{
			FBuild Wood=Driftwood();
			for (FLinearColor& C : Wood.C) C*=Style.Coastal() ? .48f : .16f;
			Out.LogMesh=MakeMesh(Course,Wood,Material);
		}
		if (Style.bSwamp)
			for (int32 I=0; I<3; ++I)
			{
				Out.Grass.Add(MakeMesh(Course,WaterGrass(I,4),Foliage,{{.15f,WaterGrass(I,2)}, {.06f,WaterGrass(I,1)}}));
				Out.Weed.Add(MakeMesh(Course,Duckweed(I,0),Material,{{.33f,Duckweed(I,1)}, {.105f,Duckweed(I,2)}}));
				Out.Film.Add(MakeMesh(Course,Scum(I,1),Material,{{.16f,Scum(I,2)}, {.05f,Scum(I,4)}}));
				Out.Snags.Add(MakeMesh(Course,Snag(I),Material));
			}
		return Out;
	};
	const FPlants RegionPlants=Grow(Regional);
	const FPlants SwampPlants=PondKinds.Contains(EPond::Swamp) ? Grow(SwampStyle) : FPlants();
	// One set of meshes and one instance batch per variant for the whole course.
	// (the streams' and the ponds' apart: the ponds' are made again when a pond's type changes)
	TMap<UStaticMesh*,TArray<FTransform>> Grouped[2];
	int32 Stones=0, Plants=0, Logs=0, Lilies=0, RiverSites=0, PondSites=0, Mats=0, DeadTrees=0;
	struct FSection { FVector Centre; FVector2D Along; double Half, D, Side; };
	TArray<FSection> Sections;
	for (int32 Body=bPondsOnly ? ShoreChannels : 0; Body<ShoreChannels+PondOutlines.Num(); ++Body)
	{
		Sections.Reset();
		const int32 Pond=Body-ShoreChannels;
		const bool Lake=Pond>=0;
		const EPond Kind=PondKinds.IsValidIndex(Pond) ? PondKinds[Pond] : EPond::Natural;
		const bool bSwamp=Lake && Kind==EPond::Swamp;
		const FOTGShoreline& Style=bSwamp ? SwampStyle : Regional;
		const FPlants& Set=bSwamp ? SwampPlants : RegionPlants;
		const auto& Sedges=Set.Sedges; const auto& Reeds=Set.Reeds; const auto& Cattails=Set.Cattails; const auto& Pads=Set.Pads;
		UStaticMesh* LogMesh=Set.LogMesh;
		auto& Groups=Grouped[Lake ? 1 : 0];
		bool bShort=false;
		TArray<FRiverRock> Breakers;
		FRandomStream Rand(70519+Body*7919);
		if (Lake)
		{
			const auto& Outline=PondOutlines[Pond];
			if (Outline.Num()<3 || !PondLevels.IsValidIndex(Pond) || Kind==EPond::Bare) continue;
			// Walk the rounded shoreline by arc length. Windings vary across exports.
			double Area=0, Length=0;
			for (int32 I=0; I<Outline.Num(); ++I)
			{
				const auto& B=Outline[(I+1)%Outline.Num()];
				Area+=Outline[I]^B;
				Length+=FVector2D::Distance(Outline[I],B);
			}
			if (Length<1200.) continue;
			// A swamp's open water: duckweed in drifts, thickest in the coves and along the banks, and
			// dead trees and stumps standing in the shallower parts.
			if (bSwamp && !Set.Weed.IsEmpty())
			{
				const FBox2D Box(Outline);
				const double Cell=FMath::Max(235.,FMath::Sqrt(FMath::Abs(Area)*.5/2200.));
				auto ToEdge=[&](FVector2D P, bool& bIn)
				{
					double Best=1e18;
					bIn=false;
					for (int32 I=0,J=Outline.Num()-1; I<Outline.Num(); J=I++)
					{
						const FVector2D A=Outline[I],B=Outline[J],AB=B-A;
						if ((A.Y>P.Y)!=(B.Y>P.Y) && P.X<(B.X-A.X)*(P.Y-A.Y)/(B.Y-A.Y)+A.X) bIn=!bIn;
						const double T=FMath::Clamp(((P-A)|AB)/FMath::Max(AB.SizeSquared(),1e-6),0.,1.);
						Best=FMath::Min(Best,FVector2D::DistSquared(P,A+AB*T));
					}
					return FMath::Sqrt(Best);
				};
				const double Top=PondLevels[Pond]+WaterLiftCm;
				FRandomStream Drift(90173+Pond*3571);
				TArray<FVector2D> Standing;
				const int32 MostSnags=FMath::Clamp(FMath::RoundToInt(FMath::Abs(Area)*.5/1e4/260.),2,16);
				for (double Y=Box.Min.Y; Y<Box.Max.Y; Y+=Cell)
					for (double X=Box.Min.X; X<Box.Max.X; X+=Cell)
					{
						const FVector2D P(X+Drift.FRandRange(.1f,.9f)*Cell,Y+Drift.FRandRange(.1f,.9f)*Cell);
						const float Chance=Drift.FRand(), Turn=Drift.FRand()*360.f, Size=Drift.FRandRange(.75f,1.25f);
						const int32 Which=Drift.RandRange(0,2);
						bool bIn=false;
						const double D=ToEdge(P,bIn);
						if (!bIn || Reserved.Contains(GridCell(P))) continue;
						const double Depth=Top-Ground.GroundAt(P.X,P.Y);
						const float Field=FMath::PerlinNoise2D(P/1650.+FVector2D(3,Pond))+.45f*FMath::PerlinNoise2D(P/510.);
						const float Cover=FMath::SmoothStep(-.09f,.35f,Field+.46f*float(FMath::Exp(-D/440.)));
						// Use the same sheltered patches for both layers, with a much
						// thinner film in open water. Taper each raft near the bank.
						const double Scale=FMath::Min(Cell/235.,D/165.);
						if (Depth>1. && D>35.)
						{
							const double FilmSize=Scale*(.50+.57*Cover);
							Groups.FindOrAdd(Set.Film[Which]).Emplace(FRotator(0,Turn,0),
								Origin+FVector(P,Top+.55),FVector(FilmSize,FilmSize,1.));
						}
						if (D>60. && Depth>4. && Chance<Cover*.81f)
						{
							Groups.FindOrAdd(Set.Weed[Which]).Emplace(FRotator(0,Turn,0),Origin+FVector(P,Top+.95+Drift.FRand()*.4),
								FVector(Size*Scale,Size*Scale,1.));
							++Mats;
						}
						if (Standing.Num()<MostSnags && D>260. && Depth>12. && Depth<150. && Chance>.93f)
						{
							bool bFree=true;
							for (const FVector2D& Q : Standing) bFree&=FVector2D::Distance(P,Q)>550.;
							if (!bFree) continue;
							Standing.Add(P);
							// (its foot a metre under the water, whatever the bed: its wet band at the waterline)
							Groups.FindOrAdd(Set.Snags[Which]).Emplace(FRotator(Drift.FRandRange(-10.f,10.f),Turn,Drift.FRandRange(-10.f,10.f)),
								Origin+FVector(P,Top-100.),FVector(Drift.FRandRange(.8f,1.2f),Drift.FRandRange(.8f,1.2f),1.));
							++DeadTrees;
						}
					}
			}
			const double Side=Area>0 ? -1. : 1.;
			const double Spacing=FMath::Max(135.,Length/1700.);
			double Next=Rand.FRand()*Spacing;
			for (int32 I=0; I<Outline.Num(); ++I)
			{
				const FVector2D A=Outline[I], Delta=Outline[(I+1)%Outline.Num()]-A;
				const double Len=Delta.Size();
				if (Len<.01) continue;
				const FVector2D Along=Delta/Len, Out=FVector2D(-Along.Y,Along.X)*Side;
				for (; Next<Len; Next+=Spacing*Rand.FRandRange(.66f,1.39f))
				{
					const FVector2D Start=A+Along*Next-Out*175.;
					Sections.Add({FVector(Start,PondLevels[Pond]+WaterLiftCm),Along,350.,0.,Side});
				}
				Next-=Len;
			}
		}
		else
		{
			ATidewrightRiver* River=Channels[Body].Key;
			USplineComponent* S=River->GetSpline();
			const double Length=S->GetSplineLength();
			Rand.Initialize(70519+FMath::RoundToInt(Length));
			bShort=Length<7500.;
			// Keep the fading mouths clear. Still ponds have their own outline.
			const double End=bShort ? 300. : 600.;
			const double Spacing=bShort ? 69. : FMath::Max(130.,Length/2400.);
			for (double D=End; D<Length-End; D+=Spacing*Rand.FRandRange(.52f,1.49f))
			{
				const FVector Centre=S->GetLocationAtDistanceAlongSpline(D,ESplineCoordinateSpace::World)-Origin;
				const FVector2D Along=FVector2D(S->GetDirectionAtDistanceAlongSpline(D,ESplineCoordinateSpace::World)).GetSafeNormal();
				const double Half=50.*River->River.Width*S->GetScaleAtDistanceAlongSpline(D).Y;
				if (Half<95. || Along.IsNearlyZero()) continue;
				for (double Side : {-1.,1.}) Sections.Add({Centre,Along,Half,D,Side});
			}
		}
		FRandomStream Fringe(Rand.GetInitialSeed()+1327);
		auto Pick = [&](const TArray<UStaticMesh*>& Pool) { return Pool[Rand.RandRange(0,Pool.Num()-1)]; };
		for (const FSection& Section : Sections)
		{
			const auto& Centre=Section.Centre;
			const auto& Along=Section.Along;
			const double Half=Section.Half, Side=Section.Side;
			const bool Creek=!Lake && (bShort || Half<430.);
			const double BankScale=Lake ? .67 : Creek ? FMath::Clamp(Half/590.,.4,.76) : 1.;
			const double PlantScale=FMath::Sqrt(BankScale);
			const FVector2D Out=FVector2D(-Along.Y,Along.X)*Side;
			auto XY = [&](double Radius) { return FVector2D(Centre)+Out*Radius; };
			auto Z = [&](FVector2D P) { return Ground.GroundAt(P.X,P.Y); };
			double Wet=Lake ? 0. : Half*(Creek ? .24 : .48), Dry=Half;
			if (Z(XY(Wet))>Centre.Z-6. || Z(XY(Dry))<Centre.Z+1.) continue;
			for (int32 I=0; I<9; ++I)
			{
				const double Mid=(Wet+Dry)*.5;
				if (Z(XY(Mid))>Centre.Z) Dry=Mid; else Wet=Mid;
			}
			const FVector2D Edge=XY(Wet);
			if (!Natural(Edge)) continue;
			const double Run=160.*BankScale;
			const double Grade=(Z(Edge+Out*Run)-Centre.Z)/Run;
			if (Grade<-.05 || Grade>1.45) continue;
			// Broad runs of exposed bank, sheltered grass and open water.
			// Use independent fields so an opening need not be filled by rocks.
			if (Lake) ++PondSites; else ++RiverSites;
			const FVector2D Patch=Creek ? Edge*2.8 : Edge;
			const float Bank=FMath::PerlinNoise2D(Patch/2760.)+.48f*FMath::PerlinNoise2D(Patch/733.);
			const float Growth=FMath::PerlinNoise2D(Patch/1530.+FVector2D(27,11))
				+.52f*FMath::PerlinNoise2D(Patch/452.);
			const float Stone=Style.Stone*FMath::SmoothStep(-.04f,.42f,Bank+.23f*float(Grade));
			const float Grass=Style.Growth*FMath::SmoothStep(-.13f,.36f,Growth)*(1.f-.76f*Stone);
			const float Steep=FMath::SmoothStep(.31f,.64f,float(Grade));
			if (!Lake && !Style.bDesigned) DampBank(Edge,Out,Centre.Z,BankScale*Style.BankWidth*(135.+240.*Stone+90.*Grass+135.*Steep));

			// Graded deposits with small, half-buried cobbles around an
			// occasional larger stone. Every rock has its own terrain sample.
			if (Lake && Style.Resort() && Rocks.Num() && Bank>-.08f)
			{
				// Short runs of fitted stone edging, interrupted by stretches of turf.
				for (int32 I=-1; I<=1; ++I)
				{
					const FVector2D P=Edge+Out*8.+Along*(I*42.);
					const double H=Z(P);
					if (FMath::Abs(H-Centre.Z)>28. || !Natural(P)) continue;
					auto* Mesh=Pick(Rocks);
					const FBox Box=Mesh->GetBoundingBox();
					const FVector Size(Rand.FRandRange(41.f,49.f),Rand.FRandRange(31.f,42.f),Rand.FRandRange(24.f,31.f));
					const FVector Scale=Size/Box.GetSize().ComponentMax(FVector(1.));
					const FVector Root=Origin+FVector(P,H-Size.Z*.41-Box.Min.Z*Scale.Z);
					Groups.FindOrAdd(Mesh).Emplace(FVector(Along,0).Rotation(),Root,Scale);
					++Stones;
				}
			}
			else if (Rocks.Num() && Rand.FRand()<.055f+.74f*Stone)
			{
				const bool Shoal=Style.Mountain() && !Lake && !Creek && Wet>850. && Rand.FRand()<.10f;
				const bool Boulder=Shoal || (Style.Mountain() && Rand.FRand()<.38f*Stone);
				const double Radius=Wet-(Shoal ? Rand.FRandRange(195.f,548.f) : BankScale*Rand.FRandRange(-94.f,112.f));
				const int32 Count=Rand.RandRange(4,15);
				const double Spread=BankScale*Rand.FRandRange(69.f,230.f);
				for (int32 K=0; K<Count; ++K)
				{
					const bool Large=Boulder && !K;
					const double T=FMath::Sqrt(double(K)/Count);
					const double Scatter=Shoal ? 0. : T*T*Stone*Steep*125.;
					const double X=Radius+BankScale*T*Rand.FRandRange(-85.f,85.f)+BankScale*Scatter;
					const double Y=T*Spread*Rand.FRandRange(-1.f,1.f);
					if (Creek && X<Wet*.72) continue;
					const FVector2D P=XY(X)+Along*Y;
					if (!Natural(P)) continue;
					const double Height=Z(P), Depth=Centre.Z-Height;
					if (Depth>115. || Depth< -112.) continue;
					const double Size=BankScale*(Style.Mountain() || Style.Coastal() ? 1. : .68)*(Large ? (Shoal ? Rand.FRandRange(136.f,231.f) : Rand.FRandRange(78.f,166.f)) :
						Rand.FRandRange(15.f,79.f)*(1.-.63*T));
					auto* Mesh=Pick(Rocks);
					const FBox Box=Mesh->GetBoundingBox();
					const double Scale=Size/FMath::Max(1.,Box.GetSize().GetMax());
					const FVector Stretch(Scale,Scale*Rand.FRandRange(.55f,.97f),
						Scale*(Shoal ? Rand.FRandRange(.61f,.96f) : Rand.FRandRange(.36f,.74f)));
					const double H=Box.GetSize().Z*Stretch.Z;
					const double Lowest=FMath::Min(Z(P-Out*(Size*.25)),Z(P+Out*(Size*.25)));
					const double Sink=FMath::Max(H*Rand.FRandRange(.31f,.54f),Height-Lowest);
					if (Sink>H*.88) continue;
					const FRotator Rot(Rand.FRandRange(-13.f,13.f),Rand.FRand()*360.,Rand.FRandRange(-10.f,10.f));
					const FVector Root=Origin+FVector(P,Height-Sink-Box.Min.Z*Stretch.Z);
					Groups.FindOrAdd(Mesh).Emplace(Rot,Root,Stretch);
					if (!Creek && Large && Depth>9. && H-Sink>Depth+8. && Size>100. && X<Wet-62.)
						Breakers.Add({Section.D+Y,Side*X,Size*.39});
					++Stones;
				}
			}
			// Tall reeds only in slack shallows. Sedge spreads up the slope,
			// thinning and shortening at the edges of each stand.
			if (Sedges.Num() && Rand.FRand()<Grass*.94f)
			{
				const double CentreOut=Style.Mountain() ? Rand.FRandRange(15.f,212.f) : Rand.FRandRange(-38.f,137.f);
				const int32 Count=Rand.RandRange(7,21);
				for (int32 K=0; K<Count; ++K)
				{
					const double T=FMath::Sqrt(double(K)/Count);
					const FVector2D P=Edge+Out*(CentreOut+T*Rand.FRandRange(-132.f,122.f))*BankScale
						+Along*(T*Rand.FRandRange(-268.f,268.f))*BankScale;
					const double H=Z(P);
					if (H<Centre.Z-17. || H>Centre.Z+198. || !Natural(P)) continue;
					const bool Tall=Grade<.49 && H<Centre.Z+17. && Rand.FRand()<Style.Tall;
					const bool Cat=Tall && !Cattails.IsEmpty() && Rand.FRand()<.38f;
					const double Size=(Style.Resort() ? .48 : 1.)*(Tall ? Rand.FRandRange(.37f,.65f) : Rand.FRandRange(.77f,1.73f))*(1.-.46*T)*PlantScale;
					const FVector Root=Origin+FVector(P,H-FMath::Max(7.,12.*Size));
					Groups.FindOrAdd(Pick(Cat ? Cattails : Tall ? Reeds : Sedges)).Emplace(FRotator(0,Rand.FRand()*360.,0),
						Root,FVector(Size,Size,Size*Rand.FRandRange(.78f,1.13f)));
					++Plants;
				}
			}
			if (bSwamp && !Set.Grass.IsEmpty())
			{
				// Neighbouring sections share a canopy height and width. Leave
				// breaks between stands, with cattails in the lower pockets.
				const float Stand=FMath::SmoothStep(-.26f,.22f,Growth);
				const float Cats=FMath::SmoothStep(.04f,.34f,FMath::PerlinNoise2D(Edge/930.+FVector2D(61,5)));
				const int32 Count=FMath::RoundToInt(Stand*12.f);
				for (int32 K=0; K<Count; ++K)
				{
					const double T=(K+Rand.FRand())/Count;
					const double In=T*(94.+189.*Stand)-37.;
					const FVector2D P=Edge-Out*In+Along*Rand.FRandRange(-101.f,101.f);
					const double H=Z(P);
					const double Depth=Centre.Z-H;
					if (Depth>88. || Depth< -24. || !Natural(P)) continue;
					const bool Cat=Rand.FRand()<.09f+.61f*Cats;
					const double Width=Rand.FRandRange(.84f,1.23f);
					const double Size=(.61+.48*Stand-.31*T*T)*Rand.FRandRange(.80f,1.13f)+.0034*FMath::Max(0.,Depth);
					Groups.FindOrAdd(Pick(Cat ? Cattails : Reeds)).Emplace(FRotator(0,Rand.FRand()*360.,0),
						Origin+FVector(P,H-14.),FVector(Width,Width,Size));
					++Plants;
				}

				// The shorter, lighter fans reach out past the reeds in scallops.
				// Thin them out at the tips and keep the deeper water clear.
				const float Shoots=FMath::SmoothStep(-.34f,.24f,FMath::PerlinNoise2D(Edge/780.+FVector2D(13,29))+.14f*Stand);
				const int32 Fans=FMath::RoundToInt(14.f*Shoots);
				for (int32 K=0; K<Fans; ++K)
				{
					const double T=(K+Rand.FRand())/Fans;
					const double In=36.+Stand*87.+T*(100.+246.*Shoots);
					const FVector2D P=Edge-Out*In+Along*Rand.FRandRange(-122.f,122.f);
					const double Depth=Centre.Z-Z(P);
					if (Depth<6. || Depth>148. || !Natural(P)) continue;
					const double Width=Rand.FRandRange(.68f,1.17f)*(1.-.35*T);
					const double Height=Rand.FRandRange(.76f,1.26f)*(1.-.48*T*T);
					Groups.FindOrAdd(Pick(Set.Grass)).Emplace(FRotator(0,Rand.FRand()*360.,0),
						Origin+FVector(P,Centre.Z-6.),FVector(Width,Width,Height));
					++Plants;
				}
			}
			// Short tufts above the wet band interrupt the smooth cut slope.
			// Keep this scatter independent of the channel and its breakers.
			const float Cover=FMath::SmoothStep(-.26f,.35f,FMath::PerlinNoise2D(Patch/630.+FVector2D(7,41))+.12f*Steep);
			if (Sedges.Num() && Fringe.FRand()<Style.Growth*(.15f+.65f*Steep)*Cover)
			{
				const double CentreOut=Fringe.FRandRange(85.f,260.f);
				const int32 Count=Fringe.RandRange(12,26);
				for (int32 K=0; K<Count; ++K)
				{
					const FVector2D P=Edge+Out*(CentreOut+Fringe.FRandRange(-80.f,85.f))*BankScale
						+Along*Fringe.FRandRange(-215.f,215.f)*BankScale;
					const double H=Z(P);
					if (H<Centre.Z+10. || H>Centre.Z+235. || !Natural(P)) continue;
					const double Size=Fringe.FRandRange(.48f,1.02f)*PlantScale;
					const FVector Root=Origin+FVector(P,H-9.*Size);
					auto* Mesh=Sedges[Fringe.RandRange(0,Sedges.Num()-1)];
					Groups.FindOrAdd(Mesh).Emplace(FRotator(0,Fringe.FRand()*360.,0),
						Root,FVector(Size*1.2,Size,Size*.64));
					++Plants;
				}
			}
			// Pads collect in quiet, shallow coves. Check the full cluster so
			// it cannot straddle a point of land or grow across a channel.
			if (Lake && !Pads.IsEmpty() && Grade<.39 && Growth>.045f && Rand.FRand()<(Style.Wetland() ? .34f : .075f))
			{
				const int32 Count=Rand.RandRange(1,Style.Wetland() ? 5 : 2);
				for (int32 I=0; I<Count; ++I)
				{
					const FVector2D P=Edge-Out*Rand.FRandRange(105.f,330.f)+Along*Rand.FRandRange(-142.f,142.f);
					const double Depth=Centre.Z-Z(P);
					if (Depth<15. || Depth>126. || !Natural(P) || Z(P+Out*70.)>Centre.Z-5. ||
						Z(P+Along*70.)>Centre.Z-5. || Z(P-Along*70.)>Centre.Z-5.) continue;
					Groups.FindOrAdd(Pick(Pads)).Emplace(FRotator(0,Rand.FRand()*360.,0),
						Origin+FVector(P,Centre.Z+2.8),FVector(Rand.FRandRange(.42f,.76f)));
					++Lilies;
				}
			}
			if (LogMesh && Stone<.75f && Rand.FRand()<Style.Branches)
			{
				const double Scale=Lake || Creek ? Rand.FRandRange(.37f,.71f) : Rand.FRandRange(.65f,1.f);
				const FVector2D Axis=Along.GetRotated(Rand.FRandRange(-24.f,24.f));
				const FVector2D P=Edge+Out*Rand.FRandRange(5.f,69.f),A=P-Axis*(155.*Scale),C=P+Axis*(155.*Scale);
				const double H=(Z(A)+Z(C))*.5;
				if (!Natural(P) || !Natural(A) || !Natural(C) || FMath::Abs(Z(P)-H)>9.*Scale || H<Centre.Z-4.) continue;
				Groups.FindOrAdd(LogMesh).Emplace(FVector(C-A,Z(C)-Z(A)).Rotation(),Origin+FVector(P,H+4.*Scale),FVector(Scale));
				++Logs;
			}
		}
		if (!Lake) RiverAroundRocks(Channels[Body].Key,Breakers,Channels[Body].Value);
	}
	const auto Flat=[&](UStaticMesh* M) { return RegionPlants.Pads.Contains(M) || SwampPlants.Pads.Contains(M) || SwampPlants.Weed.Contains(M) || SwampPlants.Film.Contains(M); };
	for (int32 Ponds=0; Ponds<2; ++Ponds)
	for (auto& Group : Grouped[Ponds])
	{
		const bool Fine=!Rocks.Contains(Group.Key) && !SwampPlants.Snags.Contains(Group.Key);
		const bool Skin=SwampPlants.Weed.Contains(Group.Key) || SwampPlants.Film.Contains(Group.Key);
		const bool Shoots=SwampPlants.Grass.Contains(Group.Key);
		auto* Component=Course->Instances(Group.Key,Group.Value,
			// (a swamp's skin seen from as far as the water is: gone at 200 m, it turned to a blue pond)
			Skin ? 45000 : Shoots ? 8000 : Fine ? 14000 : 31000,
			Skin ? 60000 : Shoots ? 12000 : Fine ? 21000 : 46000);
		if (!Component) continue;
		if (Ponds) PondBanks.Add(Component);
		SetPlantWind(Component,WindMat && Group.Key->GetMaterial(0)==WindMat);
		if (Fine) Component->SetVisibleInRayTracing(false);
		// Tall stands cast the bank shadows. Skip the subpixel blades underneath.
		if (Shoots || SwampPlants.Sedges.Contains(Group.Key) || Flat(Group.Key))
		{
			Component->SetCastShadow(false);
			Component->bAffectDistanceFieldLighting=false;
		}
	}
	UE_LOG(LogOTGWaterPlants,Display,TEXT("Shoreline: %d channel and %d pond sites, %d stones, %d clumps, %d branches, %d lily clusters, %d duckweed rafts, %d dead trees (%.2f s)"),
		RiverSites,PondSites,Stones,Plants,Logs,Lilies,Mats,DeadTrees,FPlatformTime::Seconds()-T0);
}

void AOTGRuntimeCourse::ApplyWaterLook(UMaterialInstanceDynamic* M) const
{
	// (none yet - drawn once the ponds are known, DrawWaterLook - the material's own black: the game's look)
	if (M && WaterLookTex) M->SetTextureParameterValue(TEXT("WaterLook"), WaterLookTex);
}

int32 AOTGRuntimeCourse::PondAt(double X, double Z) const
{
	if (!Data) return -1;
	const FVector L = Data->CourseToWorld(FVector(X, 0, Z)) - Data->LevelOrigin;
	const FVector2D Q(L.X, L.Y);
	for (int32 k = 0; k < Water.PondOutlines.Num(); k++)
	{
		const TArray<FVector2D>& R = Water.PondOutlines[k];
		if (R.Num() < 3 || !FBox2D(R).IsInside(Q)) continue;
		bool bIn = false;
		for (int32 a = 0, b = R.Num() - 1; a < R.Num(); b = a++)
			if ((R[a].Y > Q.Y) != (R[b].Y > Q.Y) && Q.X < (R[b].X - R[a].X) * (Q.Y - R[a].Y) / (R[b].Y - R[a].Y) + R[a].X) bIn = !bIn;
		if (bIn) return k;
	}
	return -1;
}

void AOTGRuntimeCourse::DrawWaterLook()
{
	if (!Data || LandCm <= 0) return;
	// (a few metres a pixel: a pond's own look reaches out past its bank, onto the grass, and the
	// blend between two looks falls there, where neither shows)
	constexpr int32 Size = 1024;
	constexpr double ReachCm = 1200;
	otg::FPicture P;
	P.W = P.H = Size; P.Channels = 4;
	P.Pixels.SetNumUninitialized(Size * Size * 4);
	uint8 Px[4];
	// (a swamp's bottom is mud, unless another's been picked)
	auto Bed = [](const FString& Type, const FString& Bottom) { return Type == TEXT("swamp") && Bottom == TEXT("silt") ? FString(TEXT("mud")) : Bottom; };
	if (Water.Shore && !Water.Shore->bDesigned && WaterLook.Edge==TEXT("mud") && WaterLook.Bottom==TEXT("silt") && WaterLook.Type!=TEXT("swamp"))
		FOTGWaterDesign::LookPixel(Water.Shore->Edge, Water.Shore->Bed, Px);
	else
		FOTGWaterDesign::LookPixel(WaterLook.Edge, Bed(WaterLook.Type, WaterLook.Bottom), Px);
	for (int32 i = 0; i < Size * Size; i++) FMemory::Memcpy(&P.Pixels[i * 4], Px, 4);
	const double Cm = LandCm / Size;
	TSet<int32> Done;
	for (const FOTGPondLook& L : WaterLook.Ponds)
	{
		const int32 k = PondAt(L.X, L.Z);
		if (k < 0 || Done.Contains(k)) continue;
		Done.Add(k);
		// (only its type its own, and not a swamp's: the ground the course's other ponds have)
		if (L.Edge == WaterLook.Edge && L.Bottom == WaterLook.Bottom && L.Type != TEXT("swamp") && WaterLook.Type != TEXT("swamp")) continue;
		FOTGWaterDesign::LookPixel(L.Edge, Bed(L.Type, L.Bottom), Px);
		const TArray<FVector2D>& R = Water.PondOutlines[k];
		const FBox2D Box = FBox2D(R).ExpandBy(ReachCm);
		const int32 I0 = FMath::Max(0, FMath::FloorToInt32(Box.Min.X / Cm)), I1 = FMath::Min(Size - 1, FMath::CeilToInt32(Box.Max.X / Cm));
		const int32 J0 = FMath::Max(0, FMath::FloorToInt32(Box.Min.Y / Cm)), J1 = FMath::Min(Size - 1, FMath::CeilToInt32(Box.Max.Y / Cm));
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++)
			{
				const FVector2D Q((i + 0.5) * Cm, (j + 0.5) * Cm);
				bool bIn = false;
				double D2 = TNumericLimits<double>::Max();
				for (int32 a = 0, b = R.Num() - 1; a < R.Num(); b = a++)
				{
					const FVector2D& Pa = R[a]; const FVector2D& Pb = R[b];
					if ((Pa.Y > Q.Y) != (Pb.Y > Q.Y) && Q.X < (Pb.X - Pa.X) * (Q.Y - Pa.Y) / (Pb.Y - Pa.Y) + Pa.X) bIn = !bIn;
					if (bIn) continue;
					const FVector2D AB = Pb - Pa;
					const double T = FMath::Clamp(FVector2D::DotProduct(Q - Pa, AB) / FMath::Max(AB.SizeSquared(), 1e-6), 0.0, 1.0);
					D2 = FMath::Min(D2, FVector2D::DistSquared(Q, Pa + AB * T));
				}
				if (bIn || D2 <= ReachCm * ReachCm) FMemory::Memcpy(&P.Pixels[(j * Size + i) * 4], Px, 4);
			}
	}
	WaterLookTex = otg::MakeTexture(P, otg::ETexKind::Data, this);
	if (GroundMat && WaterLookTex) GroundMat->SetTextureParameterValue(TEXT("WaterLook"), WaterLookTex);
}

void AOTGRuntimeCourse::MarkPonds(const TArray<int32>& Ponds)
{
	if (!Data) return;
	PondMarksAt = FPlatformTime::Seconds();
	if (!PondMarks)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Sphere || !Base) return;
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 0.85f, 1.f));
		PondMarks = NewObject<UInstancedStaticMeshComponent>(this);
		PondMarks->SetStaticMesh(Sphere);
		PondMarks->SetMaterial(0, M);
		PondMarks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PondMarks->SetCastShadow(false);
		PondMarks->SetMobility(EComponentMobility::Movable);
		PondMarks->SetupAttachment(RootComponent);
		PondMarks->RegisterComponent();
	}
	if (Ponds == PondMarksShown) { PondMarks->SetVisibility(Ponds.Num() > 0); return; }
	PondMarksShown = Ponds;
	// beads round each pond's edge, a metre and a half apart, on the bank or the water there
	TArray<FTransform> Xf;
	for (const int32 k : Ponds)
	{
		if (!Water.PondOutlines.IsValidIndex(k)) continue;
		const TArray<FVector2D>& R = Water.PondOutlines[k];
		double Next = 0, Run = 0;   // (cm along the edge: the next bead's, the start of this piece's)
		for (int32 a = 0; a < R.Num(); a++)
		{
			const FVector2D Pa = R[a], Pb = R[(a + 1) % R.Num()];
			const double Len = FVector2D::Distance(Pa, Pb);
			for (; Next <= Run + Len; Next += 150)
			{
				const FVector2D Q = Pa + (Pb - Pa) * ((Next - Run) / FMath::Max(Len, 1e-3));
				const FVector C = Data->WorldToCourse(FVector(Data->LevelOrigin.X + Q.X, Data->LevelOrigin.Y + Q.Y, 0));
				const double G = Data->LevelOrigin.Z + DrawnGroundCmAt(C.X, C.Z);
				const FVector W(Data->LevelOrigin.X + Q.X, Data->LevelOrigin.Y + Q.Y, G);
				Xf.Add(FTransform(FQuat::Identity, FVector(W.X, W.Y, FMath::Max(G, Water.WaterTopAt(W)) + 15), FVector(0.3)));
			}
			Run += Len;
		}
	}
	PondMarks->ClearInstances();
	if (Xf.Num()) PondMarks->AddInstances(Xf, false, true);
	PondMarks->SetVisibility(Xf.Num() > 0);
}

void AOTGRuntimeCourse::SetWaterDesign(const FOTGWaterDesign& D)
{
	const bool bLook = D.Edge != WaterLook.Edge || D.Bottom != WaterLook.Bottom || D.Type != WaterLook.Type || D.Ponds != WaterLook.Ponds, bPlants = D.Plants != WaterLook.Plants;
	WaterLook = D;
	if (bLook) { DrawWaterLook(); Water.ApplyPondTypes(true); }
	if (bPlants) BuildWaterPlants();
}

bool AOTGRuntimeCourse::SaveWaterDesign(FString* Where)
{
	if (!Data) return false;
	if (Where) *Where = FOTGWaterDesign::PathIn(Data->ExportDir);
	if (!WaterLook.Save(Data->ExportDir)) return false;
	WaterLookSaved = WaterLook;
	UE_LOG(LogOTGWaterPlants, Display, TEXT("Water saved: edge %s, bottom %s, %d plants (%s)"), *WaterLook.Edge, *WaterLook.Bottom, WaterLook.Plants.Num(), *FOTGWaterDesign::PathIn(Data->ExportDir));
	return true;
}

bool AOTGRuntimeCourse::CanGrowWaterPlant(EOTGWaterPlant Kind, double X, double Z) const
{
	if (!Data || Data->HeightSamples < 2) return false;
	const otg::Surface S = otg::Surface(Data->SurfaceCodeAt(X, Z));
	if (S == otg::Surface::Green || S == otg::Surface::Fringe || S == otg::Surface::Fairway || S == otg::Surface::Tee || S == otg::Surface::Sand || S == otg::Surface::Path || S == otg::Surface::None) return false;
	const FVector P = Data->CourseToWorld(FVector(X, Data->GroundAt(X, Z), Z));
	const double Top = Water.OpenWaterAt(P);
	const double Floor = Data->LevelOrigin.Z + DrawnGroundCmAt(X, Z);
	if (Kind == EOTGWaterPlant::LilyPads) return Top > -1e9 && Top - Floor >= 30.0;
	// cattails, reeds: in the shallows (under 70 cm), or on the bank within 3 m of the water
	if (Top > -1e9) return Top - Floor < 70.0;
	for (int32 k = 0; k < 12; k++)
		for (const double R : { 1.5, 3.0 })
		{
			const double A = 2 * PI * k / 12, Qx = X + FMath::Cos(A) * R, Qz = Z + FMath::Sin(A) * R;
			if (Data->SurfaceCodeAt(Qx, Qz) == uint8(otg::Surface::Water)) return true;
			if (Water.OpenWaterAt(Data->CourseToWorld(FVector(Qx, Data->GroundAt(Qx, Qz), Qz))) > -1e9) return true;
		}
	return false;
}

void AOTGRuntimeCourse::BuildWaterPlants()
{
	if (!Data) return;
	const double T0 = FPlatformTime::Seconds();
	// the meshes, made once (a part each, its instances set again on every change)
	if (WaterPlantParts.Num() != int32(EOTGWaterPlant::Count) * Variants)
	{
		if (!WaterLook.Plants.Num()) return;   // (none yet: nothing made until there are)
		UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
		if (!Mat) Mat = Load<UMaterialInterface>(TEXT("M_Prop_building"));
		if (!Mat) { UE_LOG(LogOTGWaterPlants, Warning, TEXT("Water plants: no props' material in the game")); return; }
		UMaterialInterface* WindMat = MarshMaterial();
		for (int32 k = 0; k < int32(EOTGWaterPlant::Count); k++)
			for (int32 v = 0; v < Variants; v++)
			{
				const FBuild B = k == 0 ? LilyCluster(v) : k == 1 ? CattailClump(v) : ReedClump(v);
				UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
				const bool bWind = k != 0 && WindMat;
				C->SetStaticMesh(MakeMesh(this, B, bWind ? WindMat : Mat));
				SetPlantWind(C, bWind);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetMobility(EComponentMobility::Movable);
				C->InstanceStartCullDistance = k == 0 ? 15000 : 30000;
				C->InstanceEndCullDistance = k == 0 ? 20000 : 40000;
				C->SetCastShadow(k != 0);
				// (the pads: not in the ray-traced or distance-field scene - their reflection in the water
				// under them read as a dark rim that flickered from frame to frame)
				if (k == 0) { C->bVisibleInRayTracing = false; C->bAffectDistanceFieldLighting = false; }
				C->SetupAttachment(RootComponent);
				C->RegisterComponent();
				WaterPlantParts.Add(C);
			}
	}
	TArray<TArray<FTransform>> Xf;
	Xf.SetNum(WaterPlantParts.Num());
	int32 Skipped = 0;
	for (const FOTGWaterPlant& P : WaterLook.Plants)
	{
		const FVector At = Data->CourseToWorld(FVector(P.X, Data->GroundAt(P.X, P.Z), P.Z));
		double Zc;
		if (P.Kind == EOTGWaterPlant::LilyPads)
		{
			const double Top = Water.OpenWaterAt(At);
			if (Top < -1e9) { Skipped++; continue; }   // (the water's not there now: a course exported again)
			Zc = Top + 4.0;   // (clear of the water's ripples: at 2 cm their edges dipped in and out - a dark rim that blinked)
		}
		else Zc = Data->LevelOrigin.Z + DrawnGroundCmAt(P.X, P.Z) - 5.0;   // (stood in the ground, under the water too)
		Xf[int32(P.Kind) * Variants + VariantOf(P)].Add(FTransform(FRotator(0, P.Yaw, 0), FVector(At.X, At.Y, Zc), FVector(P.Scale)));
	}
	for (int32 i = 0; i < WaterPlantParts.Num(); i++)
		if (UHierarchicalInstancedStaticMeshComponent* C = WaterPlantParts[i])
		{
			C->ClearInstances();
			if (Xf[i].Num()) C->AddInstances(Xf[i], false, true);
		}
	UE_LOG(LogOTGWaterPlants, Display, TEXT("Water plants: %d drawn%s (%.3f s)"), WaterLook.Plants.Num() - Skipped,
		Skipped ? *FString::Printf(TEXT(", %d lily pads with no water under them left out"), Skipped) : TEXT(""), FPlatformTime::Seconds() - T0);
}
