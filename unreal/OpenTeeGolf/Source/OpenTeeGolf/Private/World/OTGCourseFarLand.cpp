// The land beyond the runtime course (see OTGRuntimeCourse.h): the real land round it (farland.json)
// or rings of hills made up, out to the horizon.

#include "World/OTGRuntimeCourse.h"

#include "Async/ParallelFor.h"
#include "Course/OTGCourseData.h"
#include "Glb/OTGGlb.h"
#include "World/OTGGrass.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Course/OTGTextures.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "World/OTGKiteDemo.h"
#include "World/OTGPalette.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"
#include "Round/OTGRange.h"
#include "Physics/OTGBallPhysics.h"

static TAutoConsoleVariable<int32> CVarFarDetail(TEXT("OTG.FarLand.Detail"), 1,
	TEXT("Detail on the real land beyond the course: 0 photos only, 1 relief, materials and woodland (read on course load)"));
static TAutoConsoleVariable<int32> CVarUndergrowth(TEXT("OTG.FarLand.Undergrowth"), 1,
	TEXT("Forest soil and hillside understory on detailed courses (read on course load)"));
static TAutoConsoleVariable<int32> CVarTreeVariation(TEXT("OTG.FarLand.TreeVariation"), 1,
	TEXT("Vary woodland species, foliage and tree size in stands (read on course load)"));
static TAutoConsoleVariable<int32> CVarPeakDetail(TEXT("OTG.FarLand.Peaks"), 1,
	TEXT("Refine exposed mountain ridges beyond the course (read on course load)"));
static TAutoConsoleVariable<int32> CVarMountainClouds(TEXT("OTG.FarLand.Clouds"), 1,
	TEXT("Fit the cloud layer and its shadows to the nearby mountains (read on course load)"));

float AOTGRuntimeCourse::MountainCloudBaseKm(UWorld* World)
{
	if (World && CVarMountainClouds.GetValueOnGameThread())
		for (TActorIterator<AOTGRuntimeCourse> It(World); It; ++It)
			if (It->MountainCloudKm > 0.f) return It->MountainCloudKm;
	return 0.f;
}

// A course's existing models supply three crown shapes. Keep at most three
// meshes of each shape, favouring different sizes over copies of one adult.
struct FOTGForestMix
{
	enum EShape { Spruce, Pine, Broad, NumShapes };
	struct FModel { UStaticMesh* Mesh; double HeightM; bool bTint; };
	TArray<FModel> Models[NumShapes];
	double BroadFraction = .2, PineFraction = .5;
	double LimitM = 0; // local terrain height, zero when there's no evidence of a treeline
	bool bVary = CVarTreeVariation.GetValueOnGameThread() != 0;

	explicit FOTGForestMix(const FOTGCourseTrees& Trees)
	{
		if (!bVary)
		{
			for (bool ConesOnly : {true,false})
			{
				for (const auto& T : Trees.DrawnTrees)
				{
					if (!T.Mesh || !Trees.MeshComps.Contains(T.Mesh) || T.H < 900.) continue;
					if (ConesOnly && !FOTGTreeDesign::IsConifer(T.Kind)) continue;
					if (Models[Spruce].ContainsByPredicate([&](const FModel& M) { return M.Mesh == T.Mesh; })) continue;
					Models[Spruce].Add({T.Mesh,T.Mesh->GetBoundingBox().GetSize().Z*.01,false});
					if (Models[Spruce].Num() == 6) break;
				}
				if (Models[Spruce].Num()) break;
			}
			return;
		}
		int32 Count[NumShapes] = {};
		TSet<UStaticMesh*> Seen;
		for (const auto& T : Trees.DrawnTrees)
		{
			if (!T.Mesh || !Trees.MeshComps.Contains(T.Mesh) || T.H < 700.) continue;
			const EShape Shape = !FOTGTreeDesign::IsConifer(T.Kind) ? Broad : (Pines.Contains(T.Kind) ? Pine : Spruce);
			++Count[Shape];
			if (Seen.Contains(T.Mesh)) continue;
			Seen.Add(T.Mesh);
			const double Height = T.Mesh->GetBoundingBox().GetSize().Z * .01;
			if (Height > 3.) Models[Shape].Add({T.Mesh,Height,T.bColourable});
		}
		const int32 Cones = Count[Pine]+Count[Spruce];
		if (Cones+Count[Broad]) BroadFraction = double(Count[Broad]) / (Cones+Count[Broad]);
		if (Cones) PineFraction = double(Count[Pine]) / Cones;
		for (auto& Pool : Models)
		{
			if (Pool.Num() <= 3) continue;
			TArray<FModel> Sizes;
			for (double Target : {10., 15., 21.})
			{
				int32 Best = 0;
				for (int32 I = 1; I < Pool.Num(); ++I)
					if (FMath::Abs(Pool[I].HeightM-Target) < FMath::Abs(Pool[Best].HeightM-Target)) Best = I;
				Sizes.Add(Pool[Best]);
				Pool.RemoveAtSwap(Best);
			}
			Pool = MoveTemp(Sizes);
		}
	}

	struct FStand
	{
		EShape Shape = Spruce;
		float Warmth = .5f, Size = 1.f, Alpine = 0.f;
	};

	FStand At(FVector2D P, double H) const
	{
		FStand S;
		if (!bVary) return S;
		// A common field for near and distant trees. Species, age and foliage
		// use different scales so their boundaries don't trace one another.
		const float Grove = FMath::PerlinNoise2D(P/163.) + .48f*FMath::PerlinNoise2D(P/49.);
		const float Age = FMath::PerlinNoise2D(P/72. + FVector2D(21,57));
		const float Tone = FMath::PerlinNoise2D(P/117. + FVector2D(31,17));
		const float Scatter = Hash01(P.X,P.Y,17.3) - .5f;
		if (LimitM > 0.)
			S.Alpine = FMath::SmoothStep(LimitM-325., LimitM+35., H + 115.*Age + 65.*Grove);
		const double BroadChance = BroadFraction * (1. - (1.-BroadFraction)*FMath::SmoothStep(60.,590.,H));
		const double Mix = FMath::Clamp(.5 + .76*Grove + .39*Scatter, .001, .999);
		if (Mix < BroadChance) S.Shape = Broad;
		else if (FMath::Clamp(.5 - .87*Tone + .44*Scatter, .001, .999) < PineFraction) S.Shape = Pine;
		S.Warmth = FMath::Clamp(.46f + .58f*Tone + .34f*Scatter +
			(S.Shape == Broad ? .21f : S.Shape == Pine ? .13f : -.18f) - .21f*S.Alpine, 0.f, 1.f);
		S.Size = FMath::Clamp(1.f + .43f*Age + .13f*Scatter, .66f, 1.18f) * (1.f-.53f*S.Alpine);
		return S;
	}
};

namespace
{
	constexpr double HillCellM = 12.;

	// Eight skyline slopes per survey point, clockwise from east. The grid is
	// quadratic, so march in metres and cache the inverse projection per axis.
	// Each lookup spans the same ground in X and Z, even near the centre.
	void BakeHorizons(const otg::FGlbMesh& G, const float* Hts, int32 Side, double Half, otg::FPicture (&Maps)[2])
	{
		constexpr int32 Radii[] = {100, 180, 300, 480, 750, 1150, 1750, 2600, 3900, 5800, 8500};
		struct FStep { int32 Minus, Plus; };
		TArray<FStep> Steps;
		Steps.Reserve(Side * UE_ARRAY_COUNT(Radii));
		for (int32 R : Radii)
			for (int32 I = 0; I < Side; ++I)
			{
				const double U = 2. * I / (Side-1) - 1.;
				auto Index = [=](double X)
				{
					const double T = FMath::Sign(X) * FMath::Sqrt(FMath::Min(1., FMath::Abs(X)));
					return FMath::RoundToInt32((1. + T) * .5 * (Side-1));
				};
				const double X = U * FMath::Abs(U);
				Steps.Add({Index(X - R/Half), Index(X + R/Half)});
			}
		for (otg::FPicture& Map : Maps)
		{
			Map.W = Map.H = Side;
			Map.Channels = 4;
			Map.Pixels.SetNumUninitialized(Side * Side * 4);
		}
		ParallelFor(Side, [&](int32 J)
		{
			for (int32 I = 0; I < Side; ++I)
			{
				const int32 K = J*Side + I;
				const FVector3f& P = G.Positions[K];
				float MaxSlope[8] = {};
				for (int32 L = 0; L < Steps.Num(); L += Side)
				{
					const FStep X = Steps[L+I], Z = Steps[L+J];
					const int32 E = X.Plus, W = X.Minus, N = Z.Minus*Side, S = Z.Plus*Side;
					const int32 Neighbours[] = {J*Side+E, S+E, S+I, S+W, J*Side+W, N+W, N+I, N+E};
					for (int32 D = 0; D < 8; ++D)
					{
						const int32 Q = Neighbours[D];
						const float Rise = Hts[Q] - Hts[K] - 6.f; // ignore survey noise and small folds
						if (Rise <= 0) continue;
						const FVector3f& B = G.Positions[Q];
						const float Run = FMath::Sqrt(FMath::Square(B.X-P.X) + FMath::Square(B.Z-P.Z));
						MaxSlope[D] = FMath::Max(MaxSlope[D], Rise / FMath::Max(80.f, Run));
					}
				}
				// Linear BGRA storage. Each pair of adjacent directions interpolates
				// in the material as the sun moves. A value of 1 represents a 2:1 slope.
				constexpr int32 Channel[] = {2, 1, 0, 3};
				for (int32 D = 0; D < 8; ++D)
					Maps[D%2].Pixels[4*K+Channel[D/2]] = uint8(FMath::RoundToInt(255.f * FMath::Min(1.f, .5f*MaxSlope[D])));
			}
		});
	}

	// Classify neighbourhoods in the original sRGB photo, before terrain
	// shading. RGB stores woodland, open vegetation and bare ground weights.
	// Alpha keeps the evidence for snow so it can be checked against height.
	otg::FPicture LandCover(const otg::FPicture& Pic)
	{
		otg::FPicture Map;
		if (Pic.W <= 0 || Pic.H <= 0 || Pic.Channels != 4 || Pic.Pixels.Num() != int64(Pic.W)*Pic.H*4) return Map;
		Map.W = FMath::Min(Pic.W, 1024);
		Map.H = FMath::Min(Pic.H, 1024);
		Map.Channels = 4;
		Map.Pixels.SetNumUninitialized(Map.W * Map.H * 4);
		ParallelFor(Map.H, [&](int32 J)
		{
			const int32 Y0 = J * Pic.H / Map.H, Y1 = (J+1) * Pic.H / Map.H;
			for (int32 I = 0; I < Map.W; ++I)
			{
				const int32 X0 = I * Pic.W / Map.W, X1 = (I+1) * Pic.W / Map.W;
				float R = 0, G = 0, B = 0, GG = 0;
				for (int32 Y = Y0; Y < Y1; ++Y)
					for (int32 X = X0; X < X1; ++X)
					{
						const uint8* P = Pic.Pixels.GetData() + 4*(Y*Pic.W + X);
						R += P[2]; G += P[1]; B += P[0]; GG += P[1]*P[1];
					}
				const float Scale = 1.f / ((X1-X0)*(Y1-Y0));
				R *= Scale; G *= Scale; B *= Scale;
				// Crowns and their shadows vary more than even, sunlit grass.
				const float Contrast = FMath::Sqrt(FMath::Max(0.f, GG*Scale-G*G));
				const float Green = FMath::SmoothStep(.025f,.24f,(G-FMath::Max(R,B))/FMath::Max(G,24.f));
				const float Wood = 1.f - FMath::SmoothStep(70.f,144.f,G - 27.f*FMath::SmoothStep(5.f,22.f,Contrast));
				// Turquoise rivers can have much more green than blue, but
				// unlike grass they also have much more blue than red.
				const float Water = FMath::SmoothStep(2.f,22.f,B-R)
					* FMath::SmoothStep(.52f,.72f,B/FMath::Max(G,1.f));
				const float Snow = FMath::SmoothStep(205.f,247.f,FMath::Min3(R,G,B))
					* (1.f-FMath::SmoothStep(5.f,36.f,R-B));
				const float Land = (1.f-Water)*(1.f-Snow)*FMath::SmoothStep(14.f,40.f,FMath::Max(G,R));
				uint8* P = Map.Pixels.GetData() + 4*(J*Map.W + I);
				P[2] = FMath::RoundToInt(255*Land*Green*Wood);
				P[1] = FMath::RoundToInt(255*Land*Green*(1.f-Wood));
				P[0] = FMath::RoundToInt(255*Land*(1.f-Green));
				P[3] = FMath::RoundToInt(255*Snow);
			}
		});
		return Map;
	}

	struct FLandLayer
	{
		UTexture2D* Tex;
		double Half;
		otg::FPicture Cover;

		const uint8* At(FVector2D Q) const
		{
			if (!Cover.W || FMath::Max(FMath::Abs(Q.X), FMath::Abs(Q.Y)) >= Half) return nullptr;
			const int32 X = FMath::Min(Cover.W-1, int32((.5 + Q.X/(2*Half))*Cover.W));
			const int32 Y = FMath::Min(Cover.H-1, int32((.5 + Q.Y/(2*Half))*Cover.H));
			return Cover.Pixels.GetData() + 4*(Y*Cover.W+X);
		}
	};

	// Estimate a snow line separately for each export. Require a band of
	// high ground with widespread cool whites, so a lone roof or pale
	// cliff cannot switch snow on across the range.
	double SummitSnow(otg::FGlbMesh& G, const float* Hts, const TArray<FLandLayer>& Photos,
		FVector2D Centre, const UOTGCourseData& Data)
	{
		constexpr int32 NumBands = 100;
		constexpr double BandM = 100.;
		struct FBand { int32 Samples = 0; double White = 0, Wood = 0; };
		FBand Bands[NumBands];
		TArray<float> Elevations;
		Elevations.Reserve(G.Positions.Num());
		for (int32 I = 0; I < G.Positions.Num(); ++I)
		{
			const FVector3f& P = G.Positions[I];
			const FVector2D Q = FVector2D(P.X,P.Z) - Centre;
			// Undo the exporter’s curvature correction (scene.js). Sample the
			// surveyed heights before the horizon rim and added rock relief.
			const double Rise = Hts[I] + Data.HeightBase + .87 * Q.SizeSquared() / (2. * 6371000.);
			Elevations.Add(float(Data.AltitudeM + Rise));
			if (Rise < 500.) continue;
			for (const FLandLayer& Photo : Photos)
				if (const uint8* Cover = Photo.At(Q))
				{
					FBand& Band = Bands[FMath::Clamp(FMath::FloorToInt(Elevations.Last()/BandM), 0, NumBands-1)];
					++Band.Samples;
					Band.White += Cover[3]/255.;
					Band.Wood += Cover[2]/255.;
					break;
				}
		}
		// A fall in forest cover over two surveyed bands above the highest
		// wooded one can mark a treeline even on a mountain without snow.
		int32 LastWood = INDEX_NONE;
		for (int32 I = 0; I < NumBands; ++I)
			if (Bands[I].Samples >= 48 && Bands[I].Wood > .12*Bands[I].Samples) LastWood = I;
		double Limit = 0.;
		if (LastWood >= 0 && LastWood+2 < NumBands && Bands[LastWood+1].Samples >= 48 && Bands[LastWood+2].Samples >= 48)
			Limit = (LastWood+2)*BandM;
		for (int32 I = 0; I < NumBands; ++I)
		{
			const FBand& Band = Bands[I];
			if (Band.Samples < 16 || Band.White < .15*Band.Samples) continue;
			const double Line = I * BandM;
			const double Start = FMath::Max(Data.AltitudeM + 400., Line-190.);
			// MeshFromGlb packs RG into UV0 and B into UV1.x. Preserve
			// shelter and shoreline exactly, and interpolate height suitability.
			G.Colors.Reserve(G.Positions.Num());
			for (int32 K = 0; K < G.Positions.Num(); ++K)
			{
				const float High = FMath::SmoothStep(Start, Line+220., double(Elevations[K]));
				G.Colors.Emplace(G.UVs[K].X, G.UVs[K].Y, High, 1.f);
			}
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Summit snow: %.0f m band, %.1f%% white over %d samples"), Line, 100.*Band.White/Band.Samples, Band.Samples);
			Limit = Limit > 0. ? FMath::Min(Limit,Line-90.) : Line-90.;
			break;
		}
		return Limit > Data.AltitudeM+375. ? Limit-Data.AltitudeM-Data.HeightBase : 0.;
	}

	// Refine only the long edges of exposed ridges. Both cells sharing an
	// edge use the same midpoint, including the boundary with coarse land.
	struct FPeakDetail
	{
		TArray<float> Exposure;
		TArray<int32> Start;

		static float Relief(FVector2D P)
		{
			// Fold the noise about its zero contours for narrow rock ribs.
			// A second, warped set cuts branching channels between them.
			const float Drift = FMath::PerlinNoise2D(P/342.);
			const FVector2D Q = P + FVector2D(83.,-57.)*Drift;
			const float Rib = FMath::Abs(FMath::PerlinNoise2D(Q/184.));
			const float Cut = FMath::Abs(FMath::PerlinNoise2D(Q/107. + FVector2D(17,39)));
			return FMath::Clamp(66.f*(.24f-Rib) + 13.f*Drift
				- 14.f*(1.f-FMath::SmoothStep(.01f,.14f,Cut)) + 3.f, -25.f, 24.f);
		}

		void Triangulate(otg::FGlbMesh& G, int32 Side)
		{
			const int32 Count = Side*Side;
			if (!Exposure.IsEmpty()) Start.Init(INDEX_NONE,Count);
			TMap<FIntPoint,int32> Shared;
			auto Mid = [&](int32 A, int32 B, float Strength)
			{
				FVector3f P = (G.Positions[A]+G.Positions[B])*.5f;
				const FVector2f UV = (G.UVs[A]+G.UVs[B])*.5f;
				P.Y += Strength*Relief(FVector2D(P.X,P.Z));
				G.UVs.Add(UV);
				if (!G.Colors.IsEmpty())
				{
					const FLinearColor C = (G.Colors[A]+G.Colors[B])*.5f;
					G.Colors.Add(C);
				}
				return G.Positions.Add(P);
			};
			for (int32 j=0; j<Side-1; ++j)
				for (int32 i=0; i<Side-1; ++i)
				{
					const int32 A=j*Side+i, B=A+1, C=A+Side, D=C+1;
					const int32 Corners[] = {A,C,D,B,A};
					int32 Ring[8], N=0;
					if (!Exposure.IsEmpty())
						for (int32 K=0; K<4; ++K)
						{
							const int32 U=Corners[K], V=Corners[K+1];
							Ring[N++] = U;
							const float W = (Exposure[U]+Exposure[V])*.5f;
							if (W < .10f) continue;
							const FVector3f Delta = G.Positions[U]-G.Positions[V];
							if (FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Z)) < 42.f) continue;
							const FIntPoint Key(FMath::Min(U,V),FMath::Max(U,V));
							int32& M = Shared.FindOrAdd(Key,INDEX_NONE);
							if (M == INDEX_NONE) M = Mid(U,V,W);
							Ring[N++] = M;
						}
					if (N <= 4)
					{
						G.Indices.Append({A,C,B,B,C,D});
						continue;
					}
					// The original B-C diagonal supplies height, snow and shelter.
					const int32 Centre = Mid(B,C,(Exposure[A]+Exposure[B]+Exposure[C]+Exposure[D])*.25f);
					Start[A] = G.Indices.Num();
					for (int32 K=0; K<N; ++K)
						G.Indices.Append({Centre,Ring[K],Ring[(K+1)%N]});
				}
			if (!Exposure.IsEmpty())
			{
				// Apply the same field to survey vertices after interpolation so
				// midpoints receive a single displacement, never a double dose.
				for (int32 K=0; K<Count; ++K)
				{
					FVector3f& P=G.Positions[K];
					if (Exposure[K]>0.f) P.Y += Exposure[K]*Relief(FVector2D(P.X,P.Z));
				}
				UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Mountain relief: %d extra vertices"), G.Positions.Num()-Count);
			}
		}

		// A crown on a refined cell must follow the drawn triangles, including
		// their slope. The original grid still locates the cell in constant time.
		void FitRoot(const otg::FGlbMesh& G, int32 A, FVector3f& Root, FVector2D& Grade) const
		{
			if (Start.IsEmpty() || Start[A] == INDEX_NONE) return;
			const int32 Begin = Start[A];
			const FVector3f& P = G.Positions[G.Indices[Begin]];
			for (int32 T=Begin; T<G.Indices.Num() && G.Indices[T]==G.Indices[Begin]; T+=3)
			{
				const FVector3f U=G.Positions[G.Indices[T+1]]-P, V=G.Positions[G.Indices[T+2]]-P;
				const FVector3f D=Root-P;
				const float Det=U.X*V.Z-U.Z*V.X;
				if (FMath::Abs(Det)<.001f) continue;
				const float X=(D.X*V.Z-D.Z*V.X)/Det, Z=(U.X*D.Z-U.Z*D.X)/Det;
				if (X<-.001f || Z<-.001f || X+Z>1.001f) continue;
				Root.Y=P.Y+X*U.Y+Z*V.Y;
				Grade=FVector2D((U.Y*V.Z-U.Z*V.Y)/Det,(U.X*V.Y-U.Y*V.X)/Det);
				break;
			}
		}
	};

	// Use the original heights for both gradients. A low spot with rising ground on
	// either side gets less skylight. A planar slope has zero curvature even on
	// the export's unevenly spaced grid.
	void ShapeHills(otg::FGlbMesh& G, const float* H, int32 Side, double LandM, bool bSea, double SeaM,
		const TArray<FLandLayer>& Photos, FVector2D Centre, FPeakDetail& Peaks)
	{
		for (int32 j = 1; j < Side - 1; ++j)
			for (int32 i = 1; i < Side - 1; ++i)
			{
				const int32 K = j * Side + i;
				FVector3f& P = G.Positions[K];
				const float West = (H[K] - H[K-1]) / FMath::Max(1.f, P.X - G.Positions[K-1].X);
				const float East = (H[K+1] - H[K]) / FMath::Max(1.f, G.Positions[K+1].X - P.X);
				const float North = (H[K] - H[K-Side]) / FMath::Max(1.f, P.Z - G.Positions[K-Side].Z);
				const float South = (H[K+Side] - H[K]) / FMath::Max(1.f, G.Positions[K+Side].Z - P.Z);
				const float Slope = 0.5f * FMath::Sqrt(FMath::Square(East + West) + FMath::Square(North + South));
				const float Shelter = FMath::Clamp((East - West + South - North) * 1.6f, 0.f, 1.f);
				const double Outside = FMath::Max(FMath::Abs(P.X - LandM * .5), FMath::Abs(P.Z - LandM * .5)) - LandM * .5;
				const double Dry = bSea ? FMath::SmoothStep(2.0, 22.0, H[K] - SeaM) : 1.0;
				G.UVs[K] = FVector2f(Shelter, Dry);
				if (!Peaks.Exposure.IsEmpty() && Outside>100. && H[K]>240.f && Dry>0.)
				{
					const FVector2D Q = FVector2D(P.X,P.Z)-Centre;
					const double Distance = Q.Size();
					// A crest can have a level tangent and two steep flanks.
					const float Crest = FMath::Max(West-East,North-South);
					const float Grade = FMath::Max(Slope,.95f*Crest);
					const double W = Dry*FMath::SmoothStep(100.,600.,Outside)
						* FMath::SmoothStep(240.f,710.f,H[K]) * FMath::SmoothStep(.14f,.50f,Grade)
						* (1.-FMath::SmoothStep(9000.,16500.,Distance));
					if (W>0.)
						for (const FLandLayer& Layer : Photos)
							if (const uint8* C = Layer.At(Q))
							{
								const float Bare = FMath::Max(C[0],C[3])/255.f;
								const float Open = 1.f-FMath::SmoothStep(28.f,164.f,float(C[2]));
								Peaks.Exposure[K] = W*Open*(.24f+.76f*Bare);
								break;
							}
				}
				// Leave the whole course and shore alone. Break up steep faces
				// with two scales of ridges, at most a few metres off the survey.
				const double Weight = Dry * FMath::SmoothStep(80.0, 600.0, Outside) * FMath::SmoothStep(.055f, .55f, Slope);
				if (Weight <= 0) continue;
				const FVector2D Q(P.X, P.Z);
				const double Ridge = 0.23 - FMath::Abs(FMath::PerlinNoise2D(Q / 410.0));
				const double Spur = FMath::PerlinNoise2D(Q / 155.0);
				// Cut irregular gullies into bare, steep faces only. Preserve
				// the gentler skyline in meadows and woodland.
				double Relief = FMath::Clamp(15.0 * Ridge + 5.0 * Spur, -9.0, 9.0);
				for (const FLandLayer& Layer : Photos)
					if (const uint8* Cover = Layer.At(Q-Centre))
					{
						const double Cliff = (Cover[0]/255.) * FMath::SmoothStep(.36f,.91f,Slope);
						const double Rib = .21 - FMath::Abs(FMath::PerlinNoise2D(Q/240. + FVector2D(Spur, Ridge)*.52));
						Relief += Cliff * FMath::Clamp(59.*Rib + 13.*Spur, -19., 15.);
						break;
					}
				P.Y += float(Weight * Relief);
			}
	}

	// Broad, irregular clearings with a broken edge and scattered saplings.
	// Use world metres so a different terrain grid doesn't rearrange the woods.
	float StandCover(const FVector2D& P)
	{
		const FVector2D Warp(FMath::PerlinNoise2D(P / 185.), FMath::PerlinNoise2D(P / 172. + FVector2D(31, 72)));
		const float Cover = FMath::PerlinNoise2D((P + Warp * 100.) / 320.)
			+ .51f * FMath::PerlinNoise2D(P / 108.) + .20f * FMath::PerlinNoise2D(P / 37.);
		return FMath::SmoothStep(-.31f, .025f, Cover);
	}

	void CrownStrip(otg::FGlbMesh& Woods, int32 Index, const FVector3f& Root, const FVector2D& Grade,
		const FVector3f& LightNormal, float Height, const FVector2D& Span, float Seed, float Foliage)
	{
		const int32 Start = Index * 4;
		if (Start == Woods.Positions.Num())
		{
			Woods.Positions.AddUninitialized(4);
			Woods.Normals.AddUninitialized(4);
			Woods.Colors.AddUninitialized(4);
			Woods.Indices.Append({Start, Start+1, Start+2, Start+1, Start+3, Start+2});
		}
		const FVector3f End(Span.X, FVector2D::DotProduct(Span, Grade), Span.Y);
		const FVector3f Top(0, Height, 0), Foot(0, -Height * .42f, 0);
		for (int32 K = 0; K < 4; ++K)
		{
			Woods.Positions[Start+K] = Root + ((K & 1) ? End : -End) + (K < 2 ? Foot : Top);
			Woods.Normals[Start+K] = LightNormal;
			// Even UV.x identifies the patch, the following unit spans its width.
			// UV1.x carries the stand's warmth and crown type, constant across the strip.
			Woods.Colors[Start+K] = FLinearColor(Seed + (K & 1), K < 2 ? -.42f : 1.f, Foliage, 1.f);
		}
	}

	// Sample the finest available photo. The centre pixel always gates a
	// root. Neighbouring forest can fill a stand but cannot fill a road or lake.
	float ForestSupport(const FLandLayer& Photo, FVector2D Q)
	{
		const double Cell = 2.*Photo.Half/Photo.Cover.W;
		float Total = 0.f;
		for (int32 J=-1; J<=1; ++J)
			for (int32 I=-1; I<=1; ++I)
				if (const uint8* C = Photo.At(Q+FVector2D(I,J)*Cell)) Total += C[2];
		return FMath::SmoothStep(.28f,.80f,Total/(9.f*255.f));
	}

	// Project random points onto the terrain triangles. Let the patches overlap
	// freely within each stand, with fewer and shorter trees towards a clearing.
	UStaticMeshComponent* BuildWoodland(AOTGRuntimeCourse* Owner, const otg::FGlbMesh& Ground, int32 Grid,
		FVector2D Centre, double Half, const TArray<FLandLayer>& Photos, TFunctionRef<bool(double, double)> IsCourse,
		otg::FPicture& Canopy, const FOTGForestMix& Forest, const FPeakDetail& Peaks)
	{
		UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_FarWoods"));
		if (!Mat) return nullptr;
		otg::FGlbMesh Woods;
		FRandomStream Rand(61201), Trim(78523);
		auto GridCoord = [=](double D) { return (1.0 + FMath::Sign(D) * FMath::Sqrt(FMath::Abs(D) / Half)) * (Grid * .5); };
		constexpr double Inner = 350., ScaleM = 1900.;
		const double Reach = FMath::Min3(Half-60., Photos.Last().Half-60., 9600.);
		if (Reach <= Inner) return nullptr;
		// Sample more densely near the course. Uniform angle and log(r²+s²)
		// give a density proportional to 1/(r²+s²), without visible rings.
		const double Base = Inner*Inner + ScaleM*ScaleM;
		const double Range = FMath::Loge((Reach*Reach + ScaleM*ScaleM)/Base);
		constexpr int32 MaxCards = 112000;
		int32 Seen = 0;
		const int32 Attempts = FMath::RoundToInt(UE_PI * FMath::Square(ScaleM/8.) * Range);
		for (int32 Trial = 0; Trial < Attempts; ++Trial)
		{
			const double D = FMath::Sqrt(Base*FMath::Exp(Range*Rand.FRand()) - ScaleM*ScaleM);
			const double Angle = Rand.FRand()*2.*UE_PI;
			const FVector2D Q = FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*D;
			const FLandLayer* Photo = nullptr;
			const uint8* Cover = nullptr;
			for (const FLandLayer& Layer : Photos)
				if ((Cover = Layer.At(Q)) != nullptr) { Photo = &Layer; break; }
			if (!Photo || Cover[2] < 62) continue;
			const FVector2D At = Centre + Q;
			if (IsCourse(At.X, At.Y)) continue;
			const double U = GridCoord(Q.X), V = GridCoord(Q.Y);
			const int32 A = int32(V) * (Grid + 1) + int32(U), B = A + 1, C = A + Grid + 1;
			const float Fx = float(U - int32(U)), Fz = float(V - int32(V));
			const bool First = Fx + Fz <= 1;
			const int32 Corner = First ? A : C + 1;
			const FVector3f& P = Ground.Positions[Corner];
			const FVector3f Dx = Ground.Positions[First ? B : C] - P, Dz = Ground.Positions[First ? C : B] - P;
			const float Wx = First ? Fx : 1-Fx, Wz = First ? Fz : 1-Fz;
			FVector3f Root = P + Dx * Wx + Dz * Wz;
			if (Ground.UVs[Corner].Y < .95f || FMath::Abs(Dx.X) < .01f || FMath::Abs(Dz.Z) < .01f) continue;
			FVector2D Grade(Dx.Y / Dx.X, Dz.Y / Dz.Z);
			Peaks.FitRoot(Ground,A,Root,Grade);
			const double Slope = Grade.Size();
			if (Slope > 1.26) continue;
			const float Support = ForestSupport(*Photo,Q);
			const float Evidence = FMath::SmoothStep(61.f,202.f,float(Cover[2]));
			// Level valley floors can be thick forest. Use the procedural
			// clearings and slope preference mainly where the photo is mixed.
			const float Dense = Support*Evidence;
			const float Stand = FMath::Lerp(StandCover(At),1.f,.87f*Dense);
			const double Terrain = FMath::Lerp(FMath::SmoothStep(.015,.17,Slope),1.,double(Dense));
			const double Density = Terrain * Stand * Evidence * (1.-FMath::SmoothStep(.72,1.26,Slope))
				* (1.-FMath::SmoothStep(Reach*.77,Reach,D));
			if (Rand.FRand() >= Density) continue;
			// Follow the interpolated light on the actual hillside. Upward-facing
			// cards caught full sun even on the shaded side of a ridge.
			const FVector3f LightNormal = (Ground.Normals[Corner] * (1 - Wx - Wz)
				+ Ground.Normals[First ? B : C] * Wx + Ground.Normals[First ? C : B] * Wz).GetSafeNormal();
			const auto Grove = Forest.At(At,Root.Y);
			if (Grove.Alpine > 0 && Hash01(At.X,At.Y,74.) < Grove.Alpine) continue;
			const float Height = Rand.FRandRange(13.f, 22.f) * (.57f + .43f * Stand) * Grove.Size;
			// Distant strips carry more crowns. Keep them short at the edge
			// of a stand and when their ends would cross open ground.
			const double Spread = 1. + 1.9*FMath::SmoothStep(1800.,7600.,D);
			const float Foliage = Forest.bVary ? (Grove.Shape == FOTGForestMix::Broad ? -1.f : 1.f) * (1.f+Grove.Warmth) : 0.f;
			auto Card = [&](const FVector2D& Axis)
			{
				const float Seed = 2.f * Rand.RandRange(0, 990);
				// Reservoir sampling keeps the batch bounded without cutting
				// off the south side of a densely forested course.
				const int32 Index = ++Seen <= MaxCards ? Seen - 1 : Trim.RandRange(0, Seen - 1);
				if (Index >= MaxCards) return;
				double Radius = FMath::Min(22.f, Height * Rand.FRandRange(.76f, 1.18f)) * Spread;
				for (double Sign : {-1.,1.})
					for (double T : {.5,1.})
					{
						const uint8* Edge = Photo->At(Q+Axis*(Radius*Sign*T));
						if (!Edge || Edge[2]<62) { Radius *= T*.88; break; }
					}
				const FVector2D Span = Axis * Radius;
				CrownStrip(Woods, Index, Root, Grade, LightNormal, Height, Span, Seed, Foliage);
			};
			const FVector2D Facing = (Q / D).GetRotated(Rand.FRandRange(-63.f, 63.f));
			Card(FVector2D(-Facing.Y, Facing.X));
			if (D < 1200) Card(Facing);
		}
		if (!Woods.Positions.Num()) return nullptr;
		// Paint a soft footprint beneath the retained patches. Their accumulated
		// cover darkens the forest floor, leaving real gaps and clearings open.
		constexpr int32 Resolution = 1024;
		constexpr double TexelsPerMetre = Resolution / 12000.;
		Canopy.W = Canopy.H = Resolution;
		Canopy.Channels = 1;
		Canopy.Pixels.SetNumZeroed(Resolution * Resolution);
		int32 Beyond = 0;
		for (int32 I = 0; I < Woods.Positions.Num(); I += 4)
		{
			const FVector3f Mid = (Woods.Positions[I] + Woods.Positions[I+1]) * .5f;
			const FVector2D Offset = FVector2D(Mid.X,Mid.Z)-Centre;
			if (Offset.SizeSquared() > 5100.*5100.) ++Beyond;
			const FVector2D Texel = Offset * TexelsPerMetre + FVector2D(1, 1) * ((Resolution - 1) * .5);
			const int32 X = FMath::RoundToInt(Texel.X), Y = FMath::RoundToInt(Texel.Y);
			if (X < 2 || Y < 2 || X >= Resolution - 2 || Y >= Resolution - 2) continue;
			for (int32 J = Y - 2; J <= Y + 2; ++J)
				for (int32 K = X - 2; K <= X + 2; ++K)
				{
					const double R2 = FMath::Square(K - Texel.X) + FMath::Square(J - Texel.Y);
					const int32 Shade = FMath::RoundToInt(175. * FMath::Square(FMath::Max(0., 1. - R2 * .20)));
					uint8& Pixel = Canopy.Pixels[J * Resolution + K];
					Pixel = uint8(FMath::Min(255, int32(Pixel) + Shade));
				}
		}
		UStaticMeshComponent* Comp = MeshFromGlb(Owner, Woods, Owner->CourseData()->LevelOrigin, 0, true, Mat);
		Comp->SetCastShadow(false);
		Comp->bUseAsOccluder = false;
		UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Distant woodland: %d groups of crowns, %d beyond 5.1 km"), Woods.Positions.Num()/4, Beyond);
		return Comp;
	}
}

// The detailed mesh extends several tiles beyond the playing boundary. Read
// the finer aerial photo while it is available, keeping just promising sites.
void FOTGCourseFarLand::PlanHills(const otg::FPicture& Photo)
{
	HillSites.Reset();
	RockCells.Reset();
	const UOTGCourseData* D = Course->Data;
	const double LandM = Course->LandCm * .01;
	if (!CVarFarDetail.GetValueOnGameThread() || otg::prefs::Cartoon() || !D || otg::range::IsRange(D)
		|| LandM < 64 || Photo.W < 16 || Photo.H < 16 || Photo.Channels != 4
		|| D->SurfaceRes <= 0 || D->Surfaces.IsEmpty() || D->Surfaces.Num() != int64(D->SurfaceW) * D->SurfaceH
		|| !FPaths::FileExists(FPaths::Combine(D->ExportDir, TEXT("farland.json")))) return;

	// Block an entire cell if any of its samples are playable, including rough,
	// or a path, bunker or water. Two extra cells protect the full canopy.
	constexpr double CellM = HillCellM;
	const int32 Side = FMath::CeilToInt(LandM / CellM);
	TBitArray<> Blocked(false, Side * Side);
	for (int32 J = 0; J < D->SurfaceH; ++J)
	{
		const int32 Y = FMath::FloorToInt((D->HeightZ1 - D->SurfaceMaxZ + (J + .5) * D->SurfaceRes) / CellM);
		if (Y < 0 || Y >= Side) continue;
		for (int32 I = 0; I < D->SurfaceW; ++I)
		{
			const otg::Surface S = otg::Surface(D->Surfaces[J * D->SurfaceW + I]);
			if (S == otg::Surface::None || S == otg::Surface::Oob) continue;
			const int32 X = FMath::FloorToInt((D->SurfaceMinX - D->HeightX0 + (I + .5) * D->SurfaceRes) / CellM);
			if (X >= 0 && X < Side) Blocked[Y * Side + X] = true;
		}
	}
	auto Clear = [&](int32 X, int32 Y)
	{
		for (int32 J = Y-2; J <= Y+2; ++J)
			for (int32 I = X-2; I <= X+2; ++I)
				if (Blocked[J * Side + I]) return false;
		return true;
	};
	auto Grade = [&](double X, double Z)
	{
		const double U = D->HeightX0 + X, V = D->HeightZ1 - Z;
		const double DX = D->GroundAt(U+12, V) - D->GroundAt(U-12, V);
		const double DZ = D->GroundAt(U, V+12) - D->GroundAt(U, V-12);
		return FMath::Sqrt(DX*DX + DZ*DZ) / 24.;
	};
	// Use the same buffer for ledges and trees. Assess whole slopes here,
	// then resolve individual outcrops once the ground tiles are drawn.
	for (int32 J = 2; J < Side-2; ++J)
		for (int32 I = 2; I < Side-2; ++I)
			if (Clear(I, J) && Grade((I+.5)*CellM, (J+.5)*CellM) > .42)
				RockCells.Emplace(I, J);
	FRandomStream Rand(48767);
	const int32 Attempts = FMath::Min(800000, FMath::RoundToInt(FMath::Square(LandM / 5.4)));
	for (int32 Trial = 0; Trial < Attempts; ++Trial)
	{
		const double X = Rand.FRand() * LandM;
		const double Z = Rand.FRand() * LandM;
		const int32 I = int32(X / CellM), J = int32(Z / CellM);
		if (I < 2 || J < 2 || I >= Side-2 || J >= Side-2 || !Clear(I, J)) continue;

		// Broad slopes, not a single raised bank. The final roots are fitted
		// later, once the actual ground tiles and their heights are ready.
		const double Slope = Grade(X, Z);
		if (Slope < .12 || Slope > 1.65) continue;
		// Bright green vegetation can be almost white in the coarser photo.
		// Sample a neighbourhood to reject isolated colour and blue water.
		double Green = 0;
		for (double Oz : {-5., 0., 5.})
			for (double Ox : {-5., 0., 5.})
			{
				const int32 A = int32((X + Ox) * Photo.W / LandM), B = int32((Z + Oz) * Photo.H / LandM);
				const uint8* Pixel = &Photo.Pixels[(B * Photo.W + A) * 4];
				const double G = Pixel[1];
				Green += FMath::SmoothStep(5., 21., G - Pixel[2]) * FMath::SmoothStep(-10., 6., G - Pixel[0])
					* (1. - FMath::SmoothStep(180., 235., G));
			}
		const float Cover = StandCover(FVector2D(X, Z)) * FMath::SmoothStep(.12, .60, Green / 9.);
		const double Density = Cover * FMath::SmoothStep(.12, .33, Slope) * (1. - FMath::SmoothStep(1.2, 1.65, Slope));
		if (Rand.FRand() < Density) HillSites.Add(FVector3f(X, Z, Cover));
	}
}

// Rock is a second, broken surface that emerges through the turf. Its edge
// sinks back into the hillside so the original ground and ball heights stay intact.
void FOTGCourseFarLand::BuildHillRock()
{
	RockCells.RemoveAll([&](const FIntPoint& Cell)
	{
		return !Course->Ground.GroundDrawnAt((Cell.X+.5)*HillCellM*100., (Cell.Y+.5)*HillCellM*100.);
	});
	if (RockCells.IsEmpty()) return;
	UMaterialInterface* Stone = Load<UMaterialInterface>(TEXT("M_HillRock"));
	const bool bHillMaterial = Stone != nullptr;
	if (!Stone) Stone = Load<UMaterialInterface>(TEXT("M_Boulder"));
	if (!Stone) return;

	// Keep roughly the same geometry budget on unusually mountainous courses.
	const int32 Div = FMath::Clamp(FMath::FloorToInt(FMath::Sqrt(220000. / RockCells.Num())), 1, 10);
	const double Step = HillCellM / Div;
	auto At = [Step](FIntPoint K)
	{
		// Offset the lattice to break up straight edges in the fractures.
		return Step * FVector2D(K.X + .25 + .5*Hash01(K.X,K.Y,3.7), K.Y + .25 + .5*Hash01(K.X,K.Y,7.1));
	};
	auto Height = [&](FVector2D P) { return Course->Ground.GroundAt(P.X*100., P.Y*100.) * .01; };
	otg::FGlbMesh G;
	TMap<FIntPoint,int32> Vertices;
	TSet<FIntPoint> Quads;
	auto Add = [&](FIntPoint K, FVector2D P, double H, double Light, double Soil)
	{
		const int32 Index = G.Positions.Emplace(P.X, H, P.Y);
		G.UVs.Emplace(Light, Soil); // M_HillRock reads cavity light and the soil blend
		Vertices.Add(K, Index);
		return Index;
	};
	auto Surface = [&](FIntPoint K, FVector2D P, double H, double Light, double Soil)
	{
		Add(K, P, H, Light, Soil);
		for (int32 Y : {-1,0})
			for (int32 X : {-1,0}) Quads.Add(K + FIntPoint(X,Y));
	};
	for (FIntPoint Cell : RockCells)
		for (int32 J = 0; J < Div; ++J)
			for (int32 I = 0; I < Div; ++I)
			{
				const FIntPoint K = Cell * Div + FIntPoint(I,J);
				const FVector2D P = At(K);
				if (!Course->Ground.GroundDrawnAt(P.X*100., P.Y*100.)) continue;
				const double H = Height(P);
				if (Course->Water.bSea && H < Course->Water.SeaLevelM + 4.) continue;
				const FVector2D DX(7.,0.), DZ(0.,7.);
				const double Grade = FVector2D(Height(P+DX)-Height(P-DX), Height(P+DZ)-Height(P-DZ)).Size()/14.;
				if (Grade < .48) continue;
				const double Open = 1. - StandCover(P);
				const double Fold = FMath::PerlinNoise2D(P / 39.);
				const double Crack = FMath::PerlinNoise2D(P / 8.);
				// Narrow seams cut across multiple beds. The deepest open
				// onto the turf and the shallower ones shade the exposed stone.
				const double Joint = 1. - FMath::SmoothStep(.015, .16,
					FMath::Abs(FMath::PerlinNoise2D(P / 21.) + .20*Crack));
				const double Exposure = FMath::SmoothStep(.48, 1.21, Grade) * (.30 + .62*Open)
					+ .81*Fold + .47*Crack - .30*Joint;
				if (Exposure < .25) continue;

				// Tilt the beds across the hill. A steep rise followed by a gradual
				// fall gives a chipped vertical lip and a flatter mossy shelf.
				const double Bed = (H + .15*P.X - .08*P.Y + 5.*Fold + 1.3*Crack) / 9.;
				const double Phase = Bed - FMath::FloorToDouble(Bed);
				const double Lip = FMath::SmoothStep(.04,.22,Phase) - Phase - .32;
				const double Chip = Hash01(K.X,K.Y,9.3) - .5;
				const double Lift = 4.2*(Exposure-.57) + 2.85*Lip + 1.36*Chip;
				if (Lift <= 0.) continue;
				Surface(K, P, H + FMath::Min(4.1,Lift), FMath::Clamp(.63+1.6*Lip+.75*Chip-.65*Joint,0.,1.), 0.);
			}
	if (Quads.IsEmpty()) return;
	// Collect loose earth in pockets just downslope of exposed rock. Work
	// from the stone vertices only so soil can't propagate across the hill.
	int32 SoilCount = 0;
	if (bHillMaterial && Step <= 5.)
	{
		TSet<FIntPoint> Soil;
		const int32 Reach = FMath::CeilToInt(5. / Step);
		for (const auto& V : Vertices)
		{
			const FVector2D Root = At(V.Key);
			const double Ground = Height(Root);
			for (int32 J = -Reach; J <= Reach; ++J)
				for (int32 I = -Reach; I <= Reach; ++I)
				{
					const FIntPoint K = V.Key + FIntPoint(I,J);
					if (Vertices.Contains(K) || Soil.Contains(K)) continue;
					const FVector2D P = At(K);
					const double Distance = (P-Root).Size();
					if (Distance > 5. || !Course->Ground.GroundDrawnAt(P.X*100., P.Y*100.)) continue;
					const double H = Height(P);
					if (H >= Ground || (Course->Water.bSea && H < Course->Water.SeaLevelM + 4.)) continue;
					const double Deposit = FMath::PerlinNoise2D(P / 14.) + .36*FMath::PerlinNoise2D(P / 4.5);
					if (Deposit > .085*Distance - .13) Soil.Add(K);
				}
		}
		SoilCount = Soil.Num();
		for (FIntPoint K : Soil)
		{
			const FVector2D P = At(K);
			Surface(K, P, Height(P) + .16 + .21*Hash01(K.X,K.Y,5.2), .42, 1.);
		}
	}
	// Share vertices across planning cells. Missing neighbours form the
	// buried rim, including around small pockets of grass within an outcrop.
	auto Vertex = [&](FIntPoint K)
	{
		if (const int32* Index = Vertices.Find(K)) return *Index;
		const FVector2D P = At(K);
		return Add(K, P, Height(P) - Step, 0., .35);
	};
	for (FIntPoint K : Quads)
	{
		const int32 A = Vertex(K), B = Vertex(K+FIntPoint(1,0));
		const int32 C = Vertex(K+FIntPoint(0,1)), D = Vertex(K+FIntPoint(1,1));
		if ((G.Positions[A]-G.Positions[D]).SizeSquared() < (G.Positions[B]-G.Positions[C]).SizeSquared())
			G.Indices.Append({A,C,D, A,D,B});
		else G.Indices.Append({A,C,B, B,C,D});
	}
	G.Normals.SetNumZeroed(G.Positions.Num());
	for (int32 I = 0; I < G.Indices.Num(); I += 3)
	{
		const int32 A = G.Indices[I], B = G.Indices[I+1], C = G.Indices[I+2];
		const FVector3f N = FVector3f::CrossProduct(G.Positions[B]-G.Positions[A], G.Positions[C]-G.Positions[A]);
		G.Normals[A] += N; G.Normals[B] += N; G.Normals[C] += N;
	}
	for (FVector3f& N : G.Normals) N.Normalize();
	Course->Parts.Add(MeshFromGlb(Course, G, Course->Data->LevelOrigin, 0, false, Stone));
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Hillside rock: %d triangles across %d steep cells, %d soil samples"),
		G.Indices.Num()/3, RockCells.Num(), SoilCount);
}

// Keep the scenery out of the editable woods mask (also used for ball obstacles).
// MakeWoods rebuilds the second layer whenever the designer moves a tree.
void FOTGCourseFarLand::UpdateForestFloor()
{
	if (!Course->GroundMat) return;
	const otg::FPicture* Hills = Course->MaskPixels.Find(TEXT("HillFloor"));
	if (!Hills) return;
	otg::FPicture Floor = *Hills;
	const UOTGCourseData& Data = *Course->Data;
	const double CellM = Course->LandCm / (100. * Floor.W);
	if (const otg::FPicture* Woods = Course->MaskPixels.Find(TEXT("woods")))
		if (Woods->W == Floor.W && Woods->H == Floor.H && Data.SurfaceRes > 0)
			for (int32 I = 0; I < Floor.Pixels.Num(); ++I)
			{
				if (Woods->Pixels[I] <= Floor.Pixels[I]) continue;
				// The visual rough layer also covers unmaintained countryside.
				// Use the actual lie map to keep all playable rough intact.
				const double X = Data.HeightX0 + (I % Floor.W + .5)*CellM;
				const double Z = Data.HeightZ1 - (I / Floor.W + .5)*CellM;
				const otg::Surface Lie = otg::Surface(Data.SurfaceCodeAt(X, Z));
				if (Lie == otg::Surface::None || Lie == otg::Surface::Oob) Floor.Pixels[I] = Woods->Pixels[I];
			}
	if (UTexture2D* Map = otg::MakeTexture(Floor, otg::ETexKind::Mask, Course))
	{
		Course->Textures.Add(TEXT("ForestFloor"), Map);
		Course->GroundMat->SetTextureParameterValue(TEXT("ForestFloor"), Map);
	}
}

void FOTGCourseFarLand::BuildHillWoods(const FOTGForestMix& Forest)
{
	const bool bFloor = CVarUndergrowth.GetValueOnGameThread() != 0;
	otg::FPicture* Floor = nullptr;
	if (bFloor)
	{
		// Same dimensions and pixel centres as MakeWoods.
		Floor = &Course->MaskPixels.FindOrAdd(TEXT("HillFloor"));
		Floor->W = Floor->H = FMath::Clamp(FMath::CeilToInt32(Course->LandCm / 200.), 16, 4096);
		Floor->Channels = 1;
		Floor->Pixels.Init(0, Floor->W * Floor->H);
	}
	if (HillSites.IsEmpty()) return;
	const auto& Trees = Course->Trees;
	const otg::FPicture* Existing = Course->MaskPixels.Find(TEXT("woods"));
	const double LandM = Course->LandCm / 100.;
	struct FBatch { TArray<FTransform> Xfs; TArray<float> Tints; };
	TMap<UStaticMesh*, FBatch> Instances;
	int32 Shapes[FOTGForestMix::NumShapes] = {};
	int32 Tinted = 0;
	TArray<FVector2D> Roots;
	FRandomStream Rand(31891);
	int32 Count = 0;
	// Sites are in random order, so the cap doesn't favour one end of the course.
	for (const FVector3f& Site : HillSites)
	{
		const double X = Site.X, Z = Site.Y;
		if (!Course->Ground.GroundDrawnAt(X * 100., Z * 100.)) continue;
		if (Existing && Existing->W)
		{
			const int32 I = int32(Z / LandM * Existing->H) * Existing->W + int32(X / LandM * Existing->W);
			if (Existing->Pixels.IsValidIndex(I) && Existing->Pixels[I] > 90) continue;
		}
		const double H = Course->Ground.GroundAt(X * 100., Z * 100.) * .01;
		if (Course->Water.bSea && H < Course->Water.SeaLevelM + 3.) continue;
		const auto Grove = Forest.At(FVector2D(X,Z),H);
		if (Grove.Alpine > 0 && Hash01(X,Z,74.) < Grove.Alpine) continue;
		int32 Shape = Grove.Shape;
		for (int32 K = 0; K < FOTGForestMix::NumShapes && Forest.Models[Shape].IsEmpty(); ++K)
			Shape = (Shape + 1) % FOTGForestMix::NumShapes;
		const auto& Pool = Forest.Models[Shape];
		if (Pool.IsEmpty()) return;
		++Shapes[Shape];
		const int32 Pick = Rand.RandRange(0,Pool.Num()-1);
		const double Height = Rand.FRandRange(13.f, 22.f) * (.58 + .42 * Site.Z) * Grove.Size;
		// Favour a model with a natural height close to this one, with some
		// overlap so an age group doesn't become a row of identical silhouettes.
		int32 Best = Pick;
		if (Forest.bVary)
			for (int32 K = 0; K < Pool.Num(); ++K)
				if (FMath::Abs(Pool[K].HeightM-Height)+3. < FMath::Abs(Pool[Best].HeightM-Height)) Best = K;
		const auto& Model = Pool[Best];
		const double Scale = FMath::Clamp(Height / FMath::Max(.01,Model.HeightM), Forest.bVary ? .32 : .55, 1.55);
		const double Width = Forest.bVary ? Scale * (.83 + .31*Hash01(X,Z,12.)) : Scale;
		const FVector Base = Course->Data->LevelOrigin + FVector(X, Z, H - .35) * 100.;
		FBatch& Batch = Instances.FindOrAdd(Model.Mesh);
		Batch.Xfs.Emplace(FRotator(0., Rand.FRand() * 360., 0.), Base, FVector(Width,Width,Scale));
		if (Model.bTint)
		{
			// M_TreeLeaves reads RGB multipliers minus one. Slot 3 remains
			// reserved for fading; bark and the original course are untouched.
			const float T = Grove.Warmth;
			const float Light = .89f + .20f*Hash01(X,Z,82.);
			Batch.Tints.Append({(.62f+.58f*T)*Light-1.f, (.83f+.29f*T)*Light-1.f, (1.16f-.38f*T)*Light-1.f, 0.f});
			++Tinted;
		}
		if (Floor)
		{
			Roots.Emplace(X, Z);
			// Overlapping crowns build up shade. Leave the fringes thin so
			// grass shows through around individual trees and in clearings.
			const double Px = LandM / Floor->W;
			const double Radius = FMath::Clamp((Forest.bVary ? Width*Model.HeightM : Height) * .37, Forest.bVary ? 2.5 : 4., 8.);
			const int32 Reach = FMath::CeilToInt32(Radius / Px);
			const int32 U = int32(X / Px), V = int32(Z / Px);
			for (int32 J = FMath::Max(0,V-Reach); J <= FMath::Min(Floor->H-1,V+Reach); ++J)
				for (int32 I = FMath::Max(0,U-Reach); I <= FMath::Min(Floor->W-1,U+Reach); ++I)
				{
					const double D2 = FMath::Square((I+.5)*Px-X) + FMath::Square((J+.5)*Px-Z);
					const double W = 1. - FMath::SmoothStep(.015, 1., D2 / (Radius*Radius));
					uint8& A = Floor->Pixels[J*Floor->W+I];
					A += uint8((255-A)*W*.83);
				}
		}
		if (++Count >= 18000) break;
	}
	// Separate components keep scenery out of the tree editor and ball simulation.
	for (const auto& Group : Instances)
	{
		const UHierarchicalInstancedStaticMeshComponent* Source = Trees.MeshComps.FindRef(Group.Key);
		UHierarchicalInstancedStaticMeshComponent* Set = Course->Instances(Group.Key, Group.Value.Xfs, TreeCull[0], TreeCull[1], 4);
		for (int32 I = 0; I < Source->GetNumMaterials(); ++I) Set->SetMaterial(I, Source->GetMaterial(I));
		if (!Group.Value.Tints.IsEmpty())
		{
			for (int32 I = 0; I < Group.Value.Xfs.Num(); ++I)
				Set->SetCustomData(I,MakeArrayView(Group.Value.Tints.GetData()+4*I,4),false);
			Set->MarkRenderStateDirty();
		}
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Nearby hillside woodland: %d trees from %d models"), Count, Instances.Num());
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Hillside forms: %d spruce, %d pine, %d broadleaf, %d leaf tints"), Shapes[0], Shapes[1], Shapes[2], Tinted);
	if (Roots.IsEmpty()) return;

	// Only off-course roots from PlanHills can grow scenery. Separate seed
	// keeps the tree positions unchanged if the understory budget changes.
	TArray<UStaticMesh*> Shrubs, Stones;
	if (const otgkite::FPlant* Plants = otgkite::Plant(TEXT("gv_shrubs")))
		for (const TCHAR* Path : Plants->Meshes)
			if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, Path)) Shrubs.Add(Model);
	for (int32 K = 0; K < 3; ++K)
		if (UStaticMesh* Model = Find<UStaticMesh>(FString::Printf(TEXT("SM_Boulder_%d"), K))) Stones.Add(Model);
	TMap<UStaticMesh*, TArray<FTransform>> Groups;
	FRandomStream Scatter(12391);
	int32 BushCount = 0, StoneCount = 0;
	for (const FVector2D& Root : Roots)
	{
		const float Patch = FMath::PerlinNoise2D(Root/17.) + .45f*FMath::PerlinNoise2D(Root/5.);
		const bool bStone = Patch < -.21f;
		if (!bStone && Patch < .055f) continue;
		const auto& Pool = bStone ? Stones : Shrubs;
		if (Pool.IsEmpty()) continue;
		const double Angle = Scatter.FRand() * UE_TWO_PI;
		const FVector2D Anchor = Root + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Scatter.FRandRange(1.6f,4.5f);
		const int32 Cluster = Scatter.RandRange(2, 5);
		for (int32 I = 0; I < Cluster; ++I)
		{
			if (bStone ? StoneCount >= 6000 : BushCount >= 11500) break;
			const FVector2D P = Anchor + FVector2D(Scatter.FRandRange(-1.3f,1.3f), Scatter.FRandRange(-1.3f,1.3f));
			const FVector2D Cm = P * 100.;
			if (!Course->Ground.GroundDrawnAt(Cm.X, Cm.Y)) continue;
			const int32 U = int32(P.X / LandM * Floor->W), V = int32(P.Y / LandM * Floor->H);
			const uint8 Shade = Floor->Pixels[V*Floor->W + U];
			if (Shade < 52 || (!bStone && Shade > 228)) continue;
			const double H = Course->Ground.GroundAt(Cm.X,Cm.Y);
			if (Course->Water.bSea && H < Course->Water.SeaLevelM*100. + 260.) continue;
			UStaticMesh* Model = Pool[Scatter.RandRange(0,Pool.Num()-1)];
			const FVector Size = Model->GetBoundingBox().GetSize();
			const double Scale = bStone ? Scatter.FRandRange(12.f,52.f) / FMath::Max3(1.,Size.X,Size.Y)
				: Scatter.FRandRange(44.f,134.f) / FMath::Max(1.,Size.Z);
			const FVector Foot = Course->Data->LevelOrigin + FVector(Cm.X, Cm.Y, H - (bStone ? 3. : 8.));
			const double Aspect = bStone ? .57 + .43*Hash01(P.X,P.Y,47.) : 1.;
			Groups.FindOrAdd(Model).Emplace(FRotator(0., Scatter.FRand()*360., 0.), Foot,
				FVector(Scale, Scale * Aspect, Scale * (bStone ? .32+.39*Aspect : 1.)));
			if (bStone) ++StoneCount; else ++BushCount;
		}
	}
	// Boulder UVs carry cavity light and variation, which the ledge
	// material interprets as cavity light and the earth/moss blend.
	UMaterialInterface* Rock = Load<UMaterialInterface>(TEXT("M_HillRock"));
	for (const auto& Group : Groups)
	{
		const bool bStone = Stones.Contains(Group.Key);
		auto* Set = Course->Instances(Group.Key, Group.Value, bStone ? 6500 : 16500, bStone ? 9500 : 23000, bStone ? 0 : 4);
		if (bStone && Rock) Set->SetMaterial(0, Rock);
		Set->SetEvaluateWorldPositionOffset(false);
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Hillside understory: %d shrubs and %d stones"), BushCount, StoneCount);
}

// The land beyond the course, out to the horizon: the course is a square a couple of km across,
// and past its edge there was nothing - the sky's own blue showed below the horizon, a band of it
// over the trees. Rings round the square, out to 12 km, start at the course's edge heights (just
// under them: the ground's skirts hide the join), settle into low rolling hills and rise, 5 to
// 12 km out, into a line of hills 40 to 360 m high all round, peaks and saddles: the horizon. (Flat land out to
// 100 km left a strip of the sky's below-horizon blue; hills 20 km and more away were darkened to
// navy by that much air.) Fields and woods in patches of colour (the prop materials' vertex
// colours), the haze doing the rest.
// The real land round the course, when the export has it (farland.json, from the web version's
// distant land: lib/farland.js): its heights on a grid over a square 80 km across, the points
// closest together near the course, and its satellite photos - up to three, each sharper over less
// ground nearer the course - on it, each spot taking the sharpest that covers it (M_FarLand). The
// hills stand where they really are and look like the country round the course, not plain green.
// Under the course's own ground it sits 4 m down (the export lowered it).
bool FOTGCourseFarLand::BuildRealFarLand()
{
	const FString Dir = Course->Data->ExportDir;
	const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Dir, TEXT("farland.json")));
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (!J.IsValid() || !J->TryGetObject(Obj)) return false;
	const TSharedPtr<FJsonObject>& F = *Obj;
	const TSharedPtr<FJsonObject>* CentreObj = nullptr;
	if (!F->TryGetObjectField(TEXT("centre"), CentreObj)) return false;
	const double Cx = (*CentreObj)->GetNumberField(TEXT("x")), Cz = (*CentreObj)->GetNumberField(TEXT("z"));
	const double Half = F->GetNumberField(TEXT("halfMetres"));
	const int32 Grid = int32(F->GetNumberField(TEXT("grid")));
	TArray<uint8> Raw;
	const int32 Side = Grid + 1;
	if (Half <= 0 || Grid < 8 || !FFileHelper::LoadFileToArray(Raw, *FPaths::Combine(Dir, F->GetStringField(TEXT("heights"))))
		|| Raw.Num() != Side * Side * int32(sizeof(float)))
	{
		UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("The land round it: farland.json without its heights - made-up hills instead"));
		return false;
	}
	const float* Hts = reinterpret_cast<const float*>(Raw.GetData());
	UMaterialInterface* Base = Load<UMaterialInterface>(TEXT("M_FarLand"));
	// A previous content build still reads photo UVs straight off the mesh.
	float OldValue = 0;
	const bool bWorldUV = Base && Base->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("PhotoWidthM")), OldValue);
	const bool bDetail = bWorldUV && CVarFarDetail.GetValueOnGameThread() && !otg::prefs::Cartoon();
	const bool bWoods = bDetail && !otg::range::IsRange(Course->Data);
	// the photos, sharpest first
	TArray<FLandLayer> Photos;
	const TArray<TSharedPtr<FJsonValue>>* LayerList = nullptr;
	if (F->TryGetArrayField(TEXT("layers"), LayerList))
		for (int32 k = 0; k < LayerList->Num(); k++)
		{
			const TSharedPtr<FJsonObject> L = (*LayerList)[k]->AsObject();
			if (!L.IsValid()) continue;
			// (the nearest at full size, the wider ones smaller: they're only ever seen far off)
			if (L->GetNumberField(TEXT("halfMetres")) <= 0) continue;
			otg::FPicture Pixels;
			UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, L->GetStringField(TEXT("file"))), otg::ETexKind::Photo,
				Photos.Num() ? 2048 : 4096, Course, bDetail ? &Pixels : nullptr);
			if (!T) continue;
			Course->Textures.Add(FName(*FString::Printf(TEXT("Far%d"), Photos.Num())), T);
			Photos.Add({ T, L->GetNumberField(TEXT("halfMetres")), LandCover(Pixels) });
		}
	if (!Photos.Num() || !Base)
	{
		UE_LOG(LogOTGRuntimeCourse, Warning, TEXT("The land round it: no photos or no M_FarLand - made-up hills instead"));
		return false;
	}
	// the mesh: the export's grid (row j, column i at x = Cx + s(i / Grid) * Half, z = Cz + s(j / Grid)
	// * Half, s(f) = sign(2f-1) (2f-1)^2, z south). Legacy materials use UVs over the widest photo.
	const FLandLayer& Widest = Photos.Last();
	auto S = [](double f) { const double u = f * 2 - 1; return FMath::Sign(u) * u * u; };
	otg::FGlbMesh G;
	G.Positions.Reserve(Side * Side);
	G.UVs.Reserve(Side * Side);
	for (int32 j = 0; j < Side; j++)
		for (int32 i = 0; i < Side; i++)
		{
			const double X = Cx + S(double(i) / Grid) * Half, Z = Cz + S(double(j) / Grid) * Half;
			// (the last few km rise into a line of hills, 250 to 650 m: the land ends 40 km out, and
			// over its edge - the earth's curve taking it down - a strip of the sky's below-horizon
			// navy showed; the haze makes them distant hills)
			const double Out = FMath::Max(FMath::Abs(S(double(i) / Grid)), FMath::Abs(S(double(j) / Grid)));
			const double Rim = FMath::SmoothStep(0.82, 1.0, Out) * (250.0 + 400.0 * (0.5 + 0.5 * FMath::PerlinNoise2D(FVector2D(X, Z) / 6000.0)));
			// (the export put it 4 m under the course's whole square; where the ground's left out,
			// back up - a few cm under - so it's the ground there: PlanGroundTiles)
			const bool bInSquare = X > 0 && Z > 0 && X * 100.0 < Course->LandCm && Z * 100.0 < Course->LandCm;
			const double Up = bInSquare && !Course->Ground.GroundDrawnAt(X * 100.0, Z * 100.0) ? 3.95 : 0.0;
			double H = Hts[j * Side + i] + Rim + Up;
			// (at or just over the sea's level: the open sea's - BuildSea - so a little under it)
			if (Course->Water.bSea && H < Course->Water.SeaLevelM + 0.5 && H > Course->Water.SeaLevelM - 3) H = Course->Water.SeaLevelM - 3;
			G.Positions.Add(FVector3f(X, H, Z));   // (the export's frame: x east, y up, z south)
			G.UVs.Add(bWorldUV ? FVector2f(0, 1) : FVector2f(.5 + (X - Cx) / (2 * Widest.Half), .5 + (Z - Cz) / (2 * Widest.Half)));
		}
	FPeakDetail PeakDetail;
	if (bWoods && CVarPeakDetail.GetValueOnGameThread()) PeakDetail.Exposure.SetNumZeroed(Side*Side);
	if (bDetail) ShapeHills(G, Hts, Side, Course->LandCm / 100., Course->Water.bSea, Course->Water.SeaLevelM,
		Photos, FVector2D(Cx, Cz), PeakDetail);
	const double TreeLimit = bWoods ? SummitSnow(G, Hts, Photos, FVector2D(Cx, Cz), *Course->Data) : 0.;
	G.Indices.Reserve(Grid * Grid * 6);
	PeakDetail.Triangulate(G,Side);
	if (bWoods)
	{
		// The sky is in level space. Ignore the artificial rim and distant
		// ranges. Leave room for wisps below the main cloud deck.
		const double Reach = FMath::Min(12000., .8*Half);
		double Peak = 0.;
		for (const FVector3f& P : G.Positions)
			if (FMath::Square(P.X-Cx)+FMath::Square(P.Z-Cz) < Reach*Reach)
				Peak = FMath::Max(Peak,double(P.Y));
		if (Peak+Course->Data->HeightBase > 400.)
			Course->MountainCloudKm = FMath::Clamp((Peak+Course->Data->LevelOrigin.Z*.01+225.)*.001,0.,5.);
	}
	G.Normals.SetNumZeroed(G.Positions.Num());
	for (int32 t = 0; t + 2 < G.Indices.Num(); t += 3)
	{
		const FVector3f& Pa = G.Positions[G.Indices[t]];
		FVector3f Nn = FVector3f::CrossProduct(G.Positions[G.Indices[t + 1]] - Pa, G.Positions[G.Indices[t + 2]] - Pa);
		if (Nn.Y < 0) Nn = -Nn;
		for (int32 k = 0; k < 3; k++) G.Normals[G.Indices[t + k]] += Nn;
	}
	for (FVector3f& Nn : G.Normals) Nn = Nn.GetSafeNormal();
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Course);
	UTexture2D* Horizons[2] = {};
	if (bWoods && Base->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("HorizonScale")), OldValue))
	{
		otg::FPicture Maps[2];
		BakeHorizons(G, Hts, Side, Half, Maps);
		for (int32 K = 0; K < 2; ++K)
			Horizons[K] = otg::MakeTexture(Maps[K], otg::ETexKind::Data, Course);
	}
	const FVector Centre = Course->Data->LevelOrigin / 100.0 + FVector(Cx, Cz, 0);
	auto SetHorizons = [&](UMaterialInstanceDynamic* Mat)
	{
		if (!Horizons[0] || !Horizons[1]) return;
		Mat->SetTextureParameterValue(TEXT("HorizonAxes"), Horizons[0]);
		Mat->SetTextureParameterValue(TEXT("HorizonDiagonals"), Horizons[1]);
		Mat->SetVectorParameterValue(TEXT("TerrainOriginM"), FLinearColor(Centre.X, Centre.Y, Centre.Z));
		Mat->SetScalarParameterValue(TEXT("HorizonScale"), float(Grid) / Side / FMath::Sqrt(Half));
	};
	SetHorizons(M);
	otg::FPicture Canopy;
	if (bWoods)
	{
		auto IsCourse = [&](double X, double Z)
		{
			for (double Dx : {-24., 24.})
				for (double Dz : {-24., 24.})
				{
					const double U = (X + Dx) * 100, V = (Z + Dz) * 100;
					if (U >= 0 && V >= 0 && U < Course->LandCm && V < Course->LandCm && Course->Ground.GroundDrawnAt(U, V)) return true;
				}
			return false;
		};
		FOTGForestMix Forest(Course->Trees);
		Forest.LimitM = TreeLimit;
		if (Forest.bVary)
			M->SetVectorParameterValue(TEXT("ForestMix"), FLinearColor(1.f, Forest.BroadFraction,
				TreeLimit > 0. ? Centre.Z+TreeLimit : 0.));
		if (Forest.bVary && TreeLimit > 0.)
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Estimated treeline: %.0f m above sea level"), TreeLimit + Course->Data->HeightBase + Course->Data->AltitudeM);
		if (UStaticMeshComponent* Trees = BuildWoodland(Course, G, Grid, FVector2D(Cx, Cz), Half, Photos, IsCourse, Canopy, Forest, PeakDetail))
		{
			if (Horizons[0] && Horizons[1])
				if (UMaterialInstanceDynamic* Woods = Trees->CreateDynamicMaterialInstance(0)) SetHorizons(Woods);
			Course->Parts.Add(Trees);
		}
		BuildHillRock();
		BuildHillWoods(Forest);
		UpdateForestFloor();
	}
	// The three photos (fewer: the widest stands in) and their zoom relative to the widest.
	const int32 NL = Photos.Num();
	const FLandLayer& L0 = Photos[0];
	const FLandLayer& L1 = NL >= 3 ? Photos[1] : Widest;
	M->SetTextureParameterValue(TEXT("Photo0"), L0.Tex);
	M->SetTextureParameterValue(TEXT("Photo1"), L1.Tex);
	M->SetTextureParameterValue(TEXT("Photo2"), Widest.Tex);
	M->SetScalarParameterValue(TEXT("Zoom0"), float(Widest.Half / L0.Half));
	M->SetScalarParameterValue(TEXT("Zoom1"), float(Widest.Half / L1.Half));
	if (bWorldUV)
	{
		M->SetScalarParameterValue(TEXT("PhotoWidthM"), float(2 * Widest.Half));
		M->SetVectorParameterValue(TEXT("PhotoCentreM"), FLinearColor(Centre.X, Centre.Y, 0));
		M->SetScalarParameterValue(TEXT("Detail"), bDetail ? 1.f : 0.f);
		if (bDetail)
		{
			// Match the photo slots, reusing textures on one- or two-photo exports.
			UTexture2D* LastMap = nullptr;
			const FLandLayer* Previous = nullptr;
			int32 Slot = 0;
			for (const FLandLayer* Layer : {&L0, &L1, &Widest})
			{
				if (Previous != Layer) LastMap = otg::MakeTexture(Layer->Cover, otg::ETexKind::Data, Course);
				if (!LastMap) break;
				const FName Name(*FString::Printf(TEXT("LandCover%d"), Slot++));
				Course->Textures.Add(Name, LastMap);
				M->SetTextureParameterValue(Name, LastMap);
				Previous = Layer;
			}
			M->SetScalarParameterValue(TEXT("HasLandCover"), Slot == 3 ? 1.f : 0.f);
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Satellite cover: %d photos, %d material slots"), NL, Slot);
		}
		if (Canopy.W)
			if (UTexture2D* Cover = otg::MakeTexture(Canopy, otg::ETexKind::Mask, Course))
			{
				Course->Textures.Add(TEXT("Canopy"), Cover);
				M->SetTextureParameterValue(TEXT("Canopy"), Cover);
				M->SetScalarParameterValue(TEXT("Understory"), CVarUndergrowth.GetValueOnGameThread() ? 1.f : 0.f);
			}
	}
	UStaticMeshComponent* C = MeshFromGlb(Course, G, Course->Data->LevelOrigin, 0, !G.Colors.IsEmpty(), M);
	C->SetCastShadow(false);
	C->bUseAsOccluder = false;
	C->SetCullDistance(0);
	C->SetBoundsScale(1.f);
	Course->Parts.Add(C);
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("The land round it: real heights and %d photos, %d km across"), NL, FMath::RoundToInt(Half * 2 / 1000));
	// the mountains past it, only where the real heights say there are mountains: how high the land
	// rises over the course in each direction, 12 to 40 km out (OTGCourseMountains.cpp)
	{
		double Sum = 0;
		int32 Num = 0;
		TArray<double> Peaks;
		Peaks.Init(-1e9, MountainSectors);
		for (int32 j = 0; j < Side; j++)
			for (int32 i = 0; i < Side; i++)
			{
				const double Dx = S(double(i) / Grid) * Half, Dz = S(double(j) / Grid) * Half;
				const double H = Hts[j * Side + i];
				if (FMath::Abs(Dx) < 1500 && FMath::Abs(Dz) < 1500) { Sum += H; Num++; }
				const double D = FMath::Sqrt(Dx * Dx + Dz * Dz);
				if (D < 12000 || D > Half) continue;
				// (the export's frame: x east, z south - as the level's X, Y; 0 degrees east, 90 south)
				const double Deg = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(Dz, Dx)) + 360.0, 360.0);
				double& P = Peaks[FMath::Clamp(int32(Deg / (360.0 / MountainSectors)), 0, MountainSectors - 1)];
				P = FMath::Max(P, H);
			}
		double Level = Num ? Sum / Num : 0;
		if (Course->Water.bSea) Level = FMath::Max(Level, Course->Water.SeaLevelM);
		for (double& P : Peaks) P = P > -1e8 ? P - Level : 0;
		// (the driving range: its own mountains, close in, with clouds round them - its land is made up)
		if (otg::range::IsRange(Course->Data)) BuildRangeMountains(FVector2D(Cx, Cz), Level);
		else BuildMountains(FVector2D(Cx, Cz), Half * UE_SQRT_2 * 1.03, Level, Peaks);
	}
	return true;
}

void FOTGCourseFarLand::BuildFarLand()
{
	Course->MountainCloudKm = 0.f;
	const bool bReal = BuildRealFarLand();
	HillSites.Empty();
	RockCells.Empty();
	if (bReal) return;
	const int32 N = Course->Data->HeightSamples;
	if (Course->Data->Heights.Num() != N * N) return;
	const double SizeM = (N - 1) * Course->Data->MetresPerSample;
	const double StepM = 32.0;
	const int32 Side = FMath::Max(8, FMath::RoundToInt(SizeM / StepM));
	const int32 Around = Side * 4;
	const double Rings[] = { 0, 40, 150, 450, 1200, 2500, 4500, 7000, 9500, 12000 };
	constexpr int32 NumRings = UE_ARRAY_COUNT(Rings);
	// (value noise, smooth, 0..1)
	auto Noise = [](double X, double Y, double Cell, int32 Seed) {
		const double U = X / Cell, V = Y / Cell;
		const double i = FMath::Floor(U), j = FMath::Floor(V);
		auto R = [&](double a, double b) { return Hash01(a + Seed * 17.0, b - Seed * 31.0, 1.0); };
		auto S = [](double t) { return t * t * (3 - 2 * t); };
		const double fu = S(U - i), fv = S(V - j);
		return FMath::Lerp(FMath::Lerp(R(i, j), R(i + 1, j), fu), FMath::Lerp(R(i, j + 1), R(i + 1, j + 1), fu), fv);
	};
	// the course's edge, all the way round (metres, its height from the ground as it's drawn)
	TArray<FVector2D> Edge;
	TArray<double> EdgeH;
	double MeanH = 0;
	for (int32 k = 0; k < Around; k++)
	{
		const int32 s = k / Side;
		const double t = double(k % Side) / Side * SizeM;
		const FVector2D P = s == 0 ? FVector2D(t, 0) : s == 1 ? FVector2D(SizeM, t) : s == 2 ? FVector2D(SizeM - t, SizeM) : FVector2D(0, SizeM - t);
		Edge.Add(P);
		EdgeH.Add(Course->Ground.GroundAt(P.X * 100.0, P.Y * 100.0) / 100.0);
		MeanH += EdgeH.Last() / Around;
	}
	const FVector2D Mid(SizeM / 2, SizeM / 2);
	otg::FGlbMesh G;
	for (int32 r = 0; r < NumRings; r++)
		for (int32 k = 0; k < Around; k++)
		{
			const double D = Rings[r];
			// (the square grown by D on every side, its corners kept)
			const FVector2D Off = Edge[k] - Mid;
			const double Half = SizeM / 2;
			const FVector2D P = Mid + Off * ((Half + D) / Half);
			const double Settle = FMath::SmoothStep(0.0, 1500.0, D);
			const double Hills = (Noise(P.X, P.Y, 2600, 3) - 0.5) * 70 + (Noise(P.X, P.Y, 700, 5) - 0.5) * 18;
			const double Fade = FMath::SmoothStep(30.0, 900.0, D);
			// (far off, a line of hills all round: the horizon, in front of the sky's own)
			const double Ridge = FMath::SmoothStep(4500.0, 12000.0, D) * (40.0 + 230.0 * FMath::Square(Noise(P.X, P.Y, 3500, 13)) + 90.0 * Noise(P.X, P.Y, 1200, 17));
			const double H = FMath::Lerp(EdgeH[k], MeanH, Settle) + Hills * Fade + Ridge - (r == 0 ? 0.15 : 0.0);
			G.Positions.Add(FVector3f(P.X, H, P.Y));   // (the export's frame: x east, y up, z south)
			// woods and fields: dark greens, olive and straw, by patches
			const double Wood = Noise(P.X, P.Y, 380, 7), Dry = Noise(P.X, P.Y, 650, 11);
			const FLinearColor Forest(0.075f, 0.1f, 0.055f), Field(0.15f, 0.18f, 0.085f), Straw(0.24f, 0.22f, 0.13f);
			FLinearColor Col = FMath::Lerp(Field, Straw, float(FMath::SmoothStep(0.5, 0.85, Dry) * 0.7));
			Col = FMath::Lerp(Col, Forest, float(FMath::SmoothStep(0.35, 0.65, Wood)));
			// (next to the course: its own edge - trees and rough, mostly - so darker green)
			Col = FMath::Lerp(Forest * 1.3f, Col, float(FMath::SmoothStep(0.0, 400.0, D)));
			G.Colors.Add(Col);
		}
	for (int32 r = 0; r + 1 < NumRings; r++)
		for (int32 k = 0; k < Around; k++)
		{
			const int32 k2 = (k + 1) % Around;
			const int32 A = r * Around + k, B = r * Around + k2, C = (r + 1) * Around + k, D = (r + 1) * Around + k2;
			for (const FIntVector& T : { FIntVector(A, B, C), FIntVector(B, D, C) })
			{
				// (facing up: the export frame is glTF's, front faces counter-clockwise from above; the
				// prop material is two-sided, and a back face is lit as if facing down - black)
				const FVector3f& Pa = G.Positions[T.X];
				const FVector3f E1 = G.Positions[T.Y] - Pa, E2 = G.Positions[T.Z] - Pa;
				if (FVector3f::CrossProduct(E1, E2).Y >= 0) G.Indices.Append({ T.X, T.Y, T.Z });
				else G.Indices.Append({ T.X, T.Z, T.Y });
			}
		}
	// smooth normals
	G.Normals.SetNumZeroed(G.Positions.Num());
	for (int32 t = 0; t + 2 < G.Indices.Num(); t += 3)
	{
		const FVector3f& Pa = G.Positions[G.Indices[t]];
		FVector3f Nn = FVector3f::CrossProduct(G.Positions[G.Indices[t + 1]] - Pa, G.Positions[G.Indices[t + 2]] - Pa);
		if (Nn.Y < 0) Nn = -Nn;   // (up)
		for (int32 k = 0; k < 3; k++) G.Normals[G.Indices[t + k]] += Nn;
	}
	for (FVector3f& Nn : G.Normals) Nn = Nn.GetSafeNormal();
	UMaterialInterface* M = Load<UMaterialInterface>(TEXT("M_Prop_building"));
	UStaticMeshComponent* C = MeshFromGlb(Course, G, Course->Data->LevelOrigin, 0, true, M);
	C->SetCastShadow(false);
	C->bUseAsOccluder = false;
	C->SetCullDistance(0);
	C->SetBoundsScale(1.f);
	Course->Parts.Add(C);
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("The land round it: %d km out"), FMath::RoundToInt(Rings[NumRings - 1] / 1000));
	// (no mountains past it: with no real heights round the course there's nothing to say there are any -
	// OTGCourseMountains.cpp)
	BuildMountains(Mid, 0, MeanH, {});
}
