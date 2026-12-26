// Shown three times, on its own tab each (SOTGCourseDesigner, SetMode): the trees, the rocks, and the
// bushes under the woods' trees (OTGCourseTrees.cpp BuildBushes) - each picked, changed, taken out or
// added the same way, its own settings below.
//
// The tree designer: the course's trees, species by species - drawn with which of the game's tree
// models (or its own choice by height), how big, how many (fewer: some taken out; more: others grown
// round them in the rough) - all trees together, and the rocks. "Show me" flies the free view to
// one of a species. And one at a time, by clicking on the course (WorldClick): a tree picked to
// change its species, model, height and leaf colour, or a rock its size, or either taken out; trees
// (of any species, any height) and rocks added where you click. The ball's trees go the same way
// (OnChanged: AOTGRound::RefreshTrees). Saved for the course (trees_design.json:
// AOTGRuntimeCourse::SaveTreeDesign).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "World/OTGGrass.h"
#include "World/OTGTreeDesign.h"
#include "World/OTGRuntimeCourse.h"

class AOTGRuntimeCourse;
class SBox;

class SOTGTreeDesigner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGTreeDesigner) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open(AOTGRuntimeCourse* Course);
	TFunction<void()> OnChanged;                   // (the trees changed: the ball's too)
	TFunction<void(const FString& Kind)> OnShow;   // (fly to one of these)
	TFunction<void(const TArray<FVector2D>& Pts)> OnShowArea;   // (fly to see these course metres: the forests picked)
	// A click on the course: the camera's line through it (the level's cm), and the ground where it
	// meets it (bGround false: none). True if the designer used it (otherwise it aims)
	bool WorldClick(const FVector& Origin, const FVector& Dir, bool bGround, const FVector& Ground);
	// (what a click does: 0 pick, 1 add a tree, 2 add a rock, 3 take out, 4 add a bush, 5 move the
	// picked one there)
	void SetTool(int32 InTool) { Tool = FMath::Clamp(InTool, 0, 5); if (Tool == 5 && !bPicked) Tool = 0; Rebuild(); }
	// (which it shows: the trees, the rocks or the bushes)
	enum EMode { ModeTrees, ModeRocks, ModeBushes };
	void SetMode(EMode InMode) { Mode = InMode; if (Course.IsValid()) Open(Course.Get()); }
	EMode GetMode() const { return Mode; }
	// (testing: the picked one changed as its panel would - size|height|hue|bright|kind|model|out|reset <value>,
	// or move "<east> <south>": that many metres from where it stands)
	void EditPicked(const FString& Field, const FString& Value);

private:
	void Rebuild();
	void Apply();
	TSharedRef<SWidget> PickPanel();
	void Reselect();                 // (the picked one found again, drawn anew)
	void MoveTo(double NX, double NZ);   // (the picked one moved there: its own units - a tree course metres, a rock or bush the level's)
	TSharedRef<SWidget> MoveButton();
	TWeakObjectPtr<AOTGRuntimeCourse> Course;
	FOTGTreeDesign Edit;
	int32 Tool = 0;
	bool bPicked = false;
	FOTGPicked Picked;
	double PickedBaseM = 0;          // (the picked tree's height as mapped, before its own size)
	TArray<TSharedPtr<FString>> SpeciesOpts;
	TSharedPtr<FString> AddKind;
	float AddHeight = 12.f, AddRock = 1.2f, AddBush = 1.f;
	FString AddModel;               // (an added tree drawn as this: empty, as its species)
	FString AddBushModel;
	EMode Mode = ModeTrees;
	TArray<TPair<FString, int32>> Species;
	TSet<int32> SelForests;            // (the course editor's forests picked here: outlined, changed together)
	TArray<FOTGForestPreset> LibForests;   // (the Course builder's forests, to plant one with)
	TSharedRef<SWidget> ForestPanel();
	TSharedPtr<SBox> Body;
	TSharedPtr<class SScrollBox> Scroll;   // (kept where it was across a Rebuild)
	FString Status;
};
