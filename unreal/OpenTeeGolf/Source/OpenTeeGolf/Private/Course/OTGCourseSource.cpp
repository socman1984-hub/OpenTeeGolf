#include "Course/OTGCourseSource.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/Base64.h"
#include "Misc/DateTime.h"

namespace
{
	const TArray<FString> FeatureKinds = { TEXT("green"), TEXT("fairway"), TEXT("bunker"), TEXT("tee"), TEXT("water") };

	double R2(double V) { return FMath::RoundToDouble(V * 100) / 100; }
	double R3(double V) { return FMath::RoundToDouble(V * 1000) / 1000; }

	bool ReadXZ(const TSharedPtr<FJsonObject>& O, FVector2D& Out)
	{
		double X, Z;
		if (!O.IsValid() || !O->TryGetNumberField(TEXT("x"), X) || !O->TryGetNumberField(TEXT("z"), Z)) return false;
		Out = FVector2D(X, Z);
		return true;
	}
	// [[x, z], ...]
	TArray<FVector2D> ReadPairs(const TArray<TSharedPtr<FJsonValue>>* A)
	{
		TArray<FVector2D> Out;
		if (!A) return Out;
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if (V.IsValid() && V->TryGetArray(P) && P->Num() >= 2) Out.Emplace((*P)[0]->AsNumber(), (*P)[1]->AsNumber());
		}
		return Out;
	}
	TArray<TSharedPtr<FJsonValue>> WritePairs(const TArray<FVector2D>& Pts)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FVector2D& P : Pts) Out.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(R2(P.X)), MakeShared<FJsonValueNumber>(R2(P.Y)) }));
		return Out;
	}
	double PathLen(const TArray<FVector2D>& Pts)
	{
		double L = 0;
		for (int32 i = 1; i < Pts.Num(); i++) L += FVector2D::Distance(Pts[i - 1], Pts[i]);
		return L;
	}

	// ---- ponds and their penalty areas (SyncPonds)
	double PondArea(const TArray<FVector2D>& P)
	{
		double A = 0;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++) A += P[j].X * P[i].Y - P[i].X * P[j].Y;
		return FMath::Abs(A) / 2;
	}
	FVector2D PondMean(const TArray<FVector2D>& P)
	{
		FVector2D S = FVector2D::ZeroVector;
		for (const FVector2D& Q : P) S += Q;
		return P.Num() ? S / P.Num() : S;
	}
	bool PondInside(const TArray<FVector2D>& P, const FVector2D& Q)
	{
		bool bIn = false;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
			if ((P[i].Y > Q.Y) != (P[j].Y > Q.Y) && Q.X < (P[j].X - P[i].X) * (Q.Y - P[i].Y) / (P[j].Y - P[i].Y) + P[i].X) bIn = !bIn;
		return bIn;
	}
	bool PondSame(const TArray<FVector2D>& A, const TArray<FVector2D>& B)
	{
		if (A.Num() != B.Num()) return false;
		for (int32 k = 0; k < A.Num(); k++) if (FVector2D::Distance(A[k], B[k]) > 0.05) return false;
		return true;
	}
	bool IsPondShape(const FOTGSourceShape& S) { return S.Kind == TEXT("water") && !S.bInner && S.Pts.Num() >= 3; }
	bool IsPondPenalty(const FOTGSourceShape& S) { return S.Kind == TEXT("penalty") && !S.bInnerOOB && S.Pts.Num() >= 3; }
	// (the builder's: a pond's penalty area is its outline, from 60 square metres - lib/builder.js)
	constexpr double PondPenaltyM2 = 60;
	int32 NewPondUid() { static int32 N = 0; return ++N; }
}

const TArray<FString>& FOTGCourseSource::TeesOrder()
{
	static const TArray<FString> T = { TEXT("Black"), TEXT("Blue"), TEXT("White"), TEXT("Green"), TEXT("Yellow"), TEXT("Red"), TEXT("Junior"), TEXT("Par3") };
	return T;
}

const TArray<FString>& FOTGCourseSource::MowPatterns()
{
	static const TArray<FString> M = { TEXT("none"), TEXT("stripes"), TEXT("diagonal"), TEXT("checker"), TEXT("diamond") };
	return M;
}

FString FOTGCourseSource::MowLabel(const FString& Id)
{
	if (Id == TEXT("stripes")) return TEXT("Straight stripes");
	if (Id == TEXT("diagonal")) return TEXT("Diagonal stripes");
	if (Id == TEXT("checker")) return TEXT("Checkerboard");
	if (Id == TEXT("diamond")) return TEXT("Diamonds");
	return TEXT("None (plain)");
}

const TArray<FOTGCourseSource::FPlant>& FOTGCourseSource::Plants()
{
	static const TArray<FPlant> P = {
		{ TEXT("boxwood"), TEXT("Boxwood"), TEXT("Shrubs") }, { TEXT("hedge"), TEXT("Clubhouse hedge"), TEXT("Shrubs") }, { TEXT("azalea"), TEXT("Azalea"), TEXT("Shrubs") },
		{ TEXT("rhododendron"), TEXT("Rhododendron"), TEXT("Shrubs") }, { TEXT("holly"), TEXT("Holly shrub"), TEXT("Shrubs") },
		{ TEXT("bedred"), TEXT("Red flower beds"), TEXT("Flower beds") }, { TEXT("bedyellow"), TEXT("Yellow flower beds"), TEXT("Flower beds") },
		{ TEXT("bedpurple"), TEXT("Purple flower beds"), TEXT("Flower beds") }, { TEXT("bedwhite"), TEXT("White and pink flower beds"), TEXT("Flower beds") },
		{ TEXT("fountaingrass"), TEXT("Fountain grass"), TEXT("Ornamental grasses") }, { TEXT("pampas"), TEXT("Pampas grass"), TEXT("Ornamental grasses") },
		{ TEXT("muhly"), TEXT("Pink muhly grass"), TEXT("Ornamental grasses") }, { TEXT("fern"), TEXT("Fern"), TEXT("Under the trees") },
		{ TEXT("palmetto"), TEXT("Saw palmetto"), TEXT("Under the trees") }, { TEXT("sagebrush"), TEXT("Sagebrush"), TEXT("Desert plants") },
		{ TEXT("creosote"), TEXT("Creosote bush"), TEXT("Desert plants") }, { TEXT("yucca"), TEXT("Yucca"), TEXT("Desert plants") },
		{ TEXT("pricklypear"), TEXT("Prickly pear"), TEXT("Desert plants") },
	};
	return P;
}

const TArray<FString>& FOTGCourseSource::Species()
{
	static const TArray<FString> S = { TEXT("oak"), TEXT("maple"), TEXT("redmaple"), TEXT("tuliptree"), TEXT("beech"), TEXT("elm"), TEXT("dogwood"), TEXT("crapemyrtle"),
		TEXT("holly"), TEXT("ash"), TEXT("birch"), TEXT("aspen"), TEXT("poplar"), TEXT("willow"), TEXT("pine"), TEXT("loblolly"), TEXT("redcedar"), TEXT("douglasfir"),
		TEXT("ponderosa"), TEXT("spruce"), TEXT("hemlock"), TEXT("juniper"), TEXT("palm"), TEXT("liveoak"), TEXT("magnolia"), TEXT("sycamore"), TEXT("cypress"),
		TEXT("baldcypress"), TEXT("olive"), TEXT("mesquite"), TEXT("paloverde"), TEXT("saguaro") };
	return S;
}

const TArray<FString>& FOTGCourseSource::Mixes()
{
	static const TArray<FString> M = { TEXT("auto"), TEXT("broadleaf"), TEXT("conifer"), TEXT("desert"), TEXT("ornamental") };
	return M;
}

FString FOTGCourseSource::MixLabel(const FString& Id)
{
	if (Id == TEXT("auto")) return TEXT("Automatic (from the photo)");
	if (Id == TEXT("broadleaf")) return TEXT("Mixed broadleaf");
	if (Id == TEXT("conifer")) return TEXT("Mixed conifers");
	if (Id == TEXT("desert")) return TEXT("Desert mix");
	if (Id == TEXT("ornamental")) return TEXT("Ornamental mix");
	return Id;
}

const TArray<FString>& FOTGCourseSource::PinDays()
{
	static const TArray<FString> D = { TEXT("Thursday"), TEXT("Friday"), TEXT("Saturday"), TEXT("Sunday") };
	return D;
}

bool FOTGCourseSource::Load(const FString& InId, const TSharedPtr<FJsonObject>& Course, const TSharedPtr<FJsonObject>& Real, FString* Why)
{
	auto Fail = [Why](const TCHAR* W) { if (Why) *Why = W; return false; };
	const TArray<TSharedPtr<FJsonValue>>* HoleList = nullptr;
	if (!Course.IsValid() || !Course->TryGetArrayField(TEXT("Holes"), HoleList)) return Fail(TEXT("not a course file (no Holes)"));
	*this = FOTGCourseSource();
	Id = InId;
	CourseJson = Course;
	RealJson = Real;
	Course->TryGetStringField(TEXT("CourseName"), Name);
	Course->TryGetStringField(TEXT("Location"), Location);
	if (!Course->TryGetNumberField(TEXT("DefaultStimp"), Stimp) || Stimp <= 0) Stimp = 10;

	// ---- the course's looks (mowing.js courseSurface, courseMowing, courseGrass; coursePlants)
	FString Sf;
	const TSharedPtr<FJsonObject>* SfO = nullptr;
	if (Course->TryGetStringField(TEXT("Surface"), Sf) && Sf == TEXT("photo")) bPhotoFairway = bPhotoGreen = bPhotoRough = true;
	else if (Course->TryGetObjectField(TEXT("Surface"), SfO))
	{
		auto Photo = [&](const TCHAR* K) { FString V; return (*SfO)->TryGetStringField(K, V) && V == TEXT("photo"); };
		bPhotoFairway = Photo(TEXT("fairway")); bPhotoGreen = Photo(TEXT("green")); bPhotoRough = Photo(TEXT("rough"));
	}
	const TArray<TSharedPtr<FJsonValue>>* Ps = nullptr;
	if (Course->TryGetArrayField(TEXT("PhotoShift"), Ps) && Ps->Num() == 2)
	{
		const double SX = (*Ps)[0]->AsNumber(), SZ = (*Ps)[1]->AsNumber();
		if (FMath::IsFinite(SX) && FMath::IsFinite(SZ) && FMath::Abs(SX) < 200 && FMath::Abs(SZ) < 200) PhotoShift = FVector2D(SX, SZ);
	}
	const TSharedPtr<FJsonObject>* Mow = nullptr;
	if (Course->TryGetObjectField(TEXT("Mowing"), Mow))
	{
		FString V;
		if ((*Mow)->TryGetStringField(TEXT("fairway"), V) && MowPatterns().Contains(V)) MowFairway = V;
		if ((*Mow)->TryGetStringField(TEXT("green"), V) && MowPatterns().Contains(V)) MowGreen = V;
	}
	const TSharedPtr<FJsonObject>* Gr = nullptr;
	if (Course->TryGetObjectField(TEXT("Grass"), Gr))
	{
		auto Scale = [&](const TCHAR* Key, const TCHAR* Preset, float Lo, float Hi, TMap<FString, float> Presets, float& Out) {
			double V;
			FString P;
			if ((*Gr)->TryGetNumberField(Key, V) && FMath::IsFinite(V)) Out = FMath::Clamp(float(V), Lo, Hi);
			else if ((*Gr)->TryGetStringField(Preset, P) && Presets.Contains(P)) Out = Presets[P];
		};
		Scale(TEXT("roughScale"), TEXT("rough"), 0.3f, 1.6f, { { TEXT("short"), 0.55f }, { TEXT("medium"), 0.8f }, { TEXT("long"), 1.1f } }, RoughScale);
		Scale(TEXT("nativeScale"), TEXT("native"), 0.4f, 1.8f, { { TEXT("short"), 0.7f }, { TEXT("medium"), 1.f }, { TEXT("tall"), 1.3f } }, NativeScale);
	}
	const TArray<TSharedPtr<FJsonValue>>* Off = nullptr;
	if (Course->TryGetArrayField(TEXT("TreesOff"), Off)) for (const TSharedPtr<FJsonValue>& V : *Off) TreesOff.Add(V->AsString());
	const TSharedPtr<FJsonObject>* Pl = nullptr;
	if (Course->TryGetObjectField(TEXT("Plants"), Pl))
	{
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if ((*Pl)->TryGetArrayField(TEXT("off"), L)) for (const TSharedPtr<FJsonValue>& V : *L) PlantsOff.Add(V->AsString());
		if ((*Pl)->TryGetArrayField(TEXT("extra"), L)) for (const TSharedPtr<FJsonValue>& V : *L) PlantsExtra.Add(V->AsString());
		double A;
		if ((*Pl)->TryGetNumberField(TEXT("amount"), A) && FMath::IsFinite(A)) PlantAmount = FMath::Clamp(float(A), 0.f, 2.f);
	}

	// ---- holes (editor.js load(): tees, aim points, the green's centre, pins)
	for (const TSharedPtr<FJsonValue>& HV : *HoleList)
	{
		const TSharedPtr<FJsonObject> H = HV.IsValid() ? HV->AsObject() : nullptr;
		if (!H.IsValid()) continue;
		FOTGSourceHole Ho;
		Ho.Number = H->GetIntegerField(TEXT("HoleNumber"));
		Ho.Par = H->GetIntegerField(TEXT("Par"));
		H->TryGetNumberField(TEXT("Index"), Ho.Index);
		bool bGreen = false;
		TArray<FVector2D> Aims; Aims.SetNum(2);
		TArray<bool> HasAim = { false, false };
		const TArray<TSharedPtr<FJsonValue>>* Tees = nullptr;
		if (H->TryGetArrayField(TEXT("Tees"), Tees))
			for (const TSharedPtr<FJsonValue>& TV : *Tees)
			{
				const TSharedPtr<FJsonObject> T = TV->AsObject();
				FVector2D P;
				const TSharedPtr<FJsonObject>* Pos = nullptr;
				if (!T.IsValid() || !T->TryGetObjectField(TEXT("Position"), Pos) || !ReadXZ(*Pos, P)) continue;
				const FString Type = T->GetStringField(TEXT("TeeType"));
				if (Type.StartsWith(TEXT("AimPoint"))) { const int32 K = FCString::Atoi(*Type.Mid(8)) - 1; if (K == 0 || K == 1) { Aims[K] = P; HasAim[K] = true; } }
				else if (Type == TEXT("GreenCenterPoint")) { Ho.Green = P; bGreen = true; }
				else Ho.Tees.Add(Type, P);
			}
		for (int32 k = 0; k < 2; k++) if (HasAim[k]) Ho.Aims.Add(Aims[k]);
		const TArray<TSharedPtr<FJsonValue>>* Pins = nullptr;
		if (H->TryGetArrayField(TEXT("Pins"), Pins))
			for (const TSharedPtr<FJsonValue>& PV : *Pins)
			{
				const TSharedPtr<FJsonObject> Pn = PV->AsObject();
				FVector2D P;
				const TSharedPtr<FJsonObject>* Pos = nullptr;
				if (Pn.IsValid() && Pn->TryGetObjectField(TEXT("Position"), Pos) && ReadXZ(*Pos, P)) Ho.Pins.Add(Pn->GetStringField(TEXT("Day")), P);
			}
		if (!bGreen && Ho.Pins.Num())
		{
			FVector2D S = FVector2D::ZeroVector;
			for (const auto& P : Ho.Pins) S += P.Value;
			Ho.Green = S / Ho.Pins.Num();
		}
		Holes.Add(MoveTemp(Ho));
	}

	// ---- the mapped shapes, then tree areas, penalty areas, the boundary (in the editor's order)
	const TSharedPtr<FJsonObject>* Features = nullptr;
	if (Real.IsValid() && Real->TryGetObjectField(TEXT("features"), Features))
		for (const auto& KV : (*Features)->Values)
		{
			const FString Key(KV.Key);
			if (Key == TEXT("cartpath") || Key == TEXT("parking")) { AddMapped(Key, KV.Value); continue; }
			if (!FeatureKinds.Contains(Key)) { Passthrough.Add(Key, KV.Value); continue; }
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (!KV.Value->TryGetArray(List)) continue;
			for (const TSharedPtr<FJsonValue>& FV : *List)
			{
				const TSharedPtr<FJsonObject> F = FV->AsObject();
				if (!F.IsValid()) continue;
				FOTGSourceShape S;
				S.Kind = Key;
				const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
				F->TryGetArrayField(TEXT("pts"), Pts);
				S.Pts = ReadPairs(Pts);
				F->TryGetBoolField(TEXT("hole"), S.bInner);
				F->TryGetBoolField(TEXT("flow"), S.bFlow);
				F->TryGetBoolField(TEXT("banks"), S.bBanks);
				if (const TSharedPtr<FJsonValue> Fit = F->TryGetField(TEXT("fit")))
					S.Fit = Fit->Type == EJson::Number ? FString::FromInt(int32(Fit->AsNumber())) : Fit->AsString();
				S.Osm = F->TryGetField(TEXT("osm"));
				const TArray<TSharedPtr<FJsonValue>>* Or = nullptr;
				if (F->TryGetArrayField(TEXT("orig"), Or)) S.Orig = ReadPairs(Or);
				// (where it came from, when not the map: FOTGSourceShape::Src)
				if (F->TryGetStringField(TEXT("src"), S.Src) && (S.Src == TEXT("photo") || S.Src == TEXT("gen") || S.Src == TEXT("user")))
				{
					F->TryGetNumberField(TEXT("conf"), S.Conf);
					F->TryGetNumberField(TEXT("forHole"), S.ForHole);
					F->TryGetBoolField(TEXT("ok"), S.bOk);
					S.SrcPts = S.Pts;
				}
				else S.Src.Empty();
				if (S.Pts.Num() >= 3) Shapes.Add(MoveTemp(S));
			}
		}
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Real.IsValid() && Real->TryGetArrayField(TEXT("tallGrass"), Arr))
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> A = V->AsObject();
			double R = 0;
			if (!A.IsValid() || !A->TryGetNumberField(TEXT("r"), R) || R <= 0) continue;
			FOTGGrassStroke G;
			const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
			A->TryGetArrayField(TEXT("pts"), Pts);
			G.Pts = ReadPairs(Pts);
			G.R = R;
			A->TryGetBoolField(TEXT("clear"), G.bErase);
			TallGrass.Add(MoveTemp(G));
		}
	if (Real.IsValid() && Real->TryGetArrayField(TEXT("treeAreas"), Arr))
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> A = V->AsObject();
			if (!A.IsValid()) continue;
			FOTGSourceShape S;
			S.Kind = TEXT("trees");
			const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
			A->TryGetArrayField(TEXT("pts"), Pts);
			S.Pts = ReadPairs(Pts);
			A->TryGetStringField(TEXT("density"), S.Density);
			A->TryGetStringField(TEXT("kind"), S.Species);
			A->TryGetNumberField(TEXT("hMin"), S.HMin);
			A->TryGetNumberField(TEXT("hMax"), S.HMax);
			if (S.Pts.Num() >= 3) Shapes.Add(MoveTemp(S));
		}
	if (Real.IsValid() && Real->TryGetArrayField(TEXT("userTrees"), Arr))
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> T = V->AsObject();
			FOTGSourceTree Tr;
			if (!ReadXZ(T, Tr.P)) continue;
			T->TryGetStringField(TEXT("size"), Tr.Size);
			T->TryGetStringField(TEXT("kind"), Tr.Kind);
			UserTrees.Add(Tr);
		}
	if (Real.IsValid() && Real->TryGetArrayField(TEXT("removedTrees"), Arr)) RemovedTrees = ReadPairs(Arr);
	// (the assistant's rocks: groups of [x, z, size across], with a look)
	if (Real.IsValid() && Real->TryGetArrayField(TEXT("rocks"), Arr))
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> G = V.IsValid() && V->Type == EJson::Object ? V->AsObject() : nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
			if (!G.IsValid() || !G->TryGetArrayField(TEXT("pts"), Pts)) continue;
			FString Look;
			G->TryGetStringField(TEXT("look"), Look);
			for (const TSharedPtr<FJsonValue>& Q : *Pts)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (!Q.IsValid() || !Q->TryGetArray(A) || A->Num() < 3) continue;
				FRock R;
				R.P = FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber());
				R.Size = float((*A)[2]->AsNumber());
				R.Look = Look;
				if (FMath::IsFinite(R.P.X) && FMath::IsFinite(R.P.Y) && R.Size > 0) Rocks.Add(MoveTemp(R));
			}
		}
	const TArray<TSharedPtr<FJsonValue>>* Hazards = nullptr;
	if (Course->TryGetArrayField(TEXT("Hazards"), Hazards))
		for (const TSharedPtr<FJsonValue>& V : *Hazards)
		{
			const TSharedPtr<FJsonObject> Hz = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
			if (!Hz.IsValid() || !Hz->TryGetArrayField(TEXT("coords"), C)) continue;
			FOTGSourceShape S;
			S.Kind = TEXT("penalty");
			for (const TSharedPtr<FJsonValue>& P : *C) { FVector2D Q; if (ReadXZ(P->AsObject(), Q)) S.Pts.Add(Q); }
			Hz->TryGetBoolField(TEXT("innerOOB"), S.bInnerOOB);
			const TArray<TSharedPtr<FJsonValue>>* Or = nullptr;
			if (Hz->TryGetArrayField(TEXT("orig"), Or)) S.Orig = ReadPairs(Or);
			Shapes.Add(MoveTemp(S));
		}
	const TSharedPtr<FJsonObject>* Oob = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* OobC = nullptr;
	if (Course->TryGetObjectField(TEXT("pOOB"), Oob) && (*Oob)->TryGetArrayField(TEXT("coords"), OobC) && OobC->Num() > 2)
	{
		FOTGSourceShape S;
		S.Kind = TEXT("oob");
		for (const TSharedPtr<FJsonValue>& P : *OobC) { FVector2D Q; if (ReadXZ(P->AsObject(), Q)) S.Pts.Add(Q); }
		Shapes.Add(MoveTemp(S));
	}
	const TSharedPtr<FJsonObject>* Bt = nullptr;
	if (Real.IsValid() && Real->TryGetObjectField(TEXT("buildingTypes"), Bt))
		for (const auto& KV : (*Bt)->Values) BuildingTypes.Add(FString(KV.Key), KV.Value->AsString());
	if (Real.IsValid() && Real->TryGetArrayField(TEXT("removedRoads"), Arr))
		for (const TSharedPtr<FJsonValue>& V : *Arr) RemovedRoads.Add(V->AsString());

	// ---- the ground's heights (real.grid: Float32 heights in base64, row by row from minZ)
	const TSharedPtr<FJsonObject>* Grid = nullptr;
	FString B64;
	if (Real.IsValid() && Real->TryGetObjectField(TEXT("grid"), Grid) && (*Grid)->TryGetStringField(TEXT("heights"), B64))
	{
		GridMinX = (*Grid)->GetNumberField(TEXT("minX"));
		GridMinZ = (*Grid)->GetNumberField(TEXT("minZ"));
		GridCell = (*Grid)->GetNumberField(TEXT("cell"));
		Nx = (*Grid)->GetIntegerField(TEXT("nx"));
		Nz = (*Grid)->GetIntegerField(TEXT("nz"));
		TArray<uint8> Bytes;
		if (FBase64::Decode(B64, Bytes) && Nx > 1 && Nz > 1 && Bytes.Num() >= Nx * Nz * 4 && GridCell > 0)
		{
			Heights.SetNumUninitialized(Nx * Nz);
			FMemory::Memcpy(Heights.GetData(), Bytes.GetData(), Nx * Nz * sizeof(float));
		}
	}

	// ---- each pond named, and the penalty area round it found (the closest in size: the pond's middle
	// inside it, half to two and a half times its area - as the editor's Auto-align pairs them)
	for (FOTGSourceShape& S : Shapes) if (IsPondShape(S)) S.Uid = NewPondUid();
	for (FOTGSourceShape& Pa : Shapes)
	{
		if (!IsPondPenalty(Pa)) continue;
		const double PaA = PondArea(Pa.Pts);
		const FOTGSourceShape* Best = nullptr;
		double BestR = 0;
		for (const FOTGSourceShape& S : Shapes)
		{
			if (!IsPondShape(S) || !PondInside(Pa.Pts, PondMean(S.Pts))) continue;
			const double A = PondArea(S.Pts), R = A > 0 ? PaA / A : 0;
			if (R < 0.5 || R > 2.5 || Shapes.ContainsByPredicate([&](const FOTGSourceShape& O) { return O.PondUid == S.Uid; })) continue;
			if (!Best || FMath::Abs(FMath::Loge(R)) < FMath::Abs(FMath::Loge(BestR))) { Best = &S; BestR = R; }
		}
		if (Best) { Pa.PondUid = Best->Uid; Pa.PondPts = Best->Pts; Pa.PenPts = Pa.Pts; }
	}
	return true;
}

bool FOTGCourseSource::SyncPonds(TFunctionRef<void(int32)> OnRemoved)
{
	bool bAny = false;
	// (a penalty area whose pond went - taken away, or made something else - goes with it; one whose pond
	// changed: on its outline, it takes the new one; wider, it moves with the pond if the pond only moved;
	// itself changed too since - by the player, or moved with it by Auto-align - it's left as it is)
	for (int32 i = Shapes.Num() - 1; i >= 0; i--)
	{
		if (Shapes[i].Kind != TEXT("penalty") || !Shapes[i].PondUid) continue;
		const int32 PondUid = Shapes[i].PondUid;
		const FOTGSourceShape* Pond = Shapes.FindByPredicate([PondUid](const FOTGSourceShape& S) { return S.Uid == PondUid && IsPondShape(S); });
		if (!Pond) { Shapes.RemoveAt(i); OnRemoved(i); bAny = true; continue; }
		FOTGSourceShape& Pa = Shapes[i];
		if (Pond->Pts == Pa.PondPts) continue;
		const TArray<FVector2D> Now = Pond->Pts;
		if (!PondSame(Pa.Pts, Pa.PenPts)) {}
		else if (PondSame(Pa.Pts, Pa.PondPts))
		{
			if (!Pa.Orig.Num()) Pa.Orig = Pa.Pts;
			Pa.Pts = Now;
		}
		else if (Now.Num() == Pa.PondPts.Num())
		{
			const FVector2D D = Now[0] - Pa.PondPts[0];
			bool bMoved = true;
			for (int32 k = 1; bMoved && k < Now.Num(); k++) bMoved = FVector2D::Distance(Now[k] - Pa.PondPts[k], D) < 0.05;
			if (bMoved)
			{
				if (!Pa.Orig.Num()) Pa.Orig = Pa.Pts;
				for (FVector2D& Q : Pa.Pts) Q += D;
			}
		}
		Pa.PondPts = Now;
		Pa.PenPts = Pa.Pts;
		bAny = true;
	}
	// (a pond drawn since the course opened, with no penalty area round it yet: one on its outline)
	const int32 N = Shapes.Num();
	for (int32 i = 0; i < N; i++)
	{
		if (!IsPondShape(Shapes[i]) || Shapes[i].Uid) continue;
		Shapes[i].Uid = NewPondUid();
		const FVector2D Mid = PondMean(Shapes[i].Pts);
		if (PondArea(Shapes[i].Pts) < PondPenaltyM2 || Shapes.ContainsByPredicate([&](const FOTGSourceShape& O) { return IsPondPenalty(O) && PondInside(O.Pts, Mid); })) continue;
		FOTGSourceShape Pa;
		Pa.Kind = TEXT("penalty");
		Pa.Pts = Shapes[i].Pts;
		Pa.PondUid = Shapes[i].Uid;
		Pa.PondPts = Pa.PenPts = Shapes[i].Pts;
		Shapes.Add(MoveTemp(Pa));
		bAny = true;
	}
	return bAny;
}

bool FOTGCourseSource::AddMapped(const FString& Kind, const TSharedPtr<FJsonValue>& List)
{
	// cart paths: [{ width, pts, surface, orig? }]; car parks: { lots: [{ pts, surface }] } (parking.json) or [{ pts, surface, auto?, orig? }]
	const bool bPath = Kind == TEXT("cartpath");
	if ((bPath && bPathsKnown) || (!bPath && bParkingKnown) || !List.IsValid()) return false;
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (List->Type == EJson::Object) List->AsObject()->TryGetArrayField(TEXT("lots"), L);
	else List->TryGetArray(L);
	if (!L) return false;
	for (const TSharedPtr<FJsonValue>& V : *L)
	{
		const TSharedPtr<FJsonObject> F = V.IsValid() ? V->AsObject() : nullptr;
		if (!F.IsValid()) continue;
		FOTGSourceShape S;
		S.Kind = Kind;
		const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
		F->TryGetArrayField(TEXT("pts"), Pts);
		S.Pts = ReadPairs(Pts);
		// (a car park's ring closed by repeating its first point: once)
		if (!bPath && S.Pts.Num() > 3 && S.Pts[0].Equals(S.Pts.Last(), 0.05)) S.Pts.Pop();
		const TArray<TSharedPtr<FJsonValue>>* Or = nullptr;
		if (F->TryGetArrayField(TEXT("orig"), Or)) S.Orig = ReadPairs(Or);
		double W = 0;
		if (F->TryGetNumberField(TEXT("width"), W) && W > 0) S.Width = FMath::Clamp(W, 1.0, 8.0);
		F->TryGetStringField(TEXT("surface"), S.Surface);
		F->TryGetBoolField(TEXT("auto"), S.bAuto);
		F->TryGetBoolField(TEXT("bridge"), S.bBridge);
		if (S.Pts.Num() >= (bPath ? 2 : 3)) Shapes.Add(MoveTemp(S));
	}
	(bPath ? bPathsKnown : bParkingKnown) = true;
	return true;
}

double FOTGCourseSource::HeightAt(double X, double Z) const
{
	if (!Heights.Num()) return 0;
	const double Fx = FMath::Clamp((X - GridMinX) / GridCell, 0.0, Nx - 1.001);
	const double Fz = FMath::Clamp((Z - GridMinZ) / GridCell, 0.0, Nz - 1.001);
	const int32 I = FMath::FloorToInt32(Fx), J = FMath::FloorToInt32(Fz);
	const double U = Fx - I, V = Fz - J;
	const int32 K = J * Nx + I;
	return Heights[K] * (1 - U) * (1 - V) + Heights[K + 1] * U * (1 - V) + Heights[K + Nx] * (1 - U) * V + Heights[K + Nx + 1] * U * V;
}

TSharedRef<FJsonObject> FOTGCourseSource::SaveBody() const
{
	// A point as the course file has it: x, z to the centimetre, y the ground's height to the mm
	auto P = [this](const FVector2D& Q) {
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("x"), R2(Q.X));
		O->SetNumberField(TEXT("y"), R3(HeightAt(Q.X, Q.Y)));
		O->SetNumberField(TEXT("z"), R2(Q.Y));
		return O;
	};
	auto Rounded = [](const FVector2D& Q) { return FVector2D(R2(Q.X), R2(Q.Y)); };

	// ---- the course file (coursefile.js makeCourseData)
	const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
	C->SetNumberField(TEXT("gkversion"), 3.0);
	C->SetStringField(TEXT("CourseName"), Name);
	C->SetStringField(TEXT("Location"), Location);
	FString Designer;
	if (!CourseJson.IsValid() || !CourseJson->TryGetStringField(TEXT("Designer"), Designer) || Designer.IsEmpty()) Designer = TEXT("Big Splash Golf course builder");
	C->SetStringField(TEXT("Designer"), Designer);
	double Lat = 0, Lon = 0;
	if (CourseJson.IsValid()) { CourseJson->TryGetNumberField(TEXT("CourseLat"), Lat); CourseJson->TryGetNumberField(TEXT("CourseLong"), Lon); }
	C->SetNumberField(TEXT("CourseLat"), Lat);
	C->SetNumberField(TEXT("CourseLong"), Lon);
	C->SetNumberField(TEXT("DefaultStimp"), Stimp);
	if (!PhotoShift.IsNearlyZero(0.005))
		C->SetArrayField(TEXT("PhotoShift"), { MakeShared<FJsonValueNumber>(FMath::RoundToDouble(PhotoShift.X * 100) / 100), MakeShared<FJsonValueNumber>(FMath::RoundToDouble(PhotoShift.Y * 100) / 100) });
	// (the course's looks, as makeCourseData writes them)
	{
		const TSharedRef<FJsonObject> Mow = MakeShared<FJsonObject>();
		Mow->SetStringField(TEXT("fairway"), MowFairway);
		Mow->SetStringField(TEXT("green"), MowGreen);
		C->SetObjectField(TEXT("Mowing"), Mow);
		// (the nearest preset too, for versions before the sliders)
		auto Nearest = [](float S, TArray<TPair<FString, float>> P) { FString Best; float D = 1e9f; for (const auto& X : P) if (FMath::Abs(X.Value - S) < D) { D = FMath::Abs(X.Value - S); Best = X.Key; } return Best; };
		const TSharedRef<FJsonObject> Gr = MakeShared<FJsonObject>();
		Gr->SetStringField(TEXT("rough"), Nearest(RoughScale, { { TEXT("short"), 0.55f }, { TEXT("medium"), 0.8f }, { TEXT("long"), 1.1f } }));
		Gr->SetStringField(TEXT("native"), Nearest(NativeScale, { { TEXT("short"), 0.7f }, { TEXT("medium"), 1.f }, { TEXT("tall"), 1.3f } }));
		Gr->SetNumberField(TEXT("roughScale"), FMath::RoundToDouble(RoughScale * 100) / 100);
		Gr->SetNumberField(TEXT("nativeScale"), FMath::RoundToDouble(NativeScale * 100) / 100);
		C->SetObjectField(TEXT("Grass"), Gr);
		if (TreesOff.Num())
		{
			TArray<TSharedPtr<FJsonValue>> L;
			for (const FString& S : TreesOff) L.Add(MakeShared<FJsonValueString>(S));
			C->SetArrayField(TEXT("TreesOff"), L);
		}
		if (PlantsOff.Num() || PlantsExtra.Num() || PlantAmount != 1.f)
		{
			const TSharedRef<FJsonObject> Pl = MakeShared<FJsonObject>();
			TArray<TSharedPtr<FJsonValue>> A, B;
			for (const FString& S : PlantsOff) A.Add(MakeShared<FJsonValueString>(S));
			for (const FString& S : PlantsExtra) B.Add(MakeShared<FJsonValueString>(S));
			Pl->SetArrayField(TEXT("off"), A);
			Pl->SetArrayField(TEXT("extra"), B);
			Pl->SetNumberField(TEXT("amount"), FMath::RoundToDouble(PlantAmount * 100) / 100);
			C->SetObjectField(TEXT("Plants"), Pl);
		}
		if (bPhotoFairway && bPhotoGreen && bPhotoRough) C->SetStringField(TEXT("Surface"), TEXT("photo"));
		else if (bPhotoFairway || bPhotoGreen || bPhotoRough)
		{
			const TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
			S->SetStringField(TEXT("fairway"), bPhotoFairway ? TEXT("photo") : TEXT("game"));
			S->SetStringField(TEXT("green"), bPhotoGreen ? TEXT("photo") : TEXT("game"));
			S->SetStringField(TEXT("rough"), bPhotoRough ? TEXT("photo") : TEXT("game"));
			C->SetObjectField(TEXT("Surface"), S);
		}
	}
	double Alt = 0;
	if (CourseJson.IsValid()) CourseJson->TryGetNumberField(TEXT("altitudeV2"), Alt);
	C->SetNumberField(TEXT("altitudeV2"), Alt);
	TArray<TSharedPtr<FJsonValue>> OobCoords;
	for (const FOTGSourceShape& S : Shapes) if (S.Kind == TEXT("oob")) { for (const FVector2D& Q : S.Pts) OobCoords.Add(MakeShared<FJsonValueObject>(P(Q))); break; }
	const TSharedRef<FJsonObject> Oob = MakeShared<FJsonObject>();
	Oob->SetNumberField(TEXT("pointCount"), OobCoords.Num());
	Oob->SetArrayField(TEXT("coords"), OobCoords);
	C->SetObjectField(TEXT("pOOB"), Oob);

	TArray<FOTGSourceHole> Sorted = Holes;
	Sorted.StableSort([](const FOTGSourceHole& A, const FOTGSourceHole& B) { return A.Number < B.Number; });
	TMap<FString, double> Totals;
	TArray<TSharedPtr<FJsonValue>> HoleOut;
	for (const FOTGSourceHole& H : Sorted)
	{
		TArray<FVector2D> Aims;
		for (const FVector2D& A : H.Aims) Aims.Add(Rounded(A));
		TArray<TSharedPtr<FJsonValue>> Tees;
		auto Tee = [&Tees](const FString& Type, bool bEnabled, double Dist, TSharedPtr<FJsonObject> Pos) {
			const TSharedRef<FJsonObject> T = MakeShared<FJsonObject>();
			T->SetStringField(TEXT("TeeType"), Type);
			T->SetBoolField(TEXT("Enabled"), bEnabled);
			T->SetNumberField(TEXT("Distance"), Dist);
			if (Pos.IsValid()) T->SetObjectField(TEXT("Position"), Pos); else T->SetField(TEXT("Position"), MakeShared<FJsonValueNull>());
			Tees.Add(MakeShared<FJsonValueObject>(T));
		};
		for (const FString& T : TeesOrder())
		{
			const FVector2D* Q = H.Tees.Find(T);
			double D = 0;
			if (Q)
			{
				TArray<FVector2D> Path = { Rounded(*Q) };
				Path.Append(Aims);
				Path.Add(Rounded(H.Green));
				D = PathLen(Path);
			}
			Totals.FindOrAdd(T) += D;
			Tee(T, true, R3(D), Q ? TSharedPtr<FJsonObject>(P(*Q)) : nullptr);
		}
		for (int32 k = 0; k < 2; k++) Tee(FString::Printf(TEXT("AimPoint%d"), k + 1), true, 0, H.Aims.IsValidIndex(k) ? TSharedPtr<FJsonObject>(P(H.Aims[k])) : nullptr);
		Tee(TEXT("GreenCenterPoint"), false, 0, P(H.Green));
		TArray<TSharedPtr<FJsonValue>> Pins;
		for (const FString& Day : PinDays())
		{
			const TSharedRef<FJsonObject> Pn = MakeShared<FJsonObject>();
			Pn->SetStringField(TEXT("Day"), Day);
			const FVector2D* Q = H.Pins.Find(Day);
			Pn->SetObjectField(TEXT("Position"), P(Q ? *Q : H.Green));
			Pins.Add(MakeShared<FJsonValueObject>(Pn));
		}
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetBoolField(TEXT("Enabled"), true);
		O->SetNumberField(TEXT("HoleNumber"), H.Number);
		O->SetNumberField(TEXT("Par"), H.Par);
		if (H.Index > 0) O->SetNumberField(TEXT("Index"), H.Index);
		O->SetArrayField(TEXT("Tees"), Tees);
		O->SetArrayField(TEXT("Pins"), Pins);
		HoleOut.Add(MakeShared<FJsonValueObject>(O));
	}
	C->SetArrayField(TEXT("Holes"), HoleOut);
	TArray<TSharedPtr<FJsonValue>> HazOut;
	for (const FOTGSourceShape& S : Shapes)
	{
		if (S.Kind != TEXT("penalty")) continue;
		TArray<TSharedPtr<FJsonValue>> Coords;
		for (const FVector2D& Q : S.Pts) Coords.Add(MakeShared<FJsonValueObject>(P(Q)));
		const TSharedRef<FJsonObject> Hz = MakeShared<FJsonObject>();
		Hz->SetNumberField(TEXT("pointCount"), Coords.Num());
		Hz->SetArrayField(TEXT("coords"), Coords);
		const TSharedRef<FJsonObject> Dz = MakeShared<FJsonObject>();
		Dz->SetNumberField(TEXT("x"), 0); Dz->SetNumberField(TEXT("y"), 0); Dz->SetNumberField(TEXT("z"), 0);
		Hz->SetObjectField(TEXT("DZpos"), Dz);
		Hz->SetBoolField(TEXT("freeDrop"), false);
		Hz->SetBoolField(TEXT("innerOOB"), S.bInnerOOB);
		Hz->SetBoolField(TEXT("noAIL"), false);
		Hz->SetBoolField(TEXT("hasDZ"), false);
		Hz->SetBoolField(TEXT("islandGreen"), false);
		if (S.Orig.Num()) Hz->SetArrayField(TEXT("orig"), WritePairs(S.Orig));   // (where it was before the editor moved it)
		HazOut.Add(MakeShared<FJsonValueObject>(Hz));
	}
	C->SetArrayField(TEXT("Hazards"), HazOut);
	TArray<TSharedPtr<FJsonValue>> TotOut;
	for (const FString& T : TeesOrder())
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("TeeType"), T);
		O->SetBoolField(TEXT("Enabled"), true);
		O->SetNumberField(TEXT("Distance"), R3(Totals.FindRef(T)));
		O->SetField(TEXT("Position"), MakeShared<FJsonValueNull>());
		TotOut.Add(MakeShared<FJsonValueObject>(O));
	}
	C->SetArrayField(TEXT("TeeTypeTotalDistance"), TotOut);
	const TSharedRef<FJsonObject> Builder = MakeShared<FJsonObject>();
	const TSharedPtr<FJsonObject>* Was = nullptr;
	if (CourseJson.IsValid() && CourseJson->TryGetObjectField(TEXT("GolfSimBuilder"), Was)) Builder->Values = (*Was)->Values;
	Builder->SetBoolField(TEXT("needsReview"), false);
	Builder->SetStringField(TEXT("edited"), FDateTime::UtcNow().ToIso8601());
	C->SetObjectField(TEXT("GolfSimBuilder"), Builder);

	// ---- the rest (the editor's save(): features, the player's trees, areas, tall grass ...)
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetObjectField(TEXT("course"), C);
	const TSharedRef<FJsonObject> Features = MakeShared<FJsonObject>();
	for (const auto& KV : Passthrough) Features->SetField(KV.Key, KV.Value);
	for (const FString& K : FeatureKinds)
	{
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FOTGSourceShape& S : Shapes)
		{
			if (S.Kind != K) continue;
			const TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
			F->SetBoolField(TEXT("hole"), S.bInner);
			F->SetArrayField(TEXT("pts"), WritePairs(S.Pts));
			// (where it was before the editor first moved it: Restore original shapes)
			if (S.Orig.Num()) F->SetArrayField(TEXT("orig"), WritePairs(S.Orig));
			// (where it came from, when not the map: traced, generated - with how sure, and for which
			// hole - or the player's once drawn or changed in the editor)
			const FString From = S.Source();
			if (!From.IsEmpty())
			{
				F->SetStringField(TEXT("src"), From);
				if (S.Conf >= 0) F->SetNumberField(TEXT("conf"), FMath::RoundToDouble(S.Conf * 100) / 100);
				if (S.ForHole > 0) F->SetNumberField(TEXT("forHole"), S.ForHole);
				if (S.bOk && From != TEXT("user")) F->SetBoolField(TEXT("ok"), true);
			}
			if (K == TEXT("water") && S.bFlow) { F->SetBoolField(TEXT("flow"), true); if (S.bBanks) F->SetBoolField(TEXT("banks"), true); }
			if (K == TEXT("bunker"))
			{
				// (a bunker moved in the editor is the player's: the game never moves it again; the
				// others keep how they were fitted - the web editor marks every bunker it saves)
				if (S.bEdited && !S.bInner) F->SetStringField(TEXT("fit"), TEXT("user"));
				else if (S.Fit == TEXT("2")) F->SetNumberField(TEXT("fit"), 2);
				else if (!S.Fit.IsEmpty()) F->SetStringField(TEXT("fit"), S.Fit);
				if (S.Osm.IsValid() && !S.bEdited) F->SetField(TEXT("osm"), S.Osm);
			}
			List.Add(MakeShared<FJsonValueObject>(F));
		}
		Features->SetArrayField(K, List);
	}
	// (the cart paths and car parks, once the editor has them: from then on the course's own - the
	// helper serves these in place of the map's)
	for (const TCHAR* K : { TEXT("cartpath"), TEXT("parking") })
	{
		const bool bPath = FCString::Strcmp(K, TEXT("cartpath")) == 0;
		if (!(bPath ? bPathsKnown : bParkingKnown)) continue;
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FOTGSourceShape& S : Shapes)
		{
			if (S.Kind != K) continue;
			const TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
			F->SetArrayField(TEXT("pts"), WritePairs(S.Pts));
			if (bPath) F->SetNumberField(TEXT("width"), R2(S.Width));
			F->SetStringField(TEXT("surface"), S.Surface.IsEmpty() ? FString(TEXT("asphalt")) : S.Surface);
			if (S.bAuto) F->SetBoolField(TEXT("auto"), true);
			if (S.bBridge) F->SetBoolField(TEXT("bridge"), true);
			if (S.Orig.Num()) F->SetArrayField(TEXT("orig"), WritePairs(S.Orig));
			List.Add(MakeShared<FJsonValueObject>(F));
		}
		Features->SetArrayField(K, List);
	}
	Body->SetObjectField(TEXT("features"), Features);
	TArray<TSharedPtr<FJsonValue>> Trees;
	for (const FOTGSourceTree& T : UserTrees)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("x"), R2(T.P.X));
		O->SetNumberField(TEXT("z"), R2(T.P.Y));
		O->SetStringField(TEXT("size"), T.Size);
		O->SetStringField(TEXT("kind"), T.Kind);
		Trees.Add(MakeShared<FJsonValueObject>(O));
	}
	Body->SetArrayField(TEXT("userTrees"), Trees);
	TArray<TSharedPtr<FJsonValue>> Areas;
	for (const FOTGSourceShape& S : Shapes)
	{
		if (S.Kind != TEXT("trees")) continue;
		const TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetArrayField(TEXT("pts"), WritePairs(S.Pts));
		A->SetStringField(TEXT("density"), S.Density.IsEmpty() ? FString(TEXT("medium")) : S.Density);
		if (!S.Species.IsEmpty() && S.Species != TEXT("auto")) A->SetStringField(TEXT("kind"), S.Species);
		if (FMath::IsFinite(S.HMin) && FMath::IsFinite(S.HMax)) { A->SetNumberField(TEXT("hMin"), S.HMin); A->SetNumberField(TEXT("hMax"), S.HMax); }
		Areas.Add(MakeShared<FJsonValueObject>(A));
	}
	Body->SetArrayField(TEXT("treeAreas"), Areas);
	TArray<TSharedPtr<FJsonValue>> Grass;
	for (const FOTGGrassStroke& G : TallGrass)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetArrayField(TEXT("pts"), WritePairs(G.Pts));
		O->SetNumberField(TEXT("r"), G.R);
		if (G.bErase) O->SetBoolField(TEXT("clear"), true);
		Grass.Add(MakeShared<FJsonValueObject>(O));
	}
	Body->SetArrayField(TEXT("tallGrass"), Grass);
	Body->SetArrayField(TEXT("removedTrees"), WritePairs(RemovedTrees));
	const TSharedRef<FJsonObject> Bt = MakeShared<FJsonObject>();
	for (const auto& KV : BuildingTypes) Bt->SetStringField(KV.Key, KV.Value);
	Body->SetObjectField(TEXT("buildingTypes"), Bt);
	TArray<TSharedPtr<FJsonValue>> Roads;
	for (const FString& K : RemovedRoads) Roads.Add(MakeShared<FJsonValueString>(K));
	Body->SetArrayField(TEXT("removedRoads"), Roads);
	return Body;
}

FString FOTGCourseSource::Summary() const
{
	TMap<FString, int32> Kinds;
	for (const FOTGSourceShape& S : Shapes) Kinds.FindOrAdd(S.Kind)++;
	FString K;
	for (const auto& KV : Kinds) K += FString::Printf(TEXT(" %s %d"), *KV.Key, KV.Value);
	return FString::Printf(TEXT("%s (%s): %s, %d holes, stimp %.1f; shapes:%s; %d own trees, %d removed, %d tall grass strokes, %d building types; heights %dx%d"),
		*Name, *Id, *Location, Holes.Num(), Stimp, *K, UserTrees.Num(), RemovedTrees.Num(), TallGrass.Num(), BuildingTypes.Num(), Nx, Nz);
}
