// The second screen: a window of its own on another monitor (Settings > Screen layout picks which,
// and turns it on), showing the parts of the round the player sends there - the shot data's tiles,
// the minimap, the hole, the wind, who's winning, the launch monitor - and its own (SOTGSecondPanels:
// the round's shots, the scorecard, this hole and this course in past rounds, the club's averages,
// the last shot traced, the swing replay).
//
// Each part can be dragged anywhere on it (by its top, which shows when the mouse is over it), and
// stays where it's put from one game to the next (otg::prefs::SecondPlace). Its top has a lock: a part
// locked can't be dragged, and the others make room round it. Dragged parts snap to the window's edges
// and to each other's (otg::prefs::SecondSnap), and - unless the menu's "Let parts overlap" is ticked -
// parts never sit on one another (otg::prefs::SecondApart): one let go on another goes to the nearest
// free place (let overlap, it stays on top, snapping only lining it up with that part's edges), and a part that
// grows (more shots, a longer list) moves the others out of its way - where each was put is kept, so
// they go back as it shrinks.
//
// The menu (its button top right, faint until the mouse is over it) ticks each part on or off and
// has the layout's switches: snapping, keeping apart, lock or unlock all, tidy up, and back as it was.
//
// The window lasts the whole game - the menu too, where it says the parts come with a round - and the
// round's HUD (SOTGHud) gives it its parts: its own copies, as one widget can't be in two windows.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SWindow;
class SCanvas;
class SBox;
class SDPIScaler;

// One part on the second screen, the player's to drag (unless it's locked)
class SOTGScreenPiece : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGScreenPiece) {}
		SLATE_ARGUMENT(FString, Label)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	// (dragged: where its top left corner is now, in screen pixels; bDone when it's let go)
	TFunction<void(const FVector2D& AbsTopLeft, bool bDone)> OnDrag;
	TFunction<void()> OnLock;            // (its lock clicked)
	TFunction<bool()> IsLocked;
	TFunction<bool()> IsBlocked;         // (being dragged onto another part: outlined red)

	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;
	bool IsDragging() const { return bDrag; }
	bool Locked() const { return IsLocked && IsLocked(); }

private:
	FVector2D Grab = FVector2D::ZeroVector;   // (where it was taken hold of, from its top left: screen pixels)
	bool bDrag = false;
};

class SOTGSecondScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGSecondScreen) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& Geometry, const double Time, const float Dt) override;

	// The parts to show (empty: the words saying they come with a round), by id (SOTGHud::ScreenParts,
	// SOTGSecondPanels::Parts)
	struct FPiece { FString Id, Label; TSharedPtr<SWidget> Widget; };
	void SetPieces(const TArray<FPiece>& Pieces);
	// (the part's top left, as a share of the window: where it shows now)
	FVector2D PlaceOf(const FString& Id) const;

	// The menu's parts, each ticked on or off: given by the round's HUD (unset: no round - only the
	// layout's switches)
	struct FMenuItem
	{
		FString Id, Label, Group, Note;      // (Note: a line under it - what it needs, if it can't show)
		bool bOn = false, bAvailable = true;
		TFunction<void(bool)> Set;
		TSharedPtr<SWidget> Extra;           // (shown under it: a choice of its own, as the swing replay's camera)
	};
	TFunction<TArray<FMenuItem>()> MenuItems;
	void ShowMenu(bool bShow);
	bool IsMenuShown() const;

	// The layout's switches, as the menu has them
	void LockAll(bool bLock);
	void TidyUp();                       // (every part not locked packed from the top left, in columns)
	void ResetLayout();                  // (every part back in its own place, none locked)

	// The window: opened on the chosen monitor, moved to another, or closed, as the settings have it now
	static void Sync();
	static TSharedPtr<SOTGSecondScreen> Get();
	static TSharedPtr<SWindow> Window();
	// The monitors to pick from: "auto", then each one's ID (Labels: how each reads)
	static TArray<FString> Monitors(TArray<FString>& Labels);
	// A picture of the window, drawn for it alone (not the screen), in Saved/Screenshots/<Name>.png
	static bool Shot(const FString& Name);
	// (testing: a part dragged by the mouse, as the player would - pressed, moved, let go)
	static bool TestDrag(const FString& Id, const FVector2D& ByPx);
	// (testing: whether any two parts shown overlap; and how many)
	static bool TestDragOnto(const FString& Id, const FString& Onto, const FVector2D& Inset);   // (dragged to that part's top left plus Inset)
	static bool TestOn(const FString& A, const FString& B);   // (A and B overlap)
	static int32 TestOverlaps();

private:
	TSharedPtr<SDPIScaler> Scaler;
	TSharedPtr<SCanvas> Canvas;
	TSharedPtr<SWidget> Waiting;
	TSharedPtr<SBox> MenuSlot;
	TArray<FString> Order;                       // (the parts in the order given)
	TMap<FString, FVector2D> Places;             // (where each was put: a share of the window)
	TMap<FString, FVector2D> Actual;             // (where each shows: moved out of others' way - local px)
	TMap<FString, FVector2D> Sizes;              // (each one's size when last laid out)
	TMap<FString, TSharedPtr<SOTGScreenPiece>> Shown;
	FString Blocked;                             // (the part being dragged onto another)
	FVector2D CanvasSize = FVector2D::ZeroVector;
	bool bMenu = false;
	void Dragged(const FString& Id, const FVector2D& AbsTopLeft, bool bDone);
	void ToFront(const FString& Id);
	void AddPieceSlot(const FString& Id, const TSharedRef<class SOTGScreenPiece>& Piece);
	void ToggleLock(const FString& Id);
	void BuildMenu();

	// laying out (local px of the canvas)
	FVector2D SizeOf(const FString& Id) const;
	bool IsShownPiece(const FString& Id) const;
	FVector2D Clamp(const FVector2D& At, const FVector2D& Size) const;
	FVector2D Snap(const FString& Id, FVector2D At, const FVector2D& Size) const;
	// The free place nearest Want for a part of this size, clear of Taken (Want itself if it's free)
	// (no free place - the parts don't all fit at this size: the one that overlaps least, bFree false)
	FVector2D Nearest(const FVector2D& Want, const FVector2D& Size, const TArray<FBox2D>& Taken, bool* bFree = nullptr) const;
	int32 Crowded = 0;                           // (parts that found no free place, last laid out)
	// Every part's place worked out again: the locked where they are, then First (if any), then the
	// rest nearest where they were put
	void Settle(const FString& First = FString());
};
