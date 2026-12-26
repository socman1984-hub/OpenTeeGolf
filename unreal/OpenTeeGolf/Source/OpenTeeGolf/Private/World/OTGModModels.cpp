// Buildings and objects out of mods (OTGMods.h, FThing), put up on a course (OTGStructures.h): the model's
// file made a mesh once while anything has it, with materials made from the game's three for models
// (build_course.py mod_model_materials: solid, cut out by its picture, glass), standing where it was put at
// the size it was given. A building stands level on the highest ground under it, with a plain foundation
// down to the lowest; an object on the lowest, so no side of it hangs over the ground.
//
// Trees and tall grass (ModPlantMesh) are drawn by the hundred and the thousand, so each has simpler copies of itself for further off, made as
// it's loaded (Simpler): of its leaf cards fewer and bigger ones, of its wood a coarser shape. (Nanite, which
// the game's own trees have, can only be made by Unreal's editor.)
//
// Where the mod isn't here - a friend's course, a mod taken off - the course still knows how big the thing
// is and what shape (OTGStructures.h): a building of the game's about its size, or a plain block.

#include "World/OTGModModels.h"
#include "World/OTGCourseShared.h"
#include "World/OTGStructures.h"
#include "World/OTGArchitecture.h"
#include "App/OTGMods.h"
#include "Glb/OTGGlbModel.h"

#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGModModels, Log, All);

namespace
{
	constexpr int32 PicSide = 2048;             // (a picture's: a bigger one is halved until it fits)
	constexpr int64 PicFile = 8192;             // (and past this it isn't unpacked at all)
	constexpr int64 PicBytes = 160ll << 20;     // (a model's together on the graphics card: past it they're all halved)

	bool PicSize(const TArray<uint8>& Bytes, TSharedPtr<IImageWrapper>& Img, int64& W, int64& H)
	{
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const EImageFormat F = Module.DetectImageFormat(Bytes.GetData(), Bytes.Num());
		if (F != EImageFormat::PNG && F != EImageFormat::JPEG) return false;
		Img = Module.CreateImageWrapper(F);
		if (!Img.IsValid() || !Img->SetCompressed(Bytes.GetData(), Bytes.Num())) return false;
		W = Img->GetWidth(); H = Img->GetHeight();
		return W > 0 && H > 0 && W <= PicFile && H <= PicFile;
	}

	UTexture2D* PictureFrom(const TArray<uint8>& Bytes, bool bColour, int32 Side)
	{
		TSharedPtr<IImageWrapper> Img;
		int64 W = 0, H = 0;
		TArray64<uint8> Raw;
		if (!PicSize(Bytes, Img, W, H) || !Img->GetRaw(ERGBFormat::BGRA, 8, Raw) || Raw.Num() != W * H * 4) return nullptr;
		otg::FPicture P;
		// (brought down by whole steps, each pixel the mean of those under it)
		int32 Step = 1;
		while (FMath::Max(W, H) / Step > Side) Step *= 2;
		P.W = int32(FMath::Max<int64>(1, W / Step)); P.H = int32(FMath::Max<int64>(1, H / Step)); P.Channels = 4;
		P.Pixels.SetNumUninitialized(P.W * P.H * 4);
		for (int32 y = 0; y < P.H; y++)
			for (int32 x = 0; x < P.W; x++)
			{
				uint32 Sum[4] = { 0, 0, 0, 0 };
				int32 N = 0;
				for (int64 v = int64(y) * Step; v < FMath::Min<int64>(H, (int64(y) + 1) * Step); v++)
					for (int64 u = int64(x) * Step; u < FMath::Min<int64>(W, (int64(x) + 1) * Step); u++, N++)
						for (int32 c = 0; c < 4; c++) Sum[c] += Raw[(v * W + u) * 4 + c];
				for (int32 c = 0; c < 4; c++) P.Pixels[(y * P.W + x) * 4 + c] = uint8(Sum[c] / FMath::Max(N, 1));
			}
		UTexture2D* T = otg::MakeTexture(P, bColour ? otg::ETexKind::Photo : otg::ETexKind::Data, GetTransientPackage());
		if (T) { T->AddressX = T->AddressY = TA_Wrap; T->UpdateResource(); }
		return T;
	}

	struct FMadeModel { TWeakObjectPtr<UStaticMesh> Mesh; FDateTime Stamp; float Turn = 0, Scale = 0, Sink = 0; bool bBad = false; };
	TMap<FString, FMadeModel> MadeModels;

	// How many triangles a tree's simpler copies have: a share of its own, no fewer than Least (a palm is few
	// already) and no more than Most; and how much of the screen's height it fills when each takes over (a 15 m
	// tree: about 80, 200 and 500 m off)
	struct FFurther { float Share; int32 Least, Most; float Screen; };
	constexpr FFurther Further[] = { { .6f, 4000, 20000, .22f }, { .3f, 2500, 8000, .09f }, { .1f, 1000, 2500, .035f } };

	// (a clump of grass's: a metre high, about 25, 60 and 130 m off. And the most any is drawn with close by)
	constexpr FFurther FurtherGrass[] = { { .5f, 60, 1200, .045f }, { .2f, 24, 300, .02f }, { .07f, 12, 80, .009f } };
	constexpr int32 GrassNear = otg::mods::FThing::ManyGrass;
	// (a patch of mown blades: a 20 cm one about 5, 12 and 24 m off)
	constexpr FFurther FurtherTurf[] = { { .3f, 40, 500, .05f }, { .1f, 16, 120, .02f }, { .04f, 8, 40, .01f } };

	// Its bits that hang together: which one each point is in
	TArray<int32> Bits(const otg::FGlbPart& P)
	{
		TArray<int32> Of;
		Of.SetNumUninitialized(P.Positions.Num());
		for (int32 i = 0; i < Of.Num(); i++) Of[i] = i;
		auto Root = [&](int32 i) { while (Of[i] != i) i = Of[i] = Of[Of[i]]; return i; };
		for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3)
		{
			const int32 A = Root(P.Indices[t]);
			Of[Root(P.Indices[t + 1])] = A;
			Of[Root(P.Indices[t + 2])] = A;
		}
		for (int32 i = 0; i < Of.Num(); i++) Of[i] = Root(i);
		return Of;
	}

	// Only the points its triangles use
	void Pack(otg::FGlbPart& P)
	{
		TArray<int32> To;
		To.Init(-1, P.Positions.Num());
		otg::FGlbPart Q;
		Q.Material = P.Material;
		Q.Indices.Reserve(P.Indices.Num());
		for (const int32 i : P.Indices)
		{
			if (To[i] < 0)
			{
				To[i] = Q.Positions.Add(P.Positions[i]);
				Q.Normals.Add(P.Normals[i]); Q.Tangents.Add(P.Tangents[i]); Q.UVs.Add(P.UVs[i]); Q.Colors.Add(P.Colors[i]);
			}
			Q.Indices.Add(To[i]);
		}
		P = MoveTemp(Q);
	}

	// A patch of mown blades as one part, points in the same place made one: a blade then hangs together however its
	// faces were cut up by the program that made it, and each can be told from the next
	otg::FGlbPart Welded(const TArray<otg::FGlbPart>& Parts, const FBox3f& Box)
	{
		otg::FGlbPart Q;
		TMap<FIntVector, int32> At;
		const float Cell = FMath::Max(Box.GetSize().GetMax() * 1e-5f, 1e-9f);   // (from the box's corner: it may stand far from the file's middle)
		for (const otg::FGlbPart& P : Parts)
			for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3)
			{
				int32 To[3];
				for (int32 c = 0; c < 3; c++)
				{
					const int32 i = P.Indices[t + c];
					const FVector3f& V = P.Positions[i];
					const FVector3f C = (V - Box.Min) / Cell;
					int32& Is = At.FindOrAdd(FIntVector(FMath::RoundToInt32(C.X), FMath::RoundToInt32(C.Y), FMath::RoundToInt32(C.Z)), -1);
					if (Is < 0)
					{
						Is = Q.Positions.Add(V);
						Q.Normals.Add(P.Normals[i]); Q.Tangents.Add(P.Tangents[i]); Q.UVs.Add(P.UVs[i]); Q.Colors.Add(P.Colors[i]);
					}
					To[c] = Is;
				}
				if (To[0] != To[1] && To[1] != To[2] && To[0] != To[2]) Q.Indices.Append({ To[0], To[1], To[2] });
			}
		return Q;
	}

	// What the turf's material asks of each point (make_turf.py cut_patch): its blade's foot (the file's x and z), how far up
	// the blade it is, and a number of the blade's own
	struct FOnBlade { FVector2f Foot = FVector2f::ZeroVector; float Up = 0, Rand = 0; };
	TArray<FOnBlade> OnBlades(const otg::FGlbPart& P)
	{
		const TArray<int32> Of = Bits(P);
		struct FB { float Lo = UE_MAX_FLT, Hi = -UE_MAX_FLT; FVector3f Sum = FVector3f::ZeroVector; };
		TMap<int32, FB> Blades;
		for (int32 i = 0; i < Of.Num(); i++) { FB& B = Blades.FindOrAdd(Of[i]); B.Lo = FMath::Min(B.Lo, P.Positions[i].Y); B.Hi = FMath::Max(B.Hi, P.Positions[i].Y); }
		for (int32 i = 0; i < Of.Num(); i++) { FB& B = Blades[Of[i]]; if (P.Positions[i].Y <= B.Lo + (B.Hi - B.Lo) * .03f) B.Sum += FVector3f(P.Positions[i].X, P.Positions[i].Z, 1); }
		TArray<FOnBlade> Out;
		Out.SetNum(Of.Num());
		for (int32 i = 0; i < Of.Num(); i++)
		{
			const FB& B = Blades[Of[i]];
			Out[i].Foot = FVector2f(B.Sum.X, B.Sum.Y) / FMath::Max(B.Sum.Z, 1.f);
			Out[i].Up = FMath::Clamp((P.Positions[i].Y - B.Lo) / FMath::Max(B.Hi - B.Lo, 1e-9f), 0.f, 1.f);
			Out[i].Rand = (MurmurFinalize32(uint32(Of[i]) + 1) & 0xffff) / 65535.f;
		}
		return Out;
	}

	// A part of a tree with about Most triangles, for further off. Leaf cards: some of them left out, the rest
	// bigger to cover as much (grass: each blade or card only wider, so it's no taller and leans no further); one shape: its
	// points drawn together on a grid
	otg::FGlbPart Simpler(const otg::FGlbPart& P, int32 Most, float Size, bool bGrass)
	{
		const int32 Tris = P.Indices.Num() / 3;
		if (Tris <= Most) return P;
		const TArray<int32> Of = Bits(P);
		TMap<int32, int32> Count;   // (a bit's triangles)
		for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3) Count.FindOrAdd(Of[P.Indices[t]])++;
		otg::FGlbPart Q = P;
		if (Count.Num() >= 12 && Tris / Count.Num() <= 40)
		{
			TArray<int32> Order;
			Count.GetKeys(Order);
			// (the same ones first every time, so each further copy is some of the one before)
			Order.Sort([](int32 A, int32 B) { const uint32 X = MurmurFinalize32(uint32(A) + 1), Y = MurmurFinalize32(uint32(B) + 1); return X < Y || (X == Y && A < B); });
			TMap<int32, FVector4f> Mid;   // (those that stay: the sum of their points, and how many)
			int32 Kept = 0;
			for (const int32 B : Order)
			{
				if (Kept && Kept + Count[B] > Most) break;
				Kept += Count[B];
				Mid.Add(B, FVector4f(0, 0, 0, 0));
			}
			for (int32 i = 0; i < Of.Num(); i++) if (FVector4f* M = Mid.Find(Of[i])) *M += FVector4f(P.Positions[i], 1.f);
			const float Grow = FMath::Min(bGrass ? float(Tris) / FMath::Max(1, Kept) : FMath::Sqrt(float(Tris) / FMath::Max(1, Kept)), bGrass ? 5.f : 3.5f);
			// (which way a blade is wide: across its face and across the line from its foot to its tip)
			struct FBlade { FVector3f Face = FVector3f::ZeroVector, Lo = FVector3f(0, UE_MAX_FLT, 0), Hi = FVector3f(0, -UE_MAX_FLT, 0), Wide = FVector3f::ZeroVector; };
			TMap<int32, FBlade> Blades;
			if (bGrass)
			{
				for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3)
				{
					if (!Mid.Contains(Of[P.Indices[t]])) continue;
					FBlade& B = Blades.FindOrAdd(Of[P.Indices[t]]);
					const FVector3f& V0 = P.Positions[P.Indices[t]], & V1 = P.Positions[P.Indices[t + 1]], & V2 = P.Positions[P.Indices[t + 2]];
					FVector3f N = FVector3f::CrossProduct(V1 - V0, V2 - V0);
					B.Face += FVector3f::DotProduct(N, B.Face) < 0 ? -N : N;
					for (const FVector3f& V : { V0, V1, V2 }) { if (V.Y < B.Lo.Y) B.Lo = V; if (V.Y > B.Hi.Y) B.Hi = V; }
				}
				for (auto& B : Blades) B.Value.Wide = FVector3f::CrossProduct(B.Value.Face.GetSafeNormal(UE_SMALL_NUMBER * UE_SMALL_NUMBER), (B.Value.Hi - B.Value.Lo).GetSafeNormal(UE_SMALL_NUMBER * UE_SMALL_NUMBER)).GetSafeNormal();
			}
			for (int32 i = 0; i < Of.Num(); i++)
				if (const FVector4f* M = Mid.Find(Of[i])) { const FVector3f C = FVector3f(M->X, M->Y, M->Z) / M->W; const FVector3f D = P.Positions[i] - C; const FBlade* B = Blades.Find(Of[i]); Q.Positions[i] = B ? P.Positions[i] + B->Wide * FVector3f::DotProduct(D, B->Wide) * (Grow - 1) : C + D * Grow; }
			Q.Indices.Reset();
			for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3) if (Mid.Contains(Of[P.Indices[t]])) Q.Indices.Append({ P.Indices[t], P.Indices[t + 1], P.Indices[t + 2] });
		}
		else
			for (float Cell = Size / 400.f; Cell < Size / 6.f; Cell *= 1.35f)
			{
				TMap<FIntVector, int32> At;
				TArray<int32> To;
				To.SetNumUninitialized(P.Positions.Num());
				for (int32 i = 0; i < To.Num(); i++)
				{
					const FVector3f& V = P.Positions[i];
					To[i] = At.FindOrAdd(FIntVector(FMath::FloorToInt32(V.X / Cell), FMath::FloorToInt32(V.Y / Cell), FMath::FloorToInt32(V.Z / Cell)), i);
				}
				Q.Indices.Reset();
				TSet<FIntVector> Had;
				for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3)
				{
					const int32 A = To[P.Indices[t]], B = To[P.Indices[t + 1]], C = To[P.Indices[t + 2]];
					if (A == B || B == C || A == C) continue;
					bool bHad = false;
					Had.Add(A < B && A < C ? FIntVector(A, B, C) : B < C ? FIntVector(B, C, A) : FIntVector(C, A, B), &bHad);
					if (!bHad) Q.Indices.Append({ A, B, C });
				}
				if (Q.Indices.Num() / 3 <= Most) break;
			}
		Pack(Q);
		return Q;
	}

	// Where its trunk stands (the file's x and z): the file's own middle if its foot is there, or its foot's
	FVector2f Foot(const otg::FGlbModel& G, const TArray<otg::FGlbPart>& Parts)
	{
		FBox2f B(ForceInit);
		const float Top = G.Box.Min.Y + G.Box.GetSize().Y * .03f;
		for (const otg::FGlbPart& P : Parts) for (const FVector3f& V : P.Positions) if (V.Y <= Top) B += FVector2f(V.X, V.Z);
		if (!B.bIsValid) return FVector2f(G.Box.GetCenter().X, G.Box.GetCenter().Z);
		return B.IsInsideOrOn(FVector2f::ZeroVector) ? FVector2f::ZeroVector : B.GetCenter();
	}

	// The model as a mesh: cm, X right as you face it from behind (its front at +Y), its middle and foot at 0
	UStaticMesh* ModelMesh(const otg::mods::FThing& T)
	{
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*T.File);
		FMadeModel& X = MadeModels.FindOrAdd(T.File);
		if (X.Stamp != Stamp || X.Turn != T.Turn || (T.IsPlant() && (X.Scale != T.Scale || X.Sink != T.Sink))) { X = FMadeModel(); X.Stamp = Stamp; X.Turn = T.Turn; X.Scale = T.Scale; X.Sink = T.Sink; }
		if (X.bBad) return nullptr;
		if (X.Mesh.IsValid()) return X.Mesh.Get();
		const double T0 = FPlatformTime::Seconds();
		UMaterialInterface* Bases[] = { Load<UMaterialInterface>(TEXT("M_ModModel")), Load<UMaterialInterface>(TEXT("M_ModModelCut")), Load<UMaterialInterface>(TEXT("M_ModModelGlass")) };
		if (T.bTree)
		{
			Bases[0] = Load<UMaterialInterface>(TEXT("M_ModTreeBark"));
			Bases[1] = Bases[2] = Load<UMaterialInterface>(TEXT("M_ModTreeLeaf"));
		}
		if (T.bGrass) Bases[0] = Bases[1] = Bases[2] = Load<UMaterialInterface>(TEXT("M_ModGrass"));
		if (!Bases[0] && !T.bTurf) { UE_LOG(LogOTGModModels, Warning, TEXT("The materials for models aren't in the game: models from mods can't be drawn")); return nullptr; }
		otg::FGlbModel G;
		FString Problem;
		if (!otg::ReadGlbModel(T.File, G, Problem)) { X.bBad = true; return nullptr; }
		G.Turn(T.Turn);
		// (mown blades: one part, in the game's own turf's material. None of its pictures or colours)
		if (T.bTurf)
		{
			otg::FGlbPart One = Welded(G.Parts, G.Box);
			G.Triangles = One.Indices.Num() / 3;
			G.Parts = { MoveTemp(One) };
			G.Pictures.Reset();
			if (!G.Triangles) { X.bBad = true; return nullptr; }
		}
		const bool bBlades = T.bGrass || T.bTurf;

		// its pictures, each made once for what it's for (a colour, or numbers)
		int64 Bytes = 0;
		for (const TArray<uint8>& P : G.Pictures)
		{
			TSharedPtr<IImageWrapper> Img;
			int64 W = 0, H = 0;
			if (!P.Num() || !PicSize(P, Img, W, H)) continue;
			while (FMath::Max(W, H) > PicSide) { W /= 2; H /= 2; }
			Bytes += W * H * 4 * 4 / 3;
		}
		int32 Side = PicSide;
		for (; Bytes > PicBytes && Side > 256; Bytes /= 4) Side /= 2;
		TMap<int32, UTexture2D*> Pics[2];
		auto Pic = [&](int32 I, bool bColour) -> UTexture2D* {
			if (!G.Pictures.IsValidIndex(I)) return nullptr;
			if (UTexture2D** Have = Pics[bColour].Find(I)) return *Have;
			UTexture2D* P = PictureFrom(G.Pictures[I], bColour, Side);
			if (!P) UE_LOG(LogOTGModModels, Warning, TEXT("%s: picture %d isn't a PNG or JPEG the game can read, left out"), *T.File, I + 1);
			return Pics[bColour].Add(I, P);
		};

		// (a plant: as it is, then simpler and simpler. Anything else: only as it is)
		TArray<TArray<otg::FGlbPart>> Copies;
		TArray<float> Screens = { 1.f };
		Copies.Add(MoveTemp(G.Parts));
		int32 Had = G.Triangles;
		if (const int32 MostNear = T.bTurf ? T.MostTurf() : GrassNear; bBlades && Had > MostNear)
		{
			const float K = float(MostNear) / Had;
			Had = 0;
			for (otg::FGlbPart& P : Copies[0]) { P = Simpler(P, FMath::Max(24, FMath::RoundToInt32(P.Indices.Num() / 3 * K)), G.Box.GetSize().GetMax(), true); Had += P.Indices.Num() / 3; }
		}
		const int32 Near = Had;
		// (a bigger patch of mown blades fills more of the screen, and covers more ground)
		const float Wide = T.bTurf ? T.Tile / .2f : 1.f;
		if (T.IsPlant())
			for (const FFurther& F : T.bTurf ? TConstArrayView<FFurther>(FurtherTurf) : T.bGrass ? TConstArrayView<FFurther>(FurtherGrass) : TConstArrayView<FFurther>(Further))
			{
				const float K = FMath::Min(1.f, FMath::Clamp(F.Share * Near, float(F.Least), F.Most * FMath::Max(.25f, Wide * Wide)) / FMath::Max(1, Near));
				TArray<otg::FGlbPart> L;
				int32 N = 0;
				for (const otg::FGlbPart& P : Copies[0]) { L.Add(Simpler(P, FMath::Max(bBlades ? 8 : 24, FMath::RoundToInt32(P.Indices.Num() / 3 * K)), G.Box.GetSize().GetMax(), bBlades)); N += L.Last().Indices.Num() / 3; }
				if (N * 4 > Had * 3) continue;   // (hardly any fewer)
				Had = N;
				Copies.Add(MoveTemp(L));
				Screens.Add(F.Screen * Wide);
			}
		const TArray<otg::FGlbPart>& Own = Copies[0];

		UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage());
		FVector3f Mid(G.Box.GetCenter().X, G.Box.Min.Y, G.Box.GetCenter().Z);
		float Cm = 100.f;
		if (T.IsPlant())
		{
			FVector2f At = T.bGrass ? FVector2f(Mid.X, Mid.Z) : T.bTurf ? FVector2f::ZeroVector : Foot(G, Own);
			if (T.bTurf)   // (the middle of its blades' feet: it's laid as a tile)
			{
				FBox2f Feet(ForceInit);
				for (const FVector3f& V : Own[0].Positions) if (V.Y <= G.Box.Min.Y + G.Box.GetSize().Y * .15f) Feet += FVector2f(V.X, V.Z);
				At = Feet.GetCenter();
			}
			Cm *= T.Scale;
			// (grass: a little into the ground, which is never quite as flat as its foot)
			Mid = FVector3f(At.X, G.Box.Min.Y + T.Sink / FMath::Max(T.Scale, 1e-6f) + (bBlades ? G.Box.GetSize().Y * .04f : 0.f), At.Y);
		}
		TArray<FMeshDescription> MDs;
		MDs.SetNum(Copies.Num());
		for (int32 c = 0; c < Copies.Num(); c++)
		{
		const TArray<otg::FGlbPart>& Parts = Copies[c];
		FMeshDescription& MD = MDs[c];
		FStaticMeshAttributes Attr(MD);
		Attr.Register();
		auto Pos = Attr.GetVertexPositions();
		auto Nrm = Attr.GetVertexInstanceNormals();
		auto Tan = Attr.GetVertexInstanceTangents();
		auto Sign = Attr.GetVertexInstanceBinormalSigns();
		auto UV = Attr.GetVertexInstanceUVs();
		UV.SetNumChannels(T.IsPlant() ? 4 : 3);
		auto Slot = Attr.GetPolygonGroupMaterialSlotNames();
		int32 Points = 0, Tris = 0;
		for (const otg::FGlbPart& P : Parts) { Points += P.Positions.Num(); Tris += P.Indices.Num() / 3; }
		MD.ReserveNewVertices(Points);
		MD.ReserveNewVertexInstances(Points);
		MD.ReserveNewTriangles(Tris);
		for (int32 k = 0; k < Parts.Num(); k++)
		{
			const otg::FGlbPart& P = Parts[k];
			const FName Name(*FString::Printf(TEXT("Part%d"), k));
			if (!c && T.bTurf) Mesh->GetStaticMaterials().Add(FStaticMaterial(UMaterial::GetDefaultMaterial(MD_Surface), Name));
			else if (!c)
			{
			const otg::FGlbMaterial M = G.Materials.IsValidIndex(P.Material) ? G.Materials[P.Material] : otg::FGlbMaterial();
			UMaterialInterface* Base = Bases[int32(M.Mode)] ? Bases[int32(M.Mode)] : Bases[0];
			UMaterialInstanceDynamic* I = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
			I->SetVectorParameterValue(TEXT("BaseTint"), M.Base);
			I->SetVectorParameterValue(TEXT("Glow"), M.Glow);
			I->SetScalarParameterValue(TEXT("Metal"), M.Metal);
			I->SetScalarParameterValue(TEXT("Rough"), M.Rough);
			I->SetScalarParameterValue(TEXT("Cut"), M.Cut);
			if (UTexture2D* Q = Pic(M.BasePic, true)) I->SetTextureParameterValue(TEXT("BasePic"), Q);
			if (UTexture2D* Q = Pic(M.MetalRoughPic, false)) I->SetTextureParameterValue(TEXT("MetalRoughPic"), Q);
			if (UTexture2D* Q = Pic(M.GlowPic, true)) I->SetTextureParameterValue(TEXT("GlowPic"), Q);
			if (UTexture2D* Q = Pic(M.BumpPic, false)) { I->SetTextureParameterValue(TEXT("BumpPic"), Q); I->SetScalarParameterValue(TEXT("Bump"), M.Bump); }

			I->SetScalarParameterValue(TEXT("PicSide"), M.BasePic >= 0 ? float(Side) : 0.f);
			Mesh->GetStaticMaterials().Add(FStaticMaterial(I, Name));
			}
			if (!P.Indices.Num()) continue;
			const FPolygonGroupID Grp = MD.CreatePolygonGroup();
			Slot[Grp] = Name;
			TArray<FVertexInstanceID> Inst;
			Inst.SetNumUninitialized(P.Positions.Num());
			const TArray<FOnBlade> Blade = T.bTurf ? OnBlades(P) : TArray<FOnBlade>();
			// (how far a mown blade's face is turned up to the sky, as make_turf.py's "up": the shorter the cut, the more it's
			// lit as the ground is, the rough least)
			const float SkyUp = T.Height > .06f ? .6f : .95f;
			for (int32 i = 0; i < P.Positions.Num(); i++)
			{
				// (the file's y up to Unreal's z up: y and z change places, which its left-handed axes undo)
				const FVector3f Q = (P.Positions[i] - Mid) * Cm;
				const FVertexID V = MD.CreateVertex();
				Pos[V] = FVector3f(Q.X, Q.Z, Q.Y);
				const FVertexInstanceID VI = MD.CreateVertexInstance(V);
				// (grass: turned half way up, so a clump is lit as the ground it stands on is, not card by card)
				const FVector3f N = T.bGrass ? (P.Normals[i] + FVector3f(0, 1.2f, 0)).GetSafeNormal(UE_SMALL_NUMBER, FVector3f(0, 1, 0))
					: T.bTurf ? FMath::Lerp(P.Normals[i].Y < 0 ? -P.Normals[i] : P.Normals[i], FVector3f(0, 1, 0), SkyUp).GetSafeNormal(UE_SMALL_NUMBER, FVector3f(0, 1, 0)) : P.Normals[i];
				Nrm[VI] = FVector3f(N.X, N.Z, N.Y);
				Tan[VI] = FVector3f(P.Tangents[i].X, P.Tangents[i].Z, P.Tangents[i].Y);
				// (a cross product turns about when two axes change places)
				Sign[VI] = -P.Tangents[i].W;
				UV.Set(VI, 0, P.UVs[i]);
				UV.Set(VI, 1, FVector2f(P.Colors[i].R, P.Colors[i].G));
				UV.Set(VI, 2, FVector2f(P.Colors[i].B, P.Colors[i].A));
				if (T.bTurf)
				{
					UV.Set(VI, 0, FVector2f(Blade[i].Up, Blade[i].Rand));
					UV.Set(VI, 1, FVector2f(Blade[i].Rand > .99f ? 1.f : 0.f, 0.f));   // (one in a hundred dry)
					UV.Set(VI, 2, (Blade[i].Foot - FVector2f(Mid.X, Mid.Z)) * Cm / 100.f);
				}
				if (T.IsPlant()) UV.Set(VI, 3, FVector2f(Q.Y / 100.f, T.Height));   // (how high up it is, and how tall it all is, for the wind: m)
				Inst[i] = VI;
			}
			for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3) MD.CreateTriangle(Grp, { Inst[P.Indices[t]], Inst[P.Indices[t + 1]], Inst[P.Indices[t + 2]] });
		}
		}
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		TArray<const FMeshDescription*> All;
		for (const FMeshDescription& MD : MDs) All.Add(&MD);
		if (!Mesh->BuildFromMeshDescriptions(All, Params)) { X.bBad = true; return nullptr; }
		if (FStaticMeshRenderData* R = Mesh->GetRenderData()) for (int32 c = 0; c < Screens.Num(); c++) R->ScreenSize[c].Default = Screens[c];
		X.Mesh = Mesh;
		UE_LOG(LogOTGModModels, Display, TEXT("Mod model %s: %d triangles, %d materials, %d pictures (%d a side at most), %.2f x %.2f x %.2f m (%.0f ms)"), *T.Type, G.Triangles, Own.Num(), Pics[0].Num() + Pics[1].Num(), Side,
			T.Width, T.Depth, T.Height, (FPlatformTime::Seconds() - T0) * 1000);
		if (T.IsPlant()) UE_LOG(LogOTGModModels, Display, TEXT("  further off: %s triangles"), *FString::JoinBy(MDs, TEXT(", "), [](const FMeshDescription& MD) { return FString::FromInt(MD.Triangles().Num()); }));
		return Mesh;
	}

	// An outline stood up as a block, from one height to another (export frame, metres)
	void Block(otg::architecture::FBuilder& B, const TArray<FVector2D>& P, double Lo, double Hi, const FLinearColor& C)
	{
		using otg::architecture::EFinish;
		using otg::architecture::FBuilder;
		FVector2D Mid = FVector2D::ZeroVector;
		for (const FVector2D& Q : P) Mid += Q / P.Num();
		auto Put = [&](FVector V0, FVector V1, FVector V2, FVector V3, const FVector& Out) {
			const bool bTri = V2 == V3;
			if (FVector::DotProduct(FVector::CrossProduct(V1 - V0, V2 - V0), Out) < 0) { Swap(V0, V1); if (!bTri) Swap(V2, V3); }
			B.Face(V0, V1, V2, V3, C, EFinish::Plaster, Lo, Lo, Hi);
		};
		for (int32 i = 0; i < P.Num(); i++)
		{
			const FVector2D A = P[i], E = P[(i + 1) % P.Num()], Out = (A + E) / 2 - Mid;
			Put(FBuilder::Point(A, Lo), FBuilder::Point(E, Lo), FBuilder::Point(E, Hi), FBuilder::Point(A, Hi), FVector(Out.X, 0, Out.Y));
			const FVector T = FBuilder::Point(Mid, Hi);
			Put(FBuilder::Point(A, Hi), FBuilder::Point(E, Hi), T, T, FVector(0, 1, 0));
		}
	}
}

UStaticMesh* otg::ModPlantMesh(const mods::FThing& T) { return ModelMesh(T); }

bool otg::IsModMesh(const UStaticMesh* Mesh) { return Mesh && Mesh->GetOutermost() == GetTransientPackage(); }

bool FOTGCourseProps::BuildModded(const FOTGPlacedBuilding& P, TArray<UStaticMeshComponent*>& Out)
{
	if (!Course->Data) return false;
	auto Exp = [&](const FVector2D& Q) { return FVector2D(Q.X - Course->Data->HeightX0, Course->Data->HeightZ1 - Q.Y); };
	const FVector2D C = Exp(P.At());
	TArray<FVector2D> Foot;
	for (const FVector2D& Q : P.Footprint()) Foot.Add(Exp(Q));
	// the ground under it, along its edges and at its middle
	double Lo = BuildingGroundAt(C), Hi = Lo;
	for (int32 i = 0; i < Foot.Num(); i++)
	{
		const FVector2D A = Foot[i], B = Foot[(i + 1) % Foot.Num()];
		const int32 N = FMath::Clamp(FMath::CeilToInt((B - A).Size() / 2.), 1, 60);
		for (int32 k = 0; k < N; k++) { const double G = BuildingGroundAt(FMath::Lerp(A, B, double(k) / N)); Lo = FMath::Min(Lo, G); Hi = FMath::Max(Hi, G); }
	}
	const double Stand = P.bObject ? Lo : Hi;
	const otg::mods::FThing* T = otg::mods::Thing(P.Type);
	UStaticMesh* Mesh = T ? ModelMesh(*T) : nullptr;
	auto Blocks = [&](double From, double To, const FLinearColor& Col) {
		otg::FGlbMesh G;
		otg::architecture::FBuilder B{ G, *this };
		Block(B, Foot, From, To, Col);
		if (UStaticMeshComponent* X = DrawPlaced(G)) Out.Add(X);
	};
	if (!Mesh)
	{
		UE_LOG(LogOTGModModels, Display, TEXT("%s isn't here: something its size in its place"), *P.Type);
		if (P.bObject)
		{
			// (one the ball goes through leaves nothing: a block it flew through would look wrong)
			if (P.bSolid && P.HeightM() > 0.02) Blocks(Lo - .1, Lo + P.HeightM(), FLinearColor(.3f, .285f, .255f));
			return true;
		}
		FOTGPlacedBuilding S = P;
		const double Area = P.Width * P.Depth;
		S.Type = Area > 400 ? TEXT("clubhouse") : Area > 60 ? TEXT("house") : TEXT("shed");
		S.Shape.Reset();
		S.Storeys = FOTGPlacedBuilding::MaxStoreys(S.Type) > 1 ? FMath::Clamp(FMath::RoundToInt32(P.HeightM() / 4.0), 1, FOTGPlacedBuilding::MaxStoreys(S.Type)) : 0;
		UStaticMeshComponent* X = BuildPlaced(S);
		if (X) Out.Add(X);
		return X != nullptr;
	}
	const double K = double(P.Width) / FMath::Max(double(T->Width), .001), S = T->Scale * K;
	if (!P.bObject && Hi - Lo > .12) Blocks(Lo - .4, Hi + .02, FLinearColor(.3f, .285f, .255f));
	UStaticMeshComponent* X = NewObject<UStaticMeshComponent>(Course);
	X->SetStaticMesh(Mesh);
	X->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	X->SetMobility(EComponentMobility::Movable);
	X->SetupAttachment(Course->GetRootComponent());
	// (its front, +Y in the mesh, is south unturned)
	X->SetWorldTransform(FTransform(FRotator(0, P.Yaw + 180, 0), Course->Data->LevelOrigin + FVector(C.X, C.Y, Stand - T->Sink * K) * 100.0, FVector(S)));
	// (small things aren't worth drawing far off)
	if (P.bObject) X->SetCullDistance(float(FMath::Clamp(FMath::Max3(double(P.Width), double(P.Depth), P.HeightM()) * 25000.0, 15000.0, 300000.0)));
	X->RegisterComponent();
	Course->Parts.Add(X);
	Out.Add(X);
	return true;
}
