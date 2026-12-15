#include "Round/OTGKnockdown.h"
#include "Course/OTGCourseData.h"
#include "Physics/OTGPlayCourse.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Round/OTGPropMesh.h"

namespace
{
	// (how hard the ball's push is: the block's speed from it, as a share of the ball's)
	constexpr double PushShare = 0.8;
	constexpr double BallR = 0.3;    // (how near the ball must pass to knock a block: a ball that just clips it counts)
	constexpr double ShakeShare = 0.4;   // (the blocks next to the one hit: this much of its push, so a hit brings more down)

	// What a block looks like: its faces made here (OTGPropMesh.h), drawn over the physics' plain cube
	enum class EFace : uint8 { Crate, Stone, Brick, Storey, Roof };

	// (each face of a box Size cm round its middle: its corner, its two edges' ways and lengths, and outwards)
	struct FSide { FVector O, U, V, Out; double Du, Dv; };
	TArray<FSide> Sides(const FVector& S)
	{
		const FVector H = S / 2;
		TArray<FSide> Out;
		// (the four upright faces, U along the ground, V up; then the top and the bottom)
		Out.Add({ FVector(-H.X, -H.Y, -H.Z), FVector(1, 0, 0), FVector(0, 0, 1), FVector(0, -1, 0), S.X, S.Z });
		Out.Add({ FVector(H.X, -H.Y, -H.Z), FVector(0, 1, 0), FVector(0, 0, 1), FVector(1, 0, 0), S.Y, S.Z });
		Out.Add({ FVector(H.X, H.Y, -H.Z), FVector(-1, 0, 0), FVector(0, 0, 1), FVector(0, 1, 0), S.X, S.Z });
		Out.Add({ FVector(-H.X, H.Y, -H.Z), FVector(0, -1, 0), FVector(0, 0, 1), FVector(-1, 0, 0), S.Y, S.Z });
		Out.Add({ FVector(-H.X, -H.Y, H.Z), FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1), S.X, S.Y });
		Out.Add({ FVector(-H.X, H.Y, -H.Z), FVector(1, 0, 0), FVector(0, -1, 0), FVector(0, 0, -1), S.X, S.Y });
		return Out;
	}

	// A block's faces, Size cm, its main colour Col
	otg::propmesh::FMesh BlockFaces(EFace Face, const FVector& Size, const FLinearColor& Col, FRandomStream& R)
	{
		using otg::propmesh::FMesh;
		using otg::propmesh::Vary;
		FMesh M;
		const double Unit = FMath::Min3(Size.X, Size.Y, Size.Z);
		int32 n = 0;
		for (const FSide& F : Sides(Size))
		{
			const bool bTop = n == 4, bBottom = n == 5;
			n++;
			// (the face itself, just under what's on it: the gaps between planks, the mortar)
			auto Back = [&](const FLinearColor& C) { M.Quad(F.O, F.O + F.U * F.Du, F.O + F.U * F.Du + F.V * F.Dv, F.O + F.V * F.Dv, F.Out, C); };
			if (Face == EFace::Crate)
			{
				// a slatted crate: planks across with dark gaps, a frame of boards round the edge standing proud
				Back(Col * 0.25f);
				const double Fr = Unit * 0.11, Gap = Unit * 0.012;
				const int32 NP = 4;
				const double Ph = (F.Dv - 2 * Fr - (NP - 1) * Gap) / NP;
				for (int32 p = 0; p < NP; p++)
				{
					const FLinearColor Pc = Vary(R, Col, 0.14f, 0.05f);
					M.Tile(F.O + F.U * Fr * 0.5 + F.V * (Fr + p * (Ph + Gap)), F.U, F.V, F.Out, F.Du - Fr, Ph, Unit * 0.012, Unit * 0.004, Pc, Pc * 0.7f);
				}
				const FLinearColor Fc = Vary(R, Col * 0.82f, 0.08f);
				M.Tile(F.O, F.U, F.V, F.Out, F.Du, Fr, Unit * 0.028, Unit * 0.006, Fc, Fc * 0.7f);
				M.Tile(F.O + F.V * (F.Dv - Fr), F.U, F.V, F.Out, F.Du, Fr, Unit * 0.028, Unit * 0.006, Fc, Fc * 0.7f);
				M.Tile(F.O + F.V * Fr, F.U, F.V, F.Out, Fr, F.Dv - 2 * Fr, Unit * 0.028, Unit * 0.006, Fc, Fc * 0.7f);
				M.Tile(F.O + F.U * (F.Du - Fr) + F.V * Fr, F.U, F.V, F.Out, Fr, F.Dv - 2 * Fr, Unit * 0.028, Unit * 0.006, Fc, Fc * 0.7f);
			}
			else if (Face == EFace::Stone)
			{
				// dressed stone: two courses of blocks, the joints offset, each stone its own shade, its edges worn
				Back(FLinearColor(0.30f, 0.29f, 0.27f));
				const double J = Unit * 0.018;
				const int32 Rows = 2;
				for (int32 r = 0; r < Rows; r++)
				{
					const double Rh = (F.Dv - J) / Rows;
					const double Shift = (r % 2) ? 0.5 : 0.0;
					const int32 Across = FMath::Max(1, FMath::RoundToInt32(F.Du / (Unit * 0.55)));
					const double Sw = F.Du / Across;
					for (int32 c = -1; c < Across; c++)
					{
						const double A0 = FMath::Max(0.0, (c + Shift) * Sw), A1 = FMath::Min(F.Du, (c + 1 + Shift) * Sw);
						if (A1 - A0 < Sw * 0.2) continue;
						const FLinearColor Sc = Vary(R, Col, 0.16f, 0.04f);
						M.Tile(F.O + F.U * (A0 + J / 2) + F.V * (J / 2 + r * Rh), F.U, F.V, F.Out, A1 - A0 - J, Rh - J, Unit * 0.02, Unit * 0.03, Sc, Sc * 0.8f);
					}
				}
			}
			else if (Face == EFace::Brick)
			{
				// brickwork: courses of bricks in a running bond, pale mortar between
				Back(FLinearColor(0.50f, 0.48f, 0.43f));
				const double Bh = 7.5, Bl = 22.5, Mo = 1.0;   // (a brick and its joint, cm)
				const int32 Courses = FMath::Max(1, FMath::RoundToInt32(F.Dv / Bh));
				const double Ch = F.Dv / Courses;
				for (int32 r = 0; r < Courses; r++)
					for (double A = (r % 2 ? -Bl / 2 : 0.0); A < F.Du; A += Bl)
					{
						const double A0 = FMath::Max(0.0, A), A1 = FMath::Min(F.Du, A + Bl);
						if (A1 - A0 < 3) continue;
						const FLinearColor Bc = Vary(R, Col, 0.18f, 0.06f);
						M.Tile(F.O + F.U * (A0 + Mo / 2) + F.V * (r * Ch + Mo / 2), F.U, F.V, F.Out, A1 - A0 - Mo, Ch - Mo, 0.8, 0.3, Bc, Bc * 0.8f);
					}
			}
			else
			{
				// a storey of a building: rendered walls, two windows a side with frames and sills; a roof's top
				// flat and dark, a low parapet round it
				Back(Col);
				if (bBottom) continue;
				if (bTop)
				{
					if (Face != EFace::Roof) continue;
					const FLinearColor Felt(0.07f, 0.07f, 0.075f), Cap(0.45f, 0.44f, 0.41f);
					const double Pw = Unit * 0.07;
					M.Tile(F.O + F.U * Pw + F.V * Pw, F.U, F.V, F.Out, F.Du - 2 * Pw, F.Dv - 2 * Pw, 0.3, 0, Felt, Felt);
					M.Tile(F.O, F.U, F.V, F.Out, F.Du, Pw, Unit * 0.06, 0, Cap, Cap * 0.8f);
					M.Tile(F.O + F.V * (F.Dv - Pw), F.U, F.V, F.Out, F.Du, Pw, Unit * 0.06, 0, Cap, Cap * 0.8f);
					M.Tile(F.O + F.V * Pw, F.U, F.V, F.Out, Pw, F.Dv - 2 * Pw, Unit * 0.06, 0, Cap, Cap * 0.8f);
					M.Tile(F.O + F.U * (F.Du - Pw) + F.V * Pw, F.U, F.V, F.Out, Pw, F.Dv - 2 * Pw, Unit * 0.06, 0, Cap, Cap * 0.8f);
					continue;
				}
				const FLinearColor Glass(0.03f, 0.04f, 0.055f), Frame(0.78f, 0.77f, 0.74f);
				const int32 NW = 2;
				const double Ww = F.Du * 0.26, Wh = F.Dv * 0.5, Bot = F.Dv * 0.24, Fw = Unit * 0.02;
				for (int32 w = 0; w < NW; w++)
				{
					const double Cx = F.Du * (w + 0.5) / NW - Ww / 2;
					const FVector O = F.O + F.U * Cx + F.V * Bot;
					M.Tile(O, F.U, F.V, F.Out, Ww, Wh, 0.2, 0, Vary(R, Glass, 0.25f), Glass);
					M.Tile(O - F.U * Fw, F.U, F.V, F.Out, Fw, Wh, 1.0, 0, Frame, Frame * 0.8f);
					M.Tile(O + F.U * Ww, F.U, F.V, F.Out, Fw, Wh, 1.0, 0, Frame, Frame * 0.8f);
					M.Tile(O + F.V * Wh - F.U * Fw, F.U, F.V, F.Out, Ww + 2 * Fw, Fw, 1.0, 0, Frame, Frame * 0.8f);
					M.Tile(O - F.V * Fw * 1.5 - F.U * Fw * 2, F.U, F.V, F.Out, Ww + 4 * Fw, Fw * 1.5, 2.5, 0, Frame, Frame * 0.8f);   // (the sill)
				}
			}
		}
		return M;
	}
}

AOTGKnockdown::AOTGKnockdown()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	BaseMat = Mat.Object;
}

const TArray<FString>& AOTGKnockdown::Kinds()
{
	static const TArray<FString> K = { TEXT("tower"), TEXT("wall"), TEXT("pyramid"), TEXT("castle"), TEXT("city") };
	return K;
}

FString AOTGKnockdown::KindName(const FString& Kind)
{
	return Kind == TEXT("tower") ? TEXT("Tower") : Kind == TEXT("wall") ? TEXT("Wall") : Kind == TEXT("pyramid") ? TEXT("Pyramid")
		: Kind == TEXT("castle") ? TEXT("Castle") : Kind == TEXT("city") ? TEXT("City block") : TEXT("A different one each time");
}

void AOTGKnockdown::Clear()
{
	for (UStaticMeshComponent* C : Parts) if (C) C->DestroyComponent();
	Parts.Reset();
	Blocks.Reset();
	HitThisShot.Reset();
	if (Floor) { Floor->DestroyComponent(); Floor = nullptr; }
}

// The structure's blocks laid out across the line from the tee (U: metres across, F: towards the tee,
// H: up from the ground), each its size and colour
void AOTGKnockdown::Build(const UOTGCourseData* D, const FString& InKind, double X, double Z, double FaceX, double FaceZ, double Scale)
{
	Clear();
	Data = D;
	Kind = InKind;
	if (!D || !CubeMesh || !BaseMat) return;
	struct FLay { double U, F, H; FVector S; FLinearColor Colour; EFace Face = EFace::Crate; };
	// (colours as they're seen: the faces are drawn with the prop material, which shows them as they are)
	TArray<FLay> Lay;
	FRandomStream Rng{ int32(FPlatformTime::Cycles()) };
	auto Vary = [&Rng](FLinearColor C, float By = 0.12f) { const float K = 1.f + Rng.FRandRange(-By, By); return FLinearColor(C.R * K, C.G * K, C.B * K, 1.f); };
	const double Gap = 0.004;   // (a hair between blocks: stood touching, they'd start pushing each other apart)
	// (laid out at its usual size, then everything scaled)
	auto Stack = [&](double U, double F, int32 Row, const FVector& S, const FLinearColor& C, EFace Face = EFace::Crate) { Lay.Add({ U * Scale, F * Scale, (Row * (S.Z + Gap) + S.Z / 2) * Scale, S * Scale, C, Face }); };
	const FVector Crate(0.9, 0.9, 0.9);
	if (Kind == TEXT("tower"))
	{
		// (3 crates across, 2 deep, 6 high: red-painted and bare pine by turns)
		for (int32 r = 0; r < 6; r++)
			for (int32 i = 0; i < 3; i++)
				for (int32 j = 0; j < 2; j++)
					Stack((i - 1.0) * (Crate.X + 0.01), (j - 0.5) * (Crate.Y + 0.01), r, Crate, Vary((r + i + j) % 2 ? FLinearColor(0.56f, 0.40f, 0.24f) : FLinearColor(0.42f, 0.06f, 0.04f), 0.06f));
	}
	else if (Kind == TEXT("wall"))
	{
		// (bricks 1.4 m long in a running bond, 6 rows)
		const FVector Brick(1.4, 0.7, 0.7);
		for (int32 r = 0; r < 6; r++)
		{
			const int32 N = r % 2 ? 5 : 6;
			for (int32 i = 0; i < N; i++) Stack((i - (N - 1) / 2.0) * (Brick.X + 0.01), 0, r, Brick, Vary(FLinearColor(0.40f, 0.13f, 0.075f), 0.06f), EFace::Brick);
		}
	}
	else if (Kind == TEXT("pyramid"))
	{
		// (crates in rows of 6, 5 .. 1: weathered pine at the foot to fresh at the top)
		for (int32 r = 0; r < 6; r++)
			for (int32 i = 0; i < 6 - r; i++)
				Stack((i - (5 - r) / 2.0) * (Crate.X + 0.01), 0, r, Crate, Vary(FMath::Lerp(FLinearColor(0.38f, 0.29f, 0.19f), FLinearColor(0.62f, 0.46f, 0.28f), r / 5.f), 0.05f));
	}
	else if (Kind == TEXT("city"))
	{
		// (city block: four buildings side by side, two crates wide, 3 to 6 storeys, every other one set back;
		// each its own colour, its storeys light and dark by turns like rows of windows, a dark roof)
		const int32 Storeys[] = { 4, 6, 3, 5 };
		const FLinearColor Walls[] = { FLinearColor(0.62f, 0.58f, 0.50f), FLinearColor(0.30f, 0.38f, 0.44f), FLinearColor(0.50f, 0.20f, 0.13f), FLinearColor(0.55f, 0.52f, 0.40f) };
		for (int32 b = 0; b < 4; b++)
		{
			const double Mid = (b - 1.5) * (2 * Crate.X + 0.5);
			const double Back = b % 2 ? -Crate.Y * 0.8 : 0.0;
			for (int32 r = 0; r < Storeys[b]; r++)
				for (int32 i = 0; i < 2; i++)
					Stack(Mid + (i - 0.5) * (Crate.X + 0.01), Back, r, Crate, Vary(Walls[b], 0.03f), r == Storeys[b] - 1 ? EFace::Roof : EFace::Storey);
		}
	}
	else
	{
		// (castle: dressed grey stone, a tower each side 6 high, the wall between 4 high, battlements on top)
		const FLinearColor Stone(0.40f, 0.39f, 0.36f);
		for (int32 r = 0; r < 6; r++)
			for (const double U : { -2.25, 2.25 }) Stack(U, 0, r, Crate, Vary(Stone, 0.06f), EFace::Stone);
		for (int32 r = 0; r < 4; r++)
			for (int32 i = 0; i < 4; i++) Stack((i - 1.5) * (Crate.X + 0.01), 0, r, Crate, Vary(Stone, 0.06f), EFace::Stone);
		for (const double U : { -1.36, 1.36 }) Stack(U, 0, 4, Crate, Vary(Stone * 0.92f, 0.05f), EFace::Stone);
	}

	// across and towards the tee, as the level has them
	const FVector2D Face = FVector2D(FaceX - X, FaceZ - Z).GetSafeNormal();
	const FVector2D Across(Face.Y, -Face.X);
	const double Ground = D->GroundAt(X, Z);
	const FVector C0 = D->CourseToWorld(FVector(X, Ground, Z));
	const FVector WU = (D->CourseToWorld(FVector(X + Across.X, Ground, Z + Across.Y)) - C0).GetSafeNormal();
	const FRotator Rot = FRotationMatrix::MakeFromXZ(WU, FVector::UpVector).Rotator();
	const FVector WF = (D->CourseToWorld(FVector(X + Face.X, Ground, Z + Face.Y)) - C0).GetSafeNormal();
	ViewFrom = C0 + (WF * 2400 + WU * 700 + FVector(0, 0, 450)) * Scale;
	TMap<FString, UMaterialInstanceDynamic*> Mats;
	UMaterialInterface* Matt = otg::propmesh::Matt();
	for (const FLay& L : Lay)
	{
		const double Cx = X + Across.X * L.U + Face.X * L.F, Cz = Z + Across.Y * L.U + Face.Y * L.F;
		const FVector At = D->CourseToWorld(FVector(Cx, Ground + L.H, Cz));
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(CubeMesh);
		C->SetMobility(EComponentMobility::Movable);
		C->SetWorldTransform(FTransform(Rot, At, L.S));   // (the cube's a metre: scaled to the block's size in metres)
		C->SetCollisionProfileName(TEXT("PhysicsActor"));
		C->BodyInstance.bStartAwake = false;   // (asleep, stood as built, till something hits it)
		C->SetSimulatePhysics(true);
		C->SetLinearDamping(0.05f);
		C->SetAngularDamping(0.1f);
		C->SetVisibleInRayTracing(false);
		const FString Key = L.Colour.ToString();
		UMaterialInstanceDynamic*& M = Mats.FindOrAdd(Key);
		if (!M)
		{
			M = UMaterialInstanceDynamic::Create(BaseMat, this);
			M->SetVectorParameterValue(TEXT("Color"), L.Colour);
		}
		C->SetMaterial(0, M);
		C->RegisterComponent();
		C->SetMassOverrideInKg(NAME_None, float(20.0 * L.S.X * L.S.Y * L.S.Z / 0.729), true);   // (a crate 20 kg: the ball's push is a change of speed, so it's the same however heavy)
		Parts.Add(C);
		// (what's seen: its faces made here - planks, stone, brick, windows - riding on the cube, which the
		// physics moves, and which isn't drawn itself)
		if (Matt)
		{
			otg::propmesh::FMesh Faces = BlockFaces(L.Face, L.S * 100.0, L.Colour, Rng);
			UStaticMeshComponent* F = NewObject<UStaticMeshComponent>(this);
			F->SetStaticMesh(Faces.Make(this, Matt));
			F->SetMaterial(0, Matt);
			F->SetMobility(EComponentMobility::Movable);
			F->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			F->SetVisibleInRayTracing(false);
			F->SetupAttachment(C);
			F->SetUsingAbsoluteScale(true);
			F->SetWorldScale3D(FVector::OneVector);
			F->RegisterComponent();
			F->SetWorldScale3D(FVector::OneVector);
			C->SetVisibility(false, false);
			Parts.Add(F);
		}
		Blocks.Add({ C, L.S, C->GetComponentTransform() });
	}
	// a floor under it, not seen, for the blocks to stand and fall on (the course's ground has no
	// collision of its own): its top the ground at the middle
	Floor = NewObject<UStaticMeshComponent>(this);
	Floor->SetStaticMesh(CubeMesh);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->SetWorldTransform(FTransform(Rot, C0 - FVector(0, 0, 50), FVector(60, 60, 1)));
	Floor->SetCollisionProfileName(TEXT("BlockAll"));
	Floor->SetHiddenInGame(true);
	Floor->SetCastShadow(false);
	Floor->SetVisibleInRayTracing(false);
	Floor->RegisterComponent();
	UE_LOG(LogTemp, Display, TEXT("Knock-down: a %s of %d blocks at %.1f %.1f"), *Kind, Blocks.Num(), X, Z);
}

namespace
{
	// (a block's corners, course metres)
	void Corners(const UOTGCourseData* D, const FTransform& T, FVector Out[8])
	{
		int32 k = 0;
		for (int32 a = -1; a <= 1; a += 2)
			for (int32 b = -1; b <= 1; b += 2)
				for (int32 c = -1; c <= 1; c += 2)
					Out[k++] = D->WorldToCourse(T.TransformPosition(FVector(a * 50.0, b * 50.0, c * 50.0)));
	}
}

void AOTGKnockdown::Solids(std::vector<otg::Solid>& Out) const
{
	if (!Data) return;
	for (const FBlock& B : Blocks)
	{
		if (!B.C) continue;
		FVector P[8];
		Corners(Data, B.C->GetComponentTransform(), P);
		// (the outline of its corners seen from above: the convex hull)
		TArray<FVector2D> Q;
		double Top = -1e9, Cx = 0, Cz = 0;
		for (const FVector& V : P) { Q.Add(FVector2D(V.X, V.Z)); Top = FMath::Max(Top, V.Y); Cx += V.X / 8; Cz += V.Z / 8; }
		Q.Sort([](const FVector2D& A, const FVector2D& Bq) { return A.X < Bq.X || (A.X == Bq.X && A.Y < Bq.Y); });
		auto Cross = [](const FVector2D& O, const FVector2D& A, const FVector2D& Bq) { return (A.X - O.X) * (Bq.Y - O.Y) - (A.Y - O.Y) * (Bq.X - O.X); };
		TArray<FVector2D> H;
		for (int32 Pass = 0; Pass < 2; Pass++)
		{
			const int32 Start = H.Num();
			for (int32 i = 0; i < Q.Num(); i++)
			{
				const FVector2D& V = Pass ? Q[Q.Num() - 1 - i] : Q[i];
				while (H.Num() >= Start + 2 && Cross(H[H.Num() - 2], H.Last(), V) <= 0) H.Pop();
				H.Add(V);
			}
			H.Pop();
		}
		if (H.Num() < 3) continue;
		otg::Solid O;
		O.kind = "building";
		O.h = Top - Data->GroundAt(Cx, Cz) + 0.5;   // (the collider stands it from half a metre under the ground)
		for (const FVector2D& V : H) O.pts.emplace_back(V.X, V.Y);
		Out.push_back(O);
	}
}

bool AOTGKnockdown::FlyBy(const FVector& A, const FVector& B, const FVector& Vel, FVector* Hit)
{
	if (!Data) return false;
	const FVector Dir = B - A;
	double BestT = 2;
	int32 Best = -1;
	for (int32 i = 0; i < Blocks.Num(); i++)
	{
		const FBlock& K = Blocks[i];
		if (!K.C || HitThisShot.Contains(i)) continue;
		// the segment against the block's box (course metres), grown by the ball's radius
		const FTransform T = K.C->GetComponentTransform();
		const FVector O = Data->WorldToCourse(T.GetLocation());
		double T0 = 0, T1 = 1;
		bool bIn = true;
		for (int32 ax = 0; ax < 3 && bIn; ax++)
		{
			const FVector Axis = (Data->WorldToCourse(T.GetLocation() + T.GetUnitAxis(EAxis::Type(ax + 1)) * 100.0) - O).GetSafeNormal();
			const double Half = K.Size[ax] / 2 + BallR;
			const double P = FVector::DotProduct(A - O, Axis), V = FVector::DotProduct(Dir, Axis);
			if (FMath::Abs(V) < 1e-9) { if (FMath::Abs(P) > Half) bIn = false; continue; }
			double Ta = (-Half - P) / V, Tb = (Half - P) / V;
			if (Ta > Tb) Swap(Ta, Tb);
			T0 = FMath::Max(T0, Ta); T1 = FMath::Min(T1, Tb);
			if (T0 > T1) bIn = false;
		}
		if (bIn && T0 < BestT) { BestT = T0; Best = i; }
	}
	if (Best < 0) return false;
	HitThisShot.Add(Best);
	const FVector At = A + Dir * BestT;
	if (Hit) *Hit = At;
	// the push: along the ball's way, at the point hit
	UStaticMeshComponent* C = Blocks[Best].C;
	// (mostly along the ground: a ball coming down steeply still knocks the block back, not into the one under it)
	const FVector Way = FVector(Vel.X, FMath::Max(Vel.Y * 0.25, 0.0), Vel.Z).GetSafeNormal();
	const FVector W0 = Data->CourseToWorld(At), W1 = Data->CourseToWorld(At + Way);
	const double Speed = FMath::Min(Vel.Size(), 80.0);
	const FVector Push = (W1 - W0).GetSafeNormal() * FMath::Clamp(Speed * PushShare, 3.0, 30.0) * 100.0 * C->GetMass();
	C->WakeRigidBody();
	C->AddImpulseAtLocation(Push, W0);
	// (and its neighbours - within about a block of where it was hit - a share of it)
	const double Reach = FMath::Max3(Blocks[Best].Size.X, Blocks[Best].Size.Y, Blocks[Best].Size.Z) * 1.3 * 100.0;
	for (int32 i = 0; i < Blocks.Num(); i++)
		if (i != Best && Blocks[i].C && FVector::Dist(Blocks[i].C->GetComponentLocation(), W0) < Reach)
		{
			Blocks[i].C->WakeRigidBody();
			Blocks[i].C->AddImpulse(Push / C->GetMass() * Blocks[i].C->GetMass() * ShakeShare);
		}
	UE_LOG(LogTemp, Display, TEXT("Knock-down: the ball hit block %d at %.1f m/s"), Best, Speed);
	return true;
}

bool AOTGKnockdown::IsDown(const FBlock& B) const
{
	if (!B.C) return true;
	const FTransform T = B.C->GetComponentTransform();
	const double Drop = (B.Start.GetLocation().Z - T.GetLocation().Z) / 100.0;
	const double Moved = FVector2D(T.GetLocation() - B.Start.GetLocation()).Size() / 100.0;
	const double Tilt = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(T.GetUnitAxis(EAxis::Z), B.Start.GetUnitAxis(EAxis::Z)), -1.0, 1.0)));
	// (tipped up on another face counts too: what matters is it isn't where it was)
	return Drop > B.Size.Z * 0.35 || Moved > FMath::Max(B.Size.X, B.Size.Y) * 0.45 || (Tilt > 25 && Tilt < 155) || T.GetLocation().Z < B.Start.GetLocation().Z - 2000;
}

int32 AOTGKnockdown::Down()
{
	// (once down, down: a block rocking back near its place later doesn't stand it up again)
	int32 N = 0;
	for (FBlock& B : Blocks) if (B.bDown || IsDown(B)) { B.bDown = true; N++; }
	return N;
}

bool AOTGKnockdown::Moving() const
{
	for (const FBlock& B : Blocks)
		if (B.C && B.C->IsAnyRigidBodyAwake() && (B.C->GetPhysicsLinearVelocity().Size() > 15 || B.C->GetPhysicsAngularVelocityInDegrees().Size() > 10)) return true;
	return false;
}
