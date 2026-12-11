// The turf's palette (a living lawn's green, as measured: a leaf reflects a little over half as much
// red as green and about a third as much blue - blue at a tenth of green, as it was, made a lime
// that read as cartoon): every cut's colour from one place, as a well-kept course (and DZ Grasses'
// showcase) has it - one green, its hue the same from the greens to the rough, each cut set apart by
// how light it is and how tall its grass stands, not by a colour of its own. The greens lightest,
// then the fairways and tees, the collars, the rough (and its first cut); the deep rough (the tall
// grass: "native") its own greyer green with straw. The numbers are set by what the game shows, not
// what they say: a green's short blades, lit from straight above, read about 40% lighter than its
// palette lightness, so it's set lower (unreal/tests/turf_colours.py measures it).
//
// What uses it (AOTGRuntimeCourse::TintGrass): the ground's material (TurfTint_<surface>: a
// multiplier on build_course.py's TURF colour, so Factor turns that into the palette's), our own
// blades on each cut (their Tint: the same multiplier - make_turf.py made them in their ground's
// colour) and Greensward's mats (their root and tip colours). The grass designer's colours turn
// these, as before. Tunable live: OTG.Palette.* (then OTG.Grass.Reset or a new hole to see the
// blades; the ground changes at once) - and checked by unreal/tests/turf_colours.ps1, which
// photographs each cut and compares.

#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"

namespace otg
{
	namespace Palette
	{
		inline float Cv(const TCHAR* Name, float D)
		{
			const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
			return V ? V->GetFloat() : D;
		}

		// build_course.py TURF / FRINGE: the colours the ground's material and our blades were made in
		inline FLinearColor Made(const FString& S)
		{
			if (S == TEXT("green")) return FLinearColor(0.04f, 0.066f, 0.017f);
			if (S == TEXT("rough")) return FLinearColor(0.045f, 0.066f, 0.018f);
			if (S == TEXT("fringe")) return FLinearColor(0.036f, 0.057f, 0.015f);
			if (S == TEXT("native")) return FLinearColor(0.085f, 0.095f, 0.035f);
			return FLinearColor(0.04f, 0.061f, 0.016f);   // (fairway, tee)
		}

		// The cuts whose colours come from the aerial photo ('Aerial photo colors'): each one's colour
		// as the ground draws the photo there, averaged over the cut (AOTGRuntimeCourse::LoadPictures,
		// PhotoTurfColours) - so its blades, mats and tufts are the map's colour, not the palette's.
		// Set as each course loads; empty: the palette's everywhere
		inline TMap<FString, FLinearColor>& FromPhoto()
		{
			static TMap<FString, FLinearColor> M;
			return M;
		}

		// A cut's colour (linear): the one hue - red and blue as shares of the green, OTG.Palette.Red
		// and .Blue - at the cut's own lightness (its green, OTG.Palette.<cut>); the photo's, for a cut
		// with the aerial photo's colours (FromPhoto)
		inline FLinearColor OfMown(const FString& S, bool bPhoto);
		inline FLinearColor Of(const FString& S, bool bPhoto = true)
		{
			// (the rough - the palette's or the aerial photo's - warmer: its red OTG.Palette.RoughOlive of what it was,
			// its blue OTG.Palette.RoughOliveBlue. Golf sims that read as real keep their rough an olive, hue about 73
			// degrees on screen at ball height, where ours read 82, a fresher green (Pebble Beach 7th, 2026-12-10).
			// The deep rough keeps its own: it starts from the rough as it was)
			FLinearColor C = OfMown(S, bPhoto);
			if (S == TEXT("rough")) { C.R *= Cv(TEXT("OTG.Palette.RoughOlive"), 1.2f); C.B *= Cv(TEXT("OTG.Palette.RoughOliveBlue"), 1.1f); }
			return C;
		}
		inline FLinearColor OfMown(const FString& S, bool bPhoto)
		{
			// (the deep rough: the rough's green - or the photo's own deep rough - with straw in it,
			// OTG.Palette.NativeStraw of the way to a gold of its lightness (OTG.Palette.Native against the
			// rough's): fescue as golf sims that read as real have it, red 1.25 and blue 0.3 of its green,
			// hue about 50 degrees. Full straw, it stood out from the rough as a yellow patch)
			if (S == TEXT("native"))
			{
				const FLinearColor* PN = bPhoto ? FromPhoto().Find(S) : nullptr;
				const FLinearColor Base = PN ? *PN : OfMown(TEXT("rough"), bPhoto);
				const float Gs = Base.G * Cv(TEXT("OTG.Palette.Native"), 1.1f);
				const FLinearColor Straw(Gs * 1.25f, Gs, Gs * 0.3f);
				return FMath::Lerp(Base, Straw, Cv(TEXT("OTG.Palette.NativeStraw"), 0.5f));
			}
			if (const FLinearColor* P = bPhoto ? FromPhoto().Find(S) : nullptr) return *P;
			const float G = S == TEXT("green") ? Cv(TEXT("OTG.Palette.Green"), 0.05f)
				: S == TEXT("fringe") ? Cv(TEXT("OTG.Palette.Fringe"), 0.043f)
				: S == TEXT("rough") ? Cv(TEXT("OTG.Palette.Rough"), 0.043f)
				: Cv(TEXT("OTG.Palette.Fairway"), 0.045f);
			// (the greens: their red and blue against the one hue's, OTG.Palette.GreenRed / GreenBlue - 1: the hue as it is;
			// above: a yellower, paler green, as bentgrass cut that short reads beside the fairways)
			const bool bGreen = S == TEXT("green");
			return FLinearColor(G * Cv(TEXT("OTG.Palette.Red"), 0.8f) * (bGreen ? Cv(TEXT("OTG.Palette.GreenRed"), 1.f) : 1.f), G,
				G * Cv(TEXT("OTG.Palette.Blue"), 0.28f) * (bGreen ? Cv(TEXT("OTG.Palette.GreenBlue"), 1.f) : 1.f));
		}

		// What to multiply a surface's made colour by to draw it in the palette's
		inline FLinearColor Factor(const FString& S)
		{
			const FLinearColor M = Made(S), P = Of(S);
			return FLinearColor(P.R / M.R, P.G / M.G, P.B / M.B, 1.f);
		}

		// The surface a grass kind grows on, for its colour (none: a kind with its own, the tall grass's)
		inline FString SurfaceOf(const FString& Kind)
		{
			if (Kind == TEXT("green") || Kind == TEXT("fringe") || Kind == TEXT("fairway")) return Kind;
			if (Kind == TEXT("cut1") || Kind.StartsWith(TEXT("rough"))) return TEXT("rough");
			if (Kind.StartsWith(TEXT("deep_rough"))) return TEXT("native");
			return FString();
		}
	}
}
