#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"

namespace otg::scenery
{
	// Front is +X. Inlaid numerals stay readable without a font atlas or per-hole textures.
	static FModel Sign(int32 Number,int32 Par)
	{
		FModel M;
		for (double S : {-1.,1.})
		{
			M.Box({0,.42*S,.55},{.095,.095,1.45},Wood);
			M.Box({0,.42*S,1.29},{.12,.12,.05},Iron);
		}
		M.Box({0,0,.95},{.09,.91,.58},Wood);
		M.Box({.047,0,.95},{.015,.815,.49},Pine);
		M.Box({0,0,1.25},{.18,1.05,.065},Wood*1.22f);
		M.Box({.058,-.104,.95},{.008,.009,.33},Cream);
		auto Digit=[&](int32 N,double Offset,double Scale)
		{
			const uint8 Bits[]={63,6,91,79,102,109,125,7,127,111};
			const int32 U[]={0,1,1,0,-1,-1,0},H[]={2,1,-1,-2,-1,1,0};
			for (int32 I=0;I<7;++I) if (Bits[N%10]&(1<<I))
				M.Box({.06,Offset-U[I]*Scale,.95+H[I]*Scale},
					{.009,(U[I] ? .33:1.89)*Scale,(U[I] ? 1.84:.33)*Scale},Cream);
		};
		if (Number>=10) Digit(Number/10,.254,.073);
		Digit(Number,Number>=10 ? .063:.15,.073);
		Digit(Par,-.307,.042);
		// P for par
		M.Box({.06,-.169,.95},{.01,.014,.17},Cream);
		for (double H : {.95,1.031}) M.Box({.06,-.203,H},{.01,.075,.014},Cream);
		M.Box({.06,-.24,.99},{.01,.014,.09},Cream);
		return M;
	}

	static FModel Bench()
	{
		FModel M;
		for (double S : {-1.,1.})
		{
			const double B=S*.66;
			for (double End : {-.17,.17}) M.Box({End,B,.16},{.064,.064,.5},Iron);
			M.Box({0,B,.4},{.47,.065,.065},Iron);
			M.Box({-.19,B,.63},{.045,.045,.53},Iron);
			M.Box({.15,B,.53},{.035,.04,.24},Iron);
			M.Box({0,B,.654},{.42,.065,.04},Wood);
		}
		for (int32 I=-2;I<=2;++I) M.Box({.096*I,0,.45},{.086,1.84,.045},Wood*(1.f+.045f*I));
		for (int32 I=0;I<3;++I) M.Box({-.155-.01*I,0,.64+.11*I},{.045,1.84,.094},Wood*(1.f+.07f*I));
		return M;
	}

	static FModel Washer()
	{
		FModel M;
		M.Rod(-Z*.25,Z*.83,.044,.044,Iron);
		M.Rod(Z*.015,Z*.065,.155,.12,Iron,12);
		M.Box(Z*.89,{.24,.33,.34},Pine);
		M.Box(Z*1.065,{.26,.35,.043},Iron);
		M.Rod(Z*1.07,Z*1.18,.023,.023,Cream);
		M.Rod(Z*1.18-Y*.105,Z*1.18+Y*.105,.033,.033,Iron);
		M.Oval({.12,0,.91},{.009,.06,.06},Cream);
		M.Box({0,-.19,.84},{.04,.07,.04},Iron);
		M.Box({.04,-.21,.696},{.134,.039,.31},C(.37f,.4f,.35f));
		return M;
	}

	static FModel Basket()
	{
		FModel M;
		M.Rod(-Z*.09,Z*.72,.218,.23,Iron,16);
		for (int32 I=0;I<16;++I)
		{
			const V Dir=FRotator(0,I*22.5,0).Vector();
			M.Rod(Dir*.22-Z*.06,Dir*.232+Z*.68,.037,.037,Wood*.68f,5);
		}
		M.Rod(Z*.665,Z*.725,.283,.283,Iron,16);
		M.Rod(Z*.726,Z*.738,.164,.164,C(.004f,.004f,.004f),16);
		return M;
	}

	static FModel Rake()
	{
		FModel M;
		M.Rod({-.22,0,.078},{1.48,0,.026},.017,.017,Pine);
		M.Rod({1.26,0,.032},{1.48,0,.026},.023,.023,Iron);
		M.Box({-.22,0,.071},{.06,.55,.033},Iron);
		for (int32 I=-8;I<=8;++I) M.Box({-.22,I*.032,.032},{.016,.012,.067},Iron);
		return M;
	}
}

void FOTGScenery::Amenities()
{
	using namespace otg::scenery;
	const auto& D=*Course.Data;
	auto XY=[&](V P){return V2(P.X-D.HeightX0,D.HeightZ1-P.Z);};
	auto Place=[&](const FModel& G,V2 P,V2 Face,double R)
	{
		if (auto* Comp=Model(G))
		{
			Comp->SetWorldLocationAndRotation(Ground(P),V(Face,0.).Rotation());
			Comp->SetCullDistance(14000.f);
			Fixtures.Emplace(P,R);
		}
	};
	// A single mesh and instance group per repeated prop, including
	// courses with hundreds of bunkers. Signs carry individual hole numbers.
	TArray<FTransform> Carts,Benches,Washers,Baskets,Tools,Posts[3];
	auto Batch=[&](const FModel& M,const TArray<FTransform>& Items,int32 Range)
	{
		if (Items.IsEmpty()) return;
		if (auto* C=Model(M))
		{
			Course.Instances(C->GetStaticMesh(),Items,Range*75,Range*100);
			Course.Parts.Remove(C);
			C->DestroyComponent();
		}
	};
	auto* Cart=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/KerbsideCars/Meshes/SM_KS_GolfCart2.SM_KS_GolfCart2"));
	int32 Stations=0,Markers=0,Rakes=0;
	for (const FOTGHole& Hole : D.Holes)
	{
		if (Hole.Tees.IsEmpty() || Hole.Number<1 || Hole.Par<1) continue;
		const V2 Green=XY(Hole.GreenCenter);
		V2 Tee=XY(Hole.Tees.CreateConstIterator().Value());
		for (const auto& T : Hole.Tees)
			if ((XY(T.Value)-Green).SizeSquared()>(Tee-Green).SizeSquared()) Tee=XY(T.Value);
		const V2 Target=Hole.Aims.Num() ? XY(Hole.Aims[0]) : Green;
		if ((Target-Tee).Size()<4.) continue;
		const V2 Along=(Target-Tee).GetSafeNormal(),Side(-Along.Y,Along.X);
		// Prefer the path side of the back tee. Keep the approach behind
		// the ball and the centre of every tee clear.
		double Best=100.;
		V2 Site=V2::ZeroVector,Out=Side;
		for (double S : {-1.,1.}) for (double R=5.;R<=19.;R+=1.)
			for (double Back : {1.,3.,5.,7.})
			{
				const V2 P=Tee+Side*(R*S)-Along*Back;
				const double Score=R+.46*Back-(Mask(TEXT("path"),P+Side*(S*3.5))>92 ? 7. : 0.);
				if (Score<Best && Free(P,1.15))
				{
					Site=P; Out=Side*S; Best=Score;
				}
			}
		if (Best<100.)
		{
			++Stations;
			Place(Sign(Hole.Number,Hole.Par),Site,-Out,.62);
			for (const auto& Item : {TPair<double,double>(-2.1,1.),{1.4,.39},{-4.,.46}})
			{
				const V2 P=Site+Along*Item.Key;
				if (!Free(P,Item.Value)) continue;
				auto& Items=Item.Key>0 ? Washers : Item.Key<-3. ? Baskets : Benches;
				Items.Emplace(V(-Out,0).Rotation(),Ground(P));
				Fixtures.Emplace(P,Item.Value);
			}
			if (Stations==1) UE_LOG(LogTemp,Display,TEXT("First tee sign %s facing %s"),*Ground(Site).ToString(),*V(-Out,0).ToString());
			if (Cart && Hole.Number%3==1)
			{
				for (double B=4.;B<=15.;B+=1.)
				{
					const V2 P=Site-Along*B+Out*2.4;
					if (!Free(P,1.68) || Mask(TEXT("path"),P+Out*3.2)<86) continue;
					const FBox Box=Cart->GetBoundingBox();
					const double Scale=245./FMath::Max(1.,FMath::Max(Box.GetSize().X,Box.GetSize().Y));
					const V2 Right(-Along.Y,Along.X);
					const V2 Slope=Along*((Height(P+Along)-Height(P-Along))*.5)+Right*((Height(P+Right*.6)-Height(P-Right*.6))/1.2);
					const FQuat Q=FRotationMatrix::MakeFromZX(V(-Slope,1.),V(Along,0)).ToQuat()*FRotator(0,Box.GetSize().X<Box.GetSize().Y ? 90.:0.,0).Quaternion();
					const V Pivot(Box.GetCenter().X,Box.GetCenter().Y,Box.Min.Z);
					Carts.Emplace(Q,Ground(P)-Q.RotateVector(Pivot*Scale),V(Scale));
					Fixtures.Emplace(P,1.65);
					break;
				}
			}
		}
		// Measure to the centre of the green even on a dogleg. Search
		// along an arc, so moving to the rough preserves the yardage.
		for (int32 Yard : {100,150,200})
		{
			const double Radius=Yard*.9144;
			if ((Green-Tee).Size()<Radius+30. || Hole.Par<4) continue;
			V2 Back=Tee;
			for (const auto& Point : Hole.Path)
				if ((XY(Point)-Green).Size()>=Radius) Back=XY(Point);
			const V2 Start=(Back-Green).GetSafeNormal();
			for (double S : {-1.,1.}) for (double Offset=5.;Offset<48.;Offset+=1.)
			{
				const V2 P=Green+Start.GetRotated(S*FMath::RadiansToDegrees(Offset/Radius))*Radius;
				if (Mask(TEXT("fairway"),P)<20 || !Free(P,.28)) continue;
				Posts[(Yard-100)/50].Emplace(V(Start,0).Rotation(),Ground(P));
				Fixtures.Emplace(P,.28);
				++Markers;
				break;
			}
		}
	}
	if (Carts.Num())
	{
		auto* Group=Course.Instances(Cart,Carts,13500,19000,5);
		for (int32 I=0;I<Carts.Num();++I) Group->SetCustomData(I,{.67f,.59f,.41f,.18f,0.f},false);
		Group->MarkRenderStateDirty();
	}

	// Walk the actual bunker margins, leaving at least 15 m between rakes.
	const auto* Sand=Course.MaskPixels.Find(TEXT("bunker"));
	TArray<V2> Heads;
	if (Sand && Sand->Channels==1 && Sand->W>2 && Sand->H>2 && Sand->Pixels.Num()==int64(Sand->W)*Sand->H)
	{
		// Distribute a bounded number across the whole course even if
		// a large cluster of traps lies along one edge of the map.
		TArray<int32> Rows;
		for (int32 J=1;J<Sand->H-1;++J) Rows.Add(J);
		FRandomStream Rand(Seed);
		for (int32 I=Rows.Num()-1;I>0;--I) Rows.Swap(I,Rand.RandRange(0,I));
		for (int32 J : Rows) for (int32 I=1;I<Sand->W-1 && Rakes<160;++I)
		{
			const uint8* K=&Sand->Pixels[J*Sand->W+I];
			if (*K<128 || *K>175 || (K[-1]>=128 && K[1]>=128 && K[Sand->W]>=128 && K[-Sand->W]>=128)) continue;
			const V2 Edge((I+.5)*Land/Sand->W,(J+.5)*Land/Sand->H);
			if (Heads.ContainsByPredicate([&](V2 P){return (P-Edge).SizeSquared()<225.;})) continue;
			const V2 N=V2(K[-1]-K[1],K[-Sand->W]-K[Sand->W]).GetSafeNormal();
			const V2 P=Edge+N*1.48,Axis(-N.Y,N.X),End=P+Axis*1.48;
			if (N.IsNearlyZero() || !Free(P,.32) || !Free(End,.23) || !Free((P+End)*.5,.26)) continue;
			if (FMath::Abs(Height((P+End)*.5)-.5*(Height(P)+Height(End)))>.035) continue;
			Tools.Emplace((Ground(End)-Ground(P)).Rotation(),Ground(P));
			Heads.Add(P);
			Fixtures.Emplace((P+End)*.5,1.);
			++Rakes;
		}
	}
	Batch(Bench(),Benches,108);
	Batch(Washer(),Washers,85);
	Batch(Basket(),Baskets,85);
	Batch(Rake(),Tools,56);
	for (int32 I=0;I<3;++I)
	{
		FModel Post;
		Post.Rod(-Z*.15,Z*.59,.054,.052,Iron);
		Post.Rod(Z*.59,Z*.78,.056,.056,I==1 ? Cream : I==0 ? C(.54f,.023f,.016f) : C(.02f,.1f,.48f));
		Batch(Post,Posts[I],123);
	}
	UE_LOG(LogTemp,Display,TEXT("Amenities: %d tee stations, %d yardage posts, %d rakes, %d parked golf carts, %d benches, %d washers, %d bins"),Stations,Markers,Rakes,Carts.Num(),Benches.Num(),Washers.Num(),Baskets.Num());
}
