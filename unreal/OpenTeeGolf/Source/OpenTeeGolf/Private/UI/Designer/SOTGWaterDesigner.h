// The water designer (the course designer's Water tab, R): plants put in and round the water where you
// hold the left mouse button on the course - lily pads on open water, cattails and reeds in the shallows
// and along the bank - or taken out (Shift: take out what the tool puts in); how the water's edge looks
// and the pond bottom, from dropdowns; all seen at once. A ring on the ground shows the brush (the mouse
// wheel: its size). Each change can be undone (Ctrl+Z) and done again (Ctrl+Y). Saved for the course
// (water_design.json: AOTGRuntimeCourse::SaveWaterDesign, OTGWaterDesign.h).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "World/OTGWaterDesign.h"

class AOTGRuntimeCourse;
class SBox;

class SOTGWaterDesigner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGWaterDesigner) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open(AOTGRuntimeCourse* Course);
	// (as SOTGRoughDesigner: a click never aims while this tab shows; the ring and the brush each frame;
	// the wheel its size; undo, do again)
	bool WorldClick(const FVector& Origin, const FVector& Dir);
	void Hover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt);
	void Wheel(int32 Dir, bool bCtrl);
	void Undo();
	void Redo();
	// (testing - OTG.Water.*: the brush held at a point for some seconds - its tool by key: lilypads,
	// cattails, reeds, remove; size m across; the edge's or the bottom's look, or the ponds' type; a pond picked; saved)
	void PlantAt(const FString& Tool, double X, double Z, double SizeM, double Seconds);
	void SetLook(const FString& Which, const FString& Key);
	void PickAt(const FVector2D& XZ, bool bShift);
	bool Save(FString* Where = nullptr);

private:
	void Rebuild();
	bool Usable() const;
	void Begin();
	void Brush(const FVector2D& At, bool bRemove, float Dt);
	void End();
	void Change(const FOTGWaterDesign& Now);   // (a change made in one go - a look, undo: one to undo)
	double Spacing(EOTGWaterPlant K) const;
	TWeakObjectPtr<AOTGRuntimeCourse> Course;
	FString Tool = TEXT("lilypads");      // (lilypads, cattails, reeds, remove)
	FString Density = TEXT("medium");     // (thick, medium, sparse)
	double RadiusM = 3;
	bool bStroking = false;
	FOTGWaterDesign Edit, Before;         // (as it is while the brush is held; as it was when the stroke began)
	double LastShown = 0, LastHover = 0;
	TArray<FOTGWaterDesign> UndoList, RedoList;
	bool bHover = false, bHoverAlt = false;
	FVector2D HoverXZ = FVector2D::ZeroVector;
	TSharedPtr<SBox> Body;
	FString Status;
	FRandomStream Rand = FRandomStream(1234);
	// The ponds picked for a look of their own (Pick ponds ticked: a click picks the pond under it,
	// Shift+click adds or drops one): their numbers (AOTGRuntimeCourse::PondAt) and where each was clicked
	bool bPicking = false, bPickHeld = false;
	TArray<int32> Picked;
	TArray<FVector2D> PickedAt;
	// (the look of a pond - its own, or the course's - and of the picked ones, when they share one)
	FOTGPondLook LookOf(int32 Pond) const;
};
