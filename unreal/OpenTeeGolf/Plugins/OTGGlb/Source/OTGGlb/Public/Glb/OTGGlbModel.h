// A 3D model someone made (.glb: Blender and most model sites write them), read whole at run time: its
// triangles by material, with their texture coordinates, tangents and colours, its materials, and its
// pictures as they are in the file (PNG or JPEG, not unpacked). ReadGlb (OTGGlb.h) is for the course's own
// files, which have none of that.
//
// The file can come from anybody: nothing in it is trusted. Every offset, count and index is checked
// against the file's size, and a model past the limits is refused, with Problem saying why in words a
// player can act on.
//
// Positions are the file's: metres, y up, the front towards +z (glTF's way round), its parts put where
// its nodes put them. Bones and animations aren't read: a model stands as it was exported.

#pragma once

#include "CoreMinimal.h"

namespace otg
{
	struct FGlbMaterial
	{
		FLinearColor Base = FLinearColor::White;   // (times its picture; A: how solid)
		FLinearColor Glow = FLinearColor(0, 0, 0, 0);
		float Metal = 0, Rough = 1, Bump = 1, Cut = 0.5f;
		// (which of Pictures, or -1. MetalRough: roughness in its green, metal in its blue)
		int32 BasePic = -1, BumpPic = -1, MetalRoughPic = -1, GlowPic = -1;
		enum class EMode : uint8 { Solid, Cut, Glass } Mode = EMode::Solid;
	};

	// The triangles in one material
	struct FGlbPart
	{
		TArray<FVector3f> Positions, Normals;
		TArray<FVector4f> Tangents;    // (w: the sign of the bitangent, cross(normal, tangent) * w towards v growing)
		TArray<FVector2f> UVs;
		TArray<FLinearColor> Colors;   // (white where the file has none)
		TArray<int32> Indices;
		int32 Material = -1;           // (-1: none, plain white)
	};

	struct OTGGLB_API FGlbModel
	{
		TArray<FGlbPart> Parts;
		TArray<FGlbMaterial> Materials;
		TArray<TArray<uint8>> Pictures;
		FBox3f Box = FBox3f(ForceInit);
		int32 Triangles = 0;

		// Turned about the vertical, degrees clockwise seen from above
		void Turn(float Degrees);
	};

	struct FGlbLimits
	{
		int64 FileBytes = 200ll << 20;
		int32 Triangles = 500000;
	};

	// bShape: only the triangles' positions (its size and outline), which is quicker
	OTGGLB_API bool ReadGlbModel(const FString& File, FGlbModel& Out, FString& Problem, bool bShape = false, const FGlbLimits& Limits = FGlbLimits());
}
