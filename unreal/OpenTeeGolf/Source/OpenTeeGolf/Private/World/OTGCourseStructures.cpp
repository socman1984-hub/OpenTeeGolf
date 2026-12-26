// What the player put on the course by hand (OTGStructures.h), drawn: buildings (OTGHouses.cpp
// BuildPlaced makes each), fences - the Fab wooden one, white pickets, chain-link, a dry stone wall -
// buildings and objects out of mods (OTGModModels.cpp), roads, painted into the ground's road mask as the map's are with their lines laid on top, and train
// tracks: a gravel bed, sleepers and rails. Each thing is its own mesh or two, made again only when it
// changes, so turning a house or giving it another look doesn't touch the rest.

#include "World/OTGCourseShared.h"
#include "World/OTGStructures.h"
#include "World/OTGScenery.h"
#include "World/OTGArchitecture.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGStructures, Log, All);

namespace
{
	// The Fab wooden fence (Megascans Modular Wooden Fence): a section on X from its post (0) along
	// its length, and a post by itself to end a run
	const TCHAR* WoodSection = TEXT("/Game/Fab/Megascans/3D/Modular_Wooden_Fence_xfrobaziy/High/xfrobaziy_tier_1/StaticMeshes/xfrobaziy_LOD0_TIER1_000.xfrobaziy_LOD0_TIER1_000");
	const TCHAR* WoodPost = TEXT("/Game/Fab/Megascans/3D/Modular_Wooden_Fence_xfrobaziy/High/xfrobaziy_tier_1/StaticMeshes/xfrobaziy_LOD0_TIER1_001.xfrobaziy_LOD0_TIER1_001");
	constexpr double WoodCm = 165.0, PicketCm = 240.0, ChainCm = 300.0;

	// Quads and boxes into a mesh in the export's frame (metres: x east, y up, z south), each face
	// turned to look the way it's told
	struct FDraw
	{
		otg::FGlbMesh& M;
		void Quad(FVector A, FVector B, FVector C, FVector D, const FVector& Out, const FLinearColor& Col)
		{
			FVector N = FVector::CrossProduct(B - A, C - A);
			if (N.SizeSquared() < 1e-14) N = FVector::CrossProduct(C - A, D - A);
			if (FVector::DotProduct(N, Out) < 0) { Swap(B, D); N = -N; }
			N = N.GetSafeNormal();
			if (N.IsNearlyZero()) return;
			const int32 K = M.Positions.Num();
			for (const FVector& P : { A, B, C, D }) { M.Positions.Add(FVector3f(P)); M.Normals.Add(FVector3f(N)); M.Colors.Add(Col); }
			M.Indices.Append({ K, K + 1, K + 2, K, K + 2, K + 3 });
		}
		// (its middle, and half of it along each of its three ways)
		void Box(const FVector& C, const FVector& X, const FVector& Y, const FVector& Z, const FLinearColor& Col)
		{
			for (double S : { -1.0, 1.0 })
			{
				Quad(C + X * S - Y - Z, C + X * S + Y - Z, C + X * S + Y + Z, C + X * S - Y + Z, X * S, Col);
				Quad(C + Y * S - X - Z, C + Y * S + X - Z, C + Y * S + X + Z, C + Y * S - X + Z, Y * S, Col);
				Quad(C + Z * S - X - Y, C + Z * S + X - Y, C + Z * S + X + Y, C + Z * S - X + Y, Z * S, Col);
			}
		}
	};
	FLinearColor Tone(const FLinearColor& C, double F) { return FLinearColor(float(C.R * F), float(C.G * F), float(C.B * F), 1.f); }

	FBox2D BoxOf(const FOTGPlacedLine& L) { FBox2D B(ForceInit); for (const FVector2D& P : L.Path(4)) B += P; return B.ExpandBy(L.HalfWidth() + 2); }
}

const FOTGStructures& AOTGRuntimeCourse::Structures() const
{
	static const FOTGStructures None;
	return Data ? Data->Structures : None;
}

void AOTGRuntimeCourse::SetStructures(const FOTGStructures& S)
{
	if (!Data) return;
	Data->Structures = S;
	BuildStructures();
}

bool AOTGRuntimeCourse::SaveStructures(FString* Where)
{
	if (!Data) return false;
	if (Where) *Where = FOTGStructures::PathIn(Data->ExportDir);
	FOTGStructures Now;
	if (!FOTGStructures::SaveMerged(Data->ExportDir, Data->StructuresSaved, Data->Structures, Now)) return false;
	Data->StructuresSaved = Now;
	if (!Now.Same(Data->Structures)) SetStructures(Now);   // (with what the course editor put there meanwhile)
	return true;
}

FOTGStructures AOTGRuntimeCourse::SavedStructures() const
{
	return Data ? FOTGStructures::Load(Data->ExportDir) : FOTGStructures();
}

UStaticMeshComponent* FOTGCourseProps::DrawPlaced(const otg::FGlbMesh& Mesh)
{
	UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_building"));
	if (!Mat || !Mesh.Indices.Num()) return nullptr;
	UStaticMeshComponent* C = MeshFromGlb(Course, Mesh, Course->Data->LevelOrigin, 0, true, Mat, true);
	Course->Parts.Add(C);
	return C;
}

void AOTGRuntimeCourse::BuildStructures(bool bAll)
{
	if (!Data) return;
	const double T0 = FPlatformTime::Seconds();
	const FOTGStructures& S = Data->Structures;
	const TMap<FString, FString> Want = S.Sigs();
	Props.HideTaken();
	const bool bMap = Props.bTakenChanged;   // (the course's own buildings taken out or put back)
	FBox2D Changed(ForceInit);
	bool bRoads = bAll;
	int32 Made = 0, Gone = 0;
	for (auto It = DrawnStructures.CreateIterator(); It; ++It)
	{
		const FString* W = Want.Find(It.Key());
		if (W && *W == It.Value().Sig && !bAll) continue;
		for (const TWeakObjectPtr<UActorComponent>& C : It.Value().Parts) if (C.IsValid()) { Parts.Remove(C.Get()); C->DestroyComponent(); }
		Changed += It.Value().Box;
		bRoads |= It.Value().bRoad;
		It.RemoveCurrent();
		Gone++;
	}
	for (const FOTGPlacedBuilding& B : S.Buildings)
	{
		if (DrawnStructures.Contains(B.Id)) continue;
		FDrawnStructure& D = DrawnStructures.Add(B.Id);
		D.Sig = Want[B.Id];
		D.Box = FBox2D(B.Footprint()).ExpandBy(1);
		TArray<UStaticMeshComponent*> Modded;
		if (B.IsMod() && Props.BuildModded(B, Modded)) { for (UStaticMeshComponent* C : Modded) D.Parts.Add(C); }
		else if (UStaticMeshComponent* C = B.IsMod() ? nullptr : Props.BuildPlaced(B)) D.Parts.Add(C);
		else UE_LOG(LogOTGStructures, Warning, TEXT("Couldn't build the %s at %.1f %.1f"), *B.Type, B.X, B.Z);
		Changed += D.Box;
		Made++;
	}
	for (const FOTGPlacedLine& L : S.Lines)
	{
		if (DrawnStructures.Contains(L.Id)) continue;
		FDrawnStructure& D = DrawnStructures.Add(L.Id);
		D.Sig = Want[L.Id];
		D.Box = BoxOf(L);
		D.bRoad = L.Kind == TEXT("road");
		bRoads |= D.bRoad;
		TArray<UActorComponent*> Out;
		DrawPlacedLine(L, Out);
		for (UActorComponent* C : Out) if (C) D.Parts.Add(C);
		Changed += D.Box;
		Made++;
	}
	if (bRoads) PaintPlacedRoads();
	if (Turf.Grass.IsValid() && Changed.bIsValid)
	{
		TArray<TArray<FVector2D>> Off;
		S.KeepOff(Off);
		Turf.Grass->SetKeepOff(Off, Changed);
		if (bRoads) if (const otg::FPicture* P = MaskPixels.Find(TEXT("road"))) Turf.Grass->SetMask(TEXT("road"), *P, Changed);
	}
	// (trees standing where something was put up go, and come back when it does)
	if (!bAll && (Made || Gone || bMap) && Data->TreesStand() != TreesStood)
	{
		double At = FPlatformTime::Seconds();
		auto Took = [&At]() { const double Was = At; At = FPlatformTime::Seconds(); return (At - Was) * 1000; };
		Trees.BuildTrees();
		const double Tt = Took();
		FarLand.UpdateForestFloor();
		const double Tf = Took();
		Trees.BuildBushes();
		const double Tb = Took();
		if (Scenery) Scenery->Replant();
		UE_LOG(LogOTGStructures, Display, TEXT("Structures: the trees drawn again round them (trees %.0f ms, forest floor %.0f, bushes %.0f, planting %.0f)"), Tt, Tf, Tb, Took());
	}
	else if (!bAll && (Made || Gone || bMap)) Trees.BuildBushes();
	if (Made || Gone) UE_LOG(LogOTGStructures, Display, TEXT("Structures: %d buildings, %d lines; %d drawn again, %d of the old gone (%.0f ms)"),
		S.Buildings.Num(), S.Lines.Num(), Made, Gone, (FPlatformTime::Seconds() - T0) * 1000);
}

// The roads in the ground's road mask, as the map's roads are: a distance field, 0.5 on a road's edge,
// 1/6 a metre in or out. Painted over the mask as it was before any of them, so one moved or taken out
// leaves nothing behind - and after the photo's say on where the map's roads show (SurveyRoads), which
// would wear away a road the photo hasn't got
void AOTGRuntimeCourse::PaintPlacedRoads()
{
	otg::FPicture* P = MaskPixels.Find(TEXT("road"));
	const bool bAny = Data->Structures.Lines.ContainsByPredicate([](const FOTGPlacedLine& L) { return L.Kind == TEXT("road"); });
	if (!bAny && !RoadBase.IsValid()) return;
	if (!P || P->Channels != 1 || P->W <= 0)
	{
		// (a course with no roads on its map: a mask of its own, empty)
		otg::FPicture New;
		const otg::FPicture* Like = MaskPixels.Find(TEXT("path"));
		if (!Like) Like = MaskPixels.Find(TEXT("fairway"));
		if (!Like || Like->W <= 0) return;
		New.W = Like->W; New.H = Like->H; New.Channels = 1;
		New.Pixels.SetNumZeroed(New.W * New.H);
		P = &MaskPixels.Add(TEXT("road"), MoveTemp(New));
	}
	if (!RoadBase.IsValid()) RoadBase = MakeShared<otg::FPicture>(*P);
	else P->Pixels = RoadBase->Pixels;
	const int32 W = P->W, H = P->H;
	const double Mx = LandCm / 100.0 / W, My = LandCm / 100.0 / H;
	constexpr double Reach = 3.0;
	for (const FOTGPlacedLine& L : Data->Structures.Lines)
	{
		if (L.Kind != TEXT("road")) continue;
		const double Half = L.HalfWidth();
		TArray<FVector2D> Q;
		for (const FVector2D& C : L.Path()) Q.Add(FVector2D(C.X - Data->HeightX0, Data->HeightZ1 - C.Y));
		for (int32 s = 0; s + 1 < Q.Num(); s++)
		{
			const FVector2D A = Q[s], B = Q[s + 1], D = B - A;
			const double L2 = FMath::Max(D.SizeSquared(), 1e-9), R = Half + Reach;
			const int32 I0 = FMath::Max(0, FMath::FloorToInt32((FMath::Min(A.X, B.X) - R) / Mx)), I1 = FMath::Min(W - 1, FMath::CeilToInt32((FMath::Max(A.X, B.X) + R) / Mx));
			const int32 J0 = FMath::Max(0, FMath::FloorToInt32((FMath::Min(A.Y, B.Y) - R) / My)), J1 = FMath::Min(H - 1, FMath::CeilToInt32((FMath::Max(A.Y, B.Y) + R) / My));
			for (int32 j = J0; j <= J1; j++)
				for (int32 i = I0; i <= I1; i++)
				{
					const FVector2D C((i + 0.5) * Mx, (j + 0.5) * My);
					const double Dist = FVector2D::Distance(C, A + D * FMath::Clamp(FVector2D::DotProduct(C - A, D) / L2, 0.0, 1.0));
					uint8& V = P->Pixels[j * W + i];
					V = FMath::Max(V, uint8(FMath::Clamp(0.5 + (Half - Dist) / 6.0, 0.0, 1.0) * 255.0 + 0.5));
				}
		}
	}
	PackMasks(TEXT("road"));
	FarLand.PaintPlacedRoads(*P, *RoadBase);
	int32 On = 0;
	for (int32 q = 0; q < P->Pixels.Num(); q++) On += P->Pixels[q] >= 128 && RoadBase->Pixels[q] < 128;
	UE_LOG(LogOTGStructures, Display, TEXT("Roads: %.0f m2 painted (the mask %d x %d)"), On * Mx * My, W, H);
}

// A stretch of fence made once and laid end to end as instances: on X from 0 its length long, Z up
UStaticMesh* AOTGRuntimeCourse::PanelMesh(const FString& Name)
{
	if (const TObjectPtr<UStaticMesh>* Have = PanelMeshes.Find(Name)) return *Have;
	otg::FGlbMesh G;
	FDraw D{ G };
	const FVector X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
	if (Name == TEXT("picket"))
	{
		const FLinearColor White(0.62f, 0.61f, 0.57f);
		const int32 N = 16;
		const double L = PicketCm / 100, Step = L / N;
		for (int32 i = 0; i < N; i++)
		{
			const double At = (i + 0.5) * Step;
			const FLinearColor C = Tone(White, 0.92 + 0.13 * Hash01(i, 3, 1));
			D.Box(FVector(At, 0.51, 0.045), X * 0.036, Y * 0.43, Z * 0.010, C);
			// (its point)
			for (double S : { -1.0, 1.0 })
				D.Quad(FVector(At - 0.036, 0.94, 0.045 + S * 0.01), FVector(At + 0.036, 0.94, 0.045 + S * 0.01), FVector(At, 1.0, 0.045 + S * 0.01), FVector(At, 1.0, 0.045 + S * 0.01), Z * S, C);
		}
		for (double H : { 0.28, 0.74 }) D.Box(FVector(L / 2, H, 0.018), X * (L / 2), Y * 0.04, Z * 0.018, Tone(White, 0.86));
	}
	else if (Name == TEXT("picketpost"))
	{
		const FLinearColor White(0.60f, 0.59f, 0.55f);
		D.Box(FVector(0, 0.36, 0), X * 0.05, Y * 0.72, Z * 0.05, White);
		D.Box(FVector(0, 1.1, 0), X * 0.062, Y * 0.018, Z * 0.062, White);
	}
	else if (Name == TEXT("chain"))
	{
		const FLinearColor Wire(0.33f, 0.35f, 0.36f), Pipe(0.36f, 0.38f, 0.39f);
		const double L = ChainCm / 100, H0 = 0.05, H1 = 1.76, H = H1 - H0, Step = 0.085, T = 0.0024;
		// (the wires, both ways, each a flat strip seen from either side)
		for (int32 Way = 0; Way < 2; Way++)
			for (double S = -H; S < L; S += Step)
			{
				const double A = FMath::Max(S, 0.0), B = FMath::Min(S + H, L);
				if (B - A < 0.01) continue;
				double Ya = H0 + (A - S), Yb = H0 + (B - S);
				if (Way) { Ya = H0 + H1 - Ya; Yb = H0 + H1 - Yb; }
				const FVector P(A, Ya, 0), Q(B, Yb, 0), U = FVector::CrossProduct((Q - P).GetSafeNormal(), Z) * T;
				for (double Sd : { -1.0, 1.0 }) D.Quad(P - U, Q - U, Q + U, P + U, Z * Sd, Wire);
			}
		D.Box(FVector(L / 2, 1.78, 0), X * (L / 2), Y * 0.02, Z * 0.02, Pipe);
	}
	else if (Name == TEXT("chainpost"))
	{
		const FLinearColor Pipe(0.36f, 0.38f, 0.39f);
		for (int32 k = 0; k < 8; k++)
		{
			const double A = k * UE_DOUBLE_PI / 4, B = (k + 1) * UE_DOUBLE_PI / 4, R = 0.032;
			const FVector P(FMath::Cos(A) * R, 0, FMath::Sin(A) * R), Q(FMath::Cos(B) * R, 0, FMath::Sin(B) * R);
			D.Quad(P - Y * 0.3, Q - Y * 0.3, Q + Y * 1.84, P + Y * 1.84, P + Q, Pipe);
			D.Quad(P + Y * 1.84, Q + Y * 1.84, Y * 1.87, Y * 1.87, Y, Pipe);
		}
	}
	else   // (a block: the stone wall's where the game's rocks aren't there)
		D.Box(FVector::ZeroVector, X * 0.5, Y * 0.5, Z * 0.5, FLinearColor(0.21f, 0.2f, 0.18f));
	UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
	if (!Mat) Mat = Load<UMaterialInterface>(TEXT("M_Prop_building"));
	UStaticMeshComponent* C = MeshFromGlb(this, G, FVector::ZeroVector, 0, true, Mat);
	UStaticMesh* Mesh = C->GetStaticMesh();
	C->DestroyComponent();
	PanelMeshes.Add(Name, Mesh);
	return Mesh;
}

void AOTGRuntimeCourse::DrawPlacedLine(const FOTGPlacedLine& L, TArray<UActorComponent*>& Out)
{
	auto OnGround = [this](const FVector2D& P) { return Data->CourseToWorld(FVector(P.X, Data->GroundAt(P.X, P.Y), P.Y)); };
	if (L.Kind == TEXT("fence") && L.Look != TEXT("stone"))
	{
		// sections one after another from each point to the next, each following the ground from its post
		// to the next one's, posts a little into it; the last shortened to fit
		const bool bWood = L.Look == TEXT("wood"), bChain = L.Look == TEXT("chain");
		UStaticMesh* Section = bWood ? LoadObject<UStaticMesh>(nullptr, WoodSection) : PanelMesh(bChain ? TEXT("chain") : TEXT("picket"));
		UStaticMesh* Post = bWood ? LoadObject<UStaticMesh>(nullptr, WoodPost) : PanelMesh(bChain ? TEXT("chainpost") : TEXT("picketpost"));
		if (!Section || !Post) { UE_LOG(LogOTGStructures, Warning, TEXT("Fences: no %s fence in the game"), *L.Look); return; }
		const double Cm = bWood ? WoodCm : bChain ? ChainCm : PicketCm, Sink = bWood ? 6.0 : 3.0;
		TArray<FTransform> Sections, Posts;
		for (int32 k = 0; k + 1 < L.Pts.Num(); k++)
		{
			const FVector2D A = L.Pts[k], B = L.Pts[k + 1];
			const double Len = FVector2D::Distance(A, B) * 100.0;
			if (Len < 10) continue;
			// (the wooden one's sections keep their length and the last is cut short; the others are all
			// stretched or drawn in a little, to fit between the corners)
			const int32 N = bWood ? FMath::Max(1, FMath::CeilToInt(Len / Cm - 0.15)) : FMath::Max(1, FMath::RoundToInt(Len / Cm));
			for (int32 i = 0; i < N; i++)
			{
				const double T0 = bWood ? i * Cm / Len : double(i) / N, T1 = bWood ? FMath::Min(1.0, (i + 1) * Cm / Len) : double(i + 1) / N;
				const FVector P0 = OnGround(FMath::Lerp(A, B, T0)), P1 = OnGround(FMath::Lerp(A, B, T1));
				const double Run = FVector::Dist2D(P0, P1);
				if (Run < 10.0) continue;
				const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(P1.Y - P0.Y, P1.X - P0.X));
				Sections.Add(FTransform(FRotator(FMath::RadiansToDegrees(FMath::Atan2(P1.Z - P0.Z, Run)), Yaw, 0), P0 - FVector(0, 0, Sink), FVector(FVector::Dist(P0, P1) / Cm, 1, 1)));
				if (!bWood) Posts.Add(FTransform(FRotator(0, Yaw, 0), P0 - FVector(0, 0, Sink), FVector::OneVector));
			}
			if (bWood || k + 2 == L.Pts.Num())
			{
				const FVector S = OnGround(A), E = OnGround(B);
				Posts.Add(FTransform(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(E.Y - S.Y, E.X - S.X)), 0), E - FVector(0, 0, Sink), FVector::OneVector));
			}
		}
		// (chain-link's wires go under a pixel wide before long and would only shimmer: its posts and rail go on)
		if (Sections.Num()) Out.Add(Instances(Section, Sections, bChain ? 12000 : 30000, bChain ? 16000 : 45000));
		if (Posts.Num()) Out.Add(Instances(Post, Posts, 30000, 45000));
		return;
	}
	if (L.Kind == TEXT("fence"))
	{
		// a dry stone wall: the game's field stones in courses, each turned and sized a little its own
		// way, flatter ones along the top
		TArray<UStaticMesh*> Rocks;
		for (const TCHAR* Model : { TEXT("river"), TEXT("field") })
			for (const TCHAR* Path : otgkite::RockMeshes(Model))
				if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Path)) Rocks.Add(M);
		if (!Rocks.Num()) Rocks.Add(PanelMesh(TEXT("block")));
		TMap<UStaticMesh*, TArray<FTransform>> By;
		FRandomStream R(int32(GetTypeHash(L.Id)));
		constexpr double StepCm = 36, RowCm = 24, Rows = 4;
		for (int32 k = 0; k + 1 < L.Pts.Num(); k++)
		{
			const FVector2D A = L.Pts[k], B = L.Pts[k + 1];
			const double Len = FVector2D::Distance(A, B) * 100.0;
			const int32 N = FMath::Max(1, FMath::RoundToInt(Len / StepCm));
			for (int32 i = 0; i <= N; i++)
				for (int32 r = 0; r < Rows; r++)
				{
					const bool bCap = r + 1 == Rows;
					const double T = FMath::Clamp((i + (r % 2 ? 0.5 : 0.0)) / N, 0.0, 1.0);
					const FVector P = OnGround(FMath::Lerp(A, B, T)), Dir = Data->CourseToWorld(FVector(B.X, 0, B.Y)) - Data->CourseToWorld(FVector(A.X, 0, A.Y));
					UStaticMesh* Mesh = Rocks[R.RandRange(0, Rocks.Num() - 1)];
					const FBox Bx = Mesh->GetBoundingBox();
					const FVector Sz = Bx.GetSize().ComponentMax(FVector(1.0));
					const FVector Want(StepCm * R.FRandRange(1.25f, 1.6f), (bCap ? 54 : 50 - r * 3) * R.FRandRange(0.92f, 1.1f), (bCap ? 20 : RowCm * 1.45) * R.FRandRange(0.9f, 1.15f));
					const FVector Scale = Want / Sz;
					const FQuat Rot = FRotator(R.FRandRange(-6.f, 6.f), FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)) + R.FRandRange(-9.f, 9.f) + (R.FRand() < 0.5f ? 180.f : 0.f), R.FRandRange(-6.f, 6.f)).Quaternion();
					const FVector C = P + FVector(0, 0, r * RowCm + 6.0);
					By.FindOrAdd(Mesh).Add(FTransform(Rot, C - Rot.RotateVector(Bx.GetCenter() * Scale), Scale));
				}
		}
		for (auto& P : By) Out.Add(Instances(P.Key, P.Value, 40000, 60000));
		return;
	}

	// roads' lines and tracks: meshes in the export's frame, a new one every hundred metres or so (so
	// those behind the camera or far off aren't drawn)
	UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
	if (!Mat) Mat = Load<UMaterialInterface>(TEXT("M_Prop_building"));
	auto Put = [&](otg::FGlbMesh& G, UMaterialInterface* M, bool bColours, bool bShadow) {
		if (!G.Indices.Num() || !M) return;
		UStaticMeshComponent* C = MeshFromGlb(this, G, Data->LevelOrigin, 0, bColours, M);
		C->SetCastShadow(bShadow);
		Parts.Add(C);
		Out.Add(C);
		G = otg::FGlbMesh();
	};
	auto Exp = [this](const FVector2D& P) { return FVector2D(P.X - Data->HeightX0, Data->HeightZ1 - P.Y); };
	// (the ground as it's drawn)
	auto GroundM = [&](const FVector2D& E) { return Props.BuildingGroundAt(E); };
	const FVector Up(0, 1, 0);

	if (L.Kind == TEXT("road"))
	{
		if (!L.bLines || L.Look == TEXT("drive")) return;
		const TArray<FVector2D> Path = L.Path(1.0);
		const FLinearColor White(0.50f, 0.49f, 0.46f), Yellow(0.56f, 0.36f, 0.055f);
		otg::FGlbMesh G;
		FDraw D{ G };
		const double Half = L.HalfWidth();
		auto Side = [&](int32 i) { const FVector2D T = (Exp(Path[FMath::Min(i + 1, Path.Num() - 1)]) - Exp(Path[FMath::Max(i - 1, 0)])).GetSafeNormal(); return FVector2D(-T.Y, T.X); };
		for (int32 i = 0; i + 1 < Path.Num(); i++)
		{
			const FVector2D A = Exp(Path[i]), B = Exp(Path[i + 1]), Sa = Side(i), Sb = Side(i + 1);
			auto Stripe = [&](double Off, double W, const FLinearColor& Col) {
				auto At = [&](const FVector2D& P, const FVector2D& S, double O) { const FVector2D Q = P + S * O; return FVector(Q.X, GroundM(Q) + 0.045, Q.Y); };
				D.Quad(At(A, Sa, Off - W / 2), At(B, Sb, Off - W / 2), At(B, Sb, Off + W / 2), At(A, Sa, Off + W / 2), Up, Tone(Col, 0.82 + 0.2 * Hash01(i, Off, 1)));
			};
			// (a main road: a double yellow line down the middle and a white one along each side; a side
			// street: white dashes, 3 m in every 9)
			if (L.Look == TEXT("main")) { Stripe(-0.11, 0.1, Yellow); Stripe(0.11, 0.1, Yellow); Stripe(-(Half - 0.28), 0.11, White); Stripe(Half - 0.28, 0.11, White); }
			else if (i % 9 < 3) Stripe(0, 0.11, White);
			if (i % 120 == 119) Put(G, Mat, true, false);
		}
		Put(G, Mat, true, false);
		return;
	}

	// a train track: its bed at the height the ball finds it (FOTGPlacedLine::TrackTops), gravel, sloping
	// down to the ground at its sides; a sleeper every 60 cm; the rails on them
	UMaterialInterface* Gravel = Load<UMaterialInterface>(TEXT("M_Prop_path_gravel"));
	const TArray<FVector2D> Coarse = L.Path(FOTGPlacedLine::TrackStepM);
	const TArray<double> Tops = L.TrackTops(Coarse, [this](double X, double Z) { return Data->GroundAt(X, Z); });
	const TArray<FVector2D> Path = L.Path(1.0);
	const int32 N = Path.Num();
	if (N < 2 || Coarse.Num() < 2) return;
	const double Total = L.Length();
	// (course metres up to the export frame's: the drawn ground's own base)
	const double Base = Data->LevelOrigin.Z;
	struct FAt { FVector2D P, S, T; double Top; };
	auto At = [&](double F) {   // (F: 0..1 along it)
		const double U = FMath::Clamp(F, 0.0, 1.0) * (N - 1), V = FMath::Clamp(F, 0.0, 1.0) * (Coarse.Num() - 1);
		const int32 i = FMath::Min(int32(U), N - 2), c = FMath::Min(int32(V), Coarse.Num() - 2);
		FAt O;
		O.P = Exp(FMath::Lerp(Path[i], Path[i + 1], U - i));
		const FVector2D T0 = Exp(Path[i + 1]) - Exp(Path[i]), T1 = i + 2 < N ? Exp(Path[i + 2]) - Exp(Path[i + 1]) : T0;
		O.T = FMath::Lerp(T0.GetSafeNormal(), T1.GetSafeNormal(), U - i).GetSafeNormal();
		O.S = FVector2D(-O.T.Y, O.T.X);
		const FVector2D W = FMath::Lerp(Path[i], Path[i + 1], U - i);
		O.Top = (Data->CourseToWorld(FVector(W.X, FMath::Lerp(Tops[c], Tops[c + 1], V - c), W.Y)).Z - Base) / 100.0;
		return O;
	};
	otg::FGlbMesh Bed, Wood, Steel;
	FDraw Db{ Bed }, Dw{ Wood }, Ds{ Steel };
	auto V3 = [](const FVector2D& P, double H) { return FVector(P.X, H, P.Y); };
	constexpr double Half = FOTGPlacedLine::TrackHalfM, Gauge = FOTGPlacedLine::GaugeM / 2 + 0.035;
	double Slept = 0;
	int32 Sleeper = 0;
	const double Real = [&]() { double R = 0; for (int32 i = 0; i + 1 < N; i++) R += FVector2D::Distance(Path[i], Path[i + 1]); return FMath::Max(R, 0.1); }();
	const FLinearColor Rust(0.085f, 0.052f, 0.036f), Shine(0.30f, 0.30f, 0.31f);
	for (int32 i = 0; i + 1 < N; i++)
	{
		const FAt A = At(double(i) / (N - 1)), B = At(double(i + 1) / (N - 1));
		// the bed's top, and its slopes out to the ground
		Db.Quad(V3(A.P - A.S * Half, A.Top), V3(B.P - B.S * Half, B.Top), V3(B.P + B.S * Half, B.Top), V3(A.P + A.S * Half, A.Top), Up, FLinearColor::White);
		for (double Sd : { -1.0, 1.0 })
		{
			auto Foot = [&](const FAt& Q) {
				const FVector2D E = Q.P + Q.S * (Sd * Half);
				const double Fall = FMath::Max(Q.Top - GroundM(E), 0.0), Go = FMath::Clamp(Fall * 1.5, 0.15, 6.0);
				const FVector2D F = E + Q.S * (Sd * Go);
				return V3(F, FMath::Min(GroundM(F), Q.Top) - 0.12);
			};
			Db.Quad(V3(A.P + A.S * (Sd * Half), A.Top), V3(B.P + B.S * (Sd * Half), B.Top), Foot(B), Foot(A), FVector(A.S.X * Sd, 1, A.S.Y * Sd), FLinearColor::White);
			// a rail: its foot, web and head
			const FVector Ra = V3(A.P + A.S * (Sd * Gauge), A.Top + 0.02), Rb = V3(B.P + B.S * (Sd * Gauge), B.Top + 0.02);
			auto Bar = [&](double Lo, double Hi, double W, const FLinearColor& Col, const FLinearColor& TopCol) {
				const FVector Wa = V3(A.S * W, 0), Wb = V3(B.S * W, 0), L0(0, Lo, 0), H0(0, Hi, 0);
				Ds.Quad(Ra - Wa + H0, Rb - Wb + H0, Rb + Wb + H0, Ra + Wa + H0, Up, TopCol);
				for (double S : { -1.0, 1.0 }) Ds.Quad(Ra + Wa * S + L0, Rb + Wb * S + L0, Rb + Wb * S + H0, Ra + Wa * S + H0, Wa * S, Col);
			};
			Bar(-0.03, 0.02, 0.07, Rust, Rust);
			Bar(0.02, 0.11, 0.011, Rust, Rust);
			Bar(0.11, 0.15, 0.036, Rust, Shine);
			for (int32 End = 0; End < 2; End++)
				if (End ? i + 2 == N : i == 0)
				{
					const FVector C = End ? Rb : Ra, W = V3((End ? B : A).S * 0.036, 0);
					Ds.Quad(C - W - Up * 0.03, C + W - Up * 0.03, C + W + Up * 0.15, C - W + Up * 0.15, V3((End ? B : A).T * (End ? 1.0 : -1.0), 0), Rust);
				}
		}
		if (i == 0 || i + 2 == N)
		{
			// (its ends closed)
			const FAt& E = i == 0 ? A : B;
			const double G = FMath::Min(GroundM(E.P + E.S * Half), GroundM(E.P - E.S * Half)) - 0.12;
			Db.Quad(V3(E.P - E.S * Half, G), V3(E.P + E.S * Half, G), V3(E.P + E.S * Half, E.Top), V3(E.P - E.S * Half, E.Top), V3(E.T * (i == 0 ? -1.0 : 1.0), 0), FLinearColor::White);
		}
		// the sleepers
		for (const double End = Real * (i + 1) / (N - 1); Slept < End; Slept += 0.6, Sleeper++)
		{
			const FAt Q = At(Slept / Real);
			const double Jog = (Hash01(Sleeper, 1, 1) - 0.5) * 0.06;
			const FLinearColor C = Tone(FLinearColor(0.105f, 0.078f, 0.056f), 0.7 + 0.65 * Hash01(Sleeper, 7, 1));
			Dw.Box(V3(Q.P + Q.S * Jog, Q.Top - 0.045), V3(Q.T * 0.115, 0), Up * 0.065, V3(Q.S * 1.28, 0), C);
		}
		if (i % 120 == 119) { Put(Bed, Gravel ? Gravel : Mat, !Gravel, false); Put(Wood, Mat, true, true); Put(Steel, Mat, true, true); }
	}
	Put(Bed, Gravel ? Gravel : Mat, !Gravel, false);
	Put(Wood, Mat, true, true);
	Put(Steel, Mat, true, true);
	UE_LOG(LogOTGStructures, Verbose, TEXT("Train track: %.0f m, %d sleepers"), Total, Sleeper);
}

void AOTGRuntimeCourse::MarkOutline(const TArray<FVector2D>& Pts, bool bClosed)
{
	if (!Data || Pts.Num() < 2) return;
	OutlineAt = FPlatformTime::Seconds();
	if (!OutlineMark)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Sphere || !Mat) return;
		UMaterialInstanceDynamic* Gold = UMaterialInstanceDynamic::Create(Mat, this);
		Gold->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.72f, 0.08f));
		OutlineMark = NewObject<UInstancedStaticMeshComponent>(this);
		OutlineMark->SetStaticMesh(Sphere);
		OutlineMark->SetMaterial(0, Gold);
		OutlineMark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutlineMark->SetCastShadow(false);
		OutlineMark->SetMobility(EComponentMobility::Movable);
		OutlineMark->SetupAttachment(RootComponent);
		OutlineMark->RegisterComponent();
	}
	FString Key;
	for (const FVector2D& P : Pts) Key += FString::Printf(TEXT("%.2f,%.2f;"), P.X, P.Y);
	if (Key != OutlineKey)
	{
		OutlineKey = Key;
		OutlineMark->ClearInstances();
		TArray<FTransform> Beads;
		for (int32 k = 0; k + (bClosed ? 0 : 1) < Pts.Num(); k++)
		{
			const FVector2D A = Pts[k], B = Pts[(k + 1) % Pts.Num()];
			const int32 N = FMath::Clamp(FMath::RoundToInt(FVector2D::Distance(A, B) / 0.7), 1, 400);
			for (int32 j = 0; j <= N && Beads.Num() < 4000; j++)
			{
				const FVector2D P = FMath::Lerp(A, B, double(j) / N);
				Beads.Add(FTransform(FRotator::ZeroRotator, Data->CourseToWorld(FVector(P.X, Data->GroundAt(P.X, P.Y) + 0.15, P.Y)), FVector(0.18)));
			}
		}
		OutlineMark->AddInstances(Beads, false, true);
	}
	if (!OutlineMark->IsVisible()) OutlineMark->SetVisibility(true);
}
