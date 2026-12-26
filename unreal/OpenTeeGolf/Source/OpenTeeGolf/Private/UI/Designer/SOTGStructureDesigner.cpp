// See SOTGStructureDesigner.h.

#include "UI/Designer/SOTGStructureDesigner.h"

#include "UI/OTGUi.h"
#include "App/OTGMods.h"
#include "World/OTGRuntimeCourse.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

namespace
{
	FString WhatLabel(const FString& W) { return FOTGPlacedLine::Kinds().Contains(W) ? FOTGPlacedLine::KindLabel(W) : FOTGPlacedBuilding::TypeLabel(W); }
	TSharedRef<SWidget> Words(const FString& S, float Wrap = 470) { return SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(Wrap).Text(FText::FromString(S)); }
	constexpr double MaxStretchM = 600;
}

void SOTGStructureDesigner::Construct(const FArguments&)
{
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(520).MaxDesiredHeight(760)];
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		if (!Course.IsValid() || !GetVisibility().IsVisible()) return EActiveTimerReturnType::Continue;
		// (the picked thing outlined on the ground; a line's first point, or its last, a post)
		if (const FOTGPlacedBuilding* B = Edit.Building(Sel)) Course->MarkOutline(B->Footprint(), true);
		else if (const FOTGPlacedLine* L = Edit.Line(Sel)) Course->MarkOutline(L->Path(4), false);
		else if (const int32 M = MapAt(); M >= 0) Course->MarkOutline(Course->MapBuildings()[M].Pts, true);
		TArray<FVector> Posts;
		auto Post = [&](const FVector2D& P) { Posts.Add(Course->CourseToWorldAt(P.X, Course->GroundHeightAt(P.X, P.Y), P.Y)); };
		if (bFirst) Post(First);
		else if (const FOTGPlacedLine* L = Edit.Line(Drawing)) Post(L->Pts.Last());
		if (Posts.Num()) Course->MarkPoints(Posts);
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGStructureDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	Course = InCourse;
	Edit = InCourse ? InCourse->Structures() : FOTGStructures();
	UndoStack.Reset(); RedoStack.Reset(); Looks.Reset();
	Status.Empty(); Pick(FString()); Drawing.Empty();
	bFirst = false;
	Tool = ETool::Pick;
	Rebuild();
}

void SOTGStructureDesigner::SetTool(ETool T)
{
	Tool = T;
	bFirst = false;
	Drawing.Empty();
	if (T == ETool::Add) Pick(FString());
	Rebuild();
}

void SOTGStructureDesigner::Finish(const FString& Say)
{
	Tool = ETool::Pick;
	bFirst = false;
	Drawing.Empty();
	Status = Say;
	Rebuild();
}

void SOTGStructureDesigner::Change()
{
	UndoStack.Add(Edit);
	if (UndoStack.Num() > 100) UndoStack.RemoveAt(0);
	RedoStack.Reset();
}

void SOTGStructureDesigner::Apply()
{
	if (!Course.IsValid()) return;
	Course->SetStructures(Edit);
	if (OnChanged) OnChanged();
}

void SOTGStructureDesigner::Step(TArray<FOTGStructures>& From, TArray<FOTGStructures>& To, const FString& Say)
{
	if (!From.Num()) { Status = TEXT("Nothing more to ") + Say.ToLower(); Rebuild(); return; }
	To.Add(Edit);
	Edit = From.Pop();
	bFirst = false;
	if (!Edit.Line(Drawing)) Drawing.Empty();
	if (!Edit.Building(Sel) && !Edit.Line(Sel)) Sel.Empty();
	Apply();
	Status = Say + TEXT(" done (not saved yet)");
	Rebuild();
}
void SOTGStructureDesigner::Undo() { Step(UndoStack, RedoStack, TEXT("Undo")); }
void SOTGStructureDesigner::Redo() { Step(RedoStack, UndoStack, TEXT("Redo")); }

void SOTGStructureDesigner::Place(const FVector2D& At)
{
	FOTGPlacedBuilding B;
	B.Id = FOTGStructures::NewId();
	B.Type = What;
	B.X = At.X; B.Z = At.Y;
	const FVector2f* Own = NewSize.Find(What);
	const FVector2f S = Own ? *Own : FOTGPlacedBuilding::Sizes(What)[1].Value;
	B.Width = S.X; B.Depth = S.Y;
	B.FromMod(false);
	B.Yaw = NewYaw;
	B.Storeys = FMath::Min(NewStoreys, FOTGPlacedBuilding::MaxStoreys(What));
	B.Seed = FMath::RandRange(1, MAX_int32 - 1);
	if (What == TEXT("house")) B.Style = NewStyle;
	Change();
	Edit.Buildings.Add(B);
	Pick(B.Id);
	Tool = ETool::Pick;
	Apply();
	Status = FOTGPlacedBuilding::TypeLabel(What) + (B.IsMod() ? TEXT(" placed (not saved yet): turn it, size it or move it") : TEXT(" placed (not saved yet): turn it, size it, or Randomize look"));
	UE_LOG(LogTemp, Display, TEXT("Structure %s: %s at %.1f %.1f, %.1f x %.1f m"), *B.Id, *B.Type, B.X, B.Z, B.Width, B.Depth);
}

void SOTGStructureDesigner::AddPoint(const FVector2D& At)
{
	if (FOTGPlacedLine* L = Edit.Line(Drawing))
	{
		const double D = FVector2D::Distance(L->Pts.Last(), At);
		if (D < 1) { Status = TEXT("Too short: click further from the last point"); return; }
		if (D > MaxStretchM) { Status = TEXT("Too long: no more than 600 m at a time"); return; }
		Change();
		Edit.Line(Drawing)->Pts.Add(At);
	}
	else if (!bFirst) { bFirst = true; First = At; Pick(FString()); Status = TEXT("Its start is set: now click where it goes next"); return; }
	else
	{
		const double D = FVector2D::Distance(First, At);
		if (D < 1) { Status = TEXT("Too short: click further from its start"); return; }
		if (D > MaxStretchM) { Status = TEXT("Too long: no more than 600 m at a time"); return; }
		Change();
		FOTGPlacedLine N;
		N.Id = FOTGStructures::NewId();
		N.Kind = What;
		const FString* Look = NewLook.Find(What);
		N.Look = Look ? *Look : FOTGPlacedLine::Looks(What)[0];
		N.Width = FOTGPlacedLine::WidthFor(N.Look);
		N.bLines = N.Look != TEXT("drive");
		N.Pts = { First, At };
		Edit.Lines.Add(N);
		Drawing = Sel = N.Id;
		bFirst = false;
		UE_LOG(LogTemp, Display, TEXT("Structure %s: %s from %.1f %.1f to %.1f %.1f"), *N.Id, *N.Kind, First.X, First.Y, At.X, At.Y);
	}
	Apply();
	Status = FString::Printf(TEXT("%s, %d m so far (not saved yet): click on to carry it on, or Finish"), *FOTGPlacedLine::KindLabel(What), FMath::RoundToInt(Edit.Line(Drawing)->Length()));
}

bool SOTGStructureDesigner::WorldClick(const FVector& Origin, const FVector& Dir, bool bGround, const FVector& Ground)
{
	if (!Course.IsValid()) return false;
	if (!bGround) return true;
	const FVector2D At = Course->CourseXZ(Ground);
	if (Tool == ETool::Add) { if (IsLine()) AddPoint(At); else Place(At); }
	else if (Tool == ETool::Move)
	{
		if (Edit.Building(Sel)) { Change(); FOTGPlacedBuilding* B = Edit.Building(Sel); B->X = At.X; B->Z = At.Y; Apply(); Status = TEXT("Moved (not saved yet)"); }
		Tool = ETool::Pick;
	}
	else
	{
		// (a building is tall: the click's line meets it before the ground behind it - looked for along the
		// line, from the camera, wherever that's lower than the building there)
		FString Hit;
		const double Far = FVector::Dist(Origin, Ground);
		for (double T = 0; T < Far && Hit.IsEmpty(); T += 50)
		{
			const FVector P = Origin + Dir * T;
			const FVector2D Q = Course->CourseXZ(P);
			for (const FOTGPlacedBuilding& B : Edit.Buildings)
				if (B.Over(Q) && P.Z < Course->CourseToWorldAt(Q.X, Course->GroundHeightAt(Q.X, Q.Y) + B.HeightM(), Q.Y).Z) { Hit = B.Id; break; }
		}
		// (then one of the course's own, met the same way; the player's fence or road in front of it first)
		if (Hit.IsEmpty()) Hit = Edit.PickAt(At, 1.5);
		Pick(Hit);
		if (Hit.IsEmpty())
		{
			const TArray<FOTGCourseProps::FMapBuilding>& Map = Course->MapBuildings();
			TArray<int32> There;
			for (int32 i = 0; i < Map.Num(); i++) if (!Edit.IsGone(Map[i].Key)) There.Add(i);
			auto In = [](const TArray<FVector2D>& Poly, const FVector2D& P) {
				bool bIn = false;
				for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
					if ((Poly[i].Y > P.Y) != (Poly[j].Y > P.Y) && P.X < (Poly[j].X - Poly[i].X) * (P.Y - Poly[i].Y) / (Poly[j].Y - Poly[i].Y) + Poly[i].X) bIn = !bIn;
				return bIn;
			};
			for (double T = 0; T <= Far + 50 && SelMap.IsEmpty(); T += 50)
			{
				const FVector P = Origin + Dir * FMath::Min(T, Far);
				const FVector2D Q = Course->CourseXZ(P);
				for (int32 i : There)
					if (Map[i].Box.IsInside(Q) && In(Map[i].Pts, Q) && P.Z < Course->CourseToWorldAt(Q.X, Course->GroundHeightAt(Q.X, Q.Y) + Map[i].H, Q.Y).Z + 10) { SelMap = Map[i].Key; break; }
			}
		}
		Status = Sel.IsEmpty() && SelMap.IsEmpty() ? TEXT("Nothing to change there: click a building, or a fence, road or track you put up") : TEXT("");
	}
	Rebuild();
	return true;
}

int32 SOTGStructureDesigner::MapAt() const
{
	if (SelMap.IsEmpty() || !Course.IsValid()) return INDEX_NONE;
	return Course->MapBuildings().IndexOfByPredicate([this](const FOTGCourseProps::FMapBuilding& B) { return B.Key == SelMap; });
}

void SOTGStructureDesigner::TakeOutMap()
{
	if (MapAt() < 0 || Edit.IsGone(SelMap)) return;
	Change();
	Edit.Gone.Add(SelMap);
	Apply();
	Status = TEXT("Taken out (not saved yet): Undo or Put it back brings it back");
	Rebuild();
}

void SOTGStructureDesigner::PutBackMap()
{
	if (MapAt() < 0 || !Edit.IsGone(SelMap)) return;
	Change();
	Edit.PutBack(SelMap);
	Apply();
	Status = TEXT("Put back (not saved yet)");
	Rebuild();
}

// The course's building out, and one of the player's in its place: the same kind, outline and way it
// faces - and a house of the same style from the same seed, so it looks much as it did
void SOTGStructureDesigner::MakeMine()
{
	const int32 I = MapAt();
	if (I < 0) return;
	const FOTGCourseProps::FMapBuilding M = Course->MapBuildings()[I];
	FOTGPlacedBuilding B;
	B.Id = FOTGStructures::NewId();
	B.Type = FOTGPlacedBuilding::Types().Contains(M.Type) ? M.Type : FString(TEXT("house"));
	B.FromOutline(M.Pts);
	if (!M.Front.IsNearlyZero()) B.FaceNearest(M.Front);
	B.Width = FMath::RoundToFloat(B.Width * 10) / 10; B.Depth = FMath::RoundToFloat(B.Depth * 10) / 10; B.Yaw = FMath::Fmod(FMath::RoundToFloat(B.Yaw * 10) / 10, 360.f);
	B.Seed = M.Seed ? M.Seed : FMath::RandRange(1, MAX_int32 - 1);
	if (B.Type == TEXT("house") && FOTGPlacedBuilding::Styles().Contains(M.Style)) B.Style = M.Style;
	if (B.Type == TEXT("clubhouse") || B.Type == TEXT("commercial")) B.Storeys = FMath::Clamp(FMath::RoundToInt(M.H / 3.35), 1, FOTGPlacedBuilding::MaxStoreys(B.Type));
	Change();
	if (!Edit.IsGone(M.Key)) Edit.Gone.Add(M.Key);
	Edit.Buildings.Add(B);
	Pick(B.Id);
	Tool = ETool::Pick;
	Apply();
	Status = TEXT("It's yours now (not saved yet): move it, turn it, size it or Randomize look. Undo brings the course's own back");
	UE_LOG(LogTemp, Display, TEXT("Structure %s: %s in place of the course's own at %s, %.1f x %.1f m"), *B.Id, *B.Type, *M.Key, B.Width, B.Depth);
	Rebuild();
}

void SOTGStructureDesigner::Randomize(bool bBack)
{
	const FOTGPlacedBuilding* Had = Edit.Building(Sel);
	if (!Had || Had->IsMod()) return;
	TArray<TPair<int32, FString>>& Before = Looks.FindOrAdd(Sel);
	if (bBack && !Before.Num()) return;
	Change();
	FOTGPlacedBuilding* B = Edit.Building(Sel);
	if (bBack) { const TPair<int32, FString> L = Before.Pop(); B->Seed = L.Key; B->Style = L.Value; }
	else { Before.Add({ B->Seed, B->Style }); B->Seed = FMath::RandRange(1, MAX_int32 - 1); }
	Apply();
	Status = bBack ? TEXT("The look before (not saved yet)") : TEXT("Another look, the same size (not saved yet)");
	Rebuild();
}

void SOTGStructureDesigner::TestAdd(const FString& InWhat, const TArray<FVector2D>& Pts)
{
	if (!Course.IsValid() || !Pts.Num()) return;
	What = InWhat;
	Tool = ETool::Add;
	bFirst = false; Drawing.Empty();
	if (IsLine()) { for (const FVector2D& P : Pts) AddPoint(P); Finish(TEXT("Finished (not saved yet)")); }
	else { Place(Pts[0]); Rebuild(); }
}

void SOTGStructureDesigner::TestEdit(const FString& Field, const FString& Value)
{
	if (Field == TEXT("undo")) { Undo(); return; }
	if (Field == TEXT("redo")) { Redo(); return; }
	if (Field == TEXT("random")) { Randomize(false); return; }
	if (Field == TEXT("back")) { Randomize(true); return; }
	if (Field == TEXT("save")) { FString W; const bool bOk = Course.IsValid() && Course->SaveStructures(&W); if (bOk) Edit = Course->Structures(); UE_LOG(LogTemp, Display, TEXT("Structures saved: %d (%s)"), bOk, *W); Rebuild(); return; }
	if (Field == TEXT("map"))
	{
		// (one of the course's own picked: by its number, or "x,z" as in the log)
		const TArray<FOTGCourseProps::FMapBuilding>& Map = Course->MapBuildings();
		if (Value.IsEmpty()) for (int32 i = 0; i < Map.Num(); i++) UE_LOG(LogTemp, Display, TEXT("Course's building %d: %s at %s, %.1f m high%s"), i + 1, *Map[i].Type, *Map[i].Key, Map[i].H, Edit.IsGone(Map[i].Key) ? TEXT(", taken out") : TEXT(""));
		Pick(FString());
		const int32 I = Value.Contains(TEXT(",")) ? Map.IndexOfByPredicate([&](const FOTGCourseProps::FMapBuilding& B) { return B.Key == Value; }) : FCString::Atoi(*Value) - 1;
		if (Map.IsValidIndex(I)) SelMap = Map[I].Key;
		Rebuild();
		return;
	}
	if (Field == TEXT("takeout")) { TakeOutMap(); return; }
	if (Field == TEXT("putback")) { PutBackMap(); return; }
	if (Field == TEXT("mine")) { MakeMine(); return; }
	if (Field == TEXT("click"))
	{
		// (a click from the camera at a point on the ground, "x,z")
		FString X, Z;
		const APlayerController* PC = Course.IsValid() ? Course->GetWorld()->GetFirstPlayerController() : nullptr;
		if (!PC || !PC->PlayerCameraManager || !Value.Split(TEXT(","), &X, &Z)) return;
		const FVector2D P(FCString::Atod(*X), FCString::Atod(*Z));
		const FVector From = PC->PlayerCameraManager->GetCameraLocation(), G = Course->CourseToWorldAt(P.X, Course->GroundHeightAt(P.X, P.Y), P.Y);
		SetTool(ETool::Pick);
		WorldClick(From, (G - From).GetSafeNormal(), true, G);
		UE_LOG(LogTemp, Display, TEXT("Structures: a click at %s picked %s"), *Value, !Sel.IsEmpty() ? *Sel : !SelMap.IsEmpty() ? *(TEXT("the course's own at ") + SelMap) : TEXT("nothing"));
		return;
	}
	if (Field == TEXT("pick")) { const int32 I = FCString::Atoi(*Value) - 1; Sel = Edit.Buildings.IsValidIndex(I) ? Edit.Buildings[I].Id : Edit.Lines.IsValidIndex(I - Edit.Buildings.Num()) ? Edit.Lines[I - Edit.Buildings.Num()].Id : FString(); Rebuild(); return; }
	if (!Edit.Building(Sel) && !Edit.Line(Sel)) { UE_LOG(LogTemp, Warning, TEXT("OTG.Structures.Edit: nothing picked")); return; }
	Change();
	const float V = FCString::Atof(*Value);
	if (Field == TEXT("out")) { Edit.Remove(Sel); Sel.Empty(); }
	else if (FOTGPlacedBuilding* B = Edit.Building(Sel))
	{
		float Lo, Hi;
		FOTGPlacedBuilding::Limits(B->Type, Lo, Hi);
		if (Field == TEXT("yaw")) B->Yaw = V;
		else if (Field == TEXT("width")) B->SetWidth(FMath::Clamp(V, Lo, Hi));
		else if (Field == TEXT("depth") && !B->IsMod()) B->Depth = FMath::Clamp(V, Lo, Hi);
		else if (Field == TEXT("storeys")) B->Storeys = FMath::Clamp(int32(V), 0, FOTGPlacedBuilding::MaxStoreys(B->Type));
		else if (Field == TEXT("seed")) B->Seed = int32(V);
		else if (Field == TEXT("style")) B->Style = FOTGPlacedBuilding::Styles().Contains(Value) ? Value : FString();
		else if (Field == TEXT("type")) B->SetType(Value);
	}
	else if (FOTGPlacedLine* L = Edit.Line(Sel))
	{
		if (Field == TEXT("look") && FOTGPlacedLine::Looks(L->Kind).Contains(Value)) { L->Look = Value; if (L->Kind == TEXT("road")) L->Width = FOTGPlacedLine::WidthFor(Value); }
		else if (Field == TEXT("width")) L->Width = FMath::Clamp(V, FOTGPlacedLine::RoadLo, FOTGPlacedLine::RoadHi);
	}
	Apply();
	Status = TEXT("Changed (not saved yet)");
	Rebuild();
}

namespace
{
	void AddRow(TSharedRef<SVerticalBox> V, const FString& Label, TSharedRef<SWidget> W)
	{
		V->AddSlot().AutoHeight().Padding(18, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(90)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W]
		];
	}
	TSharedRef<SWidget> Sized(TSharedRef<SWidget> W, float Width = 230) { return SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Width)[W]]; }
	TSharedRef<SWidget> Slide(float Lo, float Hi, TFunction<float()> Get, TFunction<void(float)> Set, TFunction<void()> Done, TFunction<FString(float)> Say)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([=]() { return FMath::Clamp((Get() - Lo) / (Hi - Lo), 0.f, 1.f); })
				.OnValueChanged_Lambda([=](float F) { Set(Lo + (Hi - Lo) * F); })
				.OnMouseCaptureEnd_Lambda([Done]() { Done(); })
				.OnControllerCaptureEnd_Lambda([Done]() { Done(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[SNew(SBox).WidthOverride(76)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([=]() { return FText::FromString(Say(Get())); })]];
	}
}

TSharedRef<SWidget> SOTGStructureDesigner::BuildingPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	const FOTGPlacedBuilding B = *Edit.Building(Sel);
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(FOTGPlacedBuilding::TypeLabel(B.Type), 15, Gold, "Bold")];
	// (a choice changed: one undo step, drawn again at once)
	auto Set = [this](TFunction<void(FOTGPlacedBuilding&)> Fn, const TCHAR* Say) {
		if (!Edit.Building(Sel)) return;
		Change();
		Fn(*Edit.Building(Sel));
		Apply();
		Status = FString(Say) + TEXT(" (not saved yet)");
		Rebuild();
	};

	// what it is
	TArray<FString> Types = FOTGPlacedBuilding::Types();
	Types.Append(otg::mods::ThingTypes());
	Types.AddUnique(B.Type);
	AddRow(V, TEXT("Type"), Sized(Dropdown(Types, B.Type, &FOTGPlacedBuilding::TypeLabel, [this, Set](const FString& K) {
		const FOTGPlacedBuilding* Had = Edit.Building(Sel);
		if (Had && Had->Type != K) Set([K](FOTGPlacedBuilding& X) { X.SetType(K); }, otg::mods::IsThing(K) ? *(TEXT("Now it's ") + FOTGPlacedBuilding::TypeLabel(K)) : *(TEXT("Now a ") + FOTGPlacedBuilding::TypeLabel(K).ToLower())); })));

	// its look
	const bool bMod = B.IsMod(), bHere = otg::mods::Thing(B.Type) != nullptr;
	if (bMod) V->AddSlot().AutoHeight().Padding(18, 6, 0, 2)[Words(!bHere ? TEXT("It's from a mod that isn't here, or is turned off, so something about its size stands in for it. Put the mod in your mods folder to see it.")
		: B.bSolid ? TEXT("It's from a mod. It keeps its look, and the ball bounces off its outline.") : TEXT("It's from a mod. It keeps its look, and the ball goes through it."))];
	else V->AddSlot().AutoHeight().Padding(18, 6, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Randomize look"), [this]() { Randomize(false); }, 14, true)]
		+ SHorizontalBox::Slot().AutoWidth()[Looks.Contains(Sel) && Looks[Sel].Num() ? StaticCastSharedRef<SWidget>(Button(TEXT("Previous look"), [this]() { Randomize(true); }, 12)) : SNullWidget::NullWidget]
	];
	if (!bMod) V->AddSlot().AutoHeight().Padding(18, 0, 0, 2)[Words(B.Type == TEXT("house") ? TEXT("Another house the same size: walls, roof, windows, porch and colors. Pick a style to keep to it.") : TEXT("Another look at the same size: walls, roof and colors."))];
	if (B.Type == TEXT("house"))
		AddRow(V, TEXT("Style"), Sized(Dropdown(FOTGPlacedBuilding::Styles(), B.Style, &FOTGPlacedBuilding::StyleLabel, [this, Set](const FString& K) {
			if (const FOTGPlacedBuilding* H = Edit.Building(Sel)) Looks.FindOrAdd(Sel).Add({ H->Seed, H->Style });
			NewStyle = K; Set([K](FOTGPlacedBuilding& X) { X.Style = K; }, TEXT("Style changed")); })));

	// its size
	if (!bMod || bHere)
	{
		const auto Sizes = FOTGPlacedBuilding::Sizes(B.Type);
		TArray<FString> Names;
		FString Cur = TEXT("Own size");
		for (const auto& S : Sizes) { Names.Add(S.Key); if (FMath::IsNearlyEqual(S.Value.X, B.Width, .05f) && FMath::IsNearlyEqual(S.Value.Y, B.Depth, .05f)) Cur = S.Key; }
		AddRow(V, TEXT("Size"), Sized(Dropdown(Names, Cur, [Sizes](const FString& K) {
			for (const auto& S : Sizes) if (S.Key == K) return FString::Printf(TEXT("%s (%g x %g m)"), *K, S.Value.X, S.Value.Y);
			return K; },
			[this, Set, Sizes](const FString& K) { for (const auto& S : Sizes) if (S.Key == K) { const FVector2f Sz = S.Value; NewSize.Add(Edit.Building(Sel)->Type, Sz); Set([Sz](FOTGPlacedBuilding& X) { X.Width = Sz.X; X.Depth = Sz.Y; }, TEXT("Size changed")); return; } })));
	}
	auto Slider = [&](const FString& Label, float Lo, float Hi, float Step, float FOTGPlacedBuilding::* Field, const TCHAR* Unit) {
		const FString U = Unit;
		AddRow(V, Label, Slide(Lo, Hi, [this, Field]() { const FOTGPlacedBuilding* X = Edit.Building(Sel); return X ? X->*Field : 0.f; },
			[this, Field, Step](float F) { if (!Edit.Building(Sel)) return; if (!bSliding) { bSliding = true; Change(); } Edit.Building(Sel)->*Field = FMath::RoundToFloat(F / Step) * Step; },
			[this]() {
				if (!bSliding) return;
				bSliding = false;
				if (const FOTGPlacedBuilding* X = Edit.Building(Sel)) { NewSize.Add(X->Type, FVector2f(X->Width, X->Depth)); NewYaw = X->Yaw; }
				Apply(); Status = TEXT("Changed (not saved yet)"); Rebuild();
			},
			[U](float F) { return FString::Printf(TEXT("%g%s"), F, *U); }));
	};
	float Lo, Hi;
	FOTGPlacedBuilding::Limits(B.Type, Lo, Hi);
	if (!bMod)
	{
		Slider(TEXT("Width"), Lo, Hi, 0.5f, &FOTGPlacedBuilding::Width, TEXT(" m"));
		Slider(TEXT("Depth"), Lo, Hi, 0.5f, &FOTGPlacedBuilding::Depth, TEXT(" m"));
	}
	else if (bHere)   // (in proportion, from a quarter to four times what it was made)
		AddRow(V, TEXT("Scale"), Slide(-2, 2, [this]() { const FOTGPlacedBuilding* X = Edit.Building(Sel); return X ? FMath::Log2(FMath::Max(X->ModSize(), 0.01f)) : 0.f; },
			[this](float F) {
				FOTGPlacedBuilding* X = Edit.Building(Sel);
				if (!X || X->ModSize() <= 0) return;
				if (!bSliding) { bSliding = true; Change(); X = Edit.Building(Sel); }
				X->SetWidth(X->Width / X->ModSize() * FMath::RoundToFloat(FMath::Pow(2.f, F) * 20) / 20);
			},
			[this]() {
				if (!bSliding) return;
				bSliding = false;
				if (const FOTGPlacedBuilding* X = Edit.Building(Sel)) NewSize.Add(X->Type, FVector2f(X->Width, X->Depth));
				Apply(); Status = TEXT("Changed (not saved yet)"); Rebuild();
			},
			[](float F) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(FMath::Pow(2.f, F) * 100)); }));
	if (const int32 Max = FOTGPlacedBuilding::MaxStoreys(B.Type); Max > 1)
	{
		TArray<FString> Opts;
		for (int32 i = 0; i <= Max; i++) Opts.Add(FString::FromInt(i));
		AddRow(V, TEXT("Floors"), Sized(Dropdown(Opts, FString::FromInt(B.Storeys), [](const FString& K) { return K == TEXT("0") ? FString(TEXT("To suit its look")) : K; },
			[this, Set](const FString& K) { NewStoreys = FCString::Atoi(*K); Set([K](FOTGPlacedBuilding& X) { X.Storeys = FCString::Atoi(*K); }, TEXT("Floors changed")); })));
	}
	Slider(TEXT("Turn"), 0, 360, 5, &FOTGPlacedBuilding::Yaw, TEXT("°"));

	V->AddSlot().AutoHeight().Padding(18, 8, 0, 0)
	[
		SNew(SWrapBox).UseAllottedSize(true)
		+ SWrapBox::Slot().Padding(0, 0, 6, 4)[Button(Tool == ETool::Move ? TEXT("Click where it goes") : TEXT("Move"), [this]() { Tool = Tool == ETool::Move ? ETool::Pick : ETool::Move; Status = Tool == ETool::Move ? TEXT("Click on the ground where its middle should be") : TEXT(""); Rebuild(); }, 12, Tool == ETool::Move)]
		+ SWrapBox::Slot().Padding(0, 0, 6, 4)[Button(TEXT("Quarter turn"), [Set, this]() { Set([](FOTGPlacedBuilding& X) { X.Yaw = FMath::Fmod(X.Yaw + 90.f, 360.f); }, TEXT("Turned")); }, 12)]
		+ SWrapBox::Slot().Padding(0, 0, 6, 4)[Button(TEXT("Another beside it"), [this]() {
			if (!Edit.Building(Sel)) return;
			Change();
			FOTGPlacedBuilding N = *Edit.Building(Sel);
			N.Id = FOTGStructures::NewId();
			N.Seed = FMath::RandRange(1, MAX_int32 - 1);
			const FVector2D P = N.At() + N.Right() * (N.Width + 5);
			N.X = P.X; N.Z = P.Y;
			Edit.Buildings.Add(N);
			Sel = N.Id;
			Apply(); Status = N.IsMod() ? TEXT("Another one (not saved yet)") : TEXT("Another one, its own look (not saved yet)"); Rebuild();
		}, 12)]
		+ SWrapBox::Slot().Padding(0, 0, 6, 4)[Button(TEXT("Take it out"), [this]() { Change(); Edit.Remove(Sel); Sel.Empty(); Tool = ETool::Pick; Apply(); Status = TEXT("Taken out (not saved yet)"); Rebuild(); }, 12)]
		+ SWrapBox::Slot().Padding(0, 0, 0, 4)[Button(TEXT("Done"), [this]() { Sel.Empty(); Finish(FString()); }, 12)]
	];
	return V;
}

TSharedRef<SWidget> SOTGStructureDesigner::LinePanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	const FOTGPlacedLine L = *Edit.Line(Sel);
	const bool bDrawing = Drawing == Sel;
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(FOTGPlacedLine::KindLabel(L.Kind), 15, Gold, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(FString::Printf(TEXT("%d m"), FMath::RoundToInt(L.Length())), 12, Soft)]
	];
	if (L.Kind != TEXT("track"))
		AddRow(V, L.Kind == TEXT("road") ? TEXT("Kind") : TEXT("Style"), Sized(Dropdown(FOTGPlacedLine::Looks(L.Kind), L.Look, &FOTGPlacedLine::LookLabel, [this](const FString& K) {
			if (!Edit.Line(Sel)) return;
			Change();
			FOTGPlacedLine* X = Edit.Line(Sel);
			X->Look = K;
			if (X->Kind == TEXT("road")) { X->Width = FOTGPlacedLine::WidthFor(K); X->bLines = K != TEXT("drive"); }
			NewLook.Add(X->Kind, K);
			Apply(); Status = TEXT("Changed (not saved yet)"); Rebuild();
		})));
	if (L.Kind == TEXT("road"))
	{
		AddRow(V, TEXT("Width"), Slide(FOTGPlacedLine::RoadLo, FOTGPlacedLine::RoadHi, [this]() { const FOTGPlacedLine* X = Edit.Line(Sel); return X ? X->Width : 0.f; },
			[this](float F) { if (!Edit.Line(Sel)) return; if (!bSliding) { bSliding = true; Change(); } Edit.Line(Sel)->Width = FMath::RoundToFloat(F * 5) / 5; },
			[this]() { if (!bSliding) return; bSliding = false; Apply(); Status = TEXT("Changed (not saved yet)"); Rebuild(); },
			[](float F) { return FString::Printf(TEXT("%.1f m"), F); }));
		if (L.Look != TEXT("drive"))
			AddRow(V, TEXT("Lines"), Check(TEXT("Painted lines"), L.bLines, [this](bool b) { if (!Edit.Line(Sel)) return; Change(); Edit.Line(Sel)->bLines = b; Apply(); Rebuild(); }));
	}
	TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
	if (bDrawing) W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Finish"), [this]() { Finish(TEXT("Finished (not saved yet)")); }, 13, true)];
	else W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Carry it on"), [this]() { if (const FOTGPlacedLine* X = Edit.Line(Sel)) { What = X->Kind; Tool = ETool::Add; Drawing = Sel; bFirst = false; Status = TEXT("Click where it goes next"); Rebuild(); } }, 12)];
	if (L.Pts.Num() > 2) W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Take back the last point"), [this]() { if (!Edit.Line(Sel)) return; Change(); Edit.Line(Sel)->Pts.Pop(); Apply(); Rebuild(); }, 12)];
	W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Take it out"), [this]() { Change(); Edit.Remove(Sel); Sel.Empty(); Apply(); Finish(TEXT("Taken out (not saved yet)")); }, 12)];
	if (!bDrawing) W->AddSlot().Padding(0, 0, 0, 4)[Button(TEXT("Done"), [this]() { Sel.Empty(); Finish(FString()); }, 12)];
	V->AddSlot().AutoHeight().Padding(18, 8, 0, 0)[W];
	return V;
}

TSharedRef<SWidget> SOTGStructureDesigner::MapPanel()
{
	const int32 I = MapAt();
	if (I < 0) return SNullWidget::NullWidget;
	const FOTGCourseProps::FMapBuilding& M = Course->MapBuildings()[I];
	const bool bOut = Edit.IsGone(M.Key);
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(FOTGPlacedBuilding::TypeLabel(M.Type), 15, Gold, "Bold")];
	V->AddSlot().AutoHeight().Padding(18, 0, 0, 0)[Words(bOut ? TEXT("It came with the course, and it's taken out.")
		: TEXT("It came with the course. Take it out, or press Make it mine to swap it for one of yours in the same place, which you can move, turn, size and give other looks."))];
	TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
	if (bOut) W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Put it back"), [this]() { PutBackMap(); }, 13, true)];
	else
	{
		W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Make it mine"), [this]() { MakeMine(); }, 13, true)];
		W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Take it out"), [this]() { TakeOutMap(); }, 12)];
	}
	W->AddSlot().Padding(0, 0, 0, 4)[Button(TEXT("Done"), [this]() { Pick(FString()); Finish(FString()); }, 12)];
	V->AddSlot().AutoHeight().Padding(18, 8, 0, 0)[W];
	return V;
}

void SOTGStructureDesigner::Rebuild()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Structures"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("seen at once  ·  R: close"), 12, Soft)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Undo"), [this]() { Undo(); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Redo"), [this]() { Redo(); }, 12)]
	];
	if (!Course.IsValid()) { V->AddSlot().AutoHeight()[Words(TEXT("Only on a course."))]; Body->SetContent(Box(V, FMargin(14, 10), Solid)); return; }

	// what to put up
	TArray<FString> All = FOTGPlacedBuilding::Types();
	All.Append(FOTGPlacedLine::Kinds());
	All.Append(otg::mods::ThingTypes());
	if (!All.Contains(What)) What = All[0];   // (a mod's, turned off since)
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(190)[Dropdown(All, What, &WhatLabel, [this](const FString& K) { What = K; SetTool(ETool::Add); }, 13)]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(IsLine() ? TEXT("Draw it") : TEXT("Place it"), [this]() { SetTool(Tool == ETool::Add ? ETool::Pick : ETool::Add); }, 13, Tool == ETool::Add)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Pick one"), [this]() { SetTool(ETool::Pick); }, 13, Tool == ETool::Pick)]
	];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Words(Tool == ETool::Move ? TEXT("Click on the ground where its middle should be.")
		: Tool == ETool::Pick ? TEXT("Click any building, or a fence, road or track you put up, to change it or take it out. Buildings, fences and rails stop the ball; it bounces and rolls on roads.")
		: IsLine() ? TEXT("Click where it starts, then each point it goes through. Roads and tracks curve through their points. Finish when it's done.")
		: otg::mods::IsThing(What) ? TEXT("Click on the ground where it goes. You can turn it, move it and change its size after.")
		: TEXT("Click on the ground where it goes: it's built at once, and you can turn it, size it and give it other looks."))];
	// (the look the next line gets, before it's drawn)
	if (Tool == ETool::Add && IsLine() && What != TEXT("track") && !Edit.Line(Drawing))
	{
		const FString* Own = NewLook.Find(What);
		AddRow(V, What == TEXT("road") ? TEXT("Kind") : TEXT("Style"), Sized(Dropdown(FOTGPlacedLine::Looks(What), Own ? *Own : FOTGPlacedLine::Looks(What)[0], &FOTGPlacedLine::LookLabel, [this](const FString& K) { NewLook.Add(What, K); Rebuild(); })));
	}
	if (Edit.Building(Sel)) V->AddSlot().AutoHeight()[BuildingPanel()];
	else if (Edit.Line(Sel)) V->AddSlot().AutoHeight()[LinePanel()];
	else if (MapAt() >= 0) V->AddSlot().AutoHeight()[MapPanel()];

	// everything put up, to pick
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("On this course"), 15, Gold, "Bold")];
	if (!Edit.Buildings.Num() && !Edit.Lines.Num()) V->AddSlot().AutoHeight().Padding(18, 0, 0, 0)[Text(TEXT("Nothing of yours yet"), 12, Soft)];
	else
	{
		// (a dropdown: a course can have dozens)
		TArray<FString> Ids = { TEXT("") };
		TMap<FString, FString> Names;
		Names.Add(TEXT(""), TEXT("Pick from the list"));
		TMap<FString, int32> N;
		for (const FOTGPlacedBuilding& B : Edit.Buildings) { const FString L = FOTGPlacedBuilding::TypeLabel(B.Type); Ids.Add(B.Id); Names.Add(B.Id, FString::Printf(TEXT("%s %d"), *L, ++N.FindOrAdd(L))); }
		for (const FOTGPlacedLine& X : Edit.Lines) { const FString L = FOTGPlacedLine::KindLabel(X.Kind); Ids.Add(X.Id); Names.Add(X.Id, FString::Printf(TEXT("%s %d (%d m)"), *L, ++N.FindOrAdd(L), FMath::RoundToInt(X.Length()))); }
		V->AddSlot().AutoHeight().Padding(18, 0, 0, 0)[SNew(SBox).HAlign(HAlign_Left)[SNew(SBox).WidthOverride(240)[Dropdown(Ids, Sel, [Names](const FString& K) { const FString* L = Names.Find(K); return L ? *L : K; },
			[this](const FString& K) { Tool = ETool::Pick; bFirst = false; Drawing.Empty(); Pick(K); Status.Empty(); Rebuild(); })]]];
	}
	// (the course's own taken out, to find one again: picked, it's outlined where it stood)
	{
		TArray<FString> Keys = { FString() };
		TMap<FString, FString> Names;
		TMap<FString, int32> N;
		for (const FOTGCourseProps::FMapBuilding& B : Course->MapBuildings())
			if (Edit.IsGone(B.Key)) { const FString L = FOTGPlacedBuilding::TypeLabel(B.Type); Keys.Add(B.Key); Names.Add(B.Key, FString::Printf(TEXT("%s %d"), *L, ++N.FindOrAdd(L))); }
		if (Keys.Num() > 1)
			AddRow(V, TEXT("Taken out"), Sized(Dropdown(Keys, Names.Contains(SelMap) ? SelMap : FString(), [Names, Total = Keys.Num() - 1](const FString& K) { const FString* L = Names.Find(K); return L ? *L : FString::Printf(TEXT("%d of the course's own"), Total); },
				[this](const FString& K) { Tool = ETool::Pick; bFirst = false; Drawing.Empty(); Pick(FString()); SelMap = K; Status.Empty(); Rebuild(); })));
	}

	V->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Save for this course"), [this]() {
			FString Where;
			const bool bOk = Course.IsValid() && Course->SaveStructures(&Where);
			if (bOk) { Edit = Course->Structures(); if (OnChanged) OnChanged(); Tool = ETool::Pick; bFirst = false; Drawing.Empty(); }
			Status = bOk ? FString(TEXT("Saved: the course has these from now on, on the course editor's map too")) : FString(TEXT("Couldn't save ")) + Where;
			Rebuild();
		}, 13, true)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("As saved"), [this]() {
			if (!Course.IsValid()) return;
			Change();
			Edit = Course->SavedStructures();
			Pick(FString());
			Apply();
			Finish(TEXT("Back as they were saved (Undo goes back)"));
		}, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(480).Text(FText::FromString(Status))];
	Body->SetContent(Box(V, FMargin(14, 10), Solid));
}
