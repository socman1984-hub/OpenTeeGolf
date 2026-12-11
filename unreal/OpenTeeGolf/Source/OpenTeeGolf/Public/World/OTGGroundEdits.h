// The ground as the course designer's Ground tab shaped it (SOTGGroundDesigner), saved in the
// course's folder as ground_edits.json: how far each of the heightmap's samples was raised or
// lowered from the export's own heights. Kept as changes, so the export's heightmap.png is never
// touched: a course exported again keeps them (each found again by where it is, course metres), and
// the ground can always go back to how the course was.
//
// And the brushes that shape it (FOTGGroundBrush, otg::ground::Shape): raise, lower, smooth, flatten,
// set to a height, put back as the course was, gentle random roll - held down and moved - and the
// one-click mound, hollow and ramp. Each works out, for the samples under it, how many of the
// heightmap's units to add (0-65535 over the course's height range); the runtime course applies
// them to the ball's ground and the drawn ground both (AOTGRuntimeCourse::ShapeGround).

#pragma once

#include "CoreMinimal.h"

class UOTGCourseData;

struct OPENTEEGOLF_API FOTGGroundEdits
{
	// (each changed sample's change, by its number - j * N + i - in the heightmap's units)
	TMap<int32, int32> Units;

	bool IsEmpty() const { return Units.IsEmpty(); }
	// (the file's: in Dir, mapped onto D's heightmap - its grid and height range as LoadFromExport read them)
	static FOTGGroundEdits Load(const FString& Dir, const UOTGCourseData& D);
	// (into D's folder; nothing changed: the file taken away)
	bool Save(const UOTGCourseData& D) const;
	static FString PathIn(const FString& Dir);
	// (what to add to the ground as it is with these, to have it as it is with Other)
	TMap<int32, int32> To(const FOTGGroundEdits& Other) const;
};

// What a brush does
enum class EOTGGroundTool : uint8
{
	Raise, Lower, Smooth, Flatten, SetHeight, Ramp, Mound, Hollow, Roll, PutBack,
	Count
};

struct OPENTEEGOLF_API FOTGGroundBrush
{
	EOTGGroundTool Tool = EOTGGroundTool::Raise;
	double RadiusM = 6;       // (from its middle to its edge)
	float Strength = 0.5f;    // (0-1: how fast it works)
	float Falloff = 0.6f;     // (0 a hard edge .. 1 soft from the middle out)
	double TargetM = 0;       // (Flatten: the height where the stroke started; Set height: the one chosen - course metres, y)
	double MoundM = 1.0;      // (Mound, Hollow: how high or deep)
	// Where it works: "" anywhere, else green, fringe, fairway, tee, bunker, rough (first cut, rough,
	// deep rough, native), offgreen (anywhere but greens and fringes)
	FString OnlyOn;
	bool bProtectGreens = false;

	static const TCHAR* ToolName(EOTGGroundTool T);   // (as the panel says it)
	static const TCHAR* ToolKey(EOTGGroundTool T);    // (as the console commands say it: raise, lower ...)
	static bool ToolFromKey(const FString& Key, EOTGGroundTool& Out);
	bool IsStamp() const { return Tool == EOTGGroundTool::Mound || Tool == EOTGGroundTool::Hollow || Tool == EOTGGroundTool::Ramp; }
	// (how much of the brush's work a point this far from its middle gets: 1 in the middle, 0 at the edge)
	double Weight(double DistM) const;
	bool Allows(uint8 Surface) const;
};

namespace otg::ground
{
	// The held brushes (raise, lower, smooth, flatten, set height, roll, put back): Dt seconds of it at
	// (X, Z), course metres, inverted (lower for raise, raise for lower ...) if bInvert. Out: the units to
	// add at each sample
	OPENTEEGOLF_API void Shape(const UOTGCourseData& D, const FOTGGroundBrush& B, double X, double Z, double Dt, bool bInvert, TMap<int32, int32>& Out);
	// A mound or hollow at (X, Z), B.MoundM high or deep, B.RadiusM out: a smooth dome
	OPENTEEGOLF_API void Stamp(const UOTGCourseData& D, const FOTGGroundBrush& B, double X, double Z, TMap<int32, int32>& Out);
	// A ramp from A to B (course metres x z): an even slope from the ground's height at A to its height
	// at B, as wide as the brush, its sides blended into the ground round it by the brush's falloff
	OPENTEEGOLF_API void Ramp(const UOTGCourseData& D, const FOTGGroundBrush& B, const FVector2D& A, const FVector2D& Bp, TMap<int32, int32>& Out);
}
