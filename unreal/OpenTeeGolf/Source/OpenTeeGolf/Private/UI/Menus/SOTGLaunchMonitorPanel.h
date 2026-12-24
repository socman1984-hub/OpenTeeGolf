// The launch monitor page (in the main menu and the round's pause menu): how shots arrive, the
// device's status, and its own settings and camera. What it shows for each launch monitor comes from
// that one's FOTGLaunchMonitorInfo. (The web version's Mevo+ setup page: mevo-page.js.)

#pragma once

#include "CoreMinimal.h"
#include "LaunchMonitor/OTGLaunchMonitorTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
class STextBlock;
class UOTGLaunchMonitorSubsystem;
class UTexture2D;
struct FSlateBrush;

class SOTGLaunchMonitorPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGLaunchMonitorPanel) : _Wide(false) {}
		SLATE_ARGUMENT(bool, Wide)   // (the main menu's page: wide, with a heading; the pause menu's: narrow)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SOTGLaunchMonitorPanel(); // (turns the live view off)
	virtual void Tick(const FGeometry& Geometry, const double Time, const float Dt) override;

private:
	void Rebuild();
	void UpdateLiveView(); // the newest camera picture into LiveTex
	void ReadSettings();   // the chosen one's address and settings, as they're saved
	UOTGLaunchMonitorSubsystem* LM() const;

	// the live view (the web version's mevo.html camera card)
	TSharedPtr<STextBlock> LiveText;
	TSharedPtr<FSlateBrush> LiveBrush;
	TStrongObjectPtr<UTexture2D> LiveTex;
	TArray64<uint8> LivePixels;
	int32 LiveSerial = 0;
	bool bShownLive = false;

	TSharedPtr<SBox> Body;
	bool bWide = false;
	TSharedPtr<STextBlock> StatusText, DetailText, MeasuresText;
	bool bSteps = true, bAddress = false, bMore = false;   // (the parts that open and close)
	FString Address;
	TMap<FString, double> Draft;   // (its settings as they stand on the page, by key)
	FString Shown;
	bool bShownOff = false;
};
