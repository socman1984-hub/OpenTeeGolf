// Banff Springs grounds in the same east/south metre frame as the fitted hotel.
#pragma once

#include "CoreMinimal.h"

namespace otg::architecture
{
	struct FGrounds
	{
		// Measure against the actual walls and doorway axes. The mapped
		// polygon alone misses projecting bays, towers and some entrances.
		struct FWing
		{
			FVector2D Mid, Axis;
			double HalfLength, HalfWidth;
		};
		TArray<FWing> Wings;
		TArray<FVector2D> Walk;
		TArray<TPair<FVector2D,FVector2D>> Approaches;
		struct FDoor { FVector2D At, Out; double Sill; };
		TArray<FDoor> Doors;
		TOptional<FVector2D> ClubhouseCentre;
		FBox2D HotelBounds{ForceInit};
		// Only the small neighbourhoods of mapped buildings are retained
		// while the ground loads. One entry per 2 m cell, even in a complex
		// of overlapping yards. Vegetation, canopy, hardscape and pale stone.
		TMap<FIntPoint,FVector4f> Cover;
		TArray<FBox2D> Plots;
		TArray<FVector3f> Candidates;

		static FIntPoint Cell(FVector2D P) { return {FMath::FloorToInt32(P.X*.5),FMath::FloorToInt32(P.Y*.5)}; }

		bool InYard(FVector2D P) const
		{
			return Cover.Contains(Cell(P));
		}

		static bool HotelSize(FVector2D Size)
		{
			return FMath::Abs(Size.X-217)<8 && FMath::Abs(Size.Y-247)<8;
		}

		double Clearance(FVector2D P) const
		{
			double Nearest=1e6;
			for (const FWing& W : Wings)
			{
				const FVector2D Offset=P-W.Mid;
				const double Along=FMath::Abs(W.Axis|Offset);
				const double Across=FMath::Abs(W.Axis^Offset)-W.HalfWidth;
				if (Along<2.8 && Across<6.) return 0.;
				Nearest=FMath::Min(Nearest,FMath::Max(Along-W.HalfLength,Across));
			}
			return Nearest;
		}

		void Layout(const FBox2D& Hotel)
		{
			HotelBounds=Hotel;
			// Interpret the open terrace along the river side as a garden
			// walk. Distances along and out from the long roof ridge.
			const FVector2D South=FVector2D(56,106).GetSafeNormal();
			const FVector2D East(South.Y,-South.X);
			const FVector2D Centre=HotelBounds.Min+FVector2D(66,78);
			const FVector2D Knots[]={
				{-68,12},{-68,24},{-62,31},{-51,34},{-30,33},{-19,37},
				{-13,47},{-10,55},{-4,60},{6,62},{17,61},{25,56},
				{29,46},{32,33},{39,26},{51,24},{63,26},{75,33},{83,33}
			};
			for (FVector2D K : Knots) Walk.Add(Centre+South*K.X+East*K.Y);
			// Round the corners without moving the ends at the two wings.
			for (int32 Pass=0; Pass<2; ++Pass)
			{
				TArray<FVector2D> Curve;
				Curve.Add(Walk[0]);
				for (int32 I=1; I<Walk.Num(); ++I)
				{
					Curve.Add(FMath::Lerp(Walk[I-1],Walk[I],.25));
					Curve.Add(FMath::Lerp(Walk[I-1],Walk[I],.75));
				}
				Curve.Add(Walk.Last());
				Walk=MoveTemp(Curve);
			}
		}

		// Merge into the existing distance field so the path follows terrain
		// LOD and excludes grass. The course editor's custom paths take precedence.
		void PaintWalks(TArray<uint8>& Pixels,int32 W,int32 H,double Land) const
		{
			auto Segment = [&](FVector2D A, FVector2D B)
			{
				const FVector2D D=B-A;
				if (D.IsNearlyZero()) return;
				const FBox2D Bounds=FBox2D(A.ComponentMin(B),A.ComponentMax(B)).ExpandBy(5.);
				const int32 X0=FMath::Max(0,int32(Bounds.Min.X*W/Land));
				const int32 Y0=FMath::Max(0,int32(Bounds.Min.Y*H/Land));
				const int32 X1=FMath::Min(W-1,int32(Bounds.Max.X*W/Land));
				const int32 Y1=FMath::Min(H-1,int32(Bounds.Max.Y*H/Land));
				for (int32 Y=Y0; Y<=Y1; ++Y)
					for (int32 X=X0; X<=X1; ++X)
					{
						const FVector2D P((X+.5)*Land/W,(Y+.5)*Land/H);
						const double T=FMath::Clamp(((P-A)|D)/D.SizeSquared(),0.,1.);
						const double Dist=(P-A-D*T).Size();
						uint8& V=Pixels[Y*W+X];
						V=FMath::Max(V,uint8(255.*FMath::Clamp(.5+(1.45-Dist)/6.,0.,1.)+.5));
					}
			};
			for (int32 I=1; I<Walk.Num(); ++I) Segment(Walk[I-1],Walk[I]);
			for (const auto& Link : Approaches) Segment(Link.Key,Link.Value);
		}
	};
}
