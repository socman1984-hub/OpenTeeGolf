// The land beyond the runtime course (see OTGRuntimeCourse.h): the real land round it (farland.json)
// or rings of hills made up, out to the horizon.

#include "World/OTGModModels.h"
#include "World/OTGRuntimeCourse.h"
#include "World/OTGTreeHabitat.h"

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
#include "OTGForestCrowns.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "World/OTGKiteDemo.h"
#include "World/OTGPalette.h"
#include "App/OTGVideoMemory.h"
#include "Scalability.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRuntimeCourse, Log, All);

#include "World/OTGCourseShared.h"
#include "World/OTGScenery.h"
#include "World/OTGHotelGrounds.h"
#include "Round/OTGRange.h"
#include "Physics/OTGBallPhysics.h"

static TAutoConsoleVariable<int32> CVarFarDetail(TEXT("OTG.FarLand.Detail"), 1,
	TEXT("Detail on the real land beyond the course: 0 photos only, 1 relief, materials and woodland (read on course load)"));
static TAutoConsoleVariable<int32> CVarUndergrowth(TEXT("OTG.FarLand.Undergrowth"), 1,
	TEXT("Forest soil and hillside understory on detailed courses (read on course load)"));
static TAutoConsoleVariable<int32> CVarTreeVariation(TEXT("OTG.FarLand.TreeVariation"), 1,
	TEXT("Vary woodland species, foliage and tree size in stands (read on course load)"));
static TAutoConsoleVariable<float> CVarTreeDetail(TEXT("OTG.FarLand.TreeDetail"), .6f,
	TEXT("How far off the distant woods keep their finer models: 1 as first made, lower switches sooner and draws faster (read on course load)"));
static TAutoConsoleVariable<float> CVarRealTrees(TEXT("OTG.FarLand.RealTrees"), -1.f,
	TEXT("How far from a hole, in metres, the woods beyond the course are the course's own tree models, not simple crowns: -1 by the foliage quality, 0 none (read on course load)"));
static TAutoConsoleVariable<int32> CVarRealTreesMax(TEXT("OTG.FarLand.RealTreesMax"), 60000,
	TEXT("At most this many of them, the nearest first (read on course load)"));
static TAutoConsoleVariable<int32> CVarRealTreesShadow(TEXT("OTG.FarLand.RealTreesShadow"), 0,
	TEXT("Whether they cast shadows: more depth from the air, for 1 ms on the tee and 5 to 7 in the air (read on course load)"));
static TAutoConsoleVariable<int32> CVarPeakDetail(TEXT("OTG.FarLand.Peaks"), 1,
	TEXT("Refine exposed mountain ridges beyond the course (read on course load)"));
static TAutoConsoleVariable<int32> CVarSceneryTiles(TEXT("OTG.FarLand.SceneryTiles"), 1,
	TEXT("Left-out tiles the land's coarse grid can't follow drawn from the course's own heights (read on course load)"));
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

	float RegionalWarmth=0.f;
	explicit FOTGForestMix(const FOTGCourseTrees& Trees,const FOTGScenery* Site)
	{
		if (!bVary)
		{
			for (bool ConesOnly : {true,false})
			{
				for (const auto& T : Trees.DrawnTrees)
				{
					if (!T.Mesh || !Trees.MeshComps.Contains(T.Mesh) || T.H < 900. || otg::IsModMesh(T.Mesh)) continue;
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
			// (a mod's tree stays on the course: these woods are tens of thousands, which only Nanite can draw)
			if (otg::IsModMesh(T.Mesh)) continue;
			const double Height = T.Mesh->GetBoundingBox().GetSize().Z * .01;
			if (Height > 3.) Models[Shape].Add({T.Mesh,Height,T.bColourable});
		}
		const int32 Cones = Count[Pine]+Count[Spruce];
		if (Cones+Count[Broad]) BroadFraction = double(Count[Broad]) / (Cones+Count[Broad]);
		if (Cones) PineFraction = double(Count[Pine]) / Cones;
		if (Site)
		{
			// Keep real stands dominant. Only shift the mix among available meshes.
			if (Cones && Count[Broad]) BroadFraction=FMath::Lerp(BroadFraction,double(Site->Profile().Broadleaf),.43);
			if (Count[Pine] && Count[Spruce])
				PineFraction=FMath::Lerp(PineFraction,Site->IsAlpine() ? .26 : .79,.37);
			RegionalWarmth=(Site->Profile().Leaf.R-Site->Profile().Leaf.B)*.48f;
		}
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
		S.Warmth = FMath::Clamp(.46f + RegionalWarmth + .58f*Tone + .34f*Scatter +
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

	// The course mesh ends at whole tiles, including interior gaps. Measure
	// distance to exposed sides only, in metres, on both sides of each edge.
	// The same field fits the overlapping mesh and blends both materials.
	struct FTerrainMargin
	{
		int32 Size = 1024;
		static constexpr double Reach = 112.;
		double Step = 0.;
		TArray<float> Distance;

		void Measure(const FOTGCourseGround& Ground, const UOTGCourseData& Data, double LandM)
		{
			const int32 N = Ground.TileCount;
			if (N<=0 || Ground.TileKeep.Num()!=N*N || LandM<=0.) return;
			Step = (LandM + 2*Reach)/Size;
			Distance.Init(Reach, Size*Size);
			const double Tile = Ground.TileQuads*Data.MetresPerSample;
			auto Drawn = [&](int32 X, int32 Y)
			{
				return X>=0 && Y>=0 && X<N && Y<N && Ground.TileKeep[Y*N+X];
			};
			auto Edge = [&](double X0, double Y0, double X1, double Y1)
			{
				const int32 EndX = FMath::Min(Size,FMath::CeilToInt((X1+2*Reach)/Step));
				const int32 EndY = FMath::Min(Size,FMath::CeilToInt((Y1+2*Reach)/Step));
				for (int32 J=FMath::FloorToInt(Y0/Step); J<EndY; ++J)
					for (int32 I=FMath::FloorToInt(X0/Step); I<EndX; ++I)
					{
						const double X=(I+.5)*Step-Reach, Y=(J+.5)*Step-Reach;
						const double DX=X-FMath::Clamp(X,X0,X1), DY=Y-FMath::Clamp(Y,Y0,Y1);
						float& D=Distance[J*Size+I];
						D=FMath::Min(D,float(FMath::Sqrt(DX*DX+DY*DY)));
					}
			};
			for (int32 Y=0; Y<N; ++Y)
				for (int32 X=0; X<N; ++X)
				{
					if (!Drawn(X,Y)) continue;
					const double L=X*Tile, R=FMath::Min(LandM,L+Tile);
					const double T=Y*Tile, B=FMath::Min(LandM,T+Tile);
					if (!Drawn(X-1,Y)) Edge(L,T,L,B);
					if (!Drawn(X+1,Y)) Edge(R,T,R,B);
					if (!Drawn(X,Y-1)) Edge(L,T,R,T);
					if (!Drawn(X,Y+1)) Edge(L,B,R,B);
				}
		}

		double At(double X, double Y) const
		{
			if (Distance.IsEmpty()) return Reach;
			const int32 I=FMath::FloorToInt((X+Reach)/Step), J=FMath::FloorToInt((Y+Reach)/Step);
			return I>=0 && J>=0 && I<Size && J<Size ? Distance[J*Size+I] : Reach;
		}

		// Where the survey mesh is exposed, shade the actual triangles
		// through their existing colour map. Extending a course tile here
		// would put its outer edge metres above the coarser hillside.
		void PaintYards(otg::FPicture& Map,const otg::architecture::FGrounds& Yards,
			const FOTGCourseGround& Ground,const otg::FPicture* Roads,double Land) const
		{
			if (!Map.W || Step<=0.) return;
			for (const FBox2D& Plot : Yards.Plots)
			{
				const int32 X0=FMath::Max(0,int32((Plot.Min.X+Reach)/Step));
				const int32 X1=FMath::Min(Size-1,int32((Plot.Max.X+Reach)/Step));
				const int32 Y0=FMath::Max(0,int32((Plot.Min.Y+Reach)/Step));
				const int32 Y1=FMath::Min(Size-1,int32((Plot.Max.Y+Reach)/Step));
				for (int32 J=Y0; J<=Y1; ++J)
					for (int32 I=X0; I<=X1; ++I)
					{
						const FVector2D P((I+.5)*Step-Reach,(J+.5)*Step-Reach);
						if (Ground.GroundDrawnAt(P.X*100.,P.Y*100.)) continue;
						const FIntPoint K=Yards.Cell(P);
						const auto* Site=Yards.Cover.Find(K);
						if (!Site) continue;
						const double Edge=FMath::Min((P-Plot.Min).GetMin(),(Plot.Max-P).GetMin());
						const double Fade=FMath::SmoothStep(1.,32.,Edge)*FMath::SmoothStep(5.,30.,At(P.X,P.Y));
						uint8* Out=Map.Pixels.GetData()+4*(J*Size+I);
						const uint8 Weight=uint8(248.*Fade);
						if (Weight<=Out[3]) continue;
						FVector4f Cover=*Site*6.f;
						float Samples=6.f;
						for (const FIntPoint Offset : {FIntPoint(1,0),FIntPoint(-1,0),FIntPoint(0,1),FIntPoint(0,-1)})
							if (const auto* V=Yards.Cover.Find(K+Offset)) { Cover+=*V; Samples+=1.f; }
						Cover/=Samples;
						const float Patch=FMath::PerlinNoise2D(P/6.)+.4f*FMath::PerlinNoise2D(P/2.7);
						// Warm bare soil and light aggregate, cool asphalt, then
						// grass with a needle-litter transition under tree cover.
						FLinearColor C=FMath::Lerp(FLinearColor(.085f,.062f,.035f),FLinearColor(.161f,.147f,.122f),Cover.W);
						C=FMath::Lerp(C,FLinearColor(.047f,.050f,.052f),FMath::SmoothStep(.28f,.80f,Cover.Z));
						C=FMath::Lerp(C,FLinearColor(.065f,.117f,.031f),FMath::SmoothStep(.11f,.68f,Cover.X));
						C=FMath::Lerp(C,FLinearColor(.033f,.028f,.014f),FMath::SmoothStep(.15f,.56f,Cover.Y));
						C=FMath::Lerp(C,FLinearColor(.010f,.021f,.009f),FMath::SmoothStep(.46f,.86f,Cover.Y));
						C*=1.f+.22f*Patch;
						if (Roads && Roads->W && Roads->H && P.X>=0 && P.X<Land && P.Y>=0 && P.Y<Land)
						{
							const int32 R=int32(P.Y*Roads->H/Land)*Roads->W+int32(P.X*Roads->W/Land);
							if (Roads->Pixels.IsValidIndex(R))
								C=FMath::Lerp(C,FLinearColor(.052f,.055f,.058f),FMath::SmoothStep(64.f,168.f,float(Roads->Pixels[R])));
						}
						Out[0]=uint8(1020*C.B); Out[1]=uint8(1020*C.G); Out[2]=uint8(1020*C.R);
						Out[3]=Weight;
					}
			}
		}

		// RGB is a common ground colour from the ungraded aerial, stored
		// at four times linear brightness to keep precision in the shade.
		// A is full across the join and feathers into irregular patches.
		otg::FPicture Paint(const otg::FPicture& Photo, const FLandLayer& Layer, FVector2D Centre,
			const UOTGCourseData& Data) const
		{
			otg::FPicture Map;
			if (Distance.IsEmpty() || !Layer.Cover.W) return Map;
			Map.W=Map.H=Size;
			Map.Channels=4;
			Map.Pixels.SetNumZeroed(Size*Size*4);
			ParallelFor(Size,[&](int32 J)
			{
				for (int32 I=0; I<Size; ++I)
				{
					const int32 K=J*Size+I;
					const float D=Distance[K];
					if (D>=Reach) continue;
					const FVector2D P((I+.5)*Step-Reach,(J+.5)*Step-Reach), Q=P-Centre;
					const uint8* Cover=Layer.At(Q);
					if (!Cover) continue;
					// Leave all scored ground, bunkers, paths and water alone.
					if (Data.SurfaceRes>0)
					{
						const otg::Surface S=otg::Surface(Data.SurfaceCodeAt(Data.HeightX0+P.X,Data.HeightZ1-P.Y));
						if (S!=otg::Surface::Oob && S!=otg::Surface::None) continue;
					}
					const int32 U=FMath::Clamp(int32((.5+Q.X/(2*Layer.Half))*Photo.W),0,Photo.W-1);
					const int32 V=FMath::Clamp(int32((.5+Q.Y/(2*Layer.Half))*Photo.H),0,Photo.H-1);
					const uint8* C=Photo.Pixels.GetData()+4*(V*Photo.W+U);
					const float Water=FMath::SmoothStep(5.f,32.f,float(C[0])-C[2])*FMath::SmoothStep(0.f,19.f,float(C[1])-C[2]);
					const float Patch=FMath::PerlinNoise2D(P/73.)+.45f*FMath::PerlinNoise2D(P/24.);
					const float Width=FMath::Clamp(86.f+42.f*Patch,52.f,float(Reach));
					const float Mix=(1.f-FMath::SmoothStep(12.f,Width,D))*(1.f-Water);
					const float Value=.55f+.65f*FMath::SmoothStep(40.f,210.f,float(C[1]))+.22f*Patch;
					const FLinearColor Ground=FMath::Lerp(FLinearColor(.070f,.088f,.040f),FLinearColor(.085f,.077f,.055f),Cover[0]/255.f);
					const FLinearColor Colour=FMath::Lerp(Ground,FLinearColor(.015f,.030f,.012f),Cover[2]/255.f)*Value;
					uint8* Out=Map.Pixels.GetData()+4*K;
					Out[0]=FMath::RoundToInt(1020*Colour.B);
					Out[1]=FMath::RoundToInt(1020*Colour.G);
					Out[2]=FMath::RoundToInt(1020*Colour.R);
					Out[3]=FMath::RoundToInt(255*Mix);
				}
			});
			return Map;
		}
	};

	// Inside the course square the land round it is the export's grid, its points tens of metres
	// apart out there (closest together at the middle): on a mountainside its triangles cut
	// through the slope, and the course's own ground, drawn from 1 m heights, stood out of it as a
	// slab with a cliff for an edge - 77 m at Banff - the course's trees floating over the land
	// beside it. Where a left-out tile's land strays more than 4 m from the real heights, it's
	// drawn instead from the course's heights in the land's own material (its shelter, shore and
	// snow from the grid under it), and the grid's points wholly under it sunk out of the way; the
	// land's woods on it stand at those heights (FitScenery).
	struct FSceneryTiles
	{
		const otg::FGlbMesh& G;
		int32 Grid, Side;
		double Half;
		FVector2D Centre;
		FOTGCourseGround& Ground;
		double LandM, TileM;
		bool bSea;
		double SeaM;
		static constexpr double BorderBlendM = 64.;
		// The mountains' carving (FPeakDetail), the same on these tiles as on the grid: metres to add
		// at a spot; and the grid's own height there before it (none: nothing's carved)
		TFunction<double(FVector2D,float*)> Relief;
		TFunction<double(FVector2D)> Uncarved;

		double Carved(double X, double Z) const { return Real(X,Z) + (Relief ? Relief(FVector2D(X,Z),nullptr) : 0.); }

		int32 Cell(double D) const
		{
			return FMath::Clamp(int32((1.+FMath::Sign(D)*FMath::Sqrt(FMath::Abs(D)/Half))*(Grid*.5)),0,Grid-1);
		}

		// The grid's surface at X, Z (the export's frame), as its triangles are drawn (A C B, B C D:
		// SampleSite's), and what it carries there
		double Far(double X, double Z, FVector2f* UV = nullptr, FLinearColor* Colour = nullptr) const
		{
			const int32 A = Cell(Z-Centre.Y)*Side + Cell(X-Centre.X), B = A+1, C = A+Side, D = C+1;
			const FVector3f& O = G.Positions[A];
			const double U = FMath::Clamp((X-O.X)/FMath::Max(.01f,G.Positions[B].X-O.X),0.,1.);
			const double V = FMath::Clamp((Z-O.Z)/FMath::Max(.01f,G.Positions[C].Z-O.Z),0.,1.);
			const bool First = U+V <= 1.;
			const int32 K = First ? A : D, I = First ? B : C, J = First ? C : B;
			const float X1 = float(First ? U : 1.-U), Z1 = float(First ? V : 1.-V), W = 1.f-X1-Z1;
			if (UV && G.UVs.IsValidIndex(D)) *UV = G.UVs[K]*W + G.UVs[I]*X1 + G.UVs[J]*Z1;
			if (Colour && G.Colors.IsValidIndex(D)) *Colour = G.Colors[K]*W + G.Colors[I]*X1 + G.Colors[J]*Z1;
			return G.Positions[K].Y*W + G.Positions[I].Y*X1 + G.Positions[J].Y*Z1;
		}

		double Real(double X, double Z) const { return Ground.GroundAt(X*100.,Z*100.)*.01; }
		bool Drawn(int32 X, int32 Y) const
		{
			const int32 N = Ground.TileCount;
			return X>=0 && Y>=0 && X<N && Y<N && Ground.TileKeep[Y*N+X];
		}
		bool Covered(double X, double Z) const
		{
			return Ground.GroundDrawnAt(X*100.,Z*100.) || Ground.SceneryAt(X*100.,Z*100.);
		}

		// The grid's points under the tiles (PlanSceneryTiles chose them, before the ground was drawn)
		// sunk out of the way; the count of tiles
		int32 Plan(otg::FGlbMesh* Sink)
		{
			const int32 N = Ground.TileCount;
			if (Ground.TileKeep.Num() != N*N || Ground.TileScenery.Num() != N*N) return 0;
			int32 Count = 0;
			for (const bool B : Ground.TileScenery) Count += B;
			if (!Count || !Sink) return Count;
			// The grid's points whose triangles lie wholly over drawn ground or these tiles, and touch
			// these: down under the lowest of the real heights round them (the export's sit 4 m under
			// the course's ground; on a mountain they stood out of it, or out of these, tens of metres).
			// None near the square's edge: Build eases onto the grid there, as it was
			int32 Sunk = 0;
			for (int32 j = 1; j+1 < Side; ++j)
				for (int32 i = 1; i+1 < Side; ++i)
				{
					const FVector3f& Lo = G.Positions[(j-1)*Side+i-1];
					const FVector3f& Hi = G.Positions[(j+1)*Side+i+1];
					if (Lo.X < BorderBlendM || Lo.Z < BorderBlendM || Hi.X > LandM-BorderBlendM || Hi.Z > LandM-BorderBlendM) continue;
					bool bAll = true, bTouch = false;
					double Low = TNumericLimits<double>::Max();
					const int32 NX = FMath::Max(2, FMath::CeilToInt((Hi.X-Lo.X)/16.)), NZ = FMath::Max(2, FMath::CeilToInt((Hi.Z-Lo.Z)/16.));
					for (int32 b = 0; b <= NZ && bAll; ++b)
						for (int32 a = 0; a <= NX && bAll; ++a)
						{
							const double X = FMath::Lerp(double(Lo.X),double(Hi.X),double(a)/NX), Z = FMath::Lerp(double(Lo.Z),double(Hi.Z),double(b)/NZ);
							bTouch |= Ground.SceneryAt(X*100.,Z*100.);
							bAll = Covered(X,Z);
							Low = FMath::Min(Low, Carved(X,Z));
						}
					float& H = Sink->Positions[j*Side+i].Y;
					if (bAll && bTouch && H > Low-6.) { H = float(Low-6.); ++Sunk; }
				}
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("The land round it: %d of its points sunk under the %d tiles drawn from the course's heights"), Sunk, Count);
			return Count;
		}

		// The tiles' mesh: 4 m apart beside the course's ground, 8 m further out; skirts all round
		// (no cracks against the ground's tiles, the land's grid or each other), the last stretch
		// before the square's edge eased onto the land past it
		void Build(otg::FGlbMesh& Out) const
		{
			const int32 N = Ground.TileCount;
			const bool bColours = !G.Colors.IsEmpty();
			for (int32 T = 0; T < N*N; ++T)
			{
				if (!Ground.TileScenery[T]) continue;
				const int32 TX = T%N, TY = T/N;
				bool bBeside = false;
				for (int32 Dy = -1; Dy <= 1; ++Dy)
					for (int32 Dx = -1; Dx <= 1; ++Dx) bBeside |= Drawn(TX+Dx,TY+Dy);
				const double X0 = TX*TileM, Z0 = TY*TileM, X1 = FMath::Min(X0+TileM,LandM), Z1 = FMath::Min(Z0+TileM,LandM);
				const int32 NX = FMath::Max(1, FMath::RoundToInt((X1-X0)/(bBeside ? 4. : 8.)));
				const int32 NZ = FMath::Max(1, FMath::RoundToInt((Z1-Z0)/(bBeside ? 4. : 8.)));
				const int32 First = Out.Positions.Num();
				// (the carving once a point, and a point past each side for the slopes)
				const double SX = (X1-X0)/NX, SZ = (Z1-Z0)/NZ;
				TArray<float> Lift, Hollow;
				if (Relief)
				{
					Lift.SetNumZeroed((NX+3)*(NZ+3));
					Hollow.SetNumZeroed(Lift.Num());
					ParallelFor(NZ+3, [&](int32 b)
					{
						for (int32 a = 0; a < NX+3; ++a)
							Lift[b*(NX+3)+a] = float(Relief(FVector2D(X0+(a-1)*SX,Z0+(b-1)*SZ),&Hollow[b*(NX+3)+a]));
					});
				}
				auto Add = [&](double X, double Z, double Down)
				{
					FVector2f UV(0,1);
					FLinearColor Colour(0,1,0,1);
					double Land = Far(X,Z,&UV,&Colour), Up = 0., Dx = 0., Dz = 0.;
					if (Relief)
					{
						const int32 K = (FMath::RoundToInt((Z-Z0)/SZ)+1)*(NX+3)+FMath::RoundToInt((X-X0)/SX)+1;
						Up = Lift[K];
						Dx = (Lift[K+1]-Lift[K-1])/(2.*SX);
						Dz = (Lift[K+NX+3]-Lift[K-NX-3])/(2.*SZ);
						Land = Uncarved(FVector2D(X,Z));
						UV.X = FMath::Max(UV.X,Hollow[K]);
						Colour.R = FMath::Max(Colour.R,Hollow[K]);
					}
					const double Border = FMath::Min(FMath::Min(X,Z),FMath::Min(LandM-X,LandM-Z));
					const double H = FMath::Lerp(Land, Real(X,Z)-.1, FMath::SmoothStep(0.,BorderBlendM,Border)) + Up;
					const double E = 2.;
					const FVector3f Nn = FVector3f(float(Real(X-E,Z)-Real(X+E,Z)-2.*E*Dx), float(2.*E), float(Real(X,Z-E)-Real(X,Z+E)-2.*E*Dz)).GetSafeNormal();
					Out.Positions.Add(FVector3f(float(X), float(H-Down), float(Z)));
					Out.Normals.Add(Nn);
					Out.UVs.Add(UV);
					if (bColours) Out.Colors.Add(Colour);
				};
				for (int32 b = 0; b <= NZ; ++b)
					for (int32 a = 0; a <= NX; ++a)
						Add(FMath::Lerp(X0,X1,double(a)/NX), FMath::Lerp(Z0,Z1,double(b)/NZ), 0.);
				for (int32 b = 0; b < NZ; ++b)
					for (int32 a = 0; a < NX; ++a)
					{
						const int32 A = First+b*(NX+1)+a, B = A+1, C = A+NX+1, D = C+1;
						Out.Indices.Append({A,C,B,B,C,D});
					}
				// (the skirt: each edge's points again, 6 m down - both faces, whichever way it's seen)
				auto Skirt = [&](TArray<int32> Edge)
				{
					const int32 Lo = Out.Positions.Num();
					for (int32 K : Edge)
					{
						const FVector3f P = Out.Positions[K];
						Add(P.X, P.Z, 6.);
					}
					for (int32 K = 0; K+1 < Edge.Num(); ++K)
						Out.Indices.Append({Edge[K],Lo+K,Edge[K+1], Edge[K+1],Lo+K,Lo+K+1,
							Edge[K],Edge[K+1],Lo+K, Edge[K+1],Lo+K+1,Lo+K});
				};
				TArray<int32> North, South, West, East;
				for (int32 a = 0; a <= NX; ++a) { North.Add(First+a); South.Add(First+NZ*(NX+1)+a); }
				for (int32 b = 0; b <= NZ; ++b) { West.Add(First+b*(NX+1)); East.Add(First+b*(NX+1)+NX); }
				Skirt(North); Skirt(South); Skirt(West); Skirt(East);
			}
		}

		// A woods' site on these tiles: the course's heights, not the grid's
		void Fit(FVector2D P, FVector3f& Root, FVector2D& Grade, FVector3f& Normal) const
		{
			if (!Ground.SceneryAt(P.X*100.,P.Y*100.)) return;
			const double E = 6.;
			Root.Y = float(Carved(P.X,P.Y)-.1);
			Grade = FVector2D(Carved(P.X+E,P.Y)-Carved(P.X-E,P.Y), Carved(P.X,P.Y+E)-Carved(P.X,P.Y-E))/(2.*E);
			Normal = FVector3f(float(-Grade.X),1.f,float(-Grade.Y)).GetSafeNormal();
		}
	};

	// Extra evidence in the innermost aerial photo. Keep this separate from
	// the broad land-cover maps so that a pale road is never a snow sample.
	// Texture channels: water, road, development, building footprint shade.
	struct FSiteMap
	{
		otg::FPicture Map;
		double Half = 0.;

		const uint8* At(FVector2D Q) const
		{
			if (!Map.W || FMath::Max(FMath::Abs(Q.X),FMath::Abs(Q.Y))>=Half) return nullptr;
			const int32 I=FMath::Clamp(int32((.5+Q.X/(2*Half))*Map.W),0,Map.W-1);
			const int32 J=FMath::Clamp(int32((.5+Q.Y/(2*Half))*Map.H),0,Map.H-1);
			return Map.Pixels.GetData()+4*(J*Map.W+I);
		}

		void Read(const otg::FPicture& Pic, double Extent)
		{
			if (Pic.Channels!=4 || Pic.W<128 || Pic.H<128 || Pic.Pixels.Num()!=int64(Pic.W)*Pic.H*4) return;
			Half=Extent;
			const int32 S=FMath::Min3(2048,Pic.W,Pic.H);
			const double Cell=2*Half/S;
			// At coarser resolutions individual streets are ambiguous.
			if (Cell>14.) return;
			Map.W=Map.H=S;
			Map.Channels=4;
			Map.Pixels.SetNumZeroed(S*S*4);
			TArray<uint8> Pale;
			Pale.SetNumUninitialized(S*S);
			ParallelFor(S,[&](int32 J)
			{
				for (int32 I=0; I<S; ++I)
				{
					float R=0,G=0,B=0;
					const int32 X=I*Pic.W/S,Y=J*Pic.H/S, X1=(I+1)*Pic.W/S,Y1=(J+1)*Pic.H/S;
					for (int32 V=Y; V<Y1; ++V)
						for (int32 U=X; U<X1; ++U)
						{
							const uint8* P=Pic.Pixels.GetData()+4*(V*Pic.W+U);
							R+=P[2]; G+=P[1]; B+=P[0];
						}
					const float Inv=1.f/((X1-X)*(Y1-Y));
					R*=Inv; G*=Inv; B*=Inv;
					const float Water=FMath::SmoothStep(7.f,39.f,B-R)*FMath::SmoothStep(3.f,30.f,G-R)
						*FMath::SmoothStep(.48f,.78f,B/FMath::Max(1.f,G))*(1-FMath::SmoothStep(177.f,223.f,R));
					const int32 K=J*S+I;
					Map.Pixels[4*K+2]=FMath::RoundToInt(255*Water);
					Pale[K]=FMath::RoundToInt(255*FMath::SmoothStep(114.f,215.f,R)
						*(1-FMath::SmoothStep(7.f,39.f,G-R)));
				}
			});
			// A road continues in two opposite directions and is darker
			// on both sides. Town blocks have repeated light/dark transitions
			// across a wider neighbourhood, unlike open fields and car parks.
			const int32 Step=FMath::Clamp(FMath::RoundToInt(17./Cell),2,12);
			const int32 Edge=4*Step;
			TArray<FIntPoint> Rays;
			for (int32 I=0; I<12; ++I)
			{
				const double A=UE_PI*I/12.;
				Rays.Emplace(FMath::RoundToInt(Step*FMath::Cos(A)),FMath::RoundToInt(Step*FMath::Sin(A)));
			}
			ParallelFor(S-2*Edge,[&](int32 Row)
			{
				const int32 J=Row+Edge;
				for (int32 I=Edge; I<S-Edge; ++I)
				{
					const int32 K=J*S+I;
					if (Pale[K]<28) continue;
					int32 Road=0;
					for (FIntPoint R : Rays)
					{
						const int32 Along=R.X+R.Y*S, Across=R.Y-R.X*S;
						const int32 Line=(Pale[K+Along]+Pale[K-Along]+Pale[K+2*Along]+Pale[K-2*Along])/4;
						const int32 Side=FMath::Max(Pale[K+2*Across],Pale[K-2*Across]);
						Road=FMath::Max(Road,Line-Side);
					}
					const float Line=FMath::SmoothStep(96.f,222.f,float(Road))*Pale[K]/255.f;
					int32 Light=0,Dark=0,Changes=0;
					for (int32 Y=-3; Y<=3; ++Y)
						for (int32 X=-3; X<=3; ++X)
						{
							const int32 T=K+(Y*S+X)*Step;
							Light+=Pale[T]>150; Dark+=Pale[T]<60;
							Changes+=FMath::Abs(Pale[T]-Pale[T+Step])>135;
							Changes+=FMath::Abs(Pale[T]-Pale[T+Step*S])>135;
						}
					const float Built=FMath::SmoothStep(8.f,19.f,float(Light))*FMath::SmoothStep(4.f,13.f,float(Dark))
						*FMath::SmoothStep(17.f,36.f,float(Changes))*Pale[K]/255.f;
					Map.Pixels[4*K+1]=FMath::RoundToInt(255*Line);
					Map.Pixels[4*K]=FMath::RoundToInt(255*Built);
				}
			});
			// Recover pale blocks within town where a bright roof and its
			// surroundings merged in the source. Only use original evidence
			// on opposite sides so this cannot spread out into open fields.
			const int32 Span=FMath::Max(1,FMath::RoundToInt(30./Cell));
			const int32 Margin=4*Span;
			if (2*Margin>=S) return;
			ParallelFor(S-2*Margin,[&](int32 Row)
			{
				const int32 J=Row+Margin;
				for (int32 I=Margin; I<S-Margin; ++I)
				{
					const int32 K=J*S+I;
					const uint8 Value=Pale[K];
					Pale[K]=0;
					if (Value<145 || Map.Pixels[4*K]>95 || Map.Pixels[4*K+2]>24) continue;
					int32 Pairs=0;
					for (int32 Y=0; Y<=4; ++Y)
						for (int32 X=Y ? -4 : 1; X<=4; ++X)
						{
							const int32 T=(Y*S+X)*Span;
							Pairs+=Map.Pixels[4*(K+T)]>95 && Map.Pixels[4*(K-T)]>95;
						}
					if (Pairs>=3) Pale[K]=Value*3/4;
				}
			});
			for (int32 J=Margin; J<S-Margin; ++J)
				for (int32 K=J*S+Margin; K<(J+1)*S-Margin; ++K)
					Map.Pixels[4*K]=FMath::Max(Map.Pixels[4*K],Pale[K]);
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

	// Refine the exposed ridges and carve them. Both cells sharing an edge use
	// the same points along it, including the boundary with coarse land.
	struct FPeakDetail
	{
		static constexpr int32 Split = 5;   // (parts to a refined cell's side: 20 to 30 m apart)
		TArray<float> Exposure;
		TArray<int32> Start, Count;   // (each refined cell's first index, and how many)
		// The land before carving, to read smooth heights from
		TArray<float> Base;
		int32 Side = 0;
		FVector2D Centre;
		double Half = 0.;

		// Heights between the survey's points on a curve (Catmull-Rom), not on its flat triangles
		double Smooth(FVector2D P) const
		{
			auto Axis = [&](double D, int32& I, double (&W)[4])
			{
				const double U = (1.+FMath::Sign(D)*FMath::Sqrt(FMath::Min(1.,FMath::Abs(D)/Half)))*.5*(Side-1);
				I = FMath::Clamp(FMath::FloorToInt32(U),1,Side-3);
				const double T = U-I, T2 = T*T, T3 = T2*T;
				W[0] = .5*(-T+2.*T2-T3); W[1] = .5*(2.-5.*T2+3.*T3); W[2] = .5*(T+4.*T2-3.*T3); W[3] = .5*(T3-T2);
			};
			int32 I, J;
			double Wx[4], Wz[4];
			Axis(P.X-Centre.X,I,Wx);
			Axis(P.Y-Centre.Y,J,Wz);
			double H = 0.;
			for (int32 B=0; B<4; ++B)
				for (int32 A=0; A<4; ++A) H += Wx[A]*Wz[B]*Base[(J+B-1)*Side+I+A-1];
			return H;
		}

		// The grid's cell at a spot, and how far across it
		int32 Find(FVector2D P, double& U, double& V) const
		{
			auto Axis = [&](double D, double& T)
			{
				auto At = [&](int32 I) { const double C = 2.*I/(Side-1)-1.; return C*FMath::Abs(C)*Half; };
				const int32 I = FMath::Clamp(int32((1.+FMath::Sign(D)*FMath::Sqrt(FMath::Abs(D)/Half))*.5*(Side-1)),0,Side-2);
				T = FMath::Clamp((D-At(I))/(At(I+1)-At(I)),0.,1.);
				return I;
			};
			const int32 I = Axis(P.X-Centre.X,U);
			return Axis(P.Y-Centre.Y,V)*Side+I;
		}

		float Strength(FVector2D P) const
		{
			double U, V;
			const int32 A = Find(P,U,V);
			return float(FMath::Lerp(FMath::Lerp(Exposure[A],Exposure[A+1],U),FMath::Lerp(Exposure[A+Side],Exposure[A+Side+1],U),V));
		}

		// The land before carving as the grid draws it: its triangles, eased onto the curve
		double Uncarved(FVector2D P) const
		{
			double U, V;
			const int32 A = Find(P,U,V), B = A+1, C = A+Side, D = C+1;
			const double Flat = U+V <= 1. ? Base[A]*(1.-U-V)+Base[B]*U+Base[C]*V : Base[D]*(U+V-1.)+Base[B]*(1.-V)+Base[C]*(1.-U);
			const float W = Strength(P);
			return W > 0.f ? FMath::Lerp(Flat,Smooth(P),double(W)) : Flat;
		}

		double Relief(FVector2D P, float* Hollow) const
		{
			const float W = Strength(P);
			if (W <= 0.f) return 0.;
			float Deep = 0.f;
			const double Up = W*Carve(P,Deep);
			if (Hollow) *Hollow = .75f*W*Deep;
			return Up;
		}

		// Ribs and gullies running down the slope, as running water cuts them: waves across the
		// fall line, their crests sharp and their floors round. Each size turns with the sides of
		// the one before, so small gullies branch into big ones. The metres to add to Smooth;
		// Hollow is 0 on a crest and 1 on a gully's floor.
		float Carve(FVector2D P, float& Hollow) const
		{
			constexpr double E = 20.;
			FVector2D Grade((Smooth(P+FVector2D(E,0))-Smooth(P-FVector2D(E,0)))/(2.*E),
				(Smooth(P+FVector2D(0,E))-Smooth(P-FVector2D(0,E)))/(2.*E));
			const double Fall = Grade.Size();
			// Bolder on some faces than others
			const double Bold = FMath::Clamp(.80+.75*FMath::PerlinNoise2D(P/1350.)+.35*FMath::PerlinNoise2D(P/520.+FVector2D(9,4)),.35,1.25);
			struct FSize { double Wave, Lift; };
			constexpr FSize Sizes[] = {{560.,50.},{250.,25.},{115.,10.}};
			double Up = 0., Deep = 0.;
			for (int32 K=0; K<3; ++K)
			{
				const double Slope = Grade.Size()+1e-4;
				const FVector2D Across(-Grade.Y/Slope,Grade.X/Slope);
				const FVector2D Q = P*(.7/Sizes[K].Wave);
				const FVector2D Cell(FMath::FloorToDouble(Q.X),FMath::FloorToDouble(Q.Y));
				double C = 0., S = 0., Sum = 0.;
				for (int32 J=-1; J<=1; ++J)
					for (int32 I=-1; I<=1; ++I)
					{
						const FVector2D N = Cell+FVector2D(I,J);
						const FVector2D D = Q-N-FVector2D(.5+.8*(Hash01(N.X,N.Y,3.1+K)-.5),.5+.8*(Hash01(N.X,N.Y,8.7+K)-.5));
						const double W = FMath::Max(0.,FMath::Exp(-2.2*D.SizeSquared())-.011);
						const double Phase = (D|Across)*UE_DOUBLE_TWO_PI/.7;
						C += W*FMath::Cos(Phase);
						S += W*FMath::Sin(Phase);
						Sum += W;
					}
				const double Size = FMath::Sqrt(C*C+S*S)+1e-6;
				const double Lift = Sizes[K].Lift*Bold*FMath::SmoothStep(.16,.55,Slope)*FMath::Min(1.,2.*Size/FMath::Max(Sum,1e-6));
				const double Crest = 1.-2.*FMath::Sqrt(FMath::Max(0.,.5*(1.-C/Size)));
				Up += Lift*(Crest+.2);
				Deep += Lift*(1.-Crest)*.5;
				Grade -= Across*(S/Size*Lift*UE_DOUBLE_TWO_PI/Sizes[K].Wave*.8);
			}
			// Along the top, where nothing falls either way, teeth and notches break the skyline
			const double Bend = (Smooth(P+FVector2D(90,0))+Smooth(P-FVector2D(90,0))+Smooth(P+FVector2D(0,90))+Smooth(P-FVector2D(0,90)))*.25-Smooth(P);
			const double Top = FMath::SmoothStep(6.,26.,-Bend);
			const double Tooth = .20-FMath::Abs(FMath::PerlinNoise2D(P/210.+FVector2D(31,7)));
			const double Chip = .17-FMath::Abs(FMath::PerlinNoise2D(P/83.+FVector2D(3,58)));
			Up += Top*FMath::Clamp(84.*Tooth+38.*Chip,-24.,26.);
			Hollow = float(FMath::Clamp(Deep/48.,0.,1.)*FMath::SmoothStep(.2,.5,Fall));
			return float(Up);
		}

		// (Hidden: a spot under the course's own ground or the tiles drawn from its heights)
		void Triangulate(otg::FGlbMesh& G, int32 InSide, FVector2D InCentre, double InHalf, TFunctionRef<bool(double,double)> Hidden)
		{
			Side = InSide;
			Centre = InCentre;
			Half = InHalf;
			const int32 Points = Side*Side;
			const bool bRefine = !Exposure.IsEmpty();
			if (bRefine)
			{
				Start.Init(INDEX_NONE,Points);
				Count.Init(0,Points);
				Base.SetNumUninitialized(Points);
				for (int32 K=0; K<Points; ++K) Base[K] = G.Positions[K].Y;
			}
			// (how strongly each added point is carved: the surveyed ones' own is Exposure)
			TArray<float> Added;
			auto Mix = [&](int32 A, int32 B, float T)
			{
				const float W = FMath::Lerp(A<Points ? Exposure[A] : Added[A-Points], B<Points ? Exposure[B] : Added[B-Points], T);
				const FVector3f P = FMath::Lerp(G.Positions[A],G.Positions[B],T);
				const FVector2f UV = FMath::Lerp(G.UVs[A],G.UVs[B],T);
				G.UVs.Add(UV);
				if (!G.Colors.IsEmpty())
				{
					const FLinearColor C = FMath::Lerp(G.Colors[A],G.Colors[B],T);
					G.Colors.Add(C);
				}
				Added.Add(W);
				return G.Positions.Add(P);
			};
			auto UnderCover = [&](const FVector3f& Lo, const FVector3f& Hi)
			{
				for (float V : {0.f,.5f,1.f})
					for (float U : {0.f,.5f,1.f})
						if (!Hidden(FMath::Lerp(Lo.X,Hi.X,U),FMath::Lerp(Lo.Z,Hi.Z,V))) return false;
				return true;
			};
			// The points along an edge, A to B: the first of Split-1 in a row from the lower corner, or none
			TMap<FIntPoint,int32> Shared;
			auto Edge = [&](int32 A, int32 B)
			{
				if ((Exposure[A]+Exposure[B])*.5f < .10f) return int32(INDEX_NONE);
				const FVector3f Delta = G.Positions[A]-G.Positions[B];
				if (FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Z)) < 42.f) return int32(INDEX_NONE);
				int32& First = Shared.FindOrAdd(FIntPoint(A,B),INDEX_NONE);
				if (First == INDEX_NONE)
				{
					First = G.Positions.Num();
					for (int32 K=1; K<Split; ++K) Mix(A,B,float(K)/Split);
				}
				return First;
			};
			for (int32 j=0; j<Side-1; ++j)
				for (int32 i=0; i<Side-1; ++i)
				{
					const int32 A=j*Side+i, B=A+1, C=A+Side, D=C+1;
					int32 North=INDEX_NONE, South=INDEX_NONE, West=INDEX_NONE, East=INDEX_NONE;
					if (bRefine && FMath::Max(FMath::Max(Exposure[A],Exposure[B]),FMath::Max(Exposure[C],Exposure[D])) >= .10f
						&& !UnderCover(G.Positions[A],G.Positions[D]))
					{
						North=Edge(A,B); South=Edge(C,D); West=Edge(A,C); East=Edge(B,D);
					}
					const int32 Cut = (North!=INDEX_NONE)+(South!=INDEX_NONE)+(West!=INDEX_NONE)+(East!=INDEX_NONE);
					if (!Cut)
					{
						G.Indices.Append({A,C,B,B,C,D});
						continue;
					}
					Start[A] = G.Indices.Num();
					if (Cut == 4)
					{
						int32 V[Split+1][Split+1];
						V[0][0]=A; V[0][Split]=B; V[Split][0]=C; V[Split][Split]=D;
						for (int32 K=1; K<Split; ++K)
						{
							V[0][K]=North+K-1; V[Split][K]=South+K-1; V[K][0]=West+K-1; V[K][Split]=East+K-1;
						}
						for (int32 Y=1; Y<Split; ++Y)
							for (int32 X=1; X<Split; ++X) V[Y][X] = Mix(V[Y][0],V[Y][Split],float(X)/Split);
						for (int32 Y=0; Y<Split; ++Y)
							for (int32 X=0; X<Split; ++X)
							{
								const int32 a=V[Y][X], b=V[Y][X+1], c=V[Y+1][X], d=V[Y+1][X+1];
								// (alternate diagonals: no grain across the face)
								if ((X+Y)&1) G.Indices.Append({a,c,d,a,d,b});
								else G.Indices.Append({a,c,b,b,c,d});
							}
					}
					else
					{
						// The edge of the refined land: a fan from the middle to whatever is round it
						TArray<int32,TInlineAllocator<4*Split>> Ring;
						auto Along = [&](int32 From, int32 First, bool bBack)
						{
							Ring.Add(From);
							if (First != INDEX_NONE)
								for (int32 K=0; K<Split-1; ++K) Ring.Add(First+(bBack ? Split-2-K : K));
						};
						Along(A,West,false); Along(C,South,false); Along(D,East,true); Along(B,North,true);
						const int32 Middle = Mix(B,C,.5f);
						for (int32 K=0; K<Ring.Num(); ++K)
							G.Indices.Append({Middle,Ring[K],Ring[(K+1)%Ring.Num()]});
					}
					Count[A] = G.Indices.Num()-Start[A];
				}
			if (bRefine)
			{
				ParallelFor(G.Positions.Num(),[&](int32 K)
				{
					const float W = K<Points ? Exposure[K] : Added[K-Points];
					if (W <= 0.f) return;
					FVector3f& P = G.Positions[K];
					const FVector2D Q(P.X,P.Z);
					float Hollow = 0.f;
					const float Up = Carve(Q,Hollow);
					P.Y = FMath::Lerp(P.Y,float(Smooth(Q)),W)+W*Up;
					// Soil, shade and old snow gather in the gullies (UV0.x, or red: SummitSnow)
					const float Shelter = FMath::Clamp(G.UVs[K].X*(1.f-.5f*W)+W*.75f*Hollow,0.f,1.f);
					G.UVs[K].X = Shelter;
					if (!G.Colors.IsEmpty()) G.Colors[K].R = Shelter;
				});
				UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Mountain relief: %d extra vertices"), Added.Num());
			}
		}

		// A crown on a refined cell must follow the drawn triangles, including
		// their slope. The original grid still locates the cell in constant time.
		void FitRoot(const otg::FGlbMesh& G, int32 A, FVector3f& Root, FVector2D& Grade) const
		{
			if (Start.IsEmpty() || Start[A] == INDEX_NONE) return;
			for (int32 T=Start[A]; T<Start[A]+Count[A]; T+=3)
			{
				const FVector3f& P=G.Positions[G.Indices[T]];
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
		const TArray<FLandLayer>& Photos, FVector2D Centre, FPeakDetail& Peaks,
		TFunctionRef<double(FVector2D)> FromCourse)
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
				const double Clear = !Peaks.Exposure.IsEmpty() && H[K]>240.f && Dry>0. ? FromCourse(FVector2D(P.X,P.Z)) : 0.;
				if (Clear>180.)
				{
					const FVector2D Q = FVector2D(P.X,P.Z)-Centre;
					const double Distance = Q.Size();
					// A crest can have a level tangent and two steep flanks.
					const float Crest = FMath::Max(West-East,North-South);
					const float Grade = FMath::Max(Slope,.95f*Crest);
					const double W = Dry*FMath::SmoothStep(180.,620.,Clear)
						* FMath::SmoothStep(240.f,710.f,H[K]) * FMath::SmoothStep(.14f,.50f,Grade)
						* (1.-FMath::SmoothStep(9000.,16500.,Distance));
					if (W>0.)
						for (const FLandLayer& Layer : Photos)
							if (const uint8* C = Layer.At(Q))
							{
								// (a steep face with no trees is rock: in the mountain's shade it's blue in
								// the photo, and the cover map has it as water)
								const float Bare = FMath::Max(FMath::Max(C[0],C[3])/255.f,FMath::SmoothStep(.35f,.70f,Slope));
								const float Open = 1.f-FMath::SmoothStep(28.f,164.f,float(C[2]));
								Peaks.Exposure[K] = W*Open*(.45f+.55f*Bare);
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

	// Project into the actual render triangle. The quadratic spacing selects
	// the cell, while the vertex positions give exact barycentric weights.
	struct FSiteGround
	{
		FVector3f Root, Normal;
		FVector2D Grade;
	};

	bool SampleSite(const otg::FGlbMesh& G, int32 Grid, double Half, const FPeakDetail& Peaks,
		FVector2D Centre, FVector2D Q, FSiteGround& Site)
	{
		if (FMath::Max(FMath::Abs(Q.X),FMath::Abs(Q.Y))>=Half) return false;
		auto Cell = [=](double D) { return FMath::Min(Grid-1,int32((1.+FMath::Sign(D)*FMath::Sqrt(FMath::Abs(D)/Half))*(Grid*.5))); };
		const int32 A=Cell(Q.Y)*(Grid+1)+Cell(Q.X), B=A+1, C=A+Grid+1;
		const FVector3f& O=G.Positions[A];
		const float StepX=G.Positions[B].X-O.X, StepZ=G.Positions[C].Z-O.Z;
		if (StepX<.01f || StepZ<.01f) return false;
		const float U=(Centre.X+Q.X-O.X)/StepX, V=(Centre.Y+Q.Y-O.Z)/StepZ;
		const bool First=U+V<=1;
		const int32 K=First ? A : C+1, I=First ? B : C, J=First ? C : B;
		const float X=First ? U : 1-U, Z=First ? V : 1-V;
		if (G.UVs[K].Y<.95f) return false;
		const FVector3f& P=G.Positions[K];
		const FVector3f Dx=G.Positions[I]-P, Dz=G.Positions[J]-P;
		Site.Root=P+Dx*X+Dz*Z;
		Site.Grade=FVector2D(Dx.Y/Dx.X,Dz.Y/Dz.Z);
		Peaks.FitRoot(G,A,Site.Root,Site.Grade);
		Site.Normal=(G.Normals[K]*(1-X-Z)+G.Normals[I]*X+G.Normals[J]*Z).GetSafeNormal();
		return true;
	}

	// One low-detail mesh for likely rooftops with varied ridge directions,
	// pitch and wall heights.
	void RoofBlock(otg::FGlbMesh& G, FVector3f Base, float Angle, float L, float W, float H, float Pitch, float Tint,
		TFunctionRef<bool(FVector2D,float&)> GroundAt)
	{
		const FVector3f X(FMath::Cos(Angle)*L,0,FMath::Sin(Angle)*L);
		const FVector3f Z(-FMath::Sin(Angle)*W,0,FMath::Cos(Angle)*W);
		// A centre sample alone misses a bank underneath the downhill
		// wall. Fit the corners and wall midpoints to the drawn triangles.
		float Low=Base.Y,High=Base.Y;
		for (int32 I=-1; I<=1; ++I)
			for (int32 J=-1; J<=1; ++J)
			{
				const FVector3f P=Base+X*float(I)+Z*float(J);
				float Y;
				if (!GroundAt(FVector2D(P.X,P.Z),Y)) return;
				Low=FMath::Min(Low,Y);
				High=FMath::Max(High,Y);
			}
		if (High-Low>3.5f) return;
		H+=.4f*(High-Base.Y);
		const FVector3f Up(0,H,0), Ridge(0,H+Pitch,0), Foot(0,Low-Base.Y-1.5f,0);
		auto Face=[&](FVector3f A,FVector3f B,FVector3f C,FVector3f D,float Type)
		{
			const int32 K=G.Positions.Num();
			const FVector3f N=FVector3f::CrossProduct(B-A,C-A).GetSafeNormal();
			const bool Triangle=C==D;
			const FVector3f Points[]={A,B,C,D};
			for (int32 I=0; I<(Triangle ? 3 : 4); ++I)
			{
				G.Positions.Add(Base+Points[I]);
				G.Normals.Add(N);
				G.UVs.Emplace(Type,Tint);
			}
			G.Indices.Append({K,K+1,K+2});
			if (!Triangle) G.Indices.Append({K,K+2,K+3});
		};
		for (float Sign : {-1.f,1.f})
		{
			const FVector3f A=Sign*X,B=Sign*Z;
			Face(B-A+Foot,B+A+Foot,B+A+Up,B-A+Up,0);
			Face(A+B+Foot,A-B+Foot,A-B+Up,A+B+Up,0);
			const FVector3f E=A*(1.f+.48f/L), F=B*(1.f+.48f/W);
			const FVector3f End=E*(Tint<.48f ? .58f : 1.f);
			const FVector3f Lip=Up-FVector3f(0,.34f,0);
			Face(F-E+Lip,F+E+Lip,F+E+Up,F-E+Up,1);
			Face(F+E+Lip,E-F+Lip,E-F+Up,E+F+Up,1);
			Face(F-E+Up,F+E+Up,End+Ridge,Ridge-End,1);
			Face(E+F+Up,E-F+Up,End+Ridge,End+Ridge,Tint<.48f ? 1.f : 0.f);
		}
	}

	UStaticMeshComponent* BuildSettlement(AOTGRuntimeCourse* Owner,const otg::FGlbMesh& Ground,
		int32 Grid,double Half,const FPeakDetail& Peaks,FVector2D Centre,FSiteMap& Sites,
		TFunctionRef<bool(double,double)> IsCourse)
	{
		const int32 S=Sites.Map.W;
		if (!S) return nullptr;
		UMaterialInterface* Mat=Load<UMaterialInterface>(TEXT("M_FarBuildings"));
		if (!Mat) return nullptr;
		const UOTGCourseData& Data=*Owner->CourseData();
		TArray<FBox2D> Existing;
		for (const FOTGSolid& Solid : Data.Solids)
		{
			FBox2D Box(ForceInit);
			for (FVector2D P : Solid.Footprint) Box+=FVector2D(P.X-Data.HeightX0,Data.HeightZ1-P.Y);
			if (Box.bIsValid) Existing.Add(Box.ExpandBy(24.));
		}
		const double Step=2*Sites.Half/S;
		otg::FGlbMesh Blocks;
		TSet<FIntPoint> Occupied;
		FRandomStream Rng(86532);
		int32 Count=0;
		// Random order prevents a large city using the budget in one corner.
		TArray<int32> Candidates;
		for (int32 K=0; K<S*S; ++K)
		{
			const uint8* P=Sites.Map.Pixels.GetData()+4*K;
			if (P[0]>95 && P[1]<112 && P[2]<24) Candidates.Add(K);
		}
		while (Candidates.Num() && Count<1800)
		{
			const int32 Pick=Rng.RandRange(0,Candidates.Num()-1), K=Candidates[Pick];
			Candidates.RemoveAtSwap(Pick,1,EAllowShrinking::No);
			const FVector2D Q=FVector2D(K%S+.5-S*.5,K/S+.5-S*.5)*Step, At=Centre+Q;
			if (Q.SizeSquared()<800.*800. || Q.SizeSquared()>5400.*5400. || IsCourse(At.X,At.Y)) continue;
			const FIntPoint Cell(FMath::FloorToInt(Q.X/12.),FMath::FloorToInt(Q.Y/12.));
			if (Occupied.Contains(Cell)) continue;
			FSiteGround Site;
			if (!SampleSite(Ground,Grid,Half,Peaks,Centre,Q,Site) || Site.Grade.SizeSquared()>.018 ||
				Site.Root.Y+Data.HeightBase>220.) continue;
			if (Existing.ContainsByPredicate([&](const FBox2D& B){return B.IsInside(At);})) continue;
			// Demand more potential roofs nearby and avoid the immediate bank.
			int32 Neighbours=0;
			bool Wet=false;
			const int32 Gap=FMath::Max(1,FMath::RoundToInt(13./Step));
			for (int32 Y=-2; Y<=2; ++Y)
				for (int32 X=-2; X<=2; ++X)
					if (const uint8* P=Sites.At(Q+FVector2D(X,Y)*(Gap*Step)))
					{
						Neighbours+=P[0]>80;
						if (FMath::Abs(X)<=1 && FMath::Abs(Y)<=1 && P[2]>58) Wet=true;
					}
			if (Wet || Neighbours<5) continue;
			// Align to a nearby road when there is one.
			float Angle=.7f*FMath::PerlinNoise2D(At/270.), Best=0;
			for (int32 I=0; I<8; ++I)
			{
				const float A=I*UE_PI/8;
				const FVector2D V(FMath::Cos(A),FMath::Sin(A)), N(-V.Y,V.X);
				for (double Side : {-18.,18.})
				{
					float Score=0;
					for (double T : {-16.,0.,16.})
						if (const uint8* P=Sites.At(Q+N*Side+V*T)) Score+=P[1];
					if (Score>Best && Score>245) { Angle=A; Best=Score; }
				}
			}
			const float Size=Rng.FRand();
			const int32 Before=Blocks.Indices.Num();
			RoofBlock(Blocks,Site.Root,Angle,5.f+4.f*Size,3.6f+2.f*Size,Rng.FRandRange(3.2f,6.8f),
				Size>.86f ? .65f : Rng.FRandRange(1.8f,3.45f),Rng.FRand(),
				[&](FVector2D P,float& Y)
				{
					FSiteGround Corner;
					if (!SampleSite(Ground,Grid,Half,Peaks,Centre,P-Centre,Corner)) return false;
					Y=Corner.Root.Y;
					return true;
				});
			if (Blocks.Indices.Num()==Before) continue;
			for (int32 J=-1; J<=1; ++J)
				for (int32 I=-1; I<=1; ++I) Occupied.Add(Cell+FIntPoint(I,J));
			const int32 Rad=FMath::CeilToInt(17./Step);
			for (int32 J=-Rad; J<=Rad; ++J)
				for (int32 I=-Rad; I<=Rad; ++I)
				{
					if (K%S+I<0 || K%S+I>=S || K/S+J<0 || K/S+J>=S) continue;
					uint8& Shade=Sites.Map.Pixels[4*(K+J*S+I)+3];
					Shade=FMath::Max(Shade,uint8(255*(1.-FMath::SmoothStep(5.,17.,Step*FMath::Sqrt(double(I*I+J*J))))));
				}
			++Count;
		}
		UE_LOG(LogOTGRuntimeCourse,Display,TEXT("Outlying buildings: %d estimated, %d mapped footprints protected"), Count,Existing.Num());
		if (!Count) return nullptr;
		UStaticMeshComponent* Comp=MeshFromGlb(Owner,Blocks,Data.LevelOrigin,0,false,Mat);
		Comp->SetCastShadow(false);
		return Comp;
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

	// Sample stand centres first, then place individual trees only for the
	// retained stands. Bound total geometry without truncating a dense forest.
	using FCrownGroups = TArray<FTransform>[FOTGForestMix::NumShapes];
	void BuildWoodland(FCrownGroups& Groups, const FVector& Origin, const otg::FGlbMesh& Ground, int32 Grid,
		FVector2D Centre, double Half, const TArray<FLandLayer>& Photos, TFunctionRef<bool(double, double)> IsCourse,
		TFunctionRef<bool(FVector2D,FSiteGround&)> FitMargin,
		otg::FPicture& Canopy, const FOTGForestMix& Forest, const FPeakDetail& Peaks,const FSiteMap& Sites,
		const FBox2D& Gardens,const otg::architecture::FGrounds* Yards, const FSceneryTiles* Scenery)
	{
		struct FCluster
		{
			FVector2D Offset;
			float Height, Density;
			FOTGForestMix::EShape Shape;
			const FLandLayer* Photo;
		};
		TArray<FCluster> Stands;
		FRandomStream Rand(61201), Trim(78523);
		constexpr double Inner = 350., ScaleM = 1900.;
		const double Reach = FMath::Min3(Half-60., Photos.Last().Half-60., 9600.);
		if (Reach <= Inner) return;
		// Sample more densely near the course. Uniform angle and log(r²+s²)
		// give a density proportional to 1/(r²+s²), without visible rings.
		const double Base = Inner*Inner + ScaleM*ScaleM;
		const double Range = FMath::Loge((Reach*Reach + ScaleM*ScaleM)/Base);
		constexpr int32 MaxStands = 96000;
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
			const bool bMargin = IsCourse(At.X, At.Y);
			if (const uint8* Site=Sites.At(Q))
				if (Site[2]>70 || Site[1]>100 || Site[3]>120) continue;
			FSiteGround Sample;
			if (!SampleSite(Ground,Grid,Half,Peaks,Centre,Q,Sample)) continue;
			if (bMargin && !FitMargin(At,Sample)) continue;
			if (Scenery) Scenery->Fit(At,Sample.Root,Sample.Grade,Sample.Normal);
			const FVector3f& Root=Sample.Root;
			const FVector2D& Grade=Sample.Grade;
			const double Slope = Grade.Size();
			if (Slope > 1.26) continue;
			const float Support = ForestSupport(*Photo,Q);
			const float Evidence = FMath::SmoothStep(61.f,202.f,float(Cover[2]));
			// Level valley floors can be thick forest. Use the procedural
			// clearings and slope preference mainly where the photo is mixed.
			const float Dense = Support*Evidence;
			const float Stand = FMath::Lerp(StandCover(At),1.f,.87f*Dense);
			const double Terrain = FMath::Lerp(bMargin ? .52 : FMath::SmoothStep(.015,.17,Slope),1.,double(Dense));
			const double Density = Terrain * Stand * Evidence * (1.-FMath::SmoothStep(.72,1.26,Slope))
				* (1.-FMath::SmoothStep(Reach*.77,Reach,D));
			if (Rand.FRand() >= Density) continue;
			const auto Grove = Forest.At(At,Root.Y);
			if (Grove.Alpine > 0 && Hash01(At.X,At.Y,74.) < Grove.Alpine) continue;
			const float Fringe = 1.f-FMath::SmoothStep(.06f,.65f,Dense);
			const float Height = Rand.FRandRange(13.f, 22.f) * (.57f + .43f * Stand) * Grove.Size
				* (1.f-Fringe*(.18f+.33f*Hash01(At.X,At.Y,46.)));
			const FCluster Cluster{Q,Height,Dense,Grove.Shape,Photo};
			// Reservoir sampling keeps coverage unbiased in all directions.
			if (++Seen <= MaxStands) Stands.Add(Cluster);
			else
			{
				const int32 Index = Trim.RandRange(0,Seen-1);
				if (Index < MaxStands) Stands[Index] = Cluster;
			}
		}
		if (Stands.IsEmpty()) return;
		// Paint a soft footprint beneath the retained patches. Their accumulated
		// cover darkens the forest floor, leaving real gaps and clearings open.
		constexpr int32 Resolution = 1024;
		constexpr double TexelsPerMetre = Resolution / 12000.;
		Canopy.W = Canopy.H = Resolution;
		Canopy.Channels = 1;
		Canopy.Pixels.SetNumZeroed(Resolution * Resolution);
		int32 Beyond = 0;
		int32 Count = 0;
		for (const FCluster& Stand : Stands)
		{
			const FVector2D Offset = Stand.Offset;
			const double Distance = Offset.Size();
			const int32 Trees = 2 + FMath::RoundToInt(3.f*Stand.Density);
			const double Spread = FMath::Lerp(9.,23.,FMath::SmoothStep(1200.,6800.,Distance));
			const double Rotation = Rand.FRand()*UE_TWO_PI;
			for (int32 K = 0; K < Trees; ++K)
			{
				const double Angle = Rotation + K*2.39996 + Rand.FRandRange(-.5f,.5f);
				const double Radius = K ? Spread*FMath::Sqrt((K-.65*Rand.FRand())/(Trees-1)) : 0.;
				const FVector2D Q = Offset + FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*Radius;
				const FVector2D P = Centre + Q;
				if ((Gardens.bIsValid && Gardens.IsInside(P)) || (Yards && Yards->InYard(P))) continue;
				const uint8* Edge = Stand.Photo->At(Q);
				if (!Edge || Edge[2]<62) continue;
				if (const uint8* Site=Sites.At(Q))
					if (Site[2]>70 || Site[1]>100 || Site[3]>120) continue;
				FSiteGround Site;
				if (!SampleSite(Ground,Grid,Half,Peaks,Centre,Q,Site)) continue;
				if (IsCourse(P.X,P.Y) && !FitMargin(P,Site)) continue;
				if (Scenery) Scenery->Fit(P,Site.Root,Site.Grade,Site.Normal);
				if (Site.Grade.SizeSquared()>1.26*1.26) continue;
				const double H = Stand.Height*(K ? Rand.FRandRange(.62f,1.08f) : 1.)/15.;
				const double W = H*Rand.FRandRange(.85f,1.32f);
				const FVector Root = Origin + FVector(P.X,P.Y,Site.Root.Y-.18)*100.;
				Groups[Stand.Shape].Emplace(FRotator(0,Rand.FRand()*360.,0),Root,FVector(W,W,H));
				++Count;
				if (Distance > 5100.) ++Beyond;
			}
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
		UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Distant woodland: %d instanced trees, %d beyond 5.1 km"), Count, Beyond);
	}
}

namespace
{
	struct FRealWoods { TArray<FTransform> Xfs; TArray<float> Tints; };

	float RealTreesReach()
	{
		const float Set = CVarRealTrees.GetValueOnGameThread();
		if (Set >= 0.f) return Set;
		constexpr float ByQuality[] = {0.f, 400.f, 800.f, 1500.f};
		return ByQuality[FMath::Clamp(Scalability::GetQualityLevels().FoliageQuality, 0, 3)];
	}

	// Takes the crowns near a hole out of the distant woods, and gives them back as the course's own tree
	// models, by mesh. The last part of the reach thins out, so there's no line where the simple ones start.
	TMap<UStaticMesh*, FRealWoods> TakeNearWoods(FCrownGroups& Groups, const FOTGForestMix& Forest, const UOTGCourseData& D, double Reach, int32 Most)
	{
		TMap<UStaticMesh*, FRealWoods> Out;
		if (Reach <= 0. || Most <= 0) return Out;
		// The holes, a point every 60 m at most, in land metres (east, south)
		TArray<FVector2D> Play;
		FBox2D Box(ForceInit);
		for (const FOTGHole& H : D.Holes)
		{
			auto Land = [&](const FVector& P) { return FVector2D(P.X-D.HeightX0, D.HeightZ1-P.Z); };
			const FVector2D Green = Land(H.GreenCenter);
			for (const auto& Tee : H.Tees)
			{
				const FVector2D From = Land(Tee.Value);
				const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FVector2D::Distance(From,Green)/60.), 1, 20);
				for (int32 K = 0; K <= Steps; ++K)
				{
					const FVector2D P = FMath::Lerp(From,Green,double(K)/Steps);
					if (Play.ContainsByPredicate([&](const FVector2D& Q) { return FVector2D::DistSquared(P,Q) < 25.*25.; })) continue;
					Play.Add(P);
					Box += P;
				}
			}
		}
		if (Play.IsEmpty()) return Out;
		Box = Box.ExpandBy(Reach);
		struct FNear { float Dist; int32 Shape, Index; };
		TArray<FNear> Near;
		for (int32 Shape = 0; Shape < FOTGForestMix::NumShapes; ++Shape)
			for (int32 I = 0; I < Groups[Shape].Num(); ++I)
			{
				const FVector2D P = FVector2D(Groups[Shape][I].GetLocation()-D.LevelOrigin)*.01;
				if (!Box.IsInside(P)) continue;
				double Best = FMath::Square(Reach*(.75+.25*Hash01(P.X,P.Y,91.)));
				bool bNear = false;
				for (const FVector2D& Q : Play)
					if (const double R = FVector2D::DistSquared(P,Q); R < Best) { Best = R; bNear = true; }
				if (bNear) Near.Add({float(FMath::Sqrt(Best)),Shape,I});
			}
		if (Near.Num() > Most)
		{
			// (a shorter reach, thinned out at its end as the full one is, rather than a sudden stop)
			Near.Sort([](const FNear& A, const FNear& B) { return A.Dist < B.Dist; });
			const double Fits = Near[Most].Dist;
			Near.SetNum(Most);
			Near.RemoveAllSwap([&](const FNear& N)
			{
				const FVector2D P = FVector2D(Groups[N.Shape][N.Index].GetLocation()-D.LevelOrigin)*.01;
				return N.Dist > Fits*(.75+.25*Hash01(P.X,P.Y,91.));
			});
		}
		TBitArray<> Taken[FOTGForestMix::NumShapes];
		for (int32 Shape = 0; Shape < FOTGForestMix::NumShapes; ++Shape) Taken[Shape].Init(false,Groups[Shape].Num());
		for (const FNear& N : Near)
		{
			int32 Shape = N.Shape;
			for (int32 K = 0; K < FOTGForestMix::NumShapes && Forest.Models[Shape].IsEmpty(); ++K)
				Shape = (Shape+1) % FOTGForestMix::NumShapes;
			const auto& Pool = Forest.Models[Shape];
			if (Pool.IsEmpty()) return Out;
			const FTransform& Crown = Groups[N.Shape][N.Index];
			const FVector At = Crown.GetLocation()-D.LevelOrigin;
			const FVector2D P = FVector2D(At)*.01;
			// (the crowns are 15 m tall at a scale of 1; the model as in BuildHillWoods)
			const double Height = 15.*Crown.GetScale3D().Z;
			int32 Best = FMath::Min(Pool.Num()-1,int32(Hash01(P.X,P.Y,37.)*Pool.Num()));
			for (int32 K = 0; K < Pool.Num(); ++K)
				if (FMath::Abs(Pool[K].HeightM-Height)+3. < FMath::Abs(Pool[Best].HeightM-Height)) Best = K;
			const auto& Model = Pool[Best];
			const double Scale = FMath::Clamp(Height/FMath::Max(.01,Model.HeightM),.32,1.55);
			const double Width = Scale*(.83+.31*Hash01(P.X,P.Y,12.));
			FRealWoods& Batch = Out.FindOrAdd(Model.Mesh);
			Batch.Xfs.Emplace(Crown.GetRotation(),Crown.GetLocation()-FVector(0,0,17),FVector(Width,Width,Scale));
			if (Model.bTint)
			{
				const float T = Forest.At(P,At.Z*.01).Warmth, Light = .89f+.20f*Hash01(P.X,P.Y,82.);
				Batch.Tints.Append({(.62f+.58f*T)*Light-1.f,(.83f+.29f*T)*Light-1.f,(1.16f-.38f*T)*Light-1.f,0.f});
			}
			Taken[N.Shape][N.Index] = true;
		}
		for (int32 Shape = 0; Shape < FOTGForestMix::NumShapes; ++Shape)
		{
			TArray<FTransform> Left;
			Left.Reserve(Groups[Shape].Num());
			for (int32 I = 0; I < Groups[Shape].Num(); ++I)
				if (!Taken[Shape][I]) Left.Add(Groups[Shape][I]);
			Groups[Shape] = MoveTemp(Left);
		}
		return Out;
	}
}

// Read the local colour before applying the course turf palette. A light
// green lawn can support a low border, but needs darker neighbouring crowns
// for trees. Pale paving, roofs and the dark paths in the export stay bare.
static void PlanBuildingYards(otg::architecture::FGrounds& Yards,const UOTGCourseData& Data,
	const otg::FPicture& Photo,double Land,const otg::FPicture* Paths,bool Banff)
{
	FBox2D Hotel(ForceInit);
	for (const FOTGSolid& Solid : Data.Solids)
	{
		if (Solid.Height<2.5 || Solid.Footprint.Num()<3) continue;
		const FBox2D Foot(Solid.Footprint);
		const FVector2D Size=Foot.GetSize(), NW(Foot.Min.X-Data.HeightX0,Data.HeightZ1-Foot.Max.Y);
		if (Banff && otg::architecture::FGrounds::HotelSize(Size))
		{
			Hotel=FBox2D(NW,NW+Size).ExpandBy(67.);
			continue;
		}
		// Leave a short margin at sheds, with a wider woodland transition
		// around the lodges. Bound work even if a footprint is malformed.
		if (Size.GetMax()>180.) continue;
		// Keep the residential survey local even on city courses.
		if (Yards.Cover.Num()>=300000) break;
		const double Margin=FMath::Clamp(2.2*Size.GetMax(),12.,Banff ? 146. : 25.);
		const FBox2D B=FBox2D(NW,NW+Size).ExpandBy(Margin);
		Yards.Plots.Add(B);
		const FIntPoint Lo=Yards.Cell(B.Min), Hi=Yards.Cell(B.Max);
		for (int32 Y=Lo.Y; Y<=Hi.Y; ++Y)
			for (int32 X=Lo.X; X<=Hi.X; ++X)
			{
				const FIntPoint Cell(X,Y);
				const FVector2D P(X*2.+1.,Y*2.+1.);
				if (P.X<4 || P.Y<4 || P.X>Land-4 || P.Y>Land-4 || Yards.Cover.Contains(Cell)) continue;
				FVector4f& V=Yards.Cover.Add(Cell,FVector4f(0,0,0,0));
				// RedrawPathMask later replaces the original map. Keep both
				// checks so a gravel-path pass can't erase a paved approach.
				if (Paths && Paths->W && Paths->H &&
					Paths->Pixels[int32(P.Y*Paths->H/Land)*Paths->W+int32(P.X*Paths->W/Land)]>72)
				{
					V.W=.83f;
					continue;
				}
				for (double Dx : {-1.,0.,1.})
					for (double Dy : {-1.,0.,1.})
					{
						const int32 U=int32((P.X+Dx)*Photo.W/Land), J=int32((P.Y+Dy)*Photo.H/Land);
						const uint8* C=Photo.Pixels.GetData()+4*(J*Photo.W+U);
						const double G=C[1];
						const double Leaf=FMath::SmoothStep(.018,.14,(G-FMath::Max(C[0],C[2]))/FMath::Max(G,28.))
							*FMath::SmoothStep(5.,31.,G-C[0])*(1.-FMath::SmoothStep(176.,226.,G));
						V.X+=Leaf/9.;
						V.Y+=Leaf*(1.-FMath::SmoothStep(68.,151.,G))/9.;
						const double Neutral=(1.-Leaf)*(1.-FMath::SmoothStep(9.,28.,FMath::Abs(double(C[2])-C[0])));
						const double Pale=FMath::SmoothStep(120.,174.,G);
						V.Z+=Neutral*(1.-Pale)*FMath::SmoothStep(40.,77.,G)/9.;
						V.W+=Pale*(1.-Leaf)/9.;
					}
			}
	}
	FRandomStream Seed(326492);
	for (const auto& Entry : Yards.Cover)
	{
		const FIntPoint K=Entry.Key;
		if (Entry.Value.X<.20f || Seed.FRand()>.33f) continue;
		const FVector2D P(2.*K.X+Seed.FRand()*2.,2.*K.Y+Seed.FRand()*2.);
		if (Hotel.bIsValid && Hotel.IsInside(P)) continue;
		float Stand=0;
		for (const FIntPoint D : {FIntPoint(2,0),FIntPoint(-2,0),FIntPoint(0,2),FIntPoint(0,-2)})
			if (const auto* Neighbour=Yards.Cover.Find(K+D)) Stand+=Neighbour->Y;
		Yards.Candidates.Emplace(P.X,P.Y,Entry.Value.Y*(.25f+.75f*FMath::SmoothStep(.35f,2.4f,Stand)));
	}
	// Share the instance budget fairly among sites of different sizes.
	for (int32 I=Yards.Candidates.Num()-1; I>0; --I) Yards.Candidates.Swap(I,Seed.RandRange(0,I));
}

// The detailed mesh extends several tiles beyond the playing boundary. Read
// the finer aerial photo while it is available, keeping just promising sites.
void FOTGCourseFarLand::PlanHills(const otg::FPicture& Photo)
{
	HillSites.Reset();
	RockCells.Reset();
	auto& Garden=Course->Props.GardenSites;
	Garden.Reset();
	auto& Yards=Course->Props.BuildingYards;
	Yards.Reset();
	const UOTGCourseData* D = Course->Data;
	const double LandM = Course->LandCm * .01;
	if (!CVarFarDetail.GetValueOnGameThread() || otg::prefs::Cartoon() || !D || otg::range::IsRange(D)
		|| LandM < 64 || Photo.W < 16 || Photo.H < 16 || Photo.Channels != 4
		|| D->SurfaceRes <= 0 || D->Surfaces.IsEmpty() || D->Surfaces.Num() != int64(D->SurfaceW) * D->SurfaceH) return;

	// Yard planting also works on detailed tiles without a distant survey.
	const bool Banff=D->CourseId.Contains(TEXT("Banff_Springs")) || D->CourseName.Contains(TEXT("Banff Springs"));
	if (!D->Solids.IsEmpty() && !FParse::Param(FCommandLine::Get(),TEXT("oldhouses")))
	{
		Yards=MakeShared<otg::architecture::FGrounds>();
		PlanBuildingYards(*Yards,*D,Photo,LandM,Course->MaskPixels.Find(TEXT("path")),Banff);
	}
	if (!FPaths::FileExists(FPaths::Combine(D->ExportDir,TEXT("farland.json")))) return;
	if (Banff && Yards)
	{
		for (const FOTGSolid& Solid : D->Solids)
		{
			const FBox2D Foot(Solid.Footprint);
			if (!Foot.bIsValid || !otg::architecture::FGrounds::HotelSize(Foot.GetSize())) continue;
			const FVector2D NW(Foot.Min.X-D->HeightX0,D->HeightZ1-Foot.Max.Y);
			FRandomStream Seed(37921);
			for (int32 I=0; I<9500; ++I)
			{
				const double X=NW.X+Seed.FRandRange(-113.f,326.f);
				const double Y=NW.Y+Seed.FRandRange(-129.f,347.f);
				if (X<6 || X>LandM-6 || Y<6 || Y>LandM-6) continue;
				double Green=0., Wood=0.;
				for (double Dx : {-3.,0.,3.})
					for (double Dy : {-3.,0.,3.})
					{
						const int32 U=int32((X+Dx)*Photo.W/LandM), V=int32((Y+Dy)*Photo.H/LandM);
						const uint8* C=Photo.Pixels.GetData()+4*(V*Photo.W+U);
						const double G=C[1];
						const double Leaf=FMath::SmoothStep(.04,.20,(G-FMath::Max(C[0],C[2]))/FMath::Max(24.,G));
						Green+=Leaf;
						Wood+=Leaf*(1.-FMath::SmoothStep(62.,137.,G));
					}
				// Keep a few lighter sites for shrubs on the garden margins.
				// Taper the extra planting into the surrounding forest.
				const double Edge=FMath::Max(FMath::Abs(X-NW.X-106.)/219.,FMath::Abs(Y-NW.Y-109.)/238.);
				if (Green>1.15 && Seed.FRand()>FMath::SmoothStep(.73,1.,Edge))
					Garden.Emplace(X,Y,Wood/9.);
			}
			break;
		}
	}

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
		if (Slope > 1.65) continue;
		// Bright green vegetation can be almost white in the coarser photo.
		// Sample a neighbourhood to reject isolated colour and blue water.
		double Green = 0, DarkGreen = 0;
		for (double Oz : {-5., 0., 5.})
			for (double Ox : {-5., 0., 5.})
			{
				const int32 A = int32((X + Ox) * Photo.W / LandM), B = int32((Z + Oz) * Photo.H / LandM);
				const uint8* Pixel = &Photo.Pixels[(B * Photo.W + A) * 4];
				const double G = Pixel[1];
				const double Leaf = FMath::SmoothStep(5., 21., G - Pixel[2]) * FMath::SmoothStep(-10., 6., G - Pixel[0])
					* (1. - FMath::SmoothStep(180., 235., G));
				Green += Leaf;
				DarkGreen += Leaf * (1. - FMath::SmoothStep(89., 147., G));
			}
		const float Cover = StandCover(FVector2D(X, Z)) * FMath::SmoothStep(.12, .60, Green / 9.);
		// Continue strongly wooded slopes through flat, unplayable valley
		// margins. Keep the existing hillside random stream stable.
		const double Hillside = FMath::SmoothStep(.12, .33, Slope);
		const double Density = Cover * FMath::Max(Hillside, .60*FMath::SmoothStep(.35,.78,DarkGreen/9.))
			* (1. - FMath::SmoothStep(1.2, 1.65, Slope));
		if ((Slope<.12 ? Hash01(X,Z,27.) : Rand.FRand()) < Density) HillSites.Add(FVector3f(X, Z, Cover));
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
	if (const auto* Site=FOTGScenery::For(Course)) Stone=Site->RegionalStone(Stone);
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
void FOTGCourseFarLand::PaintPlacedRoads(const otg::FPicture& Road, const otg::FPicture& Before)
{
	if (!MarginBase.IsValid() || MarginStep <= 0 || Road.W <= 0 || Road.Pixels.Num() != Before.Pixels.Num()) return;
	const double Land = Course->LandCm / 100.0;
	otg::FPicture Map = *MarginBase;
	int32 On = 0;
	for (int32 j = 0; j < Map.H; j++)
		for (int32 i = 0; i < Map.W; i++)
		{
			const double X = (i + 0.5) * MarginStep - MarginReach, Y = (j + 0.5) * MarginStep - MarginReach;
			if (X < 0 || Y < 0 || X >= Land || Y >= Land) continue;
			const int32 R = int32(Y * Road.H / Land) * Road.W + int32(X * Road.W / Land);
			if (Road.Pixels[R] <= Before.Pixels[R]) continue;
			uint8* Out = Map.Pixels.GetData() + 4 * (j * Map.W + i);
			const double Edge = (Road.Pixels[R] / 255.0 - 0.5) * 6.0;   // (metres in from its edge)
			if (Course->Ground.GroundDrawnAt(X * 100.0, Y * 100.0))
			{
				// (the course's ground: this picture cleared from over the road painted in it)
				if (!Out[3]) continue;
				Out[3] = uint8(Out[3] * (1.0 - FMath::Clamp(Edge / MarginStep + 1.0, 0.0, 1.0)));
			}
			else
			{
				// (the land round it has no road of its own: the asphalt, as the map's roads there)
				const float A = FMath::SmoothStep(64.f, 168.f, float(Road.Pixels[R]));
				const float Asphalt[3] = { 1020 * 0.058f, 1020 * 0.055f, 1020 * 0.052f };
				for (int32 c = 0; c < 3; c++) Out[c] = uint8(FMath::Lerp(float(Out[c]), Asphalt[c], A));
				Out[3] = FMath::Max(Out[3], uint8(248 * A));
			}
			On++;
		}
	if (!On && !bMarginPainted) return;
	bMarginPainted = On > 0;
	UTexture2D* T = otg::MakeTexture(Map, otg::ETexKind::Data, Course);
	if (!T) return;
	Course->Textures.Add(TEXT("TerrainMargin"), T);
	for (UMaterialInstanceDynamic* M : { Course->GroundMat.Get(), FarMat.Get() })
		if (M) M->SetTextureParameterValue(TEXT("TerrainMargin"), T);
}

void FOTGCourseFarLand::UpdateForestFloor()
{
	if (!Course->GroundMat || Course->LandCm <= 0.) return;
	const auto* Hills = Course->MaskPixels.Find(TEXT("HillFloor"));
	const auto* Woods = Course->MaskPixels.Find(TEXT("woods"));
	const auto& Data = *Course->Data;
	const bool Local = Course->Scenery.IsValid() && CVarUndergrowth.GetValueOnGameThread() != 0;
	if (!Hills && !Local) return;
	// Keep one ground sampler. The linear texture carries duff, needle
	// cover and exposed soil in RGB. Its red channel also thins the grass.
	const int32 N = FMath::Clamp(FMath::CeilToInt32(Course->LandCm/85.),32,3072);
	const double Step = Course->LandCm/N;
	otg::FPicture Floor, Shade;
	Floor.W = Floor.H = Shade.W = Shade.H = N;
	Floor.Channels = 4;
	Shade.Channels = 1;
	Floor.Pixels.SetNumZeroed(N*N*4);
	Shade.Pixels.SetNumZeroed(N*N);
	auto At = [N](const otg::FPicture* M, int32 X, int32 Y) -> uint8
	{
		if (!M || !M->W || !M->H) return 0;
		return M->Pixels[((2*Y+1)*M->H/(2*N))*M->W + (2*X+1)*M->W/(2*N)];
	};
	if (Local)
		for (const auto& T : Course->Trees.DrawnTrees)
		{
			if (T.H < 390. || !T.Mesh) continue;
			const FVector2D Trunk(T.Base-Data.LevelOrigin);
			const otg::wood::FSite Site(Trunk,T.H,T.Kind);
			const double Radius = FMath::Clamp(T.CrownR*.74,140.,590.) * (.57+.43*Site.Maturity);
			const double Drop = Site.Palm ? .36 : Site.Conifer ? 1. : .83;
			const FVector2D Centre = Trunk/Step;
			const int32 Reach = FMath::CeilToInt(Radius*1.25/Step);
			const int32 X0 = FMath::FloorToInt(Centre.X), Y0 = FMath::FloorToInt(Centre.Y);
			for (int32 Y=FMath::Max(0,Y0-Reach); Y<=FMath::Min(N-1,Y0+Reach); ++Y)
				for (int32 X=FMath::Max(0,X0-Reach); X<=FMath::Min(N-1,X0+Reach); ++X)
				{
					const FVector2D P(X+.5,Y+.5);
					const double D = FVector2D::Distance(P,Centre)*Step;
					if (D > Radius*1.25) continue;
					const double Broken = D*(1.+.32*FMath::PerlinNoise2D(P*(Step/290.)));
					const double Soil = 1.-FMath::SmoothStep(22.,78.+83.*Site.Maturity,D);
					const double Leaf = Drop*(.51+.32*Site.Maturity+.15*Site.Stress)*(1.-FMath::SmoothStep(.17,1.07,Broken/Radius));
					uint8* Bgra = &Floor.Pixels[(Y*N+X)*4];
					Bgra[0] = FMath::Max(Bgra[0],uint8(255.*Soil));
					if (Site.Conifer) Bgra[1] = FMath::Max(Bgra[1],uint8(255.*Leaf));
					Bgra[2] = FMath::Max(Bgra[2],uint8(255.*FMath::Max(Soil,Leaf)));
				}
		}
	for (int32 I=0; I<N*N; ++I)
	{
		uint8* Bgra = &Floor.Pixels[4*I];
		Bgra[3] = 255;
		const int32 X = I%N, Y = I/N;
		const uint8 Hill = At(Hills,X,Y), Stand = At(Woods,X,Y);
		if (!Hill && !Stand && !Bgra[2]) continue;
		const double East = (X+.5)*Step*.01, South = (Y+.5)*Step*.01;
		const auto Lie = otg::Surface(Data.SurfaceCodeAt(Data.HeightX0+East,Data.HeightZ1-South));
		if (Lie==otg::Surface::None || Lie==otg::Surface::Oob)
			Bgra[2] = FMath::Max3(Bgra[2],Hill,Stand);
		else if (Lie==otg::Surface::Native || Lie==otg::Surface::DeepRough)
			Bgra[2] = FMath::Max(Bgra[2],uint8(Stand*.44));
		else if (Lie==otg::Surface::Rough)
			Bgra[2] = uint8(Bgra[2]*.44 + Bgra[0]*.49);
		else Bgra[0] = Bgra[1] = Bgra[2] = 0;
		Shade.Pixels[I] = Bgra[2];
	}
	if (Course->Turf.Grass.IsValid()) Course->Turf.Grass->SetMask(TEXT("TreeShade"), Shade);
	Course->MaskPixels.Add(TEXT("TreeShade"),MoveTemp(Shade));
	if (UTexture2D* Map = otg::MakeTexture(Floor, otg::ETexKind::Data, Course))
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
		if (Course->Props.BuildingYards && Course->Props.BuildingYards->InYard(FVector2D(X,Z))) continue;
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
	TArray<UStaticMesh*> Shrubs, Stones, Margin;
	if (const otgkite::FPlant* Grass=otgkite::Plant(TEXT("kite_fieldgrass")))
		for (const TCHAR* Path : Grass->Meshes)
			if (UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,Path)) Margin.Add(Mesh);
	if (const otgkite::FPlant* Plants = otgkite::Plant(TEXT("gv_shrubs")))
		for (const TCHAR* Path : Plants->Meshes)
			if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, Path)) Shrubs.Add(Model);
	for (int32 K = 0; K < 3; ++K)
		if (UStaticMesh* Model = Find<UStaticMesh>(FString::Printf(TEXT("SM_Boulder_%d"), K))) Stones.Add(Model);
	TMap<UStaticMesh*, TArray<FTransform>> Groups;
	FRandomStream Scatter(12391);
	int32 BushCount = 0, StoneCount = 0, GrassCount=0;
	for (const FVector2D& Root : Roots)
	{
		const float Patch = FMath::PerlinNoise2D(Root/17.) + .45f*FMath::PerlinNoise2D(Root/5.);
		const bool bStone = Patch < -.21f;
		const bool bGrass=!bStone && Patch<.055f;
		const auto& Pool = bStone ? Stones : bGrass ? Margin : Shrubs;
		if (Pool.IsEmpty()) continue;
		const double Angle = Scatter.FRand() * UE_TWO_PI;
		const FVector2D Anchor = Root + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) *
			(bGrass ? Scatter.FRandRange(3.5f,7.f) : Scatter.FRandRange(1.6f,4.5f));
		const int32 Cluster = Scatter.RandRange(2, 5);
		for (int32 I = 0; I < Cluster; ++I)
		{
			if (bStone ? StoneCount >= 6000 : bGrass ? GrassCount>=8500 : BushCount >= 11500) break;
			const FVector2D P = Anchor + FVector2D(Scatter.FRandRange(-1.3f,1.3f), Scatter.FRandRange(-1.3f,1.3f));
			const FVector2D Cm = P * 100.;
			if (!Course->Ground.GroundDrawnAt(Cm.X, Cm.Y)) continue;
			const int32 U = int32(P.X / LandM * Floor->W), V = int32(P.Y / LandM * Floor->H);
			const uint8 Shade = Floor->Pixels[V*Floor->W + U];
			if (bGrass ? Shade>88 : (Shade<38 || (!bStone && Shade>228))) continue;
			const double H = Course->Ground.GroundAt(Cm.X,Cm.Y);
			if (Course->Water.bSea && H < Course->Water.SeaLevelM*100. + 260.) continue;
			UStaticMesh* Model = Pool[Scatter.RandRange(0,Pool.Num()-1)];
			const FVector Size = Model->GetBoundingBox().GetSize();
			const double Scale = bStone ? Scatter.FRandRange(12.f,52.f) / FMath::Max3(1.,Size.X,Size.Y)
				: (bGrass ? Scatter.FRandRange(38.f,76.f) : Scatter.FRandRange(44.f,134.f)) / FMath::Max(1.,Size.Z);
			const FVector Foot = Course->Data->LevelOrigin + FVector(Cm.X, Cm.Y, H - (bStone ? 3. : 8.));
			const double Aspect = bStone ? .57 + .43*Hash01(P.X,P.Y,47.) : 1.;
			Groups.FindOrAdd(Model).Emplace(FRotator(0., Scatter.FRand()*360., 0.), Foot,
				FVector(Scale, Scale * Aspect, Scale * (bStone ? .32+.39*Aspect : 1.)));
			if (bStone) ++StoneCount; else if (bGrass) ++GrassCount; else ++BushCount;
		}
	}
	// Boulder UVs carry cavity light and variation, which the ledge
	// material interprets as cavity light and the earth/moss blend.
	UMaterialInterface* Rock = Load<UMaterialInterface>(TEXT("M_HillRock"));
	if (const auto* Site=FOTGScenery::For(Course)) Rock=Site->RegionalStone(Rock);
	for (const auto& Group : Groups)
	{
		const bool bStone = Stones.Contains(Group.Key);
		auto* Set = Course->Instances(Group.Key, Group.Value, bStone ? 6500 : 16500, bStone ? 9500 : 23000, bStone ? 0 : 4);
		if (bStone && Rock) Set->SetMaterial(0, Rock);
		Set->SetEvaluateWorldPositionOffset(false);
	}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Hillside understory: %d shrubs, %d grass clumps and %d stones"), BushCount, GrassCount, StoneCount);
}

// Plant once the buildings, paths and both terrain surfaces are available.
// These instances are scenery only, separate from editable trees and ball collision.
void FOTGCourseProps::BuildGrounds(const otg::architecture::FGrounds& Site)
{
	const bool Hotel=Site.HotelBounds.bIsValid;
	const auto& Samples=Hotel ? GardenSites : Site.Candidates;
	const int32 TreeLimit=Hotel ? 950 : 1800;
	const int32 ShrubLimit=Hotel ? 1200 : 2100;
	const auto& Trees=Course->Trees;
	const auto& D=*Course->Data;
	const double Land=Course->LandCm*.01;
	const FOTGForestMix Forest(Trees,FOTGScenery::For(Course));
	FRandomStream Rand(Hotel ? 81929 : 18891);
	const auto& Masks=Course->MaskPixels;
	const otg::FPicture* KeepClear[]={Masks.Find(TEXT("path")),Masks.Find(TEXT("road")),
		Masks.Find(TEXT("water")),Masks.Find(TEXT("stream")),Masks.Find(TEXT("fairway")),
		Masks.Find(TEXT("green")),Masks.Find(TEXT("tee")),Masks.Find(TEXT("bunker"))};
	auto Free=[&](FVector2D P,double Buffer,bool Tree,double Wall)
	{
		if (P.X<4 || P.Y<4 || P.X>Land-4 || P.Y>Land-4 || Course->Pools.PavedAt(P.X*100.,P.Y*100.)) return false;
		if (Course->Water.bSea && BuildingGroundAt(P) < Course->Water.SeaLevelM + .5) return false;
		for (const auto& Walk : Site.Approaches)
			if (FMath::PointDistToSegmentSquared(FVector(P,0.),FVector(Walk.Key,0.),FVector(Walk.Value,0.)) < FMath::Square(Buffer+1.7)) return false;
		// Inside the hotel bounds the fitted wings supersede the old shell.
		if ((!Hotel || !Site.HotelBounds.IsInside(P)) && UnderHouse(P)) return false;
		if (!SurroundingHeight && !Course->Ground.GroundDrawnAt(P.X*100.,P.Y*100.)) return false;
		const otg::Surface S=otg::Surface(D.SurfaceCodeAt(D.HeightX0+P.X,D.HeightZ1-P.Y));
		// The clubhouse and maintenance buildings are tagged as rough.
		// Allow only a narrow ornamental border right at their foundations.
		const bool Rough=S==otg::Surface::Rough || S==otg::Surface::DeepRough;
		if (S!=otg::Surface::None && S!=otg::Surface::Oob && (Hotel || Tree || !Rough || Wall>4.5)) return false;
		if (!Hotel)
		{
			const auto* Evidence=Site.Cover.Find(Site.Cell(P));
			if (!Evidence || Evidence->X<(Rough ? .18f : .12f)) return false;
			if (Rough) Buffer=2.1;
		}
		for (const otg::FPicture* M : KeepClear)
		{
			if (!M || !M->W || !M->H) continue;
			const int32 K=int32(P.Y*M->H/Land)*M->W+int32(P.X*M->W/Land);
			if (M->Pixels.IsValidIndex(K) && M->Pixels[K]>127.-42.*Buffer) return false;
		}
		return true;
	};

	// Space the new crowns around the existing survey and hillside woods.
	TArray<FVector2D> Roots;
	const FVector2D Centre=Site.Wings[0].Mid;
	for (const auto& T : Trees.DrawnTrees)
	{
		const FVector2D P=FVector2D(T.Base-D.LevelOrigin)*.01;
		if (Hotel ? (P-Centre).SizeSquared()<400.*400. : Site.InYard(P)) Roots.Add(P);
	}
	TMap<UStaticMesh*,TArray<FTransform>> Groups;
	const otg::FPicture* HillFloor=Masks.Find(TEXT("HillFloor"));
	int32 Planted=0,Bushes=0;
	for (const FVector3f& SitePoint : Samples)
	{
		const FVector2D P(SitePoint.X,SitePoint.Y);
		const double Cover=SitePoint.Z;
		if (Rand.FRand()>.84*Cover || !Free(P,2.3,true,0.)) continue;
		if (HillFloor && HillFloor->W && HillFloor->H &&
			HillFloor->Pixels[int32(P.Y*HillFloor->H/Land)*HillFloor->W+int32(P.X*HillFloor->W/Land)]>62) continue;
		const double Wall=Site.Clearance(P);
		if (Wall<6.) continue;
		const double Height=Rand.FRandRange(10.f,20.f)*(.55+.5*Cover)*FMath::SmoothStep(-8.,22.,Wall);
		const double Spacing=FMath::Clamp(.32*Height,4.1,6.5);
		if (Roots.ContainsByPredicate([&](FVector2D R){return (P-R).SizeSquared()<Spacing*Spacing;})) continue;
		const double H=BuildingGroundAt(P);
		int32 Shape=Forest.At(P,H).Shape;
		// Smaller deciduous specimens soften the edge of the conifer stands.
		if (Wall<22 && Rand.FRand()<.55f) Shape=FOTGForestMix::Broad;
		for (int32 I=0; I<FOTGForestMix::NumShapes && Forest.Models[Shape].IsEmpty(); ++I)
			Shape=(Shape+1)%FOTGForestMix::NumShapes;
		const auto& Pool=Forest.Models[Shape];
		if (Pool.IsEmpty()) break;
		const auto& Model=Pool[Rand.RandRange(0,Pool.Num()-1)];
		const double Scale=FMath::Clamp(Height/FMath::Max(.1,Model.HeightM),.29,1.43);
		const double Width=Scale*Rand.FRandRange(.78f,1.02f);
		const FVector Root=D.LevelOrigin+FVector(P.X,P.Y,H-.28)*100.;
		Groups.FindOrAdd(Model.Mesh).Emplace(FRotator(0,Rand.FRand()*360.,0),Root,FVector(Width,Width,Scale));
		Roots.Add(P);
		if (++Planted>=TreeLimit) break;
	}
	for (const auto& Group : Groups)
	{
		const auto* Source=Trees.MeshComps.FindRef(Group.Key).Get();
		auto* C=Course->Instances(Group.Key,Group.Value,TreeCull[0],TreeCull[1],4);
		for (int32 I=0; I<Source->GetNumMaterials(); ++I) C->SetMaterial(I,Source->GetMaterial(I));
	}
	Groups.Reset();

	TArray<UStaticMesh*> Shrubs;
	if (CVarUndergrowth.GetValueOnGameThread())
		if (const auto* Plants=otgkite::Plant(TEXT("gv_shrubs")))
			for (const TCHAR* Path : Plants->Meshes)
				if (auto* Mesh=LoadObject<UStaticMesh>(nullptr,Path)) Shrubs.Add(Mesh);

	// Sweeps of low shrubs along the facade with openings at the doors,
	// looser groups on the transition between lawn and woodland.
	int32 Borders=0, RoughBorders=0;
	TArray<FVector2D> BushSites;
	auto Bed=[&](FVector2D Anchor,FVector2D Axis,int32 Count,double Size)
	{
		if (Shrubs.IsEmpty() || Bushes>=ShrubLimit) return;
		const FVector2D Across(-Axis.Y,Axis.X);
		auto* Model=Shrubs[Rand.RandRange(0,Shrubs.Num()-1)];
		const double ModelH=FMath::Max(1.,Model->GetBoundingBox().GetSize().Z);
		for (int32 I=0; I<Count && Bushes<ShrubLimit; ++I)
		{
			const double T=I-.5*(Count-1);
			const FVector2D P=Anchor+Axis*(T*Size)+Across*(Rand.FRandRange(-.65f,.65f)+.055*T*T);
			const double Wall=Site.Clearance(P);
			if (Wall<1.65 || !Free(P,1.35,false,Wall)) continue;
			if (!Hotel)
			{
				if (BushSites.ContainsByPredicate([&](FVector2D Q){ return (P-Q).SizeSquared()<.85; })) continue;
				BushSites.Add(P);
			}
			const bool Border=!Hotel && Wall<=4.5;
			if (Border)
			{
				++Borders;
				const auto Lie=otg::Surface(D.SurfaceCodeAt(D.HeightX0+P.X,D.HeightZ1-P.Y));
				if (Lie==otg::Surface::Rough || Lie==otg::Surface::DeepRough) ++RoughBorders;
			}
			const double Scale=(Border ? .91 : Size)*Rand.FRandRange(82.f,132.f)/ModelH;
			const FVector Root=D.LevelOrigin+FVector(P.X,P.Y,BuildingGroundAt(P)-.11)*100.;
			Groups.FindOrAdd(Model).Emplace(FRotator(0,Rand.FRand()*360.,0),Root,FVector(Scale,Scale,Scale*.87));
			++Bushes;
		}
	};
	for (const auto& W : Site.Wings)
	{
		const FVector2D Normal(-W.Axis.Y,W.Axis.X);
		for (double Sign : {-1.,1.})
		{
			if (W.HalfWidth>5.)
			{
				const FVector2D End=W.Mid+W.Axis*(Sign*(W.HalfLength+3.));
				for (double Side : {-1.,1.}) Bed(End+Normal*(Side*W.HalfWidth*.62),Normal,5,1.45);
			}
			for (double T=-W.HalfLength+3.; T<W.HalfLength; T+=Rand.FRandRange(9.f,15.f))
				Bed(W.Mid+W.Axis*T+Normal*(Sign*(W.HalfWidth+3.6)),W.Axis,8,1.35);
		}
	}
	for (const auto& P : Samples)
	{
		if (Bushes>=ShrubLimit || Shrubs.IsEmpty()) break;
		const FVector2D Q(P.X,P.Y);
		const double Wall=Site.Clearance(Q);
		if (Wall<5. || Wall>76. || Rand.FRand()>(Wall<27. ? .27 : .08)) continue;
		Bed(Q,FVector2D(1,0).GetRotated(Rand.FRand()*360.),Rand.RandRange(3,7),Rand.FRandRange(.95f,2.2f));
	}
	for (const auto& Group : Groups)
	{
		auto* C=Course->Instances(Group.Key,Group.Value,39000,59000,4);
		C->SetEvaluateWorldPositionOffset(false);
		if (!Hotel) Plantings.Add({C,Group.Value,Group.Value.Num()});
	}
	UE_LOG(LogOTGRuntimeCourse,Display,TEXT("%s grounds: %d aerial samples, %d trees, %d shrubs (%d low border plants, %d on rough)"),
		Hotel ? TEXT("Hotel") : TEXT("Building"),Samples.Num(),Planted,Bushes,Borders,RoughBorders);
}

// Which of the course square's tiles the land round it (farland.json's grid) can't follow: its points
// are tens of metres apart out there, and on a mountainside its triangles cut through the slope - the
// course's own ground stood out of it as a slab with a cliff for an edge (77 m at Banff), its trees
// floating over the land beside it. A tile strays where the grid, as BuildRealFarLand draws it on a
// left-out tile (3.95 m up), is more than 4 m off the real heights at two points or more; those, and
// the left-out tiles round them, are drawn from the course's heights in the land's material
// (FSceneryTiles). A drawn tile that strays with no course surface in it or next to it - kept only for
// being within reach of one: the foot of a mountain - goes to the land too, or the course's darker
// ground stood out on the slope as a patch with a straight edge.
void FOTGCourseFarLand::PlanSceneryTiles(const TArray<bool>& Surfaces)
{
	FOTGCourseGround& Ground = Course->Ground;
	const int32 N = Ground.TileCount;
	Ground.TileScenery.Reset();
	if (N <= 0 || Ground.TileKeep.Num() != N*N || Surfaces.Num() != N*N) return;
	if (!CVarSceneryTiles.GetValueOnGameThread() || !CVarFarDetail.GetValueOnGameThread() || otg::prefs::Cartoon() || otg::range::IsRange(Course->Data)) return;
	const FString Dir = Course->Data->ExportDir;
	const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Dir, TEXT("farland.json")));
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	const TSharedPtr<FJsonObject>* CentreObj = nullptr;
	if (!J.IsValid() || !J->TryGetObject(Obj) || !(*Obj)->TryGetObjectField(TEXT("centre"), CentreObj)) return;
	const double Cx = (*CentreObj)->GetNumberField(TEXT("x")), Cz = (*CentreObj)->GetNumberField(TEXT("z"));
	const double Half = (*Obj)->GetNumberField(TEXT("halfMetres"));
	const int32 Grid = int32((*Obj)->GetNumberField(TEXT("grid"))), Side = Grid + 1;
	TArray<uint8> Raw;
	if (Half <= 0 || Grid < 8 || !FFileHelper::LoadFileToArray(Raw, *FPaths::Combine(Dir, (*Obj)->GetStringField(TEXT("heights"))))
		|| Raw.Num() != Side * Side * int32(sizeof(float))) return;
	const float* Hts = reinterpret_cast<const float*>(Raw.GetData());
	auto S = [&](int32 I) { const double U = 2. * I / Grid - 1.; return U * FMath::Abs(U) * Half; };
	auto Cell = [&](double D) { return FMath::Clamp(int32((1. + FMath::Sign(D) * FMath::Sqrt(FMath::Abs(D) / Half)) * (Grid * .5)), 0, Grid - 1); };
	// (the grid's triangles as drawn - A C B, B C D - on a left-out tile)
	auto Far = [&](double X, double Z)
	{
		const int32 I = Cell(X - Cx), Jc = Cell(Z - Cz), A = Jc * Side + I;
		const double U = FMath::Clamp((X - Cx - S(I)) / FMath::Max(.01, S(I + 1) - S(I)), 0., 1.);
		const double V = FMath::Clamp((Z - Cz - S(Jc)) / FMath::Max(.01, S(Jc + 1) - S(Jc)), 0., 1.);
		const double H = U + V <= 1. ? Hts[A] + (Hts[A + 1] - Hts[A]) * U + (Hts[A + Side] - Hts[A]) * V
			: Hts[A + Side + 1] + (Hts[A + Side] - Hts[A + Side + 1]) * (1. - U) + (Hts[A + 1] - Hts[A + Side + 1]) * (1. - V);
		return H + 3.95;
	};
	const double LandM = Course->LandCm * .01, TileM = Ground.TileQuads * Course->Data->MetresPerSample;
	constexpr double StrayM = 4., EdgeM = 24.;
	const bool bSea = Course->Water.bSea;
	const double SeaM = Course->Water.SeaLevelM;
	TArray<bool> Stray;
	Stray.Init(false, N * N);
	ParallelFor(N * N, [&](int32 T)
	{
		const double X0 = (T % N) * TileM, Z0 = (T / N) * TileM;
		int32 Over = 0;
		for (double Z = Z0 + 4.; Z < FMath::Min(Z0 + TileM, LandM); Z += 8.)
			for (double X = X0 + 4.; X < FMath::Min(X0 + TileM, LandM); X += 8.)
			{
				// (the square's last few metres: the export didn't lower the land there)
				if (X < EdgeM || Z < EdgeM || X > LandM - EdgeM || Z > LandM - EdgeM) continue;
				const double Top = Ground.GroundAt(X * 100., Z * 100.) * .01;
				if (bSea && Top < SeaM + 1.) continue;
				if (FMath::Abs(Top - Far(X, Z)) > StrayM && ++Over >= 2) { Stray[T] = true; return; }
			}
	});
	auto Near = [&](const TArray<bool>& Of, int32 X, int32 Y)
	{
		for (int32 Dy = -1; Dy <= 1; ++Dy)
			for (int32 Dx = -1; Dx <= 1; ++Dx)
				if (X + Dx >= 0 && Y + Dy >= 0 && X + Dx < N && Y + Dy < N && Of[(Y + Dy) * N + X + Dx]) return true;
		return false;
	};
	int32 Handed = 0, Count = 0, Strays = 0;
	for (int32 Y = 0; Y < N; ++Y)
		for (int32 X = 0; X < N; ++X)
		{
			const int32 T = Y * N + X;
			Strays += Stray[T];
			if (Ground.TileKeep[T] && Stray[T] && !Near(Surfaces, X, Y)) { Ground.TileKeep[T] = false; ++Handed; }
		}
	// (and the left-out tiles round them: the grid's triangles reach a cell past a point)
	Ground.TileScenery.Init(false, N * N);
	for (int32 Y = 0; Y < N; ++Y)
		for (int32 X = 0; X < N; ++X)
		{
			const int32 T = Y * N + X;
			if (!Ground.TileKeep[T] && Near(Stray, X, Y)) { Ground.TileScenery[T] = true; ++Count; }
		}
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Ground: %d tiles where the land round it strays over %.0f m from the real heights - %d drawn in its material from the course's heights, %d of them handed over from the course's ground"),
		Strays, StrayM, Count, Handed);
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
	FSiteMap Sites;
	FTerrainMargin Margin;
	otg::FPicture MarginMap;
	FLinearColor MarginUV;
	const bool bBlend = bWoods && Course->GroundMat &&
		Course->GroundMat->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("MarginUV")), MarginUV) &&
		Base->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("MarginUV")), MarginUV);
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
			const double Extent=L->GetNumberField(TEXT("halfMetres"));
			if (bWoods && Photos.IsEmpty()) Sites.Read(Pixels,Extent);
			Photos.Add({ T, Extent, LandCover(Pixels) });
			if (bBlend && Photos.Num()==1 && Photos[0].Cover.W)
			{
				// Resolve the 2 m yard survey in the existing margin texture.
				if (Course->Props.BuildingYards && !Course->Props.BuildingYards->Plots.IsEmpty()) Margin.Size=2048;
				Margin.Measure(Course->Ground,*Course->Data,Course->LandCm*.01);
				MarginMap=Margin.Paint(Pixels,Photos[0],FVector2D(Cx,Cz),*Course->Data);
				if (Course->Props.BuildingYards)
					Margin.PaintYards(MarginMap,*Course->Props.BuildingYards,Course->Ground,Course->MaskPixels.Find(TEXT("road")),Course->LandCm*.01);
			}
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
			const bool bDrawn = bInSquare && Course->Ground.GroundDrawnAt(X * 100.0, Z * 100.0);
			const double Up = bInSquare && !bDrawn ? 3.95 : 0.0;
			double H = Hts[j * Side + i] + Rim + Up;
			// Ease the survey mesh under the tile skirts. Keep clearance
			// below drawn ground and never lift the interior into play.
			const double D = Margin.At(X,Z);
			if (bInSquare && D<FTerrainMargin::Reach)
			{
				const double Top = Course->Ground.GroundAt(X*100.,Z*100.)*.01;
				// On cliffs the two surveys can disagree by tens of metres.
				// Correct only the export offset, never reshape the ridge.
				const double Offset = Top-H-(bDrawn ? 4. : 0.);
				const double Fit = (1.-FMath::SmoothStep(1.,4.,FMath::Abs(Offset))) *
					(1.-FMath::SmoothStep(8.,FTerrainMargin::Reach,D));
				H += Fit * FMath::Clamp(Top-H-(bDrawn ? 1.5 : .15),-1.,2.5);
			}
			// (at or just over the sea's level: the open sea's - BuildSea - so a little under it)
			if (Course->Water.bSea && H < Course->Water.SeaLevelM + 0.5 && H > Course->Water.SeaLevelM - 3) H = Course->Water.SeaLevelM - 3;
			G.Positions.Add(FVector3f(X, H, Z));   // (the export's frame: x east, y up, z south)
			G.UVs.Add(bWorldUV ? FVector2f(0, 1) : FVector2f(.5 + (X - Cx) / (2 * Widest.Half), .5 + (Z - Cz) / (2 * Widest.Half)));
		}
	FPeakDetail PeakDetail;
	if (bWoods && CVarPeakDetail.GetValueOnGameThread()) PeakDetail.Exposure.SetNumZeroed(Side*Side);
	// Metres to the nearest tile of the course's own ground: the mountains are carved clear of it
	TArray<FBox2D> Kept;
	{
		const FOTGCourseGround& Land = Course->Ground;
		const double Tile = Land.TileQuads*Course->Data->MetresPerSample;
		for (int32 T = 0; T < Land.TileKeep.Num(); ++T)
			if (Land.TileKeep[T])
			{
				const FVector2D Lo(T%Land.TileCount*Tile, T/Land.TileCount*Tile);
				Kept.Add(FBox2D(Lo,Lo+FVector2D(Tile,Tile)));
			}
	}
	auto FromCourse = [&](FVector2D P)
	{
		double Best = 1e12;
		for (const FBox2D& B : Kept) Best = FMath::Min(Best,B.ComputeSquaredDistanceToPoint(P));
		return FMath::Sqrt(Best);
	};
	if (bDetail) ShapeHills(G, Hts, Side, Course->LandCm / 100., Course->Water.bSea, Course->Water.SeaLevelM,
		Photos, FVector2D(Cx, Cz), PeakDetail, FromCourse);
	const double TreeLimit = bWoods ? SummitSnow(G, Hts, Photos, FVector2D(Cx, Cz), *Course->Data) : 0.;
	G.Indices.Reserve(Grid * Grid * 6);
	PeakDetail.Triangulate(G,Side,FVector2D(Cx,Cz),Half,[&](double X, double Z)
	{
		return X >= 0. && Z >= 0. && X*100. < Course->LandCm && Z*100. < Course->LandCm &&
			(Course->Ground.GroundDrawnAt(X*100.,Z*100.) || Course->Ground.SceneryAt(X*100.,Z*100.));
	});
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
	// (the left-out tiles the grid can't follow: FSceneryTiles)
	FSceneryTiles Scenery{G, Grid, Side, Half, FVector2D(Cx,Cz), Course->Ground, Course->LandCm*.01,
		Course->Ground.TileQuads*Course->Data->MetresPerSample, Course->Water.bSea, Course->Water.SeaLevelM};
	if (!PeakDetail.Exposure.IsEmpty())
	{
		Scenery.Relief = [&PeakDetail](FVector2D P, float* Hollow) { return PeakDetail.Relief(P,Hollow); };
		Scenery.Uncarved = [&PeakDetail](FVector2D P) { return PeakDetail.Uncarved(P); };
	}
	const int32 NumScenery = Scenery.Plan(&G);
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
	if (MarginMap.W)
		if (UTexture2D* Edge = otg::MakeTexture(MarginMap,otg::ETexKind::Data,Course))
		{
			const FVector Origin=Course->Data->LevelOrigin*.01;
			MarginUV=FLinearColor(FTerrainMargin::Reach-Origin.X,FTerrainMargin::Reach-Origin.Y,
				1./(Margin.Step*MarginMap.W));
			Course->Textures.Add(TEXT("TerrainMargin"),Edge);
			for (UMaterialInstanceDynamic* Surface : {Course->GroundMat.Get(),M})
			{
				Surface->SetTextureParameterValue(TEXT("TerrainMargin"),Edge);
				Surface->SetVectorParameterValue(TEXT("MarginUV"),MarginUV);
			}
			MarginStep=Margin.Step; MarginReach=FTerrainMargin::Reach; FarMat=M; bMarginPainted=false;
			MarginBase=MakeShared<otg::FPicture>(MarginMap);
			UE_LOG(LogOTGRuntimeCourse,Display,TEXT("Terrain margin: %d pixels, %.2f m per pixel"),MarginMap.W,Margin.Step);
		}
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
	if (NumScenery)
	{
		otg::FGlbMesh Tiles;
		Scenery.Build(Tiles);
		UStaticMeshComponent* SC = MeshFromGlb(Course, Tiles, Course->Data->LevelOrigin, 0, !Tiles.Colors.IsEmpty(), M);
		SC->SetCastShadow(false);
		SC->bUseAsOccluder = false;
		SC->SetCullDistance(0);
		Course->Parts.Add(SC);
	}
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
		FOTGForestMix Forest(Course->Trees,FOTGScenery::For(Course));
		Forest.LimitM = TreeLimit;
		if (Forest.bVary)
			M->SetVectorParameterValue(TEXT("ForestMix"), FLinearColor(1.f, Forest.BroadFraction,
				TreeLimit > 0. ? Centre.Z+TreeLimit : 0.));
		if (Forest.bVary && TreeLimit > 0.)
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Estimated treeline: %.0f m above sea level"), TreeLimit + Course->Data->HeightBase + Course->Data->AltitudeM);
		if (UStaticMeshComponent* Buildings=BuildSettlement(Course,G,Grid,Half,PeakDetail,FVector2D(Cx,Cz),Sites,IsCourse))
		{
			if (UMaterialInstanceDynamic* Town=Buildings->CreateDynamicMaterialInstance(0)) SetHorizons(Town);
			Course->Parts.Add(Buildings);
		}
		if (Sites.Map.W)
			if (UTexture2D* LandUse=otg::MakeTexture(Sites.Map,otg::ETexKind::Data,Course))
			{
				Course->Textures.Add(TEXT("LandUse"),LandUse);
				M->SetTextureParameterValue(TEXT("LandUse"),LandUse);
				M->SetScalarParameterValue(TEXT("HasSites"),1.f);
				UE_LOG(LogOTGRuntimeCourse,Display,TEXT("Land use: %d pixels across %.0f metres"),Sites.Map.W,2*Sites.Half);
			}
		// Carry the satellite forest through the otherwise empty buffer on
		// both sides of a join. Check the full crown, including the ends.
		auto FitMargin = [&](FVector2D P, FSiteGround& Site)
		{
			if (!MarginMap.W || Margin.At(P.X,P.Y)>82.) return false;
			const int32 X=FMath::FloorToInt((P.X+Margin.Reach)/Margin.Step);
			const int32 Y=FMath::FloorToInt((P.Y+Margin.Reach)/Margin.Step);
			const int32 R=FMath::CeilToInt(15./Margin.Step);
			if (X<R || Y<R || X+R>=MarginMap.W || Y+R>=MarginMap.H) return false;
			for (int32 J=Y-R; J<=Y+R; ++J)
				for (int32 I=X-R; I<=X+R; ++I)
					if (!MarginMap.Pixels[4*(J*MarginMap.W+I)+3]) return false;
			const FVector2D Cm=P*100.;
			if (Course->Ground.GroundDrawnAt(Cm.X,Cm.Y))
			{
				auto H = [&](double Dx,double Dy){return Course->Ground.GroundAt(Cm.X+Dx,Cm.Y+Dy);};
				Site.Root.Y=H(0.,0.)*.01;
				Site.Grade=FVector2D(H(600.,0.)-H(-600.,0.),H(0.,600.)-H(0.,-600.))/1200.;
				Site.Normal=FVector3f(-Site.Grade.X,1.,-Site.Grade.Y).GetSafeNormal();
			}
			return true;
		};
		FBox2D Gardens(ForceInit);
		if (!Course->Trees.MeshComps.IsEmpty() && Course->Props.GardenSites.Num()>500)
		{
			for (const auto& P : Course->Props.GardenSites) Gardens+=FVector2D(P.X,P.Y);
			Gardens=Gardens.ExpandBy(-45.);
		}
		const auto* Yards=Course->Trees.MeshComps.IsEmpty() ? nullptr : Course->Props.BuildingYards.Get();
		if (UMaterialInterface* Foliage = Load<UMaterialInterface>(TEXT("M_FarWoods")))
		{
			FCrownGroups Groups;
			BuildWoodland(Groups, Course->Data->LevelOrigin, G, Grid, FVector2D(Cx,Cz), Half, Photos, IsCourse,
				FitMargin, Canopy, Forest, PeakDetail, Sites, Gardens, Yards, NumScenery ? &Scenery : nullptr);
			// The nearer ones as real trees, where Nanite draws every model they'd be
			bool bNanite = true;
			for (const auto& Pool : Forest.Models)
				for (const auto& Model : Pool) bNanite &= otg::vram::ByNanite(Course->Trees.MeshComps.FindRef(Model.Mesh));
			if (bNanite)
			{
				const double Reach = RealTreesReach(), T0 = FPlatformTime::Seconds();
				int32 Real = 0;
				for (const auto& Group : TakeNearWoods(Groups,Forest,*Course->Data,Reach,CVarRealTreesMax.GetValueOnGameThread()))
				{
					const UHierarchicalInstancedStaticMeshComponent* Source = Course->Trees.MeshComps.FindRef(Group.Key);
					auto* Set = Course->Instances(Group.Key,Group.Value.Xfs,900000,1050000,4);
					for (int32 I = 0; I < Source->GetNumMaterials(); ++I) Set->SetMaterial(I,Source->GetMaterial(I));
					Set->SetCastShadow(CVarRealTreesShadow.GetValueOnGameThread() != 0);
					Set->SetVisibleInRayTracing(false);
					if (!Group.Value.Tints.IsEmpty())
					{
						for (int32 I = 0; I < Group.Value.Xfs.Num(); ++I)
							Set->SetCustomData(I,MakeArrayView(Group.Value.Tints.GetData()+4*I,4),false);
						Set->MarkRenderStateDirty();
					}
					Real += Group.Value.Xfs.Num();
				}
				UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Distant woodland: %d real trees within %.0f m of a hole (%.0f ms)"), Real, Reach, (FPlatformTime::Seconds()-T0)*1000.);
			}
			auto* Woods = UMaterialInstanceDynamic::Create(Foliage,Course);
			if (Horizons[0] && Horizons[1]) SetHorizons(Woods);
			for (int32 Shape = 0; Shape < FOTGForestMix::NumShapes; ++Shape)
			{
				if (Groups[Shape].IsEmpty()) continue;
				auto* Mesh = otg::crowns::Build(Course,Woods,otg::crowns::EProfile(Shape));
				if (!Mesh) continue;
				auto* Trees = Course->Instances(Mesh,Groups[Shape],900000,1050000);
				Trees->SetCastShadow(false);
				Trees->SetVisibleInRayTracing(false);
				Trees->bUseAsOccluder = false;
				// (hundreds of thousands of trees without Nanite: each step to a simpler model sooner)
				Trees->SetLODDistanceScale(FMath::Clamp(CVarTreeDetail.GetValueOnGameThread(), .1f, 4.f));
			}
		}
		BuildHillRock();
		BuildHillWoods(Forest);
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
	// Save the surveyed triangles for the next two loading steps. Mapped
	// buildings are inside the course square, where peak subdivision is off.
	if (bWoods && (!Course->Data->Solids.IsEmpty() || !Course->Props.PavingEvidence.IsEmpty()))
	{
		TArray<float> Heights;
		Heights.Reserve(Side*Side);
		for (int32 K=0; K<Side*Side; ++K) Heights.Add(G.Positions[K].Y);
		Course->Props.SurroundingHeight = [Heights=MoveTemp(Heights),Grid,Side,Half,Cx,Cz](FVector2D P)
		{
			auto Axis = [=](double D, int32& Cell)
			{
				Cell = FMath::Clamp(int32((1.+FMath::Sign(D)*FMath::Sqrt(FMath::Abs(D)/Half))*(Grid*.5)),0,Grid-1);
				auto Coordinate = [=](int32 I)
				{
					const double U=2.*I/Grid-1.;
					return U*FMath::Abs(U)*Half;
				};
				const double A=Coordinate(Cell);
				return FMath::Clamp((D-A)/(Coordinate(Cell+1)-A),0.,1.);
			};
			int32 I,J;
			const double U=Axis(P.X-Cx,I), V=Axis(P.Y-Cz,J);
			const int32 A=J*Side+I, B=A+1, C=A+Side, D=C+1;
			return U+V<=1. ? Heights[A]*(1.-U-V)+Heights[B]*U+Heights[C]*V :
				Heights[D]*(U+V-1.)+Heights[B]*(1.-V)+Heights[C]*(1.-U);
		};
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
