// The runtime course's ground (see OTGRuntimeCourse.h): the heightmap made into tiles of mesh, the
// ponds' banks lifted and held, the water's levels settled, and the ground's height anywhere.

#include "World/OTGRuntimeCourse.h"

#include "Course/OTGCourseData.h"
#include "Glb/OTGGlb.h"
#include "World/OTGGrass.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Course/OTGTextures.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "World/OTGKiteDemo.h"
#include "World/OTGPalette.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"
#include "World/OTGScenery.h"

// The ground: the heightmap in tiles, each a mesh with four levels of detail (every sample, every
// 2nd, 4th, 8th), its edges hung with a skirt so tiles at different detail meet without a gap
void FOTGCourseGround::BuildGround(TFunction<void(float, const FString&)> Progress)
{
	PrepareGround();
	const int32 Total = TileCount * TileCount;
	for (int32 From = 0; From < Total; From += 32)
	{
		BuildGroundTiles(From, FMath::Min(From + 32, Total));
		if (Progress) Progress(0.05f + 0.5f * FMath::Min(From + 32, Total) / float(Total), TEXT("The ground"));
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Ground: %d tiles of %d samples, %d levels of detail"), Tiles.Num(), TileQuads, Lods);
}

void FOTGCourseGround::PrepareGround()
{
	// (the Simple (cartoon) quality: the flat colours by the masks, build_course.py build_toon_ground)
	UMaterialInterface* Base = otg::prefs::Cartoon() ? Load<UMaterialInterface>(TEXT("M_CourseGround_Toon")) : nullptr;
	if (otg::prefs::Cartoon()) UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Ground: Simple (cartoon) quality%s"), Base ? TEXT("") : TEXT(" - no M_CourseGround_Toon in the game's content, the usual ground"));
	if (!Base) Base = Load<UMaterialInterface>(TEXT("M_CourseGround_Runtime"));
	if (!Base) { UE_LOG(LogOTGRuntimeCourse, Error, TEXT("No M_CourseGround_Runtime in the game's content (unreal/make_assets.ps1)")); return; }
	Course->GroundMat = UMaterialInstanceDynamic::Create(Base, Course);
	Course->SetPictures(Course->GroundMat);
	if (const auto* Site=FOTGScenery::For(Course))
	{
		Course->GroundMat->SetVectorParameterValue(TEXT("RegionalSoil"),Site->Profile().Soil);
		Course->GroundMat->SetVectorParameterValue(TEXT("ExposureMix"),FLinearColor(Site->IsDry(),Site->IsLinks(),Site->IsPacific()));
	}
	if (!otg::prefs::Cartoon()) Course->Turf.ApplyBunkerTexture();
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Ground: mowing %s on the fairways, %s on the greens"), *Course->Data->MowFairway, *Course->Data->MowGreen);
	// (the fairways' and greens' colour, as the grass designer saved it)
	TMap<FString, FOTGTurfLook> Looks = Course->Turf.SavedTurfLooks();
	// Fill only the surfaces the course has no saved choice for.
	for (const FString& S : FOTGCourseTurf::TurfSlots())
		if (!Looks.Contains(S))
		{
			FOTGTurfLook L = FOTGCourseTurf::DefaultTurfLook(S);
			// Retain the close-cut normal map and work a local species
			// into its existing patch noise. Never replace a saved slot.
			if (Course->Scenery && !L.Texture.IsEmpty() && S!=TEXT("cut1"))
			{
				const auto& Local=Course->Scenery->Profile();
				const bool Wild=S==TEXT("rough") || S==TEXT("native");
				const FString Species=TEXT("OTG_")+FString(Wild ? Local.RoughSpecies : Local.Fairway);
				if (FOTGCourseTurf::TurfPreview(Species))
				{
					L.Mix.Add(Species);
					L.Share.Add(Wild ? .54f : S==TEXT("green") ? .18f:.35f);
				}
			}
			if (!L.IsOwn()) Looks.Add(S, L);
		}
	for (const auto& P : Looks) Course->Turf.SetTurfLook(P.Key, P.Value);
	LiftPondBanks();
	ExtendSeabed();
	SettleWater();
	Course->Water.PlanCreeks();   // (and HoldPonds, where a creek leaves a pond over it)
	PlanWaterWalls();
	Course->Pools.Plan();   // (the swimming pools' decks: the ground left out under them, BuildGroundTiles)
	const int32 N = Course->Data->HeightSamples;
	TileQuads = N > 2049 ? 128 : 64;   // (a tile's samples a side: bigger tiles on a big course)
	TileCount = FMath::DivideAndRoundUp(N - 1, TileQuads);
	PlanGroundTiles();
}

// Which of the ground's tiles to draw. The ground is a square round the course, and past the course
// - fields, roads, houses - it drew the rough: the rough's colour from a blurred photo, a flat dark
// green band between the course and the land round it (the satellite photos, BuildRealFarLand).
// Where the export has that land, a tile is drawn only if it, or one next to it, has some of the
// course in it - its surfaces (not the rough: that's everywhere) or its trees; the land round it
// shows through the rest, the grass kept off it.
void FOTGCourseGround::PlanGroundTiles()
{
	TileKeep.Reset();
	TileScenery.Reset();
	if (!FPaths::FileExists(FPaths::Combine(Course->Data->ExportDir, TEXT("farland.json"))) || TileCount <= 0) return;
	const int32 Count = TileCount, N = Course->Data->HeightSamples;
	const double TileCm = TileQuads * Course->Data->MetresPerSample * 100.0;
	// the course's surfaces in each tile (the masks: 0.5 on each outline) - not the rough or the meadow:
	// the meadow's mask is speckled over the fields all round, and kept them all
	TArray<bool> Has;
	Has.SetNumZeroed(Count * Count);
	auto TileOf = [&](double XCm, double YCm) {
		const int32 tx = FMath::FloorToInt(XCm / TileCm), ty = FMath::FloorToInt(YCm / TileCm);
		return tx >= 0 && ty >= 0 && tx < Count && ty < Count ? ty * Count + tx : INDEX_NONE;
	};
	for (const TCHAR* K : { TEXT("fairway"), TEXT("green"), TEXT("tee"), TEXT("bunker"), TEXT("water"), TEXT("stream"), TEXT("path"), TEXT("fringe") })
	{
		const otg::FPicture* P = Course->MaskPixels.Find(K);
		if (!P || !P->W || P->Pixels.Num() < P->W * P->H) continue;
		for (int32 j = 0; j < P->H; j++)
			for (int32 i = 0; i < P->W; i++)
				if (P->Pixels[j * P->W + i] > 128)
					if (const int32 t = TileOf((i + 0.5) / P->W * Course->LandCm, (j + 0.5) / P->H * Course->LandCm); t != INDEX_NONE) Has[t] = true;
	}
	// and its woods: a tile with a stand of trees in it (a few here and there don't count)
	TArray<int32> TreesIn;
	TreesIn.SetNumZeroed(Count * Count);
	if (const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("trees.json"))))
		if (J.IsValid() && J->Type == EJson::Array)
			for (const TSharedPtr<FJsonValue>& V : J->AsArray())
				if (const TSharedPtr<FJsonObject> T = V->AsObject())
					if (const int32 t = TileOf(T->GetNumberField(TEXT("x")), T->GetNumberField(TEXT("y"))); t != INDEX_NONE) TreesIn[t]++;
	const int32 Woods = FMath::Max(4, FMath::RoundToInt(15.0 * FMath::Square(TileCm / 6400.0)));   // (15 to a 64 m tile)
	// drawn: within about 130 m of the course's surfaces, or woods
	const int32 R = FMath::Max(1, FMath::CeilToInt(13000.0 / TileCm));
	TileKeep.SetNumZeroed(Count * Count);
	int32 Kept = 0;
	for (int32 ty = 0; ty < Count; ty++)
		for (int32 tx = 0; tx < Count; tx++)
		{
			bool bNear = TreesIn[ty * Count + tx] >= Woods;
			for (int32 dy = -R; dy <= R && !bNear; dy++)
				for (int32 dx = -R; dx <= R && !bNear; dx++)
				{
					const int32 x = tx + dx, y = ty + dy;
					bNear = x >= 0 && y >= 0 && x < Count && y < Count && Has[y * Count + x];
				}
			TileKeep[ty * Count + tx] = bNear;
		}
	// (and where the land round it can't follow the real heights - a mountainside - drawn from them in
	// its material instead: OTGCourseFarLand.cpp, FSceneryTiles)
	Course->FarLand.PlanSceneryTiles(Has);
	for (const bool bKeep : TileKeep) Kept += bKeep;
	// the grass kept off what's left out (it grows by the masks: the rough's and the meadow's)
	for (const TCHAR* K : { TEXT("rough"), TEXT("native") })
		if (otg::FPicture* P = Course->MaskPixels.Find(K))
			for (int32 j = 0; j < P->H && P->Pixels.Num() >= P->W * P->H; j++)
				for (int32 i = 0; i < P->W; i++)
					if (!GroundDrawnAt((i + 0.5) / P->W * Course->LandCm, (j + 0.5) / P->H * Course->LandCm)) P->Pixels[j * P->W + i] = 0;
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Ground: %d of %d tiles near the course drawn, the land round it in the rest"), Kept, Count * Count);
	(void)N;
}

bool FOTGCourseGround::GroundDrawnAt(double XCm, double YCm) const
{
	if (!TileKeep.Num()) return true;
	const double TileCm = TileQuads * Course->Data->MetresPerSample * 100.0;
	const int32 tx = FMath::FloorToInt(XCm / TileCm), ty = FMath::FloorToInt(YCm / TileCm);
	if (tx < 0 || ty < 0 || tx >= TileCount || ty >= TileCount) return false;
	return TileKeep[ty * TileCount + tx];
}

bool FOTGCourseGround::SceneryAt(double XCm, double YCm) const
{
	if (TileScenery.Num() != TileCount * TileCount) return false;
	const double TileCm = TileQuads * Course->Data->MetresPerSample * 100.0;
	const int32 tx = FMath::FloorToInt(XCm / TileCm), ty = FMath::FloorToInt(YCm / TileCm);
	if (tx < 0 || ty < 0 || tx >= TileCount || ty >= TileCount) return false;
	return TileScenery[ty * TileCount + tx];
}

// The heights the ground is drawn with. Round each pond (water_bodies.json's lakes: outline and
// level), the odd sample of the bank just outside the shoreline lies a little below the water: the
// water (drawn a few cm up, under the banks) shows through it as a dark pit, a row of them along the
// shore. Those within 3 m of the outline and up to 25 cm under the water are lifted just clear of
// it (the ball still plays on the course's own heights: a few cm)
void FOTGCourseGround::LiftPondBanks()
{
	Course->Water.PondLevels.Reset();
	Course->Water.PondOutlines.Reset();
	GroundHeights = Course->Data->Heights;
	const int32 N = Course->Data->HeightSamples;
	if (GroundHeights.Num() != N * N) return;
	BankShaped.Init(false, N * N);
	BankBed.Init(-1e9f, N * N);
	const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("water_bodies.json")));
	if (!J.IsValid() || J->Type != EJson::Array) return;
	const double Step = Course->Data->MetresPerSample * 100.0;
	const double ZScale = Course->Data->HeightRange * 100.0 / 65535.0;
	const double Clear = 8.0;   // cm over the water a metre and a half out (it's drawn WaterLiftCm up)
	const double BankRise = 35.0;   // cm a metre: the bank's slope through the waterline (a metre either side)
	constexpr int32 Reach = 3;                  // samples out from the outline
	int32 Lifted = 0;
	for (const TSharedPtr<FJsonValue>& B : J->AsArray())
	{
		const TSharedPtr<FJsonObject> O = B->AsObject();
		if (!O.IsValid() || O->GetStringField(TEXT("type")) != TEXT("lake")) continue;
		const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
		if (!O->TryGetArrayField(TEXT("points"), Pts) || Pts->Num() < 3) continue;
		TArray<FVector2D> Poly;
		double Level = 0;
		for (const TSharedPtr<FJsonValue>& P : *Pts)
		{
			const TSharedPtr<FJsonObject> Q = P->AsObject();
			Poly.Add(FVector2D(Q->GetNumberField(TEXT("x")), Q->GetNumberField(TEXT("y"))) / Step);
			Level = Q->GetNumberField(TEXT("z"));
		}
		FBox2D Box(Poly);
		const int32 Margin = Reach + 1;
		const int32 X0 = FMath::Max(0, FMath::FloorToInt(Box.Min.X) - Margin), Y0 = FMath::Max(0, FMath::FloorToInt(Box.Min.Y) - Margin);
		const int32 X1 = FMath::Min(N - 1, FMath::CeilToInt(Box.Max.X) + Margin), Y1 = FMath::Min(N - 1, FMath::CeilToInt(Box.Max.Y) + Margin);
		const int32 W = X1 - X0 + 1, H = Y1 - Y0 + 1;
		if (W <= 0 || H <= 0) continue;
		// inside the outline (crossings), then out from it a sample at a time
		TArray<uint8> Ring;
		Ring.SetNumZeroed(W * H);   // 1: water; 2..: that many - 1 samples out
		for (int32 y = 0; y < H; y++)
			for (int32 x = 0; x < W; x++)
			{
				const FVector2D S(X0 + x, Y0 + y);
				bool bIn = false;
				for (int32 a = 0, b = Poly.Num() - 1; a < Poly.Num(); b = a++)
					if ((Poly[a].Y > S.Y) != (Poly[b].Y > S.Y) && S.X < (Poly[b].X - Poly[a].X) * (S.Y - Poly[a].Y) / (Poly[b].Y - Poly[a].Y) + Poly[a].X) bIn = !bIn;
				if (bIn) Ring[y * W + x] = 1;
			}
		for (int32 r = 2; r <= Reach + 1; r++)
		{
			TArray<uint8> Next = Ring;
			for (int32 y = 0; y < H; y++)
				for (int32 x = 0; x < W; x++)
				{
					if (Ring[y * W + x]) continue;
					for (int32 dy = -1; dy <= 1 && !Next[y * W + x]; dy++)
						for (int32 dx = -1; dx <= 1; dx++)
						{
							const int32 u = x + dx, v = y + dy;
							if (u >= 0 && v >= 0 && u < W && v < H && Ring[v * W + u] == r - 1) { Next[y * W + x] = uint8(r); break; }
						}
				}
			Ring = MoveTemp(Next);
		}
		// (the water up to the bank's top: the low end of the ground 2-3 samples out round it - where
		// the grass starts - less a few cm. The outline's own level, its lowest point, often sat well
		// under it, and a strip of dug bank showed all round between the water and the grass)
		{
			TArray<double> Rim;
			for (int32 i = 0; i < W * H; i++)
				if (Ring[i] >= 3) Rim.Add(GroundHeights[(Y0 + i / W) * N + (X0 + i % W)] * ZScale);
			if (Rim.Num() > 8)
			{
				Rim.Sort();
				const double Top = Rim[Rim.Num() / 10] - 6.0;
				if (Top > Level) Level = FMath::Min(Top, Level + 200.0);
			}
		}
		Course->Water.PondLevels.Add(Level);
		// The bank shaped round the outline, rounded (its corners every 5 m or so were the water's edge:
		// straight runs and points): outside it the ground rises from just over the water to clear of it
		// over a metre and a half, inside it falls away under the water - one smooth slope through the
		// waterline, so the water's edge is the rounded outline. (Lifting the odd low sample on its own
		// made a sawtooth along the shore, each lifted sample a tooth.) Only the ground's drawing: the
		// ball plays on the course's own heights
		TArray<FVector2D> Round = Poly;
		for (int32 it = 0; it < 3 && Round.Num() >= 3; it++)
		{
			TArray<FVector2D> Next;
			for (int32 i = 0; i < Round.Num(); i++)
			{
				const FVector2D Pa = Round[i], Pb = Round[(i + 1) % Round.Num()];
				Next.Add(Pa * 0.75 + Pb * 0.25); Next.Add(Pa * 0.25 + Pb * 0.75);
			}
			Round = MoveTemp(Next);
		}
		TArray<FVector2D>& Kept = Course->Water.PondOutlines.AddDefaulted_GetRef();
		for (const FVector2D& P : Round) Kept.Add(P * Step);
		const double M = Course->Data->MetresPerSample;
		for (int32 y = 0; y < H; y++)
			for (int32 x = 0; x < W; x++)
			{
				const FVector2D S(X0 + x, Y0 + y);
				bool bIn = false;
				double D2 = TNumericLimits<double>::Max();
				for (int32 ia = 0, ib = Round.Num() - 1; ia < Round.Num(); ib = ia++)
				{
					const FVector2D& Pa = Round[ia]; const FVector2D& Pb = Round[ib];
					if ((Pa.Y > S.Y) != (Pb.Y > S.Y) && S.X < (Pb.X - Pa.X) * (S.Y - Pa.Y) / (Pb.Y - Pa.Y) + Pa.X) bIn = !bIn;
					const FVector2D AB = Pb - Pa;
					const double T = FMath::Clamp(FVector2D::DotProduct(S - Pa, AB) / FMath::Max(AB.SizeSquared(), 1e-9), 0.0, 1.0);
					D2 = FMath::Min(D2, FVector2D::DistSquared(S, Pa + AB * T));
				}
				const double D = FMath::Sqrt(D2) * M;   // (metres from the rounded outline)
				uint16& Hv = GroundHeights[(Y0 + y) * N + (X0 + x)];
				if (bIn ? D < 1.0 : D < 3.0) BankShaped[(Y0 + y) * N + (X0 + x)] = true;
				const double Z = Hv * ZScale;
				double Z2 = Z;
				// (the export carves the bed with a hard step along its raw outline - corners every 5 m -
				// a little ledge along the shore: near the outline the ground is blurred over 2 m first,
				// the step a slope)
				if (D < 3.5)
				{
					double Sum = 0, Wt = 0;
					for (int32 dy = -2; dy <= 2; dy++)
						for (int32 dx = -2; dx <= 2; dx++)
						{
							const int32 u = FMath::Clamp(X0 + x + dx, 0, N - 1), v = FMath::Clamp(Y0 + y + dy, 0, N - 1);
							const double w = FMath::Exp(-(dx * dx + dy * dy) / 2.5);
							Sum += Course->Data->Heights[v * N + u] * ZScale * w; Wt += w;
						}
					Z2 = FMath::Lerp(Sum / Wt, Z, FMath::SmoothStep(2.0, 3.5, D));
				}
				if (!bIn && D < 3.0)
				{
					// (from 2 cm over the water at the outline to Clear + 2 a metre out; ground more
					// than 60 cm under the water - a ditch beyond the bank - left as it is)
					// (the lift fading out from 1.5 m to 3 m: lifted to a fixed height right out to 3 m, a ridge
					// ran along the shore where it stopped, a straight step)
					// (a steady 15 cm a metre through the waterline, not eased in: flat there - the SmoothStep's
					// zero slope at the outline - a centimetre either way moved the waterline a metre, and the
					// landscape's coarser squares further off drew it as a sawtooth)
					// (one straight slope through the waterline, the water's own height - Level + WaterLiftCm -
					// right on the outline: at 15 cm a metre, and 4 cm lower just inside it than just outside,
					// the water's few cm of waves and the ground's triangles moved its edge half a metre either
					// way, a sawtooth of land points along the shore)
					const double Water = Level + WaterLiftCm;
					const double Want = Water + BankRise * FMath::Min(D, 1.0) + Clear * FMath::Clamp(D - 1.0, 0.0, 0.5);
					if (Z2 < Want && Z2 > Level - 60.0) Z2 += (Want - Z2) * (1.0 - FMath::SmoothStep(1.5, 3.0, D));
					// (and higher ground brought down to the slope near the water, exactly on it within a metre:
					// only lifting, the ground's own bumps by the outline stood out into the water as chunks of
					// land; past a metre, back to its own shape by 2.5 m)
					if (D < 1.0) Z2 = Want;
					else if (Z2 > Want) Z2 = FMath::Lerp(Want, Z2, FMath::SmoothStep(1.0, 2.5, D));
				}
				else if (bIn)
				{
					// (the same slope on down under the water, then 30 cm a metre on down - exactly on it,
					// however high or low the ground was, but for high ground past a metre in: an island.
					// SettleWater then digs the bed - 1.6 m under the export's level, which can sit metres
					// under the water's - never above this slope: the slope meets its floor, no cliff. Stopped
					// 2 m in, then at a fixed depth, the bed beyond fell to SettleWater's floor in a cliff along
					// the grid's squares: pale blocks under the water all along the shore)
					const double Water = Level + WaterLiftCm;
					const double Cap = Water - BankRise * FMath::Min(D, 1.0) - 30.0 * FMath::Max(D - 1.0, 0.0);
					if (D < 1.0 || Z2 < Level + 60.0) { Z2 = Cap; BankBed[(Y0 + y) * N + (X0 + x)] = float(Cap); }
					else BankShaped[(Y0 + y) * N + (X0 + x)] = true;
				}
				if (FMath::Abs(Z2 - Z) > 0.5) { Hv = uint16(FMath::Clamp(FMath::RoundToDouble(Z2 / ZScale), 0.0, 65535.0)); Lifted++; }
			}
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Pond banks: %d samples shaped round the rounded outlines"), Lifted);
}

// The walls at the water's edge. A green or tee built out into a pond - an island green, a peninsula -
// is held up by a wall of stone or timber where its turf meets the water; maps don't draw them, so
// they're found from the course itself: along each pond's (rounded) outline, every 30 cm, the mown
// surfaces just inland - a green's, collar's or tee's outline within 4 m of the water, or a fairway's
// within 1.5 m (most fairways by a pond end at a natural bank, a strip of rough before it) - and the
// shores of an island or peninsula with a green or tee on it, all round. Those stretches, gaps of up to
// 4 m closed, 6 m or longer, run on 1.5 m past each end, are the found walls (Water.AutoWalls). The
// course designer's own (FOTGBridgeDesign: found ones taken out or given their own look, others added)
// are put with them by ApplyWalls. -nowalls: none found
namespace
{
	constexpr double WallSpacing = 30.0;   // cm between a wall's points (and the ponds' edges')
}

double FOTGCourseGround::CourseCmAt(double X, double Y) const
{
	const int32 N = Course->Data->HeightSamples;
	const double Step = Course->Data->MetresPerSample * 100.0, ZScale = Course->Data->HeightRange * 100.0 / 65535.0;
	const TArray<uint16>& H = DataHeightsBeforeWalls.Num() == N * N ? DataHeightsBeforeWalls : Course->Data->Heights;
	const double U = FMath::Clamp(X / Step, 0.0, N - 1.001), V = FMath::Clamp(Y / Step, 0.0, N - 1.001);
	const int32 I = FMath::FloorToInt32(U), J = FMath::FloorToInt32(V);
	const double Fu = U - I, Fv = V - J;
	return (FMath::Lerp(FMath::Lerp(double(H[J * N + I]), double(H[J * N + I + 1]), Fu), FMath::Lerp(double(H[(J + 1) * N + I]), double(H[(J + 1) * N + I + 1]), Fu), Fv)) * ZScale;
}

// A wall along pond Pond's edge from point First, Count points on (round the loop)
bool FOTGCourseGround::WallAlong(int32 Pond, int32 First, int32 Count, FOTGCourseWater::FWall& Out) const
{
	const FOTGCourseWater& Wt = Course->Water;
	if (!Wt.PondEdge.IsValidIndex(Pond) || Count < 2) return false;
	const TArray<FVector2D>& S = Wt.PondEdge[Pond];
	const TArray<FVector2D>& In = Wt.PondEdgeIn[Pond];
	const int32 M = S.Num();
	if (M < 3) return false;
	Out = FOTGCourseWater::FWall();
	Out.Level = Wt.PondLevels[Pond];
	TArray<double> Tops;
	for (int32 k = 0; k < Count; k++)
	{
		const int32 i = ((First + k) % M + M) % M;
		const FVector2D Q = S[i] + In[i] * 250.0;
		// (a wall shows at least 45 cm over the water: the turf behind raised to it)
		Tops.Add(FMath::Clamp(CourseCmAt(Q.X, Q.Y), Out.Level + 45.0, Out.Level + 250.0));
		Out.Pts.Add(FVector(S[i].X, S[i].Y, 0));
		Out.In.Add(In[i]);
	}
	// (the top smoothed along it, over 3 m: the turf's height steps from sample to sample)
	for (int32 k = 0; k < Out.Pts.Num(); k++)
	{
		double Sum = 0; int32 C = 0;
		for (int32 j = FMath::Max(0, k - 5); j <= FMath::Min(Out.Pts.Num() - 1, k + 5); j++) { Sum += Tops[j]; C++; }
		Out.Pts[k].Z = Sum / C;
	}
	return true;
}

// A wall from the pond's edge nearest A to the one nearest B (land cm), the shorter way round: both
// within 15 m of the same pond's edge
bool FOTGCourseGround::WallBetween(const FVector2D& A, const FVector2D& B, FOTGCourseWater::FWall& Out) const
{
	const FOTGCourseWater& Wt = Course->Water;
	int32 Pond = -1, Ia = -1;
	double Best = 1500.0 * 1500.0;
	for (int32 p = 0; p < Wt.PondEdge.Num(); p++)
		for (int32 i = 0; i < Wt.PondEdge[p].Num(); i++)
		{
			const double D2 = FVector2D::DistSquared(Wt.PondEdge[p][i], A);
			if (D2 < Best) { Best = D2; Pond = p; Ia = i; }
		}
	if (Pond < 0) return false;
	const TArray<FVector2D>& S = Wt.PondEdge[Pond];
	int32 Ib = -1;
	Best = 1500.0 * 1500.0;
	for (int32 i = 0; i < S.Num(); i++)
	{
		const double D2 = FVector2D::DistSquared(S[i], B);
		if (D2 < Best) { Best = D2; Ib = i; }
	}
	if (Ib < 0 || Ib == Ia) return false;
	const int32 M = S.Num();
	const int32 Fwd = ((Ib - Ia) % M + M) % M, Back = M - Fwd;
	return Fwd <= Back ? WallAlong(Pond, Ia, Fwd + 1, Out) : WallAlong(Pond, Ib, Back + 1, Out);
}

void FOTGCourseGround::PlanWaterWalls()
{
	FOTGCourseWater& Wt = Course->Water;
	Wt.Walls.Reset(); Wt.AutoWalls.Reset(); Wt.PondEdge.Reset(); Wt.PondEdgeIn.Reset();
	const int32 N = Course->Data->HeightSamples;
	if (GroundHeights.Num() != N * N || Wt.PondOutlines.Num() != Wt.PondLevels.Num()) return;
	// (the ground as it is before any wall: walls changed later start again from it - ApplyWalls)
	HeightsBeforeWalls = GroundHeights;
	DataHeightsBeforeWalls = Course->Data->Heights;
	const double Land = Course->LandCm;
	auto MaskAt = [&](const TCHAR* K, double X, double Y) -> float {
		const otg::FPicture* P = Course->MaskPixels.Find(K);
		if (!P || !P->W || !P->H || Land <= 0) return 0.f;
		const int32 I = FMath::Clamp(FMath::FloorToInt32(X / Land * P->W), 0, P->W - 1), J = FMath::Clamp(FMath::FloorToInt32(Y / Land * P->H), 0, P->H - 1);
		return P->Pixels[(J * P->W + I) * FMath::Max(1, P->Channels)] / 255.f;
	};
	auto Inside = [](const TArray<FVector2D>& Poly, const FVector2D& S) {
		bool bIn = false;
		for (int32 a = 0, b = Poly.Num() - 1; a < Poly.Num(); b = a++)
			if ((Poly[a].Y > S.Y) != (Poly[b].Y > S.Y) && S.X < (Poly[b].X - Poly[a].X) * (S.Y - Poly[a].Y) / (Poly[b].Y - Poly[a].Y) + Poly[a].X) bIn = !bIn;
		return bIn;
	};
	const bool bFind = !FParse::Param(FCommandLine::Get(), TEXT("nowalls"));
	for (int32 p = 0; p < Wt.PondOutlines.Num(); p++)
	{
		const TArray<FVector2D>& O = Wt.PondOutlines[p];
		TArray<FVector2D>& S = Wt.PondEdge.AddDefaulted_GetRef();
		TArray<FVector2D>& In = Wt.PondEdgeIn.AddDefaulted_GetRef();
		if (O.Num() < 3) continue;
		// the outline every 30 cm, round the loop, and the way inland at each point
		double Carry = 0;
		for (int32 i = 0; i < O.Num(); i++)
		{
			const FVector2D A = O[i], B = O[(i + 1) % O.Num()];
			const double L = FVector2D::Distance(A, B);
			for (double T = Carry; T < L; T += WallSpacing) S.Add(A + (B - A) * (T / FMath::Max(L, 1e-6)));
			Carry = FMath::Fmod(Carry - L, WallSpacing);
			if (Carry < 0) Carry += WallSpacing;
		}
		const int32 M = S.Num();
		In.SetNum(M);
		for (int32 i = 0; i < M; i++)
		{
			const FVector2D T = (S[(i + 1) % M] - S[(i + M - 1) % M]).GetSafeNormal();
			FVector2D Nrm(T.Y, -T.X);
			if (Inside(O, S[i] + Nrm * 60.0)) Nrm = -Nrm;   // (inland: away from the water)
			In[i] = Nrm;
		}
		if (M < 20 || !bFind) continue;
		TArray<bool> Want;
		Want.Init(false, M);
		int32 Any = 0;
		for (int32 i = 0; i < M; i++)
		{
			const FVector2D Nrm = In[i];
			for (const double D : { 60.0, 120.0, 200.0, 300.0, 400.0 })
			{
				const FVector2D Q = S[i] + Nrm * D;
				const float Cut = FMath::Max3(MaskAt(TEXT("green"), Q.X, Q.Y), MaskAt(TEXT("fringe"), Q.X, Q.Y), MaskAt(TEXT("tee"), Q.X, Q.Y));
				if (Cut >= 0.5f || (D <= 150.0 && MaskAt(TEXT("fairway"), Q.X, Q.Y) >= 0.5f)) { Want[i] = true; break; }
			}
			// (an island or a peninsula with a green or tee on it: water again across the land - straight
			// in, or 50 degrees either side, within 70 m - for two of the three, and a green or tee on the
			// way. Walled all round, as island greens are; a pond's outer bank looks inland at dry land)
			if (!Want[i])
			{
				int32 Across = 0;
				bool bTurf = false;
				for (const double A : { -50.0, 0.0, 50.0 })
				{
					const FVector2D R = Nrm.GetRotated(A);
					for (double D = 150.0; D <= 7000.0; D += 100.0)
					{
						const FVector2D Q = S[i] + R * D;
						if (MaskAt(TEXT("water"), Q.X, Q.Y) >= 0.5f) { if (D >= 300.0) Across++; break; }
						if (!bTurf && FMath::Max(MaskAt(TEXT("green"), Q.X, Q.Y), MaskAt(TEXT("tee"), Q.X, Q.Y)) >= 0.5f) bTurf = true;
					}
				}
				Want[i] = Across >= 2 && bTurf;
			}
			if (Want[i]) Any++;
		}
		if (!Any) continue;
		// (gaps of up to 4 m closed, round the loop)
		{
			const int32 Gap = FMath::RoundToInt32(400.0 / WallSpacing);
			TArray<bool> Closed = Want;
			for (int32 i = 0; i < M; i++)
			{
				if (!Want[i] || Want[(i + 1) % M]) continue;
				for (int32 k = 2; k <= Gap + 1; k++)
					if (Want[(i + k) % M]) { for (int32 j = 1; j < k; j++) Closed[(i + j) % M] = true; break; }
			}
			Want = MoveTemp(Closed);
		}
		// the runs (a whole loop: the pond walled all round)
		const int32 MinRun = FMath::RoundToInt32(600.0 / WallSpacing), Extend = FMath::RoundToInt32(150.0 / WallSpacing);
		int32 Start = -1;
		for (int32 i = 0; i < M; i++) if (!Want[i]) { Start = i; break; }
		TArray<TPair<int32, int32>> Runs;   // (first, count)
		if (Start < 0) Runs.Add({ 0, M });
		else
			for (int32 k = 1; k <= M; k++)
			{
				const int32 i = (Start + k) % M;
				if (!Want[i]) continue;
				int32 n = 0;
				while (n < M && Want[(i + n) % M]) n++;
				Runs.Add({ i, n });
				k += n;
			}
		for (const TPair<int32, int32>& R : Runs)
		{
			if (R.Value < MinRun) continue;
			const bool bLoop = R.Value >= M;
			FOTGCourseWater::FWall W;
			if (WallAlong(p, bLoop ? 0 : R.Key - Extend, bLoop ? M + 1 : FMath::Min(M, R.Value + 2 * Extend), W)) Wt.AutoWalls.Add(MoveTemp(W));
		}
	}
	ApplyWalls(false);
}

// The walls as the course's bridge design has them: the found ones (taken out, or their own look, by an
// edit within 2 m of one of their points; the rest the design's Walls look) and the ones added. The
// ground started again from as it was before any wall, then raised behind each wall to its top (a
// little under it) for 2 m, easing back to its own by 3.5 m, and dropped well under the water for the
// metre and a half in front - the ground's drawing and the ball's alike, so a ball on the turf rolls
// over the top and in. bRedraw: the ground's tiles round the walls, as they were and as they are now,
// drawn again (a change in the designer)
void FOTGCourseGround::ApplyWalls(bool bRedraw)
{
	FOTGCourseWater& Wt = Course->Water;
	UOTGCourseData* D = Course->Data;
	const int32 N = D->HeightSamples;
	if (HeightsBeforeWalls.Num() != N * N || DataHeightsBeforeWalls.Num() != N * N) return;
	const double Step = D->MetresPerSample * 100.0;
	const double ZScale = D->HeightRange * 100.0 / 65535.0;
	auto BoxOf = [](const FOTGCourseWater::FWall& W) { FBox2D B(ForceInit); for (const FVector& P : W.Pts) B += FVector2D(P.X, P.Y); return B.ExpandBy(450.0); };
	TArray<FBox2D> Touched;
	for (const FOTGCourseWater::FWall& W : Wt.Walls) if (W.Look != TEXT("none")) Touched.Add(BoxOf(W));
	auto ToLand = [&](double X, double Z) { return FVector2D((X - D->HeightX0) * 100.0, (D->HeightZ1 - Z) * 100.0); };
	Wt.Walls.Reset();
	for (int32 a = 0; a < Wt.AutoWalls.Num(); a++)
	{
		FOTGCourseWater::FWall W = Wt.AutoWalls[a];
		W.Look = D->Bridges.Walls;
		W.Edit = -1;
		for (int32 e = 0; e < D->Bridges.WallEdits.Num() && W.Edit < 0; e++)
		{
			const FVector2D At = ToLand(D->Bridges.WallEdits[e].X, D->Bridges.WallEdits[e].Z);
			for (const FVector& P : W.Pts) if (FVector2D::DistSquared(FVector2D(P.X, P.Y), At) < 200.0 * 200.0) { W.Edit = e; break; }
		}
		if (W.Edit >= 0)
		{
			const FOTGWallEdit& E = D->Bridges.WallEdits[W.Edit];
			if (E.bRemoved) continue;
			if (!E.Look.IsEmpty()) W.Look = E.Look;
		}
		W.Auto = a;
		Wt.Walls.Add(MoveTemp(W));
	}
	for (int32 a = 0; a < D->Bridges.AddedWalls.Num(); a++)
	{
		const FOTGAddedWall& A = D->Bridges.AddedWalls[a];
		FOTGCourseWater::FWall W;
		if (!WallBetween(ToLand(A.AX, A.AZ), ToLand(A.BX, A.BZ), W)) continue;
		W.Look = A.Look;
		W.Added = a;
		Wt.Walls.Add(MoveTemp(W));
	}
	// the ground started again, then shaped round the walls that stand
	GroundHeights = HeightsBeforeWalls;
	D->Heights = DataHeightsBeforeWalls;
	int32 Shaped = 0;
	for (const FOTGCourseWater::FWall& Wall : Wt.Walls)
	{
		if (Wall.Look == TEXT("none")) continue;
		const FBox2D Box = BoxOf(Wall);
		Touched.Add(Box);
		const int32 X0 = FMath::Max(0, FMath::FloorToInt32(Box.Min.X / Step)), Y0 = FMath::Max(0, FMath::FloorToInt32(Box.Min.Y / Step));
		const int32 X1 = FMath::Min(N - 1, FMath::CeilToInt32(Box.Max.X / Step)), Y1 = FMath::Min(N - 1, FMath::CeilToInt32(Box.Max.Y / Step));
		for (int32 y = Y0; y <= Y1; y++)
			for (int32 x = X0; x <= X1; x++)
			{
				const FVector2D Sp(x * Step, y * Step);
				int32 Best = -1;
				double Bd = 1e300;
				for (int32 k = 0; k < Wall.Pts.Num(); k++)
				{
					const double D2 = FVector2D::DistSquared(Sp, FVector2D(Wall.Pts[k].X, Wall.Pts[k].Y));
					if (D2 < Bd) { Bd = D2; Best = k; }
				}
				if (Best < 0 || Bd > 400.0 * 400.0) continue;
				// (at the run's ends, only what's beside it: not the ground beyond its last point)
				if ((Best == 0 || Best == Wall.Pts.Num() - 1) && Wall.Pts.Num() > 2)
				{
					const FVector2D Along = (FVector2D(Wall.Pts[Best == 0 ? 1 : Best - 1]) - FVector2D(Wall.Pts[Best])).GetSafeNormal();
					if (FVector2D::DotProduct(Sp - FVector2D(Wall.Pts[Best]), Along) < -20.0) continue;
				}
				const double Dn = FVector2D::DotProduct(Sp - FVector2D(Wall.Pts[Best]), Wall.In[Best]);   // (cm inland)
				uint16& Hv = GroundHeights[y * N + x];
				const double Z = Hv * ZScale;
				double Z2 = Z;
				const double Want = Wall.Pts[Best].Z - 3.0, K = 1.0 - FMath::SmoothStep(200.0, 350.0, Dn);
				if (Dn >= -20.0 && Dn <= 350.0) { if (Want > Z2) Z2 += (Want - Z2) * K; }
				else if (Dn < -20.0 && Dn > -150.0) Z2 = FMath::Min(Z2, Wall.Level - 40.0);
				if (FMath::Abs(Z2 - Z) > 0.5) { Hv = uint16(FMath::Clamp(FMath::RoundToDouble(Z2 / ZScale), 0.0, 65535.0)); BankShaped[y * N + x] = true; Shaped++; }
				// (and the ball's ground behind it the same)
				if (Dn >= -20.0 && Dn <= 350.0)
				{
					uint16& Bv = D->Heights[y * N + x];
					const double Wv = Want / ZScale;
					if (Wv > Bv) Bv = uint16(FMath::Clamp(FMath::RoundToDouble(Bv + (Wv - Bv) * K), 0.0, 65535.0));
				}
			}
	}
	// (as the ball meets them: course metres - AOTGRound::BuildCollider)
	D->WaterWalls.Reset();
	for (const FOTGCourseWater::FWall& Wall : Wt.Walls)
	{
		if (Wall.Look == TEXT("none")) continue;
		UOTGCourseData::FWaterWall& B = D->WaterWalls.AddDefaulted_GetRef();
		B.Bottom = D->HeightBase + (Wall.Level - 35.0) / 100.0;
		for (int32 k = 0; k < Wall.Pts.Num(); k++)
		{
			B.Pts.Add(FVector2D(D->HeightX0 + Wall.Pts[k].X / 100.0, D->HeightZ1 - Wall.Pts[k].Y / 100.0));
			B.In.Add(FVector2D(Wall.In[k].X, -Wall.In[k].Y));
			B.Top.Add(D->HeightBase + Wall.Pts[k].Z / 100.0);
		}
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Water walls: %d found, %d standing (%d added), %d ground samples shaped round them"), Wt.AutoWalls.Num(), D->WaterWalls.Num(), D->Bridges.AddedWalls.Num(), Shaped);
	if (!bRedraw || !Touched.Num() || TileCount <= 0) return;
	// the ground's tiles round the walls drawn again
	const double TileCm = TileQuads * D->MetresPerSample * 100.0;
	TSet<int32> Redo;
	for (const FBox2D& B : Touched)
		for (int32 ty = FMath::Max(0, FMath::FloorToInt32(B.Min.Y / TileCm)); ty <= FMath::Min(TileCount - 1, FMath::FloorToInt32(B.Max.Y / TileCm)); ty++)
			for (int32 tx = FMath::Max(0, FMath::FloorToInt32(B.Min.X / TileCm)); tx <= FMath::Min(TileCount - 1, FMath::FloorToInt32(B.Max.X / TileCm)); tx++)
				Redo.Add(ty * TileCount + tx);
	RedrawTiles(Redo);
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Water walls: %d ground tiles drawn again"), Redo.Num());
}

void FOTGCourseGround::RedrawTiles(const TSet<int32>& Which)
{
	for (const int32 Idx : Which)
	{
		if (TObjectPtr<UStaticMeshComponent>* C = TileAt.Find(Idx))
		{
			if (*C) { Tiles.Remove(*C); (*C)->DestroyComponent(); }
			TileAt.Remove(Idx);
		}
		BuildGroundTiles(Idx, Idx + 1);
	}
}

// A pond held by its bank where a creek leaves it from below (PondHolds: PlanCreeks). There the ground
// beside the pond - the creek's channel, dug by SettleWater under the export's own water - lay well
// under the pond's water, which stood over it in mid-air, the sheet's square edge showing as stairs.
// Within 15 m of the creek's end the ground's raised to a berm: its top 3 m wide just over the water,
// its outside falling about 30 degrees to the ground, fading out from 10 to 15 m (raised all round
// every pond, it left a sawtooth along their shores). Only the ground's drawing
void FOTGCourseGround::HoldPonds()
{
	BermCells.Reset();
	if (FParse::Param(FCommandLine::Get(), TEXT("oldbanks"))) return;   // (-oldbanks: as LiftPondBanks left them)
	const int32 N = Course->Data->HeightSamples;
	if (GroundHeights.Num() != N * N) return;
	const double Step = Course->Data->MetresPerSample * 100.0;
	const double ZScale = Course->Data->HeightRange * 100.0 / 65535.0;
	constexpr double BermCm = 1200.0, Fall = 0.55, Clear = 8.0;   // (its reach; its fall, cm a cm: about 30 degrees)
	constexpr double Near = 1000.0, Far = 1500.0;   // (round the creek's end: full, fading out)
	int32 Raised = 0;
	BermCells.Reset();
	for (const FOTGCourseWater::FPondHold& Hold : Course->Water.PondHolds)
	{
		const int32 k = Hold.Pond;
		if (!Course->Water.PondOutlines.IsValidIndex(k) || !Course->Water.PondLevels.IsValidIndex(k)) continue;
		const TArray<FVector2D>& R = Course->Water.PondOutlines[k];
		if (R.Num() < 3) continue;
		const double Level = Course->Water.PondLevels[k];
		const int32 Before = Raised;
		FVector2D Sum(0, 0); double MaxUp = 0;
		const FBox2D Box(Hold.At - FVector2D(Far + Step), Hold.At + FVector2D(Far + Step));
		const int32 X0 = FMath::Max(0, FMath::FloorToInt(Box.Min.X / Step)), Y0 = FMath::Max(0, FMath::FloorToInt(Box.Min.Y / Step));
		const int32 X1 = FMath::Min(N - 1, FMath::CeilToInt(Box.Max.X / Step)), Y1 = FMath::Min(N - 1, FMath::CeilToInt(Box.Max.Y / Step));
		for (int32 y = Y0; y <= Y1; y++)
			for (int32 x = X0; x <= X1; x++)
			{
				uint16& Hv = GroundHeights[y * N + x];
				const double Z = Hv * ZScale;
				if (Z >= Level + 2.0 + Clear) continue;   // (high enough whatever: the usual bank)
				const FVector2D S(x * Step, y * Step);
				const double K = 1.0 - FMath::SmoothStep(Near, Far, FVector2D::Distance(S, Hold.At));
				if (K <= 0) continue;
				bool bIn = false;
				double D2 = TNumericLimits<double>::Max();
				for (int32 ia = 0, ib = R.Num() - 1; ia < R.Num(); ib = ia++)
				{
					const FVector2D& Pa = R[ia]; const FVector2D& Pb = R[ib];
					if ((Pa.Y > S.Y) != (Pb.Y > S.Y) && S.X < (Pb.X - Pa.X) * (S.Y - Pa.Y) / (Pb.Y - Pa.Y) + Pa.X) bIn = !bIn;
					const FVector2D AB = Pb - Pa;
					const double T = FMath::Clamp(FVector2D::DotProduct(S - Pa, AB) / FMath::Max(AB.SizeSquared(), 1e-9), 0.0, 1.0);
					D2 = FMath::Min(D2, FVector2D::DistSquared(S, Pa + AB * T));
				}
				if (bIn) continue;
				const double D = FMath::Sqrt(D2);   // (cm from the rounded outline)
				if (D > BermCm) continue;
				// (its top 3 m wide, just over the water: the water's drawn that far past the outline - a lake's
				// rectangle, a still pond's sheet - and over a berm falling from 1.5 m it hung in the air, black)
				const double Berm = FMath::Lerp(Z, Level + 2.0 + Clear * FMath::SmoothStep(0.0, 100.0, D) - FMath::Max(0.0, D - 320.0) * Fall, K);
				if (Berm > Z + 0.5) { Hv = uint16(FMath::Clamp(FMath::CeilToDouble(Berm / ZScale), 0.0, 65535.0)); Raised++; Sum += S; MaxUp = FMath::Max(MaxUp, Berm - Z); }
				if (Berm > Z + 15.0) BermCells.Add(FIntPoint(x, y));
			}
		if (Raised > Before) UE_LOG(LogOTGRuntimeCourse, Display, TEXT("  pond %d: berm at %d samples round %.0f %.0f, up to %.0f cm"), k, Raised - Before, Sum.X / (Raised - Before), Sum.Y / (Raised - Before), MaxUp);
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Ponds held: the ground raised to a berm at %d samples"), Raised);
}

// The water's surface (water.glb: a point on each of the ground's samples, at its water's level),
// before the ground is drawn. A stream's level comes in steps along it - a line across it at each,
// the water a few cm higher on one side - so the levels are smoothed into an even slope (the edges
// never raised: they're tucked under the banks). And the ground under the water is kept below it:
// where the ground rose through it, brown patches showed in the middle of a pond or stream.
void FOTGCourseGround::SettleWater()
{
	Course->Water.bWaterSettled = true;
	Course->Water.WaterPos.Reset();
	Course->Water.WaterIdx.Reset();
	otg::FGlbMesh G;
	if (!otg::ReadGlb(FPaths::Combine(Course->Data->ExportDir, TEXT("water.glb")), G) || !G.Positions.Num()) return;
	Course->Water.WaterPos = MoveTemp(G.Positions);
	Course->Water.WaterIdx = MoveTemp(G.Indices);
	const int32 N = Course->Data->HeightSamples;
	const double Mps = Course->Data->MetresPerSample;
	if (GroundHeights.Num() != N * N || Mps <= 0) return;
	// each point's sample (the surface is on the ground's grid; one off it is left alone)
	TArray<int32> At;
	At.Init(INDEX_NONE, N * N);
	TArray<int32> Cell;
	Cell.Init(INDEX_NONE, Course->Water.WaterPos.Num());
	for (int32 v = 0; v < Course->Water.WaterPos.Num(); v++)
	{
		const double fi = Course->Water.WaterPos[v].X / Mps, fj = Course->Water.WaterPos[v].Z / Mps;
		const int32 i = FMath::RoundToInt(fi), j = FMath::RoundToInt(fj);
		if (i < 0 || j < 0 || i >= N || j >= N || FMath::Abs(fi - i) > 0.05 || FMath::Abs(fj - j) > 0.05 || At[j * N + i] != INDEX_NONE) continue;
		At[j * N + i] = v;
		Cell[v] = j * N + i;
	}
	// an edge point: one without water on all four sides
	auto Nb = [&](int32 k, int32 d) -> int32 {
		const int32 i = k % N, j = k / N;
		const int32 u = i + (d == 0 ? 1 : d == 1 ? -1 : 0), w = j + (d == 2 ? 1 : d == 3 ? -1 : 0);
		return u < 0 || w < 0 || u >= N || w >= N ? INDEX_NONE : At[w * N + u];
	};
	TArray<bool> Edge;
	Edge.Init(true, Course->Water.WaterPos.Num());
	for (int32 v = 0; v < Course->Water.WaterPos.Num(); v++)
		if (Cell[v] != INDEX_NONE) Edge[v] = Nb(Cell[v], 0) == INDEX_NONE || Nb(Cell[v], 1) == INDEX_NONE || Nb(Cell[v], 2) == INDEX_NONE || Nb(Cell[v], 3) == INDEX_NONE;
	// the levels smoothed: a few passes of each point to its neighbours' average (a step of 20 cm
	// spreads over 10 m or so; a still pond stays flat)
	TArray<float> L, Next;
	L.SetNum(Course->Water.WaterPos.Num());
	for (int32 v = 0; v < Course->Water.WaterPos.Num(); v++) L[v] = Course->Water.WaterPos[v].Y;
	const TArray<float> L0 = L;
	for (int32 Pass = 0; Pass < 24; Pass++)
	{
		Next = L;
		for (int32 v = 0; v < Course->Water.WaterPos.Num(); v++)
		{
			if (Cell[v] == INDEX_NONE) continue;
			double Sum = L[v] * 2.0, W = 2.0;
			for (int32 d = 0; d < 4; d++)
				if (const int32 u = Nb(Cell[v], d); u != INDEX_NONE) { Sum += L[u]; W += 1.0; }
			Next[v] = float(Sum / W);
		}
		Swap(L, Next);
	}
	// how far each point is from the water's edge (samples): the bed shelves down from the banks - the
	// water's see-through where it's shallow, and a ridge of bed left between two pieces of a stream,
	// or a high spot, showed through it as a light band or a brown patch
	TArray<int32> FromEdge;
	FromEdge.Init(MAX_int32, Course->Water.WaterPos.Num());
	{
		TArray<int32> Front;
		for (int32 v = 0; v < Course->Water.WaterPos.Num(); v++) if (Cell[v] != INDEX_NONE && Edge[v]) { FromEdge[v] = 0; Front.Add(v); }
		for (int32 r = 1; Front.Num() && r < 64; r++)
		{
			TArray<int32> Out;
			for (const int32 v : Front)
				for (int32 d = 0; d < 4; d++)
					if (const int32 u = Nb(Cell[v], d); u != INDEX_NONE && FromEdge[u] == MAX_int32) { FromEdge[u] = r; Out.Add(u); }
			Front = MoveTemp(Out);
		}
	}
	int32 Moved = 0, Lowered = 0;
	const double ZScale = Course->Data->HeightRange * 100.0 / 65535.0;   // (cm per height step)
	for (int32 v = 0; v < Course->Water.WaterPos.Num(); v++)
	{
		if (Cell[v] == INDEX_NONE) continue;
		const float Lv = Edge[v] ? FMath::Min(L[v], L0[v]) : L[v];
		if (FMath::Abs(Lv - L0[v]) > 0.01f) Moved++;
		Course->Water.WaterPos[v].Y = Lv;
		if (Edge[v]) continue;
		// (not a pond's shore LiftPondBanks shaped: this water's edge is the export's outline, in steps of
		// the ground's grid, and digging under it after the shore was smoothed cut that comb of steps back
		// into the bank - the waterline zigzagged in square teeth all along it)
		if (BankShaped.IsValidIndex(Cell[v]) && BankShaped[Cell[v]]) continue;
		// (the water is drawn WaterLiftCm up; the heights are cm over the export's base, as its levels)
		uint16& Hv = GroundHeights[Cell[v]];
		// (30 cm down a sample in from the edge, then 35 cm more a metre, to 1.6 m)
		const double DepthCm = FMath::Min(160.0, 30.0 + 35.0 * (FMath::Min(FromEdge[v], 64) - 1) * Mps);
		const double Want = Lv * 100.0 - DepthCm;
		// (in a pond: the bank's slope down from the shore until it meets this floor, then the floor -
		// LiftPondBanks left the ground on the slope)
		if (BankBed.IsValidIndex(Cell[v]) && BankBed[Cell[v]] > -1e8f)
		{
			const double Bed = FMath::Max(Want, double(BankBed[Cell[v]]));
			if (FMath::Abs(Hv * ZScale - Bed) > 0.5) { Hv = uint16(FMath::Clamp(FMath::RoundToDouble(Bed / ZScale), 0.0, 65535.0)); Lowered++; }
			continue;
		}
		if (Hv * ZScale > Want) { Hv = uint16(FMath::Clamp(FMath::FloorToDouble(Want / ZScale), 0.0, 65535.0)); Lowered++; }
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Water: %d points' levels smoothed, the ground lowered under it at %d"), Moved, Lowered);
}

// Tiles From..To-1 of the ground (row by row)
void FOTGCourseGround::BuildGroundTiles(int32 From, int32 To)
{
	if (!Course->GroundMat) return;

	const int32 N = Course->Data->HeightSamples;
	const double Step = Course->Data->MetresPerSample * 100.0;
	const double ZScale = Course->Data->HeightRange * 100.0 / 65535.0;
	const TArray<uint16>& Hs = GroundHeights.Num() == N * N ? GroundHeights : Course->Data->Heights;
	auto Z = [&](int32 i, int32 j) { return double(Hs[FMath::Clamp(j, 0, N - 1) * N + FMath::Clamp(i, 0, N - 1)]) * ZScale; };
	auto Normal = [&](int32 i, int32 j) {
		return FVector((Z(i - 1, j) - Z(i + 1, j)) / (2 * Step), (Z(i, j - 1) - Z(i, j + 1)) / (2 * Step), 1.0).GetSafeNormal();
	};
	const int32 Quads = TileQuads, Count = TileCount;
	const otg::FPicture* Sand = Course->MaskPixels.Find(TEXT("bunker"));
	if (Sand && (Sand->W <= 0 || Sand->H <= 0 || Sand->Channels != 1 || Sand->Pixels.Num() < Sand->W * Sand->H)) Sand = nullptr;
	for (int32 Idx = From; Idx < To; Idx++)
		{
			const int32 tx = Idx % Count, ty = Idx / Count;
			if (TileKeep.IsValidIndex(Idx) && !TileKeep[Idx]) continue;   // (the land round it shows here: PlanGroundTiles)
			const int32 I0 = tx * Quads, J0 = ty * Quads;
			const int32 I1 = FMath::Min(I0 + Quads, N - 1), J1 = FMath::Min(J0 + Quads, N - 1);
			TArray<FMeshDescription> Descs;
			Descs.SetNum(Lods);
			for (int32 L = 0; L < Lods; L++)
			{
				const int32 S = 1 << L;
				// the samples along each side at this detail (always the tile's last one)
				auto Line = [S](int32 A, int32 B) { TArray<int32> Out; for (int32 k = A; k < B; k += S) Out.Add(k); Out.Add(B); return Out; };
				const TArray<int32> Is = Line(I0, I1), Js = Line(J0, J1);
				FMeshDescription& MD = Descs[L];
				FStaticMeshAttributes Attr(MD);
				Attr.Register();
				auto Pos = Attr.GetVertexPositions();
				auto Nrm = Attr.GetVertexInstanceNormals();
				auto Tan = Attr.GetVertexInstanceTangents();
				auto Sign = Attr.GetVertexInstanceBinormalSigns();
				auto UV = Attr.GetVertexInstanceUVs();
				auto Slot = Attr.GetPolygonGroupMaterialSlotNames();
				const FPolygonGroupID G = MD.CreatePolygonGroup();
				Slot[G] = TEXT("Ground");
				const int32 NI = Is.Num(), NJ = Js.Num();
				TArray<FVertexInstanceID> Inst;
				Inst.SetNum(NI * NJ);
				auto AddVertex = [&](const FVector& P, const FVector& N3) {
					const FVertexID V = MD.CreateVertex();
					Pos[V] = FVector3f(P);
					const FVertexInstanceID VI = MD.CreateVertexInstance(V);
					Nrm[VI] = FVector3f(N3);
					Tan[VI] = FVector3f((FVector(1, 0, 0) - N3 * N3.X).GetSafeNormal());
					Sign[VI] = 1.f;
					UV.Set(VI, 0, FVector2f(P.X / 100.f, P.Y / 100.f));
					return VI;
				};
				for (int32 b = 0; b < NJ; b++)
					for (int32 a = 0; a < NI; a++)
						Inst[b * NI + a] = AddVertex(FVector(Is[a] * Step, Js[b] * Step, Z(Is[a], Js[b])), Normal(Is[a], Js[b]));
				for (int32 b = 0; b + 1 < NJ; b++)
					for (int32 a = 0; a + 1 < NI; a++)
					{
						if (Course->Pools.CutAt(L, Is[a], Js[b])) continue;   // (a pool's deck over it: OTGPools.cpp)
						const FVertexInstanceID A = Inst[b * NI + a], B = Inst[b * NI + a + 1], C = Inst[(b + 1) * NI + a], D = Inst[(b + 1) * NI + a + 1];
						// Across a twisted bank two flat triangles can miss the ball's
						// bilinear surface by several cm. Refine only those near sand.
						if (L == 0 && Sand)
						{
							const int32 I = Is[a], J = Js[b];
							const int32 X = int32((I + 0.5) * Sand->W / (N - 1)), Y = int32((J + 0.5) * Sand->H / (N - 1));
							if (Sand->Pixels[Y * Sand->W + X] >= 64)
							{
								const double H0 = Z(I, J), H1 = Z(I+1, J), H2 = Z(I, J+1), H3 = Z(I+1, J+1);
								const double Twist = FMath::Abs(H0 + H3 - H1 - H2);
								if (Twist > 2.)
								{
									const int32 Div = Twist > 8. ? 4 : 2;
									FVertexInstanceID Grid[5][5];
									for (int32 v = 0; v <= Div; v++)
										for (int32 u = 0; u <= Div; u++)
										{
											const double U = double(u) / Div, V = double(v) / Div;
											const double Ht = FMath::BiLerp(H0, H1, H2, H3, U, V);
											const FVector3f Up = FMath::BiLerp(Nrm[A], Nrm[B], Nrm[C], Nrm[D], float(U), float(V));
											Grid[v][u] = AddVertex(FVector((I+U)*Step, (J+V)*Step, Ht), FVector(Up).GetSafeNormal());
											if (!u || !v) continue;
											MD.CreateTriangle(G, { Grid[v-1][u-1], Grid[v][u-1], Grid[v-1][u] });
											MD.CreateTriangle(G, { Grid[v-1][u], Grid[v][u-1], Grid[v][u] });
										}
									continue;
								}
							}
						}
						// (facing up: X east, Y south)
						MD.CreateTriangle(G, { A, C, B });
						MD.CreateTriangle(G, { B, C, D });
					}
				// the skirt: each edge's vertices again, SkirtCm lower, joined to the edge
				auto Skirt = [&](TArray<int32> Edge, bool bFlip) {
					TArray<FVertexInstanceID> Lo;
					for (int32 k : Edge)
					{
						const int32 a = k % NI, b = k / NI;
						Lo.Add(AddVertex(FVector(Is[a] * Step, Js[b] * Step, Z(Is[a], Js[b]) - SkirtCm), Normal(Is[a], Js[b])));
					}
					for (int32 k = 0; k + 1 < Edge.Num(); k++)
					{
						const FVertexInstanceID U0 = Inst[Edge[k]], U1 = Inst[Edge[k + 1]], D0 = Lo[k], D1 = Lo[k + 1];
						if (bFlip) { MD.CreateTriangle(G, { U0, U1, D0 }); MD.CreateTriangle(G, { U1, D1, D0 }); }
						else { MD.CreateTriangle(G, { U0, D0, U1 }); MD.CreateTriangle(G, { U1, D0, D1 }); }
					}
				};
				TArray<int32> North, South, West, East;
				for (int32 a = 0; a < NI; a++) { North.Add(a); South.Add((NJ - 1) * NI + a); }
				for (int32 b = 0; b < NJ; b++) { West.Add(b * NI); East.Add(b * NI + NI - 1); }
				Skirt(North, false); Skirt(South, true); Skirt(West, true); Skirt(East, false);
			}
			UStaticMesh* Mesh = NewObject<UStaticMesh>(Course);
			Mesh->GetStaticMaterials().Add(FStaticMaterial(Course->GroundMat, TEXT("Ground")));
			TArray<const FMeshDescription*> Ptrs;
			for (const FMeshDescription& MD : Descs) Ptrs.Add(&MD);
			UStaticMesh::FBuildMeshDescriptionsParams P;
			P.bBuildSimpleCollision = false;
			P.bFastBuild = true;
			P.bAllowCpuAccess = false;
			Mesh->BuildFromMeshDescriptions(Ptrs, P);
			if (FStaticMeshRenderData* RD = Mesh->GetRenderData())
				for (int32 L = 0; L < Lods && L < MAX_STATIC_MESH_LODS; L++) RD->ScreenSize[L].Default = LodScreen[L];
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Course);
			C->SetStaticMesh(Mesh);
			C->SetMaterial(0, Course->GroundMat);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);   // (no baked lighting in this game)
			C->SetupAttachment(Course->RootComponent);
			C->RegisterComponent();
			Tiles.Add(C);
			TileAt.Add(Idx, C);
		}
}

// Cart paths, bridges, buildings and cars (props.json, props_<kind>.glb): the game's materials,
// a path a few cm into the ground (the ground has the path painted in: it never floats)
// The ground's height (cm, the level's frame less its origin) at X, Y: as it's drawn
double FOTGCourseGround::GroundAt(double X, double Y) const
{
	const int32 N = Course->Data->HeightSamples;
	const TArray<uint16>& Hs = GroundHeights.Num() == N * N ? GroundHeights : Course->Data->Heights;
	if (Hs.Num() != N * N) return 0;
	const double Step = Course->Data->MetresPerSample * 100.0, ZScale = Course->Data->HeightRange * 100.0 / 65535.0;
	const double U = FMath::Clamp(X / Step, 0.0, N - 1.001), V = FMath::Clamp(Y / Step, 0.0, N - 1.001);
	const int32 i = FMath::FloorToInt(U), j = FMath::FloorToInt(V);
	const double fu = U - i, fv = V - j;
	auto H = [&](int32 a, int32 b) { return double(Hs[b * N + a]); };
	return FMath::Lerp(FMath::Lerp(H(i, j), H(i + 1, j), fu), FMath::Lerp(H(i, j + 1), H(i + 1, j + 1), fu), fv) * ZScale;
}

void AOTGRuntimeCourse::SetSandStrike(const FVector& Centre, const FVector& Direction)
{
	if (!GroundMat || otg::prefs::Cartoon()) return;
	const FVector Dir = Direction.GetSafeNormal2D();
	GroundMat->SetVectorParameterValue(TEXT("SandStrike"), FLinearColor(Centre.X * .01, Centre.Y * .01, Dir.X, Dir.Y));
}

// Only the active pin opens the ground. The collision heightfield stays intact
// so the ball simulator alone decides between a lip-out and a holed shot.
bool AOTGRuntimeCourse::SetCupOpening(const FVector& Centre, double RadiusCm)
{
	FLinearColor Previous;
	if (!GroundMat || !Data || !GroundMat->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("CupXYRadius")), Previous)) return false;
	CupXYRadius = FLinearColor(Centre.X, Centre.Y, RadiusCm);
	GroundMat->SetVectorParameterValue(TEXT("CupXYRadius"), CupXYRadius);
	for (UMaterialInstanceDynamic* M : Turf.TurfMats)
		if (M) M->SetVectorParameterValue(TEXT("CupXYRadius"), CupXYRadius);
	return true;
}

// Fit the lip to the actual two triangles of the closest terrain LOD. A
// bilinear height can leave a visible gap, especially across a diagonal.
double AOTGRuntimeCourse::CupSurfaceZ(const FVector& World) const
{
	const FVector P = World - Data->LevelOrigin;
	const double S = Data->MetresPerSample * 100.0;
	const double I = FMath::FloorToDouble(P.X / S), J = FMath::FloorToDouble(P.Y / S);
	double U = P.X / S - I, V = P.Y / S - J;
	const auto H = [&](double X, double Y) { return Ground.GroundAt((I + X) * S, (J + Y) * S); };
	const bool bSecond = U + V > 1.0;
	const double Corner = bSecond ? 1.0 : 0.0;
	if (bSecond) { U = 1.0 - U; V = 1.0 - V; }
	return Data->LevelOrigin.Z + H(Corner, Corner) * (1.0 - U - V)
		+ H(1.0 - Corner, Corner) * U + H(Corner, 1.0 - Corner) * V;
}

void FOTGCourseGround::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObjects(Tiles);
}
