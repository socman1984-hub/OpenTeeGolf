#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Components/DecalComponent.h"

namespace otg::scenery
{
	// Front is +X. Inlaid numerals stay readable without a font atlas or per-hole textures.
	static FModel Sign(int32 Number,int32 Par,C WoodTone,C Enamel,bool Alpine)
	{
		FModel M;
		for (double S : {-1.,1.})
		{
			M.Box({0,.42*S,.55},{.095,.095,1.45},WoodTone);
			M.Box({0,.42*S,.068},{.105,.105,.19},Iron);
			M.Box({0,.42*S,1.29},{.12,.12,.05},Iron);
		}
		const C Brass(.25f,.154f,.058f);
		M.Box({0,0,.95},{.09,.91,.58},WoodTone);
		M.Box({.047,0,.95},{.015,.815,.49},Enamel);
		M.Box({0,0,1.25},{.18,1.05,.065},WoodTone*1.22f);
		M.Box({0,0,1.288},{.19,1.065,.011},Iron);
		for (double S : {-1.,1.})
		{
			M.Box({.056,0,.95+S*.221},{.003,.764,.006},Brass);
			M.Box({.056,S*.382,.95},{.003,.006,.448},Brass);
			for (double T : {-1.,1.})
			{
				const V Bolt(.05,.427*S,.95+T*.193);
				M.Rod(Bolt-X*.014,Bolt+X*.011,.014,.009,Brass,10);
			}
			if (Alpine) M.Rod({0,.59*S,1.30},{0,0,1.46},.051,.055,WoodTone,12);
		}
		M.Box({.058,-.104,.95},{.008,.009,.33},Cream);
		// A compact engraved alphabet. Coordinates are in the sign face,
		// measured right and upwards from the centre of each character.
		auto Letter=[&](TCHAR Glyph,double At,double Height,double Size)
		{
			auto Line=[&](std::initializer_list<FVector2D> Points)
			{
				V Prev=V::ZeroVector;
				const double Half=Size*.058;
				for (const FVector2D& Pt : Points)
				{
					const V P(.061,At-Pt.X*Size,Height+Pt.Y*Size);
					if (!Prev.IsZero())
					{
						const V Step=(P-Prev).GetSafeNormal(),Side=(X^Step)*Half;
						const V A=Prev-Step*(Half*.43),B=P+Step*(Half*.43);
						M.Face(A-Side,B-Side,B+Side,A+Side,Cream);
					}
					Prev=P;
				}
			};
			switch (Glyph)
			{
			case '1': Line({{-.21,.31},{.03,.5},{.03,-.5}}); Line({{-.19,-.5},{.23,-.5}}); break;
			case '2': Line({{-.28,.33},{-.15,.5},{.14,.5},{.28,.36},{.28,.18},{-.27,-.42},{-.27,-.5},{.29,-.5}}); break;
			case '3': Line({{-.28,.5},{.25,.5},{-.05,.08},{.15,.08},{.28,-.08},{.28,-.34},{.13,-.5},{-.15,-.5},{-.28,-.37}}); break;
			case '4': Line({{.16,-.5},{.16,.5},{-.32,-.18},{.32,-.18}}); break;
			case '5': Line({{.26,.5},{-.21,.5},{-.26,.05},{.14,.05},{.28,-.09},{.28,-.33},{.13,-.5},{-.13,-.5},{-.28,-.37}}); break;
			case '6': Line({{.22,.46},{.01,.5},{-.2,.32},{-.28,.05},{-.28,-.31},{-.12,-.5},{.11,-.5},{.27,-.34},{.27,-.12},{.11,.04},{-.09,.04},{-.28,-.09}}); break;
			case '7': Line({{-.29,.5},{.29,.5},{-.13,-.5}}); break;
			case '8': case '9': case '0':
				Line({{-.28,0},{-.28,.32},{-.12,.5},{.12,.5},{.28,.32},{.28,0}});
				if (Glyph!='0') Line({{-.28,0},{.28,0}});
				if (Glyph=='9') Line({{.28,0},{.18,-.33},{-.06,-.5},{-.23,-.48}});
				else Line({{-.28,0},{-.28,-.32},{-.12,-.5},{.12,-.5},{.28,-.32},{.28,0}});
				break;
			case 'P': case 'R':
				Line({{-.28,-.5},{-.28,.5},{.12,.5},{.28,.34},{.28,.13},{.12,-.03},{-.28,-.03}});
				if (Glyph=='R') Line({{0,-.03},{.29,-.5}});
				break;
			case 'A': Line({{-.33,-.5},{0,.5},{.33,-.5}}); Line({{-.21,-.14},{.21,-.14}}); break;
			}
		};
		auto NumberAt=[&](int32 Value,double Offset,double H,double Width)
		{
			const FString Digits=FString::FromInt(Value);
			const double Size=FMath::Min(.288,Width/(Digits.Len()*.85));
			for (int32 I=0;I<Digits.Len();++I)
				Letter(Digits[I],Offset+(.5*(Digits.Len()-1)-I)*Size*.85,H,Size);
		};
		NumberAt(Number,.145,.95,.41);
		Letter('P',-.181,1.068,.062);
		Letter('A',-.24,1.068,.062);
		Letter('R',-.299,1.068,.062);
		NumberAt(Par,-.24,.891,.147);
		return M;
	}

	static FModel Bench(C WoodTone,bool Timber)
	{
		FModel M;
		for (double S : {-1.,1.})
		{
			const double B=S*.66;
			for (double End : {-.17,.17})
			{
				M.Box({End,B,.16},Timber ? V(.104,.102,.5) : V(.064,.064,.5),Timber ? WoodTone*.61f:Iron);
				M.Box({End,B,.025},{.121,.125,.082},Iron);
			}
			M.Rod({-.16,B,.17},{.15,B,.386},.018,.018,Iron);
			M.Box({0,B,.4},{.47,.065,.065},Iron);
			M.Box({-.19,B,.63},{.045,.045,.53},Iron);
			M.Box({.15,B,.53},{.035,.04,.24},Iron);
			M.Box({0,B,.654},{.42,.065,.04},WoodTone*1.12f);
			for (int32 I=-2;I<=2;++I)
				M.Rod({.096*I,B,.471},{.096*I,B,.474},.007,.006,Iron);
			for (int32 I=0;I<3;++I)
				M.Rod({-.135-.01*I,B,.64+.11*I},{-.129-.01*I,B,.64+.11*I},.009,.007,Iron);
		}
		for (int32 I=-2;I<=2;++I) M.Box({.096*I,0,.45},{.086,1.84,.045},WoodTone*(1.f+.045f*I));
		for (int32 I=0;I<3;++I) M.Box({-.155-.01*I,0,.64+.11*I},{.045,1.84,.094},WoodTone*(1.f+.07f*I));
		M.Box({-.138,0,.75},{.012,.225,.069},C(.28f,.163f,.057f));
		return M;
	}

	static FModel Washer(C Enamel)
	{
		FModel M;
		M.Rod(-Z*.25,Z*.83,.044,.044,Iron);
		M.Rod(Z*.015,Z*.065,.155,.12,Iron,12);
		M.Box(Z*.89,{.24,.33,.34},Enamel);
		M.Box(Z*.732,{.25,.336,.023},Iron);
		M.Rod(Z*1.08,Z*1.103,.054,.044,Iron,16);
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

	static FModel TeeDebris(int32 I,bool Peg)
	{
		FModel M;
		if (Peg)
		{
			const C Paint=I==0 ? Cream*.62f : I==1 ? C(.19f,.052f,.025f):Wood*1.3f;
			const V A=Z*.004, B=A+X*(.026+I*.01);
			M.Rod(A,B,.0021,.0028,Paint);
			M.Rod(B,B+X*.009+Z*.001,.0028,.0063,Paint);
			M.Rod(B+X*.009+Z*.001,B+X*.010+Z*.001,.0063,.004,Wood);
			M.Rod(A,A-X*.005+Y*.001,.0016,.0001,Wood*1.26f,5);
		}
		else
		{
			FRandomStream R(157+I);
			for (int32 J=0;J<11;++J)
			{
				const V P=X*R.FRandRange(-.115,.115)+Y*R.FRandRange(-.07,.07);
				const V A=X.RotateAngleAxis(R.FRandRange(0.,360.),Z);
				const V Side=(Z^A)*.0015,Tip=P+A*R.FRandRange(.011,.038)+Z*.002;
				const V Bend=(P+Tip)*.5+Z*R.FRandRange(.001,.005);
				const C Leaf=C(.066f,.095f,.014f)*R.FRandRange(.57,1.39);
				M.Face(P-Side,Bend-Side,Bend+Side,P+Side,Leaf);
				M.Face(Bend-Side,Tip,Tip+Side,Bend+Side,Leaf*.75f);
			}
		}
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

// Local X runs down the hole. The painted end faces the player. One
// prototype per tee colour is reused by the round, even after changing holes.
UStaticMesh* FOTGScenery::TeeMarker(AOTGRuntimeCourse* Owner,FLinearColor Colour)
{
	using namespace otg::scenery;
	if (!Owner || !Owner->Scenery) return nullptr;
	const FOTGScenery& Site=*Owner->Scenery;
	auto* Finish=Load<UMaterialInterface>(TEXT("M_TeeFinish"));
	if (!Finish) return nullptr;
	const C Paint=Colour*(Colour+C(.13f,.13f,.13f))*.24f, Brass(.115f,.065f,.021f);
	FModel M;
	if (Site.IsLinks() || Site.IsDry())
	{
		// Low painted timber blocks on the coast, sandstone plinths inland.
		const C Base=Site.IsDry() ? C(.193f,.116f,.061f) : Wood*.59f;
		M.Box(Z*.03,{.155,.23,.092},Base);
		M.Box(Z*.091,{.146,.222,.03},Paint);
		M.Box(Z*.112,{.136,.206,.012},Paint*1.09f);
		M.Box(Z*.045-X*.079,{.006,.188,.044},Paint);
		for (double S : {-1.,1.}) M.Rod(Y*(S*.083)+Z*.115,Y*(S*.083)+Z*.121,.006,.005,Brass);
	}
	else if (Site.IsWarm())
	{
		M.Rod(-Z*.018,Z*.025,.088,.084,Wood*.5f,24);
		M.Rod(Z*.025,Z*.037,.084,.081,Brass,24);
		M.Oval(Z*.047,{.08,.08,.079},Paint);
		M.Rod(Z*.118,Z*.126,.032,.027,Cream*.56f,20);
	}
	else
	{
		const bool Log=Site.IsAlpine();
		const V Centre=Z*.059;
		const double R=Log ? .081:.069;
		const C Timber=Log ? Wood*.18f : Wood*.31f;
		M.Rod(Centre-X*.094,Centre+X*.094,R,R*.94,Timber,24);
		M.Box(Z*.012,{.145,.109,.045},Timber*.6f);
		for (double S : {-1.,1.})
		{
			const V End=X*S;
			M.Rod(Centre+End*.068,Centre+End*.077,R+.001,R+.001,Log ? Iron:Brass,24);
			M.Rod(Centre+End*.093, Centre+End*.102,R*.97,R*.89,Timber*1.19f,24);
			M.Rod(Centre+End*.102,Centre+End*.104,R*.79,R*.79,Paint,24);
			for (double T : {-1.,1.})
			{
				const V Stud=Centre+End*.104+Y*(R*.63*T);
				M.Rod(Stud,Stud+End*.0017,.0037,.0028,Brass);
			}
		}
		// A painted collar remains visible when looking down from above.
		M.Rod(Centre-X*.04,Centre+X*.04,R+.002,R+.002,Paint,24);
	}
	auto* Prototype=MeshFromGlb(Owner,M,V::ZeroVector,0,true,Finish);
	UStaticMesh* Mesh=Prototype->GetStaticMesh();
	Prototype->DestroyComponent();
	return Mesh;
}

void FOTGScenery::Amenities()
{
	using namespace otg::scenery;
	const auto& D=*Course.Data;
	auto XY=[&](V P){return V2(P.X-D.HeightX0,D.HeightZ1-P.Z);};
	const C Timber=IsLinks() ? C(.126f,.102f,.071f) : IsDry() ? C(.158f,.057f,.023f)
		: IsAlpine() ? Wood*.49f : IsWarm() ? C(.189f,.102f,.043f) : Wood*.73f;
	const C Enamel=IsLinks() ? C(.012f,.032f,.079f) : IsDry() ? C(.105f,.031f,.012f)
		: IsWarm() ? C(.012f,.084f,.068f) : Pine*.68f;
	// DBuffer decals follow the ground without displacing the playing
	// surface. Colour encodes the material variant, opacity and noise seed.
	auto* WearMat=Load<UMaterialInterface>(TEXT("M_TeeWear"));
	auto* Finish=Load<UMaterialInterface>(TEXT("M_TeeFinish"));
	const auto* Setting=IConsoleManager::Get().FindConsoleVariable(TEXT("OTG.Grass.MownWear"));
	const float Wear=Setting ? FMath::Clamp(Setting->GetFloat(),0.f,2.f) : 1.f;
	FRandomStream Rand(Seed^0x624985);
	int32 Cuts=0,Fills=0;
	auto Stamp=[&](V2 P,V2 Axis,double Length,double Width,float Type,float Opacity)
	{
		if (!WearMat || (Wear<=0.f && Type<.85f)) return;
		auto* Decal=NewObject<UDecalComponent>(&Course);
		Decal->SetupAttachment(Course.GetRootComponent());
		Decal->SetDecalMaterial(WearMat);
		Decal->DecalSize=V(Type>.55f ? 6.:2.5,Width*50.,Length*50.);
		Decal->SetWorldLocationAndRotation(Ground(P),FRotator(-90,V(Axis,0).Rotation().Yaw,0));
		Decal->SetFadeScreenSize(.0035f);
		Decal->SetSortOrder(Type>.85f ? 3 : Type>.55f ? 0:1);
		Decal->SetDecalColor(C(Type,FMath::Min(1.f,Opacity*(Type>.85f ? 1.f:Wear)),Rand.FRand()));
		Decal->RegisterComponent();
		Course.Parts.Add(Decal);
	};
	auto OnPad=[&](V2 P)
	{
		return Mask(TEXT("tee"),P)>145 && Mask(TEXT("water"),P)<85 && Mask(TEXT("path"),P)<85
			&& Course.Ground.GroundDrawnAt(P.X*100.,P.Y*100.);
	};
	TArray<FTransform> Splinters[3],Clippings[3];
	TArray<V2> Pads;
	auto TeeWear=[&](V2 Centre,V2 Forward,int32 Par)
	{
		if (Wear<=0.f || Forward.IsNearlyZero() || !OnPad(Centre)) return;
		if (Pads.ContainsByPredicate([&](V2 P){return (P-Centre).SizeSquared()<4.;})) return;
		Pads.Add(Centre);
		const V2 Across(-Forward.Y,Forward.X);
		const int32 Groups=Par==3 ? 5:3;
		for (int32 I=0;I<Groups;++I)
		{
			// Former marker positions. A succession of irons takes small
			// strips out of the back of an earlier cut, especially on par 3s.
			const V2 Base=Centre+Forward*Rand.FRandRange(-1.8,1.3)
				+Across*(I%2 ? -1.:1.)*Rand.FRandRange(.38,1.84);
			const bool Repaired=Rand.FRand()<.63;
			const int32 N=Rand.RandRange(2,Par==3 ? 6:4);
			for (int32 J=0;J<N;++J)
			{
				const V2 P=Base+Forward*(J*.132+Rand.FRandRange(-.04,.04))+Across*Rand.FRandRange(-.13,.13);
				if (!OnPad(P) || (P-Centre).SizeSquared()<.14) continue;
				const bool Fill=Repaired && Rand.FRand()<.86;
				Stamp(P,Forward.GetRotated(Rand.FRandRange(-13.,13.)),Rand.FRandRange(.143,.252),
					Rand.FRandRange(.070,.126),Fill ? .34f:.05f,Rand.FRandRange(.67,.96));
				Fill ? ++Fills : ++Cuts;
			}
		}
		const int32 Bits=Rand.RandRange(2,5);
		for (int32 I=0;I<Bits+8;++I)
		{
			const bool Peg=I<Bits;
			const V2 P=Centre+Across*(I%2 ? -1.:1.)*Rand.FRandRange(Peg ? .85:.35,2.63)+Forward*Rand.FRandRange(-1.85,1.6);
			if (!OnPad(P)) continue;
			const V2 U=Forward.GetRotated(Rand.FRandRange(-180.,180.)),W(-U.Y,U.X);
			const V2 Slope=U*((Height(P+.1*U)-Height(P-.1*U))*5.)+W*((Height(P+.1*W)-Height(P-.1*W))*5.);
			auto& Items=Peg ? Splinters[Rand.RandRange(0,2)] : Clippings[Rand.RandRange(0,2)];
			Items.Emplace(FRotationMatrix::MakeFromZX(V(-Slope,1.),V(U,0)).ToQuat(),Ground(P)+Z*.42,V(Rand.FRandRange(.8,1.15)));
		}
	};
	auto Furniture=[&](const FModel& G)
	{
		if (!Finish) return Model(G);
		auto* Cmp=MeshFromGlb(&Course,G,V::ZeroVector,0,true,Finish);
		Cmp->SetReceivesDecals(false);
		Course.Parts.Add(Cmp);
		return Cmp;
	};
	auto Place=[&](const FModel& G,V2 P,V2 Face,double R)
	{
		if (auto* Comp=Furniture(G))
		{
			Comp->SetWorldLocationAndRotation(Ground(P),V(Face,0.).Rotation());
			Comp->SetCullDistance(14000.f);
			Fixtures.Emplace(P,R);
		}
	};
	// A single mesh and instance group per repeated prop, including
	// courses with hundreds of bunkers. Signs carry individual hole numbers.
	TArray<FTransform> Carts,Benches,Washers,Baskets,Tools,Posts[3];
	auto Batch=[&](const FModel& M,const TArray<FTransform>& Items,int32 Range,bool Station=true)
	{
		if (Items.IsEmpty()) return;
		if (auto* C=Station ? Furniture(M) : Model(M))
		{
			auto* Group=Course.Instances(C->GetStaticMesh(),Items,Range*75,Range*100);
			Group->SetReceivesDecals(false);
			if (Range<30) Group->SetCastShadow(false);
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
		for (const auto& T : Hole.Tees)
		{
			const V2 Centre=XY(T.Value);
			V2 Aim=Green;
			for (const V& A : Hole.Aims)
				if ((XY(A)-Centre).SizeSquared()>1600.) { Aim=XY(A); break; }
			const V2 Dir=(Aim-Centre).GetSafeNormal();
			TeeWear(Centre,Dir,Hole.Par);
			for (double S : {-2.5,2.5})
			{
				const V2 Foot=Centre+Dir*.5+V2(-Dir.Y,Dir.X)*S;
				if (OnPad(Foot)) Stamp(Foot,Dir,.36,.30,.94f,.59f);
			}
		}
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
			Place(Sign(Hole.Number,Hole.Par,Timber,Enamel,IsAlpine()),Site,-Out,.62);
			for (const auto& Item : {TPair<double,double>(-2.1,1.),{1.4,.39},{-4.,.46}})
			{
				const V2 P=Site+Along*Item.Key;
				if (!Free(P,Item.Value)) continue;
				auto& Items=Item.Key>0 ? Washers : Item.Key<-3. ? Baskets : Benches;
				Items.Emplace(V(-Out,0).Rotation(),Ground(P));
				Fixtures.Emplace(P,Item.Value);
				if (Item.Key>-3.)
				{
					const bool Seat=Item.Key<0;
					Stamp(P,-Out,Seat ? 1.18:.97,Seat ? 2.35:1.05,.7f,.68f);
					Stamp(P-Out*.47,-Out,.81,Seat ? 2.:1.03,.7f,.58f);
					if (Seat)
						for (double S : {-.66,.66}) Stamp(P+Along*S,-Out,.82,.36,.95f,.69f);
					else Stamp(P,-Out,.59,.59,.95f,.78f);
				}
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
		FRandomStream RakeOrder(Seed);
		for (int32 I=Rows.Num()-1;I>0;--I) Rows.Swap(I,RakeOrder.RandRange(0,I));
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
	for (int32 I=0;I<3;++I)
	{
		Batch(TeeDebris(I,true),Splinters[I],24);
		Batch(TeeDebris(I,false),Clippings[I],13);
	}
	UE_LOG(LogTemp,Display,TEXT("Tee wear: %d pads, %d divots, %d repairs"),Pads.Num(),Cuts,Fills);
	Batch(Bench(Timber,IsAlpine() || IsLinks()),Benches,108);
	Batch(Washer(Enamel),Washers,85);
	Batch(Basket(),Baskets,85);
	Batch(Rake(),Tools,56,false);
	for (int32 I=0;I<3;++I)
	{
		FModel Post;
		Post.Rod(-Z*.15,Z*.59,.054,.052,Iron);
		Post.Rod(Z*.59,Z*.78,.056,.056,I==1 ? Cream : I==0 ? C(.54f,.023f,.016f) : C(.02f,.1f,.48f));
		Batch(Post,Posts[I],123,false);
	}
	UE_LOG(LogTemp,Display,TEXT("Amenities: %d tee stations, %d yardage posts, %d rakes, %d parked golf carts, %d benches, %d washers, %d bins"),Stations,Markers,Rakes,Carts.Num(),Benches.Num(),Washers.Num(),Baskets.Num());
}
