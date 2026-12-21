// Low density details beyond the playing surfaces. Built per course, then
// shared by all instances and rebuilt on a tree-design edit.
#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Physics/OTGBallPhysics.h"
#include "Misc/PackageName.h"

namespace otg::scenery
{
	// A cabbage palm. Old petiole bases wrap the stem below the crown.
	// Each fan splits into folded segments with loose, hanging tips.
	static FModel Palmetto(int32 Variant)
	{
		FRandomStream R(1009+Variant*631);
		FModel M;
		const double H=6.1+Variant*1.28;
		auto Stem=[&](double T){ return Z*(T*H-.36)+X*(.52*T*T)+Y*(.19*FMath::Sin(T*4.)); };
		const C Bark(.044f,.030f,.017f);
		for (int32 I=0;I<23;++I)
		{
			const double T=I/23.;
			const V A=Stem(T), B=Stem((I+1)/23.);
			M.Rod(A,B,.17+.09*FMath::Exp(-18.*T),.167,Bark*R.FRandRange(.78,1.21),10);
			if (I>15) for (int32 J=0;J<6;++J)
			{
				const V D=FRotator(0,J*60+I*33,0).Vector();
				const V U=(Z^D)*.084, P=A+D*.16;
				M.Face(P-U,P+U,P+D*.113+Z*.36,P+D*.07+Z*.33,Bark*R.FRandRange(.64,1.38));
			}
		}
		for (int32 I=0;I<39;++I)
		{
			const double A=I*137.51+R.FRandRange(-14.,14.);
			const double T=I/38., Pitch=80.-T*143.+R.FRandRange(-10.,10.);
			const V D=FRotator(Pitch,A,0).Vector(), Side=FRotator(0,A+90,0).Vector();
			const V Base=Stem(1.-T*.093);
			const V Hub=Base+D*R.FRandRange(.58,1.21);
			const C Leaf=(I>32 ? C(.077f,.048f,.016f) : C(.025f,.063f,.012f))*R.FRandRange(.53,1.19);
			M.Rod(Base,Hub,.042,.019,Leaf*.75f,5);
			const double Length=R.FRandRange(.81,1.37), Drop=.11+T*.39;
			for (int32 J=-10;J<=10;++J)
			{
				const double Angle=J*.114;
				const V Axis=D*FMath::Cos(Angle)+Side*FMath::Sin(Angle);
				const V Cross=(Side*FMath::Cos(Angle)-D*FMath::Sin(Angle))*Length*.061;
				const V Bend=Hub+Axis*(Length*.69)-Z*(Drop*.23);
				const V Tip=Hub+Axis*(Length*R.FRandRange(.91,1.1))-Z*(Drop*R.FRandRange(.73,1.24));
				const V Rib=Bend+(Axis^Cross)*.39;
				M.Face(Hub,Bend-Cross,Rib,Rib,Leaf*.87f);
				M.Face(Hub,Rib,Bend+Cross,Bend+Cross,Leaf);
				M.Face(Bend-Cross*.78,Tip,Rib,Rib,Leaf*.89f);
				M.Face(Rib,Tip,Bend+Cross*.78,Bend+Cross*.78,Leaf*1.14f);
			}
		}
		return M;
	}

	static FModel Agave(int32 Variant)
	{
		FModel M;
		FRandomStream R(2021+Variant*317);
		for (int32 J=0;J<42;++J)
		{
			const double T=J/42.,Angle=J*137.5;
			const V U=FRotator(0,Angle,0).Vector(),W=(Z^U)*R.FRandRange(.041,.077);
			const C Leaf=(J>36 ? C(.081f,.049f,.018f) : C(.039f,.065f,.042f))*R.FRandRange(.57,1.29);
			const V Mid=U*(.031+T*.34)+Z*(.33-T*.2);
			const V Tip=Mid+U*(.058+T*.3)+Z*((.57-.62*T)*R.FRandRange(.7,1.17));
			const V Ridge=Mid+Z*.046;
			M.Face(-Z*.05,Mid-W,Ridge,Ridge,Leaf*.86f);
			M.Face(-Z*.05,Ridge,Mid+W,Mid+W,Leaf);
			M.Face(Mid-W,Tip,Ridge,Ridge,Leaf);
			M.Face(Ridge,Tip,Mid+W,Mid+W,Leaf*1.1f);
		}
		return M;
	}
}

void FOTGScenery::RegionalPlanting()
{
	using namespace otg::scenery;
	if (!IsWarm() && !IsDry() && !IsPacific() && !IsLinks()) return;
	const auto& D=*Course.Data;
	const bool Low=IsDry() || IsLinks();
	if (Low ? (!D.TreeDesign.bBushes || D.TreeDesign.BushDensity<=0) : D.TreeDesign.AllDensity<=0) return;
	FRandomStream R(Seed^0x47C0A5);
	TArray<FTransform> Places[3];
	TSet<FIntPoint> Occupied;
	const double Spacing=Low ? 3.2:12.;
	const double Amount=Low ? D.TreeDesign.BushDensity : D.TreeDesign.AllDensity;
	const int32 Cap=FMath::RoundToInt32((Low ? 620. : IsWarm() ? 128.:90.)*FMath::Clamp(Amount,0.,1.5));
	int32 Count=0;
	for (int32 I=0;I<19000 && Count<Cap;++I)
	{
		const V2 P(D.MinX-D.HeightX0+R.FRand()*(D.MaxX-D.MinX),D.HeightZ1-D.MaxZ+R.FRand()*(D.MaxZ-D.MinZ));
		if (P.X<10 || P.Y<10 || P.X>=Land-10 || P.Y>=Land-10) continue;
		const auto Lie=otg::Surface(D.SurfaceCodeAt(D.HeightX0+P.X,D.HeightZ1-P.Y));
		if (Lie!=otg::Surface::Native && Lie!=otg::Surface::DeepRough && Lie!=otg::Surface::None && Lie!=otg::Surface::Oob) continue;
		const double Cover=Grid ? Vegetation[int32(P.Y*Grid/Land)*Grid+int32(P.X*Grid/Land)]/255. : .46;
		if (Cover<.065 && !IsDry()) continue;
		if (FMath::PerlinNoise2D(P/53.)<-.13) continue;
		if (!Low)
		{
			// Tie silhouettes to real stands and shoreline openings. Leave
			// isolated fairway corridors and the inside of doglegs empty.
			const bool Edge=NearTree(P,7.);
			bool Shore=false;
			for (const V2 Dir : {V2(1,0),V2(-1,0),V2(0,1),V2(0,-1)})
				if (Mask(TEXT("water"),P+Dir*7.)>128) Shore=true;
			if (!(Edge || Shore) || NearTree(P,3.1) || (!Shore && R.FRand()>.32)) continue;
		}
		if (!Free(P,Low ? .62:2.1,true)) continue;
		const FIntPoint Key(FMath::FloorToInt32(P.X/Spacing),FMath::FloorToInt32(P.Y/Spacing));
		if (Occupied.Contains(Key)) continue;
		Occupied.Add(Key);
		const int32 N=Low ? R.RandRange(2,6) : IsWarm() && R.FRand()<.38 ? 2:1;
		for (int32 J=0;J<N && Count<Cap;++J)
		{
			const V2 Q=J ? P+V2(Low ? R.FRandRange(.58,1.86):R.FRandRange(3.1,5.3),0).GetRotated(137.*J+R.FRandRange(-30.,30.)):P;
			if (J && (!Free(Q,Low ? .51:1.9,true) || otg::Surface(D.SurfaceCodeAt(D.HeightX0+Q.X,D.HeightZ1-Q.Y))==otg::Surface::Rough)) continue;
			const double Scale=R.FRandRange(.71,1.19)*(J ? .76:1.);
			const V Size=IsPacific() ? V(Scale*1.29,Scale*1.09,Scale*.79) : V(Scale);
			Places[R.RandRange(0,2)].Emplace(FRotator(IsPacific() ? R.FRandRange(2.,8.):0.,R.FRandRange(0.,360.),0.),
				Ground(Q)-Z*(IsPacific() ? 21.:Low ? 4.:0.),Size);
			++Count;
		}
	}

	int32 Drawn=0;
	for (int32 I=0;I<3;++I)
	{
		auto& Group=Places[I];
		if (Group.IsEmpty()) continue;
		if (IsPacific() || IsLinks())
		{
			// Use wind-shaped pines as a proxy for the broad, flat crowns
			// of exposed coastal cypress when no dedicated asset is present.
			const auto* Grass=otgkite::Plant(TEXT("kite_fieldgrass"));
			if (IsLinks() && !Grass) continue;
			const auto Paths=IsPacific() ? otgkite::TreeMeshes(TEXT("scotspine")) : Grass->Meshes;
			if (Paths.IsEmpty()) continue;
			const auto* Path=Paths[I%Paths.Num()];
			if (!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FString(Path)))) continue;
			auto* Mesh=LoadObject<UStaticMesh>(nullptr,Path);
			if (!Mesh) continue;
			const double K=(IsPacific() ? 1260.:51.)/FMath::Max(1.,Mesh->GetBoundingBox().GetSize().Z);
			for (auto& F : Group) F.SetScale3D(F.GetScale3D()*K);
			Plant(Mesh,Group,IsPacific() ? 385:78,IsPacific());
		}
		else
		{
			auto* Prototype=Model(IsDry() ? Agave(I):Palmetto(I));
			if (!Prototype) continue;
			Plant(Prototype->GetStaticMesh(),Group,IsDry() ? 86:296);
			Course.Parts.Remove(Prototype);
			Prototype->DestroyComponent();
		}
		Drawn+=Group.Num();
	}
	UE_LOG(LogTemp,Display,TEXT("Regional plants: %s, %d instances"),Profile().Name,Drawn);
}
