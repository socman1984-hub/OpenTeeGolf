// The course editor's own buildings, fences, roads and train tracks (the Buildings, roads tab): put on
// the map, drawn, picked, changed - the same list as the structure designer's in a round (R,
// SOTGStructureDesigner.h), kept in the course's game folder (structures.json, OTGStructures.h) and
// saved with the editor's Save. (The map's side - drawing them, dragging - is in SOTGEditCanvas.cpp)

#include "UI/Editor/SOTGEditorShared.h"
#include "App/OTGMods.h"

void SOTGCourseEditor::PutBuilding(const FVector2D& P)
{
	Change();
	FOTGPlacedBuilding B;
	B.Id = FOTGStructures::NewId();
	B.Type = ModeKey;
	B.X = P.X; B.Z = P.Y;
	const FVector2f Sz = FOTGPlacedBuilding::Sizes(B.Type)[1].Value;
	const FVector2f* Own = StructSize.Find(B.Type);
	B.Width = Own ? Own->X : Sz.X; B.Depth = Own ? Own->Y : Sz.Y;
	B.FromMod(false);
	B.Yaw = StructYaw;
	B.Seed = FMath::RandRange(1, MAX_int32 - 1);
	Struct.Buildings.Add(B);
	ClearPick();
	SelPlaced = B.Id;
	Status = FString::Printf(TEXT("%s placed: drag it to move it, its round handle to turn it"), *FOTGPlacedBuilding::TypeLabel(B.Type));
	SetMode(EMode::None);
}

// (Kind: my:building, ModeKey its type; or my:fence, my:road, my:track, ModeKey its look)
bool SOTGCourseEditor::FinishStructure(const TArray<FVector2D>& P)
{
	const bool bBuilding = ModeKind == TEXT("my:building");
	if (P.Num() < (bBuilding ? 3 : 2)) { Status = bBuilding ? TEXT("A building needs at least 3 corners") : TEXT("It needs at least 2 points"); Changed(); return false; }
	Change();
	ClearPick();
	if (bBuilding)
	{
		FOTGPlacedBuilding B;
		B.Id = FOTGStructures::NewId();
		B.Type = ModeKey;
		B.FromOutline(P);
		B.Seed = FMath::RandRange(1, MAX_int32 - 1);
		Struct.Buildings.Add(B);
		SelPlaced = B.Id;
	}
	else
	{
		FOTGPlacedLine L;
		L.Id = FOTGStructures::NewId();
		L.Kind = ModeKind.Mid(3);
		L.Look = FOTGPlacedLine::Looks(L.Kind).Contains(ModeKey) ? ModeKey : FOTGPlacedLine::Looks(L.Kind)[0];
		L.Width = FOTGPlacedLine::WidthFor(L.Look);
		L.bLines = L.Look != TEXT("drive");
		L.Pts = P;
		Struct.Lines.Add(L);
		SelPlaced = L.Id;
	}
	SetMode(EMode::None);
	return true;
}

// What's in the file since it was read here (a round's designer) kept: only this editor's own changes
// are written over it
bool SOTGCourseEditor::SaveStructures()
{
	if (GameDir.IsEmpty()) return Struct.Same(StructSaved);
	if (Struct.Same(StructSaved)) return true;
	FOTGStructures Now;
	if (!FOTGStructures::SaveMerged(GameDir, StructSaved, Struct, Now)) return false;
	Struct = StructSaved = Now;
	if (!Struct.Building(SelPlaced) && !Struct.Line(SelPlaced)) SelPlaced.Empty();
	if (UGameInstance* G = GI()) if (UOTGCourseSubsystem* C = G->GetSubsystem<UOTGCourseSubsystem>()) C->LastExport = nullptr;
	return true;
}

// The tools (on the Buildings, roads tab)
TSharedRef<SWidget> SOTGCourseEditor::StructurePanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	TArray<FString> All = FOTGPlacedBuilding::Types();
	All.Append(FOTGPlacedLine::Kinds());
	All.Append(otg::mods::ThingTypes());
	if (!All.Contains(StructWhat)) StructWhat = All[0];   // (a mod's, turned off since)
	auto IsLine = [](const FString& K) { return FOTGPlacedLine::Kinds().Contains(K); };
	auto Name = [IsLine](const FString& K) { return IsLine(K) ? FOTGPlacedLine::KindLabel(K) : FOTGPlacedBuilding::TypeLabel(K); };
	V->AddSlot().AutoHeight()[Row(TEXT("Add a"), Dropdown(All, StructWhat, Name, [this](const FString& K) { StructWhat = K; SetMode(EMode::None); }))];
	const bool bLine = IsLine(StructWhat);
	const FString Kind = TEXT("my:") + (bLine ? StructWhat : FString(TEXT("building")));
	if (bLine && StructWhat != TEXT("track"))
	{
		const FString* Own = StructLook.Find(StructWhat);
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(StructWhat == TEXT("road") ? TEXT("Kind") : TEXT("Style"), Dropdown(FOTGPlacedLine::Looks(StructWhat), Own ? *Own : FOTGPlacedLine::Looks(StructWhat)[0], &FOTGPlacedLine::LookLabel,
			[this](const FString& K) { StructLook.Add(StructWhat, K); if (Mode == EMode::Draw) ModeKey = K; Changed(); }))];
	}
	const bool bDrawing = Mode == EMode::Draw && ModeKind == Kind;
	TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
	if (!bLine) W->AddSlot().Padding(0, 0, 6, 4)[Button(TEXT("Place it"), [this]() { SetMode(Mode == EMode::PutBuilding ? EMode::None : EMode::PutBuilding, FString(), StructWhat); }, 12, Mode == EMode::PutBuilding)];
	if (!otg::mods::IsThing(StructWhat)) W->AddSlot().Padding(0, 0, 6, 4)[Button(bLine ? TEXT("Draw it") : TEXT("Draw its outline"), [this, Kind, bLine, bDrawing]() {
		const FString* Own = StructLook.Find(StructWhat);
		if (bDrawing) SetMode(EMode::None);
		else SetMode(EMode::Draw, Kind, bLine ? (Own ? *Own : FOTGPlacedLine::Looks(StructWhat)[0]) : StructWhat);
	}, 12, bDrawing)];
	if (bDrawing) W->AddSlot().Padding(0, 0, 0, 4)[Button(TEXT("Finish"), [this]() { FinishDraw(); }, 12)];
	V->AddSlot().AutoHeight().Padding(0, 4)[W];
	V->AddSlot().AutoHeight()[Note(Mode == EMode::PutBuilding ? TEXT("Click the map where its middle goes.")
		: bDrawing ? (bLine ? TEXT("Click each point it goes through; double-click, Enter or Finish ends it. Backspace takes back the last point.") : TEXT("Click each corner; double-click, Enter or Finish closes it. Backspace takes back the last one."))
		: TEXT("Yours are drawn with a blue edge. They're the same ones as on the Structures tab of the course designer (R in a round): add or change them in either."))];
	if (!Struct.IsEmpty())
	{
		TArray<FString> Ids = { FString() };
		TMap<FString, FString> Names;
		TMap<FString, int32> N;
		for (const FOTGPlacedBuilding& B : Struct.Buildings) { const FString L = FOTGPlacedBuilding::TypeLabel(B.Type); Ids.Add(B.Id); Names.Add(B.Id, FString::Printf(TEXT("%s %d"), *L, ++N.FindOrAdd(L))); }
		for (const FOTGPlacedLine& X : Struct.Lines) { const FString L = FOTGPlacedLine::KindLabel(X.Kind); Ids.Add(X.Id); Names.Add(X.Id, FString::Printf(TEXT("%s %d (%d m)"), *L, ++N.FindOrAdd(L), FMath::RoundToInt(X.Length()))); }
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Row(TEXT("Yours"), Dropdown(Ids, SelPlaced, [Names, Total = Ids.Num() - 1](const FString& K) { const FString* L = Names.Find(K); return L ? *L : FString::Printf(TEXT("%d on the map"), Total); },
			[this](const FString& K) {
				ClearPick();
				SelPlaced = K;
				TArray<FVector2D> P;
				if (const FOTGPlacedBuilding* B = Struct.Building(K)) P = B->Footprint();
				else if (const FOTGPlacedLine* L = Struct.Line(K)) P = L->Pts;
				if (P.Num() && Canvas.IsValid()) Canvas->Fit(P, 60);
				Changed();
			}))];
	}
	return Section(TEXT("Your own structures"), V);
}

// The picked one's panel
TSharedRef<SWidget> SOTGCourseEditor::PlacedPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	auto Num = [this](float Lo, float Hi, float Step, float Cur, TFunction<void(float)> Set) {
		return SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(110)[
			SNew(SSpinBox<float>).Font(Font(12)).MinValue(Lo).MaxValue(Hi).Delta(Step).MinDesiredWidth(90).Value(Cur)
			.OnBeginSliderMovement_Lambda([this]() { Change(); bStructSlide = true; })
			.OnValueChanged_Lambda([this, Set](float F) { if (bStructSlide) Set(F); })
			.OnEndSliderMovement_Lambda([this, Set](float F) { Set(F); bStructSlide = false; Changed(); })
			.OnValueCommitted_Lambda([this, Set, Cur](float F, ETextCommit::Type) { if (bStructSlide || FMath::IsNearlyEqual(F, Cur, 0.001f)) return; Change(); Set(F); Changed(); })]];
	};
	if (const FOTGPlacedBuilding* Bp = Struct.Building(SelPlaced))
	{
		const FOTGPlacedBuilding B = *Bp;
		const FString Id2 = B.Id;
		auto Set = [this, Id2](TFunction<void(FOTGPlacedBuilding&)> Fn) { if (!Struct.Building(Id2)) return; Change(); Fn(*Struct.Building(Id2)); Changed(); };
		const bool bMod = B.IsMod(), bHere = otg::mods::Thing(B.Type) != nullptr;
		TArray<FString> Types = FOTGPlacedBuilding::Types();
		Types.Append(otg::mods::ThingTypes());
		Types.AddUnique(B.Type);
		V->AddSlot().AutoHeight()[Row(TEXT("It's a"), Dropdown(Types, B.Type, &FOTGPlacedBuilding::TypeLabel, [Set](const FString& K) { Set([K](FOTGPlacedBuilding& X) { X.SetType(K); }); }))];
		const auto Sizes = FOTGPlacedBuilding::Sizes(B.Type);
		TArray<FString> Names;
		FString Cur = TEXT("Own size");
		for (const auto& S : Sizes) { Names.Add(S.Key); if (FMath::IsNearlyEqual(S.Value.X, B.Width, .05f) && FMath::IsNearlyEqual(S.Value.Y, B.Depth, .05f)) Cur = S.Key; }
		if (!bMod || bHere) V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Size"), Dropdown(Names, Cur, [Sizes](const FString& K) { for (const auto& S : Sizes) if (S.Key == K) return FString::Printf(TEXT("%s (%g x %g m)"), *K, S.Value.X, S.Value.Y); return K; },
			[this, Set, Sizes, B](const FString& K) { for (const auto& S : Sizes) if (S.Key == K) { const FVector2f Sz = S.Value; StructSize.Add(B.Type, Sz); Set([Sz](FOTGPlacedBuilding& X) { X.Width = Sz.X; X.Depth = Sz.Y; }); return; } }))];
		float Lo, Hi;
		FOTGPlacedBuilding::Limits(B.Type, Lo, Hi);
		if (bMod && bHere) V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Scale (%)"), Num(25, 400, 5, FMath::RoundToFloat(B.ModSize() * 100), [this, Id2](float F) { if (FOTGPlacedBuilding* X = Struct.Building(Id2); X && X->ModSize() > 0) X->SetWidth(X->Width / X->ModSize() * F / 100); }))];
		if (!bMod) V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Width (m)"), Num(Lo, Hi, 0.5f, B.Width, [this, Id2](float F) { if (FOTGPlacedBuilding* X = Struct.Building(Id2)) X->Width = F; }))];
		if (!bMod) V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Depth (m)"), Num(Lo, Hi, 0.5f, B.Depth, [this, Id2](float F) { if (FOTGPlacedBuilding* X = Struct.Building(Id2)) X->Depth = F; }))];
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Turned (°)"), Num(0, 360, 1, B.Yaw, [this, Id2](float F) { if (FOTGPlacedBuilding* X = Struct.Building(Id2)) { X->Yaw = F; StructYaw = F; } }))];
		if (const int32 Max = FOTGPlacedBuilding::MaxStoreys(B.Type); Max > 1)
		{
			TArray<FString> Opts;
			for (int32 i = 0; i <= Max; i++) Opts.Add(FString::FromInt(i));
			V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Floors"), Dropdown(Opts, FString::FromInt(B.Storeys), [](const FString& K) { return K == TEXT("0") ? FString(TEXT("To suit its look")) : K; }, [Set](const FString& K) { Set([K](FOTGPlacedBuilding& X) { X.Storeys = FCString::Atoi(*K); }); }))];
		}
		if (B.Type == TEXT("house"))
			V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Style"), Dropdown(FOTGPlacedBuilding::Styles(), B.Style, &FOTGPlacedBuilding::StyleLabel, [Set](const FString& K) { Set([K](FOTGPlacedBuilding& X) { X.Style = K; }); }))];
		V->AddSlot().AutoHeight()[Note(bMod ? (bHere ? TEXT("It's from a mod. Drag it to move it, its round handle to turn it (that side is its front).") : TEXT("It's from a mod that isn't here, or is turned off: something about its size stands in for it in a round."))
			: TEXT("Drag it to move it, its round handle to turn it (that side is its front). Its walls, roof and colors are best picked where you can see them: in a round, R, Structures, Randomize look."))];
		V->AddSlot().AutoHeight().Padding(0, 4)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(0, 0, 6, 4)[bMod ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Button(TEXT("Randomize look"), [this, Set]() { Set([](FOTGPlacedBuilding& X) { X.Seed = FMath::RandRange(1, MAX_int32 - 1); }); Status = TEXT("It has another look: see it in a round"); Changed(); }, 12))]
			+ SWrapBox::Slot().Padding(0, 0, 0, 4)[Button(TEXT("Delete building"), [this]() { DeleteSelected(); }, 12)]
		];
		return Section(TEXT("Your building"), V);
	}
	const FOTGPlacedLine* Lp = Struct.Line(SelPlaced);
	if (!Lp) return SNullWidget::NullWidget;
	const FOTGPlacedLine L = *Lp;
	const FString Id2 = L.Id;
	if (L.Kind != TEXT("track"))
		V->AddSlot().AutoHeight()[Row(L.Kind == TEXT("road") ? TEXT("Kind") : TEXT("Style"), Dropdown(FOTGPlacedLine::Looks(L.Kind), L.Look, &FOTGPlacedLine::LookLabel, [this, Id2](const FString& K) {
			if (!Struct.Line(Id2)) return;
			Change();
			FOTGPlacedLine* X = Struct.Line(Id2);
			X->Look = K;
			if (X->Kind == TEXT("road")) { X->Width = FOTGPlacedLine::WidthFor(K); X->bLines = K != TEXT("drive"); }
			StructLook.Add(X->Kind, K);
			Changed();
		}))];
	if (L.Kind == TEXT("road"))
	{
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Width (m)"), Num(FOTGPlacedLine::RoadLo, FOTGPlacedLine::RoadHi, 0.1f, L.Width, [this, Id2](float F) { if (FOTGPlacedLine* X = Struct.Line(Id2)) X->Width = F; }))];
		if (L.Look != TEXT("drive"))
			V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Lines"), Check(TEXT("Painted lines"), L.bLines, [this, Id2](bool b) { if (!Struct.Line(Id2)) return; Change(); Struct.Line(Id2)->bLines = b; Changed(); }))];
	}
	V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("%d m long. Drag its points to move them, a small one between two to add another; right-click a point to take it out."), FMath::RoundToInt(L.Length())))];
	V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("Delete ") + FOTGPlacedLine::KindLabel(L.Kind).ToLower(), [this]() { DeleteSelected(); }, 12)];
	return Section(TEXT("Your ") + FOTGPlacedLine::KindLabel(L.Kind).ToLower(), V);
}

// (-editorteststructures=X,Z: a house, a barn drawn as an L, a fence, a road and a track put there as
// clicks would, the road picked; saved unless -editortestnosave)
void SOTGCourseEditor::StructTest(const FVector2D& P)
{
	auto Draw = [this](const TCHAR* Kind, const TCHAR* Key, const TArray<FVector2D>& Pts) { SetMode(EMode::Draw, Kind, Key); DrawPts = Pts; FinishDraw(); };
	SetMode(EMode::PutBuilding, FString(), TEXT("house"));
	PutBuilding(P);
	Draw(TEXT("my:building"), TEXT("barn"), { P + FVector2D(30, 0), P + FVector2D(56, 0), P + FVector2D(56, 12), P + FVector2D(42, 12), P + FVector2D(42, 22), P + FVector2D(30, 22) });
	Draw(TEXT("my:fence"), TEXT("picket"), { P + FVector2D(-15, -14), P + FVector2D(15, -14), P + FVector2D(20, -8) });
	Draw(TEXT("my:track"), TEXT("track"), { P + FVector2D(-60, 45), P + FVector2D(0, 40), P + FVector2D(70, 55) });
	Draw(TEXT("my:road"), TEXT("main"), { P + FVector2D(-60, -30), P + FVector2D(0, -25), P + FVector2D(70, -45) });
	UE_LOG(LogTemp, Display, TEXT("editortest structures: %d buildings, %d lines; %s"), Struct.Buildings.Num(), Struct.Lines.Num(), *FString::Join(ChangeList(), TEXT(" | ")));
	// (-editortestother: a shed put in the file meanwhile, and what was first there taken out of it, as the
	// designer in a round would: the save keeps both sides' changes)
	if (FParse::Param(FCommandLine::Get(), TEXT("editortestother")) && !GameDir.IsEmpty())
	{
		FOTGStructures O = FOTGStructures::Load(GameDir);
		if (O.Lines.Num()) O.Lines.RemoveAt(0);
		FOTGPlacedBuilding B;
		B.Id = TEXT("other"); B.Type = TEXT("shed"); B.Width = 5; B.Depth = 4;
		B.X = P.X - 25; B.Z = P.Y;
		O.Buildings.Add(B);
		O.Save(GameDir);
		const int32 B0 = Struct.Buildings.Num(), L0 = Struct.Lines.Num();
		SaveStructures();
		const FOTGStructures Now = FOTGStructures::Load(GameDir);
		UE_LOG(LogTemp, Display, TEXT("editortest structures: here %d buildings %d lines; the file changed to %d and %d; saved together %d and %d (the shed %s), the same here: %s"),
			B0, L0, O.Buildings.Num(), O.Lines.Num(), Now.Buildings.Num(), Now.Lines.Num(), Now.Building(TEXT("other")) ? TEXT("in") : TEXT("lost"), Now.Same(Struct) ? TEXT("yes") : TEXT("no"));
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("editortestnosave"))) Save(0);
}
