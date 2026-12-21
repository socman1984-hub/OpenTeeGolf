// See SOTGWaterDesigner.h.

#include "UI/Designer/SOTGWaterDesigner.h"

#include "UI/OTGUi.h"
#include "World/OTGRuntimeCourse.h"
#include "Course/OTGCourseData.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

namespace
{
	constexpr double RadiusLo = 1, RadiusHi = 15;   // (metres from the middle: 2 to 30 m across)
	constexpr double ShowEvery = 0.15;              // (s: the plants drawn again while the brush is held)
	const TArray<FString> ToolKeys = { TEXT("lilypads"), TEXT("cattails"), TEXT("reeds"), TEXT("remove") };
	const TArray<FString> DensityKeys = { TEXT("thick"), TEXT("medium"), TEXT("sparse") };
	FString ToolLabel(const FString& K)
	{
		if (K == TEXT("cattails")) return TEXT("Add cattails");
		if (K == TEXT("reeds")) return TEXT("Add reeds");
		if (K == TEXT("remove")) return TEXT("Take plants out");
		return TEXT("Add lily pads");
	}
	FString DensityLabel(const FString& K)
	{
		if (K == TEXT("thick")) return TEXT("Thick");
		if (K == TEXT("sparse")) return TEXT("Here and there");
		return TEXT("Medium");
	}
}

void SOTGWaterDesigner::Construct(const FArguments&)
{
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(520).MaxDesiredHeight(780)];
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		if (bStroking && FPlatformTime::Seconds() - LastHover > 0.3) End();
		if (!Course.IsValid() || !GetVisibility().IsVisible()) return EActiveTimerReturnType::Continue;
		if (Picked.Num()) Course->MarkPonds(Picked);
		if (bHover && FPlatformTime::Seconds() - LastHover < 0.3 && !bPicking)
		{
			// (adding a plant: the ring red where it can't grow - a lily pad off the water, a reed far from it)
			EOTGWaterPlant Kind;
			const bool bAdding = !bHoverAlt && FOTGWaterDesign::PlantFromKey(Tool, Kind);
			TWeakObjectPtr<AOTGRuntimeCourse> C = Course;
			Course->MarkRing(HoverXZ, RadiusM, bHoverAlt != (Tool == TEXT("remove")), bAdding
				? TFunction<bool(double, double)>([C, Kind](double X, double Z) { return C.IsValid() && C->CanGrowWaterPlant(Kind, X, Z); })
				: TFunction<bool(double, double)>());
		}
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGWaterDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	if (bStroking) End();
	if (Course.Get() != InCourse) { UndoList.Reset(); RedoList.Reset(); }
	Course = InCourse;
	Status.Empty();
	Rebuild();
}

bool SOTGWaterDesigner::Usable() const
{
	const UOTGCourseData* D = Course.IsValid() ? Course->CourseData() : nullptr;
	return D && !D->ExportDir.IsEmpty() && D->HeightSamples > 1;
}

double SOTGWaterDesigner::Spacing(EOTGWaterPlant K) const
{
	const double Base = K == EOTGWaterPlant::LilyPads ? 1.5 : 1.1;
	return Base * (Density == TEXT("thick") ? 0.7 : Density == TEXT("sparse") ? 2.0 : 1.0);
}

// ------------------------------------------------------------------ strokes

void SOTGWaterDesigner::Begin()
{
	bStroking = true;
	Before = Edit = Course->WaterDesign();
	LastShown = FPlatformTime::Seconds();
}

void SOTGWaterDesigner::Brush(const FVector2D& At, bool bRemove, float Dt)
{
	EOTGWaterPlant Kind;
	const bool bKind = FOTGWaterDesign::PlantFromKey(Tool, Kind);
	if (bRemove || !bKind)
	{
		// (taken out: every plant in the ring - or, Shift with a plant's tool, those of its kind)
		const int32 Was = Edit.Plants.Num();
		Edit.Plants.RemoveAll([&](const FOTGWaterPlant& P) { return FVector2D::Distance(FVector2D(P.X, P.Z), At) <= RadiusM && (!bKind || P.Kind == Kind); });
		if (Edit.Plants.Num() == Was) return;
	}
	else
	{
		// a few tries a frame at random spots in the ring, as many as fill it in about a second: kept
		// where the kind grows and none stands too near
		const double Sp = Spacing(Kind);
		const int32 Tries = FMath::Clamp(FMath::CeilToInt32(PI * RadiusM * RadiusM / (Sp * Sp) * Dt * 2.0), 1, 40);
		int32 Added = 0;
		for (int32 t = 0; t < Tries; t++)
		{
			const double A = Rand.FRandRange(0.f, 2 * PI), R = RadiusM * FMath::Sqrt(Rand.FRand());
			const FVector2D Q = At + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
			bool bFree = true;
			for (const FOTGWaterPlant& P : Edit.Plants)
				if (FVector2D::DistSquared(FVector2D(P.X, P.Z), Q) < FMath::Square(P.Kind == Kind ? Sp : FMath::Min(Sp, Spacing(P.Kind)) * 0.7)) { bFree = false; break; }
			if (!bFree || !Course->CanGrowWaterPlant(Kind, Q.X, Q.Y)) continue;
			FOTGWaterPlant P;
			P.Kind = Kind; P.X = float(Q.X); P.Z = float(Q.Y);
			P.Yaw = Rand.FRandRange(0.f, 360.f);
			P.Scale = Rand.FRandRange(0.8f, 1.25f);
			Edit.Plants.Add(P);
			Added++;
		}
		if (!Added) return;
	}
	if (FPlatformTime::Seconds() - LastShown >= ShowEvery)
	{
		LastShown = FPlatformTime::Seconds();
		Course->SetWaterDesign(Edit);
	}
}

void SOTGWaterDesigner::End()
{
	if (!bStroking) return;
	bStroking = false;
	if (!Course.IsValid()) return;
	Course->SetWaterDesign(Edit);
	if (Edit == Before) return;
	const int32 D = Edit.Plants.Num() - Before.Plants.Num();
	Status = D >= 0 ? FString::Printf(TEXT("%d plants put in (not saved yet)"), D) : FString::Printf(TEXT("%d plants taken out (not saved yet)"), -D);
	UndoList.Add(Before);
	if (UndoList.Num() > 100) UndoList.RemoveAt(0);
	RedoList.Reset();
	Rebuild();
}

void SOTGWaterDesigner::Change(const FOTGWaterDesign& Now)
{
	if (!Course.IsValid()) return;
	if (bStroking) End();
	if (Now == Course->WaterDesign()) return;
	UndoList.Add(Course->WaterDesign());
	RedoList.Reset();
	Course->SetWaterDesign(Now);
	Rebuild();
}

void SOTGWaterDesigner::Undo()
{
	if (bStroking) End();
	if (!UndoList.Num() || !Course.IsValid()) return;
	RedoList.Add(Course->WaterDesign());
	Course->SetWaterDesign(UndoList.Pop());
	Status = TEXT("Undone");
	Rebuild();
}

void SOTGWaterDesigner::Redo()
{
	if (bStroking) End();
	if (!RedoList.Num() || !Course.IsValid()) return;
	UndoList.Add(Course->WaterDesign());
	Course->SetWaterDesign(RedoList.Pop());
	Status = TEXT("Done again");
	Rebuild();
}

// ------------------------------------------------------------------ the mouse

bool SOTGWaterDesigner::WorldClick(const FVector&, const FVector&)
{
	return true;   // (the brush: Hover does its work)
}

void SOTGWaterDesigner::Hover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt)
{
	LastHover = FPlatformTime::Seconds();
	if (!Usable()) { bHover = false; return; }
	FVector W;
	bHover = Course->GroundAlong(Origin, Dir, HoverXZ, W);
	bHoverAlt = bShift;
	if (bPicking)
	{
		// (a click: the pond under it picked - on the press, once)
		if (bDown && !bPickHeld && bHover) PickAt(HoverXZ, bShift);
		bPickHeld = bDown;
		return;
	}
	if (!bDown || !bHover)
	{
		if (bStroking && !bDown) End();
		return;
	}
	if (!bStroking) Begin();
	Brush(HoverXZ, bShift || Tool == TEXT("remove"), FMath::Min(Dt, 0.1f));
}

void SOTGWaterDesigner::Wheel(int32 Dir, bool)
{
	RadiusM = FMath::Clamp(RadiusM * FMath::Pow(1.15, Dir), RadiusLo, RadiusHi);
}

// ------------------------------------------------------------------ testing

void SOTGWaterDesigner::PlantAt(const FString& InTool, double X, double Z, double SizeM, double Seconds)
{
	if (!Usable() || !ToolKeys.Contains(InTool)) return;
	const FString WasTool = Tool;
	const double WasR = RadiusM;
	Tool = InTool;
	RadiusM = FMath::Clamp(SizeM / 2, RadiusLo, RadiusHi);
	Begin();
	for (double T = 0; T < Seconds; T += 1.0 / 30) Brush(FVector2D(X, Z), Tool == TEXT("remove"), 1.f / 30);
	End();
	Tool = WasTool;
	RadiusM = WasR;
	Rebuild();
}

void SOTGWaterDesigner::SetLook(const FString& Which, const FString& Key)
{
	if (!Course.IsValid()) return;
	FOTGWaterDesign D = Course->WaterDesign();
	const bool bEdge = Which == TEXT("edge"), bType = Which == TEXT("type");
	if (!(bType ? FOTGWaterDesign::TypeKeys() : bEdge ? FOTGWaterDesign::EdgeKeys() : FOTGWaterDesign::BottomKeys()).Contains(Key)) return;
	if (!Picked.Num())
	{
		// every pond without a look of its own
		(bType ? D.Type : bEdge ? D.Edge : D.Bottom) = Key;
		Change(D);
		return;
	}
	// the picked ponds: each its own look (dropped when it comes back to the course's)
	for (int32 p = 0; p < Picked.Num(); p++)
	{
		int32 Have = INDEX_NONE;
		for (int32 k = 0; k < D.Ponds.Num(); k++) if (Course->PondAt(D.Ponds[k].X, D.Ponds[k].Z) == Picked[p]) { Have = k; break; }
		FOTGPondLook L;
		if (Have != INDEX_NONE) L = D.Ponds[Have];
		else { L.X = float(PickedAt[p].X); L.Z = float(PickedAt[p].Y); L.Edge = D.Edge; L.Bottom = D.Bottom; L.Type = D.Type; }
		(bType ? L.Type : bEdge ? L.Edge : L.Bottom) = Key;
		if (Have != INDEX_NONE) D.Ponds.RemoveAt(Have);
		if (L.Edge != D.Edge || L.Bottom != D.Bottom || L.Type != D.Type) D.Ponds.Add(L);
	}
	Change(D);
}

FOTGPondLook SOTGWaterDesigner::LookOf(int32 Pond) const
{
	const FOTGWaterDesign& D = Course->WaterDesign();
	for (const FOTGPondLook& L : D.Ponds)
		if (Course->PondAt(L.X, L.Z) == Pond) return L;
	FOTGPondLook Own;
	Own.Edge = D.Edge; Own.Bottom = D.Bottom; Own.Type = D.Type;
	return Own;
}

void SOTGWaterDesigner::PickAt(const FVector2D& XZ, bool bShift)
{
	if (!Course.IsValid()) return;
	const int32 Pond = Course->PondAt(XZ.X, XZ.Y);
	const int32 Was = Picked.IndexOfByKey(Pond);
	if (!bShift) { Picked.Reset(); PickedAt.Reset(); }
	if (Pond < 0) { Status = bShift ? Status : FString(TEXT("No pond there: none picked")); Rebuild(); return; }
	if (bShift && Was != INDEX_NONE) { Picked.RemoveAt(Was); PickedAt.RemoveAt(Was); }
	else { Picked.Add(Pond); PickedAt.Add(XZ); }
	Status.Empty();
	Rebuild();
}

bool SOTGWaterDesigner::Save(FString* Where)
{
	if (bStroking) End();
	const bool bOk = Course.IsValid() && Course->SaveWaterDesign(Where);
	Status = bOk ? FString(TEXT("Saved: the course has this water from now on")) : FString(TEXT("Couldn't save ")) + (Where ? *Where : FString());
	Rebuild();
	return bOk;
}

// ------------------------------------------------------------------ the panel

void SOTGWaterDesigner::Rebuild()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Water"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("seen at once  ·  R: close"), 12, Soft)]
	];
	if (!Usable())
	{
		V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(480).Text(FText::FromString(
			Course.IsValid() ? TEXT("This course's water can't be changed here (the putt-putt, or a course from a course pack).") : TEXT("No course (still loading?)")))];
		Body->SetContent(Box(V, FMargin(14, 10), Solid));
		return;
	}
	const FOTGWaterDesign& D = Course->WaterDesign();
	auto Row = [&](const FString& Label, const TSharedRef<SWidget>& W) {
		V->AddSlot().AutoHeight().Padding(18, 3, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W]
		];
	};

	// the look
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(TEXT("Look"), 15, Gold, "Bold")];
	// (the ponds it's for: picked ones, or all)
	V->AddSlot().AutoHeight().Padding(18, 2, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SCheckBox).IsChecked(bPicking ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
			.OnCheckStateChanged_Lambda([this](ECheckBoxState St) { if (bStroking) End(); bPicking = St == ECheckBoxState::Checked; Rebuild(); })]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("Pick ponds"), 12, Ink)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Text(Picked.Num() ? FString::Printf(TEXT("%d picked"), Picked.Num()) : FString(TEXT("none picked: every pond")), 12, Picked.Num() ? Gold : Soft)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Picked.Num() ? TSharedRef<SWidget>(Button(TEXT("Pick none"), [this]() { Picked.Reset(); PickedAt.Reset(); Rebuild(); }, 11)) : SNullWidget::NullWidget]
	];
	const FOTGPondLook Show = LookOf(Picked.Num() ? Picked[0] : -2);   // (none picked: no pond's own - the course's)
	Row(TEXT("Pond type"), SNew(SBox).WidthOverride(280).HAlign(HAlign_Left)[Dropdown(FOTGWaterDesign::TypeKeys(), Show.Type,
		[](const FString& K) { return FOTGWaterDesign::TypeLabel(K); },
		[this](const FString& K) { SetLook(TEXT("type"), K); })]);
	Row(TEXT("Water's edge"), SNew(SBox).WidthOverride(280).HAlign(HAlign_Left)[Dropdown(FOTGWaterDesign::EdgeKeys(), Show.Edge,
		[](const FString& K) { return FOTGWaterDesign::EdgeLabel(K); },
		[this](const FString& K) { SetLook(TEXT("edge"), K); })]);
	Row(TEXT("Pond bottom"), SNew(SBox).WidthOverride(280).HAlign(HAlign_Left)[Dropdown(FOTGWaterDesign::BottomKeys(), Show.Bottom,
		[](const FString& K) { return FOTGWaterDesign::BottomLabel(K); },
		[this](const FString& K) { SetLook(TEXT("bottom"), K); })]);
	V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(460).Text(FText::FromString(
		bPicking ? TEXT("Click a pond to pick it, Shift+click to pick more or drop one: picked ponds are ringed in blue, and the choices above are theirs alone. Clicks pick ponds while this is ticked, rather than planting.")
		: Picked.Num() ? TEXT("The picked ponds (ringed in blue): what kind each is, the ground round it, and what shows through its shallows. Pick none to set every other pond's.")
		: TEXT("Every pond on the course: a swamp has murky water, duckweed, reeds and dead trees. The edge and bottom are the streams' too. Tick Pick ponds to give some ponds a look of their own.")))];

	// the plants
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("Plants"), 15, Gold, "Bold")];
	Row(TEXT("Tool"), SNew(SBox).WidthOverride(280).HAlign(HAlign_Left)[Dropdown(ToolKeys, Tool,
		[](const FString& K) { return ToolLabel(K); },
		[this](const FString& K) { Tool = K; Rebuild(); })]);
	if (Tool != TEXT("remove"))
		Row(TEXT("How thick"), SNew(SBox).WidthOverride(280).HAlign(HAlign_Left)[Dropdown(DensityKeys, Density,
			[](const FString& K) { return DensityLabel(K); },
			[this](const FString& K) { Density = K; Rebuild(); })]);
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
	const TCHAR* Hint = Tool == TEXT("lilypads") ? TEXT("Hold the left mouse button over a pond: lily pads float where it's deep enough, some in flower. Shift: take lily pads out.")
		: Tool == TEXT("cattails") ? TEXT("Hold the left mouse button along the water: clumps of cattails grow in the shallows and on the bank, up to 3 m from the water. Shift: take cattails out.")
		: Tool == TEXT("reeds") ? TEXT("Hold the left mouse button along the water: clumps of tall reeds grow in the shallows and on the bank. Shift: take reeds out.")
		: TEXT("Hold the left mouse button to take out every plant under the ring.");
	V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(460).Text(FText::FromString(Hint))];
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
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Save for this course"), [this]() { FString Where; Save(&Where); }, 13, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("As saved"), [this]() { if (Course.IsValid()) { Change(Course->WaterDesignSaved()); Status = TEXT("As saved"); Rebuild(); } }, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("As the course was"), [this]() { Change(FOTGWaterDesign()); Status = TEXT("As the course was"); Rebuild(); }, 12)]
	];
	{
		int32 N[3] = { 0, 0, 0 };
		for (const FOTGWaterPlant& P : D.Plants) N[FMath::Clamp(int32(P.Kind), 0, 2)]++;
		const bool bUnsaved = D != Course->WaterDesignSaved();
		const FString Now = FString::Printf(TEXT("%d lily pad clusters, %d cattail clumps, %d reed clumps%s"), N[0], N[1], N[2], bUnsaved ? TEXT("  ·  not all saved") : TEXT(""));
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(480).Text(FText::FromString(
			Status.IsEmpty() ? Now : Status + TEXT("  ·  ") + Now))];
	}
	Body->SetContent(Box(V, FMargin(14, 10), Solid));
}
