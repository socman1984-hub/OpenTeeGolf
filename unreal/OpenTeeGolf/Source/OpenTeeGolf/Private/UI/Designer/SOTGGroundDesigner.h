// The ground designer (the course designer's Ground tab): the ground shaped where you hold the left
// mouse button on the course, seen at once - raise, lower, smooth, flatten (to where the stroke
// started), set to a height (typed or picked up off the course), roll (gentle random swells), put
// back as the course was; and with a click, a mound, a hollow, or a ramp from one point to another.
// A ring on the ground shows the brush; its size, strength and edge are sliders (the mouse wheel:
// size, Ctrl + wheel: strength), Shift does the opposite. It can be kept to one surface, or off the
// greens. Each stroke can be undone (Ctrl+Z) and done again (Ctrl+Y). The ball plays the new ground
// (OnChanged: AOTGRound::GroundShaped). Saved for the course (ground_edits.json:
// AOTGRuntimeCourse::SaveGroundEdits, OTGGroundEdits.h).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "World/OTGGroundEdits.h"

class AOTGRuntimeCourse;
class SBox;

class SOTGGroundDesigner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGGroundDesigner) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open(AOTGRuntimeCourse* Course);
	// (the ground changed: the samples and by how many units; bFinal: the stroke's done - all it changed)
	TFunction<void(const TMap<int32, int32>& Changed, bool bFinal)> OnChanged;
	// The overhead view (AOTGRound::SetOverhead): the camera straight down, to pick out the ground to
	// shape from above; whether it's on now (the tick box follows it - F or Esc end it too)
	TFunction<void(bool bOn)> OnOverhead;
	TFunction<bool()> IsOverhead;
	// A click on the course (as SOTGTreeDesigner::WorldClick): the one-click tools, the height picked
	// up; true while this tab shows (a click here never aims)
	bool WorldClick(const FVector& Origin, const FVector& Dir);
	// Each frame while this tab shows: where the cursor's line meets the ground (the ring there), and
	// the held brush at work while the left button's down
	void Hover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt);
	// (the mouse wheel: the brush's size, or with Ctrl its strength)
	void Wheel(int32 Dir, bool bCtrl);
	void Undo();
	void Redo();
	// (testing - OTG.Ground.*: the tool by its key - raise, lower, smooth, flatten, set, ramp, mound,
	// hollow, roll, putback; a brush setting - size (m across), strength (0-1), edge (0-1), height (m),
	// mound (m), only (green, fringe, fairway, tee, bunker, rough, offgreen, any), protect (0/1); the held
	// brush at a point for some seconds; a mound or hollow at a point; a ramp between two; saved)
	void SetToolKey(const FString& Key);
	void SetBrush(const FString& Field, const FString& Value);
	void HoldAt(double X, double Z, double Seconds, bool bInvert);
	void StampAt(double X, double Z);
	void RampAt(double AX, double AZ, double BX, double BZ);
	bool Save(FString* Where = nullptr);

private:
	struct FStroke { TMap<int32, int32> Units; FBox2D Box = FBox2D(ForceInit); };
	void Rebuild();
	void SetTool(EOTGGroundTool T);
	void Begin(const FVector2D& At);
	void Apply(const TMap<int32, int32>& Want);
	void End();
	void Replay(const TMap<int32, int32>& Want, const FString& What);   // (a change made in one go - undo, as saved ...: a stroke of its own)
	bool Shapeable() const;
	FString Describe(EOTGGroundTool T) const;
	TWeakObjectPtr<AOTGRuntimeCourse> Course;
	FOTGGroundBrush Brush;
	bool bStroking = false;
	FStroke Stroke;
	double LastRedraw = 0, LastHover = 0;
	TArray<FStroke> UndoList, RedoList;
	bool bPicking = false;           // (the next click picks up the ground's height for Set height)
	bool bRampFirst = false;         // (the ramp's first end clicked, the second still to come)
	FVector2D RampA = FVector2D::ZeroVector;
	bool bHover = false;
	FVector2D HoverXZ = FVector2D::ZeroVector;
	bool bHoverAlt = false;
	TSharedPtr<SBox> Body;
	FString Status;
	int32 Clamped = 0;               // (samples the stroke couldn't take further: the top or bottom of the course's height range)
};
