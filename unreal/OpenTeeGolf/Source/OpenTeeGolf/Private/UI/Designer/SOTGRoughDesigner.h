// The deep rough designer (the course designer's Deep rough tab, R): deep rough painted onto the rough
// where you hold the left mouse button on the course, or rubbed out back to rough (Shift does the
// other), seen at once on the ground and in the tall grass; the ball's lie there deep rough. A ring on
// the ground shows the brush (the mouse wheel: its size). Each stroke can be undone (Ctrl+Z) and done
// again (Ctrl+Y). Saved for the course (rough_edits.json: AOTGRuntimeCourse::SaveRoughEdits,
// OTGRoughEdits.h).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "World/OTGRoughEdits.h"

class AOTGRuntimeCourse;
class SBox;

class SOTGRoughDesigner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGRoughDesigner) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open(AOTGRuntimeCourse* Course);
	// (the surfaces changed - the course data's; bFinal: the stroke's done)
	TFunction<void(bool bFinal)> OnChanged;
	// (as SOTGGroundDesigner: a click never aims while this tab shows; the ring and the brush each frame;
	// the wheel its size; undo, do again)
	bool WorldClick(const FVector& Origin, const FVector& Dir);
	void Hover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt);
	void Wheel(int32 Dir, bool bCtrl);
	void Undo();
	void Redo();
	// (testing - OTG.Rough.*: the brush at a point - size m across, removing if bErase; saved)
	void PaintAt(double X, double Z, double SizeM, bool bErase);
	bool Save(FString* Where = nullptr);

private:
	struct FStroke { TMap<int32, uint8> Before, After; FBox2D Box = FBox2D(ForceInit); };
	void Rebuild();
	bool Paintable() const;
	void Begin();
	void Apply(const TMap<int32, uint8>& Want);
	void End();
	void Replay(const TMap<int32, uint8>& Want, const FString& What);
	FBox2D CellsBox(const TMap<int32, uint8>& Cells) const;
	TWeakObjectPtr<AOTGRuntimeCourse> Course;
	double RadiusM = 4;
	bool bErase = false;              // (the tool: add deep rough, or take it away)
	EOTGRoughOver Over = EOTGRoughOver::Rough;
	bool bStroking = false;
	FStroke Stroke;
	FBox2D Pending = FBox2D(ForceInit);   // (painted since the native mask was last drawn)
	double LastRedraw = 0, LastHover = 0;
	TArray<FStroke> UndoList, RedoList;
	bool bHover = false, bHoverAlt = false;
	FVector2D HoverXZ = FVector2D::ZeroVector;
	TSharedPtr<SBox> Body;
	FString Status;
};
