// The course editor's panels (see SOTGCourseEditor.h): the top bar, the course, the hole, the shape,
// the selection, trees, plants, grass and buildings.

#include "UI/Editor/SOTGCourseEditor.h"

#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Course/OTGTextures.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "World/OTGTreeDesign.h"
#include "Course/OTGQuickUpdate.h"
#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "World/OTGCourseParts.h"
#include "World/OTGCourseDefaults.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Framework/Application/SlateApplication.h"

using namespace otg::ui;

#include "UI/Editor/SOTGEditorShared.h"

void SOTGCourseEditor::Rebuild()
{
	PanelBuilt = PanelKey;
	if (Top.IsValid()) Top->SetContent(TopBar());
	if (!Side.IsValid()) return;
	if (!bLoaded) { Side->SetContent(SNullWidget::NullWidget); return; }
	// the tabs: one section at a time, no scrolling past the others
	static const TCHAR* Names[] = { TEXT("Hole"), TEXT("Shapes"), TEXT("Trees"), TEXT("Tall grass"), TEXT("Course"), TEXT("Grass"), TEXT("Plants"), TEXT("Buildings, roads"), TEXT("AI assistant"), TEXT("Versions") };
	TSharedRef<SWrapBox> Tabs = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 t = 0; t < UE_ARRAY_COUNT(Names); t++)
		Tabs->AddSlot().Padding(0, 0, 4, 4)[Button(Names[t], [this, t]() { Tab = t; if (t == HistoryTab) bHistKnown = false; Changed(); }, 13, Tab == t)];
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	auto Add = [&](TSharedRef<SWidget> W) { V->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[W]; };
	// (what's picked on the map, over the tab: only while something is)
	const bool bPicked = Src.Shapes.IsValidIndex(SelShape) || Src.UserTrees.IsValidIndex(SelTree) || Found.IsValidIndex(SelFound) || SelMany.Num()
		|| Src.RemovedTrees.IsValidIndex(SelRemoved) || Buildings.IsValidIndex(SelBuilding) || Roads.IsValidIndex(SelRoad);
	if (bPicked) Add(SelectionPanel());
	switch (Tab)
	{
	case 0: Add(HolePanel()); break;
	case 1: if (ReviewCount(true)) Add(ReviewPanel()); Add(ShapePanel()); break;
	case 2: Add(ForestPanel()); Add(TreePanel()); break;
	case 3: Add(BiomePanel()); Add(GrassPanel()); break;
	case 4: Add(CoursePanel()); break;
	case 5: Add(TurfPanel()); break;
	case 6: Add(PlantPanel()); break;
	case AssistTab: Add(AssistantPanel()); break;
	case HistoryTab: Add(HistoryPanel()); break;
	default: Add(BuildingPanel()); break;
	}
	if (!bPicked)
		Add(Note(TEXT("Click something on the map to pick it: a shape, a tree, a building, a road. Delete takes it out. Shift-drag a box round found trees. The mouse wheel zooms; drag (or right-drag) moves the map.")));
	// (built again after every click: the same tab stays scrolled where it was, not back at its top)
	float Was = SideScroll.IsValid() && SideScrollTab == Tab ? SideScroll->GetScrollOffset() : 0.f;
	// (-editortestscroll=N: the side panel scrolled N down, for a test's screenshot of what's further down)
	if (float At = 0; FParse::Value(FCommandLine::Get(), TEXT("editortestscroll="), At) && SideScrollTab != Tab) Was = At;
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox) + SScrollBox::Slot()[V];
	Scroll->SetScrollOffset(Was);
	SideScroll = Scroll;
	SideScrollTab = Tab;
	Side->SetContent(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Box(Tabs, FMargin(8, 8, 4, 4), Solid)]
		+ SVerticalBox::Slot().AutoHeight()[Tab == 5 && bLoaded ? TurfPinned() : SNullWidget::NullWidget]
		+ SVerticalBox::Slot().FillHeight(1)[Scroll]);
}

TSharedRef<SWidget> SOTGCourseEditor::TopBar()
{
	auto Hint = [this]() -> FString {
		switch (Mode)
		{
		case EMode::Place: return FString::Printf(TEXT("Click the map to place: %s %s  (Esc to cancel)"), *ModeKind, *ModeKey);
		case EMode::Draw: return FString::Printf(TEXT("Drawing a %s: click to add points, double-click or Enter to finish, Backspace takes the last off, Esc cancels"), *KindLabel(ModeKind).ToLower());
		case EMode::Find: return bPhotoBusy ? FString(TEXT("Looking in the photo…")) : !Status.IsEmpty() ? Status
			: FString::Printf(TEXT("Hold the button and trace round a %s in the photo - loosely is fine - and it's fitted to its edges; or click inside one. T: tracing view. Right-drag moves the map  (Esc when done)"), *KindLabel(ModeKind).ToLower());
		case EMode::AddTree: return TEXT("Click the map to add trees, one per click  (Esc when done)");
		case EMode::Cut: return FString::Printf(TEXT("Remove trees: click or drag over them (%.0f m wide)  (Esc when done)"), CutR * 2);
		case EMode::Paint: return FString::Printf(TEXT("Paint tall grass: hold the button and drag (%.0f m wide); right-drag moves the map  (Esc when done)"), BrushR * 2);
		case EMode::Erase: return FString::Printf(TEXT("Rub tall grass out: hold the button and drag (%.0f m wide)  (Esc when done)"), BrushR * 2);
		case EMode::Forest: return SelMany.Num()
			? FString::Printf(TEXT("%d trees picked: shift-click or shift-drag picks more, Enter makes them a forest  (Esc to cancel)"), SelMany.Num())
			: FString(TEXT("Click inside a group of trees: they're marked as one forest. Or shift-click / shift-drag to pick trees, then Enter  (Esc to cancel)"));
		case EMode::Patch: return TEXT("Click inside a patch of tall grass: it becomes an area of the biome picked  (Esc to cancel)");
		case EMode::Join: return TEXT("Click the forest to join to the picked one  (Esc to cancel)");
		default: return Status;
		}
	};
	// (while the game's being updated - the quick update, or the full export - a bar filling as it goes, and
	// the step it's on and about how long is left, kept up to date without the bar being made again)
	TSharedRef<SWidget> Message = SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Mode != EMode::None ? Gold : Soft).AutoWrapText(true).Text(FText::FromString(Hint()));
	if (Mode == EMode::None && (bQuicking || ExportFrac >= 0))
	{
		TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
		Message = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([Weak]() {
				TSharedPtr<SOTGCourseEditor> S = Weak.Pin();
				if (!S.IsValid()) return FText::GetEmpty();
				if (!S->bQuicking) return FText::FromString(S->Status);
				const double Took = FPlatformTime::Seconds() - S->QuickStart;
				FString Line = FString::Printf(TEXT("Saved. Updating the game: %d%%"), FMath::RoundToInt(S->QuickFrac * 100));
				if (!S->QuickStep.IsEmpty()) Line += TEXT("  ") + S->QuickStep + TEXT("…");
				// (the time left from how long it's taken so far, once it's far enough along to tell)
				if (S->QuickFrac >= 0.1f && S->QuickFrac < 1.f && Took > 1)
					Line += FString::Printf(TEXT("  about %d s left"), FMath::Max(1, FMath::RoundToInt(Took / S->QuickFrac * (1 - S->QuickFrac))));
				return FText::FromString(Line);
			})]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SBox).HeightOverride(8)[SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))
				.Percent_Lambda([Weak]() { TSharedPtr<SOTGCourseEditor> S = Weak.Pin(); return TOptional<float>(!S.IsValid() ? 0.f : S->bQuicking ? S->QuickFrac : FMath::Max(0.f, S->ExportFrac)); })]];
	}
	// (the one Save - quick update, and the full export by itself when the change needs it - in gold with
	// why under it while there's something for it: changes not saved, or saved ones the game hasn't all of
	// yet (a full export that failed, or the editor closed first); not while the game's being updated)
	const bool bBusy = bQuicking || bExporting, bNeedSave = !bBusy && bDirty, bNeedFull = !bBusy && !bDirty && (FullNeeds.Num() > 0 || bAssistToGame);
	auto OnSave = [this]() { if (!bQuicking && !bExporting) AskSave(0); };
	const FString FullWhy = !FullNeeds.Num() ? FString(TEXT("Your AI assistant's changes aren't in the game yet"))
		: FullNeeds.Num() == 1 && FullNeeds[0].StartsWith(TEXT("putting the course")) ? FString(TEXT("Not in the game yet: Save builds it"))
		: TEXT("Still to go in the game: ") + FString::Join(FullNeeds, TEXT(", "));
	const TSharedRef<SWidget> SaveBtn = bNeedSave ? NextButton(TEXT("Save"), OnSave, 14, TEXT("Changes not saved yet"))
		: bNeedFull ? NextButton(TEXT("Save"), OnSave, 14, FullWhy)
		: StaticCastSharedRef<SWidget>(Button(bQuicking ? TEXT("Saving…") : bExporting ? TEXT("Rebuilding…") : TEXT("Save"), OnSave, 14, bDirty));
	return Box(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(bLoaded ? Src.Name : Id, 18, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight()[Text(bDirty ? TEXT("● unsaved changes") : TEXT("Course editor"), 11, bDirty ? Gold : Soft)]
		]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Message]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[Button(TEXT("Undo"), [this]() { Undo(); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[Button(TEXT("Hole"), [this]() { FitHole(); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[Button(TEXT("Course"), [this]() { FitAll(); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[SNew(SBox).WidthOverride(110)[Dropdown(bShowPhoto && PhotoBrush.IsValid(), TEXT("Shading"), TEXT("Photo"), [this](bool b) { bShowPhoto = b; Changed(); })]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 4, 0)[SNew(SBox).ToolTipText(FText::FromString(TEXT("Hides everything drawn over the map - shapes, holes, trees, tall grass, buildings - to see the photo under them. H on the map does the same.")))
			[Check(TEXT("Photo only (H)"), bPhotoOnly, [this](bool b) { SetPhotoOnly(b); })]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 4, 0)[SNew(SBox).ToolTipText(FText::FromString(TEXT("Keep your changes and put them in the game. Shapes, holes, trees, tall grass, the ground and mowing go in within seconds; water, the boundary, penalty areas and a few others need the whole course rebuilt, which Save starts by itself in the background (5 to 15 minutes). It says which, and how long, before it saves.")))[SaveBtn]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Button(TEXT("Close"), [this]() { AskClose(); }, 13)], FMargin(14, 8), Solid);
}

TSharedRef<SWidget> SOTGCourseEditor::CoursePanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Name"), SNew(SEditableTextBox).Text(FText::FromString(Src.Name)).Font(Font(13))
		.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { if (T.ToString() != Src.Name) { Change(); Src.Name = T.ToString(); Changed(); } }))];
	V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Location"), SNew(SEditableTextBox).Text(FText::FromString(Src.Location)).Font(Font(13))
		.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { if (T.ToString() != Src.Location) { Change(); Src.Location = T.ToString(); Changed(); } }))];
	V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Green speed (stimp)"), SNew(SBox).WidthOverride(100)[SNew(SSpinBox<double>).MinValue(6).MaxValue(14).Delta(0.5).Value(Src.Stimp)
		.OnValueCommitted_Lambda([this](double X, ETextCommit::Type) { if (X != Src.Stimp) { Change(); Src.Stimp = FMath::Clamp(X, 6.0, 14.0); Changed(); } })])];
	auto Look = [this, &V](const FString& Label, bool* Photo) {
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(Label, Dropdown(*Photo, TEXT("Game colors (even, groomed)"), TEXT("Aerial photo colors"), [this, Photo](bool b) { if (b == *Photo) return; Change(); *Photo = b; Changed(); }))];
	};
	Look(TEXT("Fairways & tees"), &Src.bPhotoFairway);
	Look(TEXT("Greens"), &Src.bPhotoGreen);
	Look(TEXT("Rough"), &Src.bPhotoRough);
	auto Slide = [this, &V](const FString& Label, float* Val, float Lo, float Hi, TFunction<FString(float)> Fmt) {
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(Label, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[SNew(SSlider).Value_Lambda([Val, Lo, Hi]() { return (*Val - Lo) / (Hi - Lo); })
				.OnMouseCaptureBegin_Lambda([this]() { Change(); })
				.OnValueChanged_Lambda([Val, Lo, Hi](float X) { *Val = FMath::RoundToFloat((Lo + (Hi - Lo) * X) * 20) / 20; })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)[SNew(SBox).WidthOverride(60)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([Val, Fmt]() { return FText::FromString(Fmt(*Val)); })]])];
	};
	Slide(TEXT("Rough height"), &Src.RoughScale, 0.3f, 1.6f, [](float S) { return FString::Printf(TEXT("%d cm"), FOTGCourseSource::RoughCm(S)); });
	Slide(TEXT("Tall grass height"), &Src.NativeScale, 0.4f, 1.8f, [](float S) { return FString::Printf(TEXT("%d cm"), FOTGCourseSource::NativeCm(S)); });
	auto Mow = [this, &V](const FString& Label, FString* Id, double WidthM) {
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(Label, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(190)[Dropdown(FOTGCourseSource::MowPatterns(), *Id, [](const FString& P) { return FOTGCourseSource::MowLabel(P); }, [this, Id](const FString& P) { if (P == *Id) return; Change(); *Id = P; Changed(); })]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SNew(SOTGMowSwatch).Pattern(*Id).WidthM(WidthM)])];
	};
	Mow(TEXT("Fairway mowing"), &Src.MowFairway, 3.5);
	Mow(TEXT("Green mowing"), &Src.MowGreen, 1);
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Note(TEXT("The Grass tab picks the grass on the ground for each surface; the game's grass designer (R in a round) the plants growing in the rough and tall grass."))];
	return Section(TEXT("Course"), V);
}

// The grass on the ground, surface by surface: the tees, fairways, greens, the rough and the tall grass (deep
// rough) - each a row of pictures, every grass the game has, the one picked lit. Saved at once into the
// course's turf.json (its game folder), where the in-round grass designer (R) saves the same; the game
// reads it as it builds the course, so it shows from the next time the course is opened
TSharedRef<SWidget> SOTGCourseEditor::TurfPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	const FString File = FPaths::Combine(GameDir, TEXT("turf.json"));
	if (GameDir.IsEmpty() || !FPaths::DirectoryExists(GameDir))
	{
		V->AddSlot().AutoHeight()[Note(TEXT("Put the course in the game first (Put in the game): its grass is kept with it."))];
		return Section(TEXT("Grass"), V);
	}
	if (!TurfJson.IsValid())
	{
		FString Text;
		TSharedPtr<FJsonObject> J;
		if (FFileHelper::LoadFileToString(Text, *File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid()) TurfJson = J;
		else TurfJson = MakeShared<FJsonObject>();
	}
	// (the grasses, each its picture once)
	const TArray<TPair<FString, FString>> Kinds = FOTGCourseTurf::TurfTextures();
	if (!TurfBrushes.Num())
		for (const TPair<FString, FString>& K : Kinds)
			if (UTexture* T = FOTGCourseTurf::TurfPreview(K.Key))
			{
				TurfTex.Emplace(T);
				TurfTexByKey.Add(K.Key, T);
				TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
				B->SetResourceObject(T);
				B->ImageSize = FVector2D(70, 70);
				// (a close-up: about 70 cm of the 2.5 m it covers, so the blades show - the whole of it shrunk
				// to a tile was only its colour)
				B->SetUVRegion(FBox2f(FVector2f(0.35f, 0.35f), FVector2f(0.63f, 0.63f)));
				TurfBrushes.Add(K.Key, B);
				// (and big: about 1.5 m of it, 300 px across - the blades and how it repeats)
				TSharedPtr<FSlateBrush> Big = MakeShared<FSlateBrush>(*B);
				Big->ImageSize = FVector2D(300, 300);
				Big->SetUVRegion(FBox2f(FVector2f(0.2f, 0.2f), FVector2f(0.8f, 0.8f)));
				TurfBigBrushes.Add(K.Key, Big);
			}
	// (each surface's own grass: the picture the game draws when none is picked)
	auto Brush = [](UTexture* T) {
		TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
		B->SetResourceObject(T);
		B->ImageSize = FVector2D(70, 70);
		B->SetUVRegion(FBox2f(FVector2f(0.35f, 0.35f), FVector2f(0.63f, 0.63f)));
		return B;
	};
	struct FRow { const TCHAR* Slot; const TCHAR* Label; };
	const FRow Rows[] = { { TEXT("tee"), TEXT("Tee boxes") }, { TEXT("fairway"), TEXT("Fairways") },
		{ TEXT("fringe"), TEXT("Fringe") }, { TEXT("green"), TEXT("Greens") },
		{ TEXT("rough"), TEXT("Rough") }, { TEXT("native"), TEXT("Tall grass (deep rough)") } };
	if (!TurfOwnBrushes.Num())
		for (const FRow& R : Rows)
		{
			FString Folder;
			if (UTexture* T = FOTGCourseTurf::TurfOwnPreview(R.Slot, &Folder))
			{
				TurfTex.Emplace(T);
				TurfTexByKey.Add(FString(TEXT("own:")) + R.Slot, T);
				TurfOwnBrushes.Add(R.Slot, Brush(T));
				TSharedPtr<FSlateBrush> Big = Brush(T);
				Big->ImageSize = FVector2D(300, 300);
				Big->SetUVRegion(FBox2f(FVector2f(0.2f, 0.2f), FVector2f(0.8f, 0.8f)));
				TurfBigBrushes.Add(FString(TEXT("own:")) + R.Slot, Big);
			}
			TurfOwnFolder.Add(R.Slot, Folder);
		}
	auto NameOf = [Kinds](const FString& Key) { for (const TPair<FString, FString>& K : Kinds) if (K.Key == Key) return K.Value; return Key; };
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Note(TEXT("The grass on the ground for each surface: open one, then click a picture. It's kept at once and shows the next time you open the course. The pictures are a close-up of each grass's pattern; the game colors it to the course's own greens. The game's own: the grass the game uses for that surface when you pick none."))];
	// (turf.json written at once after any pick)
	auto SaveTurf = [this]() { SaveTurfFile(); Changed(); };
	for (const FRow& R : Rows)
	{
		const FString Slot = R.Slot;
		FString Now;
		const TSharedPtr<FJsonObject>* L = nullptr;
		if (TurfJson->TryGetObjectField(Slot, L) && L && L->IsValid()) (*L)->TryGetStringField(TEXT("texture"), Now);
		else Now = TurfOwnFolder.FindRef(Slot);
		const FString OwnFolder = TurfOwnFolder.FindRef(Slot);
		// (what the game's own is: one of the grasses, or the game's own rough)
		const FString OwnName = !OwnFolder.IsEmpty() ? NameOf(OwnFolder) : FString(TEXT("Rough grass"));
		// (and the grasses mixed in with it, in patches: up to two)
		TArray<FString> MixNow;
		const TArray<TSharedPtr<FJsonValue>>* MixJ = nullptr;
		if (L && L->IsValid() && (*L)->TryGetArrayField(TEXT("mix"), MixJ))
			for (const TSharedPtr<FJsonValue>& X : *MixJ) if (X.IsValid() && !X->AsString().IsEmpty() && X->AsString() != Now) MixNow.AddUnique(X->AsString());
		// (the rough's and the tall grass's own ground is the game's rough, not a grass picture: mixing needs one picked)
		// The fringe has only the main texture in the ground shader (TURF_MIX_SLOTS).
		const bool bCanMix = Slot != TEXT("fringe") && (!Now.IsEmpty() || (Slot != TEXT("rough") && Slot != TEXT("native")));
		FString NowName = Now.IsEmpty() ? FString::Printf(TEXT("The game's own (%s)"), *OwnName) : NameOf(Now);
		if (bCanMix) for (const FString& X : MixNow) NowName += TEXT("  +  ") + NameOf(X);
		// the surface's header: open or close it, with what's picked - so it reads closed
		const bool bOpen = TurfOpen.Contains(Slot);
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
		[
			SNew(SButton).ButtonColorAndOpacity(FLinearColor(0.16f, 0.2f, 0.17f, 1.f)).ContentPadding(FMargin(8, 5))
			.OnClicked_Lambda([this, Slot, bOpen]() { if (bOpen) TurfOpen.Remove(Slot); else { TurfOpen.Add(Slot); TurfFocus = Slot; } Changed(); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
				[
					SNew(SBox).WidthOverride(36).HeightOverride(36)
					[
						TurfBrushes.Contains(Now) || (Now.IsEmpty() && TurfOwnBrushes.Contains(Slot))
							? StaticCastSharedRef<SWidget>(SNew(SImage).Image((Now.IsEmpty() ? TurfOwnBrushes.FindRef(Slot) : TurfBrushes.FindRef(Now)).Get()))
							: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(R.Label, 14, Ink, "Bold")]
					+ SVerticalBox::Slot().AutoHeight()[Text(NowName, 11, Gold)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bOpen ? TEXT("Close") : TEXT("Change"), 12, Soft)]
			]
		];
		if (!bOpen) continue;
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Note(Slot == TEXT("fringe")
			? TEXT("Choose one grass for the fringe around the greens.") : bCanMix
			? TEXT("Click a picture for the main grass. Tick Mix in under up to two more to mix them in, in natural patches about 20 m across; how much of each: the sliders over the list. Point at a picture or a Mix in box to see it in the preview.")
			: TEXT("Click a picture for the main grass. (To mix grasses on this surface, pick a main one first: the game's own here is its rough.)"))];
		TSharedRef<SWrapBox> Tiles = SNew(SWrapBox).UseAllottedSize(true);
		// (a Mix in box: the mouse over it shows that grass mixed in, in the preview)
		auto MixBox = [this](const FString& S, const FString& K, TSharedRef<SWidget> W) {
			TSharedRef<SBox> B = SNew(SBox)[W];
			B->SetOnMouseEnter(FNoReplyPointerEventHandler::CreateLambda([this, S, K](const FGeometry&, const FPointerEvent&) { TurfHoverSlot = S; TurfHoverKey = K; bTurfHoverMix = true; }));
			B->SetOnMouseLeave(FSimpleNoReplyPointerEventHandler::CreateLambda([this, S](const FPointerEvent&) { if (TurfHoverSlot == S && bTurfHoverMix) { TurfHoverSlot.Empty(); bTurfHoverMix = false; } }));
			return StaticCastSharedRef<SWidget>(B);
		};
		auto Tile = [&](const FString& Key, const FString& Name, TSharedPtr<FSlateBrush> TileBrush) {
			const bool bOn = Key == Now;
			const bool bMixed = bCanMix && MixNow.Contains(Key);
			// (Mix in: a grass, not the main one; at most two)
			const bool bMixable = bCanMix && !Key.IsEmpty() && !bOn && (bMixed || MixNow.Num() < 2);
			Tiles->AddSlot().Padding(0, 0, 6, 6)
			[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				// (one mixed in: a thinner pale blue frame)
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(bOn || bMixed ? 3 : 0)
				.BorderBackgroundColor(bOn ? FLinearColor(1.f, 0.78f, 0.15f, 1.f) : bMixed ? FLinearColor(0.45f, 0.75f, 1.f, 1.f) : FLinearColor::Transparent)
				[
				// (the one in use: a thick gold frame round it, its name gold and IN USE over the picture)
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(bOn ? 3 : 0)
				.BorderBackgroundColor(bOn ? FLinearColor(1.f, 0.78f, 0.15f, 1.f) : FLinearColor::Transparent)
				[
					SNew(SButton).ButtonColorAndOpacity(bOn ? FLinearColor(0.32f, 0.27f, 0.1f, 1.f) : FLinearColor(0.2f, 0.24f, 0.22f, 1.f)).ContentPadding(FMargin(3))
					.ToolTipText(FText::FromString(bOn ? Name + TEXT(" (in use)") : Name))
					.OnHovered_Lambda([this, Slot, Key]() { TurfHoverSlot = Slot; TurfHoverKey = Key; bTurfHoverMix = false; })
					.OnUnhovered_Lambda([this, Slot]() { if (TurfHoverSlot == Slot) TurfHoverSlot.Empty(); })
					.OnClicked_Lambda([this, Slot, Key, MixNow, SaveTurf]() {
						TurfHoverSlot.Empty();
						TSharedPtr<FJsonObject> O;
						const TSharedPtr<FJsonObject>* Lp = nullptr;
						if (TurfJson->TryGetObjectField(Slot, Lp) && Lp && Lp->IsValid()) O = *Lp; else { O = MakeShared<FJsonObject>(); TurfJson->SetObjectField(Slot, O); }
						if (Key.IsEmpty()) O->RemoveField(TEXT("texture")); else O->SetStringField(TEXT("texture"), Key);
						// (the main grass isn't mixed in with itself)
						if (MixNow.Contains(Key))
						{
							TArray<TSharedPtr<FJsonValue>> A;
							for (const FString& X : MixNow) if (X != Key) A.Add(MakeShared<FJsonValueString>(X));
							if (A.Num()) O->SetArrayField(TEXT("mix"), A); else O->RemoveField(TEXT("mix"));
							O->RemoveField(TEXT("share"));
						}
						TurfFocus = Slot;
						if (!O->Values.Num()) TurfJson->RemoveField(Slot);
						SaveTurf();
						return FReply::Handled();
					})
					[
						SNew(SBox).WidthOverride(76)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[
								SNew(SBox).WidthOverride(70).HeightOverride(70)
								[
									SNew(SOverlay)
									+ SOverlay::Slot()
									[
										TileBrush.IsValid() ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(TileBrush.Get()))
											: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.06f, 0.1f, 0.05f)))
									]
									+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom)
									[
										bOn ? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(1.f, 0.78f, 0.15f, 1.f)).Padding(FMargin(5, 1))
											[SNew(STextBlock).Text(FText::FromString(TEXT("IN USE"))).Font(Font(9, "Bold")).ColorAndOpacity(FLinearColor(0.08f, 0.07f, 0.03f, 1.f))])
											: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
									]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(10, bOn ? "Bold" : "Regular")).ColorAndOpacity(bOn ? Gold : Soft).AutoWrapText(true).Justification(ETextJustify::Center)]
						]
					]
				]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)
			[
				bMixable ? MixBox(Slot, Key, Check(TEXT("Mix in"), bMixed, [this, Slot, Key, MixNow, Now, SaveTurf](bool bIn) {
					TArray<FString> M = MixNow;
					if (bIn) M.AddUnique(Key); else M.Remove(Key);
					TSharedPtr<FJsonObject> O;
					const TSharedPtr<FJsonObject>* Lp = nullptr;
					if (TurfJson->TryGetObjectField(Slot, Lp) && Lp && Lp->IsValid()) O = *Lp; else { O = MakeShared<FJsonObject>(); TurfJson->SetObjectField(Slot, O); }
					if (!Now.IsEmpty()) O->SetStringField(TEXT("texture"), Now);
					TArray<TSharedPtr<FJsonValue>> A;
					for (const FString& X : M) A.Add(MakeShared<FJsonValueString>(X));
					if (A.Num()) O->SetArrayField(TEXT("mix"), A); else O->RemoveField(TEXT("mix"));
					// (the shares back to even ones: the sliders set them again)
					O->RemoveField(TEXT("share"));
					if (!O->Values.Num()) TurfJson->RemoveField(Slot);
					TurfFocus = Slot;
					SaveTurf();
				}, 10)) : StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride(bCanMix && !Key.IsEmpty() ? 20 : 0))
			]
			];
		};
		Tile(FString(), FString::Printf(TEXT("The game's own (%s)"), *OwnName), TurfOwnBrushes.FindRef(Slot));
		for (const TPair<FString, FString>& K : Kinds) Tile(K.Key, K.Value, TurfBrushes.FindRef(K.Key));
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 4)[Tiles];
	}
	// The bunkers' sand: the game's raked sand or one of the sands (turf.json "bunker": {"texture": key})
	{
		TArray<TPair<FString, FString>> Sands;
		Sands.Emplace(FString(), TEXT("The game's own (raked sand)"));
		Sands.Append(FOTGCourseTurf::SandTextures());
		if (!SandBrushes.Num())
			for (const TPair<FString, FString>& S : Sands)
				if (UTexture* T = FOTGCourseTurf::SandPreview(S.Key))
				{
					TurfTex.Emplace(T);
					SandBrushes.Add(S.Key, Brush(T));
				}
		FString Now;
		const TSharedPtr<FJsonObject>* B = nullptr;
		if (TurfJson->TryGetObjectField(TEXT("bunker"), B) && B && B->IsValid()) (*B)->TryGetStringField(TEXT("texture"), Now);
		FString NowName = Now;
		for (const TPair<FString, FString>& S : Sands) if (S.Key == Now) NowName = S.Value;
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
		[
			SNew(SButton).ButtonColorAndOpacity(FLinearColor(0.16f, 0.2f, 0.17f, 1.f)).ContentPadding(FMargin(8, 5))
			.OnClicked_Lambda([this]() { bSandOpen = !bSandOpen; Changed(); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
				[
					SNew(SBox).WidthOverride(36).HeightOverride(36)
					[
						SandBrushes.Contains(Now) ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(SandBrushes.FindRef(Now).Get()))
							: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Bunker sand"), 14, Ink, "Bold")]
					+ SVerticalBox::Slot().AutoHeight()[Text(NowName, 11, Gold)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bSandOpen ? TEXT("Close") : TEXT("Change"), 12, Soft)]
			]
		];
		if (bSandOpen)
		{
			V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Note(TEXT("Click a picture for the sand in every bunker. It shows the next time you open the course."))];
			TSharedRef<SWrapBox> Tiles = SNew(SWrapBox).UseAllottedSize(true);
			for (const TPair<FString, FString>& S : Sands)
			{
				const FString Key = S.Key;
				const bool bOn = Key == Now;
				const TSharedPtr<FSlateBrush> SB = SandBrushes.FindRef(Key);
				Tiles->AddSlot().Padding(0, 0, 6, 6)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(bOn ? 3 : 0)
					.BorderBackgroundColor(bOn ? FLinearColor(1.f, 0.78f, 0.15f, 1.f) : FLinearColor::Transparent)
					[
						SNew(SButton).ButtonColorAndOpacity(bOn ? FLinearColor(0.32f, 0.27f, 0.1f, 1.f) : FLinearColor(0.2f, 0.24f, 0.22f, 1.f)).ContentPadding(FMargin(3))
						.ToolTipText(FText::FromString(bOn ? S.Value + TEXT(" (in use)") : S.Value))
						.OnClicked_Lambda([this, Key, SaveTurf]() {
							// (the size set stays with the next sand picked)
							TSharedPtr<FJsonObject> O;
							const TSharedPtr<FJsonObject>* Bp = nullptr;
							if (TurfJson->TryGetObjectField(TEXT("bunker"), Bp) && Bp && Bp->IsValid()) O = *Bp; else O = MakeShared<FJsonObject>();
							if (Key.IsEmpty()) O->RemoveField(TEXT("texture")); else O->SetStringField(TEXT("texture"), Key);
							if (O->Values.Num()) TurfJson->SetObjectField(TEXT("bunker"), O); else TurfJson->RemoveField(TEXT("bunker"));
							SaveTurf();
							return FReply::Handled();
						})
						[
							SNew(SBox).WidthOverride(76)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
								[
									SNew(SBox).WidthOverride(70).HeightOverride(70)
									[
										SB.IsValid() ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(SB.Get()))
											: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.3f, 0.26f, 0.18f)))
									]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[SNew(STextBlock).Text(FText::FromString(S.Value)).Font(Font(10, bOn ? "Bold" : "Regular")).ColorAndOpacity(bOn ? Gold : Soft).AutoWrapText(true).Justification(ETextJustify::Center)]
							]
						]
					]
				];
			}
			V->AddSlot().AutoHeight().Padding(0, 4, 0, 4)[Tiles];
			// The sand's size: its grains and ripples bigger or smaller (turf.json "bunker" "size", 1 as made)
			auto GetSize = [this]() {
				double D = 1;
				const TSharedPtr<FJsonObject>* Bp = nullptr;
				if (TurfJson->TryGetObjectField(TEXT("bunker"), Bp) && Bp && Bp->IsValid()) (*Bp)->TryGetNumberField(TEXT("size"), D);
				return FMath::Clamp(float(D), FOTGCourseTurf::SandSizeLo, FOTGCourseTurf::SandSizeHi);
			};
			auto SetSize = [this](float S) {
				TSharedPtr<FJsonObject> O;
				const TSharedPtr<FJsonObject>* Bp = nullptr;
				if (TurfJson->TryGetObjectField(TEXT("bunker"), Bp) && Bp && Bp->IsValid()) O = *Bp; else O = MakeShared<FJsonObject>();
				if (FMath::IsNearlyEqual(S, 1.f)) O->RemoveField(TEXT("size")); else O->SetNumberField(TEXT("size"), S);
				if (O->Values.Num()) TurfJson->SetObjectField(TEXT("bunker"), O); else TurfJson->RemoveField(TEXT("bunker"));
			};
			const float Lo = FOTGCourseTurf::SandSizeLo, Hi = FOTGCourseTurf::SandSizeHi;
			const float TileM = FOTGCourseTurf::SandTileM(Now);
			V->AddSlot().AutoHeight().Padding(0, 2, 0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(80)[Text(TEXT("Sand size"), 12, Soft)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(SSlider).Value_Lambda([GetSize, Lo, Hi]() { return (GetSize() - Lo) / (Hi - Lo); })
					.OnValueChanged_Lambda([SetSize, Lo, Hi](float X) { SetSize(FMath::RoundToFloat((Lo + (Hi - Lo) * X) * 20) / 20); })
					.OnMouseCaptureEnd_Lambda([this]() { SaveTurfFile(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
				[
					SNew(SBox).WidthOverride(110)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink)
						.Text_Lambda([GetSize, TileM]() { return FText::FromString(FString::Printf(TEXT("%d%% (%.1f m)"), FMath::RoundToInt(GetSize() * 100), TileM * GetSize())); })]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
				[
					SNew(SButton).ContentPadding(FMargin(6, 2)).ToolTipText(FText::FromString(TEXT("Back to the sand's own size")))
					.OnClicked_Lambda([SetSize, SaveTurf]() { SetSize(1.f); SaveTurf(); return FReply::Handled(); })
					[Text(TEXT("Reset"), 11, Soft)]
				]
			];
			V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Note(TEXT("Sand size: how big its grains and ripples are - the metres one copy of the picture covers on the ground."))];
		}
	}
	// The course defaults (OTGCourseDefaults.h): what every new course starts with - this course's grass
	// (turf.json here, and grass.json, the plants the grass designer grows) saved as them, or them taken
	V->AddSlot().AutoHeight().Padding(0, 12, 0, 2)[Text(TEXT("New courses start with"), 13, Ink, "Bold")];
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Save as course defaults"), [this]() {
			SaveTurfFile();
			IFileManager& FM = IFileManager::Get();
			const FString To = otg::defaults::Dir();
			FM.MakeDirectory(*To, true);
			bool bOk = true;
			for (const TCHAR* F : otg::defaults::Files)
			{
				const FString From = FPaths::Combine(GameDir, F), Dest = FPaths::Combine(To, F);
				// (none here: the game's own - so none in the defaults either)
				if (FPaths::FileExists(From)) bOk &= FM.Copy(*Dest, *From, true, true) == COPY_OK;
				else if (FPaths::FileExists(Dest)) bOk &= FM.Delete(*Dest, false, true, true);
			}
			TurfSaved = bOk ? TEXT("Saved: every new course starts with this course's grass (the ground's, the sand, and the plants the grass designer grows).") : TEXT("Couldn't save the course defaults.");
			Changed();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Use course defaults"), [this]() {
			if (!otg::defaults::Has()) { TurfSaved = TEXT("No course defaults saved: new courses get the game's own grass."); Changed(); return; }
			IFileManager& FM = IFileManager::Get();
			bool bOk = true;
			for (const TCHAR* F : otg::defaults::Files)
			{
				const FString From = FPaths::Combine(otg::defaults::Dir(), F), Dest = FPaths::Combine(GameDir, F);
				if (FPaths::FileExists(From)) bOk &= FM.Copy(*Dest, *From, true, true) == COPY_OK;
				else if (FPaths::FileExists(Dest)) bOk &= FM.Delete(*Dest, false, true, true);
			}
			TurfJson.Reset();   // (read again from the file)
			TurfSaved = bOk ? TEXT("This course now has the course defaults' grass: it shows the next time you open the course.") : TEXT("Couldn't copy the course defaults (the course's folder isn't writable).");
			Changed();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Clear defaults"), [this]() {
			TurfSaved = otg::defaults::Clear() ? TEXT("Course defaults cleared: new courses get the game's own grass.") : TEXT("Couldn't clear the course defaults.");
			Changed();
		}, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Note(TEXT("A new course gets the course defaults the first time the game finds it; courses already made keep their own."))];
	if (!TurfSaved.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Note(TurfSaved)];
	return Section(TEXT("Grass"), V);
}

// The preview of a mix as the game lays it: the picture M_TurfMixPreview draws, kept up to date each frame
// (what's shown changes with the mouse); drag moves over the ground, the wheel zooms in and out
class SOTGTurfView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGTurfView) {}
		SLATE_ARGUMENT(const FSlateBrush*, Brush)
		SLATE_ARGUMENT(FVector2D*, Pan)
		SLATE_ARGUMENT(float*, Tiles)
		SLATE_ARGUMENT(TFunction<void(float)>, OnTick)   // (each frame, with the view's width over its height)
	SLATE_END_ARGS()

	void Construct(const FArguments& A)
	{
		Pan = A._Pan; Tiles = A._Tiles; OnTick = A._OnTick;
		ChildSlot[SNew(SImage).Image(A._Brush)];
	}
	virtual void Tick(const FGeometry& G, const double Now, const float Dt) override
	{
		SCompoundWidget::Tick(G, Now, Dt);
		const FVector2D Size = G.GetLocalSize();
		if (OnTick) OnTick(Size.Y > 1 ? float(Size.X / Size.Y) : 1.f);
	}
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
	{
		bDrag = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override
	{
		bDrag = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
	{
		if (!bDrag || !HasMouseCapture()) return FReply::Unhandled();
		const FVector2D Size = G.GetLocalSize();
		// (the ground pulled along under the mouse: about 3 heights across the middle of the view)
		const FVector2D D = E.GetCursorDelta() / G.Scale;
		if (Size.X > 1) *Pan += FVector2D(-D.X, D.Y) / Size.X * (3.f * *Tiles / 2.5f);
		return FReply::Handled();
	}
	virtual FReply OnMouseWheel(const FGeometry& G, const FPointerEvent& E) override
	{
		// (higher or lower over the ground)
		*Tiles = FMath::Clamp(*Tiles * FMath::Pow(0.85f, E.GetWheelDelta()), 0.5f, 20.f);
		return FReply::Handled();
	}
	virtual FCursorReply OnCursorQuery(const FGeometry& G, const FPointerEvent& E) const override
	{
		return FCursorReply::Cursor(bDrag ? EMouseCursor::GrabHandClosed : EMouseCursor::GrabHand);
	}

private:
	FVector2D* Pan = nullptr;
	float* Tiles = nullptr;
	TFunction<void(float)> OnTick;
	bool bDrag = false;
};

void SOTGCourseEditor::TurfState(const FString& Slot, FString& Main, TArray<FString>& Mix, TArray<float>& Share) const
{
	Main.Empty(); Mix.Empty(); Share.Empty();
	if (!TurfJson.IsValid()) return;
	const TSharedPtr<FJsonObject>* L = nullptr;
	if (!TurfJson->TryGetObjectField(Slot, L) || !L || !L->IsValid())
	{
		Main = TurfOwnFolder.FindRef(Slot);
		return;
	}
	(*L)->TryGetStringField(TEXT("texture"), Main);
	if (Slot == TEXT("fringe")) return;
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	TArray<float> SavedPct;
	if ((*L)->TryGetArrayField(TEXT("share"), A))
		for (const TSharedPtr<FJsonValue>& X : *A) SavedPct.Add(X.IsValid() ? float(X->AsNumber()) / 100.f : -1.f);
	if ((*L)->TryGetArrayField(TEXT("mix"), A))
		for (int32 i = 0; i < A->Num(); i++)
		{
			const FString X = (*A)[i].IsValid() ? (*A)[i]->AsString() : FString();
			if (X.IsEmpty() || X == Main || Mix.Contains(X) || Mix.Num() >= 2) continue;
			Mix.Add(X);
			Share.Add(SavedPct.IsValidIndex(i) ? SavedPct[i] : -1.f);
		}
	// (the rough's and the tall grass's own ground is the game's rough: nothing mixes over it)
	if (Main.IsEmpty() && (Slot == TEXT("rough") || Slot == TEXT("native"))) { Mix.Empty(); Share.Empty(); }
}

void SOTGCourseEditor::SaveTurfFile()
{
	const FString File = FPaths::Combine(GameDir, TEXT("turf.json"));
	FString Text;
	FJsonSerializer::Serialize(TurfJson.ToSharedRef(), TJsonWriterFactory<>::Create(&Text));
	TurfSaved = FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ? TEXT("Kept: it shows the next time you open the course.") : TEXT("Couldn't save the grass (the course's folder isn't writable).");
}

TSharedRef<SWidget> SOTGCourseEditor::TurfPinned()
{
	// (only while a surface is open)
	if (!TurfOpen.Num() || !TurfJson.IsValid()) return SNullWidget::NullWidget;
	if (!TurfOpen.Contains(TurfFocus)) { for (const FString& S : TurfOpen) { TurfFocus = S; break; } }
	if (!TurfMixMID.IsValid())
		if (UMaterialInterface* Base = FOTGCourseTurf::TurfMixPreviewMaterial())
		{
			TurfMixMID.Reset(UMaterialInstanceDynamic::Create(Base, GetTransientPackage()));
			TurfMixBrush = MakeShared<FSlateBrush>();
			TurfMixBrush->SetResourceObject(TurfMixMID.Get());
			TurfMixBrush->ImageSize = FVector2D(380, 240);
		}
	const TArray<TPair<FString, FString>> Kinds = FOTGCourseTurf::TurfTextures();
	auto NameOf = [Kinds](const FString& Key) { for (const TPair<FString, FString>& K : Kinds) if (K.Key == Key) return K.Value; return Key; };
	auto OwnName = [this, NameOf](const FString& Slot) {
		const FString F = TurfOwnFolder.FindRef(Slot);
		return FString::Printf(TEXT("The game's own (%s)"), F.IsEmpty() ? TEXT("Rough grass") : *NameOf(F));
	};
	auto SlotLabel = [](const FString& S) -> FString {
		return S == TEXT("tee") ? TEXT("Tee boxes") : S == TEXT("fairway") ? TEXT("Fairways") : S == TEXT("fringe") ? TEXT("Fringe") : S == TEXT("green") ? TEXT("Greens") : S == TEXT("rough") ? TEXT("Rough") : TEXT("Tall grass");
	};
	// (what the preview shows this frame: the surface the mouse is in, else the one last opened - its grass
	// as saved, or as it would be: the picture pointed at as the main grass, the Mix in box pointed at mixed in)
	struct FShown { FString Slot, Main, Caption; TArray<FString> Mix; TArray<float> Share; };
	auto Shown = [this, NameOf, OwnName, SlotLabel]() {
		FShown O;
		O.Slot = !TurfHoverSlot.IsEmpty() ? TurfHoverSlot : TurfFocus;
		TurfState(O.Slot, O.Main, O.Mix, O.Share);
		FString Lead = TEXT("In use");
		if (TurfHoverSlot == O.Slot && !TurfHoverSlot.IsEmpty())
		{
			if (bTurfHoverMix)
			{
				if (!O.Mix.Contains(TurfHoverKey) && O.Mix.Num() < 2 && TurfHoverKey != O.Main)
				{
					O.Mix.Add(TurfHoverKey);
					for (float& X : O.Share) X = -1.f;   // (even shares, as ticking it gives)
					O.Share.Add(-1.f);
					Lead = TEXT("If you tick Mix in");
				}
			}
			else if (TurfHoverKey != O.Main)
			{
				O.Main = TurfHoverKey;
				const int32 i = O.Mix.Find(O.Main);
				if (i != INDEX_NONE) { O.Mix.RemoveAt(i); O.Share.Empty(); }
				if (O.Main.IsEmpty() && (O.Slot == TEXT("rough") || O.Slot == TEXT("native"))) { O.Mix.Empty(); O.Share.Empty(); }
				Lead = TEXT("If you pick it");
			}
		}
		float Sh[2];
		FOTGCourseTurf::MixShares(O.Mix.Num(), O.Share, Sh);
		const float Rest = 1.f - Sh[0] - Sh[1];
		O.Caption = FString::Printf(TEXT("%s - %s: %s"), *Lead, *SlotLabel(O.Slot), O.Main.IsEmpty() ? *OwnName(O.Slot) : *NameOf(O.Main));
		if (O.Mix.Num())
		{
			O.Caption += FString::Printf(TEXT(" %d%%"), FMath::RoundToInt(Rest * 100));
			for (int32 k = 0; k < O.Mix.Num(); k++) O.Caption += FString::Printf(TEXT(", %s %d%%"), *NameOf(O.Mix[k]), FMath::RoundToInt(Sh[k] * 100));
		}
		return O;
	};
	// (the material's inputs from that, each frame)
	auto Update = [this, Shown](float Aspect) {
		if (!TurfMixMID.IsValid()) return;
		const FShown O = Shown();
		UTexture* Main = TurfTexByKey.FindRef(O.Main.IsEmpty() ? FString(TEXT("own:")) + O.Slot : O.Main);
		// (the grasses shown kept at full detail: only the world's own use streams them in otherwise)
		auto Sharp = [](UTexture* T) { if (UTexture2D* T2 = Cast<UTexture2D>(T)) T2->SetForceMipLevelsToBeResident(5.f); };
		if (Main) { TurfMixMID->SetTextureParameterValue(TEXT("Tex"), Main); Sharp(Main); }
		float Sh[2], Thr[2];
		TArray<FString> Mix;
		TArray<float> Share;
		for (int32 k = 0; k < O.Mix.Num(); k++) if (TurfTexByKey.FindRef(O.Mix[k])) { Mix.Add(O.Mix[k]); Share.Add(O.Share.IsValidIndex(k) ? O.Share[k] : -1.f); }
		FOTGCourseTurf::MixShares(Mix.Num(), Share, Sh);
		FOTGCourseTurf::MixThresholds(Mix.Num(), Sh, Thr);
		for (int32 k = 0; k < 2; k++)
		{
			if (Mix.IsValidIndex(k)) { TurfMixMID->SetTextureParameterValue(k ? TEXT("Tex3") : TEXT("Tex2"), TurfTexByKey.FindRef(Mix[k])); Sharp(TurfTexByKey.FindRef(Mix[k])); }
			TurfMixMID->SetScalarParameterValue(k ? TEXT("Mix3") : TEXT("Mix2"), Mix.IsValidIndex(k) ? Thr[k] : 2.f);
		}
		TurfMixMID->SetScalarParameterValue(TEXT("Tiles"), TurfTiles);
		TurfMixMID->SetVectorParameterValue(TEXT("Pan"), FLinearColor(TurfPan.X, TurfPan.Y, Aspect, 0));
	};
	auto Close = [this, Shown]() -> const FSlateBrush* {
		const FShown O = Shown();
		const TSharedPtr<FSlateBrush> B = TurfBigBrushes.FindRef(O.Main.IsEmpty() ? FString(TEXT("own:")) + O.Slot : O.Main);
		return B.IsValid() ? B.Get() : FCoreStyle::Get().GetBrush("WhiteBrush");
	};
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// (the ground across, the whole width: the more of it, the more of the blades show; the close-up in its corner)
	V->AddSlot().AutoHeight()
	[
		SNew(SBox).HeightOverride(240)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				TurfMixBrush.IsValid()
					? StaticCastSharedRef<SWidget>(SNew(SOTGTurfView).Brush(TurfMixBrush.Get()).Pan(&TurfPan).Tiles(&TurfTiles).OnTick(Update)
						.ToolTipText(FText::FromString(TEXT("The ground as the game lays this grass, mixed grasses in their patches (about 20 m across), seen across the ground as in the game. The game colors every grass to the course's green, so the mix shows in the blades. Drag to move over it; the mouse wheel goes higher or lower. In the corner: a close-up of the main grass."))))
					: StaticCastSharedRef<SWidget>(Note(TEXT("(The preview needs the game's assets made again.)")))
			]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(6)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.05f, 0.07f, 0.06f, 1.f)).Padding(2)
				[
					SNew(SBox).WidthOverride(100).HeightOverride(100)[SNew(SImage).Image_Lambda(Close)]
				]
			]
		]
	];
	V->AddSlot().AutoHeight().Padding(0, 2, 0, 0)
	[
		SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Soft).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("From %.1f m up - drag to move, wheel for higher"), TurfTiles)); })
	];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
	[
		// (a fixed height, three lines: what it says changes as the mouse moves, and the list under it mustn't jump)
		SNew(SBox).HeightOverride(50).Clipping(EWidgetClipping::ClipToBounds)
		[
			SNew(STextBlock).Font(Font(11, "Bold")).ColorAndOpacity(Gold).AutoWrapText(true).Text_Lambda([Shown]() { return FText::FromString(Shown().Caption); })
		]
	];
	// how much of each: the grasses mixed into the surface last opened, a slider each (the main grass has
	// what's left: together always 100%)
	{
		const FString Slot = TurfFocus;
		FString Main;
		TArray<FString> Mix;
		TArray<float> Share;
		TurfState(Slot, Main, Mix, Share);
		if (Mix.Num())
		{
			V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(FString::Printf(TEXT("How much of each (%s)"), *SlotLabel(Slot)), 12, Ink, "Bold")];
			const FString MainName = Main.IsEmpty() ? OwnName(Slot) : NameOf(Main);
			// (the shares as saved, or even ones; written back as whole percents)
			auto Get = [this, Slot](int32 k) { FString M; TArray<FString> X; TArray<float> S; TurfState(Slot, M, X, S); float Sh[2]; FOTGCourseTurf::MixShares(X.Num(), S, Sh); return Sh[FMath::Clamp(k, 0, 1)]; };
			auto Set = [this, Slot](int32 k, float Val) {
				FString M; TArray<FString> X; TArray<float> S;
				TurfState(Slot, M, X, S);
				float Sh[2];
				FOTGCourseTurf::MixShares(X.Num(), S, Sh);
				// (each at least 5%, and the main grass keeps at least 5%)
				const float Other = X.Num() > 1 ? Sh[1 - k] : 0.f;
				Sh[k] = FMath::Clamp(FMath::RoundToFloat(Val * 100.f) / 100.f, 0.05f, 0.95f - Other);
				const TSharedPtr<FJsonObject>* L = nullptr;
				if (!TurfJson->TryGetObjectField(Slot, L) || !L || !L->IsValid()) return;
				// (written as read: the mix list and its shares in step)
				TArray<TSharedPtr<FJsonValue>> MixA, A;
				for (int32 i = 0; i < X.Num(); i++)
				{
					MixA.Add(MakeShared<FJsonValueString>(X[i]));
					A.Add(MakeShared<FJsonValueNumber>(FMath::RoundToInt(Sh[i] * 100.f)));
				}
				(*L)->SetArrayField(TEXT("mix"), MixA);
				(*L)->SetArrayField(TEXT("share"), A);
			};
			auto AddRow = [this, &V](const FString& Name, TSharedRef<SWidget> Ctl, TFunction<FString()> Pct) {
				V->AddSlot().AutoHeight().Padding(0, 1)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170).Padding(0, 0, 8, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).AutoWrapText(true).Text(FText::FromString(Name))]]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Ctl]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(SBox).WidthOverride(44)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([Pct]() { return FText::FromString(Pct()); })]]
				];
			};
			const int32 N = Mix.Num();
			AddRow(MainName + TEXT(" (main)"), SNullWidget::NullWidget, [Get, N]() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt((1.f - Get(0) - (N > 1 ? Get(1) : 0.f)) * 100)); });
			for (int32 k = 0; k < N; k++)
				AddRow(NameOf(Mix[k]), SNew(SSlider).Value_Lambda([Get, k]() { return Get(k); })
					.OnValueChanged_Lambda([Set, k](float X) { Set(k, X); })
					.OnMouseCaptureEnd_Lambda([this]() { SaveTurfFile(); }),
					[Get, k]() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Get(k) * 100)); });
		}
	}
	return Box(V, FMargin(10, 8), Solid);
}

// The holes in order of their numbers, hole Number the one being edited
void SOTGCourseEditor::SortHoles(int32 Number)
{
	Src.Holes.StableSort([](const FOTGSourceHole& A, const FOTGSourceHole& B) { return A.Number < B.Number; });
	HoleI = FMath::Max(0, Src.Holes.IndexOfByPredicate([Number](const FOTGSourceHole& O) { return O.Number == Number; }));
}

TSharedRef<SWidget> SOTGCourseEditor::HolePanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// the holes: one to edit, a new one, this one gone
	TSharedRef<SWrapBox> Btns = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 i = 0; i < Src.Holes.Num(); i++)
		Btns->AddSlot().Padding(0, 0, 4, 4)[Button(FString::FromInt(Src.Holes[i].Number), [this, i]() { HoleI = i; SetMode(EMode::None); FitHole(); Changed(); }, 12, i == HoleI)];
	V->AddSlot().AutoHeight()[Btns];
	V->AddSlot().AutoHeight().Padding(0, 2, 0, 6)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("+ Add hole"), [this]() {
			Change();
			FOTGSourceHole H;
			// (the first number no hole has: one the map left out is filled in, else one after the last)
			H.Number = 1;
			while (Src.Holes.ContainsByPredicate([&H](const FOTGSourceHole& O) { return O.Number == H.Number; })) H.Number++;
			const FVector2D C(Canvas->Cx, Canvas->Cz);
			H.Green = C + FVector2D(0, 120);
			H.Tees.Add(TEXT("White"), C - FVector2D(0, 120));
			AutoPins(H);
			Src.Holes.Add(H);
			SortHoles(H.Number);
			Status = FString::Printf(TEXT("Hole %d added in the middle of the map: place its tees, green and pins"), H.Number);
			Changed();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(Status == TEXT("Delete this hole?") ? TEXT("Yes, delete it") : TEXT("Delete hole"), [this]() {
			if (!Src.Holes.IsValidIndex(HoleI)) return;
			if (Status != TEXT("Delete this hole?")) { Status = TEXT("Delete this hole?"); Changed(); return; }
			Change();
			Src.Holes.RemoveAt(HoleI);
			HoleI = FMath::Clamp(HoleI, 0, FMath::Max(0, Src.Holes.Num() - 1));
			Status.Empty();
			Changed();
		}, 12)]
	];
	if (!Src.Holes.IsValidIndex(HoleI)) { V->AddSlot().AutoHeight()[Note(TEXT("No holes yet: add one."))]; return Section(TEXT("Hole"), V); }
	FOTGSourceHole& H = Src.Holes[HoleI];
	auto Num = [this](const FString& Label, int32 Val, int32 Lo, int32 Hi, TFunction<void(int32)> Set) {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[Text(Label, 12, Soft)]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(60)[SNew(SSpinBox<int32>).MinValue(Lo).MaxValue(Hi).Value(Val)
				.OnValueCommitted_Lambda([Set](int32 X, ETextCommit::Type) { Set(X); })]];
	};
	V->AddSlot().AutoHeight().Padding(0, 2, 0, 6)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Num(TEXT("Hole #"), H.Number, 1, 36, [this](int32 X) {
			if (!Src.Holes.IsValidIndex(HoleI) || X == Src.Holes[HoleI].Number) return;
			if (Src.Holes.ContainsByPredicate([X](const FOTGSourceHole& O) { return O.Number == X; })) { Status = FString::Printf(TEXT("Hole %d already exists"), X); Changed(); return; }
			Change();
			// (the shapes traced for it go with it)
			for (FOTGSourceShape& S : Src.Shapes) if (S.ForHole == Src.Holes[HoleI].Number) S.ForHole = X;
			Src.Holes[HoleI].Number = X; SortHoles(X); Changed();
		})]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Num(TEXT("Par"), H.Par, 3, 6, [this](int32 X) { if (Src.Holes.IsValidIndex(HoleI) && X != Src.Holes[HoleI].Par) { Change(); Src.Holes[HoleI].Par = X; Changed(); } })]
		+ SHorizontalBox::Slot().AutoWidth()[Num(TEXT("Handicap"), FMath::Max(1, H.Index), 1, 18, [this](int32 X) { if (Src.Holes.IsValidIndex(HoleI) && X != Src.Holes[HoleI].Index) { Change(); Src.Holes[HoleI].Index = X; Changed(); } })]
	];
	// a point: where it is, Place, and a cross to take it away
	auto PointRow = [this, &V](const FLinearColor& Swatch, const FString& Name, const FString& Val, const FString& Kind, const FString& Key, bool bRemovable) {
		const bool bPlacing = Mode == EMode::Place && ModeKind == Kind && ModeKey == Key;
		TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Swatch)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110)[Text(Name, 12, Ink)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Val, 12, Soft)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 1)[Button(TEXT("Place"), [this, Kind, Key, bPlacing]() { SetMode(bPlacing ? EMode::None : EMode::Place, Kind, Key); }, 11, bPlacing)];
		if (bRemovable)
			R->AddSlot().AutoWidth().Padding(2, 1)[Button(TEXT("✕"), [this, Kind, Key]() {
				if (!Src.Holes.IsValidIndex(HoleI)) return;
				FOTGSourceHole& Ho = Src.Holes[HoleI];
				if (Kind == TEXT("tee") && Ho.Tees.Num() <= 1) { Status = TEXT("A hole needs at least one tee"); Changed(); return; }
				Change();
				if (Kind == TEXT("tee")) Ho.Tees.Remove(Key); else if (Kind == TEXT("aim") && Ho.Aims.IsValidIndex(FCString::Atoi(*Key))) Ho.Aims.RemoveAt(FCString::Atoi(*Key));
				Changed();
			}, 11)];
		V->AddSlot().AutoHeight().Padding(0, 1)[R];
	};
	auto Teal = [](const FString& T) {
		static const TMap<FString, FLinearColor> C = { { TEXT("Black"), FLinearColor(0.02f, 0.02f, 0.02f) }, { TEXT("Blue"), FLinearColor(0.03f, 0.12f, 0.8f) }, { TEXT("White"), FLinearColor::White },
			{ TEXT("Green"), FLinearColor(0.02f, 0.4f, 0.03f) }, { TEXT("Yellow"), FLinearColor(0.85f, 0.6f, 0.02f) }, { TEXT("Red"), FLinearColor(0.72f, 0.02f, 0.02f) },
			{ TEXT("Junior"), FLinearColor(1, 0.25f, 0) }, { TEXT("Par3"), FLinearColor(0.32f, 0.32f, 0.32f) } };
		return C.Contains(T) ? C[T] : FLinearColor::White;
	};
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 2)[Text(TEXT("Tees"), 13, Gold, "Bold")];
	for (const FString& T : FOTGCourseSource::TeesOrder())
	{
		const FVector2D* P = H.Tees.Find(T);
		FString Yd = TEXT("not set");
		if (P) { TArray<FVector2D> L = { *P }; L.Append(H.Aims); L.Add(H.Green); double D = 0; for (int32 k = 1; k < L.Num(); k++) D += FVector2D::Distance(L[k - 1], L[k]); Yd = otg::units::Distance(D); }
		PointRow(Teal(T), T, Yd, TEXT("tee"), T, P != nullptr);
	}
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(TEXT("Aim points (doglegs)"), 13, Gold, "Bold")];
	for (int32 k = 0; k < 2; k++) PointRow(FLinearColor(1, 0.7f, 0.07f), FString::Printf(TEXT("Aim %d"), k + 1), H.Aims.IsValidIndex(k) ? TEXT("set") : TEXT("not set"), TEXT("aim"), FString::FromInt(k), H.Aims.IsValidIndex(k));
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(TEXT("Green and pins"), 13, Gold, "Bold")];
	PointRow(FLinearColor(0.6f, 0.6f, 0.6f), TEXT("Green centre"), TEXT("set"), TEXT("green"), TEXT("0"), false);
	for (const FString& D : FOTGCourseSource::PinDays()) PointRow(FLinearColor(0.8f, 0.02f, 0.03f), D + TEXT(" pin"), H.Pins.Contains(D) ? TEXT("set") : TEXT("not set"), TEXT("pin"), D, false);
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Button(TEXT("Spread pins across green"), [this]() { if (Src.Holes.IsValidIndex(HoleI)) { Change(); AutoPins(Src.Holes[HoleI]); Changed(); } }, 12)];
	return Section(FString::Printf(TEXT("Hole %d  ·  par %d"), H.Number, H.Par), V);
}

// The shapes the map left out that the builder traced from the aerial photo or generated
// (FOTGSourceShape::Src): how many of each kind are the map's against traced, and a list of those
// not looked over yet - least sure first - each to show on the map, keep, or delete. Changing one
// makes it the player's (it leaves the list); kept ones stay dashed, thinner, on the map.
int32 SOTGCourseEditor::ReviewCount(bool bAll) const
{
	int32 N = 0;
	for (const FOTGSourceShape& S : Src.Shapes)
	{
		const FString F = S.Source();
		if (bAll ? (F == TEXT("photo") || F == TEXT("gen")) && !S.bInner : S.ToReview()) N++;
	}
	return N;
}

void SOTGCourseEditor::ShowShape(int32 I)
{
	if (!Src.Shapes.IsValidIndex(I)) return;
	ClearPick();
	SelShape = I;
	const FOTGSourceShape& S = Src.Shapes[I];
	for (int32 h = 0; h < Src.Holes.Num(); h++) if (Src.Holes[h].Number == S.ForHole) HoleI = h;
	if (Canvas.IsValid()) Canvas->Fit(S.Pts, S.Kind == TEXT("fairway") ? 40 : 30);
	Changed();
}

void SOTGCourseEditor::KeepShapes(TFunctionRef<bool(const FOTGSourceShape&)> Which, const FString& Say)
{
	int32 N = 0;
	for (const FOTGSourceShape& S : Src.Shapes) if (S.ToReview() && Which(S)) N++;
	if (!N) return;
	Change();
	for (FOTGSourceShape& S : Src.Shapes) if (S.ToReview() && Which(S)) S.bOk = true;
	Status = FString::Printf(TEXT("%s (%d) - saved with the course when you save"), *Say, N);
	Changed();
}

TSharedRef<SWidget> SOTGCourseEditor::ReviewPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// mapped against traced, kind by kind (the course check's count)
	TArray<FString> Counts;
	for (const FString K : { FString(TEXT("green")), FString(TEXT("fairway")), FString(TEXT("tee")), FString(TEXT("bunker")) })
	{
		int32 Map = 0, Traced = 0, Gen = 0, Own = 0;
		for (const FOTGSourceShape& S : Src.Shapes)
		{
			if (S.Kind != K || S.bInner) continue;
			const FString F = S.Source();
			(F.IsEmpty() ? Map : F == TEXT("photo") ? Traced : F == TEXT("gen") ? Gen : Own)++;
		}
		if (!Traced && !Gen) continue;
		TArray<FString> B = { FString::Printf(TEXT("%d mapped"), Map), FString::Printf(TEXT("%d traced"), Traced) };
		if (Gen) B.Add(FString::Printf(TEXT("%d generated"), Gen));
		if (Own) B.Add(FString::Printf(TEXT("%d yours"), Own));
		Counts.Add(FString::Printf(TEXT("%ss: %s"), *KindLabel(K), *FString::Join(B, TEXT(", "))));
	}
	if (Counts.Num()) V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(FString::Join(Counts, TEXT(" · ")), 12, Ink)];
	// the ones not looked over: least sure first, then by hole
	TArray<int32> List;
	for (int32 i = 0; i < Src.Shapes.Num(); i++) if (Src.Shapes[i].ToReview()) List.Add(i);
	auto Sure = [this](int32 i) { const FOTGSourceShape& S = Src.Shapes[i]; return S.Source() == TEXT("gen") ? -1.0 : S.Conf; };
	List.StableSort([&](int32 A, int32 B) { const bool LA = Sure(A) < 0.5, LB = Sure(B) < 0.5; if (LA != LB) return LA; return Src.Shapes[A].ForHole != Src.Shapes[B].ForHole ? Src.Shapes[A].ForHole < Src.Shapes[B].ForHole : Sure(A) < Sure(B); });
	const int32 All = ReviewCount(true);
	if (!List.Num())
		V->AddSlot().AutoHeight()[Text(FString::Printf(TEXT("All %d looked over. They stay dashed on the map; change any of them like any other shape."), All), 12, Green)];
	else
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Note(TEXT("OpenStreetMap has none of these: the builder traced them from the aerial photo (dashed on the map) or, where the photo showed nothing usable, generated a simple one. Look each over: Show takes you there; reshape it if it's wrong (then it's yours), Keep if it's right, Delete if it isn't there at all. Red ones the tracing was least sure of."))];
	const int32 Shown = FMath::Min(List.Num(), 40);
	for (int32 n = 0; n < Shown; n++)
	{
		const int32 i = List[n];
		const FOTGSourceShape& S = Src.Shapes[i];
		const bool bGen = S.Source() == TEXT("gen"), bDoubt = bGen || S.Conf < 0.5;
		const FString Head = (S.ForHole > 0 ? FString::Printf(TEXT("Hole %d: "), S.ForHole) : FString()) + KindLabel(S.Kind).ToLower();
		const FString Why = bGen ? FString(TEXT("generated - the photo showed nothing usable"))
			: FString::Printf(TEXT("traced, %d%% sure"), FMath::RoundToInt32(FMath::Max(0.0, S.Conf) * 100));
		V->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Head, 12, SelShape == i ? Gold : Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight()[Text(Why, 11, bDoubt ? Warn : Soft)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Show"), [this, i]() { ShowShape(i); }, 11, SelShape == i)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Keep"), [this, i]() {
				if (!Src.Shapes.IsValidIndex(i)) return;
				Change(); Src.Shapes[i].bOk = true; Status = TEXT("Kept - saved with the course when you save"); Changed(); }, 11)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Delete"), [this, i]() {
				if (!Src.Shapes.IsValidIndex(i)) return;
				Change(); Src.Shapes.RemoveAt(i); ClearPick(); Status = TEXT("Deleted (Undo brings it back)"); Changed(); }, 11)]
		];
	}
	if (List.Num() > Shown) V->AddSlot().AutoHeight().Padding(0, 2)[Note(FString::Printf(TEXT("... and %d more: keep or change those above and they come up."), List.Num() - Shown))];
	if (List.Num() > 1)
	{
		int32 NSure = 0;
		for (int32 i : List) if (Sure(i) >= 0.7) NSure++;
		TSharedRef<SHorizontalBox> B = SNew(SHorizontalBox);
		if (NSure) B->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(FString::Printf(TEXT("Keep the sure ones (%d, 70%% or more)"), NSure),
			[this]() { KeepShapes([](const FOTGSourceShape& S) { return S.Source() == TEXT("photo") && S.Conf >= 0.7; }, TEXT("Kept the traced shapes it was sure of")); }, 11)];
		B->AddSlot().AutoWidth()[Button(FString::Printf(TEXT("Keep all %d"), List.Num()), [this]() { KeepShapes([](const FOTGSourceShape&) { return true; }, TEXT("Kept all the traced shapes")); }, 11)];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[B];
	}
	return Section(List.Num() ? FString::Printf(TEXT("Shapes to review (%d)"), List.Num()) : FString(TEXT("Traced shapes")), V);
}

TSharedRef<SWidget> SOTGCourseEditor::ShapePanel()
{
	TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
	for (const FString& K : DrawKinds)
	{
		const bool bOn = Mode == EMode::Draw && ModeKind == K;
		W->AddSlot().Padding(0, 0, 4, 4)[Button(KindLabel(K), [this, K, bOn]() { SetMode(bOn ? EMode::None : EMode::Draw, K); }, 12, bOn)];
	}
	// (found from a click in the photo: SOTGCourseEditorPhoto.cpp FindInPhoto)
	TSharedRef<SWrapBox> Fw = SNew(SWrapBox).UseAllottedSize(true);
	for (const FString K : { FString(TEXT("green")), FString(TEXT("fairway")), FString(TEXT("tee")), FString(TEXT("bunker")), FString(TEXT("water")) })
	{
		const bool bOn = Mode == EMode::Find && ModeKind == K;
		Fw->AddSlot().Padding(0, 0, 4, 4)[Button(KindLabel(K), [this, K, bOn]() { SetMode(bOn ? EMode::None : EMode::Find, K); }, 12, bOn)];
	}
	// (lining the shapes up with the aerial photo: SOTGCourseEditorPhoto.cpp)
	const int32 NOrig = OriginalsCount();
	TSharedRef<SVerticalBox> Ph = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Row(TEXT("Shapes"), Dropdown(AlignChoices(), AlignWhat, [](const FString& K) { return AlignLabel(K); }, [this](const FString& P) { AlignWhat = P; Changed(); }))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[SNew(SBox).ToolTipText(FText::FromString(TEXT("Moves each shape - and turns, sizes and eases its edge a little - so it covers what it is in the course's aerial photo: the sand, the green, the water. Shapes the photo can't place are left. One step of Undo; their first places are kept for Restore original shapes.")))
				[Button(bPhotoBusy ? TEXT("Working…") : TEXT("Auto-align to photo"), [this]() { AutoAlign(); }, 12)]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).ToolTipText(FText::FromString(TEXT("Every shape moved, reshaped or auto-aligned back where it was first - kept with the course, so this works after saving and reopening too.")))
				[Button(FString::Printf(TEXT("Restore original shapes (%d)"), NOrig), [this]() { RestoreOriginals(); }, 12)]]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SBox).ToolTipText(FText::FromString(TEXT("Most of a course's shapes are often off the photo the same way: the photo itself is off the map. Ticked, Auto-align moves the photo by that first - the shapes stay on the ground the game built under them - and then moves each shape only by what's its own. Needs 6 shapes or more.")))
			[Check(TEXT("Move the photo first"), bShiftPhoto, [this](bool b) { bShiftPhoto = b; Changed(); })]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			Src.PhotoShift.IsNearlyZero(0.005) ? StaticCastSharedRef<SWidget>(SNew(SBox)) : StaticCastSharedRef<SWidget>(SNew(SBox).ToolTipText(FText::FromString(TEXT("The photo back where the map service put it (it's kept moved with the course, and moved in the game too when you save).")))
				[Button(FString::Printf(TEXT("Put the photo back (moved %.1f m %s, %.1f m %s)"), FMath::Abs(Src.PhotoShift.X), Src.PhotoShift.X >= 0 ? TEXT("east") : TEXT("west"), FMath::Abs(Src.PhotoShift.Y), Src.PhotoShift.Y >= 0 ? TEXT("north") : TEXT("south")),
					[this]() { Change(); Src.PhotoShift = FVector2D::ZeroVector; Status = TEXT("The photo is back where the map service put it (Undo moves it again)"); Changed(); }, 12)])
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SBox).ToolTipText(FText::FromString(TEXT("Paved ground in the photo big enough for cars (600 m² or more, inside the boundary) that isn't a car park on the map yet, drawn as car parks for you to check.")))
			[Button(TEXT("Find car parks in the photo"), [this]() { FindCarParks(); }, 12)]]
		+ SVerticalBox::Slot().AutoHeight()[Note(TEXT("Moved shapes show where they were first as a dotted line when picked."))];
	return Section(TEXT("Draw a shape"), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[W]
		+ SVerticalBox::Slot().AutoHeight()[Note(TEXT("Click a shape on the map to pick it: drag its corners, drag a corner's middle for a new one, right-click a corner to take it away, drag inside it to move it. A cart path: click along it, double-click to finish."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Text(TEXT("Find one in the photo"), 13, Gold, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Fw]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)[SNew(SBox).ToolTipText(FText::FromString(TEXT("Shows the photo recolored to trace by while finding or drawing a shape: mown turf, sand and water bright, their edges sharpened, rough and trees darker. T on the map goes back and forth.")))
			[Check(TEXT("Tracing view (T)"), bTraceView, [this](bool b) { SetTraceView(b); })]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			!(CanFindStep(-1) || CanFindStep(1)) ? StaticCastSharedRef<SWidget>(SNew(SBox)) : StaticCastSharedRef<SWidget>(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[Text(TEXT("The one just found:"), 12, Ink)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[SNew(SBox).IsEnabled(CanFindStep(-1))[Button(TEXT("Smaller"), [this]() { FindStep(-1); }, 12)]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).IsEnabled(CanFindStep(1))[Button(TEXT("Bigger"), [this]() { FindStep(1); }, 12)]])
		]
		+ SVerticalBox::Slot().AutoHeight()[Note(TEXT("Missing a fairway, green, tee, bunker or pond? Pick its kind, then hold the button and trace round it on the photo - loosely, a little outside its edges, is fine: it's fitted to where the photo changes, inside your trace (where the photo shows no edge, it's drawn as you traced it). Or click inside it, where it looks most like itself, and its color is followed out to its edges. The tracing view (T) recolors the photo so mown turf, sand and water stand out. Where fairway and rough look alike it may take too much or too little: Smaller and Bigger try the other sizes it found. Reshape it if it's off, Undo if it's wrong, or try again a little elsewhere. Right-drag moves the map."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Text(TEXT("Line up with the photo"), 13, Gold, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Ph]);
}

// What the game draws a building as when the player leaves it to it (buildingtypes.js classifyBuildings,
// as the course is put in the game): the map's tags and name, else the clubhouse - 150 m2 or more, the
// closest on average within 350 m of where the round starts and turns - else a shed under 20 m2, a house
FString SOTGCourseEditor::GuessBuildingType(int32 Index) const
{
	static const TMap<FString, FString> FromTag = {
		{ TEXT("house"), TEXT("house") }, { TEXT("detached"), TEXT("house") }, { TEXT("residential"), TEXT("house") }, { TEXT("semidetached_house"), TEXT("house") },
		{ TEXT("terrace"), TEXT("house") }, { TEXT("bungalow"), TEXT("house") }, { TEXT("cabin"), TEXT("house") }, { TEXT("villa"), TEXT("house") },
		{ TEXT("farm"), TEXT("house") }, { TEXT("static_caravan"), TEXT("house") }, { TEXT("apartments"), TEXT("commercial") }, { TEXT("dormitory"), TEXT("commercial") },
		{ TEXT("garage"), TEXT("garage") }, { TEXT("garages"), TEXT("garage") },
		{ TEXT("shed"), TEXT("shed") }, { TEXT("hut"), TEXT("shed") }, { TEXT("storage_tank"), TEXT("shed") }, { TEXT("service"), TEXT("shed") }, { TEXT("toilets"), TEXT("shed") }, { TEXT("kiosk"), TEXT("shed") },
		{ TEXT("barn"), TEXT("barn") }, { TEXT("farm_auxiliary"), TEXT("barn") }, { TEXT("stable"), TEXT("barn") }, { TEXT("cowshed"), TEXT("barn") }, { TEXT("greenhouse"), TEXT("barn") },
		{ TEXT("roof"), TEXT("porch") }, { TEXT("carport"), TEXT("porch") }, { TEXT("shelter"), TEXT("porch") }, { TEXT("pavilion"), TEXT("porch") }, { TEXT("canopy"), TEXT("porch") },
		{ TEXT("clubhouse"), TEXT("clubhouse") },
		{ TEXT("commercial"), TEXT("commercial") }, { TEXT("retail"), TEXT("commercial") }, { TEXT("industrial"), TEXT("commercial") }, { TEXT("warehouse"), TEXT("commercial") },
		{ TEXT("office"), TEXT("commercial") }, { TEXT("school"), TEXT("commercial") }, { TEXT("hotel"), TEXT("commercial") }, { TEXT("church"), TEXT("commercial") },
		{ TEXT("civic"), TEXT("commercial") }, { TEXT("public"), TEXT("commercial") }, { TEXT("hospital"), TEXT("commercial") }, { TEXT("university"), TEXT("commercial") },
		{ TEXT("kindergarten"), TEXT("commercial") }, { TEXT("sports_hall"), TEXT("commercial") }, { TEXT("government"), TEXT("commercial") }, { TEXT("supermarket"), TEXT("commercial") } };
	auto Tagged = [](const FBuilding& B) -> FString {
		const FString Tag = B.Kind.ToLower(), Use = B.Use.ToLower(), Name = B.Name.ToLower();
		if (Name.Contains(TEXT("clubhouse")) || Name.Contains(TEXT("club house")) || Name.Contains(TEXT("pro shop")) || Name.Contains(TEXT("proshop")) || Use == TEXT("club") || Tag == TEXT("clubhouse")) return TEXT("clubhouse");
		if (const FString* T = FromTag.Find(Tag)) return *T;
		for (const TCHAR* U : { TEXT("restaurant"), TEXT("cafe"), TEXT("bar"), TEXT("pub"), TEXT("golf_course"), TEXT("sports_centre") }) if (Use == U) return TEXT("clubhouse");
		return FString();
	};
	TArray<FString> G;
	for (const FBuilding& B : Buildings) G.Add(IsLeftOut(B) ? FString() : Tagged(B));
	if (!G.Contains(TEXT("clubhouse")))
	{
		// (where the round starts and turns: hole 1's tee, 9's green, 10's tee, 18's green)
		TArray<FVector2D> Start;
		auto Tee = [this](int32 h) -> const FVector2D* {
			if (!Src.Holes.IsValidIndex(h)) return nullptr;
			for (const FString& N : FOTGCourseSource::TeesOrder()) if (const FVector2D* P = Src.Holes[h].Tees.Find(N)) return P;
			return nullptr;
		};
		if (const FVector2D* P = Tee(0)) Start.Add(*P);
		if (Src.Holes.IsValidIndex(8)) Start.Add(Src.Holes[8].Green);
		if (const FVector2D* P = Tee(9)) Start.Add(*P);
		if (Src.Holes.IsValidIndex(17)) Start.Add(Src.Holes[17].Green);
		int32 Best = INDEX_NONE;
		double BestD = TNumericLimits<double>::Max();
		for (int32 i = 0; Start.Num() && i < Buildings.Num(); i++)
		{
			if (!G[i].IsEmpty() && G[i] != TEXT("house") && G[i] != TEXT("commercial")) continue;
			if (Buildings[i].Area < 150 || IsLeftOut(Buildings[i])) continue;
			const FVector2D C = Centroid(Buildings[i].Pts);
			double D = 0;
			for (const FVector2D& P : Start) D += FVector2D::Distance(P, C);
			D /= Start.Num();
			if (D < 350 && D < BestD) { BestD = D; Best = i; }
		}
		if (Best != INDEX_NONE) G[Best] = TEXT("clubhouse");
	}
	if (!G.IsValidIndex(Index)) return TEXT("house");
	return !G[Index].IsEmpty() ? G[Index] : Buildings[Index].Area < 20 ? FString(TEXT("shed")) : FString(TEXT("house"));
}

TSharedRef<SWidget> SOTGCourseEditor::SelectionPanel()
{
	if (Struct.Building(SelPlaced) || Struct.Line(SelPlaced)) return PlacedPanel();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (Src.UserTrees.IsValidIndex(SelTree))
	{
		FOTGSourceTree& T = Src.UserTrees[SelTree];
		static const TArray<FString> Sizes = { TEXT("small"), TEXT("medium"), TEXT("large") };
		TArray<FString> Kinds = FOTGCourseSource::Mixes(); Kinds.Append(FOTGCourseSource::Species());
		V->AddSlot().AutoHeight()[Row(TEXT("Size"), Dropdown(Sizes, T.Size, nullptr, [this](const FString& P) { Change(); Src.UserTrees[SelTree].Size = P; Changed(); }))];
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Species"), Dropdown(Kinds, T.Kind, [](const FString& K) { return K == TEXT("auto") || FOTGCourseSource::Mixes().Contains(K) ? FOTGCourseSource::MixLabel(K) : FOTGTreeDesign::SpeciesLabel(K); },
			[this](const FString& P) { Change(); Src.UserTrees[SelTree].Kind = P; Changed(); }))];
		V->AddSlot().AutoHeight()[Note(TEXT("Drag it to move it."))];
		V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("Delete tree"), [this]() { DeleteSelected(); }, 12)];
		return Section(TEXT("Your tree"), V);
	}
	if (Buildings.IsValidIndex(SelBuilding))
	{
		const FBuilding& B = Buildings[SelBuilding];
		if (IsGone(B))
		{
			V->AddSlot().AutoHeight()[Note(TEXT("Taken out: it isn't in the game."))];
			V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("Put it back"), [this]() { Change(); const FBuilding& X = Buildings[SelBuilding]; if (IsLeftOut(X)) Src.BuildingTypes.Remove(X.Key); Struct.PutBack(X.Key); Status.Reset(); Changed(); }, 12)];
			return Section(TEXT("Building"), V);
		}
		const FString* T = Src.BuildingTypes.Find(B.Key);
		auto TypeLabel = [](const FString& K) { for (const auto& BT : BuildingTypes()) if (BT.Key == K) return BT.Value; return K; };
		// (the guess named: what the game draws it as when it's left to it - buildingtypes.js)
		const FString Guess = GuessBuildingType(SelBuilding);
		TArray<FString> Choices = { FString() };
		for (const auto& BT : BuildingTypes()) Choices.Add(BT.Key);
		V->AddSlot().AutoHeight()[Row(TEXT("It's a"), Dropdown(Choices, T ? *T : FString(),
			[TypeLabel, Guess](const FString& K) { return K.IsEmpty() ? TEXT("The game's guess: ") + TypeLabel(Guess) : TypeLabel(K); },
			[this](const FString& K) {
				const FString Key = Buildings[SelBuilding].Key;
				const FString* Cur = Src.BuildingTypes.Find(Key);
				if ((Cur ? *Cur : FString()) == K) return;
				Change();
				if (K.IsEmpty()) Src.BuildingTypes.Remove(Key); else Src.BuildingTypes.Add(Key, K);
				Changed();
			}))];
		V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("%s%s about %d m²%s"), *B.Name, B.Name.IsEmpty() ? TEXT("") : TEXT(" ·"), FMath::RoundToInt(B.Area), B.Kind.IsEmpty() || B.Kind == TEXT("yes") ? TEXT("") : *(TEXT(" · mapped as ") + B.Kind)))];
		V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("Delete building"), [this]() { DeleteSelected(); }, 12)];
		return Section(TEXT("Building"), V);
	}
	if (Roads.IsValidIndex(SelRoad))
	{
		const bool bGone = IsGone(Roads[SelRoad]);
		V->AddSlot().AutoHeight()[Note(bGone ? FString(TEXT("Taken out: it isn't in the game."))
			: FString::Printf(TEXT("A public road from the map (%s), about %d m wide. The aerial photo may still show it faintly on the ground."), *Roads[SelRoad].Kind, FMath::RoundToInt(Roads[SelRoad].Width)))];
		V->AddSlot().AutoHeight().Padding(0, 4)[bGone
			? Button(TEXT("Put it back"), [this]() { Change(); Src.RemovedRoads.Remove(Roads[SelRoad].Key); Status.Reset(); Changed(); }, 12)
			: Button(TEXT("Delete road"), [this]() { DeleteSelected(); }, 12)];
		return Section(TEXT("Road"), V);
	}
	if (SelMany.Num())
	{
		V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("%d found trees picked. Shift-click a tree to add or drop it."), SelMany.Num()))];
		V->AddSlot().AutoHeight().Padding(0, 4)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(FString::Printf(TEXT("Remove %d trees"), SelMany.Num()), [this]() { RemoveMany(); }, 12)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Clear"), [this]() { ClearPick(); Changed(); }, 12)]];
		return Section(TEXT("Trees"), V);
	}
	if (Found.IsValidIndex(SelFound))
	{
		const FFound& F = Found[SelFound];
		const FString Sp = FOTGTreeDesign::SpeciesLabel(F.Kind).ToLower();
		if (F.Design == 1 || F.Design == 3)
		{
			V->AddSlot().AutoHeight()[Note(F.Design == 1
				? FString::Printf(TEXT("A %s taken out in the game's tree designer (R in a round)."), *Sp)
				: FString::Printf(TEXT("A %s added in the game's tree designer (R in a round), about %d m across."), *Sp, FMath::RoundToInt(F.R * 2)))];
			const int32 I = SelFound;
			V->AddSlot().AutoHeight().Padding(0, 4)[Button(F.Design == 1 ? TEXT("Put it back") : TEXT("Take it out"), [this, I]() { DesignUndo(I); }, 12)];
			return Section(F.Design == 1 ? TEXT("Taken out in the game") : TEXT("Added in the game"), V);
		}
		if (F.Design == 2)
		{
			V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("A %s taken out by the game's tree designer: fewer of its species (How many, under R in a round)."), *Sp))];
			const int32 I = SelFound;
			V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("All of this species back"), [this, I]() { DesignUndo(I); }, 12)];
			return Section(TEXT("Taken out in the game"), V);
		}
		V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("A %s the game planted (from the tree-height map, OpenStreetMap or the aerial photo), about %d m across."), *FOTGTreeDesign::SpeciesLabel(F.Kind).ToLower(), FMath::RoundToInt(F.R * 2)))];
		V->AddSlot().AutoHeight().Padding(0, 4)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Remove tree"), [this]() { RemoveFound(false); }, 12)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Replace with my own"), [this]() { RemoveFound(true); }, 12)]];
		if (Review.IsValidIndex(ReviewAt))
			V->AddSlot().AutoHeight().Padding(0, 4)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(FString::Printf(TEXT("In play: %d of %d"), ReviewAt + 1, Review.Num()), 12, Gold)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Previous"), [this]() { ReviewAt = FMath::Max(0, ReviewAt - 1); ShowReview(); }, 11)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Keep, next"), [this]() { ReviewAt++; if (!Review.IsValidIndex(ReviewAt)) { ReviewAt = INDEX_NONE; Status = TEXT("Review done"); } ShowReview(); }, 11)]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Remove, next"), [this]() { RemoveFound(false); ReviewAt++; if (!Review.IsValidIndex(ReviewAt)) { ReviewAt = INDEX_NONE; Status = TEXT("Review done"); } ShowReview(); }, 11)]];
		return Section(TEXT("Found tree"), V);
	}
	if (Src.RemovedTrees.IsValidIndex(SelRemoved))
	{
		V->AddSlot().AutoHeight()[Note(TEXT("A tree the game found was taken out here."))];
		V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("Put it back"), [this]() { RestoreRemoved(); }, 12)];
		return Section(TEXT("Removed tree"), V);
	}
	if (!Src.Shapes.IsValidIndex(SelShape)) return SNullWidget::NullWidget;
	FOTGSourceShape& S = Src.Shapes[SelShape];
	// (a cart path's a line: it stays one - the others are areas, any of them)
	TArray<FString> Kinds = DrawKinds; Kinds.Add(TEXT("trees")); Kinds.Remove(TEXT("cartpath"));
	if (S.IsLine())
	{
		static const TArray<FString> Surfaces = { TEXT("asphalt"), TEXT("concrete"), TEXT("gravel"), TEXT("dirt") };
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Width (m)"), SNew(SBox).WidthOverride(80)[SNew(SSpinBox<double>).MinValue(1).MaxValue(8).Delta(0.1).Value(S.Width)
			.OnValueCommitted_Lambda([this](double X, ETextCommit::Type) { if (!Src.Shapes.IsValidIndex(SelShape) || FMath::IsNearlyEqual(X, Src.Shapes[SelShape].Width)) return; Change(); Src.Shapes[SelShape].Width = X; Changed(); })])];
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Surface"), Dropdown(Surfaces, S.Surface.IsEmpty() ? FString(TEXT("asphalt")) : S.Surface, nullptr,
			[this](const FString& P) { if (P == Src.Shapes[SelShape].Surface) return; Change(); Src.Shapes[SelShape].Surface = P; Changed(); }))];
		double Len = 0;
		for (int32 k = 1; k < S.Pts.Num(); k++) Len += FVector2D::Distance(S.Pts[k - 1], S.Pts[k]);
		V->AddSlot().AutoHeight().Padding(0, 4)[Note(FString::Printf(TEXT("%d points · %.0f m long%s"), S.Pts.Num(), Len, S.Orig.Num() ? TEXT(" · moved (its original kept)") : TEXT("")))];
		V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("Delete cart path"), [this]() { DeleteSelected(); }, 12)];
		return Section(TEXT("Cart path"), V);
	}
	V->AddSlot().AutoHeight()[Row(TEXT("It's a"), Dropdown(Kinds, S.Kind, [this](const FString& K) { return KindLabel(K); }, [this](const FString& P) {
		if (P == Src.Shapes[SelShape].Kind) return;
		Change();
		FOTGSourceShape& Sh = Src.Shapes[SelShape];
		Sh.Kind = P;
		if (!Sh.Src.IsEmpty()) Sh.Src = TEXT("user");   // (a traced or generated one made another kind: the player's now)
		if (Sh.Kind == TEXT("oob")) { const FOTGSourceShape Keep = Sh; Src.Shapes.RemoveAll([](const FOTGSourceShape& X) { return X.Kind == TEXT("oob"); }); Src.Shapes.Add(Keep); SelShape = Src.Shapes.Num() - 1; }
		Changed();
	}))];
	// (where it came from, when not the map: traced from the aerial photo, generated, or yours)
	{
		const FString From = S.Source();
		if (From == TEXT("photo") || From == TEXT("gen"))
		{
			const bool bDoubt = From == TEXT("gen") || S.Conf < 0.5;
			const FString Line = (From == TEXT("gen") ? FString(TEXT("Generated by the builder: the map has none here and the aerial photo showed nothing usable."))
				: FString::Printf(TEXT("Traced from the aerial photo (the map has none here), %d%% sure."), FMath::RoundToInt32(FMath::Max(0.0, S.Conf) * 100)))
				+ (S.bOk ? TEXT(" Looked over and kept.") : TEXT(" Reshape it if it's wrong - then it's yours."));
			V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(S.bOk ? Soft : bDoubt ? Warn : Gold).WrapTextAt(400).Text(FText::FromString(Line))];
			if (!S.bOk && !S.bInner)
				V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Button(TEXT("Keep it (looked over)"), [this]() { if (!Src.Shapes.IsValidIndex(SelShape)) return; Change(); Src.Shapes[SelShape].bOk = true; Status = TEXT("Kept - saved with the course when you save"); Changed(); }, 11)];
		}
		else if (From == TEXT("user") && (S.Kind == TEXT("green") || S.Kind == TEXT("fairway") || S.Kind == TEXT("tee") || S.Kind == TEXT("bunker") || S.Kind == TEXT("water")))
			V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Note(TEXT("Yours: drawn or changed in the editor (the map has none here)."))];
	}
	if (S.Kind == TEXT("trees"))
	{
		static const TArray<FString> Dens = { TEXT("sparse"), TEXT("medium"), TEXT("dense") };
		TArray<FString> Sp = FOTGCourseSource::Mixes(); Sp.Append(FOTGCourseSource::Species());
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Tree density"), Dropdown(Dens, S.Density, nullptr, [this](const FString& P) { Change(); Src.Shapes[SelShape].Density = P; Changed(); }))];
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Species"), Dropdown(Sp, S.Species, [](const FString& K) { return FOTGCourseSource::Mixes().Contains(K) ? FOTGCourseSource::MixLabel(K) : FOTGTreeDesign::SpeciesLabel(K); },
			[this](const FString& P) { Change(); Src.Shapes[SelShape].Species = P; Changed(); }))];
		auto H = [this](double* Val) {
			return SNew(SBox).WidthOverride(70)[SNew(SSpinBox<double>).MinValue(2).MaxValue(40).Delta(1).Value(FMath::IsFinite(*Val) ? *Val : 0)
				.OnValueCommitted_Lambda([this, Val](double X, ETextCommit::Type) { Change(); *Val = X; Changed(); })];
		};
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Heights (m)"), SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[H(&S.HMin)] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[Text(TEXT("to"), 12, Soft)] + SHorizontalBox::Slot().AutoWidth()[H(&S.HMax)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[Button(TEXT("As measured"), [this]() { Change(); Src.Shapes[SelShape].HMin = Src.Shapes[SelShape].HMax = NAN; Changed(); }, 11)])];
	}
	if (S.Kind == TEXT("water") && !S.bInner)
	{
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Water"), Dropdown(S.bFlow, TEXT("A pond or lake"), TEXT("A stream or river"), [this](bool b) { if (b == Src.Shapes[SelShape].bFlow) return; Change(); Src.Shapes[SelShape].bFlow = b; Changed(); }))];
		V->AddSlot().AutoHeight()[Note(S.bFlow ? TEXT("Runs downhill: the water slopes with its banks.") : TEXT("Lies flat."))];
	}
	if (S.Kind == TEXT("penalty"))
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Inside it"), Dropdown(S.bInnerOOB, TEXT("A penalty area"), TEXT("Out of bounds"), [this](bool b) { if (b == Src.Shapes[SelShape].bInnerOOB) return; Change(); Src.Shapes[SelShape].bInnerOOB = b; Changed(); }))];
	V->AddSlot().AutoHeight().Padding(0, 4)[Note(FString::Printf(TEXT("%d points · %s m²%s%s%s"), S.Pts.Num(), *FText::AsNumber(FMath::RoundToInt(PolyArea(S.Pts))).ToString(), S.bInner ? TEXT(" · a cut-out") : TEXT(""),
		S.bAuto ? TEXT(" · found in the photo") : TEXT(""), S.Orig.Num() ? TEXT(" · moved (its original kept)") : TEXT("")))];
	V->AddSlot().AutoHeight().Padding(0, 4)[Button(TEXT("Delete shape"), [this]() { DeleteSelected(); }, 12)];
	return Section(TEXT("Shape"), V);
}

TSharedRef<SWidget> SOTGCourseEditor::TreePanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	static const TArray<FString> Sizes = { TEXT("small"), TEXT("medium"), TEXT("large") };
	static const TArray<FString> Dens = { TEXT("sparse"), TEXT("medium"), TEXT("dense") };
	TArray<FString> Kinds = FOTGCourseSource::Mixes(); Kinds.Append(FOTGCourseSource::Species());
	auto KLabel = [](const FString& K) { return FOTGCourseSource::Mixes().Contains(K) ? FOTGCourseSource::MixLabel(K) : FOTGTreeDesign::SpeciesLabel(K); };
	V->AddSlot().AutoHeight()[Row(TEXT("On the map"), SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Check(TEXT("Shown"), bShowTrees, [this](bool b) { bShowTrees = b; Changed(); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[Check(TEXT("Color by species"), bColourSpecies, [this](bool b) { bColourSpecies = b; Changed(); })])];
	if (!Found.Num()) V->AddSlot().AutoHeight()[Note(TEXT("The trees the game plants show once the course is in the game (Save and put in the game)."))];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Add trees"), [this]() { SetMode(Mode == EMode::AddTree ? EMode::None : EMode::AddTree); }, 12, Mode == EMode::AddTree)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Dropdown(Sizes, TreeSize, nullptr, [this](const FString& P) { TreeSize = P; Changed(); })]
		+ SHorizontalBox::Slot().AutoWidth()[Dropdown(Kinds, TreeKind, KLabel, [this](const FString& P) { TreeKind = P; Changed(); })]
	];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Remove trees"), [this]() { SetMode(Mode == EMode::Cut ? EMode::None : EMode::Cut); }, 12, Mode == EMode::Cut)]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SSlider).Value_Lambda([this]() { return float((CutR - 1) / 29.0); }).OnValueChanged_Lambda([this](float X) { CutR = FMath::RoundToDouble(1 + 29 * X); })]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%.0f m"), CutR * 2)); })]
	];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Draw tree area"), [this]() { const bool bOn = Mode == EMode::Draw && ModeKind == TEXT("trees"); SetMode(bOn ? EMode::None : EMode::Draw, TEXT("trees")); }, 12, Mode == EMode::Draw && ModeKind == TEXT("trees"))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Dropdown(Dens, AreaDensity, nullptr, [this](const FString& P) { AreaDensity = P; Changed(); })]
		+ SHorizontalBox::Slot().AutoWidth()[Dropdown(Kinds, AreaKind, KLabel, [this](const FString& P) { AreaKind = P; Changed(); })]
	];
	auto H = [this](double* Val) { return SNew(SBox).WidthOverride(70)[SNew(SSpinBox<double>).MinValue(2).MaxValue(40).Delta(1).Value(*Val).OnValueCommitted_Lambda([Val](double X, ETextCommit::Type) { *Val = X; })]; };
	V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("New areas' heights"), SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[H(&AreaHMin)] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[Text(TEXT("to"), 12, Soft)] + SHorizontalBox::Slot().AutoWidth()[H(&AreaHMax)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[Text(TEXT("m"), 12, Soft)])];
	if (Found.Num()) V->AddSlot().AutoHeight().Padding(0, 4, 0, 2)[Button(TEXT("Review trees in the line of play"), [this]() { StartReview(); }, 12)];
	// the species on this course: one turned off becomes others
	TMap<FString, int32> Count;
	for (const FFound& F : Found) Count.FindOrAdd(F.Kind)++;
	for (const FString& Off : Src.TreesOff) Count.FindOrAdd(Off);
	if (Count.Num())
	{
		int32 Off = 0;
		for (const auto& KV : Count) Off += Src.TreesOff.Contains(KV.Key) ? 1 : 0;
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[Button(FString::Printf(TEXT("%s Tree species on this course (%d%s)"), bSpeciesOpen ? TEXT("-") : TEXT("+"), Count.Num(),
			Off ? *FString::Printf(TEXT(", %d off"), Off) : TEXT("")), [this]() { bSpeciesOpen = !bSpeciesOpen; Changed(); }, 12)];
		if (!bSpeciesOpen) return Section(TEXT("Trees"), V);
		Count.ValueSort([](int32 A, int32 B) { return A > B; });
		TSharedRef<SWrapBox> W = SNew(SWrapBox).UseAllottedSize(true);
		for (const auto& KV : Count)
		{
			const FString K = KV.Key;
			const bool bOff = Src.TreesOff.Contains(K);
			W->AddSlot().Padding(0, 0, 10, 4)[Check(FString::Printf(TEXT("%s %d"), *FOTGTreeDesign::SpeciesLabel(K), KV.Value), !bOff, [this, K](bool bOn) { Change(); if (bOn) Src.TreesOff.Remove(K); else Src.TreesOff.Add(K); Changed(); }, 11)];
		}
		V->AddSlot().AutoHeight()[W];
		V->AddSlot().AutoHeight()[Note(TEXT("Ticked: grown on this course. A species unticked has its trees become others."))];
	}
	return Section(TEXT("Trees"), V);
}

TSharedRef<SWidget> SOTGCourseEditor::PlantPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Row(TEXT("How many"), SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1)[SNew(SSlider).Value_Lambda([this]() { return Src.PlantAmount / 2.f; }).OnMouseCaptureBegin_Lambda([this]() { Change(); })
			.OnValueChanged_Lambda([this](float X) { Src.PlantAmount = FMath::RoundToFloat(X * 40) / 20; })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Src.PlantAmount * 100))); })])];
	FString Group;
	TSharedPtr<SWrapBox> W;
	for (const FOTGCourseSource::FPlant& P : FOTGCourseSource::Plants())
	{
		if (Group != P.Group)
		{
			Group = P.Group;
			V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(Group, 12, Soft, "Bold")];
			V->AddSlot().AutoHeight()[SAssignNew(W, SWrapBox).UseAllottedSize(true)];
		}
		const FString Pid = P.Id;
		const bool bOff = Src.PlantsOff.Contains(Pid), bExtra = Src.PlantsExtra.Contains(Pid);
		// (each: as the course's region grows it, off, or added)
		static const TArray<FString> States = { TEXT("region"), TEXT("off"), TEXT("added") };
		W->AddSlot().Padding(0, 0, 4, 4)[Row(P.Label, SNew(SBox).WidthOverride(190)[Dropdown(States, bOff ? TEXT("off") : bExtra ? TEXT("added") : TEXT("region"),
			[](const FString& St) { return St == TEXT("off") ? FString(TEXT("Off")) : St == TEXT("added") ? FString(TEXT("Added")) : FString(TEXT("As the region grows it")); },
			[this, Pid](const FString& St) {
				Change();
				Src.PlantsOff.Remove(Pid); Src.PlantsExtra.Remove(Pid);
				if (St == TEXT("off")) Src.PlantsOff.Add(Pid); else if (St == TEXT("added")) Src.PlantsExtra.Add(Pid);
				Changed();
			}, 11)], 150)];
	}
	V->AddSlot().AutoHeight()[Note(TEXT("Each as the course's region grows it, turned off, or added. (Drawn by the web version's game; the Unreal game doesn't draw them yet.)"))];
	return Section(TEXT("Shrubs, flowers and grasses"), V);
}

TSharedRef<SWidget> SOTGCourseEditor::GrassPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Row(TEXT("On the map"), Check(TEXT("Shown"), bShowGrass, [this](bool b) { bShowGrass = b; Changed(); }))];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Paint tall grass"), [this]() { SetMode(Mode == EMode::Paint ? EMode::None : EMode::Paint); }, 12, Mode == EMode::Paint)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Rub out"), [this]() { SetMode(Mode == EMode::Erase ? EMode::None : EMode::Erase); }, 12, Mode == EMode::Erase)]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SSlider).Value_Lambda([this]() { return float((BrushR - 0.5) / 29.5); }).OnValueChanged_Lambda([this](float X) { BrushR = FMath::RoundToDouble((0.5 + 29.5 * X) * 2) / 2; })]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%.0f m"), BrushR * 2)); })]
	];
	V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("%d strokes (amber: painted, grey: rubbed out), on top of the tall grass the game finds in the aerial photo. Rubbed-out grass plays as ordinary rough."), Src.TallGrass.Num()))];
	return Section(TEXT("Tall grass"), V);
}

// A choice from a list, dropped down (the biomes and forests made in the Course builder): the labels
// shown, the one picked now, and what's done with another (by its place in the list)
static TSharedRef<SWidget> Dropdown(const TArray<FString>& Labels, int32 Current, TFunction<void(int32)> OnPick)
{
	TSharedRef<TArray<TSharedPtr<FString>>> Opts = MakeShared<TArray<TSharedPtr<FString>>>();
	for (const FString& L : Labels) Opts->Add(MakeShared<FString>(L));
	const TSharedPtr<FString> Sel = Opts->IsValidIndex(Current) ? (*Opts)[Current] : nullptr;
	// (the options kept alive by the lambdas: the combo box holds only a pointer to them)
	return SNew(SComboBox<TSharedPtr<FString>>)
		.OptionsSource(&Opts.Get())
		.InitiallySelectedItem(Sel)
		.OnGenerateWidget_Lambda([Opts](TSharedPtr<FString> P) { return StaticCastSharedRef<SWidget>(SNew(STextBlock).Font(Font(12)).Text(FText::FromString(P.IsValid() ? *P : FString()))); })
		.OnSelectionChanged_Lambda([Opts, OnPick](TSharedPtr<FString> P, ESelectInfo::Type How) { if (P.IsValid() && How != ESelectInfo::Direct) OnPick(Opts->IndexOfByKey(P)); })
		[SNew(STextBlock).Font(Font(12)).Text(FText::FromString(Sel.IsValid() ? *Sel : FString(TEXT("(none yet)"))))];
}

// The course's forests: a group of trees marked (a click) or drawn round, then thickened or thinned,
// made bigger or smaller, or given a forest from the studio - its species, planted out to its spacing
TSharedRef<SWidget> SOTGCourseEditor::ForestPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (GameDir.IsEmpty())
	{
		V->AddSlot().AutoHeight()[Note(TEXT("Forests are kept with the course in the game: put it there first (Save and put in the game)."))];
		return Section(TEXT("Forests"), V);
	}
	if (!LibForests.Num()) LibForests = OTGLibrary::Forests();
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Mark a forest"), [this]() { SetMode(Mode == EMode::Forest ? EMode::None : EMode::Forest); }, 12, Mode == EMode::Forest)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Draw a forest"), [this]() { const bool bOn = Mode == EMode::Draw && ModeKind == TEXT("forest"); SetMode(bOn ? EMode::None : EMode::Draw, TEXT("forest")); }, 12, Mode == EMode::Draw && ModeKind == TEXT("forest"))]
	];
	// (trees picked - shift-click or shift-drag: made a forest)
	if (SelMany.Num() >= 2)
		V->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(FString::Printf(TEXT("Make a forest of the %d trees picked"), SelMany.Num()), [this]() { const TArray<int32> Many = SelMany; ForestOf(Many); }, 12, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Clear the picks"), [this]() { SelMany.Reset(); Changed(); }, 12)]
		];
	V->AddSlot().AutoHeight()[Note(TEXT("Mark: click inside a group of trees and they become one forest. Or pick the trees yourself (shift-click them, or shift-drag a box round them; shift-click again puts one back) and make a forest of them. Then make it thicker or thinner, its trees bigger or smaller, or give it a forest made in Course builder > Forests."))];
	TSharedRef<SWrapBox> List = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 i = 0; i < Design.Forests.Num(); i++)
		List->AddSlot().Padding(0, 0, 4, 4)[Button(Design.Forests[i].Name, [this, i]() { ClearPick(); SelForest = i; Changed(); }, 12, i == SelForest)];
	if (Design.Forests.Num()) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[List];
	if (Design.Forests.IsValidIndex(SelForest))
	{
		const int32 I = SelForest;
		const FOTGForest& F = Design.Forests[I];
		int32 N = 0;
		for (const FFound& T : Found) N += F.Contains(T.P.X, T.P.Y) ? 1 : 0;
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(FString::Printf(TEXT("%s: %d trees as mapped, %.1f ha"), *F.Name, N, F.AreaM2() / 10000.0), 13, Gold, "Bold")];
		// its trees: their own, or a forest's from the library
		TArray<FString> Presets = { FString() };
		for (const FOTGForestPreset& P : LibForests) Presets.Add(P.Name);
		TArray<FString> PresetLabels = Presets;
		PresetLabels[0] = TEXT("Their own (as mapped)");
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Its trees"), Dropdown(PresetLabels, Presets.IndexOfByKey(F.Preset.IsSet() ? F.Preset.Name : FString()), [this, I, Presets](int32 K) {
			if (!Design.Forests.IsValidIndex(I) || !Presets.IsValidIndex(K)) return;
			FOTGForest& G = Design.Forests[I];
			const FOTGForestPreset* P = LibForests.FindByPredicate([&](const FOTGForestPreset& X) { return X.Name == Presets[K]; });
			G.Preset = P ? *P : FOTGForestPreset();
			SaveForests(P ? FString::Printf(TEXT("%s: %s"), *G.Name, *P->Name) : FString::Printf(TEXT("%s: its own trees"), *G.Name));
		}))];
		auto Slide = [&](const FString& Label, float Lo, float Hi, float FOTGForest::* Field, TFunction<FString(float)> Fmt) {
			V->AddSlot().AutoHeight().Padding(0, 2)[Row(Label, SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(SSlider)
					.Value_Lambda([this, I, Lo, Hi, Field]() { return Design.Forests.IsValidIndex(I) ? (Design.Forests[I].*Field - Lo) / (Hi - Lo) : 0.f; })
					.OnValueChanged_Lambda([this, I, Lo, Hi, Field](float X) { if (Design.Forests.IsValidIndex(I)) Design.Forests[I].*Field = FMath::RoundToFloat((Lo + (Hi - Lo) * X) * 20) / 20; })
					.OnMouseCaptureEnd_Lambda([this, I]() { if (Design.Forests.IsValidIndex(I)) SaveForests(Design.Forests[I].Name + TEXT(" changed")); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
				[SNew(SBox).WidthOverride(90)[SNew(STextBlock).Font(Font(11, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this, I, Field, Fmt]() { return FText::FromString(Design.Forests.IsValidIndex(I) ? Fmt(Design.Forests[I].*Field) : FString()); })]])];
		};
		Slide(TEXT("How many"), FOTGForest::AmountLo, FOTGForest::AmountHi, &FOTGForest::Amount, [](float X) { return FMath::IsNearlyEqual(X, 1.f) ? FString(TEXT("as mapped")) : X <= 0 ? FString(TEXT("none")) : FString::Printf(TEXT("x %g"), FMath::RoundToFloat(X * 10) / 10); });
		Slide(TEXT("Their size"), FOTGForest::SizeLo, FOTGForest::SizeHi, &FOTGForest::Size, [](float X) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(X * 100)); });
		if (F.Preset.IsSet())
			V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Planted out"), Dropdown(F.bFill, FString(TEXT("No: the trees there only")), FString::Printf(TEXT("Yes: %d a hectare"), FMath::RoundToInt(F.Preset.PerHa * F.Amount)), [this, I](bool b) {
				if (Design.Forests[I].bFill == b) return;
				Design.Forests[I].bFill = b;
				SaveForests(b ? TEXT("Planted out to its spacing") : TEXT("Not planted out"));
			}))];
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Go to it"), [this, I]() { if (Canvas.IsValid() && Design.Forests.IsValidIndex(I)) Canvas->Fit(Design.Forests[I].Pts, 80); }, 12)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Join another forest to it"), [this]() { SetMode(Mode == EMode::Join ? EMode::None : EMode::Join); }, 12, Mode == EMode::Join)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Delete this forest"), [this, I]() {
				Design.Forests.RemoveAt(I);
				SelForest = INDEX_NONE;
				SaveForests(TEXT("Forest deleted (its trees as they were)"));
			}, 12)]
		];
		if (Mode == EMode::Join) V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("Click the forest to join to %s: they become one (its settings kept), the gap between them filled in, up to 40 m."), *F.Name))];
		V->AddSlot().AutoHeight()[Note(TEXT("The game draws it as it is here the next time the course is played: no export needed. The ball meets its trees."))];
	}
	return Section(TEXT("Forests"), V);
}

// The course's grass biomes: its tall grass's, and areas drawn with their own (the studio's: the
// Course builder > Grass biomes). The rough is left as it is: one even colour
TSharedRef<SWidget> SOTGCourseEditor::BiomePanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (GameDir.IsEmpty())
	{
		V->AddSlot().AutoHeight()[Note(TEXT("Grass biomes are kept with the course in the game: put it there first (Save and put in the game)."))];
		return Section(TEXT("Grass biomes"), V);
	}
	if (!LibBiomes.Num()) LibBiomes = OTGLibrary::Biomes();
	TArray<FString> Names = { FString() };
	for (const FOTGBiome& B : LibBiomes) Names.Add(B.Name);
	if (AreaBiome.IsEmpty() && LibBiomes.Num()) AreaBiome = LibBiomes[0].Name;
	TArray<FString> Labels = Names;
	Labels[0] = TEXT("The course's own");
	V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("All its tall grass"), Dropdown(Labels, Names.IndexOfByKey(Biomes.Default), [this, Names](int32 K) {
		if (!Names.IsValidIndex(K)) return;
		Biomes.Default = Names[K];
		if (const FOTGBiome* B = OTGLibrary::FindIn(LibBiomes, Biomes.Default)) Biomes.Use(*B);
		SaveBiomes(Biomes.Default.IsEmpty() ? FString(TEXT("The tall grass: the course's own")) : TEXT("The tall grass: ") + Biomes.Default);
	}))];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Mark a patch"), [this]() { SetMode(Mode == EMode::Patch ? EMode::None : EMode::Patch); }, 12, Mode == EMode::Patch)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Draw an area"), [this]() { const bool bOn = Mode == EMode::Draw && ModeKind == TEXT("biome"); SetMode(bOn ? EMode::None : EMode::Draw, TEXT("biome")); }, 12, Mode == EMode::Draw && ModeKind == TEXT("biome"))]
		+ SHorizontalBox::Slot().FillWidth(1)[Dropdown(TArray<FString>(Names.GetData() + 1, Names.Num() - 1), Names.IndexOfByKey(AreaBiome) - 1, [this, Names](int32 K) {
			if (Names.IsValidIndex(K + 1)) AreaBiome = Names[K + 1];
			Changed();
		})]
	];
	V->AddSlot().AutoHeight()[Note(TEXT("Mark: click inside a patch of tall grass (amber) and it becomes an area of the biome picked here. Or draw one round it. An area only changes what kind of tall grass grows where there's tall grass already: it doesn't add any (paint that below). Click an area on the map to pick it."))];
	TSharedRef<SWrapBox> List = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 i = 0; i < Biomes.Areas.Num(); i++)
		List->AddSlot().Padding(0, 0, 4, 4)[Button(FString::Printf(TEXT("%d. %s"), i + 1, *Biomes.Areas[i].Biome), [this, i]() { ClearPick(); SelArea = i; Changed(); }, 12, i == SelArea)];
	if (Biomes.Areas.Num()) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[List];
	if (Biomes.Areas.IsValidIndex(SelArea))
	{
		const int32 I = SelArea;
		V->AddSlot().AutoHeight().Padding(0, 2)[Row(TEXT("Its biome"), Dropdown(TArray<FString>(Names.GetData() + 1, Names.Num() - 1), Names.IndexOfByKey(Biomes.Areas[I].Biome) - 1, [this, I, Names](int32 K) {
			if (!Names.IsValidIndex(K + 1) || !Biomes.Areas.IsValidIndex(I)) return;
			const FString Next = Names[K + 1];
			if (const FOTGBiome* B = OTGLibrary::FindIn(LibBiomes, Next)) { Biomes.Use(*B); Biomes.Areas[I].Biome = Next; }
			SaveBiomes(TEXT("Area: ") + Next);
		}))];
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Button(TEXT("Delete this area"), [this, I]() {
			Biomes.Areas.RemoveAt(I);
			SelArea = INDEX_NONE;
			SaveBiomes(TEXT("Area deleted"));
		}, 12)];
	}
	return Section(TEXT("Grass biomes"), V);
}

TSharedRef<SWidget> SOTGCourseEditor::BuildingPanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Row(TEXT("On the map"), Check(TEXT("Shown"), bShowBuildings, [this](bool b) { bShowBuildings = b; Changed(); }))];
	V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("%d buildings round the course. Click one to say what it is (it changes how the game draws it), or to delete it."), Buildings.Num()))];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Row(TEXT("Roads"), Check(TEXT("Shown"), bShowRoads, [this](bool b) { bShowRoads = b; Changed(); }))];
	V->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("%d public roads. Click one to delete it. Cart paths and car parks are shapes: click one and delete it the same way."), Roads.Num()))];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[StructurePanel()]
		+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("The map's buildings and roads"), V)];
}

// ------------------------------------------------------------------ what's changed, and the popup

TArray<FString> SOTGCourseEditor::ChangeList() const
{
	TArray<FString> Out;
	const FOTGCourseSource& A = Saved;
	const FOTGCourseSource& B = Src;
	if (A.Name != B.Name) Out.Add(FString::Printf(TEXT("Name: %s -> %s"), *A.Name, *B.Name));
	if (A.Location != B.Location) Out.Add(FString::Printf(TEXT("Location: %s -> %s"), *A.Location, *B.Location));
	if (A.Stimp != B.Stimp) Out.Add(FString::Printf(TEXT("Green speed: %g -> %g"), A.Stimp, B.Stimp));
	// the holes (by their place)
	if (A.Holes.Num() != B.Holes.Num()) Out.Add(FString::Printf(TEXT("Holes: %d -> %d"), A.Holes.Num(), B.Holes.Num()));
	auto Near = [](const FVector2D& P, const FVector2D& Q) { return FVector2D::Distance(P, Q) < 0.05; };
	auto Points = [&](const TMap<FString, FVector2D>& X, const TMap<FString, FVector2D>& Y, const TCHAR* What, TArray<FString>& Bits) {
		for (const auto& P : Y)
		{
			const FVector2D* Q = X.Find(P.Key);
			if (!Q) Bits.Add(FString::Printf(TEXT("%s %s added"), *P.Key, What));
			else if (!Near(*Q, P.Value)) Bits.Add(FString::Printf(TEXT("%s %s moved"), *P.Key, What));
		}
		for (const auto& P : X) if (!Y.Contains(P.Key)) Bits.Add(FString::Printf(TEXT("%s %s taken off"), *P.Key, What));
	};
	for (int32 i = 0; i < FMath::Min(A.Holes.Num(), B.Holes.Num()); i++)
	{
		const FOTGSourceHole& X = A.Holes[i];
		const FOTGSourceHole& Y = B.Holes[i];
		TArray<FString> Bits;
		if (X.Par != Y.Par) Bits.Add(FString::Printf(TEXT("par %d -> %d"), X.Par, Y.Par));
		if (X.Index != Y.Index) Bits.Add(FString::Printf(TEXT("index %d -> %d"), X.Index, Y.Index));
		Points(X.Tees, Y.Tees, TEXT("tee"), Bits);
		Points(X.Pins, Y.Pins, TEXT("pin"), Bits);
		if (!Near(X.Green, Y.Green)) Bits.Add(TEXT("green's centre moved"));
		if (X.Aims.Num() != Y.Aims.Num()) Bits.Add(FString::Printf(TEXT("aim points %d -> %d"), X.Aims.Num(), Y.Aims.Num()));
		else for (int32 k = 0; k < X.Aims.Num(); k++) if (!Near(X.Aims[k], Y.Aims[k])) { Bits.Add(TEXT("aim point moved")); break; }
		if (Bits.Num()) Out.Add(FString::Printf(TEXT("Hole %d: %s"), Y.Number, *FString::Join(Bits, TEXT(", "))));
	}
	// the shapes, kind by kind: those not found as they were (changed where there's one new for one gone)
	auto SameShape = [&](const FOTGSourceShape& X, const FOTGSourceShape& Y) {
		if (X.Kind != Y.Kind || X.Pts.Num() != Y.Pts.Num() || X.bInner != Y.bInner || X.bFlow != Y.bFlow || X.bInnerOOB != Y.bInnerOOB || X.Density != Y.Density || X.Species != Y.Species
			|| (X.IsLine() && (!FMath::IsNearlyEqual(X.Width, Y.Width, 0.01) || X.Surface != Y.Surface))) return false;
		for (int32 k = 0; k < X.Pts.Num(); k++) if (!Near(X.Pts[k], Y.Pts[k])) return false;
		return true;
	};
	TArray<FString> Kinds;
	for (const FOTGSourceShape& S : A.Shapes) Kinds.AddUnique(S.Kind);
	for (const FOTGSourceShape& S : B.Shapes) Kinds.AddUnique(S.Kind);
	for (const FString& K : Kinds)
	{
		TArray<const FOTGSourceShape*> Gone, New;
		for (const FOTGSourceShape& S : A.Shapes) if (S.Kind == K) Gone.Add(&S);
		for (const FOTGSourceShape& S : B.Shapes)
		{
			if (S.Kind != K) continue;
			const int32 M = Gone.IndexOfByPredicate([&](const FOTGSourceShape* G) { return SameShape(*G, S); });
			if (M != INDEX_NONE) Gone.RemoveAt(M); else New.Add(&S);
		}
		const int32 Ch = FMath::Min(Gone.Num(), New.Num());
		TArray<FString> Bits;
		if (New.Num() - Ch) Bits.Add(FString::Printf(TEXT("%d added"), New.Num() - Ch));
		if (Ch) Bits.Add(FString::Printf(TEXT("%d changed"), Ch));
		if (Gone.Num() - Ch) Bits.Add(FString::Printf(TEXT("%d deleted"), Gone.Num() - Ch));
		if (Bits.Num()) Out.Add(FString::Printf(TEXT("%s: %s"), *KindLabel(K), *FString::Join(Bits, TEXT(", "))));
	}
	// traced and generated shapes looked over and kept
	{
		auto Kept = [](const FOTGCourseSource& C) { int32 N = 0; for (const FOTGSourceShape& S : C.Shapes) if (S.bOk && (S.Source() == TEXT("photo") || S.Source() == TEXT("gen"))) N++; return N; };
		const int32 D = Kept(B) - Kept(A);
		if (D > 0) Out.Add(FString::Printf(TEXT("Traced shapes kept: %d"), D));
	}
	// the trees
	{
		TArray<const FOTGSourceTree*> Gone;
		for (const FOTGSourceTree& T : A.UserTrees) Gone.Add(&T);
		int32 New = 0;
		for (const FOTGSourceTree& T : B.UserTrees)
		{
			const int32 M = Gone.IndexOfByPredicate([&](const FOTGSourceTree* G) { return Near(G->P, T.P) && G->Size == T.Size && G->Kind == T.Kind; });
			if (M != INDEX_NONE) Gone.RemoveAt(M); else New++;
		}
		const int32 Ch = FMath::Min(Gone.Num(), New);
		TArray<FString> Bits;
		if (New - Ch) Bits.Add(FString::Printf(TEXT("%d added"), New - Ch));
		if (Ch) Bits.Add(FString::Printf(TEXT("%d moved or changed"), Ch));
		if (Gone.Num() - Ch) Bits.Add(FString::Printf(TEXT("%d deleted"), Gone.Num() - Ch));
		if (Bits.Num()) Out.Add(TEXT("Your own trees: ") + FString::Join(Bits, TEXT(", ")));
	}
	{
		int32 Removed = 0, Back = 0;
		for (const FVector2D& P : B.RemovedTrees) if (!A.RemovedTrees.ContainsByPredicate([&](const FVector2D& Q) { return Near(P, Q); })) Removed++;
		for (const FVector2D& P : A.RemovedTrees) if (!B.RemovedTrees.ContainsByPredicate([&](const FVector2D& Q) { return Near(P, Q); })) Back++;
		if (Removed) Out.Add(FString::Printf(TEXT("Trees from the photo: %d removed"), Removed));
		if (Back) Out.Add(FString::Printf(TEXT("Trees from the photo: %d put back"), Back));
	}
	// the tall grass: strokes added after those there were, or some taken back
	{
		int32 Same = 0;
		while (Same < A.TallGrass.Num() && Same < B.TallGrass.Num() && A.TallGrass[Same].Pts == B.TallGrass[Same].Pts && A.TallGrass[Same].bErase == B.TallGrass[Same].bErase) Same++;
		int32 Painted = 0, Rubbed = 0;
		for (int32 k = Same; k < B.TallGrass.Num(); k++) { if (B.TallGrass[k].bErase) Rubbed++; else Painted++; }
		if (Painted) Out.Add(FString::Printf(TEXT("Tall grass: %d stroke%s painted"), Painted, Painted == 1 ? TEXT("") : TEXT("s")));
		if (Rubbed) Out.Add(FString::Printf(TEXT("Tall grass: %d stroke%s rubbed out"), Rubbed, Rubbed == 1 ? TEXT("") : TEXT("s")));
		if (A.TallGrass.Num() > Same) Out.Add(FString::Printf(TEXT("Tall grass: %d earlier strokes taken back"), A.TallGrass.Num() - Same));
	}
	// the buildings
	for (const auto& P : B.BuildingTypes)
	{
		const FString* Was = A.BuildingTypes.Find(P.Key);
		if (!Was || *Was != P.Value)
		{
			const FBuilding* Bd = Buildings.FindByPredicate([&](const FBuilding& X) { return X.Key == P.Key; });
			const FString Which = Bd && !Bd->Name.IsEmpty() ? Bd->Name : FString::Printf(TEXT("at %s"), *P.Key);
			Out.Add(FString::Printf(TEXT("Building %s: %s"), *Which, *P.Value));
		}
	}
	for (const auto& P : A.BuildingTypes) if (!B.BuildingTypes.Contains(P.Key)) Out.Add(FString::Printf(TEXT("Building at %s: back to as found"), *P.Key));
	for (const FString& K : B.RemovedRoads) if (!A.RemovedRoads.Contains(K)) Out.Add(TEXT("Road taken out"));
	for (const FString& K : A.RemovedRoads) if (!B.RemovedRoads.Contains(K)) Out.Add(TEXT("Road put back"));
	Out.Append(Struct.Changes(StructSaved));
	// the looks
	auto Look = [&](const TCHAR* What, bool X, bool Y) { if (X != Y) Out.Add(FString::Printf(TEXT("%s: %s"), What, Y ? TEXT("aerial photo colors") : TEXT("game colors"))); };
	Look(TEXT("Fairways & tees"), A.bPhotoFairway, B.bPhotoFairway);
	Look(TEXT("Greens"), A.bPhotoGreen, B.bPhotoGreen);
	Look(TEXT("Rough"), A.bPhotoRough, B.bPhotoRough);
	if (!(A.PhotoShift - B.PhotoShift).IsNearlyZero(0.005)) Out.Add(B.PhotoShift.IsNearlyZero(0.005) ? FString(TEXT("Aerial photo: back where the map service put it")) : FString::Printf(TEXT("Aerial photo: moved %.1f m %s, %.1f m %s onto the map"), FMath::Abs(B.PhotoShift.X), B.PhotoShift.X >= 0 ? TEXT("east") : TEXT("west"), FMath::Abs(B.PhotoShift.Y), B.PhotoShift.Y >= 0 ? TEXT("north") : TEXT("south")));
	if (A.MowFairway != B.MowFairway) Out.Add(FString::Printf(TEXT("Fairway mowing: %s -> %s"), *FOTGCourseSource::MowLabel(A.MowFairway), *FOTGCourseSource::MowLabel(B.MowFairway)));
	if (A.MowGreen != B.MowGreen) Out.Add(FString::Printf(TEXT("Green mowing: %s -> %s"), *FOTGCourseSource::MowLabel(A.MowGreen), *FOTGCourseSource::MowLabel(B.MowGreen)));
	if (FOTGCourseSource::RoughCm(A.RoughScale) != FOTGCourseSource::RoughCm(B.RoughScale))
		Out.Add(FString::Printf(TEXT("Rough height: %d cm -> %d cm"), FOTGCourseSource::RoughCm(A.RoughScale), FOTGCourseSource::RoughCm(B.RoughScale)));
	if (FOTGCourseSource::NativeCm(A.NativeScale) != FOTGCourseSource::NativeCm(B.NativeScale))
		Out.Add(FString::Printf(TEXT("Tall grass height: %d cm -> %d cm"), FOTGCourseSource::NativeCm(A.NativeScale), FOTGCourseSource::NativeCm(B.NativeScale)));
	for (const FString& S : B.TreesOff) if (!A.TreesOff.Contains(S)) Out.Add(FString::Printf(TEXT("Tree species %s: turned off"), *S));
	for (const FString& S : A.TreesOff) if (!B.TreesOff.Contains(S)) Out.Add(FString::Printf(TEXT("Tree species %s: turned back on"), *S));
	if (A.PlantsOff.Num() != B.PlantsOff.Num() || !A.PlantsOff.Includes(B.PlantsOff) || A.PlantsExtra.Num() != B.PlantsExtra.Num() || !A.PlantsExtra.Includes(B.PlantsExtra))
		Out.Add(TEXT("Shrubs, flowers and grasses: changed"));
	if (!FMath::IsNearlyEqual(A.PlantAmount, B.PlantAmount)) Out.Add(FString::Printf(TEXT("Plants, how many: %d%% -> %d%%"), FMath::RoundToInt(A.PlantAmount * 100), FMath::RoundToInt(B.PlantAmount * 100)));
	return Out;
}

void SOTGCourseEditor::HideDialog()
{
	if (DialogHost.IsValid()) { DialogHost->SetContent(SNullWidget::NullWidget); DialogHost->SetVisibility(EVisibility::Collapsed); }
}

void SOTGCourseEditor::ShowDialog(const FString& Title, const FString& Intro, const TArray<FString>& Lines, TArray<TPair<FString, TFunction<void()>>> Buttons, const FString& Note)
{
	if (!DialogHost.IsValid()) return;
	static const FSlateColorBrush Dimmer(FLinearColor(0, 0, 0, 0.6f));
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (const FString& L : Lines) List->AddSlot().AutoHeight().Padding(0, 1)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ink).AutoWrapText(true).Text(FText::FromString(TEXT("-  ") + L))];
	TSharedRef<SHorizontalBox> Btns = SNew(SHorizontalBox);
	Btns->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
	for (int32 k = 0; k < Buttons.Num(); k++)
	{
		const TFunction<void()> Do = Buttons[k].Value;
		Btns->AddSlot().AutoWidth().Padding(8, 0, 0, 0)[Button(Buttons[k].Key, [this, Do]() { HideDialog(); if (Do) Do(); }, 13, k == 0)];
	}
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(Title, 17, Gold, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).AutoWrapText(true).Text(FText::FromString(Intro))];
	if (Lines.Num()) Body->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SBox).MaxDesiredHeight(380)[SNew(SScrollBox) + SScrollBox::Slot()[List]]];
	if (!Note.IsEmpty()) Body->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Gold).AutoWrapText(true).Text(FText::FromString(Note))];
	Body->AddSlot().AutoHeight()[Btns];
	DialogHost->SetContent(SNew(SBorder).BorderImage(&Dimmer).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[SNew(SBox).WidthOverride(560)[Box(Body, FMargin(20, 16), Solid)]]);
	DialogHost->SetVisibility(EVisibility::Visible);
}

void SOTGCourseEditor::AskSave(int32 Then)
{
	const TArray<FString> L = ChangeList();
	// (what it'll take, said before it starts: seconds, or the whole course rebuilt in the background too)
	const TArray<FString> Full = PlanFull();
	const bool bFirst = Full.Num() == 1 && Full[0].StartsWith(TEXT("putting the course"));
	// (water, the boundary and penalty areas)
	FString Which = Full.Num() > 1 ? FString::Join(TArray<FString>(Full.GetData(), Full.Num() - 1), TEXT(", ")) + TEXT(" and ") + Full.Last() : Full.Num() ? Full[0] : FString();
	if (!Which.IsEmpty()) Which = Which.Left(1).ToUpper() + Which.Mid(1);
	const FString Takes = bFirst ? FString::Printf(TEXT("It isn't in the game yet: Save builds the whole course for it, in the background - %s. Keep editing, or play another course meanwhile."), *FullTime())
		: Full.Num() ? FString::Printf(TEXT("Most of it is in the game in a few seconds. %s %s the whole course rebuilt: Save starts that by itself, in the background - %s. Keep editing or play meanwhile."),
			*Which, Full.Num() == 1 ? TEXT("needs") : TEXT("need"), *FullTime())
		: FString(TEXT("It's in the game in a few seconds."));
	if (!L.Num())
	{
		// (nothing new to save: the game brought up to date with what was - the full export, if saves
		// before left it something to do, else the quick update if the game's behind)
		if (Full.Num()) ShowDialog(TEXT("Finish putting it in the game?"), TEXT("Your changes are saved, but not all of them are in the game yet."), {},
			{ { TEXT("Rebuild now"), [this, Full]() { PutRocksInGame(); QueueFull(Full); } }, { TEXT("Cancel"), nullptr } },
			bFirst ? Takes : FString::Printf(TEXT("%s %s the whole course rebuilt, in the background - %s. Keep editing or play meanwhile."), *Which, Full.Num() == 1 ? TEXT("needs") : TEXT("need"), *FullTime()));
		// (the assistant's rocks aren't part of the quick update: a course loaded again has nothing to
		// save, and they'd never have reached the game)
		else { PutRocksInGame(); Quick(); }
		return;
	}
	ShowDialog(FString::Printf(TEXT("Save %d change%s?"), L.Num(), L.Num() == 1 ? TEXT("") : TEXT("s")),
		TEXT("Since the course was opened or last saved:"), L,
		{ { TEXT("Save"), [this, Then]() { Save(Then); } }, { TEXT("Cancel"), nullptr } }, Takes);
}

void SOTGCourseEditor::AskClose()
{
	const TArray<FString> L = bDirty ? ChangeList() : TArray<FString>();
	if (!L.Num()) { if (OnClose) OnClose(bExported); return; }
	ShowDialog(TEXT("Changes not saved"),
		FString::Printf(TEXT("%d change%s since it was last saved, lost if you close now. (Forests and grass biome areas are kept already: they save as you make them.)"), L.Num(), L.Num() == 1 ? TEXT("") : TEXT("s")), L,
		{ { TEXT("Save and close"), [this]() { Save(3); } }, { TEXT("Close without saving"), [this]() { if (OnClose) OnClose(bExported); } }, { TEXT("Keep editing"), nullptr } });
}
