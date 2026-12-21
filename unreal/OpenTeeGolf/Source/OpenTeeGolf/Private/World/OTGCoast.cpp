// The strip between the last grass and the breakers. Follow the ground's own
// triangles, so even a near-vertical bluff can meet the turf without gaps.
#include "World/OTGRuntimeCourse.h"
#include "Physics/OTGBallPhysics.h"
#include "World/OTGCourseShared.h"
#include "World/OTGScenery.h"

// The ocean renderer continues past the rectangular limit of sea.glb.
// There the export stops carving the bed and the survey can be within
// centimetres of sea level. Keep troughs from exposing that straight seam.
void FOTGCourseGround::ExtendSeabed()
{
	const auto& Data = *Course->Data;
	const int32 N = Data.HeightSamples;
	if (N < 3 || GroundHeights.Num() != N*N || Data.HeightRange <= 0 || Data.MetresPerSample <= 0) return;
	otg::FGlbMesh Sea;
	if (!otg::ReadGlb(FPaths::Combine(Data.ExportDir, TEXT("sea.glb")), Sea) || Sea.Positions.IsEmpty()) return;
	const double Level = Sea.Positions[0].Y, Scale = Data.HeightRange/65535.;
	const double Step = Data.MetresPerSample;
	// Only submerged ground connected to a deep part of the mapped sea.
	// A short distance transform keeps the original waterline intact.
	TArray<uint8> Depth;
	Depth.Init(0, N*N);
	TArray<int32> Queue;
	auto Visit = [&](int32 K)
	{
		if (Depth[K] || GroundHeights[K]*Scale >= Level-.015) return;
		Depth[K] = 255;
		Queue.Add(K);
	};
	for (const FVector3f& V : Sea.Positions)
	{
		const int32 X = FMath::RoundToInt(V.X/Step), Y = FMath::RoundToInt(V.Z/Step);
		if (X >= 0 && Y >= 0 && X < N && Y < N && GroundHeights[Y*N+X]*Scale < Level-2.) Visit(Y*N+X);
	}
	for (int32 I=0; I<Queue.Num(); ++I)
	{
		const int32 K = Queue[I];
		if (K%N) Visit(K-1);
		if (K%N < N-1) Visit(K+1);
		if (K >= N) Visit(K-N);
		if (K < N*N-N) Visit(K+N);
	}
	if (Queue.IsEmpty()) return;
	for (int32 Dir : {1,-1})
		for (int32 K = Dir > 0 ? 0 : N*N-1; K >= 0 && K < N*N; K += Dir)
		{
			if (!Depth[K]) continue;
			if (K%N != (Dir > 0 ? 0 : N-1)) Depth[K] = FMath::Min<int32>(Depth[K],Depth[K-Dir]+1);
			if (K-Dir*N >= 0 && K-Dir*N < N*N) Depth[K] = FMath::Min<int32>(Depth[K],Depth[K-Dir*N]+1);
		}
	for (int32 K : Queue)
	{
		const double Floor = Level - 4.3*FMath::SmoothStep(1.,16.,Depth[K]*Step);
		if (GroundHeights[K]*Scale > Floor) GroundHeights[K] = FMath::Max(0,FMath::RoundToInt(Floor/Scale));
	}
}

namespace
{
	struct FCoastPoint
	{
		double Ground = 0, Z = 0, Light = 0, Sand = 0;
		bool Exposed = false;
	};

	// The wave front runs along the intersection of the finished beach
	// and still water, including the boulders projecting into the sea.
	// The export's sea polygon alone misses those little inlets.
	otg::FGlbMesh SurfStrip(const TArray<FCoastPoint>& Points, const TArray<double>& Shape,
		int32 Stride, int32 Pad, int32 Margin, int32 X, int32 Y, int32 W, int32 H, double Step, double SeaM)
	{
		struct FSample
		{
			double Dist = 1.e6, Rock = 0.;
			int32 Index = INDEX_NONE;
		};
		TArray<FSample> Field;
		Field.SetNum(Points.Num());
		const int32 Start = Pad*(Stride+1);
		constexpr double Level = .03; // sea surface lift in metres
		bool Any = false;
		for (int32 J=-Margin; J<=H+Margin; ++J)
			for (int32 I=-Margin; I<=W+Margin; ++I)
			{
				const int32 K = Start+J*Stride+I;
				if (!Points[K].Exposed || Shape[K] > Level) continue;
				for (int32 L : {K-1,K+1,K-Stride,K+Stride})
				{
					if (Shape[L] <= Level || !Points[L].Exposed) continue;
					const double T = (Level-Shape[K]) / (Shape[L]-Shape[K]);
					const double Rock = 1.-Points[L].Sand;
					if (Field[K].Dist > T*Step) Field[K] = {T*Step, Rock};
					if (Field[L].Dist > (1.-T)*Step) Field[L] = {(1.-T)*Step, Rock};
					Any = true;
				}
			}
		otg::FGlbMesh Mesh;
		if (!Any) return Mesh;
		// Extend distance and shore type together. Overlap tiles by the
		// width of the incoming breaker so crests don't jump at seams.
		for (int32 Dir : {1,-1})
			for (int32 J=-Margin; J<=H+Margin; ++J)
				for (int32 I=-Margin; I<=W+Margin; ++I)
				{
					const int32 K = Start + (Dir>0 ? J : H-J)*Stride + (Dir>0 ? I : W-I);
					auto Relax = [&](int32 Offset, double Length)
					{
						const FSample& Neighbour = Field[K-Dir*Offset];
						if (Neighbour.Dist + Length < Field[K].Dist)
							Field[K] = {Neighbour.Dist + Length, Neighbour.Rock};
					};
					Relax(1,Step); Relax(Stride,Step);
					Relax(Stride-1,Step*UE_SQRT_2); Relax(Stride+1,Step*UE_SQRT_2);
				}
		auto Vertex = [&](int32 K)
		{
			FSample& V = Field[K];
			if (V.Index != INDEX_NONE) return V.Index;
			const double D = Shape[K] > Level ? -V.Dist : V.Dist;
			const double Rock = (4.*V.Rock + Field[K-1].Rock + Field[K+1].Rock + Field[K-Stride].Rock + Field[K+Stride].Rock)/8.;
			// The last few centimetres keep the thin return flow above
			// the sand. UV0 carries signed metres and hardness, UV1.x
			// the shore's elevation above water for the uprush limit.
			V.Index = Mesh.Positions.Emplace((X+K%Stride-Pad)*Step, SeaM + FMath::Max(Level, Shape[K]) + .035, (Y+K/Stride-Pad)*Step);
			Mesh.Colors.Emplace(D, Rock, Shape[K]-Level, 1.f);
			return V.Index;
		};
		auto InRange = [&](int32 K)
		{
			return Shape[K] <= Level ? Field[K].Dist < 14. :
				Points[K].Exposed && Field[K].Dist < 9. && Shape[K] < 3.;
		};
		for (int32 J=0; J<H; ++J)
			for (int32 I=0; I<W; ++I)
			{
				const int32 K = Start+J*Stride+I;
				if (!InRange(K) && !InRange(K+1) && !InRange(K+Stride) && !InRange(K+Stride+1)) continue;
				const int32 A=Vertex(K), B=Vertex(K+1), C=Vertex(K+Stride), D=Vertex(K+Stride+1);
				Mesh.Indices.Append({A,C,B, B,C,D});
			}
		return Mesh;
	}
}

bool FOTGCourseWater::BuildCoast(const FSeaGrid& Grid, double Level)
{
	UMaterialInterface* Material = Load<UMaterialInterface>(TEXT("M_Coast"));
	if (!Material) return false;
	if (const auto* Site=FOTGScenery::For(Course)) Material=Site->RegionalStone(Material);

	const auto& Data = *Course->Data;
	const double Step = Data.MetresPerSample, SeaM = Level * .01;
	const FVector2D Min = Grid.C - Grid.Half;
	const int32 Size = Grid.Size;
	auto DistanceM = [&](FVector2D P)
	{
		const double X = (P.X * 100. - Min.X) / Grid.CellX - .5;
		const double Y = (P.Y * 100. - Min.Y) / Grid.CellY - .5;
		const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
		if (I < 0 || J < 0 || I >= Size-1 || J >= Size-1) return 1.e6;
		const int32 K = J*Size + I;
		const auto& D = Grid.FromWater;
		return FMath::BiLerp(double(D[K]), double(D[K+1]), double(D[K+Size]), double(D[K+Size+1]), X-I, Y-J);
	};
	auto Height = [&](FVector2D P) { return Course->Ground.GroundAt(P.X*100., P.Y*100.) * .01 - SeaM; };
	// Local relief separates shelves at the foot of bluffs from open
	// beaches. Sample inland as well as across the beach, ignoring the
	// steep drop on the submerged side of the exported waterline.
	auto Rise = [&](FVector2D P, double Radius, double H)
	{
		const FVector2D X(Radius,0), Y(0,Radius);
		const FVector2D A = (X+Y)*UE_INV_SQRT_2, B = (X-Y)*UE_INV_SQRT_2;
		auto High = [&](FVector2D Axis) { return FMath::Max(Height(P+Axis), Height(P-Axis)); };
		return FMath::Max(FMath::Max(High(X), High(Y)), FMath::Max(High(A), High(B))) - FMath::Max(H,0.);
	};
	UMaterialInterface* Surf = EwsSea && !FParse::Param(FCommandLine::Get(), TEXT("nosurf"))
		&& FPackageName::DoesPackageExist(FString(Runtime) / TEXT("M_Surf")) ? Load<UMaterialInterface>(TEXT("M_Surf")) : nullptr;
	auto Sample = [&](int32 I, int32 J)
	{
		const FVector2D P(I*Step,J*Step);
		const double H = Height(P);
		FCoastPoint V;
		V.Ground = H;
		V.Z = H - .52;
		if (H < -2.8 || H > 38.) return V;
		const double D = DistanceM(P);
		if (D > 59.) return V;
		const double Noise = FMath::PerlinNoise2D(P/16.);
		const double Chip = FMath::PerlinNoise2D(P/3.4);
		// Require a drop as well as a rise. Gentle uphill rough beyond
		// a tee can have just as much rise as the toe of a cliff.
		const FVector2D X(3.,0), Y(0,3.);
		const double Low = FMath::Min(FMath::Min(Height(P+X), Height(P-X)), FMath::Min(Height(P+Y), Height(P-Y)));
		const double Drop = (H - FMath::Max(Low,0.)) / 3.;
		const double Up = Rise(P, 3., H) / 3.;
		const double Grade = FMath::Max(Drop, Up);
		const double LocalRise = Rise(P, Step, H) / Step;
		// Include ledges part way down a face. At the crest, where the
		// ground levels off, stop below the skyline and leave a grass lip.
		const double Back = Rise(P, 8., H);
		const bool Shelf = D < 20. && H < 7.5 && Back > 1.35 && H > 0.;
		using S = otg::Surface;
		const S Lie = S(Data.SurfaceCodeAt(Data.HeightX0 + P.X, Data.HeightZ1 - P.Y));
		if (Lie != S::None && Lie != S::Oob && Lie != S::Water && Lie != S::Rough && Lie != S::DeepRough &&
			Lie != S::Native && !(Lie == S::Sand && D < 14. && (Grade > .75 || Shelf))) return V;
		const double Beach = 1.95 + .58*Noise + .18*Chip;
		const double Edge = .43 + .085*Noise;
		// On broad tidal flats follow the first rise in the land. Ending
		// midway across a flat lets isolated wave crests poke through it.
		const double Flat = 1. - FMath::SmoothStep(.18, .85, H);
		const double Inland = 23. + 6.*Noise + 24.*Flat - D;
		if (H > Beach && !Shelf)
		{
			if (D > 16. + 1.55*H + 5.*Noise || Grade < Edge || (Drop < .24 && Up < .75)) return V;
			if (LocalRise < .28 && Back < 1.7 && Drop < 1.6) return V;
		}
		else if (Inland < -1.5 && !Shelf) return V;
		const double Headland = FMath::SmoothStep(3., 12., Rise(P, 18., H));
		const double Face = FMath::SmoothStep(.23, .59, Grade + .08*Noise);

		// Low ledges break into isolated outcrops in the wash. Tilt the
		// beds with the material's strata, recessing the broken joints.
		const double Reef = FMath::SmoothStep(.13, .58, Noise + .54*Chip + .52*Headland - .045*D);
		const double Rock = FMath::Max(Face, Reef);
		const double Bed = (H + .15*P.X - .08*P.Y)*.36 + .4*Noise + .13*Chip;
		const double Phase = Bed - FMath::FloorToDouble(Bed);
		const double Lip = FMath::SmoothStep(.04,.25,Phase) - Phase;
		const double Crack = 1.-FMath::SmoothStep(.02,.17,FMath::Abs(FMath::PerlinNoise2D(P/6.) + .26*Chip));
		const double Block = FMath::Clamp(.53 + .54*Noise + .44*Chip + .36*Lip - .33*Crack, 0., 1.);
		// Recess the upper lip into the sod. Larger blocks belong at
		// the base, where fallen stone accumulates in the splash zone.
		const double Toe = 1.-FMath::SmoothStep(.5,4.,H);
		const double LipCover = FMath::SmoothStep(.14, .68, LocalRise);
		const double Lift = Rock * (.10 + Block * (.48*LipCover + Toe*(.48 + .68*Headland)));
		// The survey has stair steps several metres tall. Bring rubble up
		// against their bases, varying its depth along the face.
		const double MeanRise = (LocalRise*Step + Rise(P, 2., H) + Up*3.) / 3.;
		const double Talus = FMath::Max(0., MeanRise-1.35) * (.34 + .24*Block);
		// Some exports flatten a shelf just centimetres above the sea.
		// Give it a gentle swash slope so waves retreat before the grass.
		const double Ramp = FMath::SmoothStep(0., 12., D) * (.82 + .21*Noise) * FMath::SmoothStep(0.,7.,Inland);
		V.Z = (H < 0. ? H : FMath::Max(H, Ramp)) + .05 + Lift + Talus;
		// Intersect the grass at a continuous distance contour between
		// samples instead of tracing the steps of the terrain grid.
		if (H <= Beach && !Shelf)
			V.Z = FMath::Min(V.Z, H + Inland*.115);
		else if (H > Beach && !Shelf)
			V.Z = FMath::Min(V.Z, H + .025 + 1.8*FMath::Max(0., LocalRise-.26));
		if (V.Z < -1.2) return V;
		V.Light = .32 + .55*Block;
		V.Sand = (1.-Rock) * (1.-FMath::SmoothStep(1.4,2.4,H));
		V.Exposed = V.Z > H;
		return V;
	};

	// Small independent sections for culling. The one-sample rim sinks
	// into the original terrain. UV0 holds light and sand, UV1.x height
	// above water (MeshFromGlb unpacks these from the colour channels).
	// Each relaxation pass needs one neighbouring row. Include another
	// for the slope so adjacent sections agree on both height and normal.
	constexpr int32 Passes = 5;
	const int32 Margin = Surf ? FMath::CeilToInt(16./Step) : 0, Pad = Passes + 1 + Margin;
	const int32 N = Data.HeightSamples - 1, Side = Course->Ground.TileQuads, Stride = Side+1+2*Pad;
	if (Side <= 0) return false;
	TBitArray<>& Coast = Course->Turf.Coast;
	Coast.Init(false, (N+1)*(N+1));
	TArray<FCoastPoint> Points;
	Points.SetNum(Stride*Stride);
	TArray<double> Shape, Next;
	Shape.SetNumUninitialized(Points.Num());
	Next.SetNumUninitialized(Points.Num());
	auto At = [Stride,Pad](int32 I, int32 J) { return (J+Pad)*Stride + I+Pad; };
	TArray<int32> Index;
	int32 Triangles = 0, SurfTriangles = 0;
	for (int32 Y = 0; Y < N; Y += Side)
		for (int32 X = 0; X < N; X += Side)
		{
			const int32 W = FMath::Min(Side,N-X), H = FMath::Min(Side,N-Y);
			const FVector2D Mid((X+W*.5)*Step,(Y+H*.5)*Step);
			if (!Course->Ground.GroundDrawnAt(Mid.X*100.,Mid.Y*100.) || DistanceM(Mid) > 72. + Step*Side*.8) continue;
			bool Any = false;
			for (int32 J=-Pad; J<=H+Pad; ++J)
				for (int32 I=-Pad; I<=W+Pad; ++I)
				{
					const int32 K = At(I,J);
					FCoastPoint& V = Points[K];
					V = Sample(X+I,Y+J);
					// The buried rim only closes the mesh. Don't let it
					// pull the face down or tilt its normals at the crest.
					Shape[K] = FMath::Max(V.Z, V.Ground);
					if (V.Exposed)
					{
						if (I>=0 && J>=0 && I<=W && J<=H) Coast[(Y+J)*(N+1)+X+I] = true;
						Any = true;
					}
				}
			if (!Any) continue;
			// Round survey steps with a binomial filter, constrained above
			// the terrain. Leave the sand ramp and waterline in place.
			for (int32 R=Passes+Margin; R>Margin; --R)
			{
				for (int32 J=-R; J<=H+R; ++J)
					for (int32 I=-R; I<=W+R; ++I)
					{
						const int32 K = At(I,J);
						const FCoastPoint& V = Points[K];
						Next[K] = Shape[K];
						if (!V.Exposed) continue;
						auto Row = [&](int32 C) { return Shape[C-1] + 2.*Shape[C] + Shape[C+1]; };
						const double Mean = (Row(K-Stride) + 2.*Row(K) + Row(K+Stride)) / 16.;
						const double Weight = (1.-V.Sand) * FMath::SmoothStep(.15,1.6,V.Ground);
						Next[K] = FMath::Lerp(Shape[K], FMath::Max(V.Ground+.055, Mean), Weight);
					}
				Swap(Shape,Next);
			}
			if (Surf)
			{
				const auto Strip = SurfStrip(Points,Shape,Stride,Pad,Margin,X,Y,W,H,Step,SeaM);
				if (!Strip.Indices.IsEmpty())
				{
					auto* Waves = MeshFromGlb(Course,Strip,Data.LevelOrigin,0,true,Surf);
					Waves->SetCastShadow(false);
					Waves->SetHiddenInSceneCapture(true);
					Waves->SetBoundsScale(1.1f);
					Course->Parts.Add(Waves);
					SurfTriangles += Strip.Indices.Num()/3;
				}
			}
			otg::FGlbMesh G;
			Index.Init(INDEX_NONE,Points.Num());
			auto Vertex = [&](int32 K)
			{
				if (Index[K] != INDEX_NONE) return Index[K];
				const FCoastPoint& V = Points[K];
				const double Px = (X+K%Stride-Pad)*Step, Py = (Y+K/Stride-Pad)*Step;
				double Z = V.Exposed ? Shape[K] : V.Z;
				// At the grass lip, cut the ground along a filtered contour
				// instead of outlining individual exposed grid points. Keep
				// the hidden side submerged and retain projecting ledges.
				if (V.Ground > 2. && Z < V.Ground + .4)
				{
					constexpr int32 Kernel[] = {1,4,6,4,1};
					int32 Cover = 0;
					for (int32 J=-2; J<=2; ++J)
						for (int32 I=-2; I<=2; ++I)
							if (Points[K+J*Stride+I].Exposed)
								Cover += Kernel[J+2]*Kernel[I+2];
					const double Edge = .45 * (Cover/256. - .54);
					const double Offset = V.Exposed ? Edge : FMath::Min(-.015, Edge);
					const double Blend = FMath::SmoothStep(2.,3.,V.Ground)
						* (1. - FMath::SmoothStep(.09,.4,Z-V.Ground))
						* (1. - FMath::SmoothStep(.8,1.,Cover/256.));
					Z = FMath::Lerp(Z, V.Ground + Offset, Blend);
				}
				Index[K] = G.Positions.Emplace(Px, SeaM + Z, Py);
				G.Colors.Emplace(V.Light,V.Sand,Z,1.f);
				// Centred slopes don't favour either diagonal of a quad.
				auto Slope = [&](int32 Across, int32 Along)
				{
					auto Delta = [&](int32 C) { return Shape[C-Across] - Shape[C+Across]; };
					return (Delta(K-Along) + 2.*Delta(K) + Delta(K+Along)) / (8.*Step);
				};
				G.Normals.Add(FVector3f(Slope(1,Stride), 1.f, Slope(Stride,1)).GetSafeNormal());
				return Index[K];
			};
			for (int32 J=0; J<H; ++J)
				for (int32 I=0; I<W; ++I)
				{
					const int32 K = At(I,J);
					if (!Points[K].Exposed && !Points[K+1].Exposed && !Points[K+Stride].Exposed && !Points[K+Stride+1].Exposed) continue;
					const int32 A=Vertex(K), B=Vertex(K+1), C=Vertex(K+Stride), D=Vertex(K+Stride+1);
					G.Indices.Append({A,C,B, B,C,D});
				}
			if (G.Indices.IsEmpty()) continue;
			Course->Parts.Add(MeshFromGlb(Course,G,Data.LevelOrigin,0,true,Material));
			Triangles += G.Indices.Num()/3;
		}
	UE_LOG(LogTemp, Display, TEXT("Sea: coastal rock and sand, %d triangles, surf %d"), Triangles, SurfTriangles);
	return Triangles > 0;
}
