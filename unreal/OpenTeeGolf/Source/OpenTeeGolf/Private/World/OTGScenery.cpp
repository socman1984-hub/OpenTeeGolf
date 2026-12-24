#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Round/OTGRange.h"
#include "Physics/OTGBallPhysics.h"

TSharedPtr<FOTGScenery> FOTGScenery::Survey(AOTGRuntimeCourse& C,const otg::FPicture& Photo)
{
	const auto* D=C.Data.Get();
	if (!D || D->Holes.IsEmpty() || C.LandCm<6400 || otg::range::IsRange(D) || otg::prefs::Cartoon()
		|| FParse::Param(FCommandLine::Get(),TEXT("noscenery"))) return nullptr;
	auto S=MakeShared<FOTGScenery>(C);
	S->Land=C.LandCm*.01;
	S->Seed=FCrc::StrCrc32(*D->CourseId);
	double Dry=0.,Wet=0.,Living=0.,Samples=0.;
	if (Photo.Channels==4 && Photo.W>0 && Photo.H>0 && Photo.Pixels.Num()==int64(Photo.W)*Photo.H*4)
	{
		S->Grid=FMath::Clamp(FMath::CeilToInt(S->Land/4.),16,1024);
		S->Vegetation.SetNumUninitialized(S->Grid*S->Grid);
		for (int32 J=0;J<S->Grid;++J) for (int32 I=0;I<S->Grid;++I)
		{
			double Leaf=0.;
			for (double U : {.25,.75}) for (double V : {.25,.75})
			{
				const int32 X=int32((I+U)*Photo.W/S->Grid),Y=int32((J+V)*Photo.H/S->Grid);
				const auto* RGB=&Photo.Pixels[4*(Y*Photo.W+X)];
				const double R=RGB[2],G=RGB[1],B=RGB[0];
				const double Green=FMath::SmoothStep(-.025,.18,(G-FMath::Max(R,B))/FMath::Max(30.,G));
				Leaf+=Green*(1.-.68*FMath::SmoothStep(80.,168.,G));
				if (R>112 && R>G*1.06 && G>B*1.12) ++Dry;
				if (B>R+14 && G>R && R<115) ++Wet;
				Living+=Green;
				++Samples;
			}
			S->Vegetation[J*S->Grid+I]=uint8(Leaf*63.75);
		}
	}
	const double Density=D->Trees.Num()/FMath::Max(1.,(D->MaxX-D->MinX)*(D->MaxZ-D->MinZ)*.0001);
	const double N=FMath::Max(1.,Samples);
	const otg::region::FEvidence Site{D->Latitude,D->Longitude,D->AltitudeM,D->HeightRange,Density,
		Dry/N,Wet/N,Living/N,FPaths::FileExists(FPaths::Combine(D->ExportDir,TEXT("sea.glb"))),
		D->CourseName.Contains(TEXT("Links")),D->CourseName.Contains(TEXT("Desert"))};
	S->Region=Site.Classify();
	FString Preview;
	if (FParse::Value(FCommandLine::Get(),TEXT("otgregion="),Preview))
		for (auto Kind : {ERegion::Temperate,ERegion::Alpine,ERegion::Warm,ERegion::Dry,ERegion::Links,ERegion::Pacific})
			if (Preview.Equals(otg::region::Profile(Kind).Name,ESearchCase::IgnoreCase)) S->Region=Kind;
	if (!S->IsDry() && !S->IsWarm() && FMath::Abs(D->Latitude)>=28.)
	{
		int32 Month=FDateTime::Now().GetMonth();
		FParse::Value(FCommandLine::Get(),TEXT("otgmonth="),Month);
		S->SeasonMonth=(FMath::Clamp(Month,1,12)-1+(D->Latitude<0 ? 6:0))%12+1;
	}
	UE_LOG(LogTemp,Display,TEXT("Scenery: %s, %.1f trees/ha, %.0f m elevation, %.0f m relief, sea %d, green %.2f, tan %.2f, blue %.2f, %d photo cells, %d footprints"),
		S->Profile().Name,Density,D->AltitudeM,D->HeightRange,Site.Sea,Site.Green,Site.Tan,Site.Blue,S->Vegetation.Num(),D->Solids.Num());
	return S;
}

const FOTGScenery* FOTGScenery::For(const AOTGRuntimeCourse* Owner)
{
	return Owner ? Owner->Scenery.Get() : nullptr;
}

UMaterialInterface* FOTGScenery::RegionalStone(UMaterialInterface* Base) const
{
	if (!Base) return nullptr;
	auto* M=UMaterialInstanceDynamic::Create(Base,&Course);
	M->SetVectorParameterValue(TEXT("RegionalStone"),Profile().Rock);
	return M;
}

FLinearColor FOTGScenery::GrassTint(const FString& Surface) const
{
	if (Surface.IsEmpty()) return FLinearColor::White;
	const auto Look=Course.Turf.TurfLook(Surface);
	if (Look.Hue!=0.f || Look.Sat!=1.f || Look.Bright!=1.f) return FLinearColor::White;
	const bool Wild=Surface==TEXT("native");
	const bool Rough=Surface==TEXT("rough") || Surface==TEXT("cut1");
	const auto* D=Course.Data.Get();
	if ((Rough || Wild) ? D->bPhotoRough : Surface==TEXT("green") ? D->bPhotoGreen : D->bPhotoFairway)
		return FLinearColor::White;
	if (Wild) return Profile().Native;
	if (Rough) return Profile().Rough;
	return FMath::Lerp(FLinearColor::White,Profile().Cut,Surface==TEXT("green") ? .46f:1.f);
}

double FOTGScenery::Mask(const TCHAR* Name,V2 P) const
{
	const otg::FPicture* M=Course.MaskPixels.Find(Name);
	if (!M || M->Channels!=1 || P.X<0 || P.Y<0 || P.X>=Land || P.Y>=Land) return 0.;
	const int32 K=int32(P.Y*M->H/Land)*M->W+int32(P.X*M->W/Land);
	return M->Pixels.IsValidIndex(K) ? M->Pixels[K] : 0.;
}

double FOTGScenery::Height(V2 P) const { return Course.Ground.GroundAt(P.X*100.,P.Y*100.)*.01; }
FVector FOTGScenery::Ground(V2 P) const { return Course.Data->LevelOrigin+FVector(P,Height(P))*100.; }

bool FOTGScenery::NearTree(V2 P,double Radius) const
{
	for (int32 I=-1;I<=1;++I) for (int32 J=-1;J<=1;++J)
	{
		const FIntPoint K=Cell(P)+FIntPoint(I,J);
		for (auto It=Trunks.CreateConstKeyIterator(K);It;++It)
			if ((It.Value()-P).SizeSquared()<Radius*Radius) return true;
	}
	return false;
}

bool FOTGScenery::Free(V2 P,double Radius,bool Woodland,bool AtTrunk) const
{
	if (P.X<4. || P.Y<4. || P.X>Land-4. || P.Y>Land-4. || !Course.Ground.GroundDrawnAt(P.X*100.,P.Y*100.)) return false;
	const auto& D=*Course.Data;
	const auto Lie=otg::Surface(D.SurfaceCodeAt(D.HeightX0+P.X,D.HeightZ1-P.Y));
	if (Lie!=otg::Surface::Rough && Lie!=otg::Surface::DeepRough && Lie!=otg::Surface::Native && Lie!=otg::Surface::None && Lie!=otg::Surface::Oob) return false;
	const double Limit=FMath::Max(10.,118.-42.*Radius);
	for (const TCHAR* M : {TEXT("road"),TEXT("path"),TEXT("water"),TEXT("stream"),TEXT("green"),TEXT("fairway"),TEXT("tee"),TEXT("bunker"),TEXT("fringe")})
		if (Mask(M,P)>Limit) return false;
	if (Course.Props.UnderHouse(P) || Course.Pools.PavedAt(P.X*100.,P.Y*100.) || (!AtTrunk && NearTree(P,Radius+.3))) return false;
	if (Fixtures.ContainsByPredicate([&](const auto& F){return (P-F.Key).SizeSquared()<FMath::Square(Radius+F.Value);})) return false;
	for (const V2 Dir : {V2(1,0),V2(0,1)})
		if (FMath::Abs(Height(P+Dir*Radius)-Height(P-Dir*Radius))>Radius*(Woodland ? .9 : .24)) return false;
	return true;
}

UStaticMeshComponent* FOTGScenery::Model(const otg::FGlbMesh& G,bool RootBark)
{
	if (G.Indices.IsEmpty()) return nullptr;
	auto* Bark=RootBark ? Load<UMaterialInterface>(TEXT("M_RootBark")) : nullptr;
	auto* Material=Bark ? Bark : Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
	if (!Material) return nullptr;
	auto* C=MeshFromGlb(&Course,G,FVector::ZeroVector,0,!Bark,Material);
	Course.Parts.Add(C);
	return C;
}

void FOTGScenery::Plant(UStaticMesh* Mesh,const TArray<FTransform>& Places,int32 Range,bool Trees)
{
	if (!Mesh || Places.IsEmpty()) return;
	auto* C=Course.Instances(Mesh,Places,Range*75,Range*100,Trees ? 4 : 0);
	if (Trees)
	{
		if (auto* Original=Course.Trees.MeshComps.Find(Mesh))
			for (int32 I=0;I<(*Original)->GetNumMaterials();++I) C->SetMaterial(I,(*Original)->GetMaterial(I));
	}
	else C->SetCastShadow(Range>=65);
	if (!Trees && Range<65)
	{
		C->SetVisibleInRayTracing(false);
		C->bAffectDistanceFieldLighting=false;
	}
	Plants.Add(C);
}

void FOTGScenery::Replant()
{
	for (auto& Weak : Plants)
		if (auto* C=Weak.Get()) {Course.Parts.Remove(C); C->DestroyComponent();}
	Plants.Reset();
	Trunks.Reset();
	Habitats.Reset();
	for (const auto& Tree : Course.Trees.DrawnTrees)
	{
		const V2 P=V2(Tree.Base-Course.Data->LevelOrigin)*.01;
		Trunks.Add(Cell(P),P);
	}
	Forest();
	RegionalPlanting();
	for (int32 I=0;I<Hares.Num();++I)
		if (auto* Hare=Hares[I].Body.Get())
		{
			Hare->SetVisibility(Habitats.IsValidIndex(I),true);
			if (Habitats.IsValidIndex(I)) Hare->SetWorldLocation(Ground(Habitats[I]));
		}
}

void FOTGScenery::Build()
{
	for (const auto& Tree : Course.Trees.DrawnTrees)
	{
		const V2 P=V2(Tree.Base-Course.Data->LevelOrigin)*.01;
		Trunks.Add(Cell(P),P);
	}
	Amenities();
	Forest();
	RegionalPlanting();
	Wildlife();
}
