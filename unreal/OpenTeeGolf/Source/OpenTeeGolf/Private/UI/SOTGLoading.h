// The loading screen while an exported course is built (AOTGRuntimeCourse::BuildInSteps): the
// course's name, a bar, the step it's on with a spinner turning beside it, and a golf fact - a new one
// every few seconds.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SOTGLoading : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGLoading) {}
		SLATE_ARGUMENT(FString, Title)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void Set(float Fraction, const FString& What);
	// (on the screen: Slate painted it a frame ago or more - and a frame's end waits for the one before
	// it to be rendered, so that picture is up, whatever holds the game thread next)
	bool IsShowing() const { return DrawnFrame != MAX_uint64 && GFrameCounter > DrawnFrame; }
	// Work that holds the game thread a while (a build step: up to many seconds), with this screen kept
	// moving meanwhile - its spinner turning, its facts changing - drawn by the engine's loading-screen
	// thread (the movie player), as a map's loading is. Where there's no such thread (the editor's PIE,
	// -NoLoadingScreen), just the work.
	void WhileBusy(const TFunctionRef<void()>& Work);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out,
		int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	FString Fact() const;   // (the one showing now)
	TSharedRef<SOTGLoading> Twin() const;   // (another as this one is now: the loading thread's)
	FString Title;
	float Frac = 0.f;
	FString Step;
	int32 FactStart = 0;
	double StartedAt = 0;
	mutable uint64 DrawnFrame = MAX_uint64;   // (the frame it was first painted in)
	mutable TAtomic<int32> Paints{ 0 };   // (how often it's been drawn)
};
