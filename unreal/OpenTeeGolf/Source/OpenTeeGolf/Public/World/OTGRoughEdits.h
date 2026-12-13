// The deep rough as the course designer's Deep rough tab painted it (SOTGRoughDesigner), saved in the
// course's folder as rough_edits.json: each play-surface cell (surfaces.png, every SurfaceRes metres)
// the brush changed and what it is now - deep rough where it was rough or the first cut, rough where
// it was deep rough or native grass. Kept as changes, so the export's own surfaces.png and
// layer_native.png are never touched: a course exported again keeps them (each found again by where
// it is, course metres), and the course can always go back to how it was.
//
// The ball's lie reads the cells (UOTGCourseData::Surfaces, the round's PlayCourse); the ground and the
// tall grass draw the deep rough by the native mask (layer_native.png), which the runtime course redraws
// round each change (AOTGRuntimeCourse::RoughPainted).

#pragma once

#include "CoreMinimal.h"

class UOTGCourseData;

struct OPENTEEGOLF_API FOTGRoughEdits
{
	// (each changed cell's surface code now - otg::Surface - by its number, j * SurfaceW + i)
	TMap<int32, uint8> Cells;

	bool IsEmpty() const { return Cells.IsEmpty(); }
	// (the file's: in Dir, mapped onto D's surface grid as LoadFromExport read it)
	static FOTGRoughEdits Load(const FString& Dir, const UOTGCourseData& D);
	// (into D's folder; nothing changed: the file taken away)
	bool Save(const UOTGCourseData& D) const;
	static FString PathIn(const FString& Dir);
};

// Where the deep rough brush paints
enum class EOTGRoughOver : uint8
{
	Rough,          // (the rough only)
	RoughAndCut,    // (the rough and the first cut round the fairways)
	Count
};

namespace otg::rough
{
	// The brush at (X, Z), course metres, RadiusM out: the cells it changes and what to (Out: cell ->
	// code). Adding: rough (and the first cut, if Over allows) to deep rough. Removing: deep rough and
	// native grass to rough - or, where the brush itself made it deep rough, back to what it was
	OPENTEEGOLF_API void Paint(const UOTGCourseData& D, double X, double Z, double RadiusM, bool bErase, EOTGRoughOver Over, TMap<int32, uint8>& Out);
	// (a code the deep rough tab counts as deep rough: deep rough or native grass)
	OPENTEEGOLF_API bool IsDeep(uint8 Code);
}
