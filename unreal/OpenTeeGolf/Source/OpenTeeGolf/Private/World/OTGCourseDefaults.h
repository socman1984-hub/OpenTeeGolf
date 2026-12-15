// The course defaults: the grass every new course starts with - which kinds grow on the rough and in the
// deep rough, how dense and tall, their colours, and each mown surface's ground (texture, mix, colour) and the
// bunkers' sand. Kept in the library (Documents\OpenTeeGolf\Library\Defaults) as a course keeps its own:
// grass.json and turf.json, the same files. The grass designer (R) saves them from the course in front of
// you, loads them, or clears them (new courses then get the game's own).
//
// A course takes them the first time the game sees it (Stamp, from UOTGCourseSubsystem::ListCourses): each
// file it hasn't one of its own copied into its folder, and a mark left (.otg_defaults) so it's never done
// again - changing the defaults later changes no course already made. The first time this runs at all, the
// courses already there are only marked: they keep the game's own.

#pragma once

#include "CoreMinimal.h"

namespace otg::defaults
{
	FString Dir();
	bool Has();                                  // (any saved)
	bool Clear();                                // (both files gone: new courses get the game's own)
	void Stamp(const FString& CourseDir);        // (a course seen: the defaults given it once)
	extern const TCHAR* Files[2];                // grass.json, turf.json
}
