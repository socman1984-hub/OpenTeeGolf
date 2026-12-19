// See SOTGGroundDesigner.h.

#include "UI/Designer/SOTGGroundDesigner.h"

#include "UI/OTGUi.h"
#include "World/OTGRuntimeCourse.h"
#include "Course/OTGCourseData.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

namespace
{
	constexpr double RadiusLo = 1, RadiusHi = 20;       // (metres from the middle: 2 to 40 m across)
	constexpr double MoundLo = 0.1, MoundHi = 5;
	constexpr double RedrawEvery = 0.1;                 // (s: the tiles drawn again while a brush is held)
	const TArray<FString> OnlyKeys = { FString(), TEXT("green"), TEXT("fringe"), TEXT("fairway"), TEXT("tee"), TEXT("bunker"), TEXT("rough"), TEXT("offgreen") };
	FString OnlyLabel(const FString& K)
	{
		if (K.IsEmpty()) return TEXT("Anywhere");
		if (K == TEXT("green")) return TEXT("Greens");
		if (K == TEXT("fringe")) return TEXT("Fringes");
		if (K == TEXT("fairway")) return TEXT("Fairways");
		if (K == TEXT("tee")) return TEXT("Tee boxes");
		if (K == TEXT("bunker")) return TEXT("Bunkers");
		if (K == TEXT("rough")) return TEXT("Rough and long grass");
		if (K == TEXT("offgreen")) return TEXT("Anywhere but greens and fringes");
		return K;
	}
}

void SOTGGroundDesigner::Construct(const FArguments&)
{
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(520).MaxDesiredHeight(780)];
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		// (the button let go somewhere the round doesn't see - over a panel, or the designer closed: the stroke ends)
		if (bStroking && FPlatformTime::Seconds() - LastHover > 0.3) End();
		if (!Course.IsValid() || !GetVisibility().IsVisible()) return EActiveTimerReturnType::Continue;
		if (bHover && FPlatformTime::Seconds() - LastHover < 0.3)
		{
			const bool bStamp = Brush.IsStamp() || bPicking;
			Course->MarkRing(HoverXZ, bPicking ? 0.6 : Brush.RadiusM, bHoverAlt && !bStamp);
		}
		if (bRampFirst)
		{
			const UOTGCourseData* D = Course->CourseData();
			if (D) Course->MarkPoints({ D->CourseToWorld(FVector(RampA.X, D->GroundAt(RampA.X, RampA.Y), RampA.Y)) });
		}
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGGroundDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	if (bStroking) End();
	if (Course.Get() != InCourse) { UndoList.Reset(); RedoList.Reset(); }
	Course = InCourse;
	bPicking = false;
	bRampFirst = false;
	Status.Empty();
	if (const UOTGCourseData* D = InCourse ? InCourse->CourseData() : nullptr)
		if (Brush.TargetM == 0) Brush.TargetM = D->HeightBase + D->HeightRange / 2;
	Rebuild();
}

bool SOTGGroundDesigner::Shapeable() const
{
	const UOTGCourseData* D = Course.IsValid() ? Course->CourseData() : nullptr;
	return D && !D->ExportDir.IsEmpty() && D->HeightSamples > 1 && D->Heights.Num() == D->HeightSamples * D->HeightSamples;
}

void SOTGGroundDesigner::SetTool(EOTGGroundTool T)
{
	if (bStroking) End();
	Brush.Tool = T;
	bPicking = false;
	bRampFirst = false;
	Rebuild();
}

// ------------------------------------------------------------------ strokes

void SOTGGroundDesigner::Begin(const FVector2D& At)
{
	bStroking = true;
	Stroke = FStroke();
	Clamped = 0;
	LastRedraw = FPlatformTime::Seconds();
	// (flatten: to the height where the stroke started)
	if (Brush.Tool == EOTGGroundTool::Flatten)
		if (const UOTGCourseData* D = Course->CourseData()) Brush.TargetM = D->GroundAt(At.X, At.Y);
}

void SOTGGroundDesigner::Apply(const TMap<int32, int32>& Want)
{
	if (!Course.IsValid() || !Want.Num()) return;
	TMap<int32, int32> Now;
	const int32 Changed = Course->ShapeGround(Want, Now);
	Clamped += FMath::Max(0, Want.Num() - Changed);
	if (!Now.Num()) return;
	const UOTGCourseData* D = Course->CourseData();
	const int32 N = D->HeightSamples;
	for (const auto& P : Now)
	{
		int32& A = Stroke.Units.FindOrAdd(P.Key);
		A += P.Value;
		Stroke.Box += FVector2D(D->HeightX0 + (P.Key % N) * D->MetresPerSample, D->HeightZ1 - (P.Key / N) * D->MetresPerSample);
	}
	if (OnChanged) OnChanged(Now, false);
	if (FPlatformTime::Seconds() - LastRedraw >= RedrawEvery)
	{
		LastRedraw = FPlatformTime::Seconds();
		Course->RedrawShapedGround();
	}
}

void SOTGGroundDesigner::End()
{
	if (!bStroking) return;
	bStroking = false;
	for (auto It = Stroke.Units.CreateIterator(); It; ++It) if (!It.Value()) It.RemoveCurrent();
	if (!Course.IsValid()) return;
	Course->RedrawShapedGround();
	if (!Stroke.Units.Num()) { if (Clamped) { Status = TEXT("As far as this course's ground goes: its heights stop 5 m over its highest point and under its lowest"); Rebuild(); } return; }
	Course->GroundShapeDone(Stroke.Box);
	if (OnChanged) OnChanged(Stroke.Units, true);
	UndoList.Add(MoveTemp(Stroke));
	if (UndoList.Num() > 100) UndoList.RemoveAt(0);
	RedoList.Reset();
	Status = Clamped > 0 ? FString(TEXT("Shaped - some as far as this course's heights go (not saved yet)")) : FString(TEXT("Shaped (not saved yet)"));
	Stroke = FStroke();
	Rebuild();
}

void SOTGGroundDesigner::Replay(const TMap<int32, int32>& Want, const FString& What)
{
	if (!Course.IsValid() || !Want.Num()) return;
	if (bStroking) End();
	Begin(FVector2D::ZeroVector);
	Apply(Want);
	const int32 Count = Stroke.Units.Num();
	End();
	const UOTGCourseData* D = Course->CourseData();
	Status = FString::Printf(TEXT("%s: %.0f sq m of ground"), *What, Count * D->MetresPerSample * D->MetresPerSample);
}

void SOTGGroundDesigner::Undo()
{
	if (bStroking) End();
	if (!UndoList.Num() || !Course.IsValid()) return;
	FStroke S = UndoList.Pop();
	TMap<int32, int32> Back;
	for (const auto& P : S.Units) Back.Add(P.Key, -P.Value);
	TArray<FStroke> KeepRedo = MoveTemp(RedoList);
	const int32 Was = UndoList.Num();
	Replay(Back, TEXT("Undone"));
	if (UndoList.Num() > Was) UndoList.Pop();   // (the undo isn't itself one to undo...)
	RedoList = MoveTemp(KeepRedo);
	RedoList.Add(MoveTemp(S));  // (...but the stroke can be done again)
	Rebuild();
}

void SOTGGroundDesigner::Redo()
{
	if (bStroking) End();
	if (!RedoList.Num() || !Course.IsValid()) return;
	FStroke S = RedoList.Pop();
	TArray<FStroke> KeepRedo = MoveTemp(RedoList);
	Replay(S.Units, TEXT("Done again"));
	RedoList = MoveTemp(KeepRedo);
	Rebuild();
}

// ------------------------------------------------------------------ the mouse

bool SOTGGroundDesigner::WorldClick(const FVector& Origin, const FVector& Dir)
{
	if (!Shapeable()) return true;
	FVector2D XZ;
	FVector W;
	if (!Course->GroundAlong(Origin, Dir, XZ, W)) return true;
	const UOTGCourseData* D = Course->CourseData();
	if (bPicking)
	{
		Brush.TargetM = D->GroundAt(XZ.X, XZ.Y);
		bPicking = false;
		Status = FString::Printf(TEXT("Height picked up: %.2f m"), Brush.TargetM);
		Rebuild();
		return true;
	}
	if (Brush.Tool == EOTGGroundTool::Mound || Brush.Tool == EOTGGroundTool::Hollow) { StampAt(XZ.X, XZ.Y); return true; }
	if (Brush.Tool == EOTGGroundTool::Ramp)
	{
		if (!bRampFirst) { bRampFirst = true; RampA = XZ; Rebuild(); }
		else RampAt(RampA.X, RampA.Y, XZ.X, XZ.Y);
		return true;
	}
	return true;   // (the held brushes: Hover does their work)
}

void SOTGGroundDesigner::Hover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt)
{
	LastHover = FPlatformTime::Seconds();
	if (!Shapeable()) { bHover = false; return; }
	FVector W;
	bHover = Course->GroundAlong(Origin, Dir, HoverXZ, W);
	bHoverAlt = bShift;
	const bool bHeld = !Brush.IsStamp() && !bPicking;
	if (!bDown || !bHover || !bHeld)
	{
		if (bStroking && !bDown) End();
		return;
	}
	if (!bStroking) Begin(HoverXZ);
	TMap<int32, int32> Want;
	otg::ground::Shape(*Course->CourseData(), Brush, HoverXZ.X, HoverXZ.Y, FMath::Min(Dt, 0.1f), bShift, Want);
	Apply(Want);
}

void SOTGGroundDesigner::Wheel(int32 Dir, bool bCtrl)
{
	if (bCtrl) Brush.Strength = FMath::Clamp(FMath::RoundToFloat((Brush.Strength + 0.05f * Dir) * 20.f) / 20.f, 0.05f, 1.f);
	else Brush.RadiusM = FMath::Clamp(Brush.RadiusM * FMath::Pow(1.15, Dir), RadiusLo, RadiusHi);
}

// ------------------------------------------------------------------ testing

void SOTGGroundDesigner::SetToolKey(const FString& Key)
{
	EOTGGroundTool T;
	if (FOTGGroundBrush::ToolFromKey(Key, T)) SetTool(T);
}

void SOTGGroundDesigner::SetBrush(const FString& Field, const FString& Value)
{
	const double V = FCString::Atod(*Value);
	if (Field == TEXT("size")) Brush.RadiusM = FMath::Clamp(V / 2, RadiusLo, RadiusHi);
	else if (Field == TEXT("strength")) Brush.Strength = FMath::Clamp(float(V), 0.05f, 1.f);
	else if (Field == TEXT("edge")) Brush.Falloff = FMath::Clamp(float(V), 0.f, 1.f);
	else if (Field == TEXT("height")) Brush.TargetM = V;
	else if (Field == TEXT("mound")) Brush.MoundM = FMath::Clamp(V, MoundLo, MoundHi);
	else if (Field == TEXT("only")) Brush.OnlyOn = Value == TEXT("any") ? FString() : Value;
	else if (Field == TEXT("protect")) Brush.bProtectGreens = V != 0;
	Rebuild();
}

void SOTGGroundDesigner::HoldAt(double X, double Z, double Seconds, bool bInvert)
{
	if (!Shapeable() || Brush.IsStamp()) return;
	Begin(FVector2D(X, Z));
	for (double T = 0; T < Seconds; T += 1.0 / 60)
	{
		TMap<int32, int32> Want;
		otg::ground::Shape(*Course->CourseData(), Brush, X, Z, 1.0 / 60, bInvert, Want);
		Apply(Want);
	}
	End();
}

void SOTGGroundDesigner::StampAt(double X, double Z)
{
	if (!Shapeable()) return;
	TMap<int32, int32> Want;
	FOTGGroundBrush B = Brush;
	if (B.Tool != EOTGGroundTool::Hollow) B.Tool = EOTGGroundTool::Mound;
	otg::ground::Stamp(*Course->CourseData(), B, X, Z, Want);
	Begin(FVector2D(X, Z));
	Apply(Want);
	End();
}

void SOTGGroundDesigner::RampAt(double AX, double AZ, double BX, double BZ)
{
	bRampFirst = false;
	if (!Shapeable()) return;
	TMap<int32, int32> Want;
	otg::ground::Ramp(*Course->CourseData(), Brush, FVector2D(AX, AZ), FVector2D(BX, BZ), Want);
	Begin(FVector2D(AX, AZ));
	Apply(Want);
	End();
	if (!Want.Num()) { Status = TEXT("The ramp's ends are too close together"); Rebuild(); }
}

bool SOTGGroundDesigner::Save(FString* Where)
{
	if (bStroking) End();
	return Course.IsValid() && Course->SaveGroundEdits(Where);
}

// ------------------------------------------------------------------ the panel

FString SOTGGroundDesigner::Describe(EOTGGroundTool T) const
{
	switch (T)
	{
	case EOTGGroundTool::Raise: return TEXT("Hold the left mouse button on the course to build the ground up under the ring - the longer, the higher. Shift: lower it.");
	case EOTGGroundTool::Lower: return TEXT("Hold the left mouse button on the course to dig the ground down under the ring. Shift: raise it.");
	case EOTGGroundTool::Smooth: return TEXT("Hold on bumps, steps and sharp edges to even them out. A bigger ring evens out bigger bumps.");
	case EOTGGroundTool::Flatten: return TEXT("Hold and move: the ground levels to its height where you pressed - a tee box, a flat on a green.");
	case EOTGGroundTool::SetHeight: return TEXT("Hold and move: the ground levels to the height below. Pick it up off the course, or slide it.");
	case EOTGGroundTool::Ramp: return bRampFirst ? TEXT("Now click where the ramp ends. It slopes evenly from the ground's height at one end to its height at the other, as wide as the ring.")
		: TEXT("Click where a ramp starts, then where it ends: an even slope between them - tiers on a green, a ramp up to a tee, a tilt across a fairway.");
	case EOTGGroundTool::Mound: return TEXT("Click to put a smooth mound as wide as the ring and as high as below. Click again on it to build it higher.");
	case EOTGGroundTool::Hollow: return TEXT("Click to press a smooth hollow as wide as the ring and as deep as below - a bunker's bowl, a swale.");
	case EOTGGroundTool::Roll: return TEXT("Hold to give flat ground gentle swells and dips, the more the longer you hold. Shift: the other way.");
	case EOTGGroundTool::PutBack: return TEXT("Hold to put the ground under the ring back as the course had it.");
	default: return FString();
	}
}

void SOTGGroundDesigner::Rebuild()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Ground"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("seen at once  ·  R: close"), 12, Soft)]
	];
	if (!Shapeable())
	{
		V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(480).Text(FText::FromString(
			Course.IsValid() ? TEXT("This course's ground can't be shaped here (the putt-putt, or a course from a course pack).") : TEXT("No course to shape (still loading?)")))];
		Body->SetContent(Box(V, FMargin(14, 10), Solid));
		return;
	}
	const UOTGCourseData* D = Course->CourseData();

	// the tools
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Text(TEXT("Tool"), 15, Gold, "Bold")];
	for (int32 Row = 0; Row < 2; Row++)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		for (int32 t = Row * 5; t < Row * 5 + 5 && t < int32(EOTGGroundTool::Count); t++)
		{
			const EOTGGroundTool T = EOTGGroundTool(t);
			H->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Button(FOTGGroundBrush::ToolName(T), [this, T]() { SetTool(T); }, 12, Brush.Tool == T)];
		}
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[H];
	}
	V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(460).Text(FText::FromString(
		bPicking ? FString(TEXT("Click on the course to pick up the ground's height there.")) : Describe(Brush.Tool)))];

	// the brush
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("Brush"), 15, Gold, "Bold")];
	auto Row = [&](const FString& Label, const TSharedRef<SWidget>& W) {
		V->AddSlot().AutoHeight().Padding(18, 3, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(100)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W]
		];
	};
	// (a slider: its value 0-1 from and to the brush, the number beside it)
	auto Slider = [&](const FString& Label, TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FString()> Show) {
		Row(Label,
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([Get]() { return Get(); })
				.OnValueChanged_Lambda([Set](float F) { Set(F); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(92)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([Show]() { return FText::FromString(Show()); })]
			]);
	};
	Slider(Brush.Tool == EOTGGroundTool::Ramp ? TEXT("Width") : TEXT("Size"),
		[this]() { return float((Brush.RadiusM - RadiusLo) / (RadiusHi - RadiusLo)); },
		[this](float F) { Brush.RadiusM = FMath::RoundToDouble((RadiusLo + (RadiusHi - RadiusLo) * F) * 2) / 2; },
		[this]() { return FString::Printf(TEXT("%.0f m across"), Brush.RadiusM * 2); });
	if (!Brush.IsStamp())
		Slider(TEXT("Strength"),
			[this]() { return Brush.Strength; },
			[this](float F) { Brush.Strength = FMath::Max(0.05f, FMath::RoundToFloat(F * 20.f) / 20.f); },
			[this]() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt32(Brush.Strength * 100)); });
	if (Brush.Tool != EOTGGroundTool::Mound && Brush.Tool != EOTGGroundTool::Hollow)
		Slider(TEXT("Edge"),
			[this]() { return Brush.Falloff; },
			[this](float F) { Brush.Falloff = FMath::RoundToFloat(F * 20.f) / 20.f; },
			[this]() { return Brush.Falloff < 0.1f ? FString(TEXT("hard")) : Brush.Falloff > 0.9f ? FString(TEXT("soft")) : FString::Printf(TEXT("%d%% soft"), FMath::RoundToInt32(Brush.Falloff * 100)); });
	if (Brush.Tool == EOTGGroundTool::Mound || Brush.Tool == EOTGGroundTool::Hollow)
		Slider(Brush.Tool == EOTGGroundTool::Mound ? TEXT("Height") : TEXT("Depth"),
			[this]() { return float((Brush.MoundM - MoundLo) / (MoundHi - MoundLo)); },
			[this](float F) { Brush.MoundM = FMath::RoundToDouble((MoundLo + (MoundHi - MoundLo) * F) * 10) / 10; },
			[this]() { return FString::Printf(TEXT("%.1f m"), Brush.MoundM); });
	if (Brush.Tool == EOTGGroundTool::SetHeight)
	{
		const double Lo = D->HeightBase, Hi = D->HeightBase + D->HeightRange;
		Slider(TEXT("Height"),
			[this, Lo, Hi]() { return float((Brush.TargetM - Lo) / (Hi - Lo)); },
			[this, Lo, Hi](float F) { Brush.TargetM = FMath::RoundToDouble((Lo + (Hi - Lo) * F) * 10) / 10; },
			[this]() { return FString::Printf(TEXT("%.1f m"), Brush.TargetM); });
		V->AddSlot().AutoHeight().Padding(118, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Pick it up off the course"), [this]() { bPicking = true; Rebuild(); }, 11, bPicking)]
		];
	}
	V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(460).Text(FText::FromString(
		TEXT("Mouse wheel: size  ·  Ctrl + wheel: strength  ·  Ctrl+Z: undo  ·  Ctrl+Y: do again. Fly with F (W A S D, right mouse to look) to see it from any side, or tick Overhead below to work on it from straight above.")))];

	// where it works
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("Where"), 15, Gold, "Bold")];
	Row(TEXT("Only on"), SNew(SBox).WidthOverride(260).HAlign(HAlign_Left)[Dropdown(OnlyKeys, Brush.OnlyOn,
		[](const FString& K) { return OnlyLabel(K); },
		[this](const FString& K) { Brush.OnlyOn = K; Rebuild(); })]);
	V->AddSlot().AutoHeight().Padding(118, 4, 0, 0)[Check(TEXT("Leave the greens as they are"), Brush.bProtectGreens, [this](bool b) { Brush.bProtectGreens = b; Rebuild(); })];

	// the land's shape alone
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("See"), 15, Gold, "Bold")];
	// (the tick box follows the camera: F or Esc end the overhead view too)
	V->AddSlot().AutoHeight().Padding(18, 0, 0, 4)
	[
		SNew(SCheckBox)
		.IsChecked_Lambda([this]() { return IsOverhead && IsOverhead() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([this](ECheckBoxState St) { if (OnOverhead) OnOverhead(St == ECheckBoxState::Checked); })
		[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ink).Text(FText::FromString(TEXT("Overhead: look straight down (W A S D slide across, Q / E lower and higher)")))]
	];
	V->AddSlot().AutoHeight().Padding(18, 0, 0, 0)[Check(TEXT("Bare ground: hide the grass, trees, bushes, rocks, cars and houses"), Course.IsValid() && Course->IsBareGround(),
		[this](bool b) { if (Course.IsValid()) Course->SetBareGround(b); Rebuild(); })];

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
			const bool bOk = Save(&Where);
			Status = bOk ? FString(TEXT("Saved: the course has this ground from now on")) : FString(TEXT("Couldn't save ")) + Where;
			Rebuild();
		}, 13, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("As saved"), [this]() {
			if (!Course.IsValid()) return;
			const UOTGCourseData* Dd = Course->CourseData();
			Replay(Dd->GroundEdits.To(Dd->GroundEditsSaved), TEXT("As saved"));
			Rebuild();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("As the course was"), [this]() {
			if (!Course.IsValid()) return;
			Replay(Course->CourseData()->GroundEdits.To(FOTGGroundEdits()), TEXT("As the course was"));
			Rebuild();
		}, 12)]
	];
	{
		const int32 N = D->GroundEdits.Units.Num();
		const double M2 = N * D->MetresPerSample * D->MetresPerSample;
		const bool bUnsaved = D->GroundEdits.To(D->GroundEditsSaved).Num() > 0;
		const FString Shaped = N ? FString::Printf(TEXT("%.0f sq m of this course shaped%s"), M2, bUnsaved ? TEXT(", not all saved") : TEXT(""))
			: FString(bUnsaved ? TEXT("The ground as the course had it (not saved yet)") : TEXT("The ground as the course had it"));
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(480).Text(FText::FromString(
			Status.IsEmpty() ? Shaped : Status + TEXT("  ·  ") + Shaped))];
	}
	Body->SetContent(Box(V, FMargin(14, 10), Solid));
}
