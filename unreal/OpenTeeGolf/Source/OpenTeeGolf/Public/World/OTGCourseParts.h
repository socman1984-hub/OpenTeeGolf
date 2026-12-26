// The runtime course's parts (AOTGRuntimeCourse, OTGRuntimeCourse.h): each part of the course built
// and kept by a class of its own, which the course owns and calls in order. Each reaches the course
// (its data, pictures, ground material and the other parts) through Course.
//
//  - FOTGCourseGround: the ground - the heightmap as tiles of mesh, the ponds' banks (OTGCourseGround.cpp)
//  - FOTGCourseWater: ponds, creeks and the sea - Tidewright water, or the game's own (OTGCourseWater.cpp,
//    OTGWater.cpp, OTGRiverRocks.cpp)
//  - FOTGCourseTrees: the trees and rocks, as the tree designer has them, and picking them (OTGCourseTrees.cpp)
//  - FOTGCourseFarLand: the land beyond the course, out to the horizon (OTGCourseFarLand.cpp)
//  - FOTGCourseProps: cart paths, bridges, buildings, houses and cars (OTGCourseProps.cpp, OTGHouses.cpp,
//    OTGCars.cpp)
//  - FOTGCourseTurf: the grass and the turf's colours, as the grass designer has them (OTGCourseGrass.cpp)
//
// They're plain structs, not USTRUCTs: the objects they hold are kept from the garbage collector by
// the course (AOTGRuntimeCourse::AddReferencedObjects -> each part's AddReferencedObjects).

#pragma once

#include "CoreMinimal.h"
#include "World/OTGGrassFwd.h"
#include "World/OTGTreeDesign.h"

class AOTGRuntimeCourse;
class FReferenceCollector;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UInstancedStaticMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;
class AFarcrestBackdrop;
class AActor;
class ATidewrightWater;
class ATidewrightRiver;
namespace otg { struct FGlbMesh; }
namespace otg::architecture { struct FGrounds; struct FBuilder; }
struct FOTGPlacedBuilding;

// A tree or rock picked on the course (AOTGRuntimeCourse::Pick): where it stands, as its edit in
// the tree design is keyed (FOTGTreeDesign::TreeEdit, RockEdit), and what it is
struct FOTGPicked
{
	bool bRock = false;
	bool bBush = false;           // (a bush: as a rock is - X, Z the level's metres, HeightM its height)
	double X = 0, Z = 0;          // (a tree: course metres; a rock: the level's metres, as boulders.json)
	FString Kind;                 // (a tree's species as drawn)
	double HeightM = 0;           // (a tree's height as drawn; a rock's size across)
	bool bAdded = false;          // (added in the designer)
	bool bColourable = false;     // (a tree drawn with the game's own leaves, which take a colour; the packs' own don't)
	FVector Base = FVector::ZeroVector;   // (the level's cm: its foot)
	double RadiusM = 0;           // (its crown's reach, or a rock's half size)
};

// The mown turf's colour - the fairways (and tees), the greens - as the grass designer turns it:
// its hue (degrees, + bluer), colour strength and brightness (1: as it is). Saved for the course
// (turf.json)
// And each mown surface's ground texture - the fairways, tees, greens, collars, first cut
// (FOTGCourseTurf::TurfSlots) - one of the Fab grass surfaces (TurfTextures: its folder), or none:
// the game's own
struct FOTGTurfLook
{
	float Hue = 0, Sat = 1, Bright = 1;
	FString Texture;
	TArray<FString> Mix;   // (up to two more grasses mixed in, in patches: TurfTextures' folders)
	TArray<float> Share;   // (how much of the ground each of them has, 0-1, by Mix's order: none, equal shares - FOTGCourseTurf::MixShares)
	bool IsOwn() const { return Hue == 0 && Sat == 1 && Bright == 1 && Texture.IsEmpty() && Mix.IsEmpty(); }
};

// The ground: the heightmap as tiles of mesh made here (four levels of detail each), with the game's
// ground material reading the course's photo, masks and mowing directions; the ponds' banks lifted
// clear of the water and held where a creek leaves a pond
// A wall at the water's edge, as the runtime course has it (FOTGCourseGround::PlanWaterWalls, ApplyWalls)
struct FOTGWaterWall
{
	TArray<FVector> Pts; TArray<FVector2D> In; double Level = 0;   // (land cm, z the top; In: inland; Level: the water's, cm)
	FString Look = TEXT("stone");                                   // (stone, wood, none)
	int32 Auto = -1, Added = -1, Edit = -1;                          // (which found wall; which added; its edit)
};

struct FOTGCourseGround
{
	AOTGRuntimeCourse* Course = nullptr;

	void BuildGround(TFunction<void(float, const FString&)> Progress);
	void BuildGroundTiles(int32 From, int32 To);
	void PrepareGround();
	void ExtendSeabed();
	void LiftPondBanks();
	void SettleWater();
	void HoldPonds();
	// The walls at the water's edge (FOTGBridgeDesign::Walls): where a green, collar or tee comes within 7 m of
	// a pond, or a fairway within 1.5 m - found along each pond's outline, their tops at the turf's height,
	// and the ground behind them raised to it (Water.Walls; drawn by AOTGRuntimeCourse::BuildBridges)
	void PlanWaterWalls();
	// (the walls as the bridge design has them now - the found ones, edited, and the added - the ground
	// shaped round them, its tiles there drawn again if bRedraw)
	void ApplyWalls(bool bRedraw);
	bool WallAlong(int32 Pond, int32 First, int32 Count, FOTGWaterWall& Out) const;
	bool WallBetween(const FVector2D& A, const FVector2D& B, FOTGWaterWall& Out) const;   // (land cm)
	double CourseCmAt(double X, double Y) const;   // (the course's own ground before the walls, cm, at land cm)
	TArray<uint16> HeightsBeforeWalls, DataHeightsBeforeWalls;   // (the drawn ground's and the ball's, before any wall)
	// The ground shaped in the course designer's Ground tab (OTGCourseSculpt.cpp): the change each
	// sample had (the ball's ground already has it: UOTGCourseData::ChangeGround) put into the drawn
	// ground and the heights the walls start from, the tiles it touched marked to draw again
	void Offset(const TMap<int32, int32>& Applied);
	TSet<int32> TilesToRedraw;
	void RedrawTiles(const TSet<int32>& Which);
	TMap<int32, TObjectPtr<UStaticMeshComponent>> TileAt;        // (each drawn tile by its number: Tiles holds them)
	double GroundAt(double X, double Y) const;
	// (the ground's tiles near the course - its surfaces or trees in them or the next ones - drawn;
	// the rest left out, the land round it showing there: PlanGroundTiles. Empty: all drawn)
	void PlanGroundTiles();
	bool GroundDrawnAt(double XCm, double YCm) const;
	// (a left-out tile where the land round it couldn't follow the real heights - a mountainside its
	// coarse grid cut through - drawn instead from the course's own heights in the land's material:
	// OTGCourseFarLand.cpp, BuildRealFarLand. Not ground: no grass, the land's woods on it)
	bool SceneryAt(double XCm, double YCm) const;
	TArray<bool> TileScenery;
	void AddReferencedObjects(FReferenceCollector& Collector);

	TArray<FIntPoint> FillCells;   // (the hollow between two ponds PlanCreeks filled: rough, not the export's water or stream bed - painted before the shores, RedrawPondMasks)
	TArray<FIntPoint> BermCells;   // (the ground's samples HoldPonds raised: dry grass, not the export's water or stream bed)
	TArray<uint16> GroundHeights;   // (the heights the ground is drawn with: the course's, the ponds' banks lifted clear of the water)
	TArray<bool> BankShaped;        // (the samples LiftPondBanks shaped round a pond: SettleWater leaves them be)
	TArray<float> BankBed;          // (in a pond, the bank's slope on down - cm, as the heights: SettleWater's bed never above it)
	TArray<TObjectPtr<UStaticMeshComponent>> Tiles;
	// (the ground's tiles, PrepareGround: their count a side and samples a side)
	int32 TileCount = 0, TileQuads = 64;
	TArray<bool> TileKeep;
};

// The water: the ponds and streams (Tidewright lakes and rivers, or the game's own water.glb), the
// creeks as drawn between the ponds, and the sea (a Tidewright ocean, or the game's own)
struct FOTGCourseWater
{
	AOTGRuntimeCourse* Course = nullptr;

	// (the highest water surface over a point, world cm, or a huge negative: none - OTGWater.cpp)
	double WaterTopAt(const FVector& P) const;
	// (the same, but only where the water stands over the ground there - not a still pond's sheet
	// running on under its banks: where rain's rings go)
	double OpenWaterAt(const FVector& P) const;
	void BuildWater();
	// (the ponds and rivers as Tidewright water - OTGWater.cpp; OutGone: the game's own water's points under them)
	bool BuildTidewright(TArray<bool>& OutGone);
	bool BuildStillPond(const TArray<FVector>& Poly, double Level, const TArray<FVector2D>* Round = nullptr);
	void UpdateTidewright();
	// (the sea as a Tidewright ocean, with a shoreline for the surf: false - none, the game's own)
	bool BuildTidewrightSea(const otg::FGlbMesh& Mesh, const FBox& Box, const FVector2D& Swell, double LevelM);
	// (the coast on a grid, the sea's box and 150 m round it: the ground, and each cell's metres to the
	// export's sea and to the water - the shoreline's scan and the beach are made from it)
	struct FSeaGrid { FVector Centre; FVector2D Half, C; int32 Size = 0; double CellX = 0, CellY = 0; TArray<double> Gs; TArray<float> FromSea, FromWater; };
	FSeaGrid MakeSeaGrid(const otg::FGlbMesh& Mesh, const FBox& Box, double Level) const;
	// Easy Waterscape (a Fab pack, sold separately - OTGWaterEws.cpp): the sea and the biggest ponds,
	// when the pack's in the project. False: not there (or -tidewright), Tidewright's as before
	bool BuildEwsSea(const otg::FGlbMesh& Mesh, const FBox& Box, const FVector2D& Swell, double LevelM);
	bool BuildEwsPond(const TArray<FVector2D>& Round, double Level, int32 Rank);
	void PondSheet(const TArray<FVector2D>& Round, TArray<FVector2D>& OutXY, TArray<int32>& OutTri) const;   // (a pond's water as a flat sheet: OTGWater.cpp)
	static TArray<int32> EwsLakeRanks(const TArray<TArray<FVector>>& Outlines);
	static bool EwsWanted();
	TObjectPtr<AActor> EwsSea;
	TArray<TObjectPtr<AActor>> EwsLakes;
	TArray<TArray<FVector2D>> EwsLakeOutlines;   // (EwsLakes' rounded outlines, world cm, in step)
	void BuildSea();
	void RedrawPondMasks();
	struct FRiverRock { double Along, Across, R; }; // river space in cm
	TSharedPtr<struct FOTGShoreline> Shore;
	void PlanShoreline();
	void BuildShorelines(const TArray<TPair<ATidewrightRiver*, bool>>& Channels, bool bPondsOnly = false);
	// The ponds' types (the Water tab's: natural, clean, swamp): each pond's water coloured for its own, and
	// - bPlant, a type changed while the course stands - the ponds' banks planted again
	enum class EPond : uint8 { Bare, Natural, Swamp };   // (Bare: nothing scattered round it)
	EPond PondKind(int32 Pond) const;
	void ApplyPondTypes(bool bPlant);
	void PondShine(const FVector& From);   // (each frame, From the camera)
	TArray<float> PondShines;              // (EwsLakes', as last set)
	double PondShineAt = 0;
	static void TintEwsPond(AActor* Pond, const struct FOTGShoreline* Look);
	TArray<TPair<int32, TWeakObjectPtr<AActor>>> PondWaters;   // (each pond, by its place in PondOutlines, and its water)
	TArray<EPond> PondKinds;                                   // (as last applied)
	TArray<TWeakObjectPtr<UActorComponent>> PondBanks;         // (what's scattered round the ponds: planted again when a type changes)
	int32 ShoreChannels = 0;                                   // (the streams BuildShorelines walked before the ponds)
	void RiverAroundRocks(ATidewrightRiver* River, TArray<FRiverRock>& Obstacles, bool bWhitewater);
	// The creeks as drawn (OTGWater.cpp PlanCreeks): each piece of a river between the ponds it runs
	// through - its centre line (cm, the level's frame; z its water level, falling downstream) and width
	void PlanCreeks();
	void AddBeach(const FSeaGrid& Grid, double Level);
	bool BuildCoast(const FSeaGrid& Grid, double Level);
	void AddReferencedObjects(FReferenceCollector& Collector);

	struct FPondHold { int32 Pond = 0; FVector2D At; };
	TArray<FPondHold> PondHolds;   // (where a creek leaves a pond sitting over it: PlanCreeks; HoldPonds banks the pond there)
	// (water.glb's surface, its levels smoothed, read before the ground: SettleWater)
	TArray<FVector3f> WaterPos;
	TArray<int32> WaterIdx;
	bool bWaterSettled = false;
	TArray<TObjectPtr<ATidewrightWater>> Lakes;
	TArray<TObjectPtr<ATidewrightRiver>> Rivers;
	TObjectPtr<ATidewrightWater> Sea;
	TArray<FBox2D> RiverBoxes;   // (Rivers' footprints, in step)
	TArray<TArray<FVector2D>> PondOutlines;   // (each lake's outline, rounded, cm in the level's frame: LiftPondBanks; a still pond's water is laid over it)
	TArray<double> PondLevels;   // (each lake's water level, cm, in water_bodies.json's order: LiftPondBanks)
	struct FCreek { TArray<FVector> Pts; TArray<double> W; bool bLink = false; };   // (bLink: laid between two ponds, PlanCreeks - the stream mask drawn for it, RedrawPondMasks)
	TArray<FCreek> Creeks;
	TArray<FCreek> Joins;   // (a river's gap between two of its mapped pieces, joined across: PlanCreeks - its bed painted in the masks, RedrawPondMasks)
	using FWall = FOTGWaterWall;
	TArray<FWall> Walls;          // (as they stand: ApplyWalls)
	TArray<FWall> AutoWalls;      // (found on the course: PlanWaterWalls)
	TArray<TArray<FVector2D>> PondEdge, PondEdgeIn;   // (each pond's edge every 30 cm, land cm, and the way inland there)
	bool bCreeksPlanned = false;
	double TidewrightCheckAt = 0;
	// (the sea's level, metres in the export's frame: BuildSea. bSea false: no sea)
	bool bSea = false;
	double SeaLevelM = 0;
};

// The trees and rocks: drawn from trees.json and boulders.json as the course's tree design has them,
// remembered as drawn for picking, and the picked one marked (a gold ring round it, a gold marker
// above it)
struct FOTGCourseTrees
{
	AOTGRuntimeCourse* Course = nullptr;

	void BuildTrees();
	void BuildBoulders();
	void BuildBushes();
	// The Simple (cartoon) quality's trees, bushes and rocks (OTGCourseToon.cpp): plain shapes - a trunk
	// and round blobs, stacked cones for conifers - from the ball's own trunks and crowns, each in one
	// flat colour (M_Toon_Solid, its colour per instance)
	void BuildToonTrees();
	void BuildToonBushes();
	TArray<FLinearColor> ToonRockColours(const TArray<FTransform>& Xfs);
	UHierarchicalInstancedStaticMeshComponent* ToonShapes(class UStaticMesh* Shape, const TArray<FTransform>& Xfs, const TArray<FLinearColor>& Colours, int32 CullFrom, int32 CullTo, bool bShadow = true);
	const FOTGTreeDesign& TreeDesign() const;
	void SetTreeDesign(const FOTGTreeDesign& Design);
	bool SaveTreeDesign(FString* Where = nullptr) const;
	FOTGTreeDesign SavedTreeDesign() const;
	TArray<TPair<FString, int32>> TreeSpecies() const;
	bool NearestTree(const FString& Kind, const FVector& From, FVector& OutBase, double& OutHeightCm) const;
	// (What: which may be picked - PickTrees | PickRocks | PickBushes)
	enum { PickTrees = 1, PickRocks = 2, PickBushes = 4, PickAll = 7 };
	bool Pick(const FVector& Origin, const FVector& Dir, double MaxT, FOTGPicked& Out, int32 What = PickAll) const;
	bool Picked(bool bRock, double X, double Z, FOTGPicked& Out, bool bBush = false) const;
	void MarkPicked(const FOTGPicked& P);
	// The design's forests (by their place in it) outlined on the ground with beads, while it's asked
	// for each frame (the tree designer: the forests picked)
	void MarkForests(const TArray<int32>& Which);
	// The trees standing in a strip From to To (the level's cm; HalfWidth either side) hidden from view - only from
	// view: the ball's trees are the course data's - and the ones hidden before shown again. From == To: none hidden
	void SeeThrough(const FVector& From, const FVector& To, double HalfWidthCm, double HalfWidthFarCm = -1);   // (Far: the strip widening to it at To - a wedge, the view's spread)
	static bool CanSeeThrough(class UMeshComponent* C);
	void UpdateMarks();   // (each frame: the marks gone once the designer stops marking; the marker bobbing)
	void AddReferencedObjects(FReferenceCollector& Collector);

	TObjectPtr<UInstancedStaticMeshComponent> PickRing;
	TObjectPtr<UStaticMeshComponent> PickCone;
	double PickMarkedAt = -1;
	TObjectPtr<UInstancedStaticMeshComponent> ForestBeads;
	TMap<UStaticMesh*, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> MeshComps;   // (each tree model's instances)
	TMap<UStaticMesh*, uint64> TreeSigs;   // (what each stands for: where its trees are, their size, turn and colour)
	TSet<UStaticMesh*> SeeThroughMeshes;   // (the tree models whose materials can draw them see-through)
	TMap<int32, FTransform> SeeThroughHidden;   // (DrawnTrees index -> its transform, while it's hidden)
	FString SeeThroughKey;
	float SeeThroughNow = 0.f;   // (how see-through the faded ones are drawn: otg::prefs::SeeThroughAmount when set)
	TMap<UStaticMesh*, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> BushMeshComps;   // (each bush model's drawn instances)
	TSet<UStaticMesh*> BushSeeThroughMeshes;   // (the bush models whose materials can draw them see-through)
	TSet<int32> SeeThroughBushes;   // (DrawnBushes indices faded now)
	double ForestMarkedAt = -1;
	FString ForestMarkKey;   // (what's outlined now: drawn again only when it changes)
	FVector PickConeAt = FVector::ZeroVector;
	struct FTreeRec { double X = 0, Y = 0, Z = 0, H = 0; FString Kind; };   // (trees.json: cm)
	TArray<FTreeRec> TreeRecs;
	struct FRockRec { FVector P = FVector::ZeroVector; double Size = 0, Yaw = 0, Flat = 1; int32 Kind = 0; };   // (boulders.json)
	TArray<FRockRec> RockRecs;
	bool bTreesRead = false, bRocksRead = false;
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> TreeComps;
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> RockComps;
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> BushComps;
	int32 TreeCount = 0, RockCount = 0, BushCount = 0;
	// (each tree and rock as drawn, for picking: foot, height or radius, cm; key; species)
	// (CrownR: a tree's reach out from its trunk as its model is drawn, cm - the ball's trees are fitted to it)
	struct FDrawn { FVector Base; double H = 0, R = 0; double X = 0, Z = 0; FString Kind; bool bAdded = false; UStaticMesh* Mesh = nullptr; bool bColourable = false; int32 Instance = INDEX_NONE; double CrownR = 0; };
	TArray<FDrawn> DrawnTrees, DrawnRocks, DrawnBushes;
	// (the trees drawn as the game's models, one for each of the ball's trees that has a model: not the
	// cartoon quality's plain shapes, which are the ball's trees as they are)
	bool bTreesAsModels = false;
};

// The land beyond the course, out to the horizon: the real land round it (farland.json) or rings of
// hills made up
struct FOTGCourseFarLand
{
	AOTGRuntimeCourse* Course = nullptr;

	// Out-of-bounds hills. Tree sites are in land metres (east, south, cover).
	void PlanHills(const otg::FPicture& Photo);
	void BuildHillWoods(const struct FOTGForestMix& Forest);
	void UpdateForestFloor();
	void BuildHillRock();
	TArray<FVector3f> HillSites;
	TArray<FIntPoint> RockCells;
	// The player's own roads out past the course's ground, where its colour is the join's own picture
	// (TerrainMargin, kept as it was before any): the road mask, and as it was before them
	void PaintPlacedRoads(const otg::FPicture& Road, const otg::FPicture& Before);
	TSharedPtr<otg::FPicture> MarginBase;
	double MarginStep = 0, MarginReach = 0;
	bool bMarginPainted = false;
	TWeakObjectPtr<class UMaterialInstanceDynamic> FarMat;
	void BuildFarLand();
	bool BuildRealFarLand();   // (the export's farland.json: real heights and photos; false if it hasn't one)
	// (PlanGroundTiles: the tiles the land round it can't follow - drawn from the course's heights in its
	// material, FOTGCourseGround::TileScenery - and the drawn ones near no surface handed to it there)
	void PlanSceneryTiles(const TArray<bool>& Surfaces);
	// Distant mountains past it all, Farcrest backdrop arcs (OTGCourseMountains.cpp), only where the real
	// land has mountains: CentreM the arcs' middle (the export's frame, metres x / z), RingM their first
	// row out, BaseM the ground's level they stand on, Peaks how high the real land rises over that in
	// each of MountainSectors directions (0 east, going round through south), 12 to 40 km out. No
	// peaks (no real heights): no mountains
	static constexpr int32 MountainSectors = 72;
	void BuildMountains(const FVector2D& CentreM, double RingM, double BaseM, const TArray<double>& Peaks);
	TArray<TWeakObjectPtr<AFarcrestBackdrop>> Mountains;
	// The driving range's own (OTGCourseMountains.cpp): a ring of Farcrest mountains RangeRingM out -
	// snowy peaks down the range, wooded ranges round the rest - and Mistwright cloud banks lying along
	// their feet. CentreM the tee (the export's frame, metres x / z), BaseM its ground's level
	void BuildRangeMountains(const FVector2D& CentreM, double BaseM);
	TArray<TWeakObjectPtr<AActor>> Clouds;
};

// The props: cart paths, bridges, buildings (Hearthline houses on their footprints: OTGHouses.cpp)
// and parked cars (a car pack's: OTGCars.cpp), and the path mask drawn again under the paths
struct FOTGCourseProps
{
	AOTGRuntimeCourse* Course = nullptr;

	void BuildProps();
	// The terrain visible in gaps between course tiles. Needed only while
	// fitting foundations, before the temporary survey grid is released.
	TFunction<double(FVector2D)> SurroundingHeight;
	double BuildingGroundAt(FVector2D P) const;
	void BuildArchitecture(otg::FGlbMesh& Mesh, otg::architecture::FGrounds& Site);
	void RedrawPathMask(const otg::FGlbMesh& G, const otg::architecture::FGrounds& Site, bool bAppend);
	// Temporary planting candidates from the original aerial (east, south, canopy weight).
	TArray<FVector3f> GardenSites;
	TSharedPtr<otg::architecture::FGrounds> BuildingYards;
	void BuildGrounds(const otg::architecture::FGrounds& Site);
	// Temporary CPU survey, keyed by texel of the existing road distance field.
	TArray<uint8> PavingEvidence;
	void SurveyRoads(const otg::FPicture& Photo);
	void BuildParking(otg::FGlbMesh& Mesh, otg::FGlbMesh& Asphalt, otg::architecture::FGrounds& Site);
	void DrawBayLines(const TArray<FVector4>& Lines, bool bExport);   // (the car parks' white bay lines: OTGCars.cpp)
	// (the houses as Hearthline houses - OTGHouses.cpp - and the footprints they stand on, in the
	// buildings glb's frame: the export's own blocks there go)
	void BuildHouses();
	class UStaticMeshComponent* MakeHouses(const FOTGPlacedBuilding* Placed);
	// A building the player put on the course (OTGStructures.h), as a mesh in the course's Parts
	class UStaticMeshComponent* BuildPlaced(const FOTGPlacedBuilding& P);
	// (one from a mod, OTGModModels.cpp: its model and what's under it, or where the mod isn't here something its size)
	bool BuildModded(const FOTGPlacedBuilding& P, TArray<class UStaticMeshComponent*>& Out);
	class UStaticMeshComponent* DrawPlaced(const otg::FGlbMesh& Mesh);   // (OTGCourseStructures.cpp: in the buildings' material)
	void PlacedShelter(otg::architecture::FBuilder& B, const FOTGPlacedBuilding& P, const FVector2D& C, const FVector2D& Fwd, const FVector2D& Rt, FRandomStream& R);
	bool UnderHouse(const FVector2D& GlbXZ) const;

	struct FHouseFoot { TArray<FVector2D> Pts; FBox2D Box = FBox2D(ForceInit); };
	TArray<FHouseFoot> HouseFeet;
	// Homes past OTG.Houses.Most, too far from play for a Hearthline house: which of the course's
	// buildings, and how far (squared)
	TMap<int32, double> FarHomes;

	// The map's buildings one by one, to pick, take out and put back in the designer, though they're
	// drawn merged in a few big meshes: each mesh's triangles by building (its runs of them in the
	// index buffer), so one taken out is left out of the mesh's sections - at once, no mesh made again,
	// and the others just as they were. Style, Seed and Front: the Hearthline house it is, if it's one
	struct FMapBuilding
	{
		FString Key;                 // (FOTGStructures::KeyOf)
		TArray<FVector2D> Pts;       // (course metres, not closed)
		FBox2D Box = FBox2D(ForceInit);
		double H = 0;
		FString Type, Style;         // (Type: FOTGPlacedBuilding::Types)
		int32 Seed = 0;
		FVector2D Front = FVector2D::ZeroVector;
	};
	TArray<FMapBuilding> MapBuildings;
	void HideTaken();                // (as Data->Structures.Gone has it; quick when nothing changed)
	bool bTakenChanged = false;      // (whether the last HideTaken changed anything)

	TArray<TSharedPtr<struct FOTGMapMesh>> MapMeshes;   // (OTGMapBuildings.cpp)
	TArray<int32> MeshOwners;        // (BuildArchitecture: each triangle's building, while it's made)
	void TrackMesh(class UStaticMeshComponent* C, const TArray<int32>& Owners);   // (Owners: a triangle each, in the index buffer's order; -1 none)
	void TrackGlb(class UStaticMeshComponent* C, const otg::FGlbMesh& G, const TArray<int32>& Owners);
	TArray<int32> OwnTriangles(otg::FGlbMesh& G) const;   // (the export's blocks: whose each triangle is, G's put in that order)
	// The walks to their doors (OTGPaving.h Entries), each gone with its building - unless one the player
	// put there instead has its wall at the door. Trim and Drive: its indices in the paving's two meshes
	struct FMapWalk { FVector2D Door = FVector2D::ZeroVector; int32 Of = INDEX_NONE; FIntPoint Trim = FIntPoint::ZeroValue, Drive = FIntPoint::ZeroValue; };
	TArray<FMapWalk> MapWalks;
	int32 MapBuildingBy(const FVector2D& P, double Near) const;   // (the one this course spot is in or nearest to; -1 none)
	TArray<int32> WalkOwners(const otg::FGlbMesh& G, bool bDrive) const;
	// (the shrubs planted along the buildings' walls: those of one taken out go with it)
	struct FPlanting { TWeakObjectPtr<class UHierarchicalInstancedStaticMeshComponent> Comp; TArray<FTransform> All; int32 Shown = 0; };
	TArray<FPlanting> Plantings;
};

// The swimming pools (play.json's pools: lib/pools.js found them in the map and the aerial photo),
// dug into the ground: a tiled basin with water in it, a stone coping round its edge and a paved deck
// round that, level, its skirt down to the ground where it slopes away (OTGPools.cpp). Pools whose
// decks meet share one. The ground's quads under a deck are left out at its two finest levels of
// detail (CutAt); further off, the ground covers the basin and the deck lies on it.
struct FOTGCoursePools
{
	AOTGRuntimeCourse* Course = nullptr;

	// (before the ground's tiles: where the decks go, and the ground left out under them)
	void Plan();
	// (the pools' mesh: after the ground)
	void Build();
	// The ground's quad at this level of detail, from sample I, J, left out (a deck over it)
	bool CutAt(int32 Lod, int32 I, int32 J) const;
	// Under a deck or a pool: the level's cm from its origin (no grass there)
	bool PavedAt(double XCm, double YCm) const;

	struct FPool { TArray<FVector2D> Edge; };   // (the level's cm, X east and Y south)
	struct FDeck { TArray<FPool> Pools; TArray<FIntPoint> Quads; double RimCm = 0; };
	TArray<FDeck> Decks;
	TArray<uint8> Quads2;   // (each 2 m quad - samples 2i..2i+2, 2j..2j+2 - 1 under a deck: QuadsN a side)
	int32 QuadsN = 0;
	TObjectPtr<UStaticMeshComponent> Mesh;
	void AddReferencedObjects(FReferenceCollector& Collector);
};

// The grass and the turf's colours: the grass streamed round the camera (otg::FGrass), its kinds and
// colours as the grass designer has them, the fairways' and greens' looks, and the turf's palette on
// the ground and the blades (OTGPalette.h)
struct FOTGCourseTurf
{
	AOTGRuntimeCourse* Course = nullptr;

	void BuildGrass();
	TMap<FString, TArray<TPair<UStaticMesh*, UMaterialInterface*>>> GrassMeshes(const TArray<otg::FGrassKind>& Kinds);
	const TArray<otg::FGrassKind>& GrassKinds() const;
	void SetGrassKinds(const TArray<otg::FGrassKind>& Kinds);
	bool SaveGrassKinds(FString* Where = nullptr, const FString& Dir = FString()) const;   // (Dir: elsewhere than the course's folder - the course defaults)
	TArray<FString> GrassPlants() const;
	float GrassHeightCm(const FString& Kind) const;
	int32 GrassInstances() const;
	TArray<otg::FGrassKind> SavedGrassKinds() const;
	FOTGTurfLook TurfLook(const FString& Surface) const { const FOTGTurfLook* L = TurfLooks.Find(Surface); return L ? *L : FOTGTurfLook(); }
	void SetTurfLook(const FString& Surface, const FOTGTurfLook& Look);
	// (the mown surfaces whose ground texture is picked - build_course.py TURF_SLOTS - and the Fab grass
	// surfaces there are to pick from: their folder and a name for them)
	static TArray<FString> TurfSlots();
	static TArray<TPair<FString, FString>> TurfTextures();
	static class UTexture* TurfPreview(const FString& Folder);   // (a grass surface's colour map, as the game uses it: the course editor's pictures)
	// (a surface's own grass, as the game draws it when none is picked - and which of TurfTextures' folders it is, if one)
	static class UTexture* TurfOwnPreview(const FString& Slot, FString* Folder = nullptr);
	// The default grass for a surface with no saved choice.
	static FOTGTurfLook DefaultTurfLook(const FString& Slot);
	// The bunkers' sand: the game's raked sand, or one picked in the Grass tab (turf.json "bunker"): the
	// sands to pick from (key, name - "" is the raked sand, not listed), a sand's colour map, the one saved
	static TArray<TPair<FString, FString>> SandTextures();
	static class UTexture* SandPreview(const FString& Key);
	// (and its size: turf.json "bunker" "size", times the metres one copy of it covers - SandTileM)
	FString SavedSand(float* Size = nullptr) const;
	static float SandTileM(const FString& Key);
	static constexpr float SandSizeLo = 0.25f, SandSizeHi = 3.f;
	void ApplyBunkerTexture();
	static class UMaterialInterface* TurfMixPreviewMaterial();   // (build_course.py M_TurfMixPreview: the course editor's look at a mix)
	void ApplyTurfTexture(const FString& Slot);
	// (the grasses mixed in: each one's share of the ground, 0-1 - those saved, or equal shares with the main
	// grass - each at least 5%, the main grass at least 5%; and the Turf_<slot>_Mix2/_Mix3 thresholds that
	// give them, build_course.py's patch noise measured)
	static void MixShares(int32 Num, const TArray<float>& Saved, float Out[2]);
	static void MixThresholds(int32 Num, const float Shares[2], float Out[2]);
	bool SaveTurfLooks(FString* Where = nullptr, const FString& Dir = FString()) const;
	TMap<FString, FOTGTurfLook> SavedTurfLooks() const;
	static TMap<FString, FOTGTurfLook> ReadTurfLooks(const FString& Dir);   // (a turf.json's: the course's, or the course defaults')
	FLinearColor TurfLookTint(const FString& Kind) const;
	void SetGrassColours(const TArray<otg::FGrassKind>& Kinds);
	bool FindGrass(const FString& Kind, const FVector& From, FVector& Out) const;
	bool FindSurface(const FString& Mask, const FVector& From, FVector& Out, double InsideM = 3) const;
	void DumpGrassTints() const;
	void SetGrassParam(const FString& Kind, const FString& Param, const FLinearColor& V);
	void TintGrass();
	void TintGround();   // (the ground's colour on each surface: the turf's palette, OTGPalette.h)
	void AddReferencedObjects(FReferenceCollector& Collector);

	TMap<FString, FOTGTurfLook> TurfLooks;
	TMap<FString, TArray<TPair<UStaticMesh*, UMaterialInterface*>>> GrassMeshCache;
	// (each kind's materials the designer's colour tints: our turf's Tint, a Megascans plant's own
	// tints - their copies drawn in place of its materials, GrassSwaps)
	// (bGs: a Greensward mat's material - Base and BaseThrough its root and tip colours)
	struct FGrassTint { TWeakObjectPtr<UMaterialInstanceDynamic> M; bool bFab = false; FLinearColor Base, BaseThrough, Controls; bool bGs = false; FString GtSurface; bool bMod = false;
		FLinearColor ThroughControls = FLinearColor(1, 1, 1, 0), BackControls = FLinearColor(1, 1, 1, 0); };   // (a Megascans plant's light through its blades and its blades' backs)
	TMap<FString, TArray<FGrassTint>> GrassTints;
	TMap<UMaterialInterface*, UMaterialInterface*> GrassSwaps;
	TSharedPtr<class otg::FGrass> Grass;
	TBitArray<> Coast;   // exposed rock and sand at height samples, for grass placement only
	// (the course's own kinds, as the grass designer has them - grass.json; what grows is these with
	// the course's grass biomes - biomes.json, OTGBiomes.h: Regrow)
	TSharedPtr<TArray<otg::FGrassKind>> OwnKindsP;   // (a pointer: the kinds are only declared here)
	TArray<otg::FGrassKind>& Own();
	TSharedPtr<struct FOTGCourseBiomes> Biomes;
	TArray<otg::FGrassKind> Grown() const;
	// (the studio's preview: these kinds, no grass.json or biomes.json)
	void BuildGrassFrom(const TArray<otg::FGrassKind>& Kinds);
	// (the grass designer in the game: the course's biomes as they are, changed - the grass grown again
	// with them - and saved to biomes.json, as the course editor does)
	bool CourseBiomes(struct FOTGCourseBiomes& Out) const;
	void SetCourseBiomes(const struct FOTGCourseBiomes& B);
	bool SaveCourseBiomes() const;
	TArray<TObjectPtr<UMaterialInstanceDynamic>> TurfMats;
	TArray<TObjectPtr<UStaticMesh>> TurfMeshes;   // (kept loaded: the grass makes cells of them as the camera moves)
};
