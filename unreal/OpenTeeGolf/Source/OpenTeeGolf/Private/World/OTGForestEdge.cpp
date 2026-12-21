#include "World/OTGScenery.h"
#include "World/OTGTreeHabitat.h"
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
		G.Rod(Base,Base+Axis*L,.17,.085,Wood*.15f,10);
		G.Rod(Base+Axis*L,Base+Axis*(L+.028),.084,.074,Wood*.71f,10);
		for (int32 I=0;I<7;++I)
		{
			const V Root=Base+Axis*(L*(.33+.093*I));
			const V Dir=Axis*.21+Y*(.28*FMath::Cos(I*2.3))+U*(.31*FMath::Abs(FMath::Sin(I*2.3)));
			G.Rod(Root,Root+Dir,.044,.018,Wood*.18f,5);
		}
		for (int32 I=0;I<4;++I)
			G.Rod(Base+Axis*(L-.23),Base+Axis*(L+.08+I*.075)+U*(.053*FMath::Cos(2.*I))+Y*(.061*FMath::Sin(2.*I)),.036,0.,Wood*.56f,4);
		return G;
	}

	// A low mound with irregular shoulders of bark. Only short portions
	// break through the soil. The mesh can also use the plain UV tint
	// on installations without the shrub pack.
	static FModel RootPlate(int32 Variant, bool Conifer)
	{
		FRandomStream R(6723+Variant*197+(Conifer ? 359 : 0));
		FModel M;
		const C Soil(.017f,.012f,.006f);
		const C Bark=Conifer ? C(.033f,.022f,.012f) : C(.04f,.036f,.023f);
		constexpr int32 Sectors=21;
		V Rim[Sectors], Lip[Sectors];
		for (int32 J=0;J<Sectors;++J)
		{
			const V U=FRotator(0.,J*360./Sectors,0.).Vector();
			Lip[J]=U*R.FRandRange(.26f,.39f)+Z*R.FRandRange(.042f,.073f);
			Rim[J]=U*R.FRandRange(.55f,.88f)-Z*.06;
		}
		for (int32 J=0;J<Sectors;++J)
		{
			const int32 N=(J+1)%Sectors;
			M.Face(Z*.092,Lip[J],Lip[N],Lip[N],Soil*.82f);
			M.Face(Lip[J],Rim[J],Rim[N],Lip[N],Soil*R.FRandRange(.85f,1.18f));
		}
		for (const FVector3f& P : M.Positions) M.UVs.Emplace(P.X,P.Z);
		auto Ridge=[&](V Base,V Axis,double Length,double Width,double Lift)
		{
			const V Side=Z^Axis;
			const double Bend=R.FRandRange(-.23,.23), Phase=R.FRandRange(0.,6.28);
			const double U=R.FRand(), W=R.FRand();
			V Prev[7];
			constexpr int32 Steps=11;
			for (int32 J=0;J<=Steps;++J)
			{
				const double T=double(J)/Steps, Taper=1.-.84*T;
				const V Centre=Base+Axis*(Length*T)+Side*(Bend*FMath::Sin(5.*T)*T)
					+Z*(Lift*FMath::Square(1.-T)-.048*T*T+.021*FMath::Sin(T*10.+Phase));
				V Row[7];
				for (int32 K=0;K<7;++K)
				{
					const double A=(K-3)*.54;
					Row[K]=Centre+Side*(FMath::Sin(A)*Width*Taper)
						+Z*(FMath::Cos(A)*Width*Taper*.62-.008*FMath::Square(K-3));
					if (J && K)
					{
						M.Face(Prev[K-1],Row[K-1],Row[K],Prev[K],Bark);
						const double X0=U+(K-1)*Width*.52, X1=U+K*Width*.52;
						const double Y0=W+Length*(J-1)/Steps, Y1=W+Length*T;
						M.UVs.Emplace(X0,Y0); M.UVs.Emplace(X0,Y1);
						M.UVs.Emplace(X1,Y1); M.UVs.Emplace(X1,Y0);
					}
				}
				for (int32 K=0;K<7;++K) Prev[K]=Row[K];
			}
		};
		const int32 Count=Conifer ? 4 : 3+Variant;
		for (int32 J=0;J<Count;++J)
		{
			const V U=FRotator(0.,J*360./Count+R.FRandRange(-31.f,31.f),0.).Vector();
			const double L=R.FRandRange(.54,1.29);
			Ridge(U*.053,U,L,R.FRandRange(.079,.15),R.FRandRange(.044,.133));
			if ((J+Variant)%2==0)
				Ridge(U*(L*.38),U.RotateAngleAxis(R.FRandRange(18.,41.),Z),L*.57,.066,.026);
		}
		// The prop builder splits each face for flat-sided models. Average
		// matching normals here to keep the rounded profile across UV seams.
		TMap<FVector3f,FVector3f> Sum;
		for (int32 I=0;I<M.Positions.Num();++I)
			Sum.FindOrAdd(M.Positions[I],FVector3f::ZeroVector)+=M.Normals[I];
		for (int32 I=0;I<M.Positions.Num();++I)
			M.Normals[I]=Sum.FindChecked(M.Positions[I]).GetSafeNormal();
		return M;
	}

	static FModel LitterPatch(bool Needles,int32 Variant)
	{
		FModel M;
		FRandomStream R(973+Variant*913);
		for (int32 I=0;I<(Needles ? 130:49);++I)
		{
			const V U=FRotator(0,R.FRandRange(0.f,360.f),0).Vector();
			const V P=U*R.FRandRange(.06f,.71f)+Z*R.FRandRange(.004f,.016f);
			const V A=FRotator(0,R.FRandRange(0.f,360.f),0).Vector()*R.FRandRange(.032f,.066f);
			const V B=(Z^A)*(Needles ? .043 : R.FRandRange(.33f,.67f));
			const C Tint=(Needles ? C(.042f,.021f,.008f) : I%4 ? C(.048f,.021f,.004f) : C(.028f,.023f,.007f))*R.FRandRange(.35f,1.2f);
			if (Needles) M.Face(P-A,P-B,P+A+Z*.008,P+B,Tint);
			else
			{
				const V Top=P+A+Z*R.FRandRange(.001f,.022f), Mid=P+Z*.006;
				for (double Sign : {-1.,1.})
				{
					const V H=P+B*Sign-A*.19, Tip=P+B*(Sign*.52)+A*.54+Z*.006;
					if (Sign>0)
					{
						M.Face(P-A,Mid,Tip,H,Tint);
						M.Face(Mid,Top,Tip,Tip,Tint*.88f);
					}
					else
					{
						M.Face(P-A,H,Tip,Mid,Tint*.61f);
						M.Face(Mid,Tip,Top,Top,Tint*.72f);
					}
				}
			}
		}
		return M;
	}

	static FModel FallenLimb(int32 Variant)
	{
		FModel M;
		const C Bark(.021f,.013f,.008f);
		FRandomStream R(3401+Variant*563);
		V A=Z*.035;
		for (int32 I=0; I<6; ++I)
		{
			const V B=.31*(I+1)*X+Y*R.FRandRange(-.095f,.095f)+Z*R.FRandRange(.008f,.042f);
			M.Rod(A,B,.057-.008*I,.049-.008*I,Bark,7);
			if (I%2)
			{
				const V Twig=B+X*.21+Y*(I==3 ? .38:-.24)+Z*.054;
				M.Rod(B,Twig,.024,.009,Bark,5);
				M.Rod(Twig,Twig+X*.22+Z*.074,.009,.001,Bark,4);
			}
			A=B;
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
	TArray<FTransform> Logs,Snags,Ferns,Flowers,Shrubs;
	TArray<FTransform> RootSets[6], Litter[6], Limbs[3];
	int32 Plates=0, Pieces=0, Branches=0;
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
		// Trunk detail is independent of the open-side test. A solitary
		// mature tree can have exposed roots without spawning a thicket.
		const otg::wood::FSite Site(Root*100.,T.H,T.Kind);
		FRandomStream Local(Site.Seed);
		const int32 Group=Site.Conifer ? 3 : 0;
		const auto GroundLie=otg::Surface(D.SurfaceCodeAt(D.HeightX0+Root.X,D.HeightZ1-Root.Y));
		const bool Kept=GroundLie==otg::Surface::Rough;
		if (!Site.Palm && Site.Maturity>.08f && Free(Root,.84,true,true))
		{
			const V2 Dir=V2(1.,0.).GetRotated(Local.FRand()*360.);
			const double Size=(.45+.66*Site.Maturity)*(Site.Conifer ? .82:1.)*(Kept ? .79:1.);
			auto Plate=Fit(Root,Dir,Size);
			// Skip a root plate straddling a step or a ditch rather than
			// leaving the tips hanging on the downhill side.
			bool Fits=true;
			for (int32 Side=0; Side<5; ++Side)
			{
				const V2 Reach=Dir.GetRotated(72.*Side)*Size;
				const double Plane=Plate.GetRotation().GetAxisZ().Z;
				const V2 Slope(Plate.GetRotation().GetAxisZ());
				const double Delta=Height(Root+Reach)-Height(Root)+(Slope|Reach)/Plane;
				if (Delta<-.10*Size || Delta>.22*Size) { Fits=false; break; }
			}
			if (Fits)
			{
				Plate.AddToTranslation(-Z*(1.3*Size));
				RootSets[Group+Local.RandRange(0,2)].Add(Plate);
				++Plates;
			}
			const int32 Count=Kept ? (Local.FRand()<.25f+Site.Maturity*.47f ? 1:0) : Local.RandRange(1,3);
			for (int32 J=0; J<Count && Pieces<20000; ++J)
			{
				const V2 Axis=Dir.GetRotated(J*132.+Local.FRandRange(-25.f,25.f));
				const V2 Q=Root+Axis*Local.FRandRange(.68f,1.83f)*Size;
				if (!Free(Q,.37,true,true)) continue;
				Litter[Group+Local.RandRange(0,2)].Add(Fit(Q,Axis,Local.FRandRange(.61f,1.07f)));
				++Pieces;
			}
			if (!Kept && Branches<440 && Local.FRand()<.028+.48*Site.Stress)
			{
				const double Scale=Local.FRandRange(.47f,.94f);
				const V2 A=Root+Dir*1.32, B=A+V2(-Dir.Y,Dir.X)*(1.86*Scale);
				if (Free(A,.42,true) && Free(B,.42,true) && Free((A+B)*.5,.42,true) &&
					FMath::Abs(Height((A+B)*.5)-(Height(A)+Height(B))*.5)<.05*Scale)
				{
					Limbs[Local.RandRange(0,2)].Emplace((Ground(B)-Ground(A)).Rotation(),Ground(A),V(Scale));
					++Branches;
				}
			}
		}
		const V2 U=V2(1,0).GetRotated(Rand.FRand()*360.);
		const V2 P=Root+U*Rand.FRandRange(2.4,5.7);
		if (NearTree(P+U*5.,4.) || !(NearTree(Root-U*5.4,4.8) || NearTree(Root+V2(-U.Y,U.X)*5.,4.6))) continue;
		const double Leaf=Grid ? Vegetation[int32(P.Y*Grid/Land)*Grid+int32(P.X*Grid/Land)]/255. : .52;
		if (Grid && Leaf<.06 && Region!=ERegion::Dry) continue;
		if (Rand.FRand()>(Sparse ? .44:.74)+.26*Leaf || !Free(P,.74,true)) continue;
		const auto Lie=otg::Surface(D.SurfaceCodeAt(D.HeightX0+P.X,D.HeightZ1-P.Y));
		const bool Wild=Lie!=otg::Surface::Rough;
		if (Wild && Habitats.Num()<120) Habitats.Add(P);
		// Saplings and shrubs share gaps. The taller growth stays on the
		// wild side. Neighbouring stands alternate between scrub and glades.
		const double Patch=FMath::PerlinNoise2D(P/22.)+.44*FMath::PerlinNoise2D(P/6.);
		const bool Grow=Wild && !Sparse && Leaf>.18 && Patch>-.31;
		bool Sapling=false;
		if (Grow && Saplings<1080 && !Site.Palm && Site.Maturity>.16f && Local.FRand()<.29+.34*Site.Maturity)
		{
			const int32 Count=Local.FRand()<.31 ? 3:1;
			for (int32 K=0; K<Count && Saplings<1080; ++K)
			{
				const V2 Q=K==0 ? P : P+U.GetRotated(K==1 ? 102.:-111.)*Local.FRandRange(1.45f,2.95f);
				if (K && (!Free(Q,.68,true) || otg::Surface(D.SurfaceCodeAt(D.HeightX0+Q.X,D.HeightZ1-Q.Y))==otg::Surface::Rough)) continue;
				if (NearTree(Q,1.55)) continue;
				const double H=K==0 ? Local.FRandRange(205.f,420.f) : Local.FRandRange(83.f,214.f);
				const double Scale=H/FMath::Max(100.,T.Mesh->GetBoundingBox().GetSize().Z);
				const double Width=Scale*Local.FRandRange(.65f,.93f);
				Young.FindOrAdd(T.Mesh).Emplace(FRotator(0,Local.FRand()*360.,0),Ground(Q)-Z*5.,V(Width,Width,Scale));
				++Saplings;
				Sapling=true;
			}
		}
		if (Grow && D.TreeDesign.bBushes && Local.FRand()<(.29+.45*Patch)*D.TreeDesign.BushDensity)
		{
			const int32 Count=Local.RandRange(3,7);
			for (int32 K=0; K<Count && Shrubs.Num()<1550; ++K)
			{
				const double Taper=double(K)/Count;
				const V2 Q=P+U*(Taper*2.45)+V2(-U.Y,U.X)*Local.FRandRange(-1.76f,1.76f);
				if (!Free(Q,.75,true) || (Sapling && (Q-P).SizeSquared()<1.) ||
					otg::Surface(D.SurfaceCodeAt(D.HeightX0+Q.X,D.HeightZ1-Q.Y))==otg::Surface::Rough) continue;
				const double Size=(1.-.66*Taper)*Local.FRandRange(.70f,1.31f);
				Shrubs.Emplace(FRotator(0,Local.FRand()*360.,0),Ground(Q)-Z*6.,V(Size,Size,Size*Local.FRandRange(.63f,1.11f)));
			}
		}
		if (!Sparse && Leaf>.22 && Ferns.Num()<3400)
			for (int32 K=0;K<3 && Ferns.Num()<3400;++K)
			{
				const V2 Q=P+U.GetRotated(121.*K)*Rand.FRandRange(.31,1.17);
				if (Free(Q,.4,true)) Ferns.Emplace(FRotator(0,Rand.FRand()*360.,0),Ground(Q)-Z*4.,V(Rand.FRandRange(.25,.63)));
			}
		if (Wild && !Sapling && !Sparse && Rand.FRand()<.08+.28*Site.Stress && Logs.Num()<200)
		{
			const V2 End=P+V2(-U.Y,U.X)*3.15;
			const V2 Mid=(P+End)*.5;
			if (Free(Mid,.86,true) && Free(End,.85,true) && FMath::Abs(Height(Mid)-.5*(Height(P)+Height(End)))<.12)
				Logs.Emplace((Ground(End)-Ground(P)).Rotation(),Ground(P),V(1.));
		}
		else if (Wild && !Sapling && !Sparse && Snags.Num()<90 && Rand.FRand()<.026+.20*Site.Stress && !NearTree(P,2.2))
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
	Understory(TEXT("gv_shrubs"),Shrubs,Region==ERegion::Warm ? 164.:132.);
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
	auto Batch=[&](const FModel& M,const TArray<FTransform>& Locations,int32 Range,bool RootBark=false)
	{
		if (Locations.IsEmpty()) return;
		if (auto* Prototype=Model(M,RootBark))
		{
			Plant(Prototype->GetStaticMesh(),Locations,Range);
			Course.Parts.Remove(Prototype);
			Prototype->DestroyComponent();
		}
	};
	Batch(Timber(false),Logs,100);
	Batch(Timber(true),Snags,155);
	for (int32 I=0;I<6;++I)
	{
		Batch(RootPlate(I%3,I>=3),RootSets[I],57,true);
		Batch(LitterPatch(I>=3,I%3),Litter[I],22);
	}
	for (int32 I=0;I<3;++I) Batch(FallenLimb(I),Limbs[I],49);
	Batch(Blooms(Region==ERegion::Alpine ? C(.39f,.25f,.58f) : Region==ERegion::Warm ? C(.79f,.29f,.061f) : C(.72f,.6f,.23f)),Flowers,44);
	UE_LOG(LogTemp,Display,TEXT("Forest edges: %d saplings, %d ferns, %d logs, %d snags, %d litter patches, %d flower clusters"),
		Saplings,Ferns.Num(),Logs.Num(),Snags.Num(),Pieces,Flowers.Num());
	UE_LOG(LogTemp,Display,TEXT("Tree habitat: %d root plates, %d shrubs, %d fallen limbs"),Plates,Shrubs.Num(),Branches);
}
