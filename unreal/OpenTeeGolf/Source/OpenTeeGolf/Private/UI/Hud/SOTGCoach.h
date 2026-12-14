// The swing coach's part of the range panel (SOTGRange.h; the round's coach: FOTGRoundCoach,
// OTGRoundParts.h). Under the last shot's numbers, in place of the club's table:
//  - the impact drawn from above (SOTGFacePath): the target line, the club's path as an arrow and the
//    face as a bar across it, so the player sees why the ball did what it did; beside it the club's
//    recent shots as dots - start line across, curve up and down - in a green box where they should be
//  - the priority (OTGCoach.h): what's seen, why, the cue, and the number with its window
//  - a drill: its window, the set's balls as dots (gold in, grey out), the level and the best set
//  - the skills test: the ball, its points, the scores before
//  - the tempo from the camera, and the swing's four pictures beside the best one today's
//  - the coach's last words (Claude), and how the player's been doing on the course
// The numbers can be held back for the set (feedback fading: learning sticks better when the player
// isn't handed every number) - then only the dots, and a word that they come at the end.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

struct FSlateBrush;

struct FOTGCoachView
{
	FString Mode;                 // ("coach", "drill", "test")
	bool bLefty = false, bHideNumbers = false;
	FString ClubName;
	// the last shot (a right-hander's frame)
	bool bHasLast = false, bMeasured = false;
	double Face = 0, Path = 0, FaceToPath = 0, Start = 0, Smash = NAN, Aoa = NAN;
	FString Shape;
	TArray<FVector2D> Dots;       // (start, face to path: the club's recent shots, the newest last)
	double StartLim = 2, CurveLim = 2.5;
	// the priority
	FString Headline, Seen, Why, Cue, Measure;
	FString Note;                 // (a line under it: how the read was made, few shots...)
	// a drill
	FString DrillName, DrillWindow, DrillHow, DrillNote;
	int32 Level = 0, SetsDone = 0, BestSet = 0;
	TArray<int8> Marks;           // (this set's balls: 1 in the window, 0 not, -1 couldn't be graded)
	// the skills test
	int32 TestBall = 0, TestOf = 0, TestPoints = 0;
	FString TestLine;
	TArray<int32> PastTests;
	// the camera
	FString Tempo;
	TArray<TSharedPtr<FSlateBrush>> Frames, BestFrames;   // (address, top, impact, finish)
	// the coach's words, the trend, the course
	FString Answer, Trend, OnCourse;
};

// The impact from above, and the recent shots' start and curve
class SOTGFacePath : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGFacePath) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, const FOTGCoachView& InView);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(328, 150); }

private:
	FOTGCoachView View;
};

namespace otg::coachui
{
	TSharedRef<SWidget> Make(const FOTGCoachView& V);
}
