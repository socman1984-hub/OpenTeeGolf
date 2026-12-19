// The runtime course's water as the course designer's Water tab has it (see OTGRuntimeCourse.h,
// OTGWaterDesign.h, SOTGWaterDesigner.h): the edge's and the pond bottom's look - the ground material's
// parameters - and the plants in and round the water, drawn as instances of a few meshes made here (the
// game has no water plants of its own): clusters of lily pads, some flowering, floating on the water;
// clumps of cattails - long blades and brown seed heads; clumps of reeds - thinner, paler, taller. All in
// the props' material (two-sided, colours per vertex in the UVs, as MeshFromGlb's bColoursInUVs).

#include "World/OTGCourseShared.h"
#include "World/OTGWaterDesign.h"
#include "Physics/OTGBallPhysics.h"
#include "Components/SplineComponent.h"
#include "TidewrightRiver.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGWaterPlants, Log, All);

namespace
{
	// A mesh put together here: points (cm, Z up), their normals and colours (linear), triangles
	struct FBuild
	{
		TArray<FVector3f> P, N;
		TArray<FLinearColor> C;
		TArray<int32> I;
		int32 Add(const FVector3f& At, const FVector3f& Nrm, const FLinearColor& Col) { P.Add(At); N.Add(Nrm.GetSafeNormal()); C.Add(Col); return P.Num() - 1; }
		void Tri(int32 A, int32 B, int32 Cc) { I.Add(A); I.Add(B); I.Add(Cc); }
	};

	UStaticMesh* MakeMesh(UObject* Owner, const FBuild& B, UMaterialInterface* Mat)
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
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Owner);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat, TEXT("Main")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions({ &MD }, Params);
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
	void Blade(FBuild& B, float X, float Y, float Dir, float H, float W, float Lean, const FLinearColor& Foot, const FLinearColor& Tip)
	{
		const FVector3f D(FMath::Cos(Dir), FMath::Sin(Dir), 0), S(-D.Y, D.X, 0);
		constexpr int32 Seg = 4;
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

	// Low, arching sedges with straw mixed through the blades. The darker
	// roots sink into the bank. These are separate from the designer's reeds.
	FBuild Sedge(int32 Variant)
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
				H,Seed.FRandRange(1.1f,2.35f),Seed.FRandRange(.16f,.74f),Root,Tip*Seed.FRandRange(.62f,1.14f));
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

	constexpr int32 Variants = 3;   // (meshes a kind: the instances' parts, kind * Variants + variant)
	int32 VariantOf(const FOTGWaterPlant& P) { return int32(uint32(FMath::FloorToInt32(P.X * 7.3f) * 73856093 ^ FMath::FloorToInt32(P.Z * 7.3f) * 19349663) % Variants); }
}

// Draw the exposed edge of a flowing river. All samples use course-local
// centimetres until instancing. Never edit the lie map or collision heights.
void FOTGCourseWater::BuildRiverbanks(ATidewrightRiver* River, TArray<FRiverRock>& Breakers)
{
	USplineComponent* S=River->GetSpline();
	const double Length=S->GetSplineLength();
	// Tidewright fades out the first and last three metres. Leave both
	// mouths clear even on the short creek running into the pond.
	if (Length<800.) return;
	const bool bShort=Length<7500.;
	const auto& Data=*Course->Data;
	const FVector Origin=Data.LevelOrigin;
	const auto& Ground=Course->Ground;
	const double Land=Course->LandCm;
	const otg::FPicture* Clear[]={
		Course->MaskPixels.Find(TEXT("path")),Course->MaskPixels.Find(TEXT("road")),
		Course->MaskPixels.Find(TEXT("green")),Course->MaskPixels.Find(TEXT("fairway")),
		Course->MaskPixels.Find(TEXT("bunker")),Course->MaskPixels.Find(TEXT("tee"))};
	auto Natural = [&](FVector2D P)
	{
		if (P.X<300 || P.Y<300 || P.X>Land-300 || P.Y>Land-300 || !Ground.GroundDrawnAt(P.X,P.Y)) return false;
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

	TArray<UStaticMesh*> Rocks,Sedges,Reeds;
	for (int32 I=0; I<6; ++I)
		if (auto* Mesh=Find<UStaticMesh>(FString::Printf(TEXT("SM_Boulder_%d"),I))) Rocks.Add(Mesh);
	UStaticMesh* LogMesh=nullptr;
	if (auto* Material=Load<UMaterialInterface>(TEXT("M_Prop_bridge")))
	{
		for (int32 I=0; I<3; ++I)
		{
			Sedges.Add(MakeMesh(Course,Sedge(I),Material));
			FBuild Rush=ReedClump(I);
			for (FLinearColor& C : Rush.C) C*=.46f;
			Reeds.Add(MakeMesh(Course,Rush,Material));
		}
		if (!bShort) LogMesh=MakeMesh(Course,Driftwood(),Material);
	}
	FRandomStream Rand(70519+FMath::RoundToInt(Length));
	FRandomStream Fringe(69861+FMath::RoundToInt(Length));
	auto Pick = [&](const TArray<UStaticMesh*>& Pool) { return Pool[Rand.RandRange(0,Pool.Num()-1)]; };
	TMap<UStaticMesh*,TArray<FTransform>> Groups;
	int32 Stones=0, Plants=0, Logs=0;
	// Walk outward from the channel through the true water level. A bend
	// in the spline can put the nominal edge several metres up the bank.
	const double End=bShort ? 300. : 600.;
	const double Spacing=bShort ? 69. : FMath::Max(130.,Length/2400.);
	for (double D=End; D<Length-End; D+=Spacing*Rand.FRandRange(.52f,1.49f))
	{
		const FVector Centre=S->GetLocationAtDistanceAlongSpline(D,ESplineCoordinateSpace::World)-Origin;
		const FVector2D Along=FVector2D(S->GetDirectionAtDistanceAlongSpline(D,ESplineCoordinateSpace::World)).GetSafeNormal();
		const double Half=50.*River->River.Width*S->GetScaleAtDistanceAlongSpline(D).Y;
		if (Half<95. || Along.IsNearlyZero()) continue;
		// Scale both the reach of each patch and its individual stones.
		// Short runs also need smaller openings to show more than one patch.
		const bool Creek=bShort || Half<430.;
		const double BankScale=Creek ? FMath::Clamp(Half/590.,.4,.76) : 1.;
		const double PlantScale=FMath::Sqrt(BankScale);
		for (double Side : {-1.,1.})
		{
			const FVector2D Out=FVector2D(-Along.Y,Along.X)*Side;
			auto XY = [&](double Radius) { return FVector2D(Centre)+Out*Radius; };
			auto Z = [&](FVector2D P) { return Ground.GroundAt(P.X,P.Y); };
			double Wet=Half*(Creek ? .24 : .48), Dry=Half;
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
			const FVector2D Patch=Creek ? Edge*2.8 : Edge;
			const float Bank=FMath::PerlinNoise2D(Patch/2760.)+.48f*FMath::PerlinNoise2D(Patch/733.);
			const float Growth=FMath::PerlinNoise2D(Patch/1530.+FVector2D(27,11))
				+.52f*FMath::PerlinNoise2D(Patch/452.);
			const float Stone=FMath::SmoothStep(-.04f,.42f,Bank+.23f*float(Grade));
			const float Grass=FMath::SmoothStep(-.13f,.36f,Growth)*(1.f-.76f*Stone);
			const float Steep=FMath::SmoothStep(.31f,.64f,float(Grade));
			DampBank(Edge,Out,Centre.Z,BankScale*(135.+240.*Stone+90.*Grass+135.*Steep));

			// Graded deposits with small, half-buried cobbles around an
			// occasional larger stone. Every rock has its own terrain sample.
			if (Rocks.Num() && Rand.FRand()<.055f+.74f*Stone)
			{
				const bool Shoal=!Creek && Wet>850. && Rand.FRand()<.10f;
				const bool Boulder=Shoal || Rand.FRand()<.38f*Stone;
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
					const double Size=BankScale*(Large ? (Shoal ? Rand.FRandRange(136.f,231.f) : Rand.FRandRange(78.f,166.f)) :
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
						Breakers.Add({D+Y,Side*X,Size*.39});
					++Stones;
				}
			}
			// Tall reeds only in slack shallows. Sedge spreads up the slope,
			// thinning and shortening at the edges of each stand.
			if (Sedges.Num() && Rand.FRand()<Grass*.94f)
			{
				const double CentreOut=Rand.FRandRange(15.f,212.f);
				const int32 Count=Rand.RandRange(7,21);
				for (int32 K=0; K<Count; ++K)
				{
					const double T=FMath::Sqrt(double(K)/Count);
					const FVector2D P=Edge+Out*(CentreOut+T*Rand.FRandRange(-132.f,122.f))*BankScale
						+Along*(T*Rand.FRandRange(-268.f,268.f))*BankScale;
					const double H=Z(P);
					if (H<Centre.Z-17. || H>Centre.Z+198. || !Natural(P)) continue;
					const bool Tall=Grade<.49 && H<Centre.Z+17. && Rand.FRand()<.42f;
					const double Size=(Tall ? Rand.FRandRange(.37f,.65f) : Rand.FRandRange(.77f,1.73f))*(1.-.46*T)*PlantScale;
					const FVector Root=Origin+FVector(P,H-FMath::Max(7.,12.*Size));
					Groups.FindOrAdd(Pick(Tall ? Reeds : Sedges)).Emplace(FRotator(0,Rand.FRand()*360.,0),
						Root,FVector(Size,Size,Size*Rand.FRandRange(.78f,1.13f)));
					++Plants;
				}
			}
			// Short tufts above the wet band interrupt the smooth cut slope.
			// Keep this scatter independent of the channel and its breakers.
			const float Cover=FMath::SmoothStep(-.26f,.35f,FMath::PerlinNoise2D(Patch/630.+FVector2D(7,41))+.12f*Steep);
			if (Sedges.Num() && Fringe.FRand()<(.15f+.65f*Steep)*Cover)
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
			if (Creek || Stone>.75f) continue;
			if (LogMesh && Rand.FRand()<.047f)
			{
				const FVector2D Axis=Along.GetRotated(Rand.FRandRange(-24.f,24.f));
				const FVector2D P=Edge+Out*Rand.FRandRange(-15.f,82.f),A=P-Axis*155.,C=P+Axis*155.;
				const double H=(Z(A)+Z(C))*.5;
				if (!Natural(A) || !Natural(C) || FMath::Abs(Z(P)-H)>13.) continue;
				Groups.FindOrAdd(LogMesh).Emplace(FVector(C-A,Z(C)-Z(A)).Rotation(),Origin+FVector(P,H+4.),FVector(1.));
				++Logs;
			}
		}
	}
	for (auto& Group : Groups)
	{
		const bool Fine=Sedges.Contains(Group.Key) || Reeds.Contains(Group.Key) || Group.Key==LogMesh;
		auto* Component=Course->Instances(Group.Key,Group.Value,Fine ? 14000 : 31000,Fine ? 21000 : 46000);
		Component->SetEvaluateWorldPositionOffset(false);
		if (Fine) Component->SetVisibleInRayTracing(false);
	}
	UE_LOG(LogOTGWaterPlants,Display,TEXT("Riverbank: %d stones, %d grass and reed clumps, %d branches, %d breakers (%.1f m channel)"),
		Stones,Plants,Logs,Breakers.Num(),Length*.01);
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
	FOTGWaterDesign::LookPixel(WaterLook.Edge, WaterLook.Bottom, Px);
	for (int32 i = 0; i < Size * Size; i++) FMemory::Memcpy(&P.Pixels[i * 4], Px, 4);
	const double Cm = LandCm / Size;
	TSet<int32> Done;
	for (const FOTGPondLook& L : WaterLook.Ponds)
	{
		const int32 k = PondAt(L.X, L.Z);
		if (k < 0 || Done.Contains(k)) continue;
		Done.Add(k);
		FOTGWaterDesign::LookPixel(L.Edge, L.Bottom, Px);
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
	const bool bLook = D.Edge != WaterLook.Edge || D.Bottom != WaterLook.Bottom || D.Ponds != WaterLook.Ponds, bPlants = D.Plants != WaterLook.Plants;
	WaterLook = D;
	if (bLook) DrawWaterLook();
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
		for (int32 k = 0; k < int32(EOTGWaterPlant::Count); k++)
			for (int32 v = 0; v < Variants; v++)
			{
				const FBuild B = k == 0 ? LilyCluster(v) : k == 1 ? CattailClump(v) : ReedClump(v);
				UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
				C->SetStaticMesh(MakeMesh(this, B, Mat));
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
