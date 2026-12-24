// See OTGCourseData.h.

#include "Course/OTGCourseData.h"

#include "Physics/OTGPlayCourse.h"

#include "HAL/PlatformProcess.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGCourseData, Log, All);

bool otg::ReadGreyPng(const FString& File, int32 BitDepth, int32& OutW, int32& OutH, TArray64<uint8>& OutRaw)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { UE_LOG(LogOTGCourseData, Error, TEXT("Can't read %s"), *File); return false; }
	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> Png = Module.CreateImageWrapper(EImageFormat::PNG);
	if (!Png.IsValid() || !Png->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Png->GetRaw(ERGBFormat::Gray, BitDepth, OutRaw))
	{
		UE_LOG(LogOTGCourseData, Error, TEXT("Can't decode %s"), *File);
		return false;
	}
	OutW = Png->GetWidth();
	OutH = Png->GetHeight();
	return true;
}

namespace
{
	FVector Point(const TSharedPtr<FJsonObject>& O)
	{
		return O.IsValid() ? FVector(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")), O->GetNumberField(TEXT("z"))) : FVector::ZeroVector;
	}
}

bool UOTGCourseData::LoadFromExport(const FString& Dir, FString* OutError)
{
	auto Fail = [&](const FString& Why) { if (OutError) *OutError = Why; UE_LOG(LogOTGCourseData, Error, TEXT("%s: %s"), *Dir, *Why); return false; };
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(Dir, TEXT("play.json")))) return Fail(TEXT("no play.json (export the course again)"));
	TSharedPtr<FJsonObject> Play;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Play) || !Play.IsValid()) return Fail(TEXT("play.json doesn't read"));

	TreeDesign = FOTGTreeDesign::Load(Dir);
	Structures = StructuresSaved = FOTGStructures::Load(Dir);   // (before the bridges: it takes over the fences they used to have)
	Bridges = FOTGBridgeDesign::Load(Dir);
	CourseId = Play->GetStringField(TEXT("id"));
	CourseName = Play->GetStringField(TEXT("name"));
	Play->TryGetStringField(TEXT("location"), Location);
	Play->TryGetNumberField(TEXT("lat"), Latitude);
	Play->TryGetNumberField(TEXT("lon"), Longitude);
	Play->TryGetNumberField(TEXT("altitudeM"), AltitudeM);
	double Stimp = 10;
	Play->TryGetNumberField(TEXT("defaultStimp"), Stimp);
	DefaultStimp = Stimp;
	const TSharedPtr<FJsonObject>* Mow = nullptr;
	if (Play->TryGetObjectField(TEXT("mowing"), Mow))
	{
		(*Mow)->TryGetStringField(TEXT("fairway"), MowFairway);
		(*Mow)->TryGetStringField(TEXT("green"), MowGreen);
	}
	// (each surface's colours: the aerial photo's own, or the game's palette - the course editor's Course tab)
	const TSharedPtr<FJsonObject>* Col = nullptr;
	if (Play->TryGetObjectField(TEXT("colours"), Col))
	{
		FString V;
		bPhotoFairway = (*Col)->TryGetStringField(TEXT("fairway"), V) && V == TEXT("photo");
		bPhotoGreen = (*Col)->TryGetStringField(TEXT("green"), V) && V == TEXT("photo");
		bPhotoRough = (*Col)->TryGetStringField(TEXT("rough"), V) && V == TEXT("photo");
	}
	// (what the course itself says now, where the game built it: the colours chosen in the editor show
	// even if this export is older than the choice - CourseSources/<id>/<id>.course.json "Surface")
	{
		FString SrcText;
		TSharedPtr<FJsonObject> Src;
		const FString SrcFile = FPaths::Combine(FPlatformProcess::UserDir(), TEXT("OpenTeeGolf"), TEXT("CourseSources"), CourseId, CourseId + TEXT(".course.json"));
		if (!CourseId.IsEmpty() && FFileHelper::LoadFileToString(SrcText, *SrcFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SrcText), Src) && Src.IsValid())
		{
			FString Sf;
			const TSharedPtr<FJsonObject>* SfO = nullptr;
			if (Src->TryGetStringField(TEXT("Surface"), Sf) && Sf == TEXT("photo")) bPhotoFairway = bPhotoGreen = bPhotoRough = true;
			else if (Src->TryGetObjectField(TEXT("Surface"), SfO))
			{
				auto Photo = [&](const TCHAR* K) { FString V; return (*SfO)->TryGetStringField(K, V) && V == TEXT("photo"); };
				bPhotoFairway = Photo(TEXT("fairway")); bPhotoGreen = Photo(TEXT("green")); bPhotoRough = Photo(TEXT("rough"));
			}
			else bPhotoFairway = bPhotoGreen = bPhotoRough = false;
		}
	}

	const TSharedPtr<FJsonObject> B = Play->GetObjectField(TEXT("bounds"));
	MinX = B->GetNumberField(TEXT("minX")); MaxX = B->GetNumberField(TEXT("maxX"));
	MinZ = B->GetNumberField(TEXT("minZ")); MaxZ = B->GetNumberField(TEXT("maxZ"));

	// the heightmap
	const TSharedPtr<FJsonObject> Hm = Play->GetObjectField(TEXT("heightmap"));
	HeightX0 = Hm->GetNumberField(TEXT("x0")); HeightZ1 = Hm->GetNumberField(TEXT("z1"));
	MetresPerSample = Hm->GetNumberField(TEXT("metresPerSample"));
	HeightBase = Hm->GetNumberField(TEXT("heightBaseMetres")); HeightRange = Hm->GetNumberField(TEXT("heightRangeMetres"));
	{
		int32 W = 0, H = 0;
		TArray64<uint8> Raw;
		if (!otg::ReadGreyPng(FPaths::Combine(Dir, Hm->GetStringField(TEXT("file"))), 16, W, H, Raw)) return Fail(TEXT("the heightmap doesn't read"));
		HeightSamples = W;
		Heights.SetNumUninitialized(W * H);
		FMemory::Memcpy(Heights.GetData(), Raw.GetData(), Heights.Num() * sizeof(uint16));
		bBunkersShaped = false;
	}
	// the surfaces
	const TSharedPtr<FJsonObject> Sf = Play->GetObjectField(TEXT("surfaces"));
	SurfaceMinX = Sf->GetNumberField(TEXT("minX")); SurfaceMaxZ = Sf->GetNumberField(TEXT("maxZ")); SurfaceRes = Sf->GetNumberField(TEXT("res"));
	{
		int32 W = 0, H = 0;
		TArray64<uint8> Raw;
		if (!otg::ReadGreyPng(FPaths::Combine(Dir, Sf->GetStringField(TEXT("file"))), 8, W, H, Raw)) return Fail(TEXT("the surfaces don't read"));
		SurfaceW = W; SurfaceH = H;
		Surfaces = TArray<uint8>(Raw.GetData(), static_cast<int32>(Raw.Num()));
	}
	// holes
	Holes.Reset();
	for (const TSharedPtr<FJsonValue>& V : Play->GetArrayField(TEXT("holes")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FOTGHole Hole;
		Hole.Number = O->GetIntegerField(TEXT("number"));
		Hole.Par = O->GetIntegerField(TEXT("par"));
		O->TryGetNumberField(TEXT("index"), Hole.Index);
		double GreenR = 0;
		O->TryGetNumberField(TEXT("greenR"), GreenR);
		Hole.GreenRadius = GreenR;
		for (const auto& T : O->GetObjectField(TEXT("tees"))->Values) if (T.Value->Type == EJson::Object) Hole.Tees.Add(FString(T.Key), Point(T.Value->AsObject()));
		for (const auto& P : O->GetObjectField(TEXT("pins"))->Values) if (P.Value->Type == EJson::Object) Hole.Pins.Add(FString(P.Key), Point(P.Value->AsObject()));
		const TSharedPtr<FJsonObject>* G = nullptr;
		if (O->TryGetObjectField(TEXT("greenCenter"), G)) Hole.GreenCenter = Point(*G);
		for (const TSharedPtr<FJsonValue>& A : O->GetArrayField(TEXT("aims"))) if (A->Type == EJson::Object) Hole.Aims.Add(Point(A->AsObject()));
		for (const TSharedPtr<FJsonValue>& A : O->GetArrayField(TEXT("path"))) if (A->Type == EJson::Object) Hole.Path.Add(Point(A->AsObject()));
		Holes.Add(Hole);
	}
	// trees: [x, z, trunkTop, trunkR, kind, cone, a, b, c]
	Trees.Reset();
	for (const TSharedPtr<FJsonValue>& V : Play->GetArrayField(TEXT("trees")))
	{
		const TArray<TSharedPtr<FJsonValue>>& T = V->AsArray();
		if (T.Num() < 9) continue;
		FOTGTreeShape S;
		S.X = T[0]->AsNumber(); S.Z = T[1]->AsNumber(); S.TrunkTop = T[2]->AsNumber(); S.TrunkR = T[3]->AsNumber();
		S.Kind = T[4]->AsString(); S.bCone = T[5]->AsNumber() != 0;
		S.A = T[6]->AsNumber(); S.B = T[7]->AsNumber(); S.C = T[8]->AsNumber();
		Trees.Add(S);
	}
	Solids.Reset();
	for (const TSharedPtr<FJsonValue>& V : Play->GetArrayField(TEXT("solids")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FOTGSolid S;
		S.Height = O->GetNumberField(TEXT("h"));
		S.Kind = O->GetStringField(TEXT("kind"));
		for (const TSharedPtr<FJsonValue>& P : O->GetArrayField(TEXT("pts"))) { const auto& XZ = P->AsArray(); S.Footprint.Add(FVector2D(XZ[0]->AsNumber(), XZ[1]->AsNumber())); }
		Solids.Add(S);
	}
	Pools.Reset();
	const TArray<TSharedPtr<FJsonValue>>* PoolsJ = nullptr;   // (exports before 2026-12-13 have none)
	if (Play->TryGetArrayField(TEXT("pools"), PoolsJ))
		for (const TSharedPtr<FJsonValue>& V : *PoolsJ)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) continue;
			FOTGPool P;
			O->TryGetStringField(TEXT("src"), P.Src);
			const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
			if (O->TryGetArrayField(TEXT("pts"), Pts))
				for (const TSharedPtr<FJsonValue>& Q : *Pts) { const auto& XZ = Q->AsArray(); if (XZ.Num() >= 2) P.Pts.Add(FVector2D(XZ[0]->AsNumber(), XZ[1]->AsNumber())); }
			if (P.Pts.Num() >= 3) Pools.Add(P);
		}
	DropZones.Reset();
	for (const TSharedPtr<FJsonValue>& V : Play->GetArrayField(TEXT("dropZones")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FOTGDropZone Z;
		Z.Position = Point(O);
		const TArray<TSharedPtr<FJsonValue>>* Box = nullptr;
		if (O->TryGetArrayField(TEXT("bbox"), Box) && Box->Num() == 4)
		{
			Z.bHasBox = true;
			Z.Box = FVector4((*Box)[0]->AsNumber(), (*Box)[1]->AsNumber(), (*Box)[2]->AsNumber(), (*Box)[3]->AsNumber());
		}
		DropZones.Add(Z);
	}
	// the ground as the course designer's Ground tab shaped it (ground_edits.json), on the export's own
	GroundEdits = FOTGGroundEdits::Load(Dir, *this);
	for (auto& P : GroundEdits.Units)
	{
		const int32 Was = Heights[P.Key], Now = FMath::Clamp(Was + P.Value, 0, 65535);
		Heights[P.Key] = uint16(Now);
		P.Value = Now - Was;   // (what it really changed by, at the top or bottom of the height range)
	}
	GroundEditsSaved = GroundEdits;
	// the deep rough as the designer's Deep rough tab painted it (rough_edits.json), on the export's own surfaces
	SurfacesBase = Surfaces;
	RoughEdits = FOTGRoughEdits::Load(Dir, *this);
	for (const auto& P : RoughEdits.Cells) if (Surfaces.IsValidIndex(P.Key)) Surfaces[P.Key] = P.Value;
	RoughEditsSaved = RoughEdits;
	UE_LOG(LogOTGCourseData, Display, TEXT("Course data: %s, %d holes, %d trees, heights %d^2, surfaces %dx%d, %d ground samples shaped, %d surface cells painted"), *CourseName, Holes.Num(), Trees.Num(), HeightSamples, SurfaceW, SurfaceH, GroundEdits.Units.Num(), RoughEdits.Cells.Num());
	return true;
}

int32 UOTGCourseData::ChangeGround(const TMap<int32, int32>& Want, TMap<int32, int32>* Applied)
{
	const int32 Total = Heights.Num();
	int32 Changed = 0;
	for (const auto& P : Want)
	{
		if (P.Key < 0 || P.Key >= Total || !P.Value) continue;
		const int32 Was = Heights[P.Key], Now = FMath::Clamp(Was + P.Value, 0, 65535);
		if (Now == Was) continue;
		Heights[P.Key] = uint16(Now);
		int32& E = GroundEdits.Units.FindOrAdd(P.Key);
		E += Now - Was;
		if (!E) GroundEdits.Units.Remove(P.Key);
		if (Applied) Applied->FindOrAdd(P.Key) += Now - Was;
		Changed++;
	}
	return Changed;
}

void UOTGCourseData::RevertUnsavedGround()
{
	const TMap<int32, int32> Back = GroundEdits.To(GroundEditsSaved);
	if (!Back.Num()) return;
	ChangeGround(Back);
	UE_LOG(LogOTGCourseData, Display, TEXT("Course data: %d ground samples shaped but not saved put back"), Back.Num());
}

int32 UOTGCourseData::PaintSurfaces(const TMap<int32, uint8>& Want, TMap<int32, uint8>* Before)
{
	if (SurfacesBase.Num() != Surfaces.Num()) SurfacesBase = Surfaces;
	int32 Changed = 0;
	for (const auto& P : Want)
	{
		if (!Surfaces.IsValidIndex(P.Key) || Surfaces[P.Key] == P.Value) continue;
		if (Before && !Before->Contains(P.Key)) Before->Add(P.Key, Surfaces[P.Key]);
		Surfaces[P.Key] = P.Value;
		if (SurfacesBase[P.Key] == P.Value) RoughEdits.Cells.Remove(P.Key); else RoughEdits.Cells.Add(P.Key, P.Value);
		Changed++;
	}
	return Changed;
}

TMap<int32, uint8> UOTGCourseData::RoughTo(const FOTGRoughEdits& Edits) const
{
	TMap<int32, uint8> Out;
	for (const auto& P : RoughEdits.Cells)
		if (!Edits.Cells.Contains(P.Key) && SurfacesBase.IsValidIndex(P.Key)) Out.Add(P.Key, SurfacesBase[P.Key]);
	for (const auto& P : Edits.Cells)
		if (Surfaces.IsValidIndex(P.Key) && Surfaces[P.Key] != P.Value) Out.Add(P.Key, P.Value);
	return Out;
}

void UOTGCourseData::RevertUnsavedRough()
{
	const TMap<int32, uint8> Back = RoughTo(RoughEditsSaved);
	if (!Back.Num()) return;
	PaintSurfaces(Back);
	UE_LOG(LogOTGCourseData, Display, TEXT("Course data: %d surface cells painted but not saved put back"), Back.Num());
}

void UOTGCourseData::FillPlayCourse(otg::PlayCourse& Out) const
{
	Out.N = HeightSamples;
	Out.x0 = HeightX0; Out.z1 = HeightZ1; Out.step = MetresPerSample; Out.base = HeightBase; Out.range = HeightRange; Out.normalSpan = NormalSpanM;
	Out.heights.assign(Heights.GetData(), Heights.GetData() + Heights.Num());
	Out.w = SurfaceW; Out.h = SurfaceH; Out.sMinX = SurfaceMinX; Out.sMaxZ = SurfaceMaxZ; Out.res = SurfaceRes;
	Out.surfaces.assign(Surfaces.GetData(), Surfaces.GetData() + Surfaces.Num());
	Out.minX = MinX; Out.maxX = MaxX; Out.minZ = MinZ; Out.maxZ = MaxZ;
	FillBridges(Out);
	FillStructures(Out);
}

void UOTGCourseData::FillStructures(otg::PlayCourse& Out) const
{
	using otg::Surface;
	for (const FOTGPlacedLine& L : Structures.Lines)
	{
		if (L.Kind != TEXT("road") || Out.surfaces.empty() || Out.res <= 0) continue;
		// (asphalt, as a cart path: over the grass and sand it crosses, not over a green, a tee, water or
		// what's out of bounds)
		const TArray<FVector2D> P = L.Path();
		const double H = L.HalfWidth();
		for (int32 i = 0; i + 1 < P.Num(); i++)
		{
			const FVector2D A = P[i], B = P[i + 1], D = B - A;
			const double L2 = FMath::Max(D.SizeSquared(), 1e-9);
			const int32 I0 = FMath::Max(0, FMath::FloorToInt32((FMath::Min(A.X, B.X) - H - Out.sMinX) / Out.res)), I1 = FMath::Min(Out.w - 1, FMath::FloorToInt32((FMath::Max(A.X, B.X) + H - Out.sMinX) / Out.res));
			const int32 J0 = FMath::Max(0, FMath::FloorToInt32((Out.sMaxZ - FMath::Max(A.Y, B.Y) - H) / Out.res)), J1 = FMath::Min(Out.h - 1, FMath::FloorToInt32((Out.sMaxZ - FMath::Min(A.Y, B.Y) + H) / Out.res));
			for (int32 j = J0; j <= J1; j++)
				for (int32 q = I0; q <= I1; q++)
				{
					uint8_t& C = Out.surfaces[size_t(j) * Out.w + q];
					const Surface S = Surface(C);
					if (S == Surface::Path || S == Surface::Green || S == Surface::Tee || S == Surface::Water || S == Surface::Oob || S == Surface::None) continue;
					const FVector2D Q(Out.sMinX + (q + 0.5) * Out.res, Out.sMaxZ - (j + 0.5) * Out.res);
					if (FVector2D::DistSquared(Q, A + D * FMath::Clamp(FVector2D::DotProduct(Q - A, D) / L2, 0.0, 1.0)) <= H * H) C = uint8_t(Surface::Path);
				}
		}
	}
}

void UOTGCourseData::FillBridges(otg::PlayCourse& Out) const
{
	Out.decks.clear();
	for (const FOTGBridge& B : Bridges.Bridges)
	{
		otg::PlayCourse::Deck D;
		D.ax = B.AX; D.az = B.AZ; D.ay = B.AY;
		D.bx = B.BX; D.bz = B.BZ; D.by = B.BY;
		D.halfW = B.HalfReach();
		D.rise = B.bArch ? B.Rise : 0.0;
		Out.decks.push_back(D);
	}
	// (the train tracks' beds the same way, a few metres at a time, a little past each end so a bend has no gaps)
	for (const FOTGPlacedLine& L : Structures.Lines)
	{
		if (L.Kind != TEXT("track")) continue;
		const TArray<FVector2D> P = L.Path(FOTGPlacedLine::TrackStepM);
		const TArray<double> Top = L.TrackTops(P, [this](double X, double Z) { return GroundAt(X, Z); });
		for (int32 i = 0; i + 1 < P.Num(); i++)
		{
			otg::PlayCourse::Deck D;
			D.ax = P[i].X; D.az = P[i].Y; D.ay = Top[i];
			D.bx = P[i + 1].X; D.bz = P[i + 1].Y; D.by = Top[i + 1];
			D.halfW = FOTGPlacedLine::TrackHalfM;
			D.rise = 0;
			Out.decks.push_back(D);
		}
	}
}

void UOTGCourseData::FillTrees(otg::PlayTrees& Out) const
{
	Out.all.clear();
	Out.all.reserve(Trees.Num());
	// (as the tree designer has them: the drawn trees go the same way - AOTGRuntimeCourse::BuildTrees)
	ForEachDesignedTree([&](int32 Src, double X, double Z, double Ground, float Scale, const FOTGTreeEdit* E) {
		const FOTGTreeShape S = Src >= 0 ? Trees[Src] : AddedShape(*E);
		const double G0 = Src >= 0 ? GroundAt(S.X, S.Z) : 0.0;
		// (heights above the tree's own ground, scaled, onto the ground where it stands)
		auto Up = [&](double Y) { return Ground + (Y - G0) * Scale; };
		otg::Tree T;
		T.x = X; T.z = Z; T.trunkTop = Up(S.TrunkTop); T.trunkR = S.TrunkR * Scale; T.kind = TCHAR_TO_UTF8(*(E && !E->Kind.IsEmpty() ? E->Kind : S.Kind));
		T.cone = S.bCone;
		if (S.bCone) { T.coneBase = Up(S.A); T.coneH = S.B * Scale; T.coneR = S.C * Scale; }
		else { T.cy = Up(S.A); T.rh = S.B * Scale; T.rv = S.C * Scale; }
		Out.all.push_back(T);
	});
	Out.Build();
}

double UOTGCourseData::GroundAt(double X, double Z) const
{
	const int32 N = HeightSamples;
	if (N < 2 || Heights.Num() < N * N) return 0;
	const double U = FMath::Clamp((X - HeightX0) / MetresPerSample, 0.0, N - 1.001), V = FMath::Clamp((HeightZ1 - Z) / MetresPerSample, 0.0, N - 1.001);
	const int32 I = FMath::FloorToInt32(U), J = FMath::FloorToInt32(V);
	const double FU = U - I, FV = V - J;
	auto H = [&](int32 A, int32 B) { return double(Heights[B * N + A]); };
	const double Raw = FMath::Lerp(FMath::Lerp(H(I, J), H(I + 1, J), FU), FMath::Lerp(H(I, J + 1), H(I + 1, J + 1), FU), FV);
	return HeightBase + Raw * HeightRange / 65535.0;
}

uint8 UOTGCourseData::SurfaceCodeAt(double X, double Z) const
{
	const int32 I = FMath::FloorToInt32((X - SurfaceMinX) / SurfaceRes), J = FMath::FloorToInt32((SurfaceMaxZ - Z) / SurfaceRes);
	if (I < 0 || J < 0 || I >= SurfaceW || J >= SurfaceH || !Surfaces.Num()) return 0;
	return Surfaces[J * SurfaceW + I];
}

FOTGTreeShape UOTGCourseData::AddedShape(const FOTGTreeEdit& E)
{
	// (heights above its foot, as the export's shapes are above the tree's own ground: a trunk to a
	// third of the way up and a crown over it - a cone for a conifer, an ellipsoid for the rest)
	const float H = FMath::Clamp(E.Height * E.Size, 1.f, 60.f);
	FOTGTreeShape S;
	S.X = float(E.X); S.Z = float(E.Z); S.Kind = E.Kind;
	S.TrunkR = FMath::Clamp(H * 0.018f, 0.08f, 0.5f);
	if (FOTGTreeDesign::IsConifer(E.Kind)) { S.bCone = true; S.TrunkTop = H * 0.2f; S.A = H * 0.15f; S.B = H * 0.85f; S.C = H * 0.2f; }
	else { S.bCone = false; S.TrunkTop = H * 0.4f; S.A = H * 0.62f; S.B = H * 0.3f; S.C = H * 0.36f; }
	return S;
}

uint32 UOTGCourseData::TreesStand() const
{
	uint32 H = 0;
	ForEachDesignedTree([&](int32, double X, double Z, double, float, const FOTGTreeEdit*) { H = HashCombine(H, GetTypeHash(FVector2f(float(X), float(Z)))); });
	return H;
}

void UOTGCourseData::ForEachDesignedTree(TFunctionRef<void(int32, double, double, double, float, const FOTGTreeEdit*)> Fn) const
{
	// (never on water, sand, a path or the mown grass: on the rough, the tall grass, in the woods)
	auto Free = [this](double X, double Z) {
		using S = otg::Surface;
		const S Sf = S(SurfaceCodeAt(X, Z));
		return Sf != S::Water && Sf != S::Green && Sf != S::Fringe && Sf != S::Fairway && Sf != S::Tee && Sf != S::FirstCut && Sf != S::Path && Sf != S::Sand;
	};
	// (never in a building or hard against its walls either: the map's trees and the photo's stand
	// where a roof hides the ground, and grew out through it - the buildings' footprints on an 8 m
	// grid, each cell the footprints near it)
	constexpr double WallClear = 2.5, Cell = 8.0;
	TMultiMap<FIntPoint, int32> NearSolid;
	// (the player's own buildings, roads and train tracks the same: after the map's)
	TArray<TArray<FVector2D>> Placed;
	Structures.NoTrees(Placed);
	auto WallsOf = [&](int32 s) -> const TArray<FVector2D>& { return s < Solids.Num() ? Solids[s].Footprint : Placed[s - Solids.Num()]; };
	for (int32 s = 0; s < Solids.Num() + Placed.Num(); s++)
	{
		if (WallsOf(s).Num() < 3 || (s < Solids.Num() && SolidGone(Solids[s]))) continue;
		const FBox2D B = FBox2D(WallsOf(s)).ExpandBy(WallClear);
		for (int32 j = FMath::FloorToInt32(B.Min.Y / Cell); j <= FMath::FloorToInt32(B.Max.Y / Cell); j++)
			for (int32 i = FMath::FloorToInt32(B.Min.X / Cell); i <= FMath::FloorToInt32(B.Max.X / Cell); i++)
				NearSolid.Add(FIntPoint(i, j), s);
	}
	auto InBuilding = [&](double X, double Z) {
		if (!NearSolid.Num()) return false;
		const FVector2D P(X, Z);
		for (auto It = NearSolid.CreateConstKeyIterator(FIntPoint(FMath::FloorToInt32(X / Cell), FMath::FloorToInt32(Z / Cell))); It; ++It)
		{
			const TArray<FVector2D>& Pts = WallsOf(It.Value());
			bool bIn = false;
			for (int32 a = 0, b = Pts.Num() - 1; a < Pts.Num(); b = a++)
			{
				const FVector2D& A = Pts[a]; const FVector2D& Bp = Pts[b];
				if ((A.Y > Z) != (Bp.Y > Z) && X < (Bp.X - A.X) * (Z - A.Y) / (Bp.Y - A.Y) + A.X) bIn = !bIn;
				if (FVector2D::DistSquared(P, FMath::ClosestPointOnSegment2D(P, A, Bp)) < WallClear * WallClear) return true;
			}
			if (bIn) return true;
		}
		return false;
	};
	const TArray<FOTGForest>& Forests = TreeDesign.Forests;
	// (where the trees in each forest to be planted out stand, a 4 m grid of them: the planting keeps
	// clear of them)
	TArray<TMultiMap<FIntPoint, FVector2D>> InForest;
	InForest.SetNum(Forests.Num());
	FOTGTreeEdit Own;   // (a tree's edit as its forest has it: its species and model from the preset)
	auto Emit = [&](int32 Src, double X, double Z, float Scale, const FOTGTreeEdit* E, const FOTGForest* F) {
		if (F)
		{
			const int32 Fi = int32(F - Forests.GetData());
			InForest[Fi].Add(FIntPoint(FMath::FloorToInt32(X / 4), FMath::FloorToInt32(Z / 4)), FVector2D(X, Z));
			if (const FOTGForestSpecies* Sp = F->Preset.PickAt(X, Z))
			{
				// (the forest's species and model, unless the tree was given its own in the designer)
				Own = E ? *E : FOTGTreeEdit();
				Own.X = X; Own.Z = Z;
				if (Own.Kind.IsEmpty()) Own.Kind = Sp->Kind;
				if (Own.Model.IsEmpty() && Sp->Model != TEXT("auto")) Own.Model = Sp->Model;
				Fn(Src, X, Z, GroundAt(X, Z), Scale * (E ? E->Size : 1.f), &Own);
				return;
			}
		}
		Fn(Src, X, Z, GroundAt(X, Z), Scale * (E ? E->Size : 1.f), E);
	};
	for (int32 i = 0; i < Trees.Num(); i++)
	{
		const FOTGTreeShape& S = Trees[i];
		const FOTGForest* F = Forests.Num() ? TreeDesign.ForestAt(S.X, S.Z) : nullptr;
		const int32 N = TreeDesign.Copies(S.Kind, S.X, S.Z, F ? F->Amount : 1.f);
		const float Size = TreeDesign.SizeOf(S.Kind) * (F ? F->Size : 1.f);
		// (each one as it was picked and changed, if it was: taken out, or a size of its own)
		auto One = [&](double X, double Z, float Scale) {
			const FOTGTreeEdit* E = TreeDesign.Trees.Num() ? TreeDesign.TreeEditAt(X, Z) : nullptr;
			if (E && E->bRemoved) return;
			if (!(E && E->bAdded) && InBuilding(X, Z)) return;
			Emit(i, X, Z, Scale, E, F);
		};
		if (N >= 1) One(S.X, S.Z, Size);
		// (more: grown round it, off the mown grass, sand, paths and water, a little smaller or larger)
		const double R = S.bCone ? S.C : S.B;
		for (int32 k = 1; k < N; k++)
		{
			const FVector2D P = FOTGTreeDesign::CopyAt(S.X, S.Z, k, R * Size);
			if (!Free(P.X, P.Y)) continue;
			One(P.X, P.Y, Size * float(0.8 + 0.35 * FOTGTreeDesign::Hash01(P.X, P.Y, 5)));
		}
	}
	// the forests planted out to their preset's spacing (x their amount) where they have fewer: on a
	// jittered grid, clear of the trees there, each from the preset (Src -1, as an added tree - its
	// own edit if it was picked since)
	constexpr int32 MaxPlanted = 30000;
	int32 Planted = 0;
	for (int32 f = 0; f < Forests.Num() && Planted < MaxPlanted; f++)
	{
		const FOTGForest& F = Forests[f];
		if (!F.bFill || !F.Preset.IsSet() || F.Amount <= 0) continue;
		const double Spacing = 100.0 / FMath::Sqrt(FMath::Max(1.0, double(F.Preset.PerHa) * F.Amount));
		const FBox2D B = F.Bounds();
		const double Clear = Spacing * 0.7;
		for (double Z = B.Min.Y + Spacing * 0.5; Z < B.Max.Y && Planted < MaxPlanted; Z += Spacing)
			for (double X = B.Min.X + Spacing * 0.5; X < B.Max.X && Planted < MaxPlanted; X += Spacing)
			{
				const double PX = X + (FOTGTreeDesign::Hash01(X, Z, 41) - 0.5) * Spacing * 0.8, PZ = Z + (FOTGTreeDesign::Hash01(X, Z, 43) - 0.5) * Spacing * 0.8;
				if (TreeDesign.ForestAt(PX, PZ) != &F || !Free(PX, PZ) || InBuilding(PX, PZ)) continue;
				bool bNear = false;
				const FIntPoint C(FMath::FloorToInt32(PX / 4), FMath::FloorToInt32(PZ / 4));
				const int32 Reach = FMath::CeilToInt32(Clear / 4);
				for (int32 dz = -Reach; dz <= Reach && !bNear; dz++)
					for (int32 dx = -Reach; dx <= Reach && !bNear; dx++)
						for (auto It = InForest[f].CreateConstKeyIterator(C + FIntPoint(dx, dz)); It; ++It)
							if (FVector2D::DistSquared(It.Value(), FVector2D(PX, PZ)) < Clear * Clear) { bNear = true; break; }
				if (bNear) continue;
				const FOTGForestSpecies* Sp = F.Preset.PickAt(PX, PZ);
				if (!Sp) continue;
				const FOTGTreeEdit* E = TreeDesign.Trees.Num() ? TreeDesign.TreeEditAt(PX, PZ) : nullptr;
				if (E && E->bRemoved) continue;
				FOTGTreeEdit Plant = E ? *E : FOTGTreeEdit();
				Plant.X = PX; Plant.Z = PZ;
				if (Plant.Kind.IsEmpty()) Plant.Kind = Sp->Kind;
				if (Plant.Model.IsEmpty() && Sp->Model != TEXT("auto")) Plant.Model = Sp->Model;
				if (!E || !E->bAdded) Plant.Height = F.Preset.HeightAt(PX, PZ);
				Plant.Size = (E ? E->Size : 1.f) * F.Size * TreeDesign.SizeOf(Plant.Kind);
				Fn(-1, PX, PZ, GroundAt(PX, PZ), 1.f, &Plant);
				Planted++;
			}
	}
	for (const FOTGTreeEdit& E : TreeDesign.Trees)
		if (E.bAdded && !E.bRemoved) Fn(-1, E.X, E.Z, GroundAt(E.X, E.Z), 1.f, &E);
}

FVector UOTGCourseData::CourseToWorld(const FVector& P) const
{
	return LevelOrigin + FVector((P.X - HeightX0) * 100.0, (HeightZ1 - P.Z) * 100.0, (P.Y - HeightBase) * 100.0);
}

FVector UOTGCourseData::WorldToCourse(const FVector& W) const
{
	const FVector L = W - LevelOrigin;
	return FVector(HeightX0 + L.X / 100.0, HeightBase + L.Z / 100.0, HeightZ1 - L.Y / 100.0);
}
