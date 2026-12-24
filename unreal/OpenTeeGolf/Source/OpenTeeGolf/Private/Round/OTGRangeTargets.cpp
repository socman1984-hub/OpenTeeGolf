#include "Round/OTGRangeTargets.h"
#include "Round/OTGRange.h"
#include "Course/OTGCourseData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Round/OTGPropMesh.h"
#include "App/OTGPrefs.h"
#include "Engine/World.h"
#include "TidewrightRiver.h"
#include "ProceduralMeshComponent.h"
#include "Components/SplineComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
	constexpr double BallR = 0.25;       // (how near the ball must pass: a ball that clips a balloon or a boat counts)
	constexpr double YdPerM = 1.0936133;
	// (colours: what's wanted on screen, about an eighth of it - the basic material comes out that much brighter in the sun)
	const FLinearColor Palette[] = {
		FLinearColor(0.10f, 0.005f, 0.004f), FLinearColor(0.004f, 0.02f, 0.10f), FLinearColor(0.01f, 0.07f, 0.01f),
		FLinearColor(0.11f, 0.02f, 0.05f), FLinearColor(0.04f, 0.008f, 0.10f), FLinearColor(0.12f, 0.035f, 0.002f) };
	const FLinearColor Gold(0.12f, 0.07f, 0.002f);
	const FLinearColor White(0.09f, 0.09f, 0.085f);

	// (a segment from A to B against a box: Lo to Hi, course metres - where along it, 0..1, it goes in)
	bool SegBox(const FVector& A, const FVector& B, const FVector& Lo, const FVector& Hi, double& T)
	{
		double T0 = 0, T1 = 1;
		for (int32 k = 0; k < 3; k++)
		{
			const double D = B[k] - A[k];
			if (FMath::Abs(D) < 1e-9) { if (A[k] < Lo[k] || A[k] > Hi[k]) return false; continue; }
			double Ta = (Lo[k] - A[k]) / D, Tb = (Hi[k] - A[k]) / D;
			if (Ta > Tb) Swap(Ta, Tb);
			T0 = FMath::Max(T0, Ta); T1 = FMath::Min(T1, Tb);
			if (T0 > T1) return false;
		}
		T = T0;
		return true;
	}

	// ---------------------------------------------------------------- the boats
	// A sailing boat a metre long (scaled to its length), its waterline at 0, bow +X, cm: Size 0 a
	// dinghy (one sail, the mast well forward), 1 a sloop (a jib too), 2 a cruiser (a cabin as well).
	// Into Paint (the hull's outside, the mast, boom and wires) and Matt (deck, cabin, sails).
	struct FBoatLook { FLinearColor Topsides, Bottom, Stripe; };
	const FBoatLook BoatLooks[] = {
		{ FLinearColor(0.80f, 0.80f, 0.77f), FLinearColor(0.22f, 0.035f, 0.03f), FLinearColor(0.03f, 0.06f, 0.16f) },   // white, red bottom, navy stripe
		{ FLinearColor(0.03f, 0.06f, 0.15f), FLinearColor(0.22f, 0.035f, 0.03f), FLinearColor(0.80f, 0.80f, 0.77f) },   // navy
		{ FLinearColor(0.78f, 0.78f, 0.75f), FLinearColor(0.03f, 0.05f, 0.12f), FLinearColor(0.40f, 0.05f, 0.04f) },    // white, blue bottom, red stripe
		{ FLinearColor(0.04f, 0.13f, 0.08f), FLinearColor(0.22f, 0.035f, 0.03f), FLinearColor(0.75f, 0.68f, 0.50f) },   // racing green
		{ FLinearColor(0.42f, 0.05f, 0.04f), FLinearColor(0.05f, 0.05f, 0.06f), FLinearColor(0.80f, 0.80f, 0.77f) },    // red
		{ FLinearColor(0.72f, 0.65f, 0.50f), FLinearColor(0.22f, 0.035f, 0.03f), FLinearColor(0.08f, 0.10f, 0.12f) },   // cream
	};

	void MakeBoat(int32 Size, const FBoatLook& Look, otg::propmesh::FMesh& Paint, otg::propmesh::FMesh& Matt)
	{
		using otg::propmesh::FMesh;
		constexpr double M = 100;   // (a metre of length, cm)
		const double Beam = Size == 0 ? 0.36 : 0.33;
		const double Free = Size == 0 ? 0.07 : 0.085;
		// the hull's lines, stern (s 0) to bow (s 1): half its breadth at the deck, the deck's height, the keel's depth
		auto Hb = [&](double S) { return S >= 1 ? 0.0 : Beam / 2 * FMath::Pow(FMath::Max(0.0, FMath::Sin(UE_DOUBLE_PI * (0.12 + 0.86 * S))), 0.6); };
		auto Ht = [&](double S) { return Free + 0.035 * S * S; };
		auto Dp = [&](double S) { return 0.05 * FMath::Pow(FMath::Max(0.0, FMath::Sin(UE_DOUBLE_PI * (0.04 + 0.9 * S))), 0.7) + 0.004; };
		auto X = [](double S) { return S - 0.5; };
		// (round the hull: a squared-off curve from the keel - th 0 - to the deck's edge - th pi/2)
		auto At = [&](double S, double Th) {
			const double Sn = FMath::Max(0.0, FMath::Sin(Th)), Cs = FMath::Max(0.0, FMath::Cos(Th));
			return FVector(X(S), Hb(S) * FMath::Pow(Sn, 0.667), Ht(S) - (Ht(S) + Dp(S)) * FMath::Pow(Cs, 0.667));
		};
		// (where round it the waterline and the top of the boot stripe are: rows of their own, so the paint's edges are straight)
		auto Solve = [&](double S, double Z) {
			double Lo = 0, Hi = UE_DOUBLE_PI / 2;
			for (int32 k = 0; k < 30; k++) { const double Md = (Lo + Hi) / 2; if (At(S, Md).Z < Z) Lo = Md; else Hi = Md; }
			return (Lo + Hi) / 2;
		};
		constexpr int32 NS = 30, NBot = 6, NTop = 5;
		constexpr int32 NR = NBot + 1 + NTop + 1;   // (rows of points: bottom, the stripe, topsides)
		TArray<FVector> G;   // (starboard: NS+1 stations of NR points, metres)
		G.SetNum((NS + 1) * NR);
		for (int32 k = 0; k <= NS; k++)
		{
			const double S = double(k) / NS;
			const double Tw = Solve(S, 0.0), Tb = Solve(S, 0.014);
			int32 r = 0;
			for (int32 j = 0; j <= NBot; j++) G[k * NR + r++] = At(S, Tw * j / NBot);
			G[k * NR + r++] = At(S, Tb);
			for (int32 j = 1; j <= NTop; j++) G[k * NR + r++] = At(S, Tb + (UE_DOUBLE_PI / 2 - Tb) * j / NTop);
		}
		auto Gp = [&](int32 k, int32 r) { return G[FMath::Clamp(k, 0, NS) * NR + FMath::Clamp(r, 0, NR - 1)]; };
		for (int32 Side = 0; Side < 2; Side++)
		{
			const double Sy = Side ? -1 : 1;
			TArray<int32> Id;
			Id.SetNum(G.Num());
			// (smooth: each point's normal across its neighbours, outwards)
			auto Nrm = [&](int32 k, int32 r) {
				const FVector Ds = Gp(k + 1, r) - Gp(k - 1, r), Dt = Gp(k, r + 1) - Gp(k, r - 1);
				FVector Nm = FVector::CrossProduct(Ds, Dt).GetSafeNormal();
				const FVector Pt = Gp(k, r);
				if (FVector::DotProduct(Nm, FVector(0, Pt.Y, Pt.Z - 0.03)) < 0) Nm = -Nm;
				return Nm;
			};
			// (each band of rows its own points: the paint changes sharply at the waterline and the stripe)
			auto Band = [&](int32 R0, int32 R1, const FLinearColor& Col) {
				TArray<int32> Ix;
				Ix.SetNum((NS + 1) * (R1 - R0 + 1));
				for (int32 k = 0; k <= NS; k++)
					for (int32 r = R0; r <= R1; r++)
					{
						FVector Pt = Gp(k, r), Nm = Nrm(k, r);
						Pt.Y *= Sy; Nm.Y *= Sy;
						Ix[k * (R1 - R0 + 1) + (r - R0)] = Paint.Vtx(Pt * M, Nm, Col);
					}
				for (int32 k = 0; k < NS; k++)
					for (int32 r = 0; r < R1 - R0; r++)
					{
						const int32 W = R1 - R0 + 1;
						const int32 a = Ix[k * W + r], b = Ix[(k + 1) * W + r], c = Ix[(k + 1) * W + r + 1], d = Ix[k * W + r + 1];
						const FVector Out = FVector(Paint.N[a] + Paint.N[b] + Paint.N[c] + Paint.N[d]);
						Paint.Tri(a, b, c, Out);
						Paint.Tri(a, c, d, Out);
					}
			};
			Band(0, NBot, Look.Bottom);
			Band(NBot, NBot + 1, Look.Stripe);
			Band(NBot + 1, NR - 1, Look.Topsides);
		}
		// the transom: the stern's section, closed
		{
			TArray<FVector> Ring;
			for (int32 r = NR - 1; r >= 0; r--) { FVector Pt = Gp(0, r); Pt.Y = -Pt.Y; Ring.Add(Pt); }
			for (int32 r = 1; r < NR; r++) Ring.Add(Gp(0, r));
			const FVector Mid(X(0), 0, (Ht(0) - Dp(0)) / 2);
			const int32 Cm = Paint.Vtx(Mid * M, FVector(-1, 0, 0), Look.Topsides);
			for (int32 i = 0; i + 1 < Ring.Num(); i++)
			{
				const int32 a = Paint.Vtx(Ring[i] * M, FVector(-1, 0, 0), Look.Topsides), b = Paint.Vtx(Ring[i + 1] * M, FVector(-1, 0, 0), Look.Topsides);
				Paint.Tri(Cm, a, b, FVector(-1, 0, 0));
			}
		}
		// the deck: a little crowned, across from rail to rail; a teak cockpit sole aft
		const FLinearColor Deck(0.70f, 0.69f, 0.65f), Teak(0.30f, 0.19f, 0.10f), Cabin(0.76f, 0.75f, 0.71f), Glass(0.025f, 0.03f, 0.04f);
		{
			constexpr int32 NV = 8;
			TArray<int32> Ix;
			for (int32 k = 0; k <= NS; k++)
			{
				const double S = double(k) / NS;
				for (int32 v = 0; v <= NV; v++)
				{
					const double U = -1 + 2.0 * v / NV;
					const FVector Pt(X(S), Hb(S) * U, Ht(S) + 0.006 * (1 - U * U));
					Ix.Add(Matt.Vtx(Pt * M, FVector(0, -U * 0.15, 1), Deck));
				}
			}
			for (int32 k = 0; k < NS; k++)
				for (int32 v = 0; v < NV; v++)
				{
					const int32 a = Ix[k * (NV + 1) + v], b = Ix[(k + 1) * (NV + 1) + v], c = Ix[(k + 1) * (NV + 1) + v + 1], d = Ix[k * (NV + 1) + v + 1];
					Matt.Tri(a, b, c, FVector::UpVector);
					Matt.Tri(a, c, d, FVector::UpVector);
				}
			// (a rail along the deck's edge: a thin strip of teak standing up)
			for (int32 Side = 0; Side < 2; Side++)
				for (int32 k = 0; k < NS; k++)
				{
					const double Sy = Side ? -1 : 1, S0 = double(k) / NS, S1 = double(k + 1) / NS;
					const FVector A(X(S0), Sy * Hb(S0), Ht(S0)), B(X(S1), Sy * Hb(S1), Ht(S1));
					Matt.Quad(A * M, B * M, (B + FVector(0, 0, 0.008)) * M, (A + FVector(0, 0, 0.008)) * M, FVector(0, Sy, 0), Teak);
				}
			const double C0 = Size == 0 ? 0.08 : 0.05, C1 = Size == 0 ? 0.42 : 0.30, Cw = (Size == 0 ? 0.7 : 0.55);
			const double Z0 = Ht(C0) + 0.003, Z1 = Ht(C1) + 0.003;
			Matt.Quad(FVector(X(C0), -Hb(C0) * Cw, Z0) * M, FVector(X(C1), -Hb(C1) * Cw, Z1) * M, FVector(X(C1), Hb(C1) * Cw, Z1) * M, FVector(X(C0), Hb(C0) * Cw, Z0) * M, FVector::UpVector, Teak);
		}
		// the cruiser's cabin: a low house on the deck, its front raked, a row of dark windows down each side
		if (Size == 2)
		{
			const double S0 = 0.36, S1 = 0.64, H = 0.055;
			const double W0 = Hb(S0) * 0.62, W1 = Hb(S1) * 0.55, Zb0 = Ht(S0), Zb1 = Ht(S1);
			const FVector K[8] = {
				FVector(X(S0), -W0, Zb0), FVector(X(S1), -W1, Zb1), FVector(X(S1), W1, Zb1), FVector(X(S0), W0, Zb0),
				FVector(X(S0), -W0 * 0.88, Zb0 + H), FVector(X(S1) - 0.04, -W1 * 0.85, Zb1 + H * 0.85), FVector(X(S1) - 0.04, W1 * 0.85, Zb1 + H * 0.85), FVector(X(S0), W0 * 0.88, Zb0 + H) };
			FVector Kc[8];
			for (int32 k = 0; k < 8; k++) Kc[k] = K[k] * M;
			Matt.Box(Kc, Cabin, false);
			for (int32 Side = 0; Side < 2; Side++)
			{
				// (the side's face, from its bottom edge to its top: the windows a band a third of the way up)
				const int32 B0 = Side ? 0 : 3, B1 = Side ? 1 : 2, T0 = Side ? 4 : 7, T1 = Side ? 5 : 6;
				auto On = [&](double F, double U) { return FMath::Lerp(FMath::Lerp(K[B0], K[B1], F), FMath::Lerp(K[T0], K[T1], F), U) + FVector(0, Side ? -0.0012 : 0.0012, 0); };
				for (int32 w = 0; w < 3; w++)
				{
					const double F0 = 0.12 + w * 0.27, F1 = F0 + 0.2;
					Matt.Quad(On(F0, 0.38) * M, On(F1, 0.38) * M, On(F1, 0.78) * M, On(F0, 0.78) * M, FVector(0, Side ? -1 : 1, 0), Glass);
				}
			}
		}
		// the rig: the mast, the boom swung out a little to starboard, the stays; the sails curved with the wind in them
		const FLinearColor Alloy(0.55f, 0.56f, 0.58f), Wire(0.35f, 0.36f, 0.38f), Sailcloth(0.84f, 0.82f, 0.76f);
		const double Mx = Size == 0 ? 0.20 : 0.06, Top = Size == 0 ? 1.20 : Size == 1 ? 1.25 : 1.15;
		const double Deck0 = Ht(Mx + 0.5), BoomZ = Deck0 + (Size == 0 ? 0.10 : 0.075), BoomLen = Size == 0 ? 0.62 : 0.46;
		const double Swing = FMath::DegreesToRadians(Size == 0 ? 22.0 : 15.0);
		const FVector Foot(Mx, 0, BoomZ), Head(Mx, 0, Top), Clew = Foot + FVector(-FMath::Cos(Swing), FMath::Sin(Swing), 0) * BoomLen;
		Paint.Tube(FVector(Mx, 0, Deck0) * M, Head * M, Size == 0 ? 0.0055 : 0.0065, Alloy);
		Paint.Tube(Foot * M, Clew * M, 0.0045, Alloy);
		const FVector Bow(0.5, 0, Ht(1) + 0.01);
		if (Size > 0)
		{
			Paint.Tube(Bow * M, (Head - FVector(0, 0, 0.12)) * M, 0.0012, Wire, 4);
			for (const double Sy : { -1.0, 1.0 }) Paint.Tube(FVector(Mx - 0.02, Sy * Hb(Mx + 0.48) * 0.95, Ht(Mx + 0.48)) * M, (Head - FVector(0, 0, 0.1)) * M, 0.0009, Wire, 4);
		}
		// (a sail: its luff from Tack up to Hd, its leech from Cl up to Hd, bellied out Belly of its chord towards +Y)
		auto Sail = [&](const FVector& Tack, const FVector& Hd, const FVector& Cl, double Belly) {
			constexpr int32 NU = 8, NH = 10;
			TArray<FVector> Pt;
			for (int32 h = 0; h <= NH; h++)
				for (int32 u = 0; u <= NU; u++)
				{
					const double T = double(h) / NH, C = double(u) / NU;
					const FVector Luff = FMath::Lerp(Tack, Hd, T), Leech = FMath::Lerp(Cl, Hd, T);
					const FVector Ch = Leech - Luff;
					const FVector Side = FVector::CrossProduct(FVector::UpVector, Ch.GetSafeNormal()).GetSafeNormal() * (Ch.Y >= 0 ? 1 : 1);
					// (the belly: deepest a third of the way back, less near the head)
					const double Depth = Belly * Ch.Size() * FMath::Sin(UE_DOUBLE_PI * FMath::Pow(C, 0.8)) * (1 - 0.4 * T);
					Pt.Add(Luff + Ch * C + (Side.Y < 0 ? -Side : Side) * Depth);
				}
			auto Pp = [&](int32 h, int32 u) { return Pt[FMath::Clamp(h, 0, NH) * (NU + 1) + FMath::Clamp(u, 0, NU)]; };
			TArray<int32> Ix;
			for (int32 h = 0; h <= NH; h++)
				for (int32 u = 0; u <= NU; u++)
				{
					FVector Nm = FVector::CrossProduct(Pp(h, u + 1) - Pp(h, u - 1), Pp(h + 1, u) - Pp(h - 1, u)).GetSafeNormal();
					if (Nm.Y < 0) Nm = -Nm;
					if (Nm.IsNearlyZero()) Nm = FVector(0, 1, 0);
					// (the cloth a touch darker towards the foot, and its seams' panels by turns)
					const float K = (h % 2 ? 0.97f : 1.f) * (0.94f + 0.06f * float(h) / NH);
					Ix.Add(Matt.Vtx(Pp(h, u) * M, Nm, Sailcloth * K));
				}
			for (int32 h = 0; h < NH; h++)
				for (int32 u = 0; u < NU; u++)
				{
					const int32 a = Ix[h * (NU + 1) + u], b = Ix[h * (NU + 1) + u + 1], c = Ix[(h + 1) * (NU + 1) + u + 1], d = Ix[(h + 1) * (NU + 1) + u];
					const FVector Out = FVector(Matt.N[a] + Matt.N[c]);
					Matt.Tri(a, b, c, Out);
					Matt.Tri(a, c, d, Out);
				}
		};
		Sail(Foot + FVector(0, 0, 0.004), Head - FVector(0, 0, 0.02), Clew + FVector(0, 0, 0.004), 0.07);
		if (Size > 0)
		{
			const FVector JHead = FMath::Lerp(Bow, Head - FVector(0, 0, 0.12), 0.88);
			const FVector JClew(Mx - 0.04, 0.09, Deck0 + 0.05);
			Sail(Bow + FVector(-0.01, 0, 0.02), JHead, JClew, 0.08);
		}
	}
}

AOTGRangeTargets::AOTGRangeTargets()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	SphereMesh = Sphere.Object;
	CylinderMesh = Cylinder.Object;
	BaseMat = Mat.Object;
	Rng.Initialize(int32(FPlatformTime::Cycles()));
}

FVector AOTGRangeTargets::W(const FVector& C) const { return Data ? Data->CourseToWorld(C) : FVector::ZeroVector; }

bool AOTGRangeTargets::InPond(double X, double Z) const
{
	return PondR.X > 0 && FMath::Square((X - PondC.X) / PondR.X) + FMath::Square((Z - PondC.Y) / PondR.Y) < 1.0;
}

UStaticMeshComponent* AOTGRangeTargets::Part(UStaticMesh* Mesh, const FLinearColor& Colour, TObjectPtr<UMaterialInstanceDynamic>* OutMat)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetVisibleInRayTracing(false);
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(BaseMat, this);
	M->SetVectorParameterValue(TEXT("Color"), Colour);
	C->SetMaterial(0, M);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	Comps.Add(C);
	if (OutMat) *OutMat = M;
	return C;
}

UStaticMeshComponent* AOTGRangeTargets::MeshPart(UStaticMesh* Mesh, UMaterialInterface* Mat)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetVisibleInRayTracing(false);
	C->SetMaterial(0, Mat);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	Comps.Add(C);
	return C;
}

void AOTGRangeTargets::Clear()
{
	for (UActorComponent* C : Comps) if (C) C->DestroyComponent();
	Comps.Reset();
	Items.Reset();
	if (PondWater) { PondWater->Destroy(); PondWater = nullptr; }
	Splash = nullptr;
	PondR = FVector2D::ZeroVector;
	bSplashed = false;
}

void AOTGRangeTargets::Build(const UOTGCourseData* D, const FString& InKind, double InTeeX, double InTeeZ)
{
	Clear();
	Data = D;
	Kind = InKind;
	TeeX = InTeeX; TeeZ = InTeeZ;
	if (!D || !CubeMesh || !SphereMesh || !CylinderMesh || !BaseMat) return;
	if (Kind == TEXT("balloons"))
	{
		for (int32 i = 0; i < 12; i++) { Items.AddDefaulted(); Respawn(i); }
		Items[3].bGold = Items[9].bGold = true;   // (two gold, worth double: they keep their colour when they come back)
		for (int32 i : { 3, 9 }) { Items[i].Points *= 2; Items[i].Colour = Gold; if (Items[i].Mat) Items[i].Mat->SetVectorParameterValue(TEXT("Color"), Gold); }
	}
	else if (Kind == TEXT("hoops"))
	{
		// (8 hoops: small, middling and big by turns, spread down the range)
		for (int32 i = 0; i < 8; i++)
		{
			FItem& H = Items.AddDefaulted_GetRef();
			const double Down = 45 + i * 22 + Rng.FRandRange(-6, 6);
			const double Side = otg::range::HalfWidth(Down) * Rng.FRandRange(0.1, 0.65) * (i % 2 ? 1 : -1);   // (left and right by turns, not in front of each other)
			const int32 Size = i % 3;
			H.R = (Size == 0 ? 1.8 : Size == 1 ? 2.8 : 4.2) * (1 + Down / 250);
			H.Points = (Size == 0 ? 30 : Size == 1 ? 20 : 10) + 5 * FMath::FloorToInt32(Down * YdPerM / 50);
			const double Gx = TeeX + Side, Gz = TeeZ + Down;
			H.Home = FVector(Gx, D->GroundAt(Gx, Gz) + H.R + Rng.FRandRange(1.0, 2.0 + Down / 30), Gz);
			H.Now = H.Home;
			H.Colour = Palette[i % UE_ARRAY_COUNT(Palette)];
			Place(i);
		}
	}
	else if (Kind == TEXT("boats"))
	{
		// the pond: across the range at about 125 m, its water a few cm over the highest ground under it
		// (the pond: nearer the tee than the middle of the range, so more of it shows)
		PondC = FVector2D(TeeX, TeeZ + 100);
		PondR = FVector2D(FMath::Min(55.0, otg::range::HalfWidth(100) * 0.85), 36);
		double Lo = 1e9, Hi = -1e9;
		for (int32 a = -10; a <= 10; a++)
			for (int32 b = -10; b <= 10; b++)
			{
				const double X = PondC.X + PondR.X * a / 10.0, Z = PondC.Y + PondR.Y * b / 10.0;
				if (!InPond(X, Z) && FMath::Abs(a) + FMath::Abs(b) > 0) continue;
				const double G = D->GroundAt(X, Z);
				Lo = FMath::Min(Lo, G); Hi = FMath::Max(Hi, G);
			}
		// (Simple graphics: as before, a flat cartoon pond just over the grass; else a pond as the course's are)
		const bool bToon = otg::prefs::Cartoon() || FParse::Param(FCommandLine::Get(), TEXT("toonrangepond"));
		WaterY = Hi + (bToon ? 0.06 : 0.16);
		UE_LOG(LogTemp, Display, TEXT("Boats: the pond %.0f by %.0f m at %.0f m, its ground %.2f to %.2f m"), PondR.X * 2, PondR.Y * 2, PondC.Y - TeeZ, Lo, Hi);
		if (!bToon) BuildPond(Lo, Hi);
		else
		{
		// (a bank of sand a little wider, then the water: discs, the engine's cylinder pressed flat)
		UStaticMeshComponent* Bank = Part(CylinderMesh, FLinearColor(0.07f, 0.055f, 0.03f));
		Bank->SetWorldTransform(FTransform(FRotator::ZeroRotator, W(FVector(PondC.X, WaterY - 0.03, PondC.Y)), FVector(PondR.X * 2 + 3, PondR.Y * 2 + 3, 0.02)));
		UStaticMeshComponent* Water = Part(CylinderMesh, FLinearColor(0.0015f, 0.0075f, 0.0125f));
		Water->SetWorldTransform(FTransform(FRotator::ZeroRotator, W(FVector(PondC.X, WaterY - 0.01, PondC.Y)), FVector(PondR.X * 2, PondR.Y * 2, 0.02)));
		Water->SetCastShadow(false);
		// (the water the Simple graphics give the course's ponds, a flat clear blue, if it's there)
		if (UMaterialInterface* Toon = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/Runtime/M_Water_Toon.M_Water_Toon"))) Water->SetMaterial(0, Toon);
		Bank->SetCastShadow(false);
		}
		Splash = Part(CylinderMesh, FLinearColor(0.1f, 0.1f, 0.1f));
		Splash->SetVisibility(false);
		Splash->SetCastShadow(false);
		for (int32 i = 0; i < 5; i++) { Items.AddDefaulted(); Respawn(i); }
	}
	UE_LOG(LogTemp, Display, TEXT("Range targets: %d %s"), Items.Num(), *Kind);
}

void AOTGRangeTargets::Destroyed()
{
	if (PondWater) { PondWater->Destroy(); PondWater = nullptr; }
	Super::Destroyed();
}

// The boats' pond as a course's pond looks (OTGWater.cpp BuildStillPond): Tidewright's water, still,
// its own olive-brown, over a dark muddy bed; round it a ring of stone coping its edge stands in
// (the range's ground isn't dug out for it: the water stands a little over the grass, in the stones)
void AOTGRangeTargets::BuildPond(double Lo, double Hi)
{
	using otg::propmesh::FMesh;
	FRandomStream R(int32(PondC.X * 7 + PondC.Y * 13));
	UMaterialInterface* Matt = otg::propmesh::Matt();
	if (!Matt) Matt = BaseMat;
	const FVector Org = W(FVector(PondC.X, Hi, PondC.Y));
	auto At = [&](double X, double Y, double Z) { return W(FVector(X, Y, Z)) - Org; };   // (course metres to the mesh's cm)
	auto Edge = [&](double A, double Grow) { return FVector2D(PondC.X + (PondR.X + Grow) * FMath::Cos(A), PondC.Y + (PondR.Y + Grow) * FMath::Sin(A)); };
	// the bed: a disc of dark mud just over the grass, under the coping all round
	{
		FMesh Bed;
		const FLinearColor Mud(0.16f, 0.14f, 0.09f);
		const int32 Mid = Bed.Vtx(At(PondC.X, Hi + 0.015, PondC.Y), FVector::UpVector, Mud);
		constexpr int32 N = 96;
		TArray<int32> Ring;
		for (int32 k = 0; k < N; k++)
		{
			const FVector2D E = Edge(2 * UE_DOUBLE_PI * k / N, 0.4);
			Ring.Add(Bed.Vtx(At(E.X, Hi + 0.015, E.Y), FVector::UpVector, otg::propmesh::Vary(R, Mud, 0.15f)));
		}
		for (int32 k = 0; k < N; k++) Bed.Tri(Mid, Ring[k], Ring[(k + 1) % N], FVector::UpVector);
		UStaticMeshComponent* C = MeshPart(Bed.Make(this, Matt), Matt);
		C->SetWorldLocation(Org);
		C->SetCastShadow(false);
	}
	// the edge: a low wall of dressed stone round the water (the range slopes, so it stands up to a metre
	// out of the grass on the low side, a few centimetres on the high), its face courses of stones, the
	// joints broken; on top a coping of flat slabs, a little proud of the face and over the water
	{
		FMesh Stone;
		const FLinearColor Face(0.34f, 0.31f, 0.27f), Cope(0.46f, 0.44f, 0.40f), Mortar(0.20f, 0.19f, 0.17f);
		const double Per = UE_DOUBLE_PI * (3 * (PondR.X + PondR.Y) - FMath::Sqrt((3 * PondR.X + PondR.Y) * (PondR.X + 3 * PondR.Y)));
		const int32 N = FMath::Max(48, FMath::RoundToInt32(Per / 0.9));
		const double In = 0.05, Out = 0.45, Top = WaterY + 0.12, Course = 0.24;
		for (int32 k = 0; k < N; k++)
		{
			const double A0 = 2 * UE_DOUBLE_PI * k / N, A1 = 2 * UE_DOUBLE_PI * (k + 1) / N;
			const FVector2D P0 = Edge(A0, Out), P1 = Edge(A1, Out);
			const double G = FMath::Min(Data->GroundAt(P0.X, P0.Y), Data->GroundAt(P1.X, P1.Y)) - 0.06;
			// (the wall's outer face: mortar behind, then its stones course by course down from the coping)
			const FVector B0 = At(P0.X, G, P0.Y), B1 = At(P1.X, G, P1.Y);
			const FVector T0 = At(P0.X, Top, P0.Y), T1 = At(P1.X, Top, P1.Y);
			const FVector2D Mid = (P0 + P1) / 2, Ctr(PondC.X, PondC.Y);
			const FVector Outw = (At(Mid.X + (Mid.X - Ctr.X), Top, Mid.Y + (Mid.Y - Ctr.Y)) - At(Mid.X, Top, Mid.Y)).GetSafeNormal();
			Stone.Quad(B0, B1, T1, T0, Outw, Mortar);
			const FVector U = (T1 - T0), Up = (T0 - B0).GetSafeNormal();
			const double Len = U.Size(), H = (T0 - B0).Size();
			const int32 NC = FMath::CeilToInt32(H / (Course * 100));
			for (int32 c = 0; c < NC; c++)
			{
				const double Z1 = H - c * Course * 100, Z0 = FMath::Max(0.0, Z1 - Course * 100);
				// (two stones a course, the joint moved from course to course)
				const double Split = Len * (0.35 + 0.3 * R.FRand());
				for (int32 h = 0; h < 2; h++)
				{
					const double X0 = h ? Split : 0, X1 = h ? Len : Split;
					const FLinearColor Sc = otg::propmesh::Vary(R, Face, 0.16f, 0.05f);
					Stone.Tile(T0 - Up * Z1 + U.GetSafeNormal() * (X0 + 0.8) + Outw * 0.2, U.GetSafeNormal(), Up, Outw, X1 - X0 - 1.6, Z1 - Z0 - 1.6, 2.5, 1.5, Sc, Sc * 0.85f);
				}
			}
			// (the coping slab: from over the water to just proud of the face)
			const FVector2D Q[4] = { Edge(A0 + 0.002, In), Edge(A1 - 0.002, In), Edge(A1 - 0.002, Out + 0.06), Edge(A0 + 0.002, Out + 0.06) };
			FVector K[8];
			for (int32 c = 0; c < 4; c++)
			{
				K[c] = At(Q[c].X, Top, Q[c].Y);
				K[c + 4] = At(Q[c].X, Top + 0.07, Q[c].Y);
			}
			Stone.Box(K, otg::propmesh::Vary(R, Cope, 0.1f, 0.03f), true);
			// (the wall's inner face, down into the water)
			const FVector2D I0 = Edge(A0, In + 0.02), I1 = Edge(A1, In + 0.02);
			Stone.Quad(At(I0.X, Hi, I0.Y), At(I1.X, Hi, I1.Y), At(I1.X, Top, I1.Y), At(I0.X, Top, I0.Y), -Outw, Face * 0.6f);
		}
		UStaticMeshComponent* C = MeshPart(Stone.Make(this, Matt), Matt);
		C->SetWorldLocation(Org);
	}
	// the water: a still Tidewright river down the pond's long way (across the range), its surface a
	// sheet a metre a square over the whole oval, under the coping
	FActorSpawnParameters SP;
	SP.bDeferConstruction = true;
	const FVector A = W(FVector(PondC.X - PondR.X + 1, WaterY, PondC.Y)), B = W(FVector(PondC.X + PondR.X - 1, WaterY, PondC.Y));
	ATidewrightRiver* Rv = GetWorld()->SpawnActor<ATidewrightRiver>(ATidewrightRiver::StaticClass(), FTransform(A), SP);
	if (!Rv) return;
	Rv->River.Width = 1.0f;
	Rv->River.FlowSpeed = 0.0f;
	Rv->River.BankFoamWidth = 0.0f;
	Rv->River.FoamAmount = 0.0f;
	Rv->River.RippleStrength = 0.6f;
	// (OTGWater.cpp's pond colour: olive-brown, dark within a metre)
	float Bright = 30.f;
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("OTG.Water.Bright"))) Bright = V->GetFloat();
	Rv->River.ScatterColor = FLinearColor(0.0045f * Bright, 0.006f * Bright, 0.003f * Bright, 1.0f);
	Rv->River.Absorption = FLinearColor(1.6f, 1.05f, 2.0f, 1.0f);
	Rv->SegmentLength = 1.0f;
	Rv->FinishSpawning(FTransform(A));
	PondWater = Rv;
	USplineComponent* S = Rv->GetSpline();
	if (!S) return;
	S->ClearSplinePoints(false);
	for (int32 k = 0; k <= 4; k++)
	{
		S->AddSplinePoint(FMath::Lerp(A, B, k / 4.0), ESplineCoordinateSpace::World, false);
		S->SetScaleAtSplinePoint(k, FVector(1, PondR.Y * 2 + 2, 1), false);
	}
	S->UpdateSpline();
	Rv->RebuildRiver();
	if (UProceduralMeshComponent* PM = Rv->FindComponentByClass<UProceduralMeshComponent>())
	{
		const FVector O = PM->GetComponentLocation();
		const double Z = W(FVector(PondC.X, WaterY, PondC.Y)).Z - O.Z;
		const int32 NX = FMath::CeilToInt32(PondR.X * 2 + 2) + 1, NZ = FMath::CeilToInt32(PondR.Y * 2 + 2) + 1;
		const double X0 = PondC.X - PondR.X - 1, Z0 = PondC.Y - PondR.Y - 1;
		TArray<FVector> V, Nm; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tg; TArray<int32> Tri;
		for (int32 j = 0; j < NZ; j++)
			for (int32 i = 0; i < NX; i++)
			{
				const FVector P = W(FVector(X0 + i, WaterY, Z0 + j));
				V.Add(FVector(P.X - O.X, P.Y - O.Y, Z));
				Nm.Add(FVector::UpVector);
				UV.Add(FVector2D(P.X, P.Y) * 0.01);
				Col.Add(FLinearColor(0.5f, 0.f, 0.2f, 1.f));
				Tg.Add(FProcMeshTangent(FVector(1, 0, 0), false));
			}
		for (int32 j = 0; j + 1 < NZ; j++)
			for (int32 i = 0; i + 1 < NX; i++)
			{
				const double Cx = X0 + i + 0.5, Cz = Z0 + j + 0.5;
				if (FMath::Square((Cx - PondC.X) / (PondR.X + 0.45)) + FMath::Square((Cz - PondC.Y) / (PondR.Y + 0.45)) > 1) continue;
				const int32 Ia = j * NX + i, Ib = Ia + 1, Ic = Ia + NX, Id = Ic + 1;
				// (wound to face up: Unreal's front is the side (C-A)x(B-A) points to; course to world may mirror)
				const bool bUp = FVector::CrossProduct(V[Ic] - V[Ia], V[Id] - V[Ia]).Z > 0;
				if (bUp) Tri.Append({ Ia, Id, Ic, Ia, Ib, Id });
				else Tri.Append({ Ia, Ic, Id, Ia, Id, Ib });
			}
		UMaterialInterface* Mat = PM->GetMaterial(0);
		PM->ClearAllMeshSections();
		PM->CreateMeshSection_LinearColor(0, V, Tri, Nm, UV, Col, Tg, false);
		if (Mat) PM->SetMaterial(0, Mat);
		PM->SetVisibleInRayTracing(false);
	}
	UE_LOG(LogTemp, Display, TEXT("Boats: the pond's water Tidewright's, %.2f m over its bed"), WaterY - Hi);
}

// A balloon or boat (back) in its place: a balloon somewhere new, a boat at one end of its line
void AOTGRangeTargets::Respawn(int32 i)
{
	FItem& It = Items[i];
	for (UStaticMeshComponent* P : It.Parts) if (P) P->SetVisibility(true, true);
	It.bGone = It.bHitThisShot = false;
	It.SinkT = -1;
	if (Kind == TEXT("balloons"))
	{
		// (somewhere down the range, not on top of another; higher the further off)
		double Down = 0, Side = 0;
		for (int32 Try = 0; Try < 20; Try++)
		{
			Down = Rng.FRandRange(40, 220);
			Side = otg::range::HalfWidth(Down) * Rng.FRandRange(-0.6, 0.6);
			bool bClear = true;
			for (int32 k = 0; k < Items.Num(); k++)
				if (k != i && !Items[k].bGone && FVector2D::Distance(FVector2D(Items[k].Home.X, Items[k].Home.Z), FVector2D(TeeX + Side, TeeZ + Down)) < 14) bClear = false;
			if (bClear) break;
		}
		const double Gx = TeeX + Side, Gz = TeeZ + Down;
		// (low enough that a club carrying past it goes through: a mid iron is about 25 m up at its top)
		const double H = Rng.FRandRange(3.5, 6.0 + Down / 16);
		It.Home = FVector(Gx, Data->GroundAt(Gx, Gz) + H, Gz);
		It.R = 1.5 * (1 + Down / 120);   // (big: a ball's a few yards either side of where it was aimed, even struck well)
		It.Points = (5 + 5 * FMath::FloorToInt32(Down * YdPerM / 50) + (H > 12 ? 5 : 0)) * (It.bGold ? 2 : 1);
		It.Phase = Rng.FRandRange(0.0, 6.28);
		if (!It.bGold) It.Colour = Palette[Rng.RandRange(0, UE_ARRAY_COUNT(Palette) - 1)];
		if (!It.Parts.Num())
		{
			It.Parts.Add(Part(SphereMesh, It.Colour, &It.Mat));
			It.Parts.Add(Part(CylinderMesh, White));   // (its string)
			It.Parts[1]->SetCastShadow(false);
		}
		else if (It.Mat) It.Mat->SetVectorParameterValue(TEXT("Color"), It.Colour);
	}
	else if (Kind == TEXT("boats"))
	{
		// (each its own line across the pond, 15 m apart down it; small, middling and big by turns)
		const double Dz = (i - 2) * 13.0;
		const int32 Size = i % 3;
		It.R = (Size == 0 ? 4.0 : Size == 1 ? 6.0 : 8.5) * (1 + (PondC.Y - TeeZ + Dz) / 300);
		It.Points = (Size == 0 ? 30 : Size == 1 ? 20 : 10) + 5 * FMath::FloorToInt32((PondC.Y - TeeZ + Dz) * YdPerM / 50);
		It.Home = FVector(PondC.X, WaterY, PondC.Y + Dz);
		It.Speed = Rng.FRandRange(1.2, 3.0);
		const double Half = PondR.X * FMath::Sqrt(FMath::Max(0.1, 1 - FMath::Square(Dz / PondR.Y))) - It.R * 0.7;
		It.Dir = Rng.FRand() < 0.5 ? 1 : -1;
		It.T = Rng.FRandRange(-Half, Half);
		It.Colour = Palette[(i * 2 + 1) % UE_ARRAY_COUNT(Palette)];
		It.Size = Size == 0 ? 0 : Size == 1 ? 1 : 2;
		if (!It.Parts.Num())
		{
			// (a sailing boat made here: its painted hull and rig, then its deck, cabin and sails)
			otg::propmesh::FMesh Hull, Rest;
			MakeBoat(It.Size, BoatLooks[i % UE_ARRAY_COUNT(BoatLooks)], Hull, Rest);
			UMaterialInterface* Paint = otg::propmesh::Paint();
			UMaterialInterface* Matt = otg::propmesh::Matt();
			if (!Paint) Paint = BaseMat;
			if (!Matt) Matt = BaseMat;
			It.Parts.Add(MeshPart(Hull.Make(this, Paint), Paint));
			It.Parts.Add(MeshPart(Rest.Make(this, Matt), Matt));
		}
	}
	Place(i);
}

// Where each part of a target is this frame
void AOTGRangeTargets::Place(int32 i)
{
	FItem& It = Items[i];
	if (Kind == TEXT("balloons"))
	{
		It.Now = It.Home + FVector(FMath::Sin(Clock * 0.5 + It.Phase) * 0.4, FMath::Sin(Clock * 0.9 + It.Phase) * 0.7, 0);
		const FVector C = W(It.Now);
		if (It.Parts.Num() < 2) return;
		It.Parts[0]->SetWorldTransform(FTransform(FRotator::ZeroRotator, C, FVector(It.R * 2, It.R * 2, It.R * 2.3)));
		It.Parts[1]->SetWorldTransform(FTransform(FRotator::ZeroRotator, C - FVector(0, 0, It.R * 115 + 200), FVector(0.03, 0.03, 4.0)));
	}
	else if (Kind == TEXT("hoops"))
	{
		// (a ring of short boxes, facing the tee, on a pole)
		if (!It.Ring)
		{
			It.Ring = NewObject<UInstancedStaticMeshComponent>(this);
			It.Ring->SetStaticMesh(CubeMesh);
			It.Ring->SetMobility(EComponentMobility::Movable);
			It.Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			It.Ring->SetVisibleInRayTracing(false);
			It.Mat = UMaterialInstanceDynamic::Create(BaseMat, this);
			It.Mat->SetVectorParameterValue(TEXT("Color"), It.Colour);
			It.Ring->SetMaterial(0, It.Mat);
			It.Ring->SetupAttachment(RootComponent);
			It.Ring->RegisterComponent();
			Comps.Add(It.Ring);
			const FVector2D N2 = FVector2D(It.Home.X - TeeX, It.Home.Z - TeeZ).GetSafeNormal();
			const FVector U(N2.Y, 0, -N2.X), Up(0, 1, 0);   // (across the hoop, and up: course)
			const FVector C = W(It.Home);
			constexpr int32 Segs = 40;
			const double Tube = 0.18 + It.R * 0.04;
			for (int32 s = 0; s < Segs; s++)
			{
				const double A = 2 * PI * (s + 0.5) / Segs;
				const FVector Rad = U * FMath::Cos(A) + Up * FMath::Sin(A);
				const FVector Tan = -U * FMath::Sin(A) + Up * FMath::Cos(A);
				const FVector P = W(It.Home + Rad * (It.R + Tube / 2));
				const FVector Wt = (W(It.Home + Tan) - C).GetSafeNormal(), Wr = (W(It.Home + Rad) - C).GetSafeNormal();
				const double Len = 2 * PI * (It.R + Tube / 2) / Segs * 1.12;
				It.Ring->AddInstance(FTransform(FRotationMatrix::MakeFromXY(Wt, Wr).Rotator(), P, FVector(Len, Tube, Tube)), true);
			}
			const double G = Data->GroundAt(It.Home.X, It.Home.Z);
			UStaticMeshComponent* Pole = Part(CylinderMesh, White);
			const double PoleH = FMath::Max(0.5, It.Home.Y - It.R - Tube - G);
			Pole->SetWorldTransform(FTransform(FRotator::ZeroRotator, W(FVector(It.Home.X, G + PoleH / 2, It.Home.Z)), FVector(0.15, 0.15, PoleH)));
			It.Parts.Add(Pole);
		}
	}
	else if (Kind == TEXT("boats"))
	{
		It.Now = FVector(It.Home.X + It.T, WaterY, It.Home.Z);
		const double L = It.R;
		double Pitch = 0, Drop = 0;
		if (It.SinkT >= 0) { const double K = FMath::Min(1.0, It.SinkT / 2.5); Pitch = 28 * K; Drop = L * 0.5 * K * K; }
		const FRotator Rot(Pitch, It.Dir > 0 ? 0 : 180, 0);
		const FVector Base = W(It.Now) - FVector(0, 0, Drop * 100);
		// (made a metre long, its waterline at its foot: scaled to its length, a gentle rock on the water)
		const FRotator Rock(Pitch + FMath::Sin(Clock * 0.9 + i) * 1.2, Rot.Yaw, FMath::Sin(Clock * 0.7 + i * 2.1) * 2.0);
		for (UStaticMeshComponent* P : It.Parts) if (P) P->SetWorldTransform(FTransform(Rock, Base, FVector(L)));
	}
}

void AOTGRangeTargets::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	for (int32 i = 0; i < Items.Num(); i++)
	{
		FItem& It = Items[i];
		if (Kind == TEXT("boats"))
		{
			if (It.SinkT >= 0)
			{
				It.SinkT += Dt;
				if (It.SinkT > 2.6 && !It.bGone) { It.bGone = true; for (UStaticMeshComponent* P : It.Parts) if (P) P->SetVisibility(false); }
			}
			else
			{
				// (to and fro along its line, turning at the pond's edge)
				const double Dz = It.Home.Z - PondC.Y;
				const double Half = PondR.X * FMath::Sqrt(FMath::Max(0.1, 1 - FMath::Square(Dz / PondR.Y))) - It.R * 0.7;
				It.T += It.Dir * It.Speed * Dt;
				if (It.T > Half) { It.T = Half; It.Dir = -1; }
				if (It.T < -Half) { It.T = -Half; It.Dir = 1; }
			}
			if (!It.bGone) Place(i);
		}
		else if (Kind == TEXT("balloons") && !It.bGone) Place(i);
	}
	// (the splash: a white ring spreading and a spout falling back)
	if (Splash && SplashT >= 0)
	{
		SplashT += Dt;
		const double K = SplashT / 0.9;
		if (K >= 1) { Splash->SetVisibility(false); SplashT = -1; }
		else Splash->SetWorldScale3D(FVector(0.4 + 3.0 * K, 0.4 + 3.0 * K, FMath::Max(0.02, 1.6 * (1 - K) * (1 - K))));
	}
}

TArray<AOTGRangeTargets::FHit> AOTGRangeTargets::FlyBy(const FVector& A, const FVector& B)
{
	TArray<FHit> Out;
	if (!Data) return Out;
	for (int32 i = 0; i < Items.Num(); i++)
	{
		FItem& It = Items[i];
		if (It.bGone || It.bHitThisShot || It.SinkT >= 0) continue;
		bool bHit = false;
		FVector At = B;
		if (Kind == TEXT("balloons"))
		{
			// (the segment's nearest point to the balloon)
			const FVector D = B - A;
			const double T = D.SizeSquared() > 1e-9 ? FMath::Clamp(FVector::DotProduct(It.Now - A, D) / D.SizeSquared(), 0.0, 1.0) : 0.0;
			At = A + D * T;
			bHit = FVector::Dist(At, It.Now) < It.R + BallR * 2;
			if (!bHit && FVector::Dist(At, It.Now) - It.R < NearestMiss) { NearestMiss = FVector::Dist(At, It.Now) - It.R; NearestOff = At - It.Now; }
		}
		else if (Kind == TEXT("hoops"))
		{
			// (through: the segment crosses the hoop's face inside its ring)
			const FVector N = FVector(It.Home.X - TeeX, 0, It.Home.Z - TeeZ).GetSafeNormal();
			const double Da = FVector::DotProduct(A - It.Home, N), Db = FVector::DotProduct(B - It.Home, N);
			if ((Da < 0) != (Db < 0) && FMath::Abs(Da - Db) > 1e-9)
			{
				At = A + (B - A) * (Da / (Da - Db));
				bHit = FVector::Dist(At, It.Home) < It.R;
			}
		}
		else if (Kind == TEXT("boats"))
		{
			// (its hull and cabin, then its mast and sails: MakeBoat's - the mast forward of the middle, the boom
			// and the mainsail back from it, the way it's sailing)
			const double L = It.R;
			double T = 0;
			const FVector C = It.Now;
			const double Mx = It.Size == 0 ? 0.20 : 0.06, Top = It.Size == 0 ? 1.20 : It.Size == 1 ? 1.25 : 1.15;
			const double Fore = (It.Size == 0 ? Mx : 0.5) * L, Aft = (Mx - (It.Size == 0 ? 0.62 : 0.46)) * L;
			const double Xa = C.X + It.Dir * Aft, Xb = C.X + It.Dir * Fore;
			bHit = SegBox(A, B, C - FVector(L / 2 + BallR, 0.3, L * 0.18 + BallR), C + FVector(L / 2 + BallR, L * 0.22 + BallR, L * 0.18 + BallR), T)
				|| SegBox(A, B, FVector(FMath::Min(Xa, Xb) - BallR, C.Y, C.Z - FMath::Max(0.4, L * 0.1)), FVector(FMath::Max(Xa, Xb) + BallR, C.Y + L * Top, C.Z + FMath::Max(0.4, L * 0.1)), T);
			if (bHit) At = A + (B - A) * T;
		}
		if (!bHit) continue;
		It.bHitThisShot = true;
		FHit H;
		H.Index = i;
		H.Points = It.Points;
		H.At = At;
		if (Kind == TEXT("balloons"))
		{
			It.bGone = true;
			for (UStaticMeshComponent* P : It.Parts) if (P) P->SetVisibility(false);
			H.Say = FString::Printf(TEXT("%s +%d"), It.bGold ? TEXT("Gold balloon!") : TEXT("Pop!"), It.Points);
		}
		else if (Kind == TEXT("hoops"))
		{
			if (It.Mat) It.Mat->SetVectorParameterValue(TEXT("Color"), Gold);
			H.Say = FString::Printf(TEXT("Through the hoop! +%d"), It.Points);
		}
		else
		{
			It.SinkT = 0;
			H.Say = FString::Printf(TEXT("Sunk it! +%d"), It.Points);
		}
		Out.Add(H);
	}
	// (into the pond: the ball's gone, with a splash)
	if (PondR.X > 0 && !bSplashed && B.Y <= WaterY + 0.03 && InPond(B.X, B.Z))
	{
		bSplashed = true;
		if (Splash)
		{
			Splash->SetWorldTransform(FTransform(FRotator::ZeroRotator, W(FVector(B.X, WaterY, B.Z)), FVector(0.4, 0.4, 1.6)));
			Splash->SetVisibility(true);
			SplashT = 0;
		}
	}
	return Out;
}

void AOTGRangeTargets::NewShot()
{
	if (NearestMiss < 1e8) UE_LOG(LogTemp, Display, TEXT("Range targets: the last shot missed a %s by %.1f m (%.1f across, %.1f up, %.1f along)"), *Kind, NearestMiss, NearestOff.X, NearestOff.Y, NearestOff.Z);
	NearestMiss = 1e9;
	bSplashed = false;
	for (int32 i = 0; i < Items.Num(); i++)
	{
		FItem& It = Items[i];
		if (It.bGone || It.SinkT >= 0) Respawn(i);
		It.bHitThisShot = false;
		if (Kind == TEXT("hoops") && It.Mat) It.Mat->SetVectorParameterValue(TEXT("Color"), It.Colour);
	}
}

bool AOTGRangeTargets::PickAim(FVector2D& Out) const
{
	TArray<int32> Open;
	for (int32 i = 0; i < Items.Num(); i++) if (!Items[i].bGone && Items[i].SinkT < 0) Open.Add(i);
	if (!Open.Num()) return false;
	const FItem& It = Items[Open[FMath::RandRange(0, Open.Num() - 1)]];
	Out = FVector2D(It.Now.X, It.Now.Z);
	return true;
}

TArray<AOTGRangeTargets::FSpot> AOTGRangeTargets::Spots() const
{
	TArray<FSpot> Out;
	if (!Data) return Out;
	for (const FItem& It : Items)
	{
		if (It.bGone || It.SinkT >= 0) continue;
		FSpot& S = Out.AddDefaulted_GetRef();
		const bool bBoat = Kind == TEXT("boats");
		S.At = FVector2D(It.Now.X, It.Now.Z);
		// (a boat's masthead - MakeBoat; a balloon or hoop's top)
		S.Top = It.Now + FVector(0, It.R * (bBoat ? 1.25 : 1.2), 0);
		S.UpM = bBoat ? 0 : It.Now.Y - Data->GroundAt(It.Now.X, It.Now.Z);
		S.Points = It.Points;
	}
	return Out;
}
