#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Physics/OTGBallPhysics.h"
#include "Misc/PackageName.h"

namespace otg::scenery
{
	static FModel Timber(bool Standing)
	{
		FModel G;
		const V Axis=Standing ? Z:X;
		const V U=Standing ? X:Z;
		const V Base=Standing ? -Z*.38:Z*.078;
		const double L=Standing ? 5.7:3.15;
		G.Rod(Base,Base+Axis*L,.17,.085,Wood*.41f,10);
		G.Rod(Base+Axis*L,Base+Axis*(L+.028),.084,.074,Wood*1.7f,10);
		for (int32 I=0;I<7;++I)
		{
			const V Root=Base+Axis*(L*(.33+.093*I));
			const V Dir=Axis*.21+Y*(.28*FMath::Cos(I*2.3))+U*(.31*FMath::Abs(FMath::Sin(I*2.3)));
			G.Rod(Root,Root+Dir,.044,.018,Wood*.53f,5);
		}
		for (int32 I=0;I<4;++I)
			G.Rod(Base+Axis*(L-.23),Base+Axis*(L+.08+I*.075)+U*(.053*FMath::Cos(2.*I))+Y*(.061*FMath::Sin(2.*I)),.036,0.,Wood*1.35f,4);
		return G;
	}

	static FModel Floor(bool Dry)
	{
		FModel M;
		FRandomStream R(973);
		const C Soil=Dry ? C(.137f,.081f,.036f) : C(.054f,.028f,.012f);
		// Irregular overlapping chips of litter with visible soil between them.
		for (int32 I=0;I<60;++I)
		{
			const V U=FRotator(0,R.FRandRange(0,360),0).Vector();
			const V P=U*R.FRandRange(.04,.89)+Z*R.FRandRange(.006,.022);
			const V A=FRotator(0,R.FRandRange(0,360),0).Vector()*R.FRandRange(.035,.135);
			const V B=(Z^A)*(I%3 ? .12:.74);
			M.Face(P-A,P-B,P+A,P+B,Soil*R.FRandRange(.6,1.9));
		}
		return M;
	}

	static FModel Blooms(C Petal)
	{
		FModel M;
		FRandomStream R(467);
		for (int32 I=0;I<9;++I)
		{
			const V U=FRotator(0,I*137.,0).Vector(),W=Z^U;
			const V P=U*R.FRandRange(.03,.31),Head=P+U*.052+Z*R.FRandRange(.16,.42);
			M.Face(P-W*.004-Z*.06,P+W*.004-Z*.06,Head+W*.003,Head-W*.003,C(.05f,.106f,.024f));
			const V Mid=(P+Head)*.5;
			M.Face(Mid,Mid+W*.021+Z*.046,Mid+U*.082+Z*.085,Mid-W*.021+Z*.046,C(.093f,.15f,.031f));
			for (int32 J=0;J<5;++J)
			{
				const V A=FRotator(0,72.*J+I*22.,0).Vector()*.027;
				M.Face(Head,Head+A*.6-(Z^A)*.37,Head+A+Z*.013,Head+A*.6+(Z^A)*.37,Petal);
			}
		}
		return M;
	}
}

void FOTGScenery::Forest()
{
	using namespace otg::scenery;
	const auto& D=*Course.Data;
	const auto& Stand=Course.Trees.DrawnTrees;
	FRandomStream Rand(Seed);
	TArray<int32> Order;
	for (int32 I=0;I<Stand.Num();++I) Order.Add(I);
	for (int32 I=Order.Num()-1;I>0;--I) Order.Swap(I,Rand.RandRange(0,I));
	const bool Sparse=Region==ERegion::Links || Region==ERegion::Dry;
	TArray<FTransform> Logs,Snags,Litter,Ferns,Flowers;
	TMap<UStaticMesh*,TArray<FTransform>> Young;
	int32 Saplings=0;
	auto Fit=[&](V2 P,V2 Along,double Size)
	{
		const V2 Side(-Along.Y,Along.X);
		const V2 Slope=Along*(Height(P+Along*.5)-Height(P-Along*.5))+Side*(Height(P+Side*.5)-Height(P-Side*.5));
		return FTransform(FRotationMatrix::MakeFromZX(V(-Slope,1.),V(Along,0.)).ToQuat(),Ground(P),V(Size));
	};
	// Find the open side of a stand, then grow in pockets around it.
	// An isolated ornamental tree is not a forest.
	for (int32 I : Order)
	{
		const auto& T=Stand[I];
		if (T.H<410. || !T.Mesh) continue;
		const V2 Root=V2(T.Base-D.LevelOrigin)*.01;
		if (Root.X<12 || Root.X>Land-12 || Root.Y<12 || Root.Y>Land-12) continue;
		const V2 U=V2(1,0).GetRotated(Rand.FRand()*360.);
		const V2 P=Root+U*Rand.FRandRange(2.4,5.7);
		if (NearTree(P+U*5.,4.) || !(NearTree(Root-U*5.4,4.8) || NearTree(Root+V2(-U.Y,U.X)*5.,4.6))) continue;
		const double Leaf=Grid ? Vegetation[int32(P.Y*Grid/Land)*Grid+int32(P.X*Grid/Land)]/255. : .52;
		if (Grid && Leaf<.06 && Region!=ERegion::Dry) continue;
		if (Rand.FRand()>(Sparse ? .44:.74)+.26*Leaf || !Free(P,.74,true)) continue;
		const auto Lie=otg::Surface(D.SurfaceCodeAt(D.HeightX0+P.X,D.HeightZ1-P.Y));
		const bool Wild=Lie!=otg::Surface::Rough;
		if (Wild && Habitats.Num()<120) Habitats.Add(P);
		if (Wild && Saplings<650 && !Sparse && Leaf>.24 && Rand.FRand()<.46)
		{
			// Match the adult's species and its existing material overrides.
			const double Scale=Rand.FRandRange(140.f,360.f)/FMath::Max(100.,T.Mesh->GetBoundingBox().GetSize().Z);
			Young.FindOrAdd(T.Mesh).Emplace(FRotator(0,Rand.FRand()*360.,0),Ground(P)-Z*6.,V(Scale));
			++Saplings;
		}
		if (Litter.Num()<2400)
		{
			const V2 Foot=Root+U*1.21;
			if (Free(Foot,.78,true)) Litter.Add(Fit(Foot,U,Rand.FRandRange(.73,1.3)));
		}
		if (!Sparse && Leaf>.22 && Ferns.Num()<3400)
			for (int32 K=0;K<3 && Ferns.Num()<3400;++K)
			{
				const V2 Q=P+U.GetRotated(121.*K)*Rand.FRandRange(.31,1.17);
				if (Free(Q,.4,true)) Ferns.Emplace(FRotator(0,Rand.FRand()*360.,0),Ground(Q)-Z*4.,V(Rand.FRandRange(.25,.63)));
			}
		if (Wild && !Sparse && Rand.FRand()<.115 && Logs.Num()<170)
		{
			const V2 End=P+V2(-U.Y,U.X)*3.15;
			const V2 Mid=(P+End)*.5;
			if (Free(Mid,.86,true) && Free(End,.85,true) && FMath::Abs(Height(Mid)-.5*(Height(P)+Height(End)))<.12)
				Logs.Emplace((Ground(End)-Ground(P)).Rotation(),Ground(P),V(1.));
		}
		else if (Wild && !Sparse && Snags.Num()<75 && Rand.FRand()<.042 && !NearTree(P,2.2))
			Snags.Emplace(FRotator(Rand.FRandRange(-6,6),Rand.FRandRange(0,360),0),Ground(P),V(Rand.FRandRange(.62,1.32)));
		if (Flowers.Num()<900 && Rand.FRand()<.32)
			for (int32 K=0;K<3 && Flowers.Num()<900;++K)
			{
				const V2 Q=P+U.GetRotated(Rand.FRandRange(-33,33))*Rand.FRandRange(1.1,3.2);
				if (Free(Q,.43,true)) Flowers.Add(Fit(Q,U,Rand.FRandRange(.58,1.17)));
			}
	}
	for (const auto& G : Young) Plant(G.Key,G.Value,149,true);
	auto Understory=[&](const TCHAR* Key,TArray<FTransform>& Places,double HeightCm)
	{
		const auto* Kind=otgkite::Plant(Key);
		if (!Kind || Places.IsEmpty()) return;
		for (const auto* Path : Kind->Meshes)
		{
			if (!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FString(Path)))) continue;
			if (auto* Mesh=LoadObject<UStaticMesh>(nullptr,Path))
			{
				const double S=HeightCm/FMath::Max(1.,Mesh->GetBoundingBox().GetSize().Z);
				for (auto& F : Places) F.SetScale3D(F.GetScale3D()*S);
				Plant(Mesh,Places,57);
				return;
			}
		}
		Places.Reset();
	};
	Understory(TEXT("kite_ferns"),Ferns,Region==ERegion::Warm ? 101.:82.);
	if (Sparse && Grid)
	{
		// Treeless links and desert courses still have patches of low
		// cover. Restrict new clumps to photo-supported native rough.
		TArray<FTransform> Scrub;
		for (int32 I=0;I<24000 && Scrub.Num()<1100;++I)
		{
			const V2 P(D.MinX-D.HeightX0+Rand.FRand()*(D.MaxX-D.MinX),D.HeightZ1-D.MaxZ+Rand.FRand()*(D.MaxZ-D.MinZ));
			if (P.X<4. || P.Y<4. || P.X>Land-4. || P.Y>Land-4.) continue;
			const auto Lie=otg::Surface(D.SurfaceCodeAt(D.HeightX0+P.X,D.HeightZ1-P.Y));
			if (Lie!=otg::Surface::Native && Lie!=otg::Surface::DeepRough) continue;
			if (Vegetation[int32(P.Y*Grid/Land)*Grid+int32(P.X*Grid/Land)]<38 || !Free(P,1.,true)) continue;
			if (Habitats.Num()<50) Habitats.Add(P);
			for (int32 J=0;J<4 && Scrub.Num()<1100;++J)
			{
				const V2 Q=P+V2(Rand.FRandRange(.1,1.2),0).GetRotated(Rand.FRand()*360.);
				if (Free(Q,.6,true)) Scrub.Emplace(FRotator(0,Rand.FRand()*360.,0),Ground(Q)-Z*4.,V(Rand.FRandRange(.55,1.12)));
			}
		}
		Understory(Region==ERegion::Dry ? TEXT("kite_fieldgrass") : TEXT("kite_heather"),Scrub,37.);
		UE_LOG(LogTemp,Display,TEXT("Open rough: %d low clumps"),Scrub.Num());
	}
	auto Batch=[&](const FModel& M,const TArray<FTransform>& Locations,int32 Range)
	{
		if (Locations.IsEmpty()) return;
		if (auto* Prototype=Model(M))
		{
			Plant(Prototype->GetStaticMesh(),Locations,Range);
			Course.Parts.Remove(Prototype);
			Prototype->DestroyComponent();
		}
	};
	Batch(Timber(false),Logs,100);
	Batch(Timber(true),Snags,155);
	Batch(Floor(Region==ERegion::Dry),Litter,31);
	Batch(Blooms(Region==ERegion::Alpine ? C(.39f,.25f,.58f) : Region==ERegion::Warm ? C(.79f,.29f,.061f) : C(.72f,.6f,.23f)),Flowers,44);
	UE_LOG(LogTemp,Display,TEXT("Forest edges: %d saplings, %d ferns, %d logs, %d snags, %d litter patches, %d flower clusters"),
		Saplings,Ferns.Num(),Logs.Num(),Snags.Num(),Litter.Num(),Flowers.Num());
}
