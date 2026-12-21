// The water as the course designer's Water tab has it (SOTGWaterDesigner), saved in the course's folder
// as water_design.json:
//  - how the water's edge looks (wet mud, grass to the water, a sandy beach, stones) and the pond bottom
//    (dark silt and stones, soft mud, gravel, sand): the ground material's Bank_* and Bed_* parameters
//    (build_course.py), blending textures the ground already has - no new ones;
//  - what kind of pond it is: natural (plants, stones and pads scattered along its banks as the course's
//    region has them), clean (nothing but its edge: the grass and the water) or a swamp (murky water, duckweed,
//    cattails and reeds standing in it, dead trees - FOTGCourseWater::ApplyPondTypes, BuildShorelines);
//  - the plants put in and round the water: lily pads on open water, cattails and reeds in the shallows
//    and on the bank (each where it stands, course metres; drawn by AOTGRuntimeCourse, OTGCourseWaterPlants.cpp).

#pragma once

#include "CoreMinimal.h"

enum class EOTGWaterPlant : uint8
{
	LilyPads, Cattails, Reeds,
	Count
};

struct FOTGWaterPlant
{
	EOTGWaterPlant Kind = EOTGWaterPlant::LilyPads;
	float X = 0, Z = 0;      // (course metres)
	float Yaw = 0;           // (degrees)
	float Scale = 1;
	bool operator==(const FOTGWaterPlant& O) const { return Kind == O.Kind && X == O.X && Z == O.Z && Yaw == O.Yaw && Scale == O.Scale; }
};

// A pond with a look of its own (the Water tab: ponds picked, then the look): a point in it - course
// metres, where it was clicked, so it's found again on the course however its ponds are numbered - and
// its edge and bottom
struct FOTGPondLook
{
	float X = 0, Z = 0;
	FString Edge = TEXT("mud"), Bottom = TEXT("silt"), Type = TEXT("natural");
	bool operator==(const FOTGPondLook& O) const { return X == O.X && Z == O.Z && Edge == O.Edge && Bottom == O.Bottom && Type == O.Type; }
};

struct OPENTEEGOLF_API FOTGWaterDesign
{
	FString Edge = TEXT("mud");       // (EdgeKeys)
	FString Bottom = TEXT("silt");    // (BottomKeys)
	FString Type = TEXT("natural");   // (TypeKeys: the ponds'; streams stay as they are)
	TArray<FOTGWaterPlant> Plants;
	TArray<FOTGPondLook> Ponds;       // (ponds other than Edge, Bottom, Type - the rest of the course's water)

	bool operator==(const FOTGWaterDesign& O) const { return Edge == O.Edge && Bottom == O.Bottom && Type == O.Type && Plants == O.Plants && Ponds == O.Ponds; }
	bool operator!=(const FOTGWaterDesign& O) const { return !(*this == O); }
	static FOTGWaterDesign Load(const FString& Dir);
	bool Save(const FString& Dir) const;   // (as the course had it: the file taken away)
	static FString PathIn(const FString& Dir);

	static const TArray<FString>& EdgeKeys();     // mud, grass, sand, stones
	static const TArray<FString>& BottomKeys();   // silt, mud, gravel, sand
	static const TArray<FString>& TypeKeys();     // natural, clean, swamp
	static FString TypeLabel(const FString& Key);
	// (anything set but the ponds' types: the course's own ground round its water, not its region's)
	bool HasGround() const;
	static FString EdgeLabel(const FString& Key);
	static FString BottomLabel(const FString& Key);
	static const TCHAR* PlantKey(EOTGWaterPlant K);     // lilypads, cattails, reeds
	static FString PlantLabel(EOTGWaterPlant K);
	static bool PlantFromKey(const FString& Key, EOTGWaterPlant& Out);
	// (the ground material's parameters for the edge and bottom picked)
	void MaterialParams(TArray<TPair<FName, float>>& Out) const;
	// (an edge and bottom as the ground material's WaterLook texture has them, B G R A - build_course.py wl)
	static void LookPixel(const FString& Edge, const FString& Bottom, uint8 OutBGRA[4]);
};
