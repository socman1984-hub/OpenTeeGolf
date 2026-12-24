// An exported course (a folder the web version's Export to Unreal wrote: play.json, heightmap.png,
// photo.jpg, layer_*.png, trees, water, props, boulders) built at run time in the template level
// L_Course - what a course pack's level has, made from the folder without the Unreal Editor:
//  - the ground: the heightmap as tiles of mesh made here (four levels of detail each), with the
//    game's ground material (M_CourseGround_Runtime) reading the course's photo, masks and mowing
//    directions;
//  - trees, boulders, water, paths and buildings, the land beyond, and the grass.
// Each is built and kept by a part of its own (OTGCourseParts.h: Ground, Water, Trees, FarLand,
// Props, Turf); this actor holds what they share - the course data, its pictures, the ground
// material - builds them in order (Build, BuildInSteps) and gives the rest of the game one place to
// ask (the designers, the round).
// The pieces it's built from are the game's own content, /Game/OpenTeeGolf/Game/Runtime
// (make_game_assets.py, build_course.py in game-assets mode).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/OTGGrassFwd.h"
#include "World/OTGTreeDesign.h"
#include "World/OTGBridges.h"
#include "World/OTGStructures.h"
#include "World/OTGCourseParts.h"
#include "World/OTGWaterDesign.h"
#include "OTGRuntimeCourse.generated.h"

class UOTGCourseData;
namespace otg { struct FGlbMesh; struct PlayTrees; }
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UTexture2D;

// A wall at the water's edge, as the designer shows it (AOTGRuntimeCourse::WaterWallInfo)
struct FOTGWallInfo
{
	int32 Added = -1;        // (added in the designer: its number; -1 found on the course)
	int32 Edit = -1;         // (a found one's edit, if any)
	FString Look;            // (as it stands: stone, wood)
	double LengthM = 0;
	FVector2D Mid;           // (course metres: a point halfway along it)
};

// A bush or rock as the ball sees it (AOTGRuntimeCourse::BallBushesAndRocks): course metres x z, how far
// out from its middle and how high above the ground
struct FOTGBallThing { double X = 0, Z = 0, R = 0, H = 0; };

UCLASS()
class OPENTEEGOLF_API AOTGRuntimeCourse : public AActor
{
	GENERATED_BODY()

public:
	// (the highest water surface over a point, world cm, or a huge negative: none - OTGWater.cpp)
	double WaterTopAt(const FVector& P) const { return Water.WaterTopAt(P); }
	int32 WaterWallCount() const { return Water.Walls.Num(); }   // (the walls found at the water's edge: PlanWaterWalls)
	// (the same, but only where the water stands over the ground there - not a still pond's sheet
	// running on under its banks: where rain's rings go)
	double OpenWaterAt(const FVector& P) const { return Water.OpenWaterAt(P); }
	// The ground under a point, world cm (cheap: many a frame)
	double GroundTopAt(const FVector& P) const;
	AOTGRuntimeCourse();
	virtual void Tick(float Dt) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	// (the parts' objects, kept from the garbage collector: they aren't UPROPERTYs)
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

	// Build the course in this level from its export folder (D->ExportDir), all at once
	void Build(UOTGCourseData* D, TFunction<void(float, const FString&)> Progress = nullptr);
	// ... or a step a frame (the picture, a few dozen of the ground's tiles, the trees ...), so a
	// loading screen can show it: Progress(0..1, what) after each, Done at the end
	void BuildInSteps(UOTGCourseData* D, TFunction<void(float, const FString&)> Progress, TFunction<void()> Done);
	// (each long step run through this, if set: the loading screen kept moving while it holds the game thread)
	TFunction<void(const TFunction<void()>&)> RunStep;

	// The course's pictures, as textures, by the ground material's parameter names (Photo, Mask_*,
	// Mow): the grass and turf read them too
	const TMap<FName, TObjectPtr<UTexture2D>>& Pictures() const { return Textures; }
	double LandSizeCm() const { return LandCm; }
	// How far inside a surface's drawn edge a place in the level is, m (under 0 outside it; no more than 3
	// either way): the ground's own mask, a distance field with the edge at its middle. False: no such mask
	bool InsideM(const TCHAR* Surface, const FVector& World, double& OutM) const;

	// The grass designer's view (SOTGGrassDesigner): the kinds growing now, others grown at once
	// (not saved), saved for the course (grass.json in its folder), the Megascans plants the game
	// has (their folders), and a kind's height at scale 1 (cm; 0: no mesh)
	const TArray<otg::FGrassKind>& GrassKinds() const { return Turf.GrassKinds(); }
	void SetGrassKinds(const TArray<otg::FGrassKind>& Kinds) { Turf.SetGrassKinds(Kinds); }
	bool SaveGrassKinds(FString* Where = nullptr, const FString& Dir = FString()) const { return Turf.SaveGrassKinds(Where, Dir); }
	bool CourseBiomes(struct FOTGCourseBiomes& Out) const { return Turf.CourseBiomes(Out); }
	void SetCourseBiomes(const struct FOTGCourseBiomes& B) { Turf.SetCourseBiomes(B); }
	bool SaveCourseBiomes() const { return Turf.SaveCourseBiomes(); }
	TArray<FString> GrassPlants() const { return Turf.GrassPlants(); }
	float GrassHeightCm(const FString& Kind) const { return Turf.GrassHeightCm(Kind); }
	int32 GrassInstances() const { return Turf.GrassInstances(); }
	bool GrassSettled() const;   // (every grass cell round the camera grown: the loading screen waits for it)
	TArray<otg::FGrassKind> SavedGrassKinds() const;   // (as saved for the course, or the game's own)
	// The fairways' and greens' colour ("fairway", "green"): as it is now, changed (seen at once),
	// saved, as saved
	FOTGTurfLook TurfLook(const FString& Surface) const { return Turf.TurfLook(Surface); }
	void SetTurfLook(const FString& Surface, const FOTGTurfLook& Look) { Turf.SetTurfLook(Surface, Look); }
	bool SaveTurfLooks(FString* Where = nullptr, const FString& Dir = FString()) const { return Turf.SaveTurfLooks(Where, Dir); }
	TMap<FString, FOTGTurfLook> SavedTurfLooks() const { return Turf.SavedTurfLooks(); }
	FLinearColor TurfLookTint(const FString& Kind) const { return Turf.TurfLookTint(Kind); }   // (what a mown kind's blades multiply by: white, or its surface's look)
	// The kinds' colours changed at once (their materials tinted: nothing grown again), and where a
	// kind grows thickly nearest a point (the level's cm; false: nowhere near)
	void SetGrassColours(const TArray<otg::FGrassKind>& Kinds) { Turf.SetGrassColours(Kinds); }
	bool FindGrass(const FString& Kind, const FVector& From, FVector& Out) const { return Turf.FindGrass(Kind, From, Out); }
	bool FindSurface(const FString& Mask, const FVector& From, FVector& Out, double InsideM = 3) const { return Turf.FindSurface(Mask, From, Out, InsideM); }   // (well inside it: OTG.Look.Swatch)
	// (making the ground's turf textures: the grass on a patch of a surface photographed from straight
	// above - its colour, normal and height - into Saved/TurfBake/<Name>_*.png. OTGTurfBake.cpp)
	bool BakeTurf(const FString& Surface, double SizeCm, const FString& Name, const FVector& From);
	void DumpGrassTints() const { Turf.DumpGrassTints(); }   // (testing: OTG.Grass.Tints)
	void SetGrassParam(const FString& Kind, const FString& Param, const FLinearColor& V) { Turf.SetGrassParam(Kind, Param, V); }   // (testing: OTG.Grass.Param)

	// The tree designer's view (SOTGTreeDesigner): the trees and rocks drawn again with a design
	// (the course data's, which the ball's trees follow too: AOTGRound::RefreshTrees), saved for
	// the course (trees_design.json), the species on the course and how many of each, and the
	// nearest tree of a species to a point (the level's cm; false: none)
	const FOTGTreeDesign& TreeDesign() const { return Trees.TreeDesign(); }
	void SetTreeDesign(const FOTGTreeDesign& Design) { Trees.SetTreeDesign(Design); }
	bool SaveTreeDesign(FString* Where = nullptr) const { return Trees.SaveTreeDesign(Where); }
	FOTGTreeDesign SavedTreeDesign() const { return Trees.SavedTreeDesign(); }
	TArray<TPair<FString, int32>> TreeSpecies() const { return Trees.TreeSpecies(); }
	// (the nearest of a species to From, not right under it - or, Kind "rock", the nearest rock)
	bool NearestTree(const FString& Kind, const FVector& From, FVector& OutBase, double& OutHeightCm) const { return Trees.NearestTree(Kind, From, OutBase, OutHeightCm); }
	int32 TreesDrawn() const { return Trees.TreeCount; }
	int32 RocksDrawn() const { return Trees.RockCount; }
	int32 BushesDrawn() const { return Trees.BushCount; }
	// (the bushes and rocks as drawn, for the ball: course metres x z, how far across from the middle and
	// how high above the ground - AOTGRound::AddBushesAndRocks)
	void BallBushesAndRocks(TArray<FOTGBallThing>& Bushes, TArray<FOTGBallThing>& Rocks) const;
	// (the ball's trees - UOTGCourseData::FillTrees - made the height and width of the trees drawn)
	void FitBallTrees(otg::PlayTrees& Trees) const;
	// The tree or rock along a line from the camera (the level's cm), before the ground at MaxT cm:
	// false if none. And one again by where it stands (after the trees are drawn again)
	bool Pick(const FVector& Origin, const FVector& Dir, double MaxT, FOTGPicked& Out, int32 What = FOTGCourseTrees::PickAll) const { return Trees.Pick(Origin, Dir, MaxT, Out, What); }
	bool Picked(bool bRock, double X, double Z, FOTGPicked& Out, bool bBush = false) const { return Trees.Picked(bRock, X, Z, Out, bBush); }
	// The picked one marked on the course (a gold ring round it, a gold marker above): called each
	// frame while it's picked - not called for a moment, the marks go
	void MarkPicked(const FOTGPicked& P) { Trees.MarkPicked(P); }
	void MarkForests(const TArray<int32>& Which) { Trees.MarkForests(Which); }
	void SeeThrough(const FVector& From, const FVector& To, double HalfWidthCm, double HalfWidthFarCm = -1) { Trees.SeeThrough(From, To, HalfWidthCm, HalfWidthFarCm); }
	// The bridge designer's view (SOTGBridgeDesigner, OTGCourseBridges.cpp): the course's bridges
	// drawn again with a design (the course data's, which the ball's decks follow too:
	// AOTGRound::RefreshBridges), saved for the course (bridges.json), the bridge along a line from
	// the camera (before MaxT cm; -1 none), and gold posts on points (the level's cm): called each
	// frame while they're wanted - not called for a moment, they go
	const FOTGBridgeDesign& BridgeDesign() const;
	void SetBridges(const FOTGBridgeDesign& Design);
	bool SaveBridges(FString* Where = nullptr) const;
	FOTGBridgeDesign SavedBridges() const;
	int32 PickBridge(const FVector& Origin, const FVector& Dir, double MaxT) const;
	// The bridges the course came with (the map's, props_bridge.glb - each its pieces that touch or
	// overlap): where each runs, end to end along its length (course metres x z), how wide, and the
	// point the design keys it by (FOTGBridgeDesign::MapGone)
	struct FMapBridge { TArray<int32> Tris; FVector2D A, B, Mid; double Width = 0; FBox Box = FBox(ForceInit); };
	int32 MapBridgeCount() const { return MapBridges.Num(); }
	const FMapBridge* MapBridge(int32 I) const { return MapBridges.IsValidIndex(I) ? &MapBridges[I] : nullptr; }
	bool MapBridgeGone(int32 I, const FOTGBridgeDesign& D) const;
	// (the map's bridge a click's line meets first, before MaxT cm - none taken out: -1 for none)
	int32 PickMapBridge(const FVector& Origin, const FVector& Dir, double MaxT) const;
	// (one of yours where a map's bridge stands: wood, rails, its ends and width)
	FOTGBridge MapBridgeAsOwn(int32 I) const;
	void SetMapBridges(const otg::FGlbMesh& G);   // (BuildProps: the export's bridges, split)
	// The walls at the water's edge (OTGCourseGround.cpp PlanWaterWalls, ApplyWalls): the one nearest a
	// point on the ground (the level's cm; -1 none within 3 m), about one, the one standing now that's an
	// added one (Added) or the found one near Mid (course metres), and whether two points (course metres)
	// are on the same pond's edge to put a wall between
	int32 PickWaterWall(const FVector& At) const;
	bool WaterWallInfo(int32 I, struct FOTGWallInfo& Out) const;
	int32 FindWaterWall(int32 Added, const FVector2D& Mid) const;
	bool CanWallBetween(const FVector2D& A, const FVector2D& B) const;
	void MarkPoints(const TArray<FVector>& Points);
	// What the player put on the course by hand (OTGStructures.h, OTGCourseStructures.cpp): as it is now;
	// changed - only what's different drawn again - and the grass round it grown again; saved over the
	// course's file with whatever else was added there since (SaveMerged); and as last saved
	const FOTGStructures& Structures() const;
	void SetStructures(const FOTGStructures& S);
	const TArray<FOTGCourseProps::FMapBuilding>& MapBuildings() const { return Props.MapBuildings; }   // (the course's own: FOTGCourseProps)
	bool SaveStructures(FString* Where = nullptr);
	FOTGStructures SavedStructures() const;
	// (an outline marked on the ground - gold beads along it, called each frame as MarkPoints)
	void MarkOutline(const TArray<FVector2D>& Pts, bool bClosed);
	// (wall I marked: gold beads along its top, called each frame as MarkPoints; its two ends - the level's
	// cm, on its top - added to Ends for the posts)
	void MarkWall(int32 I, TArray<FVector>& Ends);
	double GroundHeightAt(double X, double Z) const;   // (course metres: the ground's height there, metres)
	// The ground shaped in the course designer's Ground tab (SOTGGroundDesigner, OTGCourseSculpt.cpp):
	// units added to the heightmap's samples (j * N + i) - the ball's ground (the course data's) and the
	// drawn ground both - returning how many changed (Applied: what each really changed by); the tiles
	// they touched drawn again (a few times a second while a brush is held); and, let go, what stands on
	// the ground in Box (course metres x z) put back on it - the grass grown again, the trees, rocks and
	// bushes there stood on the new ground. Saved for the course (ground_edits.json)
	int32 ShapeGround(const TMap<int32, int32>& Want, TMap<int32, int32>& Applied);
	void RedrawShapedGround();
	void GroundShapeDone(const FBox2D& Box);
	bool SaveGroundEdits(FString* Where = nullptr) const;
	// The deep rough painted in the course designer's Deep rough tab (SOTGRoughDesigner, OTGCourseRough.cpp):
	// the surface cells already changed in the course data (UOTGCourseData::PaintSurfaces); here the
	// native mask (the ground's deep rough and the tall grass) drawn again in Box (course metres x z) -
	// its texture a few times a second while the brush is held - and, bFinal, the grass grown again on
	// it. Saved for the course (rough_edits.json)
	void RoughPainted(const FBox2D& Box, bool bFinal);
	bool SaveRoughEdits(FString* Where = nullptr) const;
	// The water as the course designer's Water tab has it (SOTGWaterDesigner, OTGCourseWaterPlants.cpp,
	// OTGWaterDesign.h): the edge's and the pond bottom's look (the ground material's Bank_* and Bed_*)
	// and the plants in and round the water - lily pads, cattails, reeds - drawn at once; as saved for
	// the course (water_design.json); and whether a plant of a kind can grow at a point (course metres:
	// lily pads on open water at least 30 cm deep, cattails and reeds in the shallows or within a few
	// metres of the water, never on the greens, fairways, tees, bunkers or paths)
	const FOTGWaterDesign& WaterDesign() const { return WaterLook; }
	const FOTGWaterDesign& WaterDesignSaved() const { return WaterLookSaved; }
	void SetWaterDesign(const FOTGWaterDesign& D);
	bool SaveWaterDesign(FString* Where = nullptr);
	bool CanGrowWaterPlant(EOTGWaterPlant Kind, double X, double Z) const;
	// The pond at (X, Z), course metres - its number, in water_bodies.json's order - or -1: none
	int32 PondAt(double X, double Z) const;
	// (the ponds picked in the Water tab outlined - bright beads round their edges - called each frame
	// they're wanted; none: the outlines gone)
	void MarkPonds(const TArray<int32>& Ponds);
	UOTGCourseData* CourseData() const { return Data; }
	// Recommended cloud base in world kilometres above the level origin.
	// Zero keeps the sky's default for courses without surrounding mountains.
	static float MountainCloudBaseKm(UWorld* World);
	double DrawnGroundCmAt(double X, double Z) const;   // (the drawn ground's height, cm over the course's base, at course metres)
	bool SetCupOpening(const FVector& Centre, double RadiusCm);
	// Visual mark left by the last bunker shot on this hole. Zero direction clears it.
	void SetSandStrike(const FVector& Centre, const FVector& Direction);
	double CupSurfaceZ(const FVector& World) const;
	// (where a line from the camera, the level's cm, first meets the ground or the water over it: course metres x z and the level's cm)
	bool GroundAlong(const FVector& Origin, const FVector& Dir, FVector2D& OutXZ, FVector& OutWorld) const;
	// (the brush's ring on the ground round (X, Z), course metres, called each frame while it's wanted;
	// bAlt: shown in another colour - Shift held, the brush doing the opposite. CanPlace, when given:
	// the beads where it's false drawn red - the brush can put nothing there, a lily pad off the water)
	void MarkRing(const FVector2D& XZ, double RadiusM, bool bAlt, TFunction<bool(double X, double Z)> CanPlace = nullptr);
	// The bare ground (the ground designer's tick box): the grass, turf blades, trees, bushes, rocks,
	// cars and houses hidden, so the land's shape shows - the grass's cells grown meanwhile hidden too
	// (Tick); off, all of it back as it was
	void SetBareGround(bool bOn);
	bool IsBareGround() const { return bBare; }
	FVector CourseToWorldAt(double X, double Y, double Z) const;   // (course metres to the level's cm)

	// The studio's preview plot (AOTGPreviewStage, OTGCoursePreview.cpp): built with no export folder -
	// flat ground SizeM a side with this actor in the middle, a round of tall grass in short rough -
	// then grown with these kinds, and planted with this forest preset (none: no trees)
	void BuildPreview(double SizeM);
	void PreviewGrass(const TArray<otg::FGrassKind>& Kinds);
	void PreviewForest(const FOTGForestPreset* Preset);
	// (the wind's parameter collections in a level before any grass or tree material reading them draws)
	static void EnsureWindCollections(UWorld* W);

	// (a point in the level, cm, as course metres x z / as the level's metres a rock is keyed by)
	FVector2D CourseXZ(const FVector& World) const;
	FVector2D RockXY(const FVector& World) const;

private:
	// (the parts reach the course's shared pieces - and one another - through it)
	friend struct FOTGCourseGround;
	friend struct FOTGCourseWater;
	friend struct FOTGCourseTrees;
	friend struct FOTGCourseFarLand;
	friend struct FOTGCourseProps;
	friend struct FOTGCourseTurf;
	friend struct FOTGCoursePools;
	friend struct FOTGScenery;
	TSharedPtr<struct FOTGScenery> Scenery;
	FOTGCourseGround Ground;
	FOTGCourseWater Water;
	FOTGCourseTrees Trees;
	FOTGCourseFarLand FarLand;
	float MountainCloudKm = 0.f;
	FOTGCourseProps Props;
	FOTGCourseTurf Turf;
	FOTGCoursePools Pools;

	void LoadPictures();
	void BuildBridges();
	// (the player's buildings, fences, roads and tracks: those whose look changed since they were drawn - all: every one)
	void BuildStructures(bool bAll = false);
	void DrawPlacedLine(const struct FOTGPlacedLine& L, TArray<UActorComponent*>& Out);
	void PaintPlacedRoads();
	UStaticMesh* PanelMesh(const FString& Name);   // (a stretch of picket or chain-link fence, and their posts, made once)
	struct FDrawnStructure { FString Sig; TArray<TWeakObjectPtr<UActorComponent>> Parts; FBox2D Box = FBox2D(ForceInit); bool bRoad = false; };
	TMap<FString, FDrawnStructure> DrawnStructures;
	uint32 TreesStood = 0;   // (the trees as last drawn: UOTGCourseData::TreesStand)
	TSharedPtr<struct otg::FPicture> RoadBase;     // (the road mask before the player's roads)
	UPROPERTY() TMap<FString, TObjectPtr<UStaticMesh>> PanelMeshes;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> OutlineMark;
	FString OutlineKey;
	double OutlineAt = 0;
	void BuildWaterWalls();   // (the walls at the water's edge, as Water.Walls found them and the bridge design has them: stone, wood or none)
	void UpdateMarkPoints();
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> BridgeMeshes;
	TArray<FMapBridge> MapBridges;
	TSharedPtr<otg::FGlbMesh> MapBridgeGlb;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> MapBridgeMesh;
	TArray<FVector2D> MapGoneDrawn;
	bool bMapBridgesDrawn = false;
	void DrawMapBridges();   // (the map's bridges, but those the design took out)
	UPROPERTY() TArray<TObjectPtr<UActorComponent>> WallParts;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> PointMarks;
	UPROPERTY() TObjectPtr<class UStaticMesh> PointMarkMesh;
	double PointMarksAt = 0;   // (when last asked for)
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> WallMark;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> RingMark;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> RingMat;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> RingMarkNo;   // (the ring's red beads: nothing can be put there)
	double RingMarkAt = 0;
	bool bBare = false;
	double BareAt = 0;
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> BareHidden;
	TArray<TWeakObjectPtr<AActor>> BareActors;
	void ApplyBare();
	FString WallMarkKey;   // (the wall the beads are along now)
	double WallMarkAt = 0;
	void SetPictures(UMaterialInstanceDynamic* M) const;
	// The packed masks' textures (OTGCourseShared.h MaskPacks) made from MaskPixels, into Textures and the
	// ground's material: all of them, or after a change to one mask the one it's in
	void PackMasks(const TCHAR* Changed = nullptr);
	class UHierarchicalInstancedStaticMeshComponent* Instances(class UStaticMesh* Mesh, const TArray<FTransform>& Xfs, int32 CullFrom, int32 CullTo, int32 CustomFloats = 0);

	UPROPERTY() TObjectPtr<UOTGCourseData> Data;
	UPROPERTY() TMap<FName, TObjectPtr<UTexture2D>> Textures;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GroundMat;
	FLinearColor CupXYRadius = FLinearColor::Black;
	UPROPERTY() TArray<TObjectPtr<UActorComponent>> Parts;
	double LandCm = 0;
	// (the steps still to do, BuildInSteps, and what to say)
	TArray<TPair<FString, TFunction<void()>>> Steps;
	int32 StepsTotal = 0;
	TFunction<void(float, const FString&)> StepProgress;
	TFunction<void()> StepsDone;
	TMap<FString, struct otg::FPicture> MaskPixels;   // (the masks the grass reads, on the CPU)
	// (the native mask as the export drew it, before any deep rough painted: RoughPainted draws from it)
	TSharedPtr<struct otg::FPicture> NativeBase;
	FBox2D NativeDirty = FBox2D(ForceInit);
	double NativeTexAt = 0;
	void RedrawNative(const FBox2D& Box);
	void ApplyRoughEdits();   // (at load: the saved deep rough drawn into the native mask)
	FOTGWaterDesign WaterLook, WaterLookSaved;
	bool bWaterPlantsBuilt = false;
	UPROPERTY() TArray<TObjectPtr<class UHierarchicalInstancedStaticMeshComponent>> WaterPlantParts;   // (a mesh each: WaterPlantMesh)
	void ApplyWaterLook(UMaterialInstanceDynamic* M) const;
	// (the WaterLook texture drawn again: each pond with a look of its own, its bank and bed, the rest the course's)
	void DrawWaterLook();
	UPROPERTY() TObjectPtr<class UTexture2D> WaterLookTex;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> PondMarks;
	TArray<int32> PondMarksShown;
	double PondMarksAt = 0;
	void BuildWaterPlants();
};
