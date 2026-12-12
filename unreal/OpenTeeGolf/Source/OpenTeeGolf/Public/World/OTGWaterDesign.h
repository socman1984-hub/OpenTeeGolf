// The water as the course designer's Water tab has it (SOTGWaterDesigner), saved in the course's folder
// as water_design.json:
//  - how the water's edge looks (wet mud, grass to the water, a sandy beach, stones) and the pond bottom
//    (dark silt and stones, soft mud, gravel, sand): the ground material's Bank_* and Bed_* parameters
//    (build_course.py), blending textures the ground already has - no new ones;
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

struct OPENTEEGOLF_API FOTGWaterDesign
{
	FString Edge = TEXT("mud");       // (EdgeKeys)
	FString Bottom = TEXT("silt");    // (BottomKeys)
	TArray<FOTGWaterPlant> Plants;

	bool operator==(const FOTGWaterDesign& O) const { return Edge == O.Edge && Bottom == O.Bottom && Plants == O.Plants; }
	bool operator!=(const FOTGWaterDesign& O) const { return !(*this == O); }
	static FOTGWaterDesign Load(const FString& Dir);
	bool Save(const FString& Dir) const;   // (as the course had it: the file taken away)
	static FString PathIn(const FString& Dir);

	static const TArray<FString>& EdgeKeys();     // mud, grass, sand, stones
	static const TArray<FString>& BottomKeys();   // silt, mud, gravel, sand
	static FString EdgeLabel(const FString& Key);
	static FString BottomLabel(const FString& Key);
	static const TCHAR* PlantKey(EOTGWaterPlant K);     // lilypads, cattails, reeds
	static FString PlantLabel(EOTGWaterPlant K);
	static bool PlantFromKey(const FString& Key, EOTGWaterPlant& Out);
	// (the ground material's parameters for the edge and bottom picked)
	void MaterialParams(TArray<TPair<FName, float>>& Out) const;
};
