// The runtime course's deep rough painted in the course designer's Deep rough tab (see
// OTGRuntimeCourse.h, OTGRoughEdits.h, SOTGRoughDesigner.h): the native mask - what the ground draws
// as deep rough and where the tall grass grows - drawn again round the painted cells from the export's
// own, its texture made again, and the grass grown again on it when the brush is let go.

#include "World/OTGCourseShared.h"
#include "World/OTGRoughEdits.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRough, Log, All);

namespace
{
	// (the soft edge: the export blurs the native mask 1.2 m three times - derive-layers.js; this samples
	// the cells round each pixel as far out)
	constexpr double EdgeM = 1.6;
	constexpr int32 Taps = 5;               // (a Taps x Taps grid of the cells round each pixel)
	constexpr double TextureEvery = 0.25;   // (s: the texture made again while the brush is held)
}

void AOTGRuntimeCourse::RedrawNative(const FBox2D& Box)
{
	otg::FPicture* P = MaskPixels.Find(TEXT("native"));
	if (!Data || !P || !P->W || !P->H || P->Pixels.Num() != P->W * P->H || LandCm <= 0 || !Box.bIsValid) return;
	if (!NativeBase.IsValid()) NativeBase = MakeShared<otg::FPicture>(*P);
	const otg::FPicture& B = *NativeBase;
	const int32 W = P->W, H = P->H;
	const double Mpp = LandCm / 100.0 / W;   // (metres a pixel)
	const FBox2D Bx = Box.ExpandBy(EdgeM + Mpp * 2);
	// (pixel i's middle: HeightX0 + (i + 0.5) * Mpp east; row j's: HeightZ1 - (j + 0.5) * Mpp)
	const int32 I0 = FMath::Max(0, FMath::FloorToInt32((Bx.Min.X - Data->HeightX0) / Mpp)), I1 = FMath::Min(W - 1, FMath::CeilToInt32((Bx.Max.X - Data->HeightX0) / Mpp));
	const int32 J0 = FMath::Max(0, FMath::FloorToInt32((Data->HeightZ1 - Bx.Max.Y) / Mpp)), J1 = FMath::Min(H - 1, FMath::CeilToInt32((Data->HeightZ1 - Bx.Min.Y) / Mpp));
	if (I0 > I1 || J0 > J1) return;
	const int32 SW = Data->SurfaceW, SH = Data->SurfaceH;
	const double SRes = Data->SurfaceRes;
	const TMap<int32, uint8>& Edits = Data->RoughEdits.Cells;
	auto BaseAt = [&](double X, double Z) -> float {
		const int32 i = FMath::Clamp(FMath::FloorToInt32((X - Data->HeightX0) / Mpp), 0, W - 1), j = FMath::Clamp(FMath::FloorToInt32((Data->HeightZ1 - Z) / Mpp), 0, H - 1);
		return B.Pixels[j * W + i] / 255.f;
	};
	for (int32 j = J0; j <= J1; j++)
		for (int32 i = I0; i <= I1; i++)
		{
			const double X = Data->HeightX0 + (i + 0.5) * Mpp, Z = Data->HeightZ1 - (j + 0.5) * Mpp;
			// each tap: a painted cell's own (deep 1, not 0), else the export's mask there
			float Sum = 0;
			bool bAny = false;
			for (int32 b = 0; b < Taps; b++)
				for (int32 a = 0; a < Taps; a++)
				{
					const double Tx = X + (a / double(Taps - 1) * 2 - 1) * EdgeM, Tz = Z + (b / double(Taps - 1) * 2 - 1) * EdgeM;
					const int32 Ci = FMath::FloorToInt32((Tx - Data->SurfaceMinX) / SRes), Cj = FMath::FloorToInt32((Data->SurfaceMaxZ - Tz) / SRes);
					const uint8* E = Ci >= 0 && Cj >= 0 && Ci < SW && Cj < SH ? Edits.Find(Cj * SW + Ci) : nullptr;
					if (E) { bAny = true; Sum += otg::rough::IsDeep(*E) ? 1.f : 0.f; }
					else Sum += BaseAt(Tx, Tz);
				}
			P->Pixels[j * W + i] = bAny ? uint8(FMath::Clamp(FMath::RoundToInt32(Sum / (Taps * Taps) * 255.f), 0, 255)) : B.Pixels[j * W + i];
		}
}

void AOTGRuntimeCourse::RoughPainted(const FBox2D& Box, bool bFinal)
{
	if (!Data) return;
	if (Box.bIsValid) { RedrawNative(Box); NativeDirty += Box; }
	const otg::FPicture* P = MaskPixels.Find(TEXT("native"));
	if (!P || !NativeDirty.bIsValid) return;
	if (!bFinal && FPlatformTime::Seconds() - NativeTexAt < TextureEvery) return;
	NativeTexAt = FPlatformTime::Seconds();
	const double T0 = FPlatformTime::Seconds();
	if (UTexture2D* T = otg::MakeTexture(*P, otg::ETexKind::Mask, this))
	{
		Textures.Add(TEXT("Mask_native"), T);
		if (GroundMat) GroundMat->SetTextureParameterValue(TEXT("Mask_native"), T);
		for (UMaterialInstanceDynamic* M : Turf.TurfMats) if (M) M->SetTextureParameterValue(TEXT("Mask_native"), T);
	}
	if (!bFinal) return;
	// the grass grown again on it (the deep rough's tall grass in, the rough's out - and the other way)
	if (Turf.Grass.IsValid()) Turf.Grass->SetMask(TEXT("native"), *P, NativeDirty);   // (only the grass round the stroke: all of it grown again was the deep rough vanishing on every click)
	UE_LOG(LogOTGRough, Display, TEXT("Deep rough painted: the native mask drawn again in %.0f x %.0f m, grass grown again (%.2f s)"),
		NativeDirty.GetSize().X, NativeDirty.GetSize().Y, FPlatformTime::Seconds() - T0);
	NativeDirty = FBox2D(ForceInit);
}

void AOTGRuntimeCourse::ApplyRoughEdits()
{
	if (!Data) return;
	if (const otg::FPicture* P = MaskPixels.Find(TEXT("native"))) NativeBase = MakeShared<otg::FPicture>(*P);
	if (Data->RoughEdits.IsEmpty() || !NativeBase.IsValid() || Data->SurfaceW <= 0) return;
	// (each painted cell's box, merged into boxes a few dozen metres across: one big box over the
	// whole course would redraw every pixel in it)
	TMap<FIntPoint, FBox2D> Boxes;
	constexpr double BlockM = 40;
	for (const auto& E : Data->RoughEdits.Cells)
	{
		const int32 i = E.Key % Data->SurfaceW, j = E.Key / Data->SurfaceW;
		const FVector2D Lo(Data->SurfaceMinX + i * Data->SurfaceRes, Data->SurfaceMaxZ - (j + 1) * Data->SurfaceRes);
		FBox2D& B = Boxes.FindOrAdd(FIntPoint(FMath::FloorToInt32(Lo.X / BlockM), FMath::FloorToInt32(Lo.Y / BlockM)), FBox2D(ForceInit));
		B += Lo;
		B += Lo + FVector2D(Data->SurfaceRes, Data->SurfaceRes);
	}
	for (const auto& B : Boxes) RedrawNative(B.Value);
	if (const otg::FPicture* P = MaskPixels.Find(TEXT("native")))
		if (UTexture2D* T = otg::MakeTexture(*P, otg::ETexKind::Mask, this)) Textures.Add(TEXT("Mask_native"), T);
	UE_LOG(LogOTGRough, Display, TEXT("Deep rough: %d painted surface cells drawn into the native mask"), Data->RoughEdits.Cells.Num());
}

bool AOTGRuntimeCourse::SaveRoughEdits(FString* Where) const
{
	if (!Data) return false;
	if (Where) *Where = FOTGRoughEdits::PathIn(Data->ExportDir);
	if (!Data->RoughEdits.Save(*Data)) return false;
	Data->RoughEditsSaved = Data->RoughEdits;
	UE_LOG(LogOTGRough, Display, TEXT("Deep rough saved: %d surface cells painted (%s)"), Data->RoughEdits.Cells.Num(), *FOTGRoughEdits::PathIn(Data->ExportDir));
	return true;
}
