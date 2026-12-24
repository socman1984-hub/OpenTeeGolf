// A shot kept to watch again: its replay right after it's hit (V in a round), and the shots the player
// saves, watched from the main menu's Saved shots (on the course itself, or drawn there from above and
// the side).
//
// Small on purpose. The physics gives the ball's path as hundreds of points, a step every few
// milliseconds; most of them lie on a smooth curve, so only the ones the ball needs to follow it
// within 1.5 cm are kept - each at the moment it was there, so the ball keeps its pace (bounces and
// the roll's slowing too). Each kept point is written as how far it moved from the one before, in
// centimetres (three 16-bit numbers) and how long it took in milliseconds (another): 8 bytes. Then
// the who, where and conditions, and the whole squeezed with zlib. A drive comes to about 1 KB, a
// putt a few hundred bytes - a thousand saved shots is a megabyte or so. Nothing of the course is
// kept: a saved shot is watched on the course it was played on (its id), its hole, tees and pin.

#pragma once

#include "CoreMinimal.h"
#include "LaunchMonitor/OTGLaunchMonitorTypes.h"
#include "Physics/OTGBallPhysics.h"

struct OPENTEEGOLF_API FOTGShotRecord
{
	// where and who
	FString CourseId, CourseName, Player, Club, Lie, Result, Tee, Pin;
	FString Title;            // (the player's own name for it: empty, none)
	int32 Hole = 0, Par = 0, Stroke = 0;
	FDateTime When;
	// the strike, as the launch monitor sent it
	FOTGShot Shot;
	// how it went (metres); bPutt: played from the green
	float Carry = 0, Total = 0, Offline = 0, Apex = 0;
	bool bPutt = false;
	// the conditions: the weather as it was (FOTGWeather's), the wind's direction from the north
	FString WeatherKey, WeatherLabel;
	float WindMph = 0, GustMph = 0, WindFromDeg = 0, TempC = 20, Humidity = 0.55f, Cloud = 0, RainMm = 0, Fog = 0, SunHour = -1;
	float Heading = 0;        // (the aim: radians, 0 north, + east)
	// the path: course metres, and seconds from the strike
	TArray<FVector3f> Points;
	TArray<float> Times;
	bool bHasCarry = false;
	FVector3f CarryAt = FVector3f::ZeroVector;
	float CarryT = 0;

	bool IsValid() const { return Points.Num() >= 2 && Points.Num() == Times.Num(); }
	FVector3f Start() const { return Points.Num() ? Points[0] : FVector3f::ZeroVector; }
	FVector3f Rest() const { return Points.Num() ? Points.Last() : FVector3f::ZeroVector; }
	float Duration() const { return Times.Num() ? Times.Last() : 0.f; }

	// The path kept from the physics' (thinned to what the ball needs: see above)
	void SetPath(const otg::ShotResult& R, const otg::V3& From);
	// The path as the round flies it (its points, the carry, where it stopped)
	otg::ShotResult ToResult() const;
	// "Hole 7 · Driver · 245 yd" - what it shows as in lists
	FString Describe() const;
	// "6 Dec 2026" (bTime: ", 14:24")
	FString WhenText(bool bTime) const;
};

namespace otg::shots
{
	// The file's bytes (squeezed), and back (false: not a shot file, or a version this game can't read)
	OPENTEEGOLF_API TArray<uint8> Encode(const FOTGShotRecord& R);
	OPENTEEGOLF_API bool Decode(const TArray<uint8>& Bytes, FOTGShotRecord& Out);

	// Where saved shots go: Saved/Shots (each a .otgshot file)
	OPENTEEGOLF_API FString Folder();
	// Saved as a new file (its path; empty: it couldn't be written), or written again in place
	OPENTEEGOLF_API FString Save(const FOTGShotRecord& R);
	OPENTEEGOLF_API bool SaveAs(const FOTGShotRecord& R, const FString& Path);
	OPENTEEGOLF_API bool Load(const FString& Path, FOTGShotRecord& Out);

	struct FSaved { FString Path; int64 Bytes = 0; FOTGShotRecord Rec; };
	// Every saved shot, newest first
	OPENTEEGOLF_API TArray<FSaved> List();
	// The file a shot is saved in, if it is (empty: not saved) - the same strike from the same spot at the
	// same time, whether it was saved in the round or from its history
	OPENTEEGOLF_API FString SavedAs(const FOTGShotRecord& R, const TArray<FSaved>& In);
}
