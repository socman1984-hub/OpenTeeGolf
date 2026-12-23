// The houses round a course drawn by the Hearthline Homes plugin (Plugins/HearthlineHomes) in place
// of the export's plain blocks (props_building.glb, AOTGRuntimeCourse::BuildProps).
//
// - Which buildings: play.json's solids (the map's footprints, the ones the ball hits) that are
//   houses, guessed as the web version's buildingtypes.js classifyBuildings guesses them - the map's
//   building tag (house, detached, residential ...; or none), not the clubhouse (of the big ones,
//   the closest to where the round starts and turns), not a shed (tiny), not a car (low) - and
//   that a house fits: 60 to 650 m², 6 to 40 m a side, mostly filling the rectangle round it.
// - Each one: the rectangle round its footprint (the smallest), its front the side facing away
//   from the course (gardens back onto the fairways); a Hearthline style for its shape and height
//   (wide: ranch, colonial, Cape Cod, modern, split level; deep: craftsman, farmhouse, cottage), the
//   style's own house made from a seed of the building's key (so it's the same house every time),
//   then stretched to the rectangle. It stands on the lowest ground under it, its foundation
//   raised to the highest. Foundation shrubs; no lot (the photo has the lawn and the drive), no
//   collision (the ball's buildings are play.json's).
// - Hearthline makes a house as a dynamic mesh. Drawn so, each would be a dynamic mesh in the ray
//   tracing scene and the Lumen scene left out of both (OTGWater.cpp's procedural meshes: ~100 ms
//   a frame). So each is made once on one Hearthline actor, its mesh copied out, and the houses
//   merged - by the 300 m square they stand in - into static meshes made here, one section per
//   Hearthline surface.
// - The export's own blocks under them go (BuildProps); the other buildings stay as they were.
//
// -oldhouses: the export's own buildings everywhere, as before.

#include "World/OTGRuntimeCourse.h"
#include "Course/OTGCourseData.h"
#include "World/OTGArchitecture.h"
#include "World/OTGScenery.h"
#include "World/OTGClubhouse.h"

#include "HearthlineHouse.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "MeshDescription.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGHouses, Log, All);

namespace
{
	// (a house's footprint: up to 1200 m2 - the big homes round courses in Florida and the like, 800-1000 m2
	// with their garages and covered terraces, stood as plain blocks past 650. Past BigAreaM2 only
	// squarish ones, no longer than BigAspect to one: a long strip that size is a row of condos)
	constexpr double MinAreaM2 = 60, MaxAreaM2 = 1200, BigAreaM2 = 650, BigAspect = 2.2;
	constexpr double MinSideM = 6, MaxSideM = 45;
	constexpr double MaxOutlineSideM = 60;              // (a house built along its outline: OutlineBoxes)
	constexpr double MinFill = 0.55;                    // (of the rectangle round it: L and T shapes, not odd ones)
	constexpr double MinHeightM = 2.5;                  // (lower: a parked car's box)
	constexpr double TwoStoreyM = 7.5;                  // (taller: a two-storey style only)
	constexpr double CellM = 300;                       // (the houses merged by squares this size)
	constexpr double MaxRiseCm = 250;                   // (the foundation's most: on steeper ground the block stays)

	// buildingtypes.js FROM_TAG: what the map's tag says it is ("" - nothing, or a building of no kind)
	FString TagType(const FString& Tag)
	{
		static const TMap<FString, FString> M = {
			{ TEXT("house"), TEXT("house") }, { TEXT("detached"), TEXT("house") }, { TEXT("residential"), TEXT("house") }, { TEXT("semidetached_house"), TEXT("house") },
			{ TEXT("terrace"), TEXT("house") }, { TEXT("bungalow"), TEXT("house") }, { TEXT("cabin"), TEXT("house") }, { TEXT("villa"), TEXT("house") },
			{ TEXT("farm"), TEXT("house") }, { TEXT("static_caravan"), TEXT("house") },
			{ TEXT("apartments"), TEXT("commercial") }, { TEXT("dormitory"), TEXT("commercial") }, { TEXT("garage"), TEXT("garage") }, { TEXT("garages"), TEXT("garage") },
			{ TEXT("shed"), TEXT("shed") }, { TEXT("hut"), TEXT("shed") }, { TEXT("storage_tank"), TEXT("shed") }, { TEXT("service"), TEXT("shed") },
			{ TEXT("toilets"), TEXT("shed") }, { TEXT("kiosk"), TEXT("shed") }, { TEXT("barn"), TEXT("barn") }, { TEXT("farm_auxiliary"), TEXT("barn") },
			{ TEXT("stable"), TEXT("barn") }, { TEXT("cowshed"), TEXT("barn") }, { TEXT("greenhouse"), TEXT("barn") }, { TEXT("roof"), TEXT("porch") },
			{ TEXT("carport"), TEXT("porch") }, { TEXT("shelter"), TEXT("porch") }, { TEXT("pavilion"), TEXT("porch") }, { TEXT("canopy"), TEXT("porch") },
			{ TEXT("clubhouse"), TEXT("clubhouse") },
			{ TEXT("commercial"), TEXT("commercial") }, { TEXT("retail"), TEXT("commercial") }, { TEXT("industrial"), TEXT("commercial") }, { TEXT("warehouse"), TEXT("commercial") },
			{ TEXT("office"), TEXT("commercial") }, { TEXT("school"), TEXT("commercial") }, { TEXT("hotel"), TEXT("commercial") }, { TEXT("church"), TEXT("commercial") },
			{ TEXT("civic"), TEXT("commercial") }, { TEXT("public"), TEXT("commercial") }, { TEXT("hospital"), TEXT("commercial") }, { TEXT("university"), TEXT("commercial") },
			{ TEXT("kindergarten"), TEXT("commercial") }, { TEXT("sports_hall"), TEXT("commercial") }, { TEXT("government"), TEXT("commercial") }, { TEXT("supermarket"), TEXT("commercial") },
		};
		const FString* T = M.Find(Tag.ToLower());
		return T ? *T : FString();   // (yes, building, anything else: guessed from its size, as the web version does)
	}

	struct FFoot
	{
		TArray<FVector2D> Pts;   // (course metres, x east, z north; not closed)
		double Area = 0, H = 0;
		FVector2D Centroid = FVector2D::ZeroVector;
		FString Type;
		int32 Solid = INDEX_NONE;   // (which of the course's buildings)
	};

	void Info(FFoot& F)
	{
		double A = 0, Cx = 0, Cz = 0;
		const int32 N = F.Pts.Num();
		for (int32 i = 0; i < N; i++)
		{
			const FVector2D& P = F.Pts[i];
			const FVector2D& Q = F.Pts[(i + 1) % N];
			const double C = P.X * Q.Y - Q.X * P.Y;
			A += C; Cx += (P.X + Q.X) * C; Cz += (P.Y + Q.Y) * C;
		}
		if (FMath::Abs(A) < 1e-6)
		{
			FVector2D S = FVector2D::ZeroVector;
			for (const FVector2D& P : F.Pts) S += P;
			F.Centroid = S / FMath::Max(N, 1);
			F.Area = 0;
			return;
		}
		F.Area = FMath::Abs(A) / 2;
		F.Centroid = FVector2D(Cx / (3 * A), Cz / (3 * A));
	}

	// The smallest rectangle round the points: centre, its axis U (V square to it), half sizes along each
	struct FRect { FVector2D C, U, V; double HalfU = 0, HalfV = 0; };

	// A footprint one box can't stand for - an L, Z or U shape, or a big home - as the boxes along its
	// outline: in the house's own frame (metres, X to its front, Y to its right, from C), the outline on
	// a half-metre grid and the largest rectangles taken from it in turn, each at least 4 m a side, up to
	// six, until nine-tenths of it is covered. None if that leaves more than a fifth of it out.
	struct FBoxM { double X0, X1, Y0, Y1; };
	TArray<FBoxM> OutlineBoxes(const TArray<FVector2D>& Pts, const FVector2D& C, const FVector2D& Fwd, const FVector2D& Right)
	{
		constexpr double G = 0.5, MinSide = 4, MinArea = 12;
		TArray<FVector2D> L;
		double X0 = TNumericLimits<double>::Max(), X1 = -X0, Y0 = X0, Y1 = -X0;
		for (const FVector2D& P : Pts)
		{
			const FVector2D Q(FVector2D::DotProduct(P - C, Fwd), FVector2D::DotProduct(P - C, Right));
			L.Add(Q);
			X0 = FMath::Min(X0, Q.X); X1 = FMath::Max(X1, Q.X); Y0 = FMath::Min(Y0, Q.Y); Y1 = FMath::Max(Y1, Q.Y);
		}
		const int32 NX = FMath::CeilToInt((X1 - X0) / G), NY = FMath::CeilToInt((Y1 - Y0) / G);
		if (NX < 2 || NY < 2 || NX * NY > 40000) return {};
		TArray<uint8> In;
		In.Init(0, NX * NY);
		int32 Total = 0;
		for (int32 j = 0; j < NY; j++)
			for (int32 i = 0; i < NX; i++)
			{
				const double x = X0 + (i + 0.5) * G, y = Y0 + (j + 0.5) * G;
				bool bIn = false;
				for (int32 a = 0, b = L.Num() - 1; a < L.Num(); b = a++)
					if ((L[a].Y > y) != (L[b].Y > y) && x < (L[b].X - L[a].X) * (y - L[a].Y) / (L[b].Y - L[a].Y) + L[a].X) bIn = !bIn;
				if (bIn) { In[j * NX + i] = 1; Total++; }
			}
		TArray<FBoxM> Out;
		int32 Covered = 0;
		const int32 MinCells = FMath::CeilToInt(MinSide / G);
		TArray<int32> H, S;
		while (Out.Num() < 6 && Covered < Total * 0.9)
		{
			// (the largest rectangle of cells still in: each row's column heights, a stack of rising ones)
			H.Init(0, NX);
			int32 Best = 0, Bi0 = 0, Bi1 = 0, Bj0 = 0, Bj1 = 0;
			for (int32 j = 0; j < NY; j++)
			{
				for (int32 i = 0; i < NX; i++) H[i] = In[j * NX + i] ? H[i] + 1 : 0;
				S.Reset();
				for (int32 i = 0; i <= NX; i++)
				{
					const int32 h = i < NX ? H[i] : 0;
					while (S.Num() && H[S.Last()] >= h)
					{
						const int32 Hh = H[S.Pop()], Left = S.Num() ? S.Last() + 1 : 0, W = i - Left;
						if (Hh >= MinCells && W >= MinCells && Hh * W > Best) { Best = Hh * W; Bi0 = Left; Bi1 = i - 1; Bj0 = j - Hh + 1; Bj1 = j; }
					}
					S.Push(i);
				}
			}
			if (Best * G * G < MinArea) break;
			for (int32 j = Bj0; j <= Bj1; j++) for (int32 i = Bi0; i <= Bi1; i++) In[j * NX + i] = 0;
			Covered += Best;
			Out.Add({ X0 + Bi0 * G, X0 + (Bi1 + 1) * G, Y0 + Bj0 * G, Y0 + (Bj1 + 1) * G });
		}
		if (Covered < Total * 0.8) return {};
		return Out;
	}

	FRect MinRect(const TArray<FVector2D>& In)
	{
		// (the convex hull: monotone chain)
		TArray<FVector2D> P = In;
		P.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		auto Cross = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
		TArray<FVector2D> H;
		for (int32 i = 0; i < P.Num(); i++)
		{
			while (H.Num() >= 2 && Cross(H[H.Num() - 2], H.Last(), P[i]) <= 0) H.Pop();
			H.Add(P[i]);
		}
		for (int32 i = P.Num() - 2, Lo = H.Num() + 1; i >= 0; i--)
		{
			while (H.Num() >= Lo && Cross(H[H.Num() - 2], H.Last(), P[i]) <= 0) H.Pop();
			H.Add(P[i]);
		}
		if (H.Num() > 1) H.Pop();
		FRect Best;
		double BestA = TNumericLimits<double>::Max();
		for (int32 i = 0; i < H.Num(); i++)
		{
			const FVector2D E = H[(i + 1) % H.Num()] - H[i];
			if (E.SizeSquared() < 1e-6) continue;
			const FVector2D U = E.GetSafeNormal(), V(-U.Y, U.X);
			double U0 = TNumericLimits<double>::Max(), U1 = -U0, V0 = U0, V1 = -U0;
			for (const FVector2D& Q : H)
			{
				const double a = FVector2D::DotProduct(Q, U), b = FVector2D::DotProduct(Q, V);
				U0 = FMath::Min(U0, a); U1 = FMath::Max(U1, a); V0 = FMath::Min(V0, b); V1 = FMath::Max(V1, b);
			}
			const double Ar = (U1 - U0) * (V1 - V0);
			if (Ar < BestA)
			{
				BestA = Ar;
				Best.U = U; Best.V = V; Best.HalfU = (U1 - U0) / 2; Best.HalfV = (V1 - V0) / 2;
				Best.C = U * ((U0 + U1) / 2) + V * ((V0 + V1) / 2);
			}
		}
		return Best;
	}

	constexpr float GlassRoughness = 0.32f;   // (the windows' glass, as drawn: see Drawn below)

	// Extra sections of the merged mesh, leaving the plugin's own houses intact.
	enum EHouseFinish : int32
	{
		Shingle = FHearthlineMaterialSet::NumSlots, StandingSeam, Terracotta,
		CedarShake, Limestone, RoofMembrane, FinishCount
	};
	const TCHAR* const Finishes[] = { TEXT("ArchitecturalShingles"), TEXT("StandingSeam"),
		TEXT("Terracotta"), TEXT("CedarShake"), TEXT("Limestone"), TEXT("RoofMembrane") };
	static_assert(UE_ARRAY_COUNT(Finishes) == FinishCount - Shingle);

	// Vertex buffer bytes. Hearthline paint and the brick material decode sRGB.
	// Shingles and cedar use linear multipliers on the original texture.
	struct FHouseColour
	{
		const TCHAR* Name;
		FColor Tint;
		float Weight;
		FVector4f Vertex() const
		{
			// BuildFromMeshDescriptions encodes the vertex colours back to sRGB.
			const FLinearColor C = FLinearColor::FromSRGBColor(Tint);
			return FVector4f(C.R, C.G, C.B, 1.f);
		}
	};
	const FHouseColour ShingleColours[] = {
		{ TEXT("Charcoal"),       FColor( 72,  74,  78), 4.f },
		{ TEXT("Pewter"),         FColor(240, 245, 250), 3.f },
		{ TEXT("Weathered Wood"), FColor(218, 162, 112), 3.f },
		{ TEXT("Chestnut"),       FColor(137,  68,  36), 2.f },
		{ TEXT("Slate Blue"),     FColor( 79, 125, 194), 2.f },
		{ TEXT("Driftwood"),      FColor(163, 147, 128), 3.f },
		{ TEXT("Forest Green"),   FColor( 67, 126,  84), 1.f },
		{ TEXT("Redwood"),        FColor(174,  57,  39), 1.f },
	};
	const FHouseColour SidingColours[] = {
		{ TEXT("Oyster White"),   FColor(244, 242, 230), 4.f },
		{ TEXT("Warm Linen"),     FColor(224, 207, 174), 3.f },
		{ TEXT("Sandstone"),      FColor(183, 154, 121), 2.f },
		{ TEXT("Fog Gray"),       FColor(177, 188, 191), 3.f },
		{ TEXT("Sage"),           FColor(150, 162, 130), 3.f },
		{ TEXT("Juniper"),        FColor( 63,  92,  79), 2.f },
		{ TEXT("Coastal Blue"),   FColor(103, 143, 169), 3.f },
		{ TEXT("Deep Navy"),      FColor( 42,  64,  90), 2.f },
		{ TEXT("Barn Red"),       FColor(137,  57,  48), 1.f },
		{ TEXT("Graphite"),       FColor( 72,  77,  81), 2.f },
		{ TEXT("Clay"),           FColor(167, 114,  85), 1.f },
		{ TEXT("Buttercream"),    FColor(237, 213, 151), 1.f },
	};
	const FHouseColour BrickColours[] = {
		{ TEXT("Colonial Red"),   FColor(157,  74,  53), 4.f },
		{ TEXT("Burnt Sienna"),   FColor(185, 101,  61), 3.f },
		{ TEXT("Merlot"),         FColor(111,  51,  50), 2.f },
		{ TEXT("Cocoa"),          FColor(104,  73,  59), 2.f },
		{ TEXT("Buff"),           FColor(194, 155, 105), 2.f },
		{ TEXT("Smokestone"),     FColor(129, 124, 115), 2.f },
		{ TEXT("Ivory"),          FColor(215, 201, 172), 1.f },
		{ TEXT("Ironspot"),       FColor( 70,  65,  64), 1.f },
	};
	const FHouseColour CedarColours[] = {
		{ TEXT("Honey"),          FColor(255, 215, 164), 3.f },
		{ TEXT("Silvered"),       FColor(108, 162, 237), 2.f },
		{ TEXT("Walnut"),         FColor( 72,  52,  45), 2.f },
		{ TEXT("Russet"),         FColor(176,  86,  58), 2.f },
		{ TEXT("Moss"),           FColor( 68, 112, 112), 1.f },
		{ TEXT("Weathered Oak"),  FColor(140, 153, 159), 2.f },
	};

	// Keep the three paints together. A scheme can exclude wall hues on
	// either the main facade or secondary surfaces (e.g. a brick chimney).
	enum EWallHue : uint8 { RedWall = 1, BlueWall = 2, GreenWall = 4 };
	uint8 WallHue(FColor C)
	{
		if (C.R > C.G + 34 && C.R > C.B + 42) return RedWall;
		if (C.B > C.R + 24) return BlueWall;
		if (C.G > C.R + 10 && C.G > C.B + 10) return GreenWall;
		return 0;
	}

	struct FHouseAccents
	{
		const TCHAR* Name;
		uint32 Trim, Shutters, Door; // opaque sRGB, AARRGGBB
		uint8 MinWall, MaxWall, Avoid;
	};
	const FHouseAccents Accents[] = {
		// Dark siding, brick and cedar. Pale shutters outline the windows.
		{ TEXT("Lighthouse"), 0xfffaf6eb, 0xffbbc8c9, 0xffa3372e,   0, 116, RedWall },
		{ TEXT("Flax"),       0xfff3e6cc, 0xffc5b89e, 0xff284c43,   0, 122, 0 },
		{ TEXT("Pearl"),      0xffe5e6e0, 0xfffaf7ed, 0xff28576a,   0, 135, GreenWall },
		{ TEXT("Hearth"),     0xfff2eada, 0xffd8c9ab, 0xff934728,   0, 125, RedWall },
		{ TEXT("Drift"),      0xffdfd8cc, 0xfff6f1e6, 0xff29303a,   0, 124, 0 },
		{ TEXT("Bay"),        0xfff9f8ef, 0xffbac2b1, 0xff176460,   0, 108, GreenWall },
		// Midtones and masonry. Dark shutters paired with light casing.
		{ TEXT("Carriage"),   0xfff5f0e4, 0xff292d30, 0xff203e56,  76, 212, 0 },
		{ TEXT("Cypress"),    0xffefe3cb, 0xff203d34, 0xff683c26,  98, 222, BlueWall },
		{ TEXT("Port"),       0xfff6f6f0, 0xff1d3148, 0xff872c34, 100, 232, RedWall },
		{ TEXT("Oak"),        0xffe3d6bd, 0xff43352c, 0xff854b27, 104, 174, 0 },
		{ TEXT("Iron"),       0xffe0e2e0, 0xff222629, 0xff316765,  82, 183, 0 },
		{ TEXT("Orchard"),    0xfff7edda, 0xff343935, 0xffa73023,  98, 220, RedWall },
		{ TEXT("Mariner"),    0xfffaf8ee, 0xff293c49, 0xffbc792b, 110, 210, RedWall },
		{ TEXT("Briar"),      0xffece6db, 0xff3f302f, 0xff4b5841, 105, 192, BlueWall },
		// Light walls can take deeper trim and brighter door colours.
		{ TEXT("Slate"),      0xff525d64, 0xff253443, 0xffa44a2d, 175, 255, RedWall },
		{ TEXT("Magnolia"),   0xffc4bba8, 0xff303435, 0xff752635, 206, 255, RedWall },
		{ TEXT("Foundry"),    0xff373b3d, 0xff485052, 0xffbb7846, 175, 255, 0 },
		{ TEXT("Seagrass"),   0xffabb7af, 0xff38564c, 0xff274641, 203, 255, BlueWall },
		{ TEXT("Harbor"),     0xffa4acb2, 0xff36556c, 0xff1b555d, 199, 255, GreenWall },
		{ TEXT("Chestnut"),   0xff66594d, 0xff3c322c, 0xffab633d, 165, 255, 0 },
	};

	// Use the footprint seed for a repeatable choice. Within 40 m prefer an
	// unused shade. In a dense block reuse the one that's farthest away.
	struct FNeighbourPalette
	{
		struct FChoice { FVector2D Centre; int32 Colour; };
		TMap<FIntPoint, TArray<FChoice>> Blocks;

		template <int32 Count>
		const FHouseColour& Pick(const FHouseColour (&Colours)[Count], const FVector2D& Centre, int32 Seed)
		{
			return Pick(Colours, Centre, Seed, [](const FHouseColour& C) { return C.Weight; });
		}

		template <typename T, int32 Count, typename WeightFn>
		const T& Pick(const T (&Colours)[Count], const FVector2D& Centre, int32 Seed, WeightFn WeightFor)
		{
			constexpr double Range = 40.0;
			const FIntPoint Block(FMath::FloorToInt(Centre.X / Range), FMath::FloorToInt(Centre.Y / Range));
			double Nearest[Count];
			for (double& D : Nearest) D = Range * Range;
			for (int32 Y = -1; Y <= 1; ++Y)
				for (int32 X = -1; X <= 1; ++X)
					if (const TArray<FChoice>* Nearby = Blocks.Find(Block + FIntPoint(X, Y)))
						for (const FChoice& R : *Nearby)
							Nearest[R.Colour] = FMath::Min(Nearest[R.Colour], FVector2D::DistSquared(Centre, R.Centre));

			FRandomStream Rng(Seed);
			int32 Best = INDEX_NONE;
			float Weight = 0;
			for (int32 I = 0; I < Count; ++I)
			{
				const float W = WeightFor(Colours[I]);
				if (W <= 0 || (Best != INDEX_NONE && Nearest[I] < Nearest[Best])) continue;
				if (Best == INDEX_NONE || Nearest[I] > Nearest[Best]) Weight = 0;
				Weight += W;
				if (Rng.FRand() * Weight < W) Best = I;
			}
			if (!ensure(Best != INDEX_NONE)) return Colours[0];
			Blocks.FindOrAdd(Block).Add(FChoice{ Centre, Best });
			return Colours[Best];
		}
	};

	FColor MainWallColour(const AHearthlineHouse& H,
		const FHouseColour* Paint, const FHouseColour* Brick, const FHouseColour* Stain)
	{
		// Use the main cladding for contrast, so a chimney cannot turn a
		// light house into a dark one. Cedar colours multiply the texture.
		FColor Wall = H.WallColor.ToFColorSRGB();
		if (H.Cladding == EHearthlineCladding::Brick)
			Wall = Brick ? Brick->Tint : FColor(157, 74, 53);
		else if (H.Cladding == EHearthlineCladding::FieldStone)
			Wall = FColor(162, 153, 139);
		else if (H.Cladding == EHearthlineCladding::LapSiding && Stain)
		{
			const FLinearColor Wood = FLinearColor::FromSRGBColor(FColor(143, 120, 94));
			Wall = (Wood * Stain->Tint.ReinterpretAsLinear()).ToFColorSRGB();
		}
		else if (Paint && (H.Cladding == EHearthlineCladding::LapSiding || H.Cladding == EHearthlineCladding::BoardAndBatten))
			Wall = Paint->Tint;

		return Wall;
	}

	const FHouseAccents& ApplyAccents(AHearthlineHouse& H, FNeighbourPalette& Palette, const FVector2D& Centre,
		FColor Wall, const FHouseColour* Paint, const FHouseColour* Brick)
	{
		const uint8 Hues = WallHue(Wall) | (Paint ? WallHue(Paint->Tint) : 0) | (Brick ? WallHue(Brick->Tint) : 0);
		const float Lightness = 0.213f * Wall.R + 0.715f * Wall.G + 0.072f * Wall.B;
		const FHouseAccents& A = Palette.Pick(Accents, Centre, H.Seed ^ 0x5dc217, [=](const FHouseAccents& Scheme)
		{
			return Lightness >= Scheme.MinWall && Lightness <= Scheme.MaxWall && !(Hues & Scheme.Avoid) ? 1.f : 0.f;
		});
		// Keep contrasting sashes on modern and farmhouse presets. Frames
		// and gutters that matched the old trim follow the new paint.
		const FLinearColor Trim = FLinearColor::FromSRGBColor(FColor(A.Trim));
		if (H.SashColor == H.TrimColor) H.SashColor = Trim;
		if (H.GutterColor == H.TrimColor) H.GutterColor = Trim;
		H.TrimColor = Trim;
		H.ShutterColor = FLinearColor::FromSRGBColor(FColor(A.Shutters));
		H.DoorColor = FLinearColor::FromSRGBColor(FColor(A.Door));
		return A;
	}

	// The last three columns weight traditional, ranch/split-level and
	// modern houses respectively. A zero excludes that combination.
	struct FGarageDesign
	{
		EHearthlineGarageStyle Style;
		float GlassChance, Traditional, Ranch, Modern;
	};
	const FGarageDesign GarageDesigns[] = {
		{ EHearthlineGarageStyle::LongPanel,       .60f, 3, 4, 0 },
		{ EHearthlineGarageStyle::ShortPanel,      .55f, 3, 3, 0 },
		{ EHearthlineGarageStyle::Shaker,          .70f, 4, 2, 0 },
		{ EHearthlineGarageStyle::Carriage,        .85f, 5, 1, 0 },
		{ EHearthlineGarageStyle::HorizontalSlats, .45f, 0, 2, 4 },
		{ EHearthlineGarageStyle::Flush,           .85f, 0, 2, 5 },
	};

	const TCHAR* ApplyGarage(AHearthlineHouse& H, FNeighbourPalette& Designs, FNeighbourPalette& Colours,
		const FVector2D& Centre, FColor Wall, const FHouseColour* Paint)
	{
		if (!H.bGarage || !H.Volumes.IsValidIndex(H.GarageVolume)) return nullptr;
		const FHearthlineVolume& V = H.Volumes[H.GarageVolume];
		// Preset garages face front. Hearthline needs 20 cm on each side.
		if (V.Width < H.GarageDoorWidth + 40) return nullptr;
		const bool bModern = H.Style == EHearthlineStyle::Modern;
		const bool bRanch = H.Style == EHearthlineStyle::Ranch || H.Style == EHearthlineStyle::SplitLevel;
		const FGarageDesign& D = Designs.Pick(GarageDesigns, Centre, H.Seed ^ 0x3161b9, [=](const FGarageDesign& Design)
		{
			return bModern ? Design.Modern : bRanch ? Design.Ranch : Design.Traditional;
		});
		H.GarageStyle = D.Style;
		H.bGarageWindows = FRandomStream(H.Seed ^ 0x249c13).FRand() < D.GlassChance;

		// A modern garage wing can have its own siding. Keep broad areas
		// quieter than the front door, even when the entry paint is vivid.
		if (V.bOverrideCladding && V.Cladding == EHearthlineCladding::LapSiding && Paint) Wall = Paint->Tint;
		else if (V.bOverrideCladding && V.Cladding == EHearthlineCladding::FieldStone) Wall = FColor(162, 153, 139);
		const FLinearColor Body = FLinearColor::FromSRGBColor(Wall);
		const FLinearColor Trim = H.TrimColor;
		const FLinearColor Accent = H.bShutters ? H.ShutterColor : H.DoorColor;
		const bool bSlats = H.GarageStyle == EHearthlineGarageStyle::HorizontalSlats;
		const bool bWood = bSlats || H.GarageStyle == EHearthlineGarageStyle::Carriage;
		const FHouseColour FinishesForHouse[] = {
			{ TEXT("Trim"), Trim.ToFColorSRGB(), bModern ? 1.f : 4.f },
			{ TEXT("Soft Taupe"), FMath::Lerp(FLinearColor::FromSRGBColor(FColor(171,158,139)), Trim, .28f).ToFColorSRGB(), 2.f },
			{ TEXT("Wall Blend"), FMath::Lerp(Body, Trim, .40f).ToFColorSRGB(), WallHue(Wall) == RedWall ? 0.f : 3.f },
			{ TEXT("Graphite"), FMath::Lerp(FLinearColor::FromSRGBColor(FColor(53,57,59)), Accent, .12f).ToFColorSRGB(), bModern ? 4.f : 1.f },
			{ TEXT("Shutter"), H.ShutterColor.ToFColorSRGB(), H.bShutters ? 2.f : 0.f },
			{ TEXT("Walnut"), FMath::Lerp(FLinearColor::FromSRGBColor(FColor(95,63,44)), H.DoorColor, .10f).ToFColorSRGB(), bWood ? 4.f : 1.f },
			{ TEXT("White Oak"), FMath::Lerp(FLinearColor::FromSRGBColor(FColor(179,137,94)), Trim, .10f).ToFColorSRGB(), bWood ? 3.f : 0.f },
		};
		const FHouseColour& Finish = Colours.Pick(FinishesForHouse, Centre, H.Seed ^ 0x74cab3);
		H.GarageDoorColor = FLinearColor::FromSRGBColor(Finish.Tint);
		return Finish.Name;
	}

	// (FHearthlineMaterialSet's Get and SlotName, which the plugin doesn't export: its surfaces in HearthlineSlot's order)
	UMaterialInterface* SlotMat(const FHearthlineMaterialSet& S, int32 Slot)
	{
		UMaterialInterface* const M[FHearthlineMaterialSet::NumSlots] = { S.LapSiding, S.BoardAndBatten, S.Brick, S.Stucco, S.FieldStone, S.Concrete,
			S.Shingles, S.Trim, S.Wood, S.Glass, S.Metal, S.Asphalt, S.Grass, S.Foliage };
		return M[FMath::Clamp(Slot, 0, FHearthlineMaterialSet::NumSlots - 1)];
	}
	FName SlotName(int32 Slot)
	{
		if (Slot >= Shingle) return FName(Finishes[Slot - Shingle]);
		static const TCHAR* N[FHearthlineMaterialSet::NumSlots] = { TEXT("LapSiding"), TEXT("BoardAndBatten"), TEXT("Brick"), TEXT("Stucco"), TEXT("FieldStone"), TEXT("Concrete"),
			TEXT("Shingles"), TEXT("Trim"), TEXT("Wood"), TEXT("Glass"), TEXT("Metal"), TEXT("Asphalt"), TEXT("Grass"), TEXT("Foliage") };
		return FName(N[FMath::Clamp(Slot, 0, FHearthlineMaterialSet::NumSlots - 1)]);
	}

	bool InPoly(const TArray<FVector2D>& Poly, const FVector2D& P)
	{
		bool bIn = false;
		for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
			if ((Poly[i].Y > P.Y) != (Poly[j].Y > P.Y) && P.X < (Poly[j].X - Poly[i].X) * (P.Y - Poly[i].Y) / (Poly[j].Y - Poly[i].Y) + Poly[i].X) bIn = !bIn;
		return bIn;
	}

	double DistToPoly(const TArray<FVector2D>& Poly, const FVector2D& P)
	{
		double D = TNumericLimits<double>::Max();
		for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
		{
			const FVector2D A = Poly[j], E = Poly[i] - A;
			const double T = E.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(P - A, E) / E.SizeSquared(), 0.0, 1.0) : 0;
			D = FMath::Min(D, FVector2D::Distance(P, A + E * T));
		}
		return D;
	}
}

// (BuildProps: the export's own building triangles under a Hearthline house - in the glb's frame,
// metres x east, z south - go)
bool FOTGCourseProps::UnderHouse(const FVector2D& GlbXZ) const
{
	for (const FOTGCourseProps::FHouseFoot& F : HouseFeet)
		if (F.Box.IsInside(GlbXZ) && (InPoly(F.Pts, GlbXZ) || DistToPoly(F.Pts, GlbXZ) < 1.5)) return true;
	return false;
}

void FOTGCourseProps::BuildArchitecture(otg::FGlbMesh& Mesh, otg::architecture::FGrounds& Site)
{
	const auto& Data=*Course->Data;
	const bool Banff=Data.CourseId.Contains(TEXT("Banff_Springs")) || Data.CourseName.Contains(TEXT("Banff Springs"));
	const int32 Homes=HouseFeet.Num();
	const auto* Climate=FOTGScenery::For(Course);
	const bool Alpine=Climate && Climate->IsAlpine();
	const bool Coastal=Climate && (Climate->IsPacific() || Climate->IsLinks());
	const bool Sunny=Climate && (Climate->IsDry() || Climate->IsWarm());
	int32 Pavilions=0,Gables=0,FlatRoofs=0;
	// Hearthline houses are already fitted. Reserve their full oriented
	// envelope as well as the mapped footprint when placing plants.
	if (BuildingYards)
		for (const auto& Foot : HouseFeet)
		{
			const FRect R=MinRect(Foot.Pts);
			BuildingYards->Wings.Add({R.C,R.U,R.HalfU,R.HalfV});
		}
	int32 Lodges=0;
	// (the homes too far from play for a Hearthline house last, the nearest first: there's a most to the
	// triangles here, and the clubhouse and the rest come before them)
	TArray<int32> Order;
	for (int32 I=0; I<Data.Solids.Num(); ++I) Order.Add(I);
	if (FarHomes.Num()) Order.StableSort([this](int32 A, int32 B) { return FarHomes.FindRef(A)<FarHomes.FindRef(B); });
	for (const int32 At : Order)
	{
		const FOTGSolid& Solid=Data.Solids[At];
		if (Solid.Height<MinHeightM || Solid.Footprint.Num()<3) continue;
		FFoot F;
		for (FVector2D P : Solid.Footprint)
			F.Pts.Emplace(P.X-Data.HeightX0,Data.HeightZ1-P.Y);
		if (F.Pts[0].Equals(F.Pts.Last(),.001)) F.Pts.Pop();
		Info(F);
		// Even the little service buildings need foundations. Their exported
		// bases may be many metres above the lower-resolution hillside.
		if (F.Area<3 || F.Area>24000 || Mesh.Indices.Num()>750000) continue;
		// Preserve houses already built by Hearthline, including concave ones.
		if (UnderHouse(F.Pts[0]) && UnderHouse(F.Pts[F.Pts.Num()/2])) continue;
		const FBox2D Bounds(F.Pts);
		const FVector2D Size=Bounds.GetSize();
		const int32 Start=Mesh.Indices.Num();
		otg::architecture::FBuilder B{Mesh,*this};
		B.Entries=&Site;
		const FVector2D NW=Bounds.Min;
		if (Banff && F.Area>11000 && F.Area<14000 && otg::architecture::FGrounds::HotelSize(Size))
		{
			if (!GardenSites.IsEmpty())
			{
				B.Grounds=&Site;
				Site.Layout(Bounds);
			}
			B.Banff(NW);
			++Lodges;
		}
		else if (Banff && F.Pts.Num()>=18 && FMath::Abs(Size.X-42.)<2. && FMath::Abs(Size.Y-42.)<2.
			&& F.Area>1000. && F.Area<1800.)
		{
			B.Grounds=BuildingYards.Get();
			otg::architecture::Clubhouse(B,NW+FVector2D(19,18),Site);
			++Pavilions;
			UE_LOG(LogOTGHouses, Display, TEXT("Banff clubhouse: fitted to %.1f x %.1f m"),Size.X,Size.Y);
		}
		else
		{
			B.Grounds=BuildingYards.Get();
			const FRect R=MinRect(F.Pts);
			if (FMath::Min(R.HalfU,R.HalfV)<.8 || FMath::Max(R.HalfU,R.HalfV)>120.) continue;
			const uint32 Seed=GetTypeHash(FIntPoint(FMath::RoundToInt(F.Centroid.X),FMath::RoundToInt(F.Centroid.Y)));
			B.Seed.Initialize(Seed);
			const float Warm=B.Seed.FRand();
			B.Stone=FMath::Lerp(FLinearColor(.156f,.144f,.133f),FLinearColor(.24f,.177f,.109f),Warm);
			B.Roof=FMath::Lerp(FLinearColor(.028f,.044f,.053f),FLinearColor(.078f,.052f,.041f),B.Seed.FRand());
			const bool Residence=Solid.Kind==TEXT("hotel") || Solid.Kind==TEXT("dormitory");
			B.bGrand=Residence || (Banff && F.Area>1100);
			// Small unlabelled structures often have the export's default
			// two-storey height, even when the footprint fits a single room.
			const bool Shed=Solid.Kind==TEXT("shed") || (F.Area<32 && !Residence && FMath::IsNearlyEqual(Solid.Height,6.5f));
			const double Height=FMath::Clamp(double(Solid.Height),2.8,Shed ? 3.15 : 60.);
			const int32 Floors=FMath::Clamp(FMath::RoundToInt(Height/3.35),1,16);
			using otg::architecture::EFinish;
			using otg::architecture::ERoof;
			const FString Use=TagType(Solid.Kind);
			B.bPavilion=Use==TEXT("clubhouse") || (BuildingYards && BuildingYards->ClubhouseCentre &&
				BuildingYards->ClubhouseCentre->Equals(F.Centroid,.1));
			B.bUtility=!B.bPavilion && (Shed || Use==TEXT("shed") || Use==TEXT("garage") || F.Area<34.);
			const bool Civic=Use==TEXT("commercial") && !Residence && !B.bPavilion;
			const bool Historic=Banff && F.Area>1100.;
			if (!Historic)
			{
				const float Variant=B.Seed.FRand();
				const bool LowRoof=!B.bPavilion && !B.bUtility && !Alpine &&
					(Civic || (F.Area>900. && Variant<.54f) || (Sunny && Variant<.27f));
				B.Shape=LowRoof ? ERoof::Flat :
					(B.bUtility || (Alpine && !Residence) || (!B.bPavilion && Variant>.57f)) ? ERoof::Gable:ERoof::Hip;
				B.Cladding=B.bUtility ? EFinish::Batten : Sunny ? EFinish::Plaster : Alpine ? EFinish::Stone :
					(Coastal || B.bPavilion || Warm>.68f) ? EFinish::Lap : Warm>.24f ? EFinish::Brick : EFinish::Stone;
				B.Covering=B.bUtility || Alpine || Coastal ? EFinish::Seam : Sunny ? EFinish::Tile:EFinish::Slate;
				if (B.Cladding==EFinish::Brick) B.Stone=FLinearColor(.217f,.082f,.047f);
				if (B.Cladding==EFinish::Plaster) B.Stone=FLinearColor(.49f,.396f,.284f);
				if (B.Cladding==EFinish::Batten) B.Stone=FLinearColor(.112f,.121f,.086f);
				if (B.Cladding==EFinish::Lap) B.Stone=FMath::Lerp(FLinearColor(.091f,.131f,.134f),FLinearColor(.225f,.226f,.188f),Warm);
				B.Roof=B.Covering==EFinish::Tile ? FLinearColor(.202f,.069f,.032f) :
					Alpine ? FLinearColor(.023f,.05f,.042f) : FLinearColor(.032f,.04f,.046f);
				B.Stone*=B.Seed.FRandRange(.87f,1.13f);
				B.Roof*=B.Seed.FRandRange(.76f,1.13f);
				B.Limestone=Alpine ? FLinearColor(.202f,.119f,.061f) : FLinearColor(.515f,.48f,.409f);
			}
			Pavilions+=B.bPavilion;
			Gables+=B.Shape==ERoof::Gable;
			FlatRoofs+=B.Shape==ERoof::Flat;
			// On the Banff hillside some long multi-wing buildings span more
			// than one grade. Give each arm a separate floor and ridge level.
			if (Banff && F.Area>3500 && F.Area<3900 && FMath::Abs(Size.Y-121)<4)
			{
				const FVector2D O=NW-FVector2D(575,1955);
				B.Wing(O+FVector2D(623,1960),O+FVector2D(601,2009),19,4,7.);
				B.Wing(O+FVector2D(583,2001),O+FVector2D(655,2036),17,3,6.5);
				B.Wing(O+FVector2D(601,2015),O+FVector2D(610,2073),18,3,6.);
				B.Turret(O+FVector2D(601,2011),9.,4,8.);
			}
			else if (Banff && F.Area>1750 && F.Area<1950 && FMath::Abs(Size.Y-82)<4)
			{
				const FVector2D O=NW-FVector2D(542,1818);
				B.Wing(O+FVector2D(548,1822),O+FVector2D(569,1855),14,3,5.);
				B.Wing(O+FVector2D(566,1856),O+FVector2D(606,1840),15,3,5.5);
				B.Wing(O+FVector2D(570,1854),O+FVector2D(573,1898),15,4,5.5);
			}
			else
			{
				TArray<FBoxM> Wings;
				const double Fill=F.Area/(4*R.HalfU*R.HalfV);
				if (Fill<.82) Wings=OutlineBoxes(F.Pts,R.C,R.U,R.V);
				if (!Wings.Num())
				{
					// A small offset wing can be too narrow for OutlineBoxes.
					// Tuck the main volume inside its bounds at the same area.
					if (Fill<.48 || (Fill<.65 && F.Area>350)) continue;
					const double Scale=Fill<.65 ? FMath::Sqrt(Fill) : 1.;
					Wings.Add({-R.HalfU*Scale,R.HalfU*Scale,-R.HalfV*Scale,R.HalfV*Scale});
				}
				int32 K=0;
				for (const auto& Box : Wings)
				{
					const FVector2D C=R.C+R.U*((Box.X0+Box.X1)*.5)+R.V*((Box.Y0+Box.Y1)*.5);
					const double X=Box.X1-Box.X0,Y=Box.Y1-Box.Y0;
					const FVector2D Axis=(X>Y ? R.U : R.V)*(.5*FMath::Max(X,Y));
					const double Width=FMath::Min(X,Y);
					const double Pitch=B.bGrand ? .34 : B.bUtility ? .185 : Alpine ? .31 : Sunny ? .16 : .22;
					const double Rise=FMath::Clamp(Width*Pitch,.78,B.bGrand ? 7.8 : 4.5);
					const int32 Levels=FMath::Max(1,Floors+(B.bGrand && Width>10 ? 1 : 0)-(K++>0 ? 1 : 0));
					B.Wing(C-Axis,C+Axis,Width,Levels,Rise,Height*Levels/Floors);
				}
			}
		}
		if (Mesh.Indices.Num()==Start) continue;
		auto& Replaced=HouseFeet.AddDefaulted_GetRef();
		Replaced.Pts=MoveTemp(F.Pts);
		Replaced.Box=Bounds.ExpandBy(2.);
	}
	UE_LOG(LogOTGHouses,Display,TEXT("Architecture: %d mapped buildings, Banff hotels: %d, %d triangles"),
		HouseFeet.Num()-Homes,Lodges,Mesh.Indices.Num()/3);
	UE_LOG(LogOTGHouses,Display,TEXT("Building details: %d clubhouses, %d gabled, %d flat"),Pavilions,Gables,FlatRoofs);
}

// A course in the middle of a big estate (PGA National: 3,000 homes, 34 million triangles) took minutes
// and gigabytes on houses hundreds of metres from any hole. The nearest to play are Hearthline's, the
// rest stay the export's own buildings.
static TAutoConsoleVariable<int32> CVarHousesMost(TEXT("OTG.Houses.Most"), 800, TEXT("The most detailed houses a course has, the nearest to its holes; the rest stay simple (on course load)"));

void FOTGCourseProps::BuildHouses()
{
	HouseFeet.Reset();
	FarHomes.Reset();
	if (FParse::Param(FCommandLine::Get(), TEXT("oldhouses")) || !Course->Data || !Course->Data->Solids.Num()) return;
	const double T0 = FPlatformTime::Seconds();

	// the footprints and what each one is
	TArray<FFoot> Feet;
	for (const FOTGSolid& S : Course->Data->Solids)
	{
		FFoot F;
		F.Solid = int32(&S - Course->Data->Solids.GetData());
		F.Pts = S.Footprint;
		if (F.Pts.Num() > 1 && F.Pts[0].Equals(F.Pts.Last(), 1e-4)) F.Pts.Pop();
		if (F.Pts.Num() < 3) continue;
		// A generic map outline can be entirely offshore (two in Carmel
		// Bay). Suppress its exported shell as well as the fitted house.
		// Preserve tagged structures and anything with a footing on land.
		if (Course->Water.bSea && S.Kind == TEXT("yes") && S.Height >= MinHeightM)
		{
			FHouseFoot Foot;
			for (const FVector2D& P : F.Pts)
				Foot.Pts.Emplace(P.X-Course->Data->HeightX0, Course->Data->HeightZ1-P.Y);
			const auto OnLand = [&](FVector2D P)
			{
				return Course->Ground.GroundAt(P.X*100., P.Y*100.) >= (Course->Water.SeaLevelM-.5)*100.;
			};
			Foot.Box = FBox2D(Foot.Pts).ExpandBy(2.);
			if (!OnLand(Foot.Box.GetCenter()) && !Foot.Pts.ContainsByPredicate(OnLand))
			{
				HouseFeet.Add(MoveTemp(Foot));
				continue;
			}
		}
		F.H = S.Height;
		Info(F);
		F.Type = TagType(S.Kind);
		if (F.H < MinHeightM) F.Type = TEXT("car");
		Feet.Add(MoveTemp(F));
	}
	// the clubhouse, when the map doesn't say: of the buildings 150 m² or more within 350 m of where
	// the round starts and turns (hole 1's and 10's tees, 9's and 18's greens), the closest
	TArray<FVector2D> Start;
	auto Tee = [&](int32 i) { if (Course->Data->Holes.IsValidIndex(i) && Course->Data->Holes[i].Tees.Num()) { const FVector T = Course->Data->Holes[i].Tees.CreateConstIterator()->Value; Start.Add(FVector2D(T.X, T.Z)); } };
	auto Green = [&](int32 i) { if (Course->Data->Holes.IsValidIndex(i)) Start.Add(FVector2D(Course->Data->Holes[i].GreenCenter.X, Course->Data->Holes[i].GreenCenter.Z)); };
	Tee(0); Green(8); Tee(9); Green(17);
	if (Start.Num() && !Feet.ContainsByPredicate([](const FFoot& F) { return F.Type == TEXT("clubhouse"); }))
	{
		int32 Best = -1;
		double BestD = 350;
		for (int32 i = 0; i < Feet.Num(); i++)
		{
			if ((!Feet[i].Type.IsEmpty() && Feet[i].Type != TEXT("house") && Feet[i].Type != TEXT("commercial")) || Feet[i].Area < 150) continue;
			double D = 0;
			for (const FVector2D& P : Start) D += FVector2D::Distance(P, Feet[i].Centroid);
			D /= Start.Num();
			if (D < BestD) { BestD = D; Best = i; }
		}
		if (Best >= 0) Feet[Best].Type = TEXT("clubhouse");
	}
	for (FFoot& F : Feet)
	{
		if (F.Type.IsEmpty()) F.Type = F.Area < 20 ? TEXT("shed") : TEXT("house");
		if (F.Type==TEXT("clubhouse") && BuildingYards)
			BuildingYards->ClubhouseCentre=FVector2D(F.Centroid.X-Course->Data->HeightX0,Course->Data->HeightZ1-F.Centroid.Y);
	}
	const auto* Region=FOTGScenery::For(Course);
	const bool Maritime=Region && (Region->IsLinks() || Region->IsPacific());
	const bool Snow=Region && Region->IsAlpine();
	const bool Sunbelt=Region && (Region->IsDry() || Region->IsWarm());

	// where the course is, to turn the houses' backs to it
	TArray<FVector2D> CoursePts;
	for (const FOTGHole& H : Course->Data->Holes)
	{
		for (const auto& T : H.Tees) CoursePts.Add(FVector2D(T.Value.X, T.Value.Z));
		CoursePts.Add(FVector2D(H.GreenCenter.X, H.GreenCenter.Z));
		for (const FVector& P : H.Path) CoursePts.Add(FVector2D(P.X, P.Z));
		for (const FVector& P : H.Aims) CoursePts.Add(FVector2D(P.X, P.Z));
	}

	// (how far each is from play: its centre to the nearest hole's line, tee or green; past the last
	// one there's room for, they stay as they were)
	TArray<double> FromPlay;
	double Furthest = TNumericLimits<double>::Max();
	{
		TArray<double> Homes;
		for (const FFoot& F : Feet)
		{
			double D = TNumericLimits<double>::Max();
			for (const FVector2D& P : CoursePts) D = FMath::Min(D, FVector2D::DistSquared(P, F.Centroid));
			for (const FOTGHole& H : Course->Data->Holes)
				for (int32 i = 1; i < H.Path.Num(); i++)
				{
					const FVector2D A(H.Path[i - 1].X, H.Path[i - 1].Z), E = FVector2D(H.Path[i].X, H.Path[i].Z) - A;
					const double T = FMath::Clamp(FVector2D::DotProduct(F.Centroid - A, E) / FMath::Max(E.SizeSquared(), 1e-6), 0.0, 1.0);
					D = FMath::Min(D, FVector2D::DistSquared(F.Centroid, A + E * T));
				}
			FromPlay.Add(D);
			if (F.Type == TEXT("house") && F.Area >= MinAreaM2 && F.Area <= MaxAreaM2) Homes.Add(D);
		}
		const int32 Most = FMath::Max(1, CVarHousesMost.GetValueOnGameThread());
		if (Homes.Num() > Most) { Homes.Sort(); Furthest = Homes[Most - 1]; }
	}

	// one Hearthline house, made again for each
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	auto NewHouse = [&]() -> AHearthlineHouse*
	{
		AHearthlineHouse* H = Course->GetWorld()->SpawnActor<AHearthlineHouse>(AHearthlineHouse::StaticClass(), FTransform::Identity, SP);
		if (!H || !H->ShellComponent) return nullptr;
		H->SetActorHiddenInGame(true);
		H->ShellComponent->SetVisibleInRayTracing(false);
		H->ShellComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return H;
	};
	AHearthlineHouse* House = NewHouse();
	if (!House) { UE_LOG(LogOTGHouses, Warning, TEXT("Houses: no Hearthline house - the export's buildings as they were")); return; }
	const FHearthlineMaterialSet Set = House->Materials;
	// (as drawn: the windows' glass a little matte. The plugin's is a mirror (roughness 0.06 under a clear
	// coat), and a window a few pixels across, far off, caught the sky and the sun differently each frame -
	// it seemed to blink)
	FHearthlineMaterialSet Drawn = Set;
	if (Set.Glass)
	{
		UMaterialInstanceDynamic* G = UMaterialInstanceDynamic::Create(Set.Glass, Course);
		G->SetScalarParameterValue(TEXT("GlassRoughness"), GlassRoughness);
		Drawn.Glass = G;
	}

	UMaterialInterface* Materials[FinishCount] = {};
	for (int32 S = 0; S < Shingle; ++S) Materials[S] = SlotMat(Drawn, S);
	const TCHAR* BrickPath = TEXT("/Game/OpenTeeGolf/Game/Runtime/M_HouseBrick");
	UMaterialInterface* BrickMaterial = FPackageName::DoesPackageExist(BrickPath)
		? LoadObject<UMaterialInterface>(nullptr, BrickPath) : nullptr;
	if (BrickMaterial) Materials[HearthlineSlot::Brick] = BrickMaterial;
	for (int32 S = Shingle; S < FinishCount; ++S)
	{
		const FString Path = FString(TEXT("/Game/OpenTeeGolf/Game/Runtime/Houses/MI_House_")) + Finishes[S - Shingle];
		if (FPackageName::DoesPackageExist(Path))
			Materials[S] = LoadObject<UMaterialInterface>(nullptr, *Path);
	}
	struct FCell { TArray<FVector3f> P, N; TArray<FVector2f> UV; TArray<FVector4f> C; TArray<int32> Mat; FVector Origin = FVector::ZeroVector; int32 Houses = 0; };
	TMap<FIntPoint, FCell> Cells;
	FNeighbourPalette RoofPalette, PaintPalette, BrickPalette, CedarPalette, AccentPalette;
	FNeighbourPalette GarageDesignPalette, GarageColourPalette;
	int32 Made = 0, Skipped = 0, Far = 0;
	TMap<EHearthlineStyle, int32> Styles;
	for (int32 FootAt = 0; FootAt < Feet.Num(); FootAt++)
	{
		const FFoot& F = Feet[FootAt];
		if (F.Type != TEXT("house") || F.Area < MinAreaM2 || F.Area > MaxAreaM2) continue;
		if (FromPlay[FootAt] > Furthest) { Far++; FarHomes.Add(F.Solid, FromPlay[FootAt]); continue; }
		const FRect R = MinRect(F.Pts);
		const double SideA = R.HalfU * 2, SideB = R.HalfV * 2;
		// (one box stretched to the rectangle round it, or - an odd shape, or a big home - boxes along its outline)
		const bool bOneBox = FMath::Min(SideA, SideB) >= MinSideM && FMath::Max(SideA, SideB) <= MaxSideM && F.Area / (SideA * SideB) >= MinFill && F.Area <= BigAreaM2;
		if (!bOneBox && (FMath::Min(SideA, SideB) < MinSideM || FMath::Max(SideA, SideB) > MaxOutlineSideM
			|| (F.Area > BigAreaM2 && FMath::Max(SideA, SideB) > BigAspect * FMath::Min(SideA, SideB)))) { Skipped++; continue; }

		// its front: of the rectangle's four sides, the one facing furthest from the nearest of the course
		FVector2D Away = FVector2D::ZeroVector;
		double Near = TNumericLimits<double>::Max();
		for (const FVector2D& P : CoursePts) { const double D = FVector2D::DistSquared(P, R.C); if (D < Near) { Near = D; Away = R.C - P; } }
		Away = Away.GetSafeNormal();
		const FVector2D Sides[4] = { R.U, -R.U, R.V, -R.V };
		int32 Front = 0;
		for (int32 k = 1; k < 4; k++) if (FVector2D::DotProduct(Sides[k], Away) > FVector2D::DotProduct(Sides[Front], Away)) Front = k;
		const FVector2D Fwd = Sides[Front];
		// (the house's right, in the course's x east, z north: its +Y once it's turned to face Fwd)
		const TArray<FBoxM> Boxes = bOneBox ? TArray<FBoxM>() : OutlineBoxes(F.Pts, R.C, Fwd, FVector2D(Fwd.Y, -Fwd.X));
		if (!bOneBox && !Boxes.Num()) { Skipped++; continue; }
		const double DepthCm = (Front < 2 ? SideA : SideB) * 100, WidthCm = (Front < 2 ? SideB : SideA) * 100;

		// its style, from its shape and height, and its seed from where it stands (the same house every time)
		const int32 Seed = int32(GetTypeHash(FIntPoint(FMath::RoundToInt(F.Centroid.X), FMath::RoundToInt(F.Centroid.Y))) & 0x7fffffff) | 1;
		FRandomStream Rs(Seed);
		const bool bWide = WidthCm >= DepthCm * 1.15, bTall = F.H >= TwoStoreyM;
		static const EHearthlineStyle WideLow[] = { EHearthlineStyle::Ranch, EHearthlineStyle::Ranch, EHearthlineStyle::CapeCod, EHearthlineStyle::Colonial, EHearthlineStyle::SplitLevel, EHearthlineStyle::Modern };
		static const EHearthlineStyle WideTall[] = { EHearthlineStyle::Colonial, EHearthlineStyle::Colonial, EHearthlineStyle::SplitLevel, EHearthlineStyle::Modern };
		static const EHearthlineStyle Deep[] = { EHearthlineStyle::Craftsman, EHearthlineStyle::Farmhouse, EHearthlineStyle::Cottage, EHearthlineStyle::Craftsman };
		static const EHearthlineStyle Small[] = { EHearthlineStyle::Cottage, EHearthlineStyle::CapeCod };
		EHearthlineStyle Style;
		if (F.Area < 110) Style = Small[Rs.RandRange(0, UE_ARRAY_COUNT(Small) - 1)];
		else if (!bWide) Style = bTall ? EHearthlineStyle::Farmhouse : Deep[Rs.RandRange(0, UE_ARRAY_COUNT(Deep) - 1)];
		else Style = bTall ? WideTall[Rs.RandRange(0, UE_ARRAY_COUNT(WideTall) - 1)] : WideLow[Rs.RandRange(0, UE_ARRAY_COUNT(WideLow) - 1)];

		// the ground under it: it stands on the lowest, its foundation up to the highest
		const FVector2D Ax = R.U * (R.HalfU + 1), Ay = R.V * (R.HalfV + 1);
		auto LocalCm = [&](const FVector2D& P) { return FVector2D((P.X - Course->Data->HeightX0) * 100.0, (Course->Data->HeightZ1 - P.Y) * 100.0); };
		double Lo = TNumericLimits<double>::Max(), Hi = -Lo;
		for (const FVector2D& P : { R.C, R.C + Ax + Ay, R.C + Ax - Ay, R.C - Ax + Ay, R.C - Ax - Ay, R.C + Ax, R.C - Ax, R.C + Ay, R.C - Ay })
		{
			const FVector2D L = LocalCm(P);
			const double G = BuildingGroundAt(L*.01)*100.;
			Lo = FMath::Min(Lo, G); Hi = FMath::Max(Hi, G);
		}
		if (Hi - Lo > MaxRiseCm) { Skipped++; continue; }

		House->Style = Style;
		House->Seed = Seed;
		House->GarageStyle = EHearthlineGarageStyle::LongPanel;
		House->ApplyStyle();
		// One choice across the main roof, dormers, garage and porches.
		// Separate stream so adding a finish can't change a house's shape.
		FRandomStream FinishRng(Seed ^ 0x5b9163);
		const float Pick = FinishRng.FRand();
		const bool bMetal = Style == EHearthlineStyle::Farmhouse ? Pick < 0.72f : Pick < (Snow ? .61f : Maritime ? .30f:.1f);
		const bool bTile = !Snow && (Sunbelt ? Pick>.52f :
			(Style==EHearthlineStyle::Cottage || Style==EHearthlineStyle::Ranch) && Pick>.63f);
		const int32 Pitched = bMetal ? StandingSeam : bTile ? Terracotta : Shingle;
		const bool bCedar = (Style == EHearthlineStyle::CapeCod || Style == EHearthlineStyle::Craftsman) && FinishRng.FRand() < (Maritime || Snow ? .78f:.45f);
		const bool bLimestone = FinishRng.FRand() < 0.55f;
		const float OffsetU = FinishRng.FRandRange(0.f, 2.f);
		const FVector2f Offset(OffsetU, FinishRng.FRandRange(0.f, 2.f));
		const float Light = FinishRng.FRandRange(0.68f, 1.f);
		const float Warm = FinishRng.FRandRange(-0.09f, 0.09f);
		const FVector4f Tint(FMath::Min(1.f, Light+Warm), Light, FMath::Min(1.f, Light-Warm), 1.f);
		if (Boxes.Num())
		{
			// (the style's look - walls, windows, roof kind - on the outline's boxes: the first, the
			// largest, the style's main one, the rest like it; each roof's ridge along its longer side,
			// no more than 4.5 m over its eaves. Door, porches and chimney on the main one, the garage
			// on the last, the smallest)
			const FHearthlineVolume Main = House->Volumes[0];
			House->Volumes.Reset();
			for (int32 k = 0; k < Boxes.Num(); k++)
			{
				const FBoxM& B = Boxes[k];
				FHearthlineVolume V = Main;
				V.Offset = FVector2D((B.X0 + B.X1) * 50.0, (B.Y0 + B.Y1) * 50.0);
				V.Depth = float((B.X1 - B.X0) * 100);
				V.Width = float((B.Y1 - B.Y0) * 100);
				V.bRidgeAlongWidth = V.Width >= V.Depth;
				V.Pitch = FMath::Min(V.Pitch, float(FMath::RadiansToDegrees(FMath::Atan(450.0 / (FMath::Min(V.Width, V.Depth) * 0.5)))));
				V.FloorOffset = 0;
				if (k) V.DormersFront = 0;
				House->Volumes.Add(V);
			}
			House->DoorVolume = 0;
			for (FHearthlinePorch& P : House->Porches) P.Volume = 0;
			for (FHearthlineOpeningSpec& O : House->Openings) O.Volume = FMath::Min(O.Volume, Boxes.Num() - 1);
			House->Chimney.Volume = 0;
			if (House->bGarage && Boxes.Num() > 1) { House->GarageVolume = Boxes.Num() - 1; House->Volumes.Last().Storeys = 1; House->Volumes.Last().DormersFront = 0; }
			else House->bGarage = false;
		}
		// (the style's house stretched to the rectangle: its boxes' extent, front to back and across)
		double X0 = TNumericLimits<double>::Max(), X1 = -X0, Y0 = X0, Y1 = -X0;
		for (const FHearthlineVolume& V : House->Volumes)
		{
			X0 = FMath::Min(X0, V.Offset.X - V.Depth / 2); X1 = FMath::Max(X1, V.Offset.X + V.Depth / 2);
			Y0 = FMath::Min(Y0, V.Offset.Y - V.Width / 2); Y1 = FMath::Max(Y1, V.Offset.Y + V.Width / 2);
		}
		// (the porches stand out in front of the walls: the walls a porch's depth back from the footprint's edge)
		double PorchCm = 0;
		for (const FHearthlinePorch& P : House->Porches) if (P.Side == EHearthlineSide::Front) PorchCm = FMath::Max(PorchCm, double(P.Depth));
		const double WallsDepth = FMath::Max(DepthCm - PorchCm * 0.5, DepthCm * 0.75);
		const double Sx = WallsDepth / FMath::Max(X1 - X0, 100.0), Sy = WidthCm / FMath::Max(Y1 - Y0, 100.0);
		const double Cx = (X0 + X1) / 2, Cy = (Y0 + Y1) / 2;
		for (FHearthlineVolume& V : House->Volumes)
		{
			if (Boxes.Num()) break;   // (along its outline already)
			V.Offset = FVector2D((V.Offset.X - Cx) * Sx - (DepthCm - WallsDepth) / 2, (V.Offset.Y - Cy) * Sy);
			V.Depth = FMath::Max(float(V.Depth * Sx), 250.f);
			V.Width = FMath::Max(float(V.Width * Sy), 250.f);
			// (stretched, its roof no more than 4.5 m over its eaves either: a big outline at the style's
			// pitch stood a gable 10 m and more tall - a pyramid over the Pebble Beach houses)
			V.Pitch = FMath::Min(V.Pitch, float(FMath::RadiansToDegrees(FMath::Atan(450.0 / (FMath::Min(V.Width, V.Depth) * 0.5)))));
		}
		// A dip midway along a porch can sit below all four corners.
		// Sample its perimeter before setting the height of the foundation.
		for (int32 J=1;J<8;++J)
			for (double Side : {-1.,1.})
			{
				const double Along=J*.25-1.;
				for (const auto& P : {R.C+Ax*Side+Ay*Along,R.C+Ay*Side+Ax*Along})
					Lo=FMath::Min(Lo,BuildingGroundAt(LocalCm(P)*.01)*100.);
			}
		Lo -= 45.;
		House->FoundationHeight = FMath::Clamp(float(House->FoundationHeight + (Hi - Lo)), 0.f, 345.f);
		House->bLot = false;
		House->bFence = false;
		House->LotTrees = 0;
		House->bGenerateCollision = false;
		House->LitWindowFraction = 0;
		// ApplyStyle already built the unscaled house with just its used
		// materials. Choose finishes before Rebuild writes the different
		// paints to vertices sharing the same trim material.
		const auto Surfaces = House->ShellComponent->GetMaterials();
		const bool bShake = bCedar && Materials[CedarShake];
		const bool bLap = Surfaces.Contains(Set.LapSiding.Get());
		const bool bBatten = Surfaces.Contains(Set.BoardAndBatten.Get());
		const FHouseColour* Paint = ((bLap && !bShake) || bBatten)
			? &PaintPalette.Pick(SidingColours, R.C, Seed ^ 0x63c1e5) : nullptr;
		const FHouseColour* Brick = (BrickMaterial && Surfaces.Contains(Set.Brick.Get()))
			? &BrickPalette.Pick(BrickColours, R.C, Seed ^ 0x7d0423) : nullptr;
		const FHouseColour* Stain = (bLap && bShake)
			? &CedarPalette.Pick(CedarColours, R.C, Seed ^ 0x2c8a41) : nullptr;
		const FColor Wall = MainWallColour(*House, Paint, Brick, Stain);
		const FHouseAccents& Scheme = ApplyAccents(*House, AccentPalette, R.C, Wall, Paint, Brick);
		const TCHAR* GarageFinish = ApplyGarage(*House, GarageDesignPalette, GarageColourPalette, R.C, Wall, Paint);
		House->Rebuild();
		const UE::Geometry::FDynamicMesh3* Src = House->ShellComponent->GetMesh();
		if (!Src || !Src->TriangleCount()) { Skipped++; continue; }

		// its triangles copied out - each corner's position, normal, uv and colour, its surface (the
		// merged mesh's sections) - into its square's mesh. (Not FDynamicMeshEditor::AppendMesh: with
		// a hundred houses it read past the end and the game went down. Corners whose normal, uv or
		// colour Hearthline left unset get the face's normal, no uv, white)
		const FIntPoint Key(FMath::FloorToInt(F.Centroid.X / CellM), FMath::FloorToInt(F.Centroid.Y / CellM));
		FCell& Cell = Cells.FindOrAdd(Key);
		const FVector2D Lc = LocalCm(R.C);
		const FVector At = Course->Data->LevelOrigin + FVector(Lc.X, Lc.Y, Lo);
		if (!Cell.Houses) Cell.Origin = At;
		// (the house's front, +X, along Fwd: course x east, z north - the level's X east, Y south)
		const FTransform Xf(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(-Fwd.Y, Fwd.X)), 0), At - Cell.Origin);
		TArray<int32> ToSlot;
		for (int32 m = 0; m < House->ShellComponent->GetNumMaterials(); m++)
		{
			UMaterialInterface* Mi = House->ShellComponent->GetMaterial(m);
			int32 Slot = 0;
			for (int32 s = 0; s < FHearthlineMaterialSet::NumSlots; s++) if (SlotMat(Set, s) == Mi) { Slot = s; break; }
			ToSlot.Add(Slot);
		}
		const UE::Geometry::FDynamicMeshAttributeSet* A = Src->HasAttributes() ? Src->Attributes() : nullptr;
		const UE::Geometry::FDynamicMeshNormalOverlay* No = A ? A->PrimaryNormals() : nullptr;
		const UE::Geometry::FDynamicMeshUVOverlay* Uo = A && A->NumUVLayers() ? A->PrimaryUV() : nullptr;
		const UE::Geometry::FDynamicMeshColorOverlay* Co = A && A->HasPrimaryColors() ? A->PrimaryColors() : nullptr;
		const UE::Geometry::FDynamicMeshMaterialAttribute* Ma = A && A->HasMaterialID() ? A->GetMaterialID() : nullptr;
		bool UsedFinish[FinishCount] = {};
		FVector4f Tints[FinishCount];
		bool Override[FinishCount] = {};
		for (int32 S = Shingle; S < FinishCount; ++S) { Tints[S] = Tint; Override[S] = true; }
		if (Paint)
		{
			const FVector4f Base = Paint->Vertex();
			Tints[HearthlineSlot::LapSiding] = Base;
			// Mix a little trim paint into board-and-batten gables.
			const FLinearColor Trim = House->TrimColor;
			Tints[HearthlineSlot::BoardAndBatten] = bLap && !bShake ?
				FMath::Lerp(Base, FVector4f(Trim.R, Trim.G, Trim.B, 1.f), 0.23f) : Base;
			Override[HearthlineSlot::LapSiding] = Override[HearthlineSlot::BoardAndBatten] = true;
		}
		if (Brick) { Tints[HearthlineSlot::Brick] = Brick->Vertex(); Override[HearthlineSlot::Brick] = true; }
		if (Stain) Tints[CedarShake] = Stain->Vertex();
		UE_LOG(LogOTGHouses, Verbose, TEXT("House %d walls at %.0f %.0f: siding=%s, brick=%s, cedar=%s"),
			Made + 1, At.X, At.Y, Paint ? Paint->Name : TEXT("-"), Brick ? Brick->Name : TEXT("-"), Stain ? Stain->Name : TEXT("-"));
		UE_LOG(LogOTGHouses, Verbose, TEXT("House %d accents: %s, trim=%06X, shutters=%06X, door=%06X, facing=%.1f"),
			Made + 1, Scheme.Name, Scheme.Trim & 0xffffff, House->bShutters ? Scheme.Shutters & 0xffffff : 0u,
			Scheme.Door & 0xffffff, Xf.Rotator().Yaw);
		if (GarageFinish && House->BuiltGarageDoors > 0)
			UE_LOG(LogOTGHouses, Verbose, TEXT("House %d garage: %s, finish=%s, colour=%06X, glass=%d, width=%.0f"),
				Made + 1, *StaticEnum<EHearthlineGarageStyle>()->GetNameStringByValue(int64(House->GarageStyle)),
				GarageFinish, House->GarageDoorColor.ToFColorSRGB().DWColor() & 0xffffff, int32(House->bGarageWindows), House->GarageDoorWidth);
		for (int32 t : Src->TriangleIndicesItr())
		{
			const UE::Geometry::FIndex3i Tri = Src->GetTriangle(t);
			if (!Src->IsVertex(Tri.A) || !Src->IsVertex(Tri.B) || !Src->IsVertex(Tri.C)) continue;
			const FVector3d P[3] = { Src->GetVertex(Tri.A), Src->GetVertex(Tri.B), Src->GetVertex(Tri.C) };
			const FVector3d Face = ((P[1] - P[0]) ^ (P[2] - P[0])).GetSafeNormal();
			const UE::Geometry::FIndex3i Ne = No && No->IsSetTriangle(t) ? No->GetTriangle(t) : UE::Geometry::FIndex3i::Invalid();
			const UE::Geometry::FIndex3i Ue = Uo && Uo->IsSetTriangle(t) ? Uo->GetTriangle(t) : UE::Geometry::FIndex3i::Invalid();
			const UE::Geometry::FIndex3i Ce = Co && Co->IsSetTriangle(t) ? Co->GetTriangle(t) : UE::Geometry::FIndex3i::Invalid();
			const int32 m = Ma ? Ma->GetValue(t) : 0;
			const int32 Original = ToSlot.IsValidIndex(m) ? ToSlot[m] : 0;
			int32 Slot = Original;
			if (Original == HearthlineSlot::Shingles) Slot = Pitched;
			else if (Original == HearthlineSlot::LapSiding && bCedar) Slot = CedarShake;
			else if (Original == HearthlineSlot::FieldStone && bLimestone) Slot = Limestone;
			// EmitFlat uses concrete for the deck as well as for the foundation.
			else if (Style == EHearthlineStyle::Modern && Original == HearthlineSlot::Concrete &&
				FMath::Abs(Face.Z) > 0.999 && P[0].Z > House->FoundationHeight + 180) Slot = RoofMembrane;
			if (!Materials[Slot]) Slot = Original; // projects built before the new maps
			if (Slot == Shingle && !UsedFinish[Shingle])
			{
				const FHouseColour& Shade = RoofPalette.Pick(ShingleColours, R.C, Seed ^ 0x4a6c8d);
				Tints[Shingle] = Shade.Vertex();
				UE_LOG(LogOTGHouses, Verbose, TEXT("House %d shingles: %s"), Made + 1, Shade.Name);
			}
			UsedFinish[Slot] = true;
			for (int32 k = 0; k < 3; k++)
			{
				Cell.P.Add(FVector3f(Xf.TransformPosition(P[k])));
				const FVector3d N = Ne[k] >= 0 && No->IsElement(Ne[k]) ? FVector3d(No->GetElement(Ne[k])) : Face;
				Cell.N.Add(FVector3f(Xf.TransformVectorNoScale(N)));
				const FVector2f Tex = Ue[k] >= 0 && Uo->IsElement(Ue[k]) ? Uo->GetElement(Ue[k]) : FVector2f::ZeroVector;
				Cell.UV.Add(Slot >= Shingle ? Tex + Offset : Tex);
				FVector4f Tone=Override[Slot] ? Tints[Slot] : (Ce[k] >= 0 && Co->IsElement(Ce[k]) ? Co->GetElement(Ce[k]) : FVector4f::One());
				if (Original!=HearthlineSlot::Glass && P[k].Z<House->FoundationHeight+90.)
				{
					// Darken the lowest courses where splashback and shade
					// retain moisture. Do not tint the entire wall panel.
					const float Damp=float(1.-FMath::SmoothStep(0.,double(House->FoundationHeight)+36.,P[k].Z));
					Tone.X*=1.f-Damp*.39f; Tone.Y*=1.f-Damp*.36f; Tone.Z*=1.f-Damp*.42f;
				}
				Cell.C.Add(Tone);
			}
			Cell.Mat.Add(Slot);
		}
		Cell.Houses++;
		Made++;
		for (int32 S = Shingle; S < FinishCount; ++S)
			if (UsedFinish[S]) UE_LOG(LogOTGHouses, Verbose, TEXT("House %d at %.0f %.0f %.0f: %s"), Made, At.X, At.Y, At.Z, Finishes[S-Shingle]);
		if (Made <= 6) UE_LOG(LogOTGHouses, Display, TEXT("House %d: %s, %.0f m2, at %.0f %.0f %.0f, facing %.0f"), Made, *StaticEnum<EHearthlineStyle>()->GetNameStringByValue(int64(Style)), F.Area, At.X, At.Y, At.Z, Xf.Rotator().Yaw);
		Styles.FindOrAdd(Style)++;

		FOTGCourseProps::FHouseFoot& Gone = HouseFeet.AddDefaulted_GetRef();
		for (const FVector2D& P : F.Pts) { Gone.Pts.Add(FVector2D(P.X - Course->Data->HeightX0, Course->Data->HeightZ1 - P.Y)); Gone.Box += Gone.Pts.Last(); }
		Gone.Box = Gone.Box.ExpandBy(2.0);
	}
	if (House) House->Destroy();

	// each square's houses as one static mesh: one section a surface
	int32 Tris = 0;
	for (auto& KV : Cells)
	{
		const FCell& Cell = KV.Value;
		if (!Cell.Mat.Num()) continue;
		FMeshDescription MD;
		FStaticMeshAttributes Attr(MD);
		Attr.Register();
		auto Pos = Attr.GetVertexPositions();
		auto Nrm = Attr.GetVertexInstanceNormals();
		auto UV = Attr.GetVertexInstanceUVs();
		auto Col = Attr.GetVertexInstanceColors();
		auto SlotNames = Attr.GetPolygonGroupMaterialSlotNames();
		TArray<int32> Used;
		TMap<int32, FPolygonGroupID> Groups;
		for (int32 s : Cell.Mat)
			if (!Groups.Contains(s))
			{
				const FPolygonGroupID G = MD.CreatePolygonGroup();
				SlotNames[G] = SlotName(s);
				Groups.Add(s, G);
				Used.Add(s);
			}
		MD.ReserveNewVertices(Cell.P.Num());
		MD.ReserveNewVertexInstances(Cell.P.Num());
		MD.ReserveNewTriangles(Cell.Mat.Num());
		TArray<FVertexInstanceID> Inst;
		Inst.SetNum(Cell.P.Num());
		for (int32 i = 0; i < Cell.P.Num(); i++)
		{
			const FVertexID V = MD.CreateVertex();
			Pos[V] = Cell.P[i];
			const FVertexInstanceID VI = MD.CreateVertexInstance(V);
			Nrm[VI] = Cell.N[i];
			UV.Set(VI, 0, Cell.UV[i]);
			// (Hearthline's colours are linear; the static mesh build stores them as sRGB itself - as its own bake)
			Col[VI] = Cell.C[i];
			Inst[i] = VI;
		}
		for (int32 t = 0; t < Cell.Mat.Num(); t++)
			MD.CreateTriangle(Groups[Cell.Mat[t]], { Inst[t * 3], Inst[t * 3 + 1], Inst[t * 3 + 2] });
		// (tangents for the surfaces' normal maps)
		FStaticMeshOperations::ComputeTriangleTangentsAndNormals(MD);
		FStaticMeshOperations::ComputeTangentsAndNormals(MD, EComputeNTBsFlags::Tangents | EComputeNTBsFlags::IgnoreDegenerateTriangles);
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Course);
		for (int32 s : Used) Mesh->GetStaticMaterials().Add(FStaticMaterial(Materials[s], SlotName(s)));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Params.bMarkPackageDirty = false;
		Mesh->BuildFromMeshDescriptions({ &MD }, Params);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Course);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Course->GetRootComponent());
		C->RegisterComponent();
		C->SetWorldLocation(Cell.Origin);
		Course->Parts.Add(C);
		Tris += Cell.Mat.Num();
	}
	FString Kinds;
	for (const auto& KV : Styles) Kinds += FString::Printf(TEXT(" %s %d"), *StaticEnum<EHearthlineStyle>()->GetNameStringByValue(int64(KV.Key)), KV.Value);
	UE_LOG(LogOTGHouses, Display, TEXT("Houses: %d Hearthline houses (%s ), %d left as blocks, %d too far from play, %d meshes, %d triangles, made in %.0f ms"),
		Made, *Kinds, Skipped, Far, Cells.Num(), Tris, (FPlatformTime::Seconds() - T0) * 1000);
}
