// See SOTGCourseDesigner.h.

#include "UI/Designer/SOTGCourseDesigner.h"

#include "UI/OTGUi.h"
#include "World/OTGRuntimeCourse.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"

using namespace otg::ui;

#include "UI/Designer/SOTGDesignerShared.h"

// ------------------------------------------------------------------ both, on tabs

void SOTGCourseDesigner::Construct(const FArguments&)
{
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[SAssignNew(TabRow, SBox)]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(Switch, SWidgetSwitcher)
			+ SWidgetSwitcher::Slot()[SAssignNew(GrassPanel, SOTGGrassDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(TreePanel, SOTGTreeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(RockPanel, SOTGTreeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(BushPanel, SOTGTreeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(BridgePanel, SOTGBridgeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(GroundPanel, SOTGGroundDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(RoughPanel, SOTGRoughDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(WaterPanel, SOTGWaterDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(FlyoverBox, SBox)]
			+ SWidgetSwitcher::Slot()[SAssignNew(StructurePanel, SOTGStructureDesigner)]
		]
	];
	RockPanel->SetMode(SOTGTreeDesigner::ModeRocks);
	BushPanel->SetMode(SOTGTreeDesigner::ModeBushes);
	ShowTab(0);
}

void SOTGCourseDesigner::ShowTab(int32 Tab)
{
	Current = FMath::Clamp(Tab, 0, 9);
	if (Current == 8 && MakeFlyover) FlyoverBox->SetContent(MakeFlyover());
	Switch->SetActiveWidgetIndex(Current);
	if (Current != 5) Closed();   // (bare ground only while shaping it)
	// (the trees', rocks' and bushes' tabs each keep their own copy of the course's tree design: the one
	// shown takes it afresh, with what the others changed)
	if (Current >= 1 && Current <= 3 && Course.IsValid() && Trees().IsValid()) Trees()->Open(Course.Get());
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const TCHAR* Names[] = { TEXT("Grass"), TEXT("Trees"), TEXT("Rocks"), TEXT("Bushes"), TEXT("Bridges"), TEXT("Ground"), TEXT("Deep rough"), TEXT("Water"), TEXT("Flyover"), TEXT("Structures") };
	for (int32 t : { 0, 1, 2, 3, 4, 9, 5, 6, 7, 8 })
		Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Button(Names[t], [this, t]() { ShowTab(t); }, 13, Current == t)];
	TabRow->SetContent(Row);
}

void SOTGCourseDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	Course = InCourse;
	GrassPanel->Open(InCourse);
	TreePanel->Open(InCourse);
	RockPanel->Open(InCourse);
	BushPanel->Open(InCourse);
	BridgePanel->Open(InCourse);
	GroundPanel->Open(InCourse);
	RoughPanel->Open(InCourse);
	WaterPanel->Open(InCourse);
	StructurePanel->Open(InCourse);
	ShowTab(Current);
}

void SOTGCourseDesigner::Closed()
{
	if (Course.IsValid() && Course->IsBareGround()) { Course->SetBareGround(false); if (GroundPanel.IsValid()) GroundPanel->Open(Course.Get()); }
}
