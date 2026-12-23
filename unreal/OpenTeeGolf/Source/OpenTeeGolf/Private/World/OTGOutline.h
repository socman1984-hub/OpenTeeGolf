// A closed outline asked about at many points: is the point inside, and how far is the nearest edge.
// Exactly what testing every edge gives, without testing them all. A big lake is millions of ground
// samples and its outline thousands of edges: every edge at every sample held the loading screen at
// 0% for many minutes (PGA National's lakes).
//
// Inside: a row's crossings are worked out once (Row), then each point along it only counts those past
// it. Nearest: the edges in runs of 16, and those in runs of 16, each with its box; a box further away
// than the best so far is passed over, and the search starts from the last point's nearest edge, which
// is next to this one's as a rule. Const and safe from several threads, each with its own FCursor.
#pragma once

#include "Algo/BinarySearch.h"
#include "CoreMinimal.h"

namespace otg
{
	class FOutline
	{
	public:
		struct FCursor { TArray<double> Cross; int32 Last = 0; };

		explicit FOutline(const TArray<FVector2D>& InPts) : Pts(InPts)
		{
			const int32 N = Pts.Num();
			for (int32 i = 0; i < N; i++)
			{
				if (i % Run == 0) Small.Emplace(ForceInit);
				if (i % (Run * Run) == 0) Big.Emplace(ForceInit);
				for (const FVector2D& P : { Pts[i], Pts[Before(i)] }) { Small.Last() += P; Big.Last() += P; }
			}
		}

		// The row at Y: where the outline crosses it (in order)
		void Row(double Y, FCursor& C) const
		{
			C.Cross.Reset();
			for (int32 a = 0, b = Pts.Num() - 1; a < Pts.Num(); b = a++)
				if ((Pts[a].Y > Y) != (Pts[b].Y > Y)) C.Cross.Add((Pts[b].X - Pts[a].X) * (Y - Pts[a].Y) / (Pts[b].Y - Pts[a].Y) + Pts[a].X);
			C.Cross.Sort();
		}

		// Inside, at X on that row
		static bool Inside(double X, const FCursor& C) { return ((C.Cross.Num() - Algo::UpperBound(C.Cross, X)) & 1) != 0; }

		// The nearest edge's distance, squared
		double DistSquared(const FVector2D& S, FCursor& C) const
		{
			const int32 N = Pts.Num();
			if (!N) return TNumericLimits<double>::Max();
			int32 At = C.Last < N ? C.Last : 0;
			double Best = Edge(At, S);
			for (int32 b = 0; b < Big.Num(); b++)
			{
				if (Away(Big[b], S) > Best) continue;
				for (int32 s = b * Run; s < FMath::Min(Small.Num(), (b + 1) * Run); s++)
				{
					if (Away(Small[s], S) > Best) continue;
					for (int32 i = s * Run; i < FMath::Min(N, (s + 1) * Run); i++)
						if (const double D = Edge(i, S); D < Best) { Best = D; At = i; }
				}
			}
			C.Last = At;
			return Best;
		}

	private:
		static constexpr int32 Run = 16;
		const TArray<FVector2D>& Pts;
		TArray<FBox2D> Small, Big;

		int32 Before(int32 i) const { return i ? i - 1 : Pts.Num() - 1; }
		// (a hair under: rounding never passes over the box with the nearest edge in it)
		static double Away(const FBox2D& B, const FVector2D& S) { return B.ComputeSquaredDistanceToPoint(S) * (1.0 - 1e-9) - 1e-9; }
		double Edge(int32 i, const FVector2D& S) const
		{
			const FVector2D& Pa = Pts[i];
			const FVector2D AB = Pts[Before(i)] - Pa;
			const double T = FMath::Clamp(FVector2D::DotProduct(S - Pa, AB) / FMath::Max(AB.SizeSquared(), 1e-9), 0.0, 1.0);
			return FVector2D::DistSquared(S, Pa + AB * T);
		}
	};
}
