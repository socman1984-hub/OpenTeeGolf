// The swimming pools round a course (play.json's pools: lib/pools.js found them in the map and the
// aerial photo), dug into the ground (FOTGCoursePools, OTGCourseParts.h).
//
// - Plan (before the ground's tiles): each pool's deck - the 2 m quads of the ground within 85 cm
//   of its edge (the coping's 35 cm and 50 cm of paving at least) - and pools whose decks meet put
//   together under one. A deck is level at its highest ground and 3 cm over it (on steeper ground
//   than 2 m across it, or where the ground isn't drawn - the land round the course shows there -
//   the pool is left to the photo). The ground's quads under it are left out at its two finest
//   levels of detail (FOTGCourseGround::BuildGroundTiles); further off the ground covers the basin.
// - Build: one mesh for them all, three materials:
//     Paving  the deck (the quads less the pools, in 8 cm bands), its skirt down to the ground
//             round its edge, and the coping (35 cm out and 5 cm in over the edge, 2 cm proud) -
//             M_Prop_building, its colours in the UVs as the export's props have them
//     Tiles   the basin's walls and floor, 1.4 m deep: the Megascans swimming pool tiles
//     Water   14 cm under the coping, M_Water (the ponds' own: it takes up light with depth,
//             so the tiles show through it)
//   A static mesh made here (not a dynamic one: those cost the ray tracing and Lumen scenes dear,
//   OTGWater.cpp).
// - Grass keeps off the decks (PavedAt: otg::FGrass).
// -nopools: none.

#include "OTGCourseShared.h"
#include "CompGeom/PolygonTriangulation.h"
#include "IndexTypes.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGPools, Log, All);

namespace
{
	constexpr double CopingOutCm = 35, CopingInCm = 5, CopingUpCm = 2;
	constexpr double DeckMinCm = 50;        // (paving past the coping, at least)
	constexpr double DeckLiftCm = 3;        // (the deck over the highest ground under it)
	constexpr double MaxFallCm = 200;       // (more ground than this from the deck down: left to the photo)
	constexpr double WaterDownCm = 14, DepthCm = 140;
	constexpr double BandCm = 8;            // (the deck's bands across: the coping covers their steps)
	constexpr double TileRepeatCm = 200;    // (one copy of the tiles' texture)
	const TCHAR* PoolTiles = TEXT("/Game/Fab/Megascans/Surfaces/Swimming_Pool_Tiles_ufflcabew/High/ufflcabew_tier_1/Materials/MI_ufflcabew.MI_ufflcabew");
	const FLinearColor DeckColour(0.46f, 0.44f, 0.39f), CopingColour(0.62f, 0.60f, 0.55f);
	const FLinearColor PlainTiles(0.30f, 0.56f, 0.66f);   // (the basin with no tiles in the game's content: painted)

	double SignedArea(const TArray<FVector2D>& P)
	{
		double A = 0;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++) A += P[j].X * P[i].Y - P[i].X * P[j].Y;
		return A / 2;
	}
	bool Inside(const TArray<FVector2D>& P, double X, double Y)
	{
		bool In = false;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
			if ((P[i].Y > Y) != (P[j].Y > Y) && X < (P[j].X - P[i].X) * (Y - P[i].Y) / (P[j].Y - P[i].Y) + P[i].X) In = !In;
		return In;
	}
	// Each point moved out by D (in, negative) along its corner's bisector, mitred up to 3 D
	TArray<FVector2D> Offset(const TArray<FVector2D>& P, double D)
	{
		const double S = SignedArea(P) > 0 ? 1 : -1;
		const int32 N = P.Num();
		TArray<FVector2D> Out;
		for (int32 i = 0; i < N; i++)
		{
			const FVector2D A = P[(i - 1 + N) % N], Q = P[i], B = P[(i + 1) % N];
			const FVector2D E1 = (Q - A).GetSafeNormal(), E2 = (B - Q).GetSafeNormal();
			// (outward: the edge turned towards the outside, which side by the winding)
			const FVector2D N1 = FVector2D(E1.Y, -E1.X) * S, N2 = FVector2D(E2.Y, -E2.X) * S;
			const FVector2D M = (N1 + N2).GetSafeNormal();
			const double K = FMath::Min(3.0, 1.0 / FMath::Max(0.2, FVector2D::DotProduct(M, N1)));
			Out.Add(Q + M * D * K);
		}
		return Out;
	}
	// Where a row at Y crosses the outline: the X's, sorted (pairs: inside between)
	void Crossings(const TArray<FVector2D>& P, double Y, TArray<double>& Out)
	{
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
			if ((P[i].Y > Y) != (P[j].Y > Y)) Out.Add(P[i].X + (Y - P[i].Y) * (P[j].X - P[i].X) / (P[j].Y - P[i].Y));
	}

	// The mesh being made: a few helpers over a mesh description
	struct FBuilder
	{
		FMeshDescription MD;
		FStaticMeshAttributes Attr{ MD };
		FPolygonGroupID Paving, Tiles, Water;
		// (no tiles: the basin in the paving's material, its colour in the UVs as the paving's - the
		// tiles' own UVs there read as colours, a basin of lime and orange)
		bool bPlainTiles = false;
		FVector2f TileUV(const FVector2f& UV) const { return bPlainTiles ? FVector2f(PlainTiles.R, PlainTiles.G) : UV; }
		FVector2f TileUV1() const { return bPlainTiles ? FVector2f(PlainTiles.B, 0) : FVector2f::ZeroVector; }
		FBuilder()
		{
			Attr.Register();
			Attr.GetVertexInstanceUVs().SetNumChannels(2);
			Paving = MD.CreatePolygonGroup(); Tiles = MD.CreatePolygonGroup(); Water = MD.CreatePolygonGroup();
			auto Slot = Attr.GetPolygonGroupMaterialSlotNames();
			Slot[Paving] = TEXT("Paving"); Slot[Tiles] = TEXT("Tiles"); Slot[Water] = TEXT("Water");
		}
		FVertexInstanceID Vertex(const FVector& P, const FVector& N, const FVector2f& UV0, const FVector2f& UV1)
		{
			const FVertexID V = MD.CreateVertex();
			Attr.GetVertexPositions()[V] = FVector3f(P);
			const FVertexInstanceID VI = MD.CreateVertexInstance(V);
			Attr.GetVertexInstanceNormals()[VI] = FVector3f(N);
			const FVector T = FMath::Abs(N.Z) > 0.9 ? FVector(1, 0, 0) : FVector(-N.Y, N.X, 0).GetSafeNormal();
			Attr.GetVertexInstanceTangents()[VI] = FVector3f(T);
			Attr.GetVertexInstanceBinormalSigns()[VI] = 1.f;
			Attr.GetVertexInstanceUVs().Set(VI, 0, UV0);
			Attr.GetVertexInstanceUVs().Set(VI, 1, UV1);
			return VI;
		}
		// (a triangle facing N: Unreal's front faces wind as the ground's do, BuildGroundTiles)
		void Tri(FPolygonGroupID G, FVertexInstanceID A, FVertexInstanceID B, FVertexInstanceID C, const FVector& N)
		{
			auto Pos = [&](FVertexInstanceID I) { return FVector(Attr.GetVertexPositions()[MD.GetVertexInstanceVertex(I)]); };
			const FVector F = FVector::CrossProduct(Pos(B) - Pos(A), Pos(C) - Pos(A));
			if (FVector::DotProduct(F, N) > 0) Swap(B, C);
			MD.CreateTriangle(G, { A, B, C });
		}
		// A flat-coloured quad on the paving (its colour in the UVs: M_Prop_building)
		void ColourQuad(const FVector (&Q)[4], const FVector& N, const FLinearColor& C)
		{
			const FVector2f U0(C.R, C.G), U1(C.B, 0);
			FVertexInstanceID V[4];
			for (int32 k = 0; k < 4; k++) V[k] = Vertex(Q[k], N, U0, U1);
			Tri(Paving, V[0], V[1], V[2], N);
			Tri(Paving, V[0], V[2], V[3], N);
		}
		// A quad of tiles (UVs given)
		void TileQuad(const FVector (&Q)[4], const FVector2f (&UV)[4], const FVector& N)
		{
			FVertexInstanceID V[4];
			for (int32 k = 0; k < 4; k++) V[k] = Vertex(Q[k], N, TileUV(UV[k]), TileUV1());
			Tri(Tiles, V[0], V[1], V[2], N);
			Tri(Tiles, V[0], V[2], V[3], N);
		}
		// A flat polygon at height Z (floor or water), facing up
		void Flat(FPolygonGroupID G, const TArray<FVector2D>& P, double Z)
		{
			TArray<UE::Math::TVector2<double>> V;
			for (const FVector2D& Q : P) V.Add(UE::Math::TVector2<double>(Q.X, Q.Y));
			TArray<UE::Geometry::FIndex3i> T;
			PolygonTriangulation::TriangulateSimplePolygon(V, T, false);
			TArray<FVertexInstanceID> I;
			for (const FVector2D& Q : P)
			{
				const FVector2f UV(Q.X / TileRepeatCm, Q.Y / TileRepeatCm);
				I.Add(Vertex(FVector(Q.X, Q.Y, Z), FVector::UpVector, G == Tiles ? TileUV(UV) : UV, G == Tiles ? TileUV1() : FVector2f::ZeroVector));
			}
			for (const UE::Geometry::FIndex3i& t : T)
				if (t.A >= 0 && t.B >= 0 && t.C >= 0 && t.A < I.Num() && t.B < I.Num() && t.C < I.Num()) Tri(G, I[t.A], I[t.B], I[t.C], FVector::UpVector);
		}
	};
}

void FOTGCoursePools::Plan()
{
	Decks.Reset();
	Quads2.Reset();
	QuadsN = 0;
	const UOTGCourseData* D = Course ? Course->Data.Get() : nullptr;
	if (!D || !D->Pools.Num() || FParse::Param(FCommandLine::Get(), TEXT("nopools"))) return;
	const int32 N = D->HeightSamples;
	const double Step = D->MetresPerSample * 100.0, ZScale = D->HeightRange * 100.0 / 65535.0;
	const TArray<uint16>& Hs = Course->Ground.GroundHeights.Num() == N * N ? Course->Ground.GroundHeights : D->Heights;
	if (Hs.Num() != N * N || N < 3) return;
	auto H = [&](int32 i, int32 j) { return double(Hs[FMath::Clamp(j, 0, N - 1) * N + FMath::Clamp(i, 0, N - 1)]) * ZScale; };
	QuadsN = (N - 1 + 1) / 2;
	Quads2.Init(0, QuadsN * QuadsN);
	const double Q2 = 2 * Step;

	// Each pool's quads (the ground within its deck's least reach)
	struct FOne { FPool Pool; TArray<FIntPoint> Quads; };
	TArray<FOne> Ones;
	for (const FOTGPool& P : D->Pools)
	{
		FOne O;
		for (const FVector2D& C : P.Pts) O.Pool.Edge.Add(FVector2D((C.X - D->HeightX0) * 100.0, (D->HeightZ1 - C.Y) * 100.0));
		const double A = FMath::Abs(SignedArea(O.Pool.Edge)) / 1e4;
		if (A < 4 || A > 3000) continue;
		const TArray<FVector2D> Reach = Offset(O.Pool.Edge, CopingOutCm + DeckMinCm);
		FBox2D B(ForceInit);
		for (const FVector2D& Q : Reach) B += Q;
		for (int32 qj = FMath::FloorToInt(B.Min.Y / Q2); qj <= FMath::FloorToInt(B.Max.Y / Q2); qj++)
			for (int32 qi = FMath::FloorToInt(B.Min.X / Q2); qi <= FMath::FloorToInt(B.Max.X / Q2); qi++)
			{
				if (qi < 0 || qj < 0 || qi >= QuadsN || qj >= QuadsN) continue;
				// (the quad meets the reach: a point of it in the reach, or a corner of the reach in it)
				bool Meets = false;
				for (int32 a = 0; a <= 4 && !Meets; a++)
					for (int32 b = 0; b <= 4 && !Meets; b++) Meets = Inside(Reach, (qi + a / 4.0) * Q2, (qj + b / 4.0) * Q2);
				for (const FVector2D& Q : Reach) Meets = Meets || (Q.X >= qi * Q2 && Q.X <= (qi + 1) * Q2 && Q.Y >= qj * Q2 && Q.Y <= (qj + 1) * Q2);
				if (Meets) O.Quads.Add(FIntPoint(qi, qj));
			}
		if (O.Quads.Num()) Ones.Add(MoveTemp(O));
	}
	// Pools whose quads meet (or touch) share a deck
	TArray<int32> Root;
	for (int32 i = 0; i < Ones.Num(); i++) Root.Add(i);
	TFunction<int32(int32)> Find = [&](int32 i) { return Root[i] == i ? i : (Root[i] = Find(Root[i])); };
	TMap<FIntPoint, int32> Owner;   // (each quad's first pool: a later one on or next to it joins it)
	for (int32 i = 0; i < Ones.Num(); i++)
	{
		for (const FIntPoint& Q : Ones[i].Quads)
		{
			for (int32 dj = -1; dj <= 1; dj++)
				for (int32 di = -1; di <= 1; di++)
					if (const int32* O = Owner.Find(Q + FIntPoint(di, dj))) Root[Find(i)] = Find(*O);
			Owner.Add(Q, i);
		}
	}
	TMap<int32, FDeck> ByRoot;
	for (int32 i = 0; i < Ones.Num(); i++)
	{
		FDeck& Dk = ByRoot.FindOrAdd(Find(i));
		Dk.Pools.Add(Ones[i].Pool);
		for (const FIntPoint& Q : Ones[i].Quads) Dk.Quads.AddUnique(Q);
	}
	int32 Steep = 0, Off = 0;
	for (auto& KV : ByRoot)
	{
		FDeck& Dk = KV.Value;
		double Hi = -1e18, Lo = 1e18;
		bool bDrawn = true;
		for (const FIntPoint& Q : Dk.Quads)
		{
			for (int32 b = 0; b <= 2; b++)
				for (int32 a = 0; a <= 2; a++) { const double Z = H(2 * Q.X + a, 2 * Q.Y + b); Hi = FMath::Max(Hi, Z); Lo = FMath::Min(Lo, Z); }
			bDrawn = bDrawn && Course->Ground.GroundDrawnAt((Q.X + 0.5) * Q2, (Q.Y + 0.5) * Q2);
		}
		if (!bDrawn) { Off += Dk.Pools.Num(); continue; }
		if (Hi - Lo > MaxFallCm) { Steep += Dk.Pools.Num(); continue; }
		Dk.RimCm = Hi + DeckLiftCm;
		for (const FIntPoint& Q : Dk.Quads) Quads2[Q.Y * QuadsN + Q.X] = 1;
		Decks.Add(MoveTemp(Dk));
	}
	int32 Pools = 0;
	for (const FDeck& Dk : Decks) Pools += Dk.Pools.Num();
	UE_LOG(LogOTGPools, Display, TEXT("Pools: %d of %d dug in, on %d decks (%d on steep ground, %d where the ground isn't drawn: left to the photo)"),
		Pools, D->Pools.Num(), Decks.Num(), Steep, Off);
}

bool FOTGCoursePools::CutAt(int32 Lod, int32 I, int32 J) const
{
	if (Lod > 1 || !QuadsN) return false;
	const int32 qi = I / 2, qj = J / 2;
	return qi >= 0 && qj >= 0 && qi < QuadsN && qj < QuadsN && Quads2[qj * QuadsN + qi];
}

bool FOTGCoursePools::PavedAt(double XCm, double YCm) const
{
	if (!QuadsN || !Course || !Course->Data) return false;
	const double Q2 = 2 * Course->Data->MetresPerSample * 100.0;
	const int32 qi = FMath::FloorToInt(XCm / Q2), qj = FMath::FloorToInt(YCm / Q2);
	return qi >= 0 && qj >= 0 && qi < QuadsN && qj < QuadsN && Quads2[qj * QuadsN + qi];
}

void FOTGCoursePools::Build()
{
	if (Mesh) { Mesh->DestroyComponent(); Mesh = nullptr; }
	if (!Decks.Num() || !Course || !Course->Data) return;
	const double T0 = FPlatformTime::Seconds();
	const UOTGCourseData* D = Course->Data;
	const int32 N = D->HeightSamples;
	const double Step = D->MetresPerSample * 100.0, ZScale = D->HeightRange * 100.0 / 65535.0, Q2 = 2 * Step;
	const TArray<uint16>& Hs = Course->Ground.GroundHeights.Num() == N * N ? Course->Ground.GroundHeights : D->Heights;
	auto H = [&](double X, double Y) {
		const int32 i = FMath::Clamp(FMath::RoundToInt(X / Step), 0, N - 1), j = FMath::Clamp(FMath::RoundToInt(Y / Step), 0, N - 1);
		return double(Hs[j * N + i]) * ZScale;
	};
	UMaterialInterface* Paving = Load<UMaterialInterface>(TEXT("M_Prop_building"));
	UMaterialInterface* Tiles = LoadObject<UMaterialInterface>(nullptr, PoolTiles);
	UMaterialInterface* WaterM = Load<UMaterialInterface>(TEXT("M_Water"));
	if (!Tiles) UE_LOG(LogOTGPools, Warning, TEXT("Pools: no swimming pool tiles in the game's content (%s): the basins painted"), PoolTiles);
	FBuilder B;
	B.bPlainTiles = !Tiles;
	for (const FDeck& Dk : Decks)
	{
		const double Rim = Dk.RimCm;
		TSet<FIntPoint> Q;
		for (const FIntPoint& P : Dk.Quads) Q.Add(P);
		// The deck: each row of quads in bands, the pools taken out; bands alike run on as one
		TMap<int32, TArray<int32>> Rows;   // (each quad row's quads, by column)
		for (const FIntPoint& P : Dk.Quads) Rows.FindOrAdd(P.Y).Add(P.X);
		for (auto& Row : Rows)
		{
			Row.Value.Sort();
			TArray<TPair<double, double>> Spans;   // (the row's runs of quads)
			for (int32 k = 0; k < Row.Value.Num(); k++)
			{
				const double X0 = Row.Value[k] * Q2;
				if (Spans.Num() && FMath::IsNearlyEqual(Spans.Last().Value, X0)) Spans.Last().Value = X0 + Q2;
				else Spans.Emplace(X0, X0 + Q2);
			}
			const double Y0 = Row.Key * Q2, Y1 = Y0 + Q2;
			const int32 Bands = FMath::CeilToInt(Q2 / BandCm);
			TArray<TPair<double, double>> Open;   // (the runs of the band being run on)
			double OpenY = Y0;
			auto Close = [&](double Y) {
				for (const auto& R : Open)
				{
					const FVector Qd[4] = { FVector(R.Key, OpenY, Rim), FVector(R.Value, OpenY, Rim), FVector(R.Value, Y, Rim), FVector(R.Key, Y, Rim) };
					B.ColourQuad(Qd, FVector::UpVector, DeckColour);
				}
				Open.Reset();
				OpenY = Y;
			};
			for (int32 b = 0; b < Bands; b++)
			{
				const double Ya = Y0 + b * (Q2 / Bands), Yb = Y0 + (b + 1) * (Q2 / Bands), Yc = (Ya + Yb) / 2;
				TArray<double> Cuts;
				for (const FPool& P : Dk.Pools) Crossings(P.Edge, Yc, Cuts);
				Cuts.Sort();
				TArray<TPair<double, double>> Runs;
				for (const auto& S : Spans)
				{
					// (the span less the pools: between pairs of crossings is in a pool)
					double X = S.Key;
					for (int32 c = 0; c + 1 < Cuts.Num(); c += 2)
					{
						const double A = FMath::Clamp(Cuts[c], S.Key, S.Value), Bx = FMath::Clamp(Cuts[c + 1], S.Key, S.Value);
						if (A > X + 0.5) Runs.Emplace(X, A);
						X = FMath::Max(X, Bx);
					}
					if (S.Value > X + 0.5) Runs.Emplace(X, S.Value);
				}
				bool Same = Runs.Num() == Open.Num();
				for (int32 k = 0; Same && k < Runs.Num(); k++) Same = FMath::IsNearlyEqual(Runs[k].Key, Open[k].Key, 0.5) && FMath::IsNearlyEqual(Runs[k].Value, Open[k].Value, 0.5);
				if (!Same) { Close(Ya); Open = Runs; }
			}
			Close(Y1);
		}
		// The skirt: round the deck's edge, down to a little under the ground, a metre at a time
		for (const FIntPoint& P : Dk.Quads)
		{
			const double X0 = P.X * Q2, Y0 = P.Y * Q2;
			struct FSide { FIntPoint Next; FVector2D A, B; FVector Out; };
			const FSide Sides[4] = {
				{ P + FIntPoint(0, -1), { X0, Y0 }, { X0 + Q2, Y0 }, FVector(0, -1, 0) },
				{ P + FIntPoint(0, 1), { X0 + Q2, Y0 + Q2 }, { X0, Y0 + Q2 }, FVector(0, 1, 0) },
				{ P + FIntPoint(-1, 0), { X0, Y0 + Q2 }, { X0, Y0 }, FVector(-1, 0, 0) },
				{ P + FIntPoint(1, 0), { X0 + Q2, Y0 }, { X0 + Q2, Y0 + Q2 }, FVector(1, 0, 0) } };
			for (const FSide& S : Sides)
			{
				if (Q.Contains(S.Next)) continue;
				for (int32 k = 0; k < 2; k++)
				{
					const FVector2D A = FMath::Lerp(S.A, S.B, k / 2.0), Bp = FMath::Lerp(S.A, S.B, (k + 1) / 2.0);
					const FVector Qd[4] = { FVector(A.X, A.Y, Rim), FVector(Bp.X, Bp.Y, Rim), FVector(Bp.X, Bp.Y, H(Bp.X, Bp.Y) - 10), FVector(A.X, A.Y, H(A.X, A.Y) - 10) };
					B.ColourQuad(Qd, S.Out, DeckColour);
				}
			}
		}
		for (const FPool& P : Dk.Pools)
		{
			const TArray<FVector2D>& E = P.Edge;
			const TArray<FVector2D> In = Offset(E, -CopingInCm), Out = Offset(E, CopingOutCm);
			const int32 Ne = E.Num();
			const double Top = Rim + CopingUpCm, Floor = Rim - DepthCm, Water = Rim - WaterDownCm;
			const double Sgn = SignedArea(E) > 0 ? 1 : -1;
			double Run = 0;
			for (int32 i = 0; i < Ne; i++)
			{
				const int32 j = (i + 1) % Ne;
				// the coping: its top, its outer and inner faces
				{
					const FVector Qd[4] = { FVector(In[i], Top), FVector(In[j], Top), FVector(Out[j], Top), FVector(Out[i], Top) };
					B.ColourQuad(Qd, FVector::UpVector, CopingColour);
				}
				const FVector2D Ed = (E[j] - E[i]).GetSafeNormal();
				const FVector OutN = FVector(FVector2D(Ed.Y, -Ed.X) * Sgn, 0);   // (away from the water)
				{
					const FVector Qd[4] = { FVector(Out[i], Top), FVector(Out[j], Top), FVector(Out[j], Rim - 1), FVector(Out[i], Rim - 1) };
					B.ColourQuad(Qd, OutN, CopingColour);
				}
				{
					const FVector Qd[4] = { FVector(In[i], Top), FVector(In[j], Top), FVector(In[j], Rim - 6), FVector(In[i], Rim - 6) };
					B.ColourQuad(Qd, -OutN, CopingColour);
				}
				// the basin's wall: tiles from the deck down to the floor, facing the water
				const double L = FVector2D::Distance(E[i], E[j]);
				const FVector Qd[4] = { FVector(E[i], Rim), FVector(E[j], Rim), FVector(E[j], Floor), FVector(E[i], Floor) };
				const FVector2f UV[4] = { FVector2f(Run / TileRepeatCm, 0), FVector2f((Run + L) / TileRepeatCm, 0),
					FVector2f((Run + L) / TileRepeatCm, DepthCm / TileRepeatCm), FVector2f(Run / TileRepeatCm, DepthCm / TileRepeatCm) };
				B.TileQuad(Qd, UV, -OutN);
				Run += L;
			}
			B.Flat(B.Tiles, E, Floor);
			B.Flat(B.Water, E, Water);
		}
	}
	UStaticMesh* SM = NewObject<UStaticMesh>(Course);
	SM->GetStaticMaterials().Add(FStaticMaterial(Paving, TEXT("Paving")));
	SM->GetStaticMaterials().Add(FStaticMaterial(Tiles ? Tiles : Paving, TEXT("Tiles")));
	SM->GetStaticMaterials().Add(FStaticMaterial(WaterM ? WaterM : Paving, TEXT("Water")));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = false;
	Params.bFastBuild = true;
	Params.bAllowCpuAccess = false;
	SM->BuildFromMeshDescriptions({ &B.MD }, Params);
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Course);
	C->SetStaticMesh(SM);
	C->SetMaterial(0, Paving);
	C->SetMaterial(1, Tiles ? Tiles : Paving);
	C->SetMaterial(2, WaterM ? WaterM : Paving);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);   // (no baked lighting in this game)
	C->SetupAttachment(Course->RootComponent);
	C->RegisterComponent();
	Mesh = C;
	UE_LOG(LogOTGPools, Display, TEXT("Pools: %d triangles in %.0f ms"), B.MD.Triangles().Num(), (FPlatformTime::Seconds() - T0) * 1000);
}

void FOTGCoursePools::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Mesh);
}
