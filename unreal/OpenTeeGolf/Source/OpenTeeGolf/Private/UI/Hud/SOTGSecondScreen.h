// The second screen: a window of its own on another monitor (Settings > Screen layout picks which,
// and turns it on), showing the parts of the round's HUD the player sends there - the shot data's
// tiles, the minimap, the hole, the wind, who's winning, the launch monitor. Each part can be dragged
// anywhere on it (by its top, which shows when the mouse is over it), and stays where it's put from one
// game to the next (otg::prefs::SecondPlace). Only here: the course's own screen never drags.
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

// One part on the second screen, the player's to drag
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

	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;
	bool IsDragging() const { return bDrag; }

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

	// The parts to show (empty: the words saying they come with a round), by id (SOTGHud::ScreenParts)
	struct FPiece { FString Id, Label; TSharedPtr<SWidget> Widget; };
	void SetPieces(const TArray<FPiece>& Pieces);
	// (the part's top left, as a share of the window: dragged there, or its own place)
	FVector2D PlaceOf(const FString& Id) const;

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

private:
	TSharedPtr<SDPIScaler> Scaler;
	TSharedPtr<SCanvas> Canvas;
	TSharedPtr<SWidget> Waiting;
	TMap<FString, FVector2D> Places;
	TMap<FString, TSharedPtr<SOTGScreenPiece>> Shown;
	FGeometry CanvasGeo;
	void Dragged(const FString& Id, const FVector2D& AbsTopLeft, bool bDone);
};
