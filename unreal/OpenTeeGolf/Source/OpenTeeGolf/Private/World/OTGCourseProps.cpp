// The runtime course's props (see OTGRuntimeCourse.h): cart paths, bridges, buildings and cars, and
// the path mask drawn again under the paths as built. (Houses: OTGHouses.cpp; cars: OTGCars.cpp.)

#include "World/OTGRuntimeCourse.h"
#include "World/OTGHotelGrounds.h"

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

// The cart paths as the course editor's quick update left them (paths_edit.json: [{ pts: [[x, z]], width }],
// course metres; OTGQuickUpdate.cpp), in the landscape's frame (cm from its north-west corner): each
// line's points and half its width. None: the export's paths stand (its mesh)
namespace
{
	struct FEditedPath { TArray<FVector2D> Pts; double HalfCm = 120; };
	TArray<FEditedPath> EditedPaths(const UOTGCourseData* D)
	{
		TArray<FEditedPath> Out;
		FString Text;
		TSharedPtr<FJsonValue> J;
		if (!D || !FFileHelper::LoadFileToString(Text, *FPaths::Combine(D->ExportDir, TEXT("paths_edit.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid() || J->Type != EJson::Array) return Out;
		for (const TSharedPtr<FJsonValue>& V : J->AsArray())
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if (!O.IsValid() || !O->TryGetArrayField(TEXT("pts"), P)) continue;
			FEditedPath E;
			E.HalfCm = FMath::Clamp(O->GetNumberField(TEXT("width")), 1.0, 8.0) * 50.0;
			for (const TSharedPtr<FJsonValue>& Q : *P)
			{
				const TArray<TSharedPtr<FJsonValue>>& A = Q->AsArray();
				if (A.Num() >= 2) E.Pts.Add(FVector2D((A[0]->AsNumber() - D->HeightX0) * 100.0, (D->HeightZ1 - A[1]->AsNumber()) * 100.0));
			}
			if (E.Pts.Num() >= 2) Out.Add(MoveTemp(E));
		}
		return Out;
	}
	double EditedPathDist(const FEditedPath& E, const FVector2D& Q)
	{
		double D = TNumericLimits<double>::Max();
		for (int32 k = 0; k + 1 < E.Pts.Num(); k++)
		{
			const FVector2D A = E.Pts[k], Dv = E.Pts[k + 1] - A;
			const double L = Dv.SizeSquared();
			const double T = L > 0 ? FMath::Clamp(FVector2D::DotProduct(Q - A, Dv) / L, 0.0, 1.0) : 0.0;
			D = FMath::Min(D, FVector2D::Distance(Q, A + Dv * T));
		}
		return D;
	}
}

// The cart paths' mask (the ground's paint, and no grass on them) drawn again from their own mesh:
// the export's is the course's surface map, a pixel a metre or so, blurred - its edges wandered in
// and out along a path. The mesh is the path's line at its width: straight, even edges.
// A distance field as the export's masks are: 0.5 on the edge, 3 m = 0.5.
void FOTGCourseProps::RedrawPathMask(const otg::FGlbMesh& G, const otg::architecture::FGrounds& Site, bool bAppend)
{
	otg::FPicture* P = Course->MaskPixels.Find(TEXT("path"));
	if (!P || !P->W || !Course->GroundMat || G.Indices.Num() < 3 || FParse::Param(FCommandLine::Get(), TEXT("oldpaths"))) return;
	const int32 W = P->W, H = P->H;
	const double Px = Course->LandCm / W, Py = Course->LandCm / H, Reach = 300.0;
	// (paths changed in the course editor: drawn from their lines - each its width, the same 0.5 edge)
	const TArray<FEditedPath> Edited = EditedPaths(Course->Data);
	if (Edited.Num() || FPaths::FileExists(FPaths::Combine(Course->Data->ExportDir, TEXT("paths_edit.json"))))
	{
		TArray<float> Sd;
		Sd.Init(float(-Reach), W * H);
		for (const FEditedPath& E : Edited)
		{
			FBox2D B(ForceInit);
			for (const FVector2D& Q : E.Pts) B += Q;
			B = B.ExpandBy(E.HalfCm + Reach);
			const int32 I0 = FMath::Max(0, FMath::FloorToInt(B.Min.X / Px)), I1 = FMath::Min(W - 1, FMath::CeilToInt(B.Max.X / Px));
			const int32 J0 = FMath::Max(0, FMath::FloorToInt(B.Min.Y / Py)), J1 = FMath::Min(H - 1, FMath::CeilToInt(B.Max.Y / Py));
			for (int32 j = J0; j <= J1; j++)
				for (int32 i = I0; i <= I1; i++)
				{
					float& V = Sd[j * W + i];
					V = FMath::Max(V, float(E.HalfCm - EditedPathDist(E, FVector2D((i + 0.5) * Px, (j + 0.5) * Py))));
				}
		}
		for (int32 q = 0; q < W * H; q++) P->Pixels[q] = uint8(FMath::Clamp(0.5 + Sd[q] / 600.0, 0.0, 1.0) * 255.0 + 0.5);
		Course->PackMasks(TEXT("path"));
		UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Paths: the mask drawn from the course editor's %d paths"), Edited.Num());
		return;
	}
	auto At = [&](int32 v) { const FVector3f& V = G.Positions[v]; return FVector2D(V.X * 100.0, V.Z * 100.0); };
	// the outline: the edges of one triangle only (vertices matched by place: a strip's are shared or not)
	auto Key = [&](int32 v) { const FVector2D A = At(v); return FIntPoint(FMath::RoundToInt(A.X), FMath::RoundToInt(A.Y)); };
	TMap<TPair<FIntPoint, FIntPoint>, int32> Edges;
	auto EdgeKey = [](FIntPoint A, FIntPoint B) { if (A.X > B.X || (A.X == B.X && A.Y > B.Y)) Swap(A, B); return TPair<FIntPoint, FIntPoint>(A, B); };
	for (int32 t = 0; t + 2 < G.Indices.Num(); t += 3)
		for (int32 k = 0; k < 3; k++) Edges.FindOrAdd(EdgeKey(Key(G.Indices[t + k]), Key(G.Indices[t + (k + 1) % 3])))++;
	TArray<float> Dist;
	Dist.Init(float(Reach), W * H);
	TArray<uint8> In;
	In.Init(0, W * H);
	// inside: each triangle's pixels
	for (int32 t = 0; t + 2 < G.Indices.Num(); t += 3)
	{
		const FVector2D A = At(G.Indices[t]), B = At(G.Indices[t + 1]), C = At(G.Indices[t + 2]);
		const double D = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
		if (FMath::Abs(D) < 1e-6) continue;
		const int32 I0 = FMath::Max(0, FMath::FloorToInt(FMath::Min3(A.X, B.X, C.X) / Px)), I1 = FMath::Min(W - 1, FMath::CeilToInt(FMath::Max3(A.X, B.X, C.X) / Px));
		const int32 J0 = FMath::Max(0, FMath::FloorToInt(FMath::Min3(A.Y, B.Y, C.Y) / Py)), J1 = FMath::Min(H - 1, FMath::CeilToInt(FMath::Max3(A.Y, B.Y, C.Y) / Py));
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++)
			{
				const double X = (i + 0.5) * Px, Y = (j + 0.5) * Py;
				const double U = ((B.X - X) * (C.Y - Y) - (C.X - X) * (B.Y - Y)) / D, V = ((C.X - X) * (A.Y - Y) - (A.X - X) * (C.Y - Y)) / D;
				if (U >= 0 && V >= 0 && U + V <= 1) In[j * W + i] = 1;
			}
	}
	// the distance to the outline, within 3 m of it
	int32 Outline = 0;
	for (const auto& E : Edges)
	{
		if (E.Value != 1) continue;
		Outline++;
		const FVector2D A(E.Key.Key), B(E.Key.Value);
		const int32 I0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.X, B.X) - Reach) / Px)), I1 = FMath::Min(W - 1, FMath::CeilToInt((FMath::Max(A.X, B.X) + Reach) / Px));
		const int32 J0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.Y, B.Y) - Reach) / Py)), J1 = FMath::Min(H - 1, FMath::CeilToInt((FMath::Max(A.Y, B.Y) + Reach) / Py));
		const FVector2D AB = B - A;
		const double L2 = FMath::Max(AB.SizeSquared(), 1e-6);
		for (int32 j = J0; j <= J1; j++)
			for (int32 i = I0; i <= I1; i++)
			{
				const FVector2D Q((i + 0.5) * Px, (j + 0.5) * Py);
				const double T = FMath::Clamp(FVector2D::DotProduct(Q - A, AB) / L2, 0.0, 1.0);
				float& Dv = Dist[j * W + i];
				Dv = FMath::Min(Dv, float(FVector2D::Distance(Q, A + AB * T)));
			}
	}
	for (int32 q = 0; q < W * H; q++)
	{
		const double S = (In[q] ? 1.0 : -1.0) * Dist[q] / 600.0;
		const uint8 Value=uint8(FMath::Clamp(0.5 + S, 0.0, 1.0) * 255.0 + 0.5);
		// Preserve complete approaches, including where they continue past
		// the garden. Union the signed distances of successive path meshes.
		P->Pixels[q]=bAppend ? FMath::Max(P->Pixels[q],Value) : Value;
	}
	Site.PaintWalks(P->Pixels,W,H,Course->LandCm*.01);
	Course->PackMasks(TEXT("path"));
	UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Paths: the mask drawn from their mesh (%d outline edges)"), Outline);
}

double FOTGCourseProps::BuildingGroundAt(FVector2D P) const
{
	if (SurroundingHeight && !Course->Ground.GroundDrawnAt(P.X*100.,P.Y*100.) && !Course->Ground.SceneryAt(P.X*100.,P.Y*100.))
		return SurroundingHeight(P);
	return Course->Ground.GroundAt(P.X*100.,P.Y*100.)*.01;
}

// The map's colour for a building can be a pure one ("yellow" for a sandy roof): on the export's plain
// blocks it glared. One that strong becomes a weathered tone of the same hue.
static void WeatherColours(otg::FGlbMesh& G)
{
	for (auto& Colour : G.Colors)
	{
		const FLinearColor Was(Colour);
		const FColor C = Was.ToFColorSRGB();
		const int32 Hi = FMath::Max3(C.R, C.G, C.B), Lo = FMath::Min3(C.R, C.G, C.B);
		if (Hi - Lo <= 125) continue;
		auto Tone = [&](uint8 V) { return uint8(FMath::RoundToInt(FMath::Min(Hi, 180) - 75.0 * (Hi - V) / (Hi - Lo))); };
		FLinearColor Now(FColor(Tone(C.R), Tone(C.G), Tone(C.B)));
		Now.A = Was.A;
		Colour = Now;
	}
}

void FOTGCourseProps::BuildProps()
{
	Course->Water.RedrawPondMasks();
	otg::architecture::FGrounds Site;
	if (!otg::prefs::Cartoon() && !FParse::Param(FCommandLine::Get(),TEXT("oldhouses")))
		if (UMaterialInterface* Building = Load<UMaterialInterface>(TEXT("M_Prop_building")))
		{
			otg::FGlbMesh Architecture;
			BuildArchitecture(Architecture,Site);
			if (Architecture.Indices.Num())
			{
				UStaticMeshComponent* C=MeshFromGlb(Course,Architecture,Course->Data->LevelOrigin,0,true,Building,true,true);
				Course->Parts.Add(C);
				TrackGlb(C,Architecture,MeshOwners);
			}
			MeshOwners.Empty();
		}
	const TSharedPtr<FJsonValue> J = ReadJson(FPaths::Combine(Course->Data->ExportDir, TEXT("props.json")));
	bool bHavePath=false;
	if (J.IsValid()) for (const TSharedPtr<FJsonValue>& V : J->AsArray())
	{
		const TSharedPtr<FJsonObject> P = V->AsObject();
		const FString Kind = P->GetStringField(TEXT("kind"));
		otg::FGlbMesh G;
		if (!otg::ReadGlb(FPaths::Combine(Course->Data->ExportDir, P->GetStringField(TEXT("file"))), G)) continue;
		const bool bPath = Kind.StartsWith(TEXT("path"));
		// The paths are painted in the ground (its path mask): their mesh is only wanted where it
		// leaves the ground - bridges, boardwalks. Lying on the ground, sunk a little, it pokes up
		// through it in patches (the ground's own triangles, and coarser ones further off, aren't
		// the path's): those triangles go
		if (bPath)
		{
			RedrawPathMask(G,Site,bHavePath);
			bHavePath |= G.Indices.Num()>=3;
			const int32 Before = G.Indices.Num() / 3;
			// (paths changed in the course editor: a bridge's deck kept only where one of them still runs)
			const TArray<FEditedPath> Edited = EditedPaths(Course->Data);
			const bool bEdited = Edited.Num() || FPaths::FileExists(FPaths::Combine(Course->Data->ExportDir, TEXT("paths_edit.json")));
			TArray<int32> Keep;
			for (int32 t = 0; t + 2 < G.Indices.Num(); t += 3)
			{
				bool bOff = false;
				for (int32 k = 0; k < 3 && !bOff; k++)
				{
					const FVector3f& Pv = G.Positions[G.Indices[t + k]];
					bOff = Pv.Y * 100.0 - Course->Ground.GroundAt(Pv.X * 100.0, Pv.Z * 100.0) > PathOffGroundCm;
				}
				if (bOff && bEdited)
				{
					const FVector3f Mid = (G.Positions[G.Indices[t]] + G.Positions[G.Indices[t + 1]] + G.Positions[G.Indices[t + 2]]) / 3.f;
					const FVector2D M(Mid.X * 100.0, Mid.Z * 100.0);
					bOff = Edited.ContainsByPredicate([&](const FEditedPath& E) { return EditedPathDist(E, M) < E.HalfCm + 100.0; });
				}
				if (bOff) Keep.Append(&G.Indices[t], 3);
			}
			G.Indices = MoveTemp(Keep);
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Props: %s, %d of %d triangles off the ground (the rest painted in it)"), *Kind, G.Indices.Num() / 3, Before);
			if (!G.Indices.Num()) continue;
		}
		if (Kind == TEXT("car") && !FParse::Param(FCommandLine::Get(),TEXT("boxcars"))) continue;
		if (Kind == TEXT("bridge")) { Course->SetMapBridges(G); continue; }   // (each its own, to take out in the designer: OTGCourseBridges.cpp)
		if (Kind == TEXT("building") && HouseFeet.Num())
		{
			// A fitted house or mapped building replaces the exported shell.
			const int32 Before = G.Indices.Num() / 3;
			TArray<int32> Keep;
			TSet<FVector3f> Replaced;
			for (int32 t = 0; t + 2 < G.Indices.Num(); t += 3)
			{
				// (its middle or any corner on it: the blocks' roofs reach well past their footprints, their eaves' triangles
				// long - by their middles, some stayed, spikes across the sky)
				const FVector3f Mid = (G.Positions[G.Indices[t]] + G.Positions[G.Indices[t + 1]] + G.Positions[G.Indices[t + 2]]) / 3.f;
				bool bUnder = UnderHouse(FVector2D(Mid.X, Mid.Z));
				for (int32 k = 0; k < 3 && !bUnder; k++) { const FVector3f& Pv = G.Positions[G.Indices[t + k]]; bUnder = UnderHouse(FVector2D(Pv.X, Pv.Z)); }
				if (!bUnder) Keep.Append(&G.Indices[t], 3);
				else for (int32 k=0; k<3; ++k) Replaced.Add(G.Positions[G.Indices[t+k]]);
			}
			// The export duplicates vertices per face. A wall corner or
			// overhanging roof can lie entirely outside the footprint. Discard
			// it only if every corner already belongs to a replaced face.
			int32 Write=0;
			for (int32 t=0; t<Keep.Num(); t+=3)
			{
				if (Replaced.Contains(G.Positions[Keep[t]]) &&
					Replaced.Contains(G.Positions[Keep[t+1]]) &&
					Replaced.Contains(G.Positions[Keep[t+2]])) continue;
				for (int32 k=0; k<3; ++k) Keep[Write++]=Keep[t+k];
			}
			Keep.SetNum(Write,EAllowShrinking::No);
			G.Indices = MoveTemp(Keep);
			UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Props: building, %d of %d original triangles left after replacements"), G.Indices.Num() / 3, Before);
			if (!G.Indices.Num()) continue;
		}
		const bool bBuildings = Kind == TEXT("building");
		TArray<int32> Owners;
		if (bBuildings) { Owners = OwnTriangles(G); WeatherColours(G); }
		UMaterialInterface* M = Load<UMaterialInterface>(TEXT("M_Prop_") + Kind);
		if (!M) M = Load<UMaterialInterface>(TEXT("M_Prop_building"));
		UStaticMeshComponent* C = MeshFromGlb(Course, G, Course->Data->LevelOrigin, bPath ? PathSinkCm : 0, !bPath, M, false, bBuildings);
		Course->Parts.Add(C);
		if (bBuildings) TrackGlb(C, G, Owners);
		UE_LOG(LogOTGRuntimeCourse, Display, TEXT("Props: %s, %d triangles"), *Kind, G.Indices.Num() / 3);
	}
	if (!FParse::Param(FCommandLine::Get(),TEXT("boxcars")))
	{
		otg::FGlbMesh Paving, Asphalt;
		BuildParking(Paving,Asphalt,Site);
		auto Draw = [&](const otg::FGlbMesh& Mesh, bool bDrive)
		{
			if (Mesh.Indices.IsEmpty()) return;
			if (auto* Material=Load<UMaterialInterface>(TEXT("M_Prop_bridge")))
			{
				auto* Surface=MeshFromGlb(Course,Mesh,Course->Data->LevelOrigin,0,true,Material,false,MapWalks.Num()>0);
				Surface->SetCastShadow(false);
				Course->Parts.Add(Surface);
				if (MapWalks.Num()) TrackGlb(Surface,Mesh,WalkOwners(Mesh,bDrive));
			}
		};
		Draw(Asphalt,true);
		Draw(Paving,false);
	}
	PavingEvidence.Empty();
	if (!Site.Wings.IsEmpty()) BuildGrounds(Site);
	if (BuildingYards && !BuildingYards->Wings.IsEmpty()) BuildGrounds(*BuildingYards);
	BuildingYards.Reset();
	GardenSites.Empty();
	SurroundingHeight = nullptr;
}
