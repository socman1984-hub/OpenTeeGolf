// What the player has put on the course by hand: buildings, fences, roads and train tracks (saved in
// the course's folder as structures.json). One list for both editors - the course designer in a round
// (R: SOTGStructureDesigner) and the course editor's map (SOTGCourseEditorStructures.cpp) - so what's
// put up in one shows, changes and goes in the other. Each thing has an id; a save writes only what
// that editor added, changed or took out over the file as it is then (SaveMerged), so neither writes
// over the other's work.
//
// Drawn by the runtime course (AOTGRuntimeCourse::SetStructures, OTGCourseStructures.cpp), and met by
// the ball: buildings, fences and rails to hit (Solids: AOTGRound's collider), roads and track beds to
// bounce and roll on (UOTGCourseData::FillStructures).

#pragma once

#include "CoreMinimal.h"

class FJsonObject;

// A building: where its middle is (course metres: x east, z north), which way its front faces, how big
struct OPENTEEGOLF_API FOTGPlacedBuilding
{
	FString Id;
	FString Type = TEXT("house");    // Types()
	double X = 0, Z = 0;
	float Yaw = 0;                   // (its front: degrees clockwise from north)
	float Width = 15, Depth = 11;    // m (across the front, front to back)
	int32 Storeys = 0;               // (0: as its look has it)
	int32 Seed = 1;                  // (its look: walls, roof, colors, windows - Randomize picks another)
	FString Style;                   // (a house's: Styles(); empty: any, picked by Seed)
	// An odd shape drawn on the map: its corners, across (-0.5 left .. 0.5 right of the front) and
	// forward (-0.5 back .. 0.5 front) as shares of Width and Depth. None: a rectangle
	TArray<FVector2D> Shape;
	// One from a mod (Type "mod:...": otg::mods::FThing): how high it is as a share of its Width, whether it
	// stops the ball and whether it's an object, all kept with the course - its outline too, in Shape - so
	// the ball meets the same thing where the mod isn't installed, and something of its size is drawn there
	float Tall = 0;
	bool bSolid = true, bObject = false;

	static const TArray<FString>& Types();
	static FString TypeLabel(const FString& Type);
	static const TArray<FString>& Styles();             // ("" first: any)
	static FString StyleLabel(const FString& Style);
	// The sizes to pick from (small, medium, large ...: Width, Depth) and how far each can be stretched
	static TArray<TPair<FString, FVector2f>> Sizes(const FString& Type);
	static void Limits(const FString& Type, float& OutLo, float& OutHi);
	static int32 MaxStoreys(const FString& Type);       // (1: no choice of storeys)
	static float SideLo(const FString& Type) { float A, B; Limits(Type, A, B); return A; }

	FVector2D At() const { return FVector2D(X, Z); }
	FVector2D Front() const { const double A = FMath::DegreesToRadians(Yaw); return FVector2D(FMath::Sin(A), FMath::Cos(A)); }
	FVector2D Right() const { const FVector2D F = Front(); return FVector2D(F.Y, -F.X); }
	TArray<FVector2D> Footprint() const;                 // (its corners, course metres)
	bool Over(const FVector2D& P, double MarginM = 0) const;
	double HeightM() const;                              // (about how high, for the ball)
	// (a drawn outline as a building: its middle, front, size and Shape from the corners)
	void FromOutline(const TArray<FVector2D>& Pts);
	bool IsMod() const;
	// (one from a mod: its size as it was made, its outline and the rest from the mod, if it's here)
	void FromMod(bool bSize);
	// (its width set, a mod's keeping its proportions)
	void SetWidth(float W);
	// (a mod's: its size as a share of as it was made; 0: the mod isn't here)
	float ModSize() const;
	// Made another type, where it stands: a medium house a medium barn; a size of its own (or an
	// outline drawn) kept, as near as the new type goes
	void SetType(const FString& To);
	// Turned by quarters, its walls staying where they are, till its front faces nearest this way
	void FaceNearest(const FVector2D& Way);
};

// A fence, a road or a train track: a line through its points (course metres)
struct FOTGPlacedLine
{
	FString Id;
	FString Kind = TEXT("fence");    // fence, road, track
	FString Look = TEXT("wood");     // Looks(Kind)
	float Width = 6;                 // m (a road's)
	bool bLines = true;              // (a road's painted lines)
	TArray<FVector2D> Pts;

	static constexpr float RoadLo = 2.5f, RoadHi = 16.f;
	static constexpr double TrackHalfM = 1.75;           // (a track's bed, at its top)
	static constexpr double TrackTopM = 0.30;            // (its bed's top over the ground)
	static constexpr double GaugeM = 1.435;
	static const TArray<FString>& Kinds();
	static FString KindLabel(const FString& Kind);
	static const TArray<FString>& Looks(const FString& Kind);
	static FString LookLabel(const FString& Look);
	static float WidthFor(const FString& Look);          // (a road's, at first)
	static double FenceHeight(const FString& Look);

	double Length() const;
	double HalfWidth() const { return Kind == TEXT("road") ? Width / 2 : Kind == TEXT("track") ? TrackHalfM : 0.25; }
	double DistTo(const FVector2D& P) const;             // (m from its line as drawn)
	// Its line as drawn: a fence straight from point to point, a road or track curving through them, a
	// point every StepM or so
	TArray<FVector2D> Path(double StepM = 2.0) const;
	// A track's bed along Path(TrackStepM): its top's height at each point (course metres up), the
	// ground's bumps smoothed over but never under it
	static constexpr double TrackStepM = 4.0;
	TArray<double> TrackTops(const TArray<FVector2D>& Path, TFunctionRef<double(double, double)> GroundAt) const;
};

// Something the ball can hit: its outline (course metres), how high over the lowest ground under it, and what
struct FOTGPlacedSolid { TArray<FVector2D> Pts; double H = 0; bool bBuilding = false; };

struct OPENTEEGOLF_API FOTGStructures
{
	TArray<FOTGPlacedBuilding> Buildings;
	TArray<FOTGPlacedLine> Lines;
	// The course's own buildings (the map's) taken out: each by its middle, "x,z" to the metre - the key
	// the course editor and the helper have for it (buildingtypes.js buildingKey)
	TArray<FString> Gone;

	bool IsEmpty() const { return !Buildings.Num() && !Lines.Num() && !Gone.Num(); }
	static FString KeyOf(const TArray<FVector2D>& Pts);
	bool IsGone(const FString& Key) const;               // (a metre either way is the same one)
	void PutBack(const FString& Key);
	static FString NewId();
	FOTGPlacedBuilding* Building(const FString& Id) { return Buildings.FindByPredicate([&](const FOTGPlacedBuilding& B) { return B.Id == Id; }); }
	const FOTGPlacedBuilding* Building(const FString& Id) const { return const_cast<FOTGStructures*>(this)->Building(Id); }
	FOTGPlacedLine* Line(const FString& Id) { return Lines.FindByPredicate([&](const FOTGPlacedLine& L) { return L.Id == Id; }); }
	const FOTGPlacedLine* Line(const FString& Id) const { return const_cast<FOTGStructures*>(this)->Line(Id); }
	bool Remove(const FString& Id);
	// (what's at a point: a building over it, else a line within MarginM of its edge; empty: nothing)
	FString PickAt(const FVector2D& P, double MarginM) const;

	// (one thing as text: the same text, the same thing drawn)
	static FString Sig(const FOTGPlacedBuilding& B);
	static FString Sig(const FOTGPlacedLine& L);
	TMap<FString, FString> Sigs() const;                 // (id -> Sig)
	bool Same(const FOTGStructures& O) const;
	// What's different from Was, in words, a line a kind ("House: 2 added")
	TArray<FString> Changes(const FOTGStructures& Was) const;

	// As saved in a course's folder. Fences an older version kept in bridges.json are taken over: into
	// structures.json first, then out of bridges.json
	static FOTGStructures Load(const FString& Dir);
	bool Save(const FString& Dir) const;                 // (nothing in it: the file goes)
	// Mine saved over the file as it is now: only what's added, changed or taken out since Base. Out:
	// what the file then has
	static bool SaveMerged(const FString& Dir, const FOTGStructures& Base, const FOTGStructures& Mine, FOTGStructures& Out);
	static FString PathIn(const FString& Dir);

	void Solids(TArray<FOTGPlacedSolid>& Out, TFunctionRef<double(double, double)> GroundAt) const;   // (for the ball)
	// Where no grass grows (course metres): under the buildings and the tracks' beds
	void KeepOff(TArray<TArray<FVector2D>>& Out) const;
	// Where no tree or bush of the map's stands: the buildings, and along the roads and tracks (trees
	// planted by hand stay). InAny: (X, Z) in one of them or within Clear metres of its edge
	void NoTrees(TArray<TArray<FVector2D>>& Out) const;
	static bool InAny(const TArray<TArray<FVector2D>>& Areas, double X, double Z, double Clear);
};
