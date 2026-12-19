// Pictures from an exported course's folder as textures, at run time: decoded (PNG or JPEG), cut
// down to a size, given mips (box-filtered), and made into transient textures the course's materials
// read (AOTGRuntimeCourse).

#pragma once

#include "CoreMinimal.h"
#include "World/OTGGrassFwd.h"

class UTexture2D;

namespace otg
{
	enum class ETexKind : uint8
	{
		Mask,   // greyscale, linear (the surface masks: distance fields)
		Photo,  // colour, sRGB (the aerial photo)
		Data,   // colour, linear (the mowing directions)
	};

	// The picture at File as a texture no bigger than MaxSize a side (null if it isn't there or
	// doesn't read)
	UTexture2D* LoadTexture(const FString& File, ETexKind Kind, int32 MaxSize, UObject* Outer);

	// A picture's pixels kept on the CPU too (the grass reads the masks where it grows)
	UTexture2D* LoadTexture(const FString& File, ETexKind Kind, int32 MaxSize, UObject* Outer, FPicture* OutPixels);

	// A mask's pixels alone, no texture of its own, no bigger than MaxSize a side (false if it isn't
	// there or doesn't read): the masks the materials read packed, AOTGRuntimeCourse::PackMasks
	bool LoadMaskPixels(const FString& File, int32 MaxSize, FPicture& OutPixels);

	// A course's aerial photo small (Size a side at most), for a list: read from CacheFile once that's
	// been written, else made from the photo - coloured as the full one is - and written there, so the
	// next time it's a small file instead of the whole 4096 x 4096 photo
	UTexture2D* LoadPhotoThumb(const FString& PhotoFile, const FString& CacheFile, int32 Size, UObject* Outer);

	// Pixels as a texture (Kind's format: one channel for a mask, BGRA for the others)
	UTexture2D* MakeTexture(const FPicture& Pic, ETexKind Kind, UObject* Outer);
}
