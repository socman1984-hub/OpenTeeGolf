// The parked cars: the web export's are plain boxes (props_car.glb), which the game no longer draws.
// Each car's collision box (play.json's solids: a 4-cornered footprint 4.6-4.8 m long, 1.45 or
// 1.75 m high - scene.js addCars) says where it stands and which way it points, and a car from a
// car pack stands there instead: any static mesh in the game's content under a folder with "car" or
// "vehicle" in its path, car sized (3-6.5 m long). No pack: no cars, and their collision boxes go too
// (a ball bounced off nothing). -boxcars: the export's boxes as before.
// The pack in the game's content: Kerbside Cars (Content/KerbsideCars, copied from the pack's own
// project). Its one car material takes each car's paint as per-instance custom data - linear RGB,
// metallic, rim darkness - so each car gets a colour from a car park's usual mix.

#include "World/OTGRuntimeCourse.h"
#include "Course/OTGCourseData.h"
#include "Glb/OTGGlb.h"
#include "World/OTGPaving.h"
#include "App/OTGPrefs.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGCars, Log, All);

// Read the original photo while it is resident. Only grow an existing
// mapped edge toward connected, neutral hardscape. This avoids mistaking
// pale fairways, roofs and bunkers for independent roads.
void FOTGCourseProps::SurveyRoads(const otg::FPicture& Photo)
{
	using namespace otg::paving;
	PavingEvidence.Reset();
	auto* Road=Course->MaskPixels.Find(TEXT("road"));
	const double Land=Course->LandCm*.01;
	if (!Enabled() || !Valid(Road) || Land<=0. || Photo.W<2 || Photo.H<2 || Photo.Channels!=4 ||
		int64(Photo.W)*Photo.H*4!=Photo.Pixels.Num()) return;
	TArray<const otg::FPicture*> Protected;
	for (const TCHAR* Key : {TEXT("fairway"),TEXT("green"),TEXT("fringe"),TEXT("tee"),TEXT("bunker"),TEXT("water"),TEXT("stream"),TEXT("path")})
		if (const auto* Mask=Course->MaskPixels.Find(Key)) Protected.Add(Mask);
	const int32 W=Road->W,H=Road->H;
	// One temporary CPU byte per texel, including on dense urban courses.
	PavingEvidence.Init(128,W*H);
	TArray<TPair<int32,uint8>> Changes;
	int32 Samples=0;
	for (int32 Y=1;Y<H-1;++Y) for (int32 X=1;X<W-1;++X)
	{
		const int32 I=Y*W+X;
		const uint8 Value=Road->Pixels[I];
		if (Value<77) continue;
		const int32 U=FMath::Clamp(int32((X+.5)*Photo.W/W),0,Photo.W-1);
		const int32 V=FMath::Clamp(int32((Y+.5)*Photo.H/H),0,Photo.H-1);
		const uint8* C=&Photo.Pixels[(V*Photo.W+U)*4];
		const double B=C[0],G=C[1],R=C[2],Light=(R+2.*G+B)*.25;
		const double Chroma=FMath::Max3(R,G,B)-FMath::Min3(R,G,B);
		const double Hard=(1.-FMath::SmoothStep(13.,48.,Chroma))*FMath::SmoothStep(29.,72.,Light);
		// A bright return or a car's shadow in a mapped bay can give
		// occupancy evidence even when the aerial has a strong colour cast.
		const double Contrast=FMath::SmoothStep(26.,83.,FMath::Abs(Light-123.));
		const uint8 Score=uint8(255.*(.63*Hard+.37*Contrast));
		PavingEvidence[I]=Score;
		++Samples;
		if (Value<100 || Value>155 || Score<154) continue;
		const uint8* Pixel=&Road->Pixels[I];
		const int32 Nearest=FMath::Max(FMath::Max(Pixel[-1],Pixel[1]),FMath::Max(Pixel[-W],Pixel[W]));
		if (Nearest<140) continue;
		const FVector2D P(((I%W)+.5)*Land/W,((I/W)+.5)*Land/H);
		if (Protected.ContainsByPredicate([&](const auto* M){return Sample(M,P,Land)>72.;})) continue;
		Changes.Emplace(I,uint8(Value+FMath::Min(21,(Score-145)/3)));
	}
	for (const auto& C : Changes) Road->Pixels[C.Key]=C.Value;
	if (!Samples) PavingEvidence.Empty();
	UE_LOG(LogOTGCars,Display,TEXT("Aerial roads: %d samples, %d supported pavement edges"),Samples,Changes.Num());
}

namespace
{
	struct FCarSpot { FVector2D At; double Yaw = 0; double Bottom = 0; double Length = 0; };   // (glb frame, metres; yaw: its long axis from +X towards +Z)

	// The car pack's cars: static meshes under a car or vehicle folder, car sized
	TArray<UStaticMesh*> PackCars()
	{
		TArray<FAssetData> All;
		IAssetRegistry& AR = FAssetRegistryModule::GetRegistry();
		if (AR.IsLoadingAssets()) AR.WaitForCompletion();   // (uncooked: still scanning at start-up)
		FARFilter F;
		F.PackagePaths.Add(TEXT("/Game"));
		F.bRecursivePaths = true;
		F.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
		AR.GetAssets(F, All);
		TArray<UStaticMesh*> Out;
		for (const FAssetData& A : All)
		{
			const FString Path = A.PackagePath.ToString();
			if (!Path.Contains(TEXT("car"), ESearchCase::IgnoreCase) && !Path.Contains(TEXT("vehicle"), ESearchCase::IgnoreCase)) continue;
			if (Path.Contains(TEXT("/Courses/"))) continue;
			const FString Name = A.AssetName.ToString();
			// (not a wheel, door or interior on its own)
			if (Name.Contains(TEXT("wheel"), ESearchCase::IgnoreCase) || Name.Contains(TEXT("tire"), ESearchCase::IgnoreCase) || Name.Contains(TEXT("door"), ESearchCase::IgnoreCase)) continue;
			UStaticMesh* M = Cast<UStaticMesh>(A.GetAsset());
			if (!M) continue;
			const FVector Ext = M->GetBoundingBox().GetSize();
			const double L = FMath::Max(Ext.X, Ext.Y), W = FMath::Min(Ext.X, Ext.Y);
			if (L < 300 || L > 650 || W < 140 || W > 260 || Ext.Z < 100 || Ext.Z > 260) continue;
			Out.Add(M);
		}
		return Out;
	}

	// a car park's colours (sRGB, metallic): mostly white, black, grey and silver, a few colours
	struct FPaint { uint8 R, G, B; float Metal; };
	const FPaint Paints[] = {
		{ 236, 236, 232, 0.0f }, { 236, 236, 232, 0.0f }, { 230, 230, 226, 0.6f }, { 240, 238, 230, 0.0f },
		{ 18, 18, 20, 0.0f }, { 22, 22, 26, 0.8f }, { 18, 18, 20, 0.0f },
		{ 150, 152, 156, 1.0f }, { 170, 172, 175, 1.0f }, { 150, 152, 156, 1.0f },
		{ 88, 90, 94, 0.9f }, { 70, 72, 76, 0.8f }, { 100, 102, 106, 0.0f },
		{ 22, 40, 82, 0.8f }, { 40, 70, 120, 0.7f }, { 140, 20, 22, 0.6f }, { 170, 28, 28, 0.0f },
		{ 30, 60, 40, 0.7f }, { 110, 90, 70, 0.7f }, { 180, 170, 150, 0.6f }, { 60, 30, 34, 0.8f },
	};
}

namespace
{
	// The car parks' white bay lines (glb frame, metres: x east, y south of the north-west corner): the
	// export's parking.json - every bay's sides and the backs of its rows, the bays the cars were parked
	// in. An older export has none: then from the cars themselves - each run of cars side by side in a row
	// (pointing the same way, one bay's width or a few apart) lined bay by bay from its first car to its
	// last, the empty bays between them too, and on past both ends while the bays are on the car park's
	// asphalt (Paved: the road paint) and clear of other rows' cars. -nobaylines: none.
	constexpr double BayW = 2.6, BayD = 5.2;

	TArray<FVector4> BayLines(const FString& ExportDir, const TArray<FCarSpot>& Spots, TFunctionRef<bool(const FVector2D&)> Paved, bool& bFromExport)
	{
		TArray<FVector4> Out;
		bFromExport = false;
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(ExportDir, TEXT("parking.json"))))
		{
			TSharedPtr<FJsonObject> J;
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid() && J->TryGetArrayField(TEXT("lines"), L))
			{
				for (const TSharedPtr<FJsonValue>& V : *L)
				{
					const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
					if (V.IsValid() && V->TryGetArray(A) && A->Num() == 4)
						Out.Add(FVector4((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber(), (*A)[3]->AsNumber()));
				}
				bFromExport = true;
				return Out;
			}
		}
		// (from the cars: their rows)
		const int32 N = Spots.Num();
		TArray<int32> Root;
		Root.SetNum(N);
		for (int32 i = 0; i < N; i++) Root[i] = i;
		auto Find = [&](int32 i) { while (Root[i] != i) i = Root[i] = Root[Root[i]]; return i; };
		auto Dir = [&](int32 i) { return FVector2D(FMath::Cos(Spots[i].Yaw), FMath::Sin(Spots[i].Yaw)); };
		for (int32 i = 0; i < N; i++)
			for (int32 j = i + 1; j < N; j++)
			{
				const FVector2D D = Dir(i), Dj = Dir(j), Gap = Spots[j].At - Spots[i].At;
				if (FMath::Abs(FVector2D::CrossProduct(D, Dj)) > 0.07 || Gap.SizeSquared() > 12.0 * 12.0) continue;   // (4 degrees; 4 bays)
				const FVector2D Across(-D.Y, D.X);
				const double Along = FVector2D::DotProduct(Gap, D), Side = FMath::Abs(FVector2D::DotProduct(Gap, Across));
				const double Bays = Side / BayW;
				if (FMath::Abs(Along) > 0.6 || Side < 1.8 || FMath::Abs(Bays - FMath::RoundToDouble(Bays)) > 0.2) continue;
				Root[Find(i)] = Find(j);
			}
		TMap<int32, TArray<int32>> Rows;
		for (int32 i = 0; i < N; i++) Rows.FindOrAdd(Find(i)).Add(i);
		for (const auto& Row : Rows)
		{
			const TArray<int32>& R = Row.Value;
			const FVector2D D = Dir(R[0]), Across(-D.Y, D.X), O = Spots[R[0]].At;
			double Lo = 1e9, Hi = -1e9, Along = 0;
			for (const int32 i : R)
			{
				const double T = FVector2D::DotProduct(Spots[i].At - O, Across);
				Lo = FMath::Min(Lo, T); Hi = FMath::Max(Hi, T);
				Along += FVector2D::DotProduct(Spots[i].At - O, D);
			}
			const FVector2D Mid = O + D * (Along / R.Num());
			// (an empty bay at T, its middle T across the row: its corners and middle on the asphalt, a
			// little in from the edge, and no car of another row in it)
			auto Free = [&](double T)
			{
				const FVector2D C = Mid + Across * T;
				for (const double U : { -0.45, 0.45 })
					for (const double V : { -0.45, 0.0, 0.45 })
						if (!Paved(C + Across * (U * BayW) + D * (V * BayD))) return false;
				for (int32 k = 0; k < N; k++)
					if (Find(k) != Row.Key && FVector2D::DistSquared(Spots[k].At, C) < 3.0 * 3.0) return false;
				return true;
			};
			for (int32 k = 0; k < 60 && Free(Lo - BayW); k++) Lo -= BayW;
			for (int32 k = 0; k < 60 && Free(Hi + BayW); k++) Hi += BayW;
			for (double T = Lo - BayW * 0.5; T <= Hi + BayW * 0.5 + 0.01; T += BayW)
			{
				const FVector2D A = Mid + Across * T - D * (BayD * 0.5), B = Mid + Across * T + D * (BayD * 0.5);
				Out.Add(FVector4(A.X, A.Y, B.X, B.Y));
			}
		}
		return Out;
	}
}

// The lines drawn: each a strip of white paint 12 cm wide, a centimetre proud of the ground along it
void FOTGCourseProps::DrawBayLines(const TArray<FVector4>& Lines, bool bExport)
{
	if (!Lines.Num()) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Cube || !Base) return;
	UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(Course);
	H->SetStaticMesh(Cube);
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Course);
	M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.62f, 0.62f, 0.6f));   // (worn white paint on asphalt)
	H->SetMaterial(0, M);
	H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	H->SetCastShadow(false);
	H->SetMobility(EComponentMobility::Static);
	H->SetCullDistances(0, 40000);
	H->SetupAttachment(Course->GetRootComponent());
	H->RegisterComponent();
	Course->Parts.Add(H);
	TArray<FTransform> Xf;
	Xf.Reserve(Lines.Num());
	for (const FVector4& L : Lines)
	{
		const FVector2D A(L.X * 100.0, L.Y * 100.0), B(L.Z * 100.0, L.W * 100.0);
		const double Len = FVector2D::Distance(A, B);
		if (Len < 10.0) continue;
		const double Za = Course->Ground.GroundAt(A.X, A.Y), Zb = Course->Ground.GroundAt(B.X, B.Y);
		const FVector2D Mid = (A + B) * 0.5;
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X));
		const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Zb - Za, Len));
		// (the cube's 1 m side: 12 cm across, 2 cm thick, its middle a centimetre over the ground)
		Xf.Add(FTransform(FRotator(Pitch, Yaw, 0), Course->Data->LevelOrigin + FVector(Mid.X, Mid.Y, (Za + Zb) * 0.5 + 1.0), FVector(Len / 100.0, 0.12, 0.02)));
	}
	H->AddInstances(Xf, false);
	UE_LOG(LogOTGCars, Display, TEXT("Car parks: %d bay lines painted (%s)"), Xf.Num(), bExport ? TEXT("the export's parking.json") : TEXT("worked out from the cars' rows"));
}

void FOTGCourseProps::BuildParking(otg::FGlbMesh& Mesh, otg::FGlbMesh& Asphalt, otg::architecture::FGrounds& Site)
{
	const bool Detail=otg::paving::Enabled();
	// the cars' boxes (the play frame: x, z metres) - each a car's spot in the glb's frame
	TArray<FCarSpot> Spots;
	TArray<int32> Boxes;
	for (int32 s = 0; s < Course->Data->Solids.Num(); s++)
	{
		const FOTGSolid& S = Course->Data->Solids[s];
		TArray<FVector2D> Pts = S.Footprint;
		if (Pts.Num() == 5 && Pts[0].Equals(Pts.Last(), 1e-3)) Pts.Pop();
		if (Pts.Num() != 4 || S.Height > 2.0) continue;
		const double L = FVector2D::Distance(Pts[0], Pts[3]), W = FVector2D::Distance(Pts[0], Pts[1]);
		if (L < 4.0 || L > 5.5 || W < 1.5 || W > 2.3) continue;
		FCarSpot C;
		const FVector2D Mid = (Pts[0] + Pts[1] + Pts[2] + Pts[3]) * 0.25;
		C.At = FVector2D(Mid.X - Course->Data->HeightX0, Course->Data->HeightZ1 - Mid.Y);   // (the play frame to the glb's)
		const FVector2D Ax = Pts[3] - Pts[0];
		C.Yaw = FMath::Atan2(-Ax.Y, Ax.X);   // (z flipped)
		C.Length = L;
		C.Bottom = BuildingGroundAt(C.At);
		Spots.Add(C);
		Boxes.Add(s);
	}
	const bool Mark= !FParse::Param(FCommandLine::Get(), TEXT("nobaylines"));
	if (Mark || Detail)
	{
		bool bExport = false;
		// (the car parks' asphalt: the road paint, a distance field - over half inside, 0.5 on the edge)
		const otg::FPicture* Road = Course->MaskPixels.Find(TEXT("road"));
		auto Paved = [&](const FVector2D& Q)
		{
			if (!Road || !Road->W || !Road->Pixels.Num()) return false;
			const int32 I = FMath::FloorToInt(Q.X * 100.0 / (Course->LandCm / Road->W)), J = FMath::FloorToInt(Q.Y * 100.0 / (Course->LandCm / Road->H));
			if (I < 0 || J < 0 || I >= Road->W || J >= Road->H) return false;
			return Road->Pixels[(J * Road->W + I) * Road->Channels] > 140;
		};
		const TArray<FVector4> Lines = BayLines(Course->Data->ExportDir, Spots, Paved, bExport);
		if (Detail)
		{
			otg::paving::FPlan Plan(*this,*Course->Data,Course->Ground,Course->MaskPixels,Course->LandCm*.01,Mesh,Asphalt);
			Plan.Build(Site,Lines,Mark);
			for (int32 k=0; k<Plan.WalkIndices.Num(); ++k)
			{
				FMapWalk& Walk=MapWalks.AddDefaulted_GetRef();
				Walk.Door=FVector2D(Plan.Walks[k].Key.X+Course->Data->HeightX0,Course->Data->HeightZ1-Plan.Walks[k].Key.Y);
				Walk.Of=MapBuildingBy(Walk.Door,4);
				Walk.Trim=Plan.WalkIndices[k].Key;
				Walk.Drive=Plan.WalkIndices[k].Value;
			}
			Site.Approaches.Append(Plan.Walks);
			if (BuildingYards) BuildingYards->Approaches.Append(Plan.Walks);
			for (const auto& Bay : Plan.Occupied)
			{
				if (Spots.ContainsByPredicate([&](const FCarSpot& S){return FVector2D::DistSquared(S.At,Bay.At)<5.76;})) continue;
				Spots.Add({Bay.At,Bay.Yaw,BuildingGroundAt(Bay.At),4.65});
			}
			UE_LOG(LogOTGCars,Display,TEXT("Parking: %d mapped vehicles, %d additional parked vehicles"),Boxes.Num(),Spots.Num()-Boxes.Num());
		}
		else if (Mark) DrawBayLines(Lines, bExport);
	}
	if (Spots.IsEmpty()) return;
	const TArray<UStaticMesh*> Pack = PackCars();
	if (!Pack.Num())
	{
		// no cars, and none of their collision boxes
		const int32 Before = Course->Data->Solids.Num();
		for (int32 k = Boxes.Num() - 1; k >= 0; k--) Course->Data->Solids.RemoveAt(Boxes[k]);
		UE_LOG(LogOTGCars, Display, TEXT("Cars: %d spots, no car pack in the game's content - none drawn (%d collision boxes taken out)"), Spots.Num(), Before - Course->Data->Solids.Num());
		return;
	}
	TMap<UStaticMesh*, UHierarchicalInstancedStaticMeshComponent*> Comps;
	for (int32 i = 0; i < Spots.Num(); i++)
	{
		const FCarSpot& S = Spots[i];
		UStaticMesh* M = Pack[(uint32(i) * 2654435761u >> 7) % uint32(Pack.Num())];
		UHierarchicalInstancedStaticMeshComponent*& H = Comps.FindOrAdd(M);
		if (!H)
		{
			H = NewObject<UHierarchicalInstancedStaticMeshComponent>(Course);
			H->SetStaticMesh(M);
			H->NumCustomDataFloats = 5;   // (paint RGB, metallic, rim darkness)
			H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			H->SetMobility(EComponentMobility::Static);
			H->SetupAttachment(Course->GetRootComponent());
			H->RegisterComponent();
			Course->Parts.Add(H);
		}
		// (the glb's x, z: the world's X, Y; its long axis along the mesh's longer side; pointing either
		// way along the bay, chosen by the car)
		const FVector Ext = M->GetBoundingBox().GetSize();
		const double MeshYaw = Ext.X >= Ext.Y ? 0.0 : 90.0;
		const double Flip = ((uint32(i) * 40503u) >> 5) & 1 ? 180.0 : 0.0;
		const double Yaw = FMath::RadiansToDegrees(S.Yaw) - MeshYaw + Flip;
		// Fit the four tyre contacts to the same hillslope as the paint.
		const FVector2D U(FMath::Cos(S.Yaw),FMath::Sin(S.Yaw)), V(-U.Y,U.X);
		const double Axle=.31*S.Length;
		auto Z = [&](double X,double Y){return BuildingGroundAt(S.At+U*X+V*Y);};
		const double A=Z(Axle,.77), B=Z(Axle,-.77), C=Z(-Axle,.77), D=Z(-Axle,-.77);
		const FVector2D Slope=U*((A+B-C-D)/(4.*Axle))+V*((A+C-B-D)/3.08);
		const FVector Up=FVector(-Slope.X,-Slope.Y,1.).GetSafeNormal();
		const FQuat Rotation=FRotationMatrix::MakeFromZX(Up,FRotator(0,Yaw,0).Vector()).ToQuat();
		const FBox Bounds=M->GetBoundingBox();
		const double Scale=FMath::Min3(1.,S.Length*100./FMath::Max(Ext.X,Ext.Y),208./FMath::Min(Ext.X,Ext.Y));
		const FVector Pivot(Bounds.GetCenter().X,Bounds.GetCenter().Y,Bounds.Min.Z);
		const FVector Base=Course->Data->LevelOrigin+FVector(S.At,(A+B+C+D)*.25)*100.-Rotation.RotateVector(Pivot*Scale);
		const int32 Inst=H->AddInstance(FTransform(Rotation,Base,FVector(Scale)),true);
		const uint32 Hash = uint32(i) * 2246822519u ^ 0x9E3779B9u;
		const FPaint& P = Paints[(Hash >> 9) % UE_ARRAY_COUNT(Paints)];
		const FLinearColor Lin = FLinearColor(FColor(P.R, P.G, P.B));
		const float Rim = ((Hash >> 3) % 5) == 0 ? 1.0f : 0.0f;   // (one in five with black wheels)
		H->SetCustomData(Inst, { Lin.R, Lin.G, Lin.B, P.Metal, Rim }, true);
	}
	UE_LOG(LogOTGCars, Display, TEXT("Cars: %d placed from %d pack meshes, the first at %s"), Spots.Num(), Pack.Num(),
		*(Spots.Num() ? (Course->Data->LevelOrigin + FVector(Spots[0].At.X * 100.0, Spots[0].At.Y * 100.0, Spots[0].Bottom * 100.0)).ToString() : FString()));
}
