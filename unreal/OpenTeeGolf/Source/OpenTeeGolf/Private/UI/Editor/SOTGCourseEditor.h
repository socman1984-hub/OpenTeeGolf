// The course editor in the game (the web version's public/js/editor.js, everything it does): a
// top-down map of a built course - its aerial photo (or the ground's shading) - with the holes
// (tees, aim points, the green's centre, the pins), the shapes (greens, fairways, bunkers, tees,
// water, penalty areas, the boundary, tree areas), the trees (found and your own), the tall grass
// you paint and the buildings; and beside it the course's looks, the hole, the selection and the
// tools. Save writes the course's source through the course helper (FOTGCourseSource::SaveBody,
// as the web editor's Save does); "Save and put in the game" exports it again.
//
//  - SOTGEditCanvas: the map, and the mouse and keys on it
//  - SOTGCourseEditor: the page - the canvas, the panels, undo, saving
//
// Its files: SOTGCourseEditor.cpp (opening and saving), SOTGCourseEditorTools.cpp (changes, undo, the
// tools), SOTGCourseEditorPanels.cpp (the panels), SOTGCourseEditorHistory.cpp (the Versions tab),
// SOTGCourseEditorStructures.cpp (the player's own buildings, fences, roads and tracks),
// SOTGEditCanvas.cpp (the map).

#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "Course/OTGCourseSource.h"
#include "World/OTGTreeDesign.h"
#include "World/OTGBiomes.h"
#include "World/OTGStructures.h"
#include "UI/Editor/SOTGEditCanvas.h"
#include "UI/Editor/SOTGMowSwatch.h"

class SBox;
class UTexture2D;
class UOTGHelperSubsystem;

class SOTGCourseEditor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGCourseEditor) : _ReviewFirst(false) {}
		// (opened to review the traced shapes before a round: the first of them shown)
		SLATE_ARGUMENT(bool, ReviewFirst)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args, const FString& CourseId);
	// (each frame, before the layout - not in Tick, which runs as it's drawn: panels made there
	// are drawn once unmeasured, piled on each other)
	EActiveTimerReturnType Pulse(double Time, float Dt);
	TFunction<void(bool bExported)> OnClose;

	// ---- the course and what's picked (the canvas reads and changes them)
	FString Id;
	FOTGCourseSource Src;
	bool bLoaded = false, bDirty = false;
	bool bReviewFirst = false;             // (opened from Start the round: the shapes to review shown)
	int32 HoleI = 0;
	int32 SelShape = INDEX_NONE, SelTree = INDEX_NONE, SelFound = INDEX_NONE, SelRemoved = INDEX_NONE, SelBuilding = INDEX_NONE, SelRoad = INDEX_NONE;
	TArray<int32> SelMany;                 // (found trees, picked together)
	// The player's own buildings, fences, roads and tracks (structures.json in the game's folder; the panels
	// and tools: SOTGCourseEditorStructures.cpp), as they are here and as last read or saved; the picked one's id
	FOTGStructures Struct, StructSaved;
	FString SelPlaced;
	void PutBuilding(const FVector2D& P);   // (EMode::PutBuilding, ModeKey its type)
	float StructYaw = 0;                    // (the way the next one's turned)
	enum class EMode : uint8 { None, Draw, Place, AddTree, Cut, Paint, Erase, Forest, Patch, Join, Find, PutBuilding };
	EMode Mode = EMode::None;
	FString ModeKind, ModeKey;             // (Draw: the shape's kind; Place: tee/aim/green/pin and which)
	TArray<FVector2D> DrawPts;
	// the tools' settings
	FString TreeSize = TEXT("medium"), TreeKind = TEXT("auto"), AreaDensity = TEXT("medium"), AreaKind = TEXT("auto");
	double AreaHMin = 10, AreaHMax = 18, CutR = 6, BrushR = 4;
	bool bShowPhoto = true, bShowTrees = true, bShowGrass = true, bShowBuildings = true, bShowRoads = true, bColourSpecies = false;
	// Photo only: nothing drawn over the photo (or the shading) - the shapes, holes, trees, grass,
	// buildings all hidden - to see what's under them; H or the top bar's tick box goes between the two
	bool bPhotoOnly = false;
	void SetPhotoOnly(bool b) { bPhotoOnly = b; Changed(); }
	// the trees the game found (the course's play data, when it's in the game), the buildings
	// (Design: what the game's tree designer - R in a round - did to it: 0 nothing, 1 took it out,
	// 2 took it out with its species' "how many", 3 added it)
	struct FFound { FVector2D P; float R = 3, H = 10; FString Kind; uint8 Design = 0; };
	TArray<FFound> Found;
	FOTGTreeDesign Design;           // (the course's trees_design.json, in the game's folder)
	// (the level's corner, course metres: the design's rocks stand at X - LevelX0, LevelZ1 - Z)
	double LevelX0 = 0, LevelZ1 = 0;
	bool bLevelKnown = false;
	// The rocks the player's AI assistant laid (Src.Rocks) put in the game's design as added rocks,
	// those put there before replaced: on Save (SOTGCourseEditorAssistant.cpp). How many now
	int32 PutRocksInGame();
	FString GameDir;
	void DesignUndo(int32 FoundI);   // (the designer's change to this tree taken back, and saved)
	// The course's forests (Design.Forests) and grass biomes (biomes.json), both in the game's folder
	// and saved there as they change - the game reads them as it builds the course. The library's
	// biomes and forests (the studio's: OTGBiomes.h) to give them.
	FOTGCourseBiomes Biomes;
	TArray<FOTGBiome> LibBiomes;
	TArray<FOTGForestPreset> LibForests;
	int32 SelForest = INDEX_NONE, SelArea = INDEX_NONE;
	FString AreaBiome;               // (the biome a new area's drawn with)
	void MarkForest(const FVector2D& P);   // (the group of found trees round P, as one forest)
	void ForestOf(const TArray<int32>& In); // (these found trees, as one forest)
	void JoinForest(const FVector2D& P);   // (the forest at P joined to the picked one)
	void MarkPatch(const FVector2D& P);    // (the patch of tall grass round P - found or painted - as an area of AreaBiome)
	void SaveForests(const FString& Say);
	void SaveBiomes(const FString& Say);
	int32 CurrentTab() const { return Tab; }
	struct FBuilding { TArray<FVector2D> Pts; FString Name, Kind, Use, Key; double Area = 0; };
	TArray<FBuilding> Buildings;
	// (left out of the course built, or taken out in a round's designer since: Struct.Gone)
	bool IsLeftOut(const FBuilding& B) const { const FString* T = Src.BuildingTypes.Find(B.Key); return T && *T == TEXT("removed"); }
	bool IsGone(const FBuilding& B) const { return IsLeftOut(B) || Struct.IsGone(B.Key); }
	// the public roads round it (the helper's roads.json); Key: public/js/roads.js roadKey
	struct FRoad { TArray<FVector2D> Pts; FString Kind, Key; double Width = 6; };
	TArray<FRoad> Roads;
	bool IsGone(const FRoad& R) const { return Src.RemovedRoads.Contains(R.Key); }
	// the map's picture: the aerial photo over [X0, X0 + SizeM] x [Z1 - SizeM, Z1], or the ground's shading
	TStrongObjectPtr<UTexture2D> Photo, Shade, Heather;
	TSharedPtr<FSlateBrush> PhotoBrush, ShadeBrush, HeatherBrush;
	double HeatherX0 = 0, HeatherZ1 = 0, HeatherW = 0, HeatherH = 0;   // (the tall grass the game found in the aerial photo)
	TArray<uint8> HeatherPx;                                          // (and its cells, 1 where it's tall grass: row 0 at HeatherZ1)
	int32 HeatherPxW = 0, HeatherPxH = 0;
	double HeatherRes = 0;
	double PhotoX0 = 0, PhotoZ1 = 0, PhotoSizeM = 0, ShadeX0 = 0, ShadeZ1 = 0, ShadeW = 0, ShadeH = 0;
	// reviewing the trees in the line of play: the found ones, one at a time
	TArray<int32> Review;
	int32 ReviewAt = INDEX_NONE;

	// ---- changes (the canvas calls these)
	void Change();                         // (before each: one undo step)
	void Undo();
	void Changed();                        // (after: the panels again)
	void SetMode(EMode M, const FString& Kind = FString(), const FString& Key = FString());
	void FinishDraw();
	void PlacePoint(const FVector2D& P);
	void ClearPick();
	void DeleteSelected();
	void StructTest(const FVector2D& P);
	int32 CutTrees(const FVector2D& P);
	void RemoveFound(bool bReplace);
	void RemoveMany();
	void RestoreRemoved();
	void FitHole();
	void FitAll();
	void SetStatus(const FString& S) { Status = S; }
	TArray<FVector2D> HoleLine(const FOTGSourceHole& H) const;
	bool Shapes_Valid(int32 I) const { return Src.Shapes.IsValidIndex(I); }

	// ---- the shapes against the course's aerial photo (SOTGCourseEditorPhoto.cpp)
	// Auto-align: each shape (AlignWhat: all, the picked one, this hole's, or one kind) moved - and
	// turned, sized and its edge eased a little - onto what it is in the photo: the colours inside it
	// told from those round it, and the place found where they differ most. One undo step; where each
	// was first is kept (FOTGSourceShape::Orig, saved) for Restore original shapes, any time after.
	// Find car parks: paved ground in the photo that no map has, drawn as car parks.
	FString AlignWhat = TEXT("all");
	static const TArray<FString>& AlignChoices();
	static FString AlignLabel(const FString& K);
	void AutoAlign();
	void RestoreOriginals();
	void FindCarParks();
	// Find in the photo (EMode::Find, ModeKind the kind): a green, fairway, tee, bunker or pond the map
	// and the builder missed, found from a click inside it - the colours and texture there learned, the
	// area round grown over what looks the same until it would spill into what doesn't, and outlined
	// as the player's shape
	// (or from a scribble the player dragged inside it: all under the stroke taken as the kind, learned
	// from, and grown out from)
	void FindInPhoto(const FVector2D& At, const TArray<FVector2D>& Stroke = TArray<FVector2D>());
	// (or traced round: a loop the player dragged round where it is, loosely - the kind learned from
	// inside it, what isn't from a band round it outside, and the shape fitted to where the photo
	// changes from one to the other; the loop itself if the photo doesn't show its edge)
	void FindInLasso(const TArray<FVector2D>& Loop);
	static bool IsLasso(const TArray<FVector2D>& Stroke);   // (a drag that goes round something, not a scribble)
	// Tracing view: the photo recoloured to trace by - mown turf, sand and water bright and their edges
	// sharpened, rough and trees darkened - shown only while finding or drawing a shape; T or the tick
	// box on the Shapes panel goes between it and the photo
	bool bTraceView = false;
	void SetTraceView(bool b);
	bool ShowingTraceView() const { return bTraceView && (Mode == EMode::Find || Mode == EMode::Draw) && TraceBrush.IsValid(); }
	TStrongObjectPtr<UTexture2D> TracePhoto;
	TSharedPtr<FSlateBrush> TraceBrush;
	bool bTraceBusy = false;
	double FindStrokeR() const;   // (how wide a scribble's stroke counts, m: half its width)
	// (the last one found: Smaller and Bigger redraw it at the next of the sizes it could be, while it's
	// as found - FFindCtx in SOTGCourseEditorPhoto.cpp)
	struct FFindCtx;
	TSharedPtr<FFindCtx> FindLast;
	int32 FindShape = INDEX_NONE;
	bool CanFindStep(int32 Dir) const;
	void FindStep(int32 Dir);
	void FindTestStep();
	void LassoTestStep();
	int32 FindTest = 0;
	double FindTestAt = 0;
	int32 OriginalsCount() const;
	bool bPhotoBusy = false;
	struct FPhotoPixels { TSharedPtr<const TArray<uint8>> Rgb; int32 N = 0; double X0 = 0, Z1 = 0, SizeM = 0; };   // (the photo, 3x3 softened: N x N, row 0 north)
	TSharedPtr<const FPhotoPixels> PhotoPixels();   // (where the photo is now: moved by the course's photo shift)
	TSharedPtr<const FPhotoPixels> PhotoPx;         // (as the game's photo.jpg has it)
	// the photo moved onto the map: the course's shift, less what the game's photo.jpg already has (photo_shift.json)
	bool bShiftPhoto = true;
	FVector2D PhotoApplied = FVector2D::ZeroVector;
	FVector2D PhotoOffset() const { return Src.PhotoShift - PhotoApplied; }
	void ReloadPhoto();

	// ---- what the player's own AI assistant did to the course (SOTGCourseEditorAssistant.cpp; the
	// helper's lib/coursemcp.js): its change sets, each change with where it is - listed on the AI
	// assistant tab and marked on the map while that tab is open - and the changes waiting for the
	// player's yes ("Ask me before each change")
	struct FAssistItem { FString Id, Type, Text, Why; bool bAt = false; FVector2D P = FVector2D::ZeroVector; double R = 4; TArray<FVector2D> Pts; bool bKept = false, bRemoved = false; };
	struct FAssistSet { FString Id, By, Note, At, Undone; int32 Made = 0; TArray<FAssistItem> Changes; TArray<FString> Look; bool bLookKept = false, bLookRemoved = false; FString Archived; };
	TArray<FAssistSet> AssistSets;         // (newest first)
	TArray<FAssistItem> AssistPending;
	bool bAssistApprove = false, bAssistMarks = true, bAssistShowArchived = false;
	FString AssistPicked;                  // (the change shown: a waiting one's id, or <set id>:<index>)
	// (the wish list: what the game can't build yet, as the helper writes it out for the Discord - one
	// part a message, under Discord's 2000 characters - and what its last Copy said)
	int32 WishCount = 0;
	TArray<FString> WishParts;
	FString WishNote;
	FString AssistCopied;                  // (what the last Copy button on the tab put on the clipboard: said under the buttons)
	static constexpr int32 AssistTab = 8;
	// ---- the course's earlier versions (SOTGCourseEditorHistory.cpp; the helper's lib/history.js): one kept
	// with every save, listed on the Versions tab with the space it takes; two compared, the differences
	// marked on the map while that tab is open; the course put back as it was in one; and deleted
	struct FHistVersion { FString Id, At, Kind, By, Note; TArray<FString> Did; double Bytes = 0; bool bCurrent = false, bMoved = false; };
	// (What: added, removed or changed; Was: a changed shape as it was; From: where a tee or pin was)
	struct FHistItem { FString What, Text; bool bAt = false, bLine = false, bFrom = false; FVector2D P = FVector2D::ZeroVector, From = FVector2D::ZeroVector; double R = 4; TArray<FVector2D> Pts, Was; };
	struct FHistGroup { FString Title, Text; int32 Count = 0; TArray<FHistItem> Items; };
	TArray<FHistVersion> HistVersions;     // (newest first)
	TArray<FHistGroup> HistGroups;         // (what the last Compare found)
	bool bHistMarks = true;
	FString HistPicked;                    // (the difference shown: <group>:<item>)
	static FLinearColor HistColour(const FString& What);
	static constexpr int32 HistoryTab = 9;
	// (the assistant changed the saved course after it was read here: Save would write over that)
	bool AssistStale() const { return bAssistKnown && AssistStamp != AssistLoaded; }

private:
	UOTGHelperSubsystem* Helper() const;
	void Loaded();
	void LoadExtras();
	void MakeShade();
	void Rebuild();
	// 0 (or 1) save and put it in the game - the quick update, then the full export by itself when the
	// change needs it (PlanFull); 2 save and the full export; 3 as 0, then close
	void Save(int32 Then, bool bAssistChecked = false);
	TSharedRef<SWidget> AssistantPanel();
	void AssistRead(const TSharedPtr<class FJsonObject>& O);
	void AssistRefresh(TFunction<void()> Then = nullptr);
	void AssistPost(const FString& What, const TSharedRef<class FJsonObject>& Body, TFunction<void(TSharedPtr<class FJsonObject>)> Then);
	void AssistDecide(const TArray<FString>& Ids, bool bApply);
	void AssistUndo(const FString& SetId);
	// The player's word on one change of a set made: Index its change (AssistLook: the set's look, AssistAll:
	// all not yet decided, keep only); bKeep keeps it, else it's taken out of the saved course
	static constexpr int32 AssistLook = -1, AssistAll = -2;
	void AssistOne(const FString& SetId, int32 Index, bool bKeep);
	// A change set put away from the list (or back): the course is untouched. SetId "undone": every set taken back
	void AssistArchive(const FString& SetId, bool bOn);
	void AssistShow(const FAssistItem& I, const FString& Key);
	void AssistPulse();
	void ReloadSource(const FString& Say, TFunction<void()> Then = nullptr);
	void LoadDesigns();   // (the game's trees for the course, and what its designers saved for it)
	TSharedRef<SWidget> HistoryPanel();
	void HistCall(const FString& Verb, const FString& Path, const TSharedPtr<class FJsonObject>& Body, TFunction<void(TSharedPtr<class FJsonObject>)> Then);
	void HistRefresh();
	void HistClear();
	void HistCompare(const FString& A, const FString& B, const FString& Under = FString());   // (Under: the version whose button it was, what is found shown under it)
	void HistShow(const FHistItem& I, const FString& Key);
	bool HistCanGoBack();
	void HistRestore(const FString& Which);
	void HistDoRestore(const FString& Which, const FString& When);
	void HistDelete(const FString& Which, bool bAsked = false);   // (asked twice; Which empty: all but the course now)
	void HistDoDelete(const FString& Which);
	bool bHistKnown = false, bHistLoaded = false, bHistBusy = false, bHistAll = false;   // (Known: asked for since it last changed)
	double HistBytes = 0, HistAllBytes = 0;
	int32 HistCourses = 0;
	FString HistA, HistB = TEXT("now"), HistSaid, HistError;   // (the two to compare; what was found; what went wrong)
	FString HistUnder;                     // (the version what was found is shown under; empty: in the Compare box)
	TSet<FString> HistOpen;                // (the groups of differences opened to their lists)
	bool HistTestStep();
	int32 HistTest = 0;
	double HistTestAt = 0;
	// (the assistant's change sets the game has, noted in its folder: what it did with the editor shut
	// is in the saved source but not in the game till the course is rebuilt for it)
	void AssistInGame();
	FString AssistSeenFile() const;
	FString AssistStamp, AssistLoaded, AssistSig;   // (the sets the helper has now; those the source read here holds)
	bool bAssistKnown = false, bAssistBusy = false;
	bool bAssistToGame = false;            // (its changes read into the editor, not in the game yet: Save puts them in)
	double AssistNext = 0;
	TSet<FString> AssistOpen;              // (the change sets opened to their lists)
	// What's changed since the course was opened or last saved (Saved), a line each: shown before a
	// save to confirm it, and on closing with changes not saved
	FOTGCourseSource Saved;
	TArray<FString> ChangeList() const;
	void AskSave(int32 Then);
	void AskClose();
	// One Save does what the change needs: the quick update (seconds), and the full export after it
	// (minutes, in the background) for what the quick update can't do - said before saving, with how long
	TArray<FString> PlanFull() const;     // (what the full export is needed for: still to do from saves before, and this change)
	FString FullTime() const;             // (how long it takes: as last time on this course, or 5 to 15 minutes)
	FString FullSecondsFile() const;      // (the course's last full export's time, kept in the game's folder)
	void QueueFull(const TArray<FString>& Why);
	// (Note: a line in gold under the list - what pressing the first button will do, and how long it takes)
	void ShowDialog(const FString& Title, const FString& Intro, const TArray<FString>& Lines, TArray<TPair<FString, TFunction<void()>>> Buttons, const FString& Note = FString());
	void HideDialog();
	TSharedPtr<SBox> DialogHost;
	void Quick(bool bThenClose = false);   // (the saved edits in the game, only the parts they changed: OTGQuickUpdate)
	FOTGCourseSource Applied;   // (the course as the game's folder has it: what the quick update compares with)
	bool bQuicking = false;
	// (how far the quick update is, 0-1, the step it's on, when it began: the top bar's progress bar and
	// time left; the full export's from its job)
	float QuickFrac = 0.f;
	FString QuickStep;
	double QuickStart = 0;
	float ExportFrac = -1.f;   // (-1: no full export running)
	TSharedRef<SWidget> TopBar();
	TSharedRef<SWidget> CoursePanel();
	// The ground's grass, surface by surface (the Grass tab): the course's turf.json in its game folder, as
	// the in-round grass designer saves it - each a picture to pick from (SOTGCourseEditorPanels.cpp)
	TSharedRef<SWidget> TurfPanel();
	TSharedPtr<class FJsonObject> TurfJson;
	TMap<FString, TSharedPtr<FSlateBrush>> TurfBrushes;
	TArray<TStrongObjectPtr<class UTexture>> TurfTex;
	FString TurfSaved;   // (a word after a pick: saved, or why not)
	TMap<FString, TSharedPtr<FSlateBrush>> TurfOwnBrushes;   // (each surface's own grass, as the game draws it when none is picked)
	TMap<FString, FString> TurfOwnFolder;   // (and which of the grasses that is, when it's one of them)
	TMap<FString, TSharedPtr<FSlateBrush>> TurfBigBrushes;   // (the big picture of each: a grass's folder, or own:<slot>)
	FString TurfHoverSlot, TurfHoverKey;   // (the tile the mouse is over: the big picture shows it, else the one in use)
	TSet<FString> TurfOpen;   // (the surfaces opened to their pictures: all closed to begin with)
	bool bSandOpen = false;   // (the bunker sand's pictures open)
	TMap<FString, TSharedPtr<FSlateBrush>> SandBrushes;   // (each sand's picture, by key: "" the game's raked sand)
	// The preview pinned over the Grass tab's list (it stays as the list scrolls): a close-up of the grass,
	// and the surface from a few steps up as the game lays it - its mix, in its shares (the % sliders); drag
	// moves over it, the wheel zooms. The surface shown: the one the mouse is over, else the last opened
	TSharedRef<SWidget> TurfPinned();
	FString TurfFocus;
	bool bTurfHoverMix = false;   // (the mouse over a tile's Mix in box: the preview shows it mixed in)
	TMap<FString, class UTexture*> TurfTexByKey;   // (each grass's picture: a folder, or own:<slot>; kept by TurfTex)
	TStrongObjectPtr<class UMaterialInstanceDynamic> TurfMixMID;
	TSharedPtr<FSlateBrush> TurfMixBrush;
	FVector2D TurfPan = FVector2D::ZeroVector;
	float TurfTiles = 1.6f;   // (how high the preview looks from, in metres - standing: the ground seen across, as in the game)
	// (a surface's grass as turf.json has it: the main one, those mixed in, their shares 0-1 - none: equal)
	void TurfState(const FString& Slot, FString& Main, TArray<FString>& Mix, TArray<float>& Share) const;
	void SaveTurfFile();
	TSharedPtr<class SScrollBox> SideScroll;   // (the side panel's: where it was scrolled kept when it's built again)
	int32 SideScrollTab = -1;
	TSharedRef<SWidget> HolePanel();
	void SortHoles(int32 Number);
	TSharedRef<SWidget> ShapePanel();
	// Shapes to review: those the builder traced from the aerial photo or generated where the map has
	// none (FOTGSourceShape::Src), to show, keep or delete (SOTGCourseEditorPanels.cpp)
	TSharedRef<SWidget> ReviewPanel();
	void KeepShapes(TFunctionRef<bool(const FOTGSourceShape&)> Which, const FString& Say);
public:
	int32 ReviewCount(bool bAll) const;   // (still to look over; bAll: every traced or generated one)
	void ShowShape(int32 I);              // (picked, its hole picked, the map on it)
private:
	TSharedRef<SWidget> SelectionPanel();
	FString GuessBuildingType(int32 Index) const;   // (what the game draws it as, left to it: buildingtypes.js)
	TSharedRef<SWidget> TreePanel();
	TSharedRef<SWidget> PlantPanel();
	TSharedRef<SWidget> GrassPanel();
	TSharedRef<SWidget> BuildingPanel();
	TSharedRef<SWidget> StructurePanel();
	TSharedRef<SWidget> PlacedPanel();
	bool FinishStructure(const TArray<FVector2D>& P);
	bool SaveStructures();
	FString StructWhat = TEXT("house");     // (what's added next, and the look and size its kind gets)
	TMap<FString, FString> StructLook;
	TMap<FString, FVector2f> StructSize;
	bool bStructSlide = false;
	bool bStructTested = false;
	TSharedRef<SWidget> ForestPanel();
	TSharedRef<SWidget> BiomePanel();
	void AutoPins(FOTGSourceHole& H);
	void StartReview();
	void ShowReview();

	struct FSnap
	{
		TArray<FOTGSourceHole> Holes; TArray<FOTGSourceShape> Shapes; TArray<FOTGSourceTree> UserTrees; TArray<FVector2D> RemovedTrees;
		TArray<FOTGGrassStroke> TallGrass; TMap<FString, FString> BuildingTypes; TSet<FString> RemovedRoads;
		FString Name, Location; double Stimp; bool bPF, bPG, bPR; FVector2D PhotoShift; FString MowF, MowG; float RS, NS; TSet<FString> TreesOff, PlantsOff, PlantsExtra; float PlantAmount;
		FOTGStructures Struct;
	};
	FSnap Snap() const;
	void Restore(const FSnap& S);
	TArray<FSnap> UndoStack;

	TSharedPtr<SOTGEditCanvas> Canvas;
	TSharedPtr<SBox> Side, Top;
	FString Status;
	bool bExporting = false, bExported = false, bWantExport = false;
	// What saved edits still need the full export for (the quick update's NeedsFull, gathered up till the
	// full export's done; "the first time" before the course is in the game): Save starts it, and the top
	// bar points at Save while there's any left (a full export that failed, or the editor closed first). Kept in the game's folder (needs_full.txt, a line each) for the next time the
	// editor opens; older than the course's play.json, a full export has been since
	TArray<FString> FullNeeds;
	FString FullNeedsFile() const;
	void SetFullNeeds(const TArray<FString>& Needs);
	void LoadFullNeeds();
	FString JobShown;
	int32 PanelKey = 0;   // (bumped when the panels need making again)
	int32 PanelBuilt = -1;
	// the side panel: one section at a time, on tabs (Hole Shapes Trees Tall grass Course Plants Buildings)
	int32 Tab = 0;
	bool bSpeciesOpen = false;   // (the trees' species list, folded away until opened)
public:
	void ShowTab(int32 T) { Tab = T; Changed(); }
private:
	// (-editortest=<id>: the editor open, a screenshot; -editortestfix: a hole's par of 10 or more set to 4, saved, quit)
	int32 TestStep = 0;
	double TestAt = 0;
	float TestShotFrac = 0.25f;   // (-editortestprogress: the quick update run as it is, shots as its bar passes 25% and 60%, and when it's done)
	bool bForestTested = false, bExtraTested = false, bDialogTested = false, bReviewTested = false, bPondTested = false;
	int32 NextTest = 0;
	// (-editortestalign[=X,Z]: the map there, Auto-align, Undo, Auto-align again, Find car parks, a screenshot of each, saved;
	// -editortestrestore[=X,Z]: the originals counted, Restore original shapes, a screenshot, saved)
	int32 AlignTest = 0;
	double AlignTestAt = 0;
	void AlignTestStep();   // (-editortestforest=X,Z[,preset] [-editortestbiome=<biome>]: a forest marked there, an area of that biome round it)
};
