// The course's designers, opened in a round over the course itself, every change seen at once: the
// grass (SOTGGrassDesigner.h), the trees, the rocks and the bushes (SOTGTreeDesigner.h, a tab each), the
// bridges (SOTGBridgeDesigner.h), the ground's shape (SOTGGroundDesigner.h), the deep rough
// (SOTGRoughDesigner.h), the water - its plants and looks (SOTGWaterDesigner.h) -, the buildings, fences,
// roads and train tracks the player puts up (SOTGStructureDesigner.h) and each hole's
// flyover (made by the round: FOTGRoundFlyover), on tabs (R).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "UI/Designer/SOTGGrassDesigner.h"
#include "UI/Designer/SOTGTreeDesigner.h"
#include "UI/Designer/SOTGBridgeDesigner.h"
#include "UI/Designer/SOTGGroundDesigner.h"
#include "UI/Designer/SOTGRoughDesigner.h"
#include "UI/Designer/SOTGWaterDesigner.h"
#include "UI/Designer/SOTGStructureDesigner.h"

class AOTGRuntimeCourse;
class SBox;

// Both, on tabs (R)
class SOTGCourseDesigner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGCourseDesigner) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open(AOTGRuntimeCourse* InCourse);
	void Closed();   // (the ground's bare view, if on, off: the plants back)
	// (the trees', rocks' or bushes' tab showing - the trees' if none is - and all three)
	TSharedPtr<SOTGTreeDesigner> Trees() const { return Current == 2 ? RockPanel : Current == 3 ? BushPanel : TreePanel; }
	TArray<TSharedPtr<SOTGTreeDesigner>> TreeTabs() const { return { TreePanel, RockPanel, BushPanel }; }
	TSharedPtr<SOTGGrassDesigner> GrassTab() const { return GrassPanel; }
	TSharedPtr<SOTGBridgeDesigner> BridgeTab() const { return BridgePanel; }
	TSharedPtr<SOTGGroundDesigner> GroundTab() const { return GroundPanel; }
	TSharedPtr<SOTGRoughDesigner> RoughTab() const { return RoughPanel; }
	bool IsGroundShown() const { return Current == 5 && GroundPanel.IsValid(); }
	bool IsRoughShown() const { return Current == 6 && RoughPanel.IsValid(); }
	TSharedPtr<SOTGWaterDesigner> WaterTab() const { return WaterPanel; }
	TSharedPtr<SOTGStructureDesigner> StructureTab() const { return StructurePanel; }
	bool IsStructuresShown() const { return Current == 9 && StructurePanel.IsValid(); }
	bool HasUndo() const { return IsBrushShown() || IsStructuresShown(); }   // (Ctrl+Z is this tab's)
	bool IsWaterShown() const { return Current == 7 && WaterPanel.IsValid(); }
	// (a brush tab showing - the ground's or the deep rough's: the round sends it the mouse each frame,
	// the wheel and undo; false: none showing)
	bool IsBrushShown() const { return IsGroundShown() || IsRoughShown() || IsWaterShown(); }
	void BrushHover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt)
	{
		if (IsGroundShown()) GroundPanel->Hover(Origin, Dir, bDown, bShift, Dt);
		else if (IsRoughShown()) RoughPanel->Hover(Origin, Dir, bDown, bShift, Dt);
		else if (IsWaterShown()) WaterPanel->Hover(Origin, Dir, bDown, bShift, Dt);
	}
	void BrushWheel(int32 Dir, bool bCtrl)
	{
		if (IsGroundShown()) GroundPanel->Wheel(Dir, bCtrl);
		else if (IsRoughShown()) RoughPanel->Wheel(Dir, bCtrl);
		else if (IsWaterShown()) WaterPanel->Wheel(Dir, bCtrl);
	}
	void BrushUndo(bool bRedo)
	{
		if (IsGroundShown()) { if (bRedo) GroundPanel->Redo(); else GroundPanel->Undo(); }
		else if (IsRoughShown()) { if (bRedo) RoughPanel->Redo(); else RoughPanel->Undo(); }
		else if (IsWaterShown()) { if (bRedo) WaterPanel->Redo(); else WaterPanel->Undo(); }
		else if (IsStructuresShown()) { if (bRedo) StructurePanel->Redo(); else StructurePanel->Undo(); }
	}
	// (a click on the course: the trees', the bridges' or the ground's tab's to use, when it's showing)
	bool WorldClick(const FVector& Origin, const FVector& Dir, bool bGround, const FVector& Ground)
	{
		if (Current == 5) return GroundPanel.IsValid() && GroundPanel->WorldClick(Origin, Dir);
		if (Current == 6) return RoughPanel.IsValid() && RoughPanel->WorldClick(Origin, Dir);
		if (Current == 7) return WaterPanel.IsValid() && WaterPanel->WorldClick(Origin, Dir);
		if (Current == 9) return StructurePanel.IsValid() && StructurePanel->WorldClick(Origin, Dir, bGround, Ground);
		if (Current == 4) return BridgePanel.IsValid() && BridgePanel->WorldClick(Origin, Dir, bGround, Ground);
		return Current >= 1 && Current <= 3 && Trees().IsValid() && Trees()->WorldClick(Origin, Dir, bGround, Ground);
	}
	void ShowTab(int32 Tab);   // 0 the grass, 1 the trees, 2 the rocks, 3 the bushes, 4 the bridges, 5 the ground, 6 the deep rough, 7 the water, 8 the flyover, 9 the structures
	// The Flyover tab's content: made by the round (FOTGRoundFlyover - the hole and the camera are its),
	// each time the tab's shown
	TFunction<TSharedRef<SWidget>()> MakeFlyover;

private:
	TSharedPtr<SOTGGrassDesigner> GrassPanel;
	TSharedPtr<SOTGTreeDesigner> TreePanel, RockPanel, BushPanel;
	TWeakObjectPtr<AOTGRuntimeCourse> Course;
	TSharedPtr<SOTGBridgeDesigner> BridgePanel;
	TSharedPtr<SOTGGroundDesigner> GroundPanel;
	TSharedPtr<SOTGRoughDesigner> RoughPanel;
	TSharedPtr<SOTGWaterDesigner> WaterPanel;
	TSharedPtr<SOTGStructureDesigner> StructurePanel;
	TSharedPtr<class SWidgetSwitcher> Switch;
	TSharedPtr<SBox> TabRow, FlyoverBox;
	int32 Current = 0;
};
