// See SOTGBridgeDesigner.h.

#include "UI/Designer/SOTGBridgeDesigner.h"

#include "UI/OTGUi.h"
#include "World/OTGRuntimeCourse.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

namespace
{
	constexpr double MinSpanM = 2, MaxSpanM = 150;
	constexpr double EndLiftM = 0.03;   // (the deck's top at an end: just over the ground, so the ball rolls on)
}

void SOTGBridgeDesigner::Construct(const FArguments&)
{
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(520).MaxDesiredHeight(760)];
	// (the first end, and the picked bridge's ends, marked on the course while this shows)
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		if (!Course.IsValid() || !GetVisibility().IsVisible()) return EActiveTimerReturnType::Continue;
		TArray<FVector> Pts;
		if (bFirst) Pts.Add(Course->CourseToWorldAt(FirstX, Course->GroundHeightAt(FirstX, FirstZ), FirstZ));
		if (Edit.Bridges.IsValidIndex(Sel))
		{
			const FOTGBridge& B = Edit.Bridges[Sel];
			Pts.Add(Course->CourseToWorldAt(B.AX, B.AY, B.AZ));
			Pts.Add(Course->CourseToWorldAt(B.BX, B.BY, B.BZ));
		}
		else if (const AOTGRuntimeCourse::FMapBridge* M = Course->MapBridge(SelMap))
		{
			Pts.Add(Course->CourseToWorldAt(M->A.X, Course->GroundHeightAt(M->A.X, M->A.Y), M->A.Y));
			Pts.Add(Course->CourseToWorldAt(M->B.X, Course->GroundHeightAt(M->B.X, M->B.Y), M->B.Y));
		}
		else if (bWallPicked) Course->MarkWall(PickedWall(), Pts);
		else if (Edit.Fences.IsValidIndex(SelFence))
		{
			const FOTGFence& F = Edit.Fences[SelFence];
			Pts.Add(Course->CourseToWorldAt(F.AX, Course->GroundHeightAt(F.AX, F.AZ), F.AZ));
			Pts.Add(Course->CourseToWorldAt(F.BX, Course->GroundHeightAt(F.BX, F.BZ), F.BZ));
		}   // (the picked wall: gold beads along its top, posts at its ends)
		if (Pts.Num()) Course->MarkPoints(Pts);
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGBridgeDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	Course = InCourse;
	Edit = InCourse ? InCourse->BridgeDesign() : FOTGBridgeDesign();
	Status.Empty();
	bFirst = false;
	Sel = -1;
	SelFence = -1;
	SelMap = -1;
	bNew = false;
	Rebuild();
}

void SOTGBridgeDesigner::SetTool(int32 InTool)
{
	Tool = FMath::Clamp(InTool, 0, 3);
	bFirst = false;
	SelMap = -1;
	Rebuild();
}

void SOTGBridgeDesigner::Apply()
{
	if (!Course.IsValid()) return;
	Course->SetBridges(Edit);
	if (OnChanged) OnChanged();
}

FString SOTGBridgeDesigner::Describe(const FOTGBridge& B) const
{
	if (B.Look == TEXT("japanese")) return FString::Printf(TEXT("%d m  ·  stone arch"), FMath::RoundToInt(B.Span()));
	return FString::Printf(TEXT("%d m  ·  %s %s, %s"), FMath::RoundToInt(B.Span()), B.bArch ? TEXT("arched") : TEXT("flat"),
		*FOTGBridge::LookLabel(B.Look).ToLower(), B.bRails ? TEXT("rails") : TEXT("no rails"));
}

void SOTGBridgeDesigner::Begin(double X, double Z)
{
	bFirst = true;
	FirstX = X; FirstZ = Z;
	if (bNew && Edit.Bridges.IsValidIndex(Sel)) { Edit.Bridges.RemoveAt(Sel); Apply(); }   // (one not built yet: let go)
	Sel = -1;
	bNew = false;
	Status = TEXT("One end set: now click where it ends");
}

void SOTGBridgeDesigner::Finish(double X, double Z)
{
	const double Span = FVector2D(X - FirstX, Z - FirstZ).Size();
	if (Span < MinSpanM) { Status = TEXT("Too short: click further from the first end"); return; }
	if (Span > MaxSpanM) { Status = FString::Printf(TEXT("Too long (%d m): no more than %d m"), FMath::RoundToInt(Span), int32(MaxSpanM)); return; }
	FOTGBridge B = Style;
	B.AX = FirstX; B.AZ = FirstZ; B.BX = X; B.BZ = Z;
	B.AY = Course->GroundHeightAt(B.AX, B.AZ) + EndLiftM;
	B.BY = Course->GroundHeightAt(B.BX, B.BZ) + EndLiftM;
	B.Rise = FOTGBridge::RiseFor(Span);
	Edit.Bridges.Add(B);
	Sel = Edit.Bridges.Num() - 1;
	bNew = true;
	bFirst = false;
	Apply();
	Status = TEXT("Choose its style, then Build");
	UE_LOG(LogTemp, Display, TEXT("Bridge from %.1f %.1f to %.1f %.1f (course m): %s"), B.AX, B.AZ, B.BX, B.BZ, *Describe(B));
}

void SOTGBridgeDesigner::AddAt(double AX, double AZ, double BX, double BZ)
{
	if (!Course.IsValid()) return;
	Begin(AX, AZ);
	Finish(BX, BZ);
	Rebuild();
}

bool SOTGBridgeDesigner::WorldClick(const FVector& Origin, const FVector& Dir, bool bGround, const FVector& Ground)
{
	if (!Course.IsValid()) return false;
	if (Tool == 0)
	{
		const double MaxT = bGround ? FVector::Dist(Origin, Ground) : 1e9;
		const int32 I = Course->PickBridge(Origin, Dir, MaxT);
		if (bNew && I != Sel && Edit.Bridges.IsValidIndex(Sel)) { Edit.Bridges.RemoveAt(Sel); Apply(); }   // (one not built: let go)
		bNew = false;
		Sel = Edit.Bridges.IsValidIndex(I) ? I : -1;
		// (no bridge there: a wall at the water's edge near where the ground was clicked)
		bWallPicked = false;
		SelFence = -1;
		// (no bridge of yours: one the course came with, the map's)
		SelMap = Sel < 0 ? Course->PickMapBridge(Origin, Dir, MaxT) : -1;
		if (Sel < 0 && SelMap < 0 && bGround) PickWallNumber(Course->PickWaterWall(Ground));
		if (Sel < 0 && SelMap < 0 && !bWallPicked && bGround)
		{
			// (a fence within 1.5 m of where the ground was clicked)
			const FVector2D At = Course->CourseXZ(Ground);
			double Best = 1.5;
			for (int32 f = 0; f < Edit.Fences.Num(); f++)
				if (const double D = Edit.Fences[f].DistTo(At.X, At.Y); D < Best) { Best = D; SelFence = f; }
		}
		Status = Sel >= 0 || SelMap >= 0 || bWallPicked || SelFence >= 0 ? FString() : FString(TEXT("Nothing there: click a bridge, a fence, or a wall at the water's edge"));
		Rebuild();
		return true;
	}
	if (!bGround) return true;
	const FVector2D At = Course->CourseXZ(Ground);
	if (Tool == 3)
	{
		// a fence: one end, then the next - each click after that carries it on from the last end
		if (!bFirst) { bFirst = true; FirstX = At.X; FirstZ = At.Y; Sel = -1; SelFence = -1; bWallPicked = false; Status = TEXT("One end set: now click where this stretch of fence ends"); }
		else AddFenceAt(FirstX, FirstZ, At.X, At.Y);
		Rebuild();
		return true;
	}
	if (Tool == 2)
	{
		// a wall: one end on a pond's edge, then the other; it follows the edge between them
		if (!bFirst) { bFirst = true; FirstX = At.X; FirstZ = At.Y; bWallPicked = false; Sel = -1; Status = TEXT("One end set: now click where the wall ends, along the same pond's edge"); }
		else AddWallAt(FirstX, FirstZ, At.X, At.Y, NewWallLook);
		Rebuild();
		return true;
	}
	if (!bFirst) Begin(At.X, At.Y);
	else Finish(At.X, At.Y);
	Rebuild();
	return true;
}

void SOTGBridgeDesigner::AddWallAt(double AX, double AZ, double BX, double BZ, const FString& Look)
{
	bFirst = false;
	if (!Course.IsValid()) return;
	if (!Course->CanWallBetween(FVector2D(AX, AZ), FVector2D(BX, BZ)))
	{
		Status = TEXT("No wall there: click both ends on the same pond's edge (within 15 m of the water), apart from each other");
		Rebuild();
		return;
	}
	FOTGAddedWall W;
	W.AX = AX; W.AZ = AZ; W.BX = BX; W.BZ = BZ;
	W.Look = Look == TEXT("wood") ? TEXT("wood") : TEXT("stone");
	Edit.AddedWalls.Add(W);
	Apply();
	Tool = 0;
	PickWallNumber(Course->FindWaterWall(Edit.AddedWalls.Num() - 1, FVector2D::ZeroVector));
	Status = TEXT("Wall added (not saved yet)");
	UE_LOG(LogTemp, Display, TEXT("Wall added from %.1f %.1f to %.1f %.1f (course m), %s"), AX, AZ, BX, BZ, *W.Look);
	Rebuild();
}

void SOTGBridgeDesigner::AddFenceAt(double AX, double AZ, double BX, double BZ)
{
	if (!Course.IsValid()) return;
	FOTGFence F;
	F.AX = AX; F.AZ = AZ; F.BX = BX; F.BZ = BZ;
	if (F.Length() < 1.0) { Status = TEXT("Too short: click further from the last end"); return; }
	if (F.Length() > 300.0) { Status = TEXT("Too long: no more than 300 m at a time"); return; }
	Edit.Fences.Add(F);
	Apply();
	// (carried on from here with the next click; Finish the fence stops)
	bFirst = true; FirstX = BX; FirstZ = BZ;
	SelFence = Edit.Fences.Num() - 1;
	Status = FString::Printf(TEXT("Fence added, %d m (not saved yet): click on to carry it on, or Finish the fence"), FMath::RoundToInt(F.Length()));
	UE_LOG(LogTemp, Display, TEXT("Fence added from %.1f %.1f to %.1f %.1f (course m)"), AX, AZ, BX, BZ);
	Rebuild();
}

void SOTGBridgeDesigner::PickWallNumber(int32 I)
{
	FOTGWallInfo Info;
	bWallPicked = Course.IsValid() && Course->WaterWallInfo(I, Info);
	if (!bWallPicked) return;
	SelWallAdded = Info.Added;
	SelWallMid = Info.Mid;
	Sel = -1;
}

int32 SOTGBridgeDesigner::PickedWall() const
{
	return bWallPicked && Course.IsValid() ? Course->FindWaterWall(SelWallAdded, SelWallMid) : -1;
}

void SOTGBridgeDesigner::EditPicked(const FString& Field, const FString& Value)
{
	if (!Edit.Bridges.IsValidIndex(Sel)) { UE_LOG(LogTemp, Warning, TEXT("OTG.Bridges.Edit: no bridge picked")); return; }
	FOTGBridge& B = Edit.Bridges[Sel];
	const float V = FCString::Atof(*Value);
	if (Field == TEXT("shape")) B.bArch = Value == TEXT("arch");
	else if (Field == TEXT("rails")) B.bRails = Value != TEXT("off");
	else if (Field == TEXT("look") && FOTGBridge::Looks().Contains(Value)) { B.Look = Value; if (Value == TEXT("japanese")) { B.bArch = true; B.bRails = true; } }
	else if (Field == TEXT("width")) B.Width = FMath::Clamp(V, FOTGBridge::WidthLo, FOTGBridge::WidthHi);
	else if (Field == TEXT("rise")) B.Rise = FMath::Clamp(V, FOTGBridge::RiseLo, FOTGBridge::RiseHi);
	else if (Field == TEXT("build")) { bNew = false; Sel = -1; Status = TEXT("Built (not saved yet)"); Rebuild(); return; }
	else if (Field == TEXT("cancel") || Field == TEXT("out"))
	{
		Edit.Bridges.RemoveAt(Sel);
		Status = bNew ? TEXT("Let go") : TEXT("Taken out (not saved yet)");
		Sel = -1; bNew = false;
		Apply(); Rebuild();
		return;
	}
	if (bNew) { Style = B; }
	Apply();
	Rebuild();
}

TSharedRef<SWidget> SOTGBridgeDesigner::PickPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	const FOTGBridge& B = Edit.Bridges[Sel];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(bNew ? TEXT("New bridge") : FString::Printf(TEXT("Bridge %d"), Sel + 1), 15, Gold, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(FString::Printf(TEXT("%d m across"), FMath::RoundToInt(B.Span())), 12, Soft)]
	];
	auto Row = [&](const FString& Label, TSharedRef<SWidget> W) {
		V->AddSlot().AutoHeight().Padding(18, 3, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(90)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W]
		];
	};
	// (a choice changed: drawn again at once; a new bridge's choices are the next one's too)
	auto Set = [this](TFunction<void(FOTGBridge&)> Fn) {
		return [this, Fn]() {
			if (!Edit.Bridges.IsValidIndex(Sel)) return;
			Fn(Edit.Bridges[Sel]);
			if (bNew) Style = Edit.Bridges[Sel];
			Apply();
			Rebuild();
		};
	};
	auto Choices = [&](TArray<TPair<FString, bool>> Opts, TArray<TFunction<void()>> Do) {
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		for (int32 i = 0; i < Opts.Num(); i++) H->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Button(Opts[i].Key, Do[i], 12, Opts[i].Value)];
		return H;
	};
	const bool bArchLook = B.Look == TEXT("japanese");
	if (!bArchLook)
	{
		Row(TEXT("Shape"), Choices({ { TEXT("Flat"), !B.bArch }, { TEXT("Arched"), B.bArch } },
			{ Set([](FOTGBridge& X) { X.bArch = false; }), Set([](FOTGBridge& X) { X.bArch = true; }) }));
		Row(TEXT("Rails"), Choices({ { TEXT("With rails"), B.bRails }, { TEXT("No rails"), !B.bRails } },
			{ Set([](FOTGBridge& X) { X.bRails = true; }), Set([](FOTGBridge& X) { X.bRails = false; }) }));
	}
	{
		TArray<TPair<FString, bool>> Opts;
		TArray<TFunction<void()>> Do;
		for (const FString& L : FOTGBridge::Looks())
		{
			Opts.Add({ FOTGBridge::LookLabel(L), B.Look == L });
			// (the stone arch: always arched, its parapets the rails)
			Do.Add(Set([L](FOTGBridge& X) { X.Look = L; if (L == TEXT("japanese")) { X.bArch = true; X.bRails = true; } }));
		}
		Row(TEXT("Made of"), Choices(Opts, Do));
		if (bArchLook)
			V->AddSlot().AutoHeight().Padding(108, 2, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(380).Text(FText::FromString(
				TEXT("A carved stone garden bridge, stretched to fit: it looks its best a few metres across. Always arched; Arch rise sets how high.")))];
	}
	// (a slider: the number changes as it moves, the bridge drawn again when it's let go)
	auto Slider = [&](const FString& Label, float Lo, float Hi, float FOTGBridge::* Field) {
		Row(Label,
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([this, Lo, Hi, Field]() { return Edit.Bridges.IsValidIndex(Sel) ? FMath::Clamp((Edit.Bridges[Sel].*Field - Lo) / (Hi - Lo), 0.f, 1.f) : 0.f; })
				.OnValueChanged_Lambda([this, Lo, Hi, Field](float F) {
					if (!Edit.Bridges.IsValidIndex(Sel)) return;
					Edit.Bridges[Sel].*Field = FMath::RoundToFloat((Lo + (Hi - Lo) * F) * 10) / 10;
					if (bNew) Style.*Field = Edit.Bridges[Sel].*Field;
				})
				.OnMouseCaptureEnd_Lambda([this]() { Apply(); })
				.OnControllerCaptureEnd_Lambda([this]() { Apply(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(70)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this, Field]() {
					return FText::FromString(Edit.Bridges.IsValidIndex(Sel) ? FString::Printf(TEXT("%.1f m"), Edit.Bridges[Sel].*Field) : FString());
				})]
			]);
	};
	Slider(TEXT("Width"), FOTGBridge::WidthLo, FOTGBridge::WidthHi, &FOTGBridge::Width);
	if (B.bArch || bArchLook) Slider(TEXT("Arch rise"), FOTGBridge::RiseLo, FOTGBridge::RiseHi, &FOTGBridge::Rise);
	V->AddSlot().AutoHeight().Padding(18, 8, 0, 0)
	[
		bNew
		? Choices({ { TEXT("Build"), true }, { TEXT("Cancel"), false } }, {
			[this]() { bNew = false; Sel = -1; Status = TEXT("Built (not saved yet)"); Rebuild(); },
			[this]() { if (Edit.Bridges.IsValidIndex(Sel)) Edit.Bridges.RemoveAt(Sel); Sel = -1; bNew = false; Status = TEXT("Let go"); Apply(); Rebuild(); } })
		: Choices({ { TEXT("Done"), true }, { TEXT("Take out"), false } }, {
			[this]() { Sel = -1; Rebuild(); },
			[this]() { if (Edit.Bridges.IsValidIndex(Sel)) Edit.Bridges.RemoveAt(Sel); Sel = -1; Status = TEXT("Taken out (not saved yet)"); Apply(); Rebuild(); } })
	];
	return V;
}

// The picked wall at the water's edge: how long, found or added, what it's made of (a found one: as the
// course's found walls, or its own), taken out, or (a found one) back as it was
TSharedRef<SWidget> SOTGBridgeDesigner::MapPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	const AOTGRuntimeCourse::FMapBridge* M = Course->MapBridge(SelMap);
	if (!M) return V;
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Bridge from the map"), 15, Gold, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(FString::Printf(TEXT("%d m across"), FMath::RoundToInt(FVector2D::Distance(M->A, M->B))), 12, Soft)]
	];
	V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(450).Text(FText::FromString(
		TEXT("The course came with this one, from the map: it's only seen - the ball goes through. Make it your own to give it a style, a shape and rails, and the ball rolls over it; or take it out.")))];
	V->AddSlot().AutoHeight().Padding(18, 6, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Make it my own"), [this]() {
			const AOTGRuntimeCourse::FMapBridge* Mb = Course.IsValid() ? Course->MapBridge(SelMap) : nullptr;
			if (!Mb) return;
			FOTGBridge B = Course->MapBridgeAsOwn(SelMap);
			B.bArch = Style.bArch; B.bRails = Style.bRails; B.Look = Style.Look == TEXT("japanese") ? FString(TEXT("wood")) : Style.Look;
			Edit.MapGone.Add(Mb->Mid);
			Edit.Bridges.Add(B);
			Sel = Edit.Bridges.Num() - 1;
			bNew = false;
			SelMap = -1;
			Apply();
			Status = TEXT("Yours now: choose its style (not saved yet)");
			Rebuild();
		}, 12, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Take it out"), [this]() {
			const AOTGRuntimeCourse::FMapBridge* Mb = Course.IsValid() ? Course->MapBridge(SelMap) : nullptr;
			if (!Mb) return;
			Edit.MapGone.Add(Mb->Mid);
			SelMap = -1;
			Apply();
			Status = TEXT("Bridge from the map taken out (not saved yet)");
			Rebuild();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Done"), [this]() { SelMap = -1; Rebuild(); }, 12)]
	];
	return V;
}

TSharedRef<SWidget> SOTGBridgeDesigner::WallPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	FOTGWallInfo Info;
	if (!Course.IsValid() || !Course->WaterWallInfo(PickedWall(), Info)) return V;
	const bool bAdded = Info.Added >= 0 && Edit.AddedWalls.IsValidIndex(Info.Added);
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(bAdded ? TEXT("A wall you added") : TEXT("A wall the course found"), 15, Gold, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(FString::Printf(TEXT("%d m along the water's edge"), FMath::RoundToInt(Info.LengthM)), 12, Soft)]
	];
	// (a found one's edit: the one it has, or a new one at its middle)
	auto EditOf = [this, Info]() -> FOTGWallEdit& {
		if (Edit.WallEdits.IsValidIndex(Info.Edit)) return Edit.WallEdits[Info.Edit];
		FOTGWallEdit& E = Edit.WallEdits.AddDefaulted_GetRef();
		E.X = Info.Mid.X; E.Z = Info.Mid.Y;
		return E;
	};
	const FString Own = bAdded ? Edit.AddedWalls[Info.Added].Look : Edit.WallEdits.IsValidIndex(Info.Edit) ? Edit.WallEdits[Info.Edit].Look : FString();
	const TArray<FString> Looks = bAdded ? TArray<FString>{ TEXT("stone"), TEXT("wood") } : TArray<FString>{ FString(), TEXT("stone"), TEXT("wood") };
	const FString CourseLook = FOTGBridgeDesign::WallLabel(Edit.Walls);
	V->AddSlot().AutoHeight().Padding(18, 3, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(90)[Text(TEXT("Made of"), 12, Soft)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(240)[Dropdown(Looks, Own,
			[CourseLook](const FString& K) { return K.IsEmpty() ? FString::Printf(TEXT("As the found walls (%s)"), *CourseLook) : FOTGBridgeDesign::WallLabel(K); },
			[this, bAdded, Info, EditOf](const FString& K) {
				if (bAdded) Edit.AddedWalls[Info.Added].Look = K;
				else EditOf().Look = K;
				if (bAdded) NewWallLook = K;
				Apply(); Status = TEXT("Wall changed (not saved yet)"); Rebuild();
			})]]
	];
	V->AddSlot().AutoHeight().Padding(108, 6, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Take it out"), [this, bAdded, Info, EditOf]() {
			if (bAdded) Edit.AddedWalls.RemoveAt(Info.Added);
			else EditOf().bRemoved = true;
			bWallPicked = false;
			Apply(); Status = TEXT("Wall taken out (not saved yet)"); Rebuild();
		}, 11)]
		+ SHorizontalBox::Slot().AutoWidth()[bAdded || !Edit.WallEdits.IsValidIndex(Info.Edit) ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Button(TEXT("As it was"), [this, Info]() {
			Edit.WallEdits.RemoveAt(Info.Edit);
			Apply(); Status = TEXT("Wall as the course found it"); Rebuild();
		}, 11))]
	];
	return V;
}

void SOTGBridgeDesigner::Rebuild()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Bridges"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("seen at once  ·  R: close"), 12, Soft)]
	];
	if (!Course.IsValid())
	{
		V->AddSlot().AutoHeight()[Text(TEXT("No course to build on (still loading?)"), 12, Soft)];
		Body->SetContent(Box(V, FMargin(14, 10), Solid));
		return;
	}
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Text(TEXT("Click on the course to"), 15, Gold, "Bold")];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Pick one"), [this]() { SetTool(0); }, 12, Tool == 0)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Add a bridge"), [this]() { SetTool(1); }, 12, Tool == 1)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Add a wall"), [this]() { SetTool(2); }, 12, Tool == 2)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Add a fence"), [this]() { SetTool(3); }, 12, Tool == 3)]
	];
	V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(450).Text(FText::FromString(
		Tool == 0 ? TEXT("Click a bridge, a fence, or a wall at the water's edge, to change its style or take it out. Fly with F (W A S D, right mouse to look) to get close.")
		: Tool == 3 ? (bFirst ? TEXT("Click where this stretch ends; each click after carries the fence on from there, round corners too. Finish the fence when it's done.")
			: TEXT("Click where a wooden fence starts, then where it goes: it follows the ground between your clicks. It's only seen - the ball goes through."))
		: Tool == 2 ? (bFirst ? TEXT("Now click where the wall ends, along the same pond's edge.")
			: TEXT("Click on a pond's edge where the wall starts, then where it ends: it follows the water's edge between them, the shorter way round, the turf behind it raised to its top. The ball bounces off it."))
		: bFirst ? TEXT("Now click where it ends - across the water, say. Its deck sits on the ground at both ends.")
		: TEXT("Click where the bridge starts - say a cart path's end on one bank - then where it ends. The ball rolls over it too.")))];
	if (Tool == 2)
		V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(TEXT("Made of"), 12, Soft)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(220)[Dropdown({ TEXT("stone"), TEXT("wood") }, NewWallLook,
				[](const FString& K) { return FOTGBridgeDesign::WallLabel(K); },
				[this](const FString& K) { NewWallLook = K; Rebuild(); })]]
		];
	if (Tool == 3 && bFirst)
		V->AddSlot().AutoHeight().Padding(18, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Finish the fence"), [this]() { bFirst = false; Tool = 0; Status = TEXT("Fence finished (not saved yet)"); Rebuild(); }, 12, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Undo last stretch"), [this]() {
				if (!Edit.Fences.Num()) return;
				const FOTGFence Last = Edit.Fences.Pop();
				FirstX = Last.AX; FirstZ = Last.AZ;
				SelFence = -1;
				Apply(); Status = TEXT("Last stretch taken off"); Rebuild();
			}, 12)]
		];
	if (Edit.Bridges.IsValidIndex(Sel)) V->AddSlot().AutoHeight()[PickPanel()];
	else if (Course->MapBridge(SelMap)) V->AddSlot().AutoHeight()[MapPanel()];
	else if (PickedWall() >= 0) V->AddSlot().AutoHeight()[WallPanel()];
	else if (Edit.Fences.IsValidIndex(SelFence) && !(Tool == 3 && bFirst))
	{
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Text(FString::Printf(TEXT("Fence %d"), SelFence + 1), 15, Gold, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(FString::Printf(TEXT("%d m of wooden fence"), FMath::RoundToInt(Edit.Fences[SelFence].Length())), 12, Soft)]
		];
		V->AddSlot().AutoHeight().Padding(18, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Done"), [this]() { SelFence = -1; Rebuild(); }, 12, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Take it out"), [this]() {
				if (Edit.Fences.IsValidIndex(SelFence)) Edit.Fences.RemoveAt(SelFence);
				SelFence = -1;
				Apply(); Status = TEXT("Fence taken out (not saved yet)"); Rebuild();
			}, 12)]
		];
	}

	// the course's bridges, each to pick
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("On this course"), 15, Gold, "Bold")];
	if (!Edit.Bridges.Num()) V->AddSlot().AutoHeight().Padding(18, 0, 0, 0)[Text(TEXT("None yet"), 12, Soft)];
	for (int32 i = 0; i < Edit.Bridges.Num(); i++)
	{
		if (bNew && i == Sel) continue;
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Button(FString::Printf(TEXT("Bridge %d"), i + 1), [this, i]() {
				if (bNew && Edit.Bridges.IsValidIndex(Sel)) { Edit.Bridges.RemoveAt(Sel); Apply(); }
				bNew = false;
				SelMap = -1;
				Sel = Edit.Bridges.IsValidIndex(i) ? i : -1;
				Rebuild();
			}, 12, i == Sel)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Describe(Edit.Bridges[i]), 12, Soft)]
		];
	}

	// the course's own, from the map
	if (const int32 NMap = Course->MapBridgeCount())
	{
		int32 Gone = 0;
		for (int32 i = 0; i < NMap; i++) Gone += Course->MapBridgeGone(i, Edit) ? 1 : 0;
		V->AddSlot().AutoHeight().Padding(18, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Gone ? FString::Printf(TEXT("From the map: %d, %d taken out or made your own"), NMap, Gone)
				: FString::Printf(TEXT("From the map: %d (click one to take it out or make it your own)"), NMap), 12, Soft)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Gone ? TSharedRef<SWidget>(Button(TEXT("Put them all back"), [this]() {
				Edit.MapGone.Reset(); SelMap = -1; Apply(); Status = TEXT("The map's bridges all back (not saved yet)"); Rebuild(); }, 11)) : SNullWidget::NullWidget]
		];
	}

	// the fences, each to pick
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("Fences"), 15, Gold, "Bold")];
	if (!Edit.Fences.Num()) V->AddSlot().AutoHeight().Padding(18, 0, 0, 0)[Text(TEXT("None yet: Add a fence"), 12, Soft)];
	{
		TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
		for (int32 f = 0; f < Edit.Fences.Num(); f++)
			W->AddSlot().Padding(0, 0, 4, 4)[Button(FString::Printf(TEXT("%d (%d m)"), f + 1, FMath::RoundToInt(Edit.Fences[f].Length())), [this, f]() {
				bFirst = false; Tool = 0; Sel = -1; bWallPicked = false;
				SelFence = Edit.Fences.IsValidIndex(f) ? f : -1;
				Rebuild();
			}, 11, f == SelFence)];
		if (Edit.Fences.Num()) V->AddSlot().AutoHeight().Padding(18, 0, 0, 0)[W];
	}

	// the walls where a green, tee or fairway meets a pond (the course finds them: FOTGCourseGround::PlanWaterWalls)
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("Walls at the water's edge"), 15, Gold, "Bold")];
	{
		const int32 Found = Course.IsValid() ? Course->WaterWallCount() : 0;
		V->AddSlot().AutoHeight().Padding(18, 0, 0, 2)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(450).Text(FText::FromString(
			Found ? FString::Printf(TEXT("Where a green, tee or fairway comes right up to a pond, or an island green, a wall holds its edge: %d on this course. Below: what the ones the course found are made of (each can have its own: click it). Add your own with Add a wall."), Found)
			: FString(TEXT("None found on this course (no green, tee or fairway comes right up to a pond). Add your own with Add a wall."))))];
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(TEXT("Found walls"), 12, Soft)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(220)[Dropdown(FOTGBridgeDesign::WallLooks(), Edit.Walls,
				[](const FString& K) { return FOTGBridgeDesign::WallLabel(K); },
				[this](const FString& K) { Edit.Walls = K; Apply(); Status = TEXT("Walls changed (not saved yet)"); Rebuild(); })]]
		];
	}

	V->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Save for this course"), [this]() {
			if (bNew) { bNew = false; Sel = -1; }   // (saving builds the one being made)
			FString Where;
			const bool bOk = Course.IsValid() && Course->SaveBridges(&Where);
			Status = bOk ? FString(TEXT("Saved: the course has these from now on")) : FString(TEXT("Couldn't save ")) + Where;
			Rebuild();
		}, 13, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("As saved"), [this]() {
			if (!Course.IsValid()) return;
			Edit = Course->SavedBridges();
			Sel = -1; SelMap = -1; bNew = false; bFirst = false;
			Apply();
			Status = TEXT("Back as they were saved");
			Rebuild();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("None"), [this]() {
			Edit.Bridges.Reset();
			Sel = -1; bNew = false; bFirst = false;
			Apply();
			Status = TEXT("No bridges (not saved yet)");
			Rebuild();
		}, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).Text_Lambda([this]() {
			const int32 N = Edit.Bridges.Num() - (bNew ? 1 : 0);
			return FText::FromString(FString::Printf(TEXT("%s%s%d bridge%s"), *Status, Status.IsEmpty() ? TEXT("") : TEXT("  ·  "), N, N == 1 ? TEXT("") : TEXT("s")));
		})
	];
	Body->SetContent(Box(V, FMargin(14, 10), Solid));
}
