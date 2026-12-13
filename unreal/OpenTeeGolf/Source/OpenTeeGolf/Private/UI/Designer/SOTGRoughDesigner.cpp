// See SOTGRoughDesigner.h.

#include "UI/Designer/SOTGRoughDesigner.h"

#include "UI/OTGUi.h"
#include "World/OTGRuntimeCourse.h"
#include "Course/OTGCourseData.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

namespace
{
	constexpr double RadiusLo = 1, RadiusHi = 25;      // (metres from the middle: 2 to 50 m across)
	constexpr double RedrawEvery = 0.1;                // (s: the native mask drawn again while the brush is held)
	const TArray<FString> ToolKeys = { TEXT("add"), TEXT("remove") };
	const TArray<FString> OverKeys = { TEXT("rough"), TEXT("cut") };
}

void SOTGRoughDesigner::Construct(const FArguments&)
{
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(520).MaxDesiredHeight(780)];
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		// (the button let go somewhere the round doesn't see - over a panel, or the designer closed: the stroke ends)
		if (bStroking && FPlatformTime::Seconds() - LastHover > 0.3) End();
		if (!Course.IsValid() || !GetVisibility().IsVisible()) return EActiveTimerReturnType::Continue;
		if (bHover && FPlatformTime::Seconds() - LastHover < 0.3) Course->MarkRing(HoverXZ, RadiusM, bHoverAlt != bErase);
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGRoughDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	if (bStroking) End();
	if (Course.Get() != InCourse) { UndoList.Reset(); RedoList.Reset(); }
	Course = InCourse;
	Status.Empty();
	Rebuild();
}

bool SOTGRoughDesigner::Paintable() const
{
	const UOTGCourseData* D = Course.IsValid() ? Course->CourseData() : nullptr;
	return D && !D->ExportDir.IsEmpty() && D->SurfaceW > 0 && D->SurfaceH > 0 && D->Surfaces.Num() == D->SurfaceW * D->SurfaceH;
}

FBox2D SOTGRoughDesigner::CellsBox(const TMap<int32, uint8>& Cells) const
{
	FBox2D B(ForceInit);
	const UOTGCourseData* D = Course.IsValid() ? Course->CourseData() : nullptr;
	if (!D || D->SurfaceW <= 0) return B;
	for (const auto& P : Cells)
	{
		const int32 i = P.Key % D->SurfaceW, j = P.Key / D->SurfaceW;
		const FVector2D Lo(D->SurfaceMinX + i * D->SurfaceRes, D->SurfaceMaxZ - (j + 1) * D->SurfaceRes);
		B += Lo;
		B += Lo + FVector2D(D->SurfaceRes, D->SurfaceRes);
	}
	return B;
}

// ------------------------------------------------------------------ strokes

void SOTGRoughDesigner::Begin()
{
	bStroking = true;
	Stroke = FStroke();
	Pending = FBox2D(ForceInit);
	LastRedraw = FPlatformTime::Seconds();
}

void SOTGRoughDesigner::Apply(const TMap<int32, uint8>& Want)
{
	if (!Course.IsValid() || !Want.Num()) return;
	UOTGCourseData* D = Course->CourseData();
	if (!D->PaintSurfaces(Want, &Stroke.Before)) return;
	for (const auto& P : Want) Stroke.After.Add(P.Key, P.Value);
	const FBox2D B = CellsBox(Want);
	Stroke.Box += B;
	Pending += B;
	if (OnChanged) OnChanged(false);
	if (FPlatformTime::Seconds() - LastRedraw >= RedrawEvery)
	{
		LastRedraw = FPlatformTime::Seconds();
		Course->RoughPainted(Pending, false);
		Pending = FBox2D(ForceInit);
	}
}

void SOTGRoughDesigner::End()
{
	if (!bStroking) return;
	bStroking = false;
	// (cells the stroke changed and changed back: none)
	for (auto It = Stroke.After.CreateIterator(); It; ++It)
		if (const uint8* B = Stroke.Before.Find(It.Key()); B && *B == It.Value()) { Stroke.Before.Remove(It.Key()); It.RemoveCurrent(); }
	if (!Course.IsValid()) return;
	Course->RoughPainted(Pending, true);
	Pending = FBox2D(ForceInit);
	if (!Stroke.After.Num()) return;
	if (OnChanged) OnChanged(true);
	const UOTGCourseData* D = Course->CourseData();
	Status = FString::Printf(TEXT("%s %.0f sq m (not saved yet)"), bErase ? TEXT("Deep rough taken away:") : TEXT("Deep rough added:"), Stroke.After.Num() * D->SurfaceRes * D->SurfaceRes);
	UndoList.Add(MoveTemp(Stroke));
	if (UndoList.Num() > 100) UndoList.RemoveAt(0);
	RedoList.Reset();
	Stroke = FStroke();
	Rebuild();
}

void SOTGRoughDesigner::Replay(const TMap<int32, uint8>& Want, const FString& What)
{
	if (!Course.IsValid() || !Want.Num()) return;
	if (bStroking) End();
	Begin();
	Apply(Want);
	const int32 Count = Stroke.After.Num();
	End();
	const UOTGCourseData* D = Course->CourseData();
	Status = FString::Printf(TEXT("%s: %.0f sq m"), *What, Count * D->SurfaceRes * D->SurfaceRes);
	Rebuild();
}

void SOTGRoughDesigner::Undo()
{
	if (bStroking) End();
	if (!UndoList.Num() || !Course.IsValid()) return;
	FStroke S = UndoList.Pop();
	TArray<FStroke> KeepRedo = MoveTemp(RedoList);
	const int32 Was = UndoList.Num();
	Replay(S.Before, TEXT("Undone"));
	if (UndoList.Num() > Was) UndoList.Pop();   // (the undo isn't itself one to undo...)
	RedoList = MoveTemp(KeepRedo);
	RedoList.Add(MoveTemp(S));                  // (...but the stroke can be done again)
	Rebuild();
}

void SOTGRoughDesigner::Redo()
{
	if (bStroking) End();
	if (!RedoList.Num() || !Course.IsValid()) return;
	FStroke S = RedoList.Pop();
	TArray<FStroke> KeepRedo = MoveTemp(RedoList);
	Replay(S.After, TEXT("Done again"));
	RedoList = MoveTemp(KeepRedo);
	Rebuild();
}

// ------------------------------------------------------------------ the mouse

bool SOTGRoughDesigner::WorldClick(const FVector&, const FVector&)
{
	return true;   // (the brush: Hover does its work)
}

void SOTGRoughDesigner::Hover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float)
{
	LastHover = FPlatformTime::Seconds();
	if (!Paintable()) { bHover = false; return; }
	FVector W;
	bHover = Course->GroundAlong(Origin, Dir, HoverXZ, W);
	bHoverAlt = bShift;
	if (!bDown || !bHover)
	{
		if (bStroking && !bDown) End();
		return;
	}
	if (!bStroking) Begin();
	TMap<int32, uint8> Want;
	otg::rough::Paint(*Course->CourseData(), HoverXZ.X, HoverXZ.Y, RadiusM, bErase != bShift, Over, Want);
	Apply(Want);
}

void SOTGRoughDesigner::Wheel(int32 Dir, bool)
{
	RadiusM = FMath::Clamp(RadiusM * FMath::Pow(1.15, Dir), RadiusLo, RadiusHi);
}

// ------------------------------------------------------------------ testing

void SOTGRoughDesigner::PaintAt(double X, double Z, double SizeM, bool bInErase)
{
	if (!Paintable()) return;
	const bool bWas = bErase;
	bErase = bInErase;
	Begin();
	TMap<int32, uint8> Want;
	otg::rough::Paint(*Course->CourseData(), X, Z, FMath::Clamp(SizeM / 2, RadiusLo, RadiusHi), bErase, Over, Want);
	Apply(Want);
	End();
	bErase = bWas;
	Rebuild();
}

bool SOTGRoughDesigner::Save(FString* Where)
{
	if (bStroking) End();
	const bool bOk = Course.IsValid() && Course->SaveRoughEdits(Where);
	if (bOk) { Status = TEXT("Saved: the course has this deep rough from now on"); Rebuild(); }
	return bOk;
}

// ------------------------------------------------------------------ the panel

void SOTGRoughDesigner::Rebuild()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Deep rough"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("seen at once  ·  R: close"), 12, Soft)]
	];
	if (!Paintable())
	{
		V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(480).Text(FText::FromString(
			Course.IsValid() ? TEXT("This course's deep rough can't be painted here (the putt-putt, or a course from a course pack).") : TEXT("No course to paint (still loading?)")))];
		Body->SetContent(Box(V, FMargin(14, 10), Solid));
		return;
	}
	const UOTGCourseData* D = Course->CourseData();
	auto Row = [&](const FString& Label, const TSharedRef<SWidget>& W) {
		V->AddSlot().AutoHeight().Padding(18, 3, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(100)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W]
		];
	};

	V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(TEXT("Brush"), 15, Gold, "Bold")];
	Row(TEXT("Tool"), SNew(SBox).WidthOverride(260).HAlign(HAlign_Left)[Dropdown(ToolKeys, bErase ? ToolKeys[1] : ToolKeys[0],
		[](const FString& K) { return K == TEXT("add") ? FString(TEXT("Add deep rough")) : FString(TEXT("Remove deep rough")); },
		[this](const FString& K) { bErase = K == TEXT("remove"); Rebuild(); })]);
	Row(TEXT("Paints over"), SNew(SBox).WidthOverride(260).HAlign(HAlign_Left)[Dropdown(OverKeys, OverKeys[int32(Over)],
		[](const FString& K) { return K == TEXT("rough") ? FString(TEXT("The rough")) : FString(TEXT("The rough and the first cut")); },
		[this](const FString& K) { Over = K == TEXT("cut") ? EOTGRoughOver::RoughAndCut : EOTGRoughOver::Rough; Rebuild(); })]);
	Row(TEXT("Size"),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SNew(SSlider)
			.Value_Lambda([this]() { return float((RadiusM - RadiusLo) / (RadiusHi - RadiusLo)); })
			.OnValueChanged_Lambda([this](float F) { RadiusM = FMath::RoundToDouble((RadiusLo + (RadiusHi - RadiusLo) * F) * 2) / 2; })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
		[
			SNew(SBox).WidthOverride(92)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%.0f m across"), RadiusM * 2)); })]
		]);
	V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(460).Text(FText::FromString(bErase
		? TEXT("Hold the left mouse button on the course to take the deep rough and tall grass under the ring back to rough (deep rough you painted goes back to what it was). Shift: add it instead.")
		: TEXT("Hold the left mouse button on the course to grow deep rough under the ring - long grass on the ground, and a deep rough lie for the ball. Greens, fairways, tees, bunkers, paths and water stay as they are. Shift: remove it instead.")))];
	V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(460).Text(FText::FromString(
		TEXT("Mouse wheel: size  ·  Ctrl+Z: undo  ·  Ctrl+Y: do again. Fly with F (W A S D, right mouse to look) to see it from any side.")))];

	// undo, save
	V->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(FString::Printf(TEXT("Undo (%d)"), UndoList.Num()), [this]() { Undo(); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(FString::Printf(TEXT("Do again (%d)"), RedoList.Num()), [this]() { Redo(); }, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Save for this course"), [this]() {
			FString Where;
			if (!Save(&Where)) { Status = FString(TEXT("Couldn't save ")) + Where; Rebuild(); }
		}, 13, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("As saved"), [this]() {
			if (!Course.IsValid()) return;
			const UOTGCourseData* Dd = Course->CourseData();
			Replay(Dd->RoughTo(Dd->RoughEditsSaved), TEXT("As saved"));
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("As the course was"), [this]() {
			if (!Course.IsValid()) return;
			Replay(Course->CourseData()->RoughTo(FOTGRoughEdits()), TEXT("As the course was"));
		}, 12)]
	];
	{
		int32 Added = 0, Taken = 0;
		for (const auto& P : D->RoughEdits.Cells) (otg::rough::IsDeep(P.Value) ? Added : Taken)++;
		const bool bUnsaved = D->RoughTo(D->RoughEditsSaved).Num() > 0;
		const double A = D->SurfaceRes * D->SurfaceRes;
		const FString Now = Added || Taken
			? FString::Printf(TEXT("%.0f sq m of deep rough added, %.0f sq m taken away%s"), Added * A, Taken * A, bUnsaved ? TEXT(", not all saved") : TEXT(""))
			: FString(bUnsaved ? TEXT("The deep rough as the course had it (not saved yet)") : TEXT("The deep rough as the course had it"));
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(480).Text(FText::FromString(
			Status.IsEmpty() ? Now : Status + TEXT("  ·  ") + Now))];
	}
	Body->SetContent(Box(V, FMargin(14, 10), Solid));
}
