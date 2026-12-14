#include "Round/OTGRangeTargets.h"
#include "Round/OTGRange.h"
#include "Course/OTGCourseData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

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

void AOTGRangeTargets::Clear()
{
	for (UActorComponent* C : Comps) if (C) C->DestroyComponent();
	Comps.Reset();
	Items.Reset();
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
		WaterY = Hi + 0.06;
		UE_LOG(LogTemp, Display, TEXT("Boats: the pond %.0f by %.0f m at %.0f m, its ground %.2f to %.2f m"), PondR.X * 2, PondR.Y * 2, PondC.Y - TeeZ, Lo, Hi);
		// (a bank of sand a little wider, then the water: discs, the engine's cylinder pressed flat)
		UStaticMeshComponent* Bank = Part(CylinderMesh, FLinearColor(0.07f, 0.055f, 0.03f));
		Bank->SetWorldTransform(FTransform(FRotator::ZeroRotator, W(FVector(PondC.X, WaterY - 0.03, PondC.Y)), FVector(PondR.X * 2 + 3, PondR.Y * 2 + 3, 0.02)));
		UStaticMeshComponent* Water = Part(CylinderMesh, FLinearColor(0.0015f, 0.0075f, 0.0125f));
		Water->SetWorldTransform(FTransform(FRotator::ZeroRotator, W(FVector(PondC.X, WaterY - 0.01, PondC.Y)), FVector(PondR.X * 2, PondR.Y * 2, 0.02)));
		Water->SetCastShadow(false);
		// (the water the Simple graphics give the course's ponds, a flat clear blue, if it's there)
		if (UMaterialInterface* Toon = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/Runtime/M_Water_Toon.M_Water_Toon"))) Water->SetMaterial(0, Toon);
		Bank->SetCastShadow(false);
		Splash = Part(CylinderMesh, FLinearColor(0.1f, 0.1f, 0.1f));
		Splash->SetVisibility(false);
		Splash->SetCastShadow(false);
		for (int32 i = 0; i < 5; i++) { Items.AddDefaulted(); Respawn(i); }
	}
	UE_LOG(LogTemp, Display, TEXT("Range targets: %d %s"), Items.Num(), *Kind);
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
		if (!It.Parts.Num())
		{
			It.Parts.Add(Part(CubeMesh, White));                  // hull
			It.Parts.Add(Part(CubeMesh, It.Colour, &It.Mat));     // cabin
			It.Parts.Add(Part(CylinderMesh, White));              // mast
			It.Parts.Add(Part(CubeMesh, White));                  // sail
			It.Parts.Add(Part(CubeMesh, It.Colour));              // stripe along the hull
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
		// (each part: where in the boat - forward, across, up, cm - and its size in metres)
		const TPair<FVector, FVector> Lay[] = {
			{ FVector(0, 0, L * 8), FVector(L, L * 0.36, L * 0.18) },
			{ FVector(-L * 15, 0, L * 25), FVector(L * 0.34, L * 0.26, L * 0.16) },
			{ FVector(L * 10, 0, L * 45), FVector(0.12, 0.12, L * 0.62) },
			{ FVector(-L * 2, 0, L * 50), FVector(L * 0.22, 0.04, L * 0.42) },
			{ FVector(0, 0, L * 12), FVector(L * 1.01, L * 0.365, L * 0.03) },
		};
		for (int32 k = 0; k < It.Parts.Num() && k < UE_ARRAY_COUNT(Lay); k++)
			It.Parts[k]->SetWorldTransform(FTransform(Rot, Base + Rot.RotateVector(Lay[k].Key), Lay[k].Value));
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
			// (its hull and cabin, then its mast)
			const double L = It.R;
			double T = 0;
			const FVector C = It.Now;
			bHit = SegBox(A, B, C - FVector(L / 2 + BallR, 0.3, L * 0.18 + BallR), C + FVector(L / 2 + BallR, L * 0.42 + BallR, L * 0.18 + BallR), T)
				|| SegBox(A, B, C + FVector(L * 0.1 - 0.4, 0, -0.4), C + FVector(L * 0.1 + 0.4, L * 0.75, 0.4), T);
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
