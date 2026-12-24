// Small moving details, in metres when modelling, centimetres when placed.
#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Round/OTGRound.h"
#include "Camera/PlayerCameraManager.h"

namespace otg::scenery
{
	static FModel Mallard(bool Drake)
	{
		FModel M;
		const C Brown(.114f,.067f,.032f),Head=Drake ? C(.008f,.069f,.044f):Brown;
		const C Side=Drake ? C(.34f,.313f,.259f):C(.196f,.128f,.068f);
		M.Oval({0,0,.043},{.243,.104,.101},Side);
		M.Oval({.129,0,.081},{.112,.095,.104},Drake ? C(.119f,.033f,.016f):Brown);
		M.Oval({-.086,0,.11},{.166,.078,.048},Brown*.56f);
		M.Rod({.158,0,.132},{.187,0,.225},.063,.047,Head);
		if (Drake) M.Rod({.165,0,.159},{.168,0,.169},.061,.059,Cream);
		M.Oval({.202,0,.239},{.072,.058,.061},Head);
		M.Oval({.288,0,.224},{.066,.029,.013},Drake ? C(.68f,.406f,.04f):C(.39f,.124f,.021f));
		for (double S : {-1.,1.})
		{
			M.Oval({.232,.051*S,.25},{.008,.006,.008},Iron*.24f);
			M.Oval({-.056,.074*S,.091},{.154,.028,.057},Side*.57f);
			M.Oval({-.122,.098*S,.083},{.054,.005,.014},C(.023f,.042f,.122f));
			M.Rod({-.17,.036*S,.086},{-.316,.058*S,.156},.047,.005,Drake ? Iron:Brown);
		}
		return M;
	}

	static FModel FlightFeathers(double S)
	{
		FModel M;
		const C Slate(.103f,.093f,.081f);
		M.Face({-.11,0,0},{.107,0,0},{.091,S*.214,.051},{-.12,S*.24,.01},Slate);
		M.Face({-.12,S*.24,.01},{.091,S*.214,.051},{-.026,S*.426,.005},{-.16,S*.356,-.03},Slate*.72f);
		for (int32 I=0;I<6;++I)
		{
			const V Root(-.155+.024*I,S*(.336+.011*I),-.024+.004*I);
			const V End=Root+V(-.059,S*(.073+.008*I),-.024);
			M.Face(Root,Root+X*.035,End+X*.014,End,Iron);
		}
		return M;
	}

	static FModel Leaf(int32 I)
	{
		FModel M;
		const C Pigment=I%2 ? C(.29f,.132f,.028f) : C(.136f,.157f,.036f);
		for (double S : {-1.,1.})
		{
			const V Mid(-.004,S*.022,.006);
			M.Face(-.04*X,.012*X,.047*X+.01*Z,Mid,Pigment);
			M.Face(Mid,.047*X+.01*Z,.012*X,-.04*X,Pigment*.76f);
		}
		M.Rod(-.058*X,-.022*X,.001,.0006,Wood,4);
		return M;
	}

	// Low, reversible autonomous rough mower. The broad cutting deck rides
	// just off the ground. Small tyres and GPS dome read at a distance.
	static FModel Mower()
	{
		FModel M;
		const C Paint(.021f,.089f,.042f),Rubber(.009f,.009f,.008f);
		M.Box({0,0,.14},{1.64,1.76,.12},Paint);
		M.Box({0,0,.28},{1.72,.99,.25},Iron);
		M.Box({0,0,.49},{1.24,.89,.32},Paint);
		M.Box({0,0,.66},{1.18,.83,.04},Paint*1.3f);
		for (double A : {-1.,1.}) for (double B : {-1.,1.})
		{
			const V P(.61*A,.55*B,.24);
			M.Rod(P,P+Y*(B*.23),.24,.24,Rubber,14);
			M.Rod(P+Y*(B*.23),P+Y*(B*.244),.12,.12,Iron*3.f,12);
			M.Box({.61*A,.31*B,.52},{.04,.11,.047},Cream);
		}
		M.Rod({0,0,.64},{0,0,.9},.034,.034,Iron);
		M.Oval({0,0,.917},{.092,.092,.045},Cream);
		return M;
	}

	// A groundskeeper checking the mower route from the end of its work lane.
	static FModel Keeper()
	{
		FModel M;
		const C Vest(.63f,.34f,.013f),Boot(.025f,.019f,.013f),Skin(.31f,.14f,.068f);
		for (double S : {-1.,1.})
		{
			M.Oval({.035,S*.151,.063},{.15,.068,.067},Boot);
			M.Rod({0,S*.151,.08},{0,S*.085,.94},.066,.099,Pine);
			M.Rod({.04,S*.176,1.415},{.031,S*.212,1.104},.069,.058,Pine);
			M.Rod({.031,S*.212,1.104},{.37,S*.112,1.18},.051,.037,Pine);
			M.Oval({.371,S*.11,1.18},{.048,.047,.045},Skin);
		}
		M.Rod({0,0,.9},{.04,0,1.47},.168,.189,Vest);
		for (double H : {1.04,1.165}) M.Rod({.02,0,H},{.02,0,H+.041},.189,.19,Cream);
		M.Oval({.093,0,1.587},{.112,.102,.147},Skin);
		M.Oval({.103,0,1.69},{.13,.115,.075},Pine);
		M.Box({.206,0,1.655},{.175,.175,.014},Pine);
		M.Box({.37,0,1.21},{.147,.242,.037},Iron);
		return M;
	}

	static FModel Fragment(bool Sand)
	{
		FModel M;
		if (!Sand)
		{
			M.Oval({0,0,0},{.019,.011,.006},C(.041f,.021f,.008f));
			M.Oval({0,0,.005},{.017,.012,.003},C(.073f,.116f,.018f));
		}
		else for (int32 I=0;I<6;++I)
		{
			const V P(.019*FMath::Sin(I*1.4),.014*FMath::Cos(I*2.),.008*I);
			M.Rod(P,P+Z*.005,.0035,.002,C(.414f,.31f,.165f),4);
		}
		return M;
	}
}

void FOTGScenery::Activity()
{
	using namespace otg::scenery;
	Autumn.Initialize(Seed^73691);
	BuildGroups();
	// Build shared fragments at load time so a shot never builds a mesh.
	for (int32 I=0;I<30;++I)
	{
		UStaticMeshComponent* Part=nullptr;
		if (I==0 || I==8) Part=Model(Fragment(I==8));
		else if (auto* Source=Chips.Last().Mesh.Get())
		{
			Part=NewObject<UStaticMeshComponent>(&Course);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetStaticMesh(Source->GetStaticMesh());
			Part->SetupAttachment(Course.GetRootComponent());
			Part->RegisterComponent();
			Course.Parts.Add(Part);
		}
		if (Part)
		{
			Part->SetCastShadow(false);
			Part->SetVisibleInRayTracing(false);
			Part->SetVisibility(false);
		}
		Chips.Add({Part,{},{},0.,0.});
	}
	if (!IsDry() && !IsAlpine())
		for (int32 I=0;I<6;++I)
			if (auto* Part=Model(Leaf(I)))
			{
				Part->SetVisibility(false);
				Part->SetCastShadow(false);
				Part->SetVisibleInRayTracing(false);
				Leaves.Add({Part,{},-100.});
			}

	// Stay within the surveyed pond, even on concave banks. Use the actual
	// water component's height, not the terrain at the bottom of the lake.
	const auto Lakes=ReadJson(FPaths::Combine(Course.Data->ExportDir,TEXT("water_bodies.json")));
	if (Lakes && Lakes->Type==EJson::Array)
	for (const auto& Value : Lakes->AsArray())
	{
		const auto Lake=Value->AsObject();
		const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;
		if (!Lake || Lake->GetStringField(TEXT("type"))!=TEXT("lake") ||
			!Lake->TryGetArrayField(TEXT("points"),Ring) || Ring->Num()<3) continue;
		FBox2D Box(ForceInit);
		for (const auto& Item : *Ring)
			if (const auto Pt=Item->AsObject()) Box+=V2(Pt->GetNumberField(TEXT("x")),Pt->GetNumberField(TEXT("y")))*.01;
		if (!Box.bIsValid || Box.GetSize().GetMin()<15.) continue;
		for (int32 Attempt=0;Attempt<22;++Attempt)
		{
			const V2 P=Box.GetCenter()+Box.GetExtent()*V2(Autumn.FRandRange(-.61,.61),Autumn.FRandRange(-.61,.61));
			bool Clear=true;
			for (int32 I=0;I<=12;++I)
				if (Mask(TEXT("water"),P+V2(I ? 6.5:0.,0).GetRotated(30.*I))<215) {Clear=false;break;}
			if (!Clear) continue;
			V Pond=Ground(P);
			const double Top=Course.WaterTopAt(Pond);
			if (Top<Pond.Z-10. || Top>Pond.Z+1200.) continue;
			Pond.Z=Top;
			const double Phase=Autumn.FRandRange(0.,6.);
			for (int32 J=0;J<2;++J)
			{
				auto* Bird=Model(Mallard(J==0));
				if (!Bird) continue;
				Bird->SetCullDistance(12500);
				Ducks.Add({Bird,J ? nullptr:Model(FlightFeathers(-1)),J ? nullptr:Model(FlightFeathers(1)),Pond,Phase+.34*J});
			}
			break;
		}
		if (Ducks.Num()>=10) break;
	}

	// Find a continuous, gently sloping work lane wholly inside the rough.
	// Reject paths, structures, water and playing surfaces along its length.
	for (int32 I=0;I<1800 && Mowers.Num()<3;++I)
	{
		const V2 A(Autumn.FRand()*Land,Autumn.FRand()*Land);
		const V2 D=V2(1.,0.).GetRotated(Autumn.FRand()*360.);
		const V2 Side(-D.Y,D.X);
		if (Mowers.ContainsByPredicate([&](const FMower& M){return (M.A-A).Size()<320.;})) continue;
		bool Safe=true;
		for (int32 J=0;J<=36 && Safe;++J)
		{
			const V2 P=A+D*J;
			if (Mask(TEXT("rough"),P)<150 || !Free(P,1.4) ||
				FMath::Abs(Height(P+D)-Height(P))>.18 || FMath::Abs(Height(P+Side)-Height(P-Side))>.3)
				Safe=false;
		}
		if (Safe) if (auto* Unit=Model(Mower()))
		{
			Unit->SetCullDistance(24500);
			Unit->SetWorldLocationAndRotation(Ground(A),V(D,0).Rotation());
			// Keep the operator outside the deck's swept width and away from play.
			const V2 Stop=A+Side*2.7;
			if (Free(Stop,.7))
			{
				if (auto* Person=Model(Keeper()))
				{
					Person->SetCullDistance(18000);
					Person->AttachToComponent(Unit,FAttachmentTransformRules::KeepWorldTransform);
					Person->SetAbsolute(true,true,true);
					Person->SetWorldLocationAndRotation(Ground(Stop),V(D-Side,0).Rotation());
				}
			}
			Mowers.Add({Unit,A,A+D*36.,Autumn.FRand()*120.});
		}
	}
	UE_LOG(LogTemp,Display,TEXT("Course activity: %d ducks, %d mowers, %d leaves"),Ducks.Num(),Mowers.Num(),Leaves.Num());
}

void FOTGScenery::AnimateActivity(float Dt)
{
	using namespace otg::scenery;
	auto* PC=Course.GetWorld()->GetFirstPlayerController();
	const V Eye=PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation():Course.Data->LevelOrigin;
	UpdateMarks(Eye);
	const V2 Viewer=V2(Eye-Course.Data->LevelOrigin)*.01;
	for (const auto& Bird : Ducks)
	{
		auto* Body=Bird.Body.Get();
		if (!Body) continue;
		// Depart tangentially, climb into a wide circuit and flare back
		// down to the pond. Never put an airborne shadow on the player.
		const double T=FMath::Fmod(Elapsed+Bird.Phase*24.,186.);
		const double Up=Bird.Left.IsValid() ? FMath::SmoothStep(148.,156.,T)*(1.-FMath::SmoothStep(173.,181.,T)):0.;
		const double A=Bird.Phase+.071*Elapsed+
			(Bird.Left.IsValid() ? 2.*UE_DOUBLE_PI*FMath::SmoothStep(148.,181.,T):0.);
		const double Radius=420.+Up*2550.;
		const double Bob=FMath::Sin(Elapsed*2.8+Bird.Phase);
		const V P=Bird.Centre+V(Radius*FMath::Cos(A),(.62+.38*Up)*Radius*FMath::Sin(A),1.2+Bob*(.48+Breeze)+Up*3210.);
		const V Delta=P-Body->GetComponentLocation();
		const double Yaw=Elapsed>0. && Delta.SizeSquared2D()>.00001 ? Delta.Rotation().Yaw:FMath::RadiansToDegrees(A)+90.;
		const FRotator Attitude(2.*Bob+(T<156.?12.:-3.)*Up,Yaw,-7.*Up);
		Body->SetWorldLocationAndRotation(P,Attitude);
		for (auto* Wing : {Bird.Left.Get(),Bird.Right.Get()}) if (Wing)
		{
			const bool Flying=T>148. && T<181.;
			Wing->SetVisibility(Flying && Body->IsVisible() && FVector::DistSquared(Eye,P)<12500.*12500.);
			if (!Flying) continue;
			const double S=Wing==Bird.Left.Get() ? -1.:1.;
			const double Lift=FMath::SmoothStep(148.,149.,T)*(1.-FMath::SmoothStep(180.,181.,T));
			const double Stroke=13.+42.*FMath::Sin(Elapsed*36.+Bird.Phase);
			Wing->SetWorldScale3D(V(1.,Lift,Lift));
			Wing->SetWorldLocationAndRotation(P+Attitude.RotateVector(V(0,S*6.,11.)),
				Attitude.Quaternion()*FRotator(0,0,S*Stroke).Quaternion());
		}
	}
	MoveGroups(Viewer);
	const bool Work=Round.IsValid() && (Round->SunHour<0 || (Round->SunHour>=5. && Round->SunHour<11.)) && Round->Weather.RainMm<2.;
	for (auto& Unit : Mowers)
		if (auto* Body=Unit.Body.Get())
		{
			if (Body->IsVisible()!=Work) Body->SetVisibility(Work,true);
			if (!Work) continue;
			// Alternate passes with long stops. Park if play comes close.
			if (Elapsed>0. && (Viewer-(Unit.A+Unit.B)*.5).Size()<57.) continue;
			Unit.Phase=FMath::Fmod(Unit.Phase+Dt,134.);
			const double T=Unit.Phase;
			const double At=FMath::SmoothStep(12.,48.,T)-FMath::SmoothStep(79.,115.,T);
			const V2 P=Unit.A+(Unit.B-Unit.A)*At,Dir=(Unit.B-Unit.A).GetSafeNormal(),Side(-Dir.Y,Dir.X);
			const V2 Gradient=Dir*((Height(P+Dir)-Height(P-Dir))*.5)+Side*((Height(P+Side)-Height(P-Side))*.5);
			Body->SetWorldLocationAndRotation(Ground(P),FRotationMatrix::MakeFromZX(V(-Gradient,1.),V(Dir,0)).ToQuat());
		}

	if (!Leaves.Num() || !Fall()) return;
	if (Elapsed>=NextFall)
	{
		NextFall=Elapsed+Autumn.FRandRange(3.5,10.)/(.46+Breeze);
		// A local search near the camera avoids an emitter on every tree.
		const FIntPoint Tile=Cell(Viewer);
		for (int32 J=0;J<16;++J)
		{
			const auto* Base=Trunks.Find(Tile+FIntPoint(Autumn.RandRange(-3,3),Autumn.RandRange(-3,3)));
			if (!Base || (Viewer-*Base).Size()<5. || (Viewer-*Base).Size()>21.) continue;
			auto& L=Leaves[NextLeaf];
			NextLeaf=(NextLeaf+1)%Leaves.Num();
			L.Centre=Ground(*Base+V2(2.,0.).GetRotated(Autumn.FRand()*360.))+Z*Autumn.FRandRange(348.,625.);
			L.Phase=Elapsed;
			break;
		}
	}
	for (auto& L : Leaves)
		if (auto* Mesh=L.Body.Get())
		{
			const double T=Elapsed-L.Phase;
			if (T>12.) {Mesh->SetVisibility(false);continue;}
			const V Wind=FRotator(0,LastYaw,0).Vector();
			const V P=L.Centre+Wind*(T*(16.+Breeze*219.))+V(47.*FMath::Sin(T*2.7),38.*FMath::Cos(T*3.1),-86.*T+8.*FMath::Sin(T*4.2));
			if (P.Z<=Ground(V2(P-Course.Data->LevelOrigin)*.01).Z || FVector::DistSquared(P,Eye)<260.*260.)
			{
				L.Phase=-100.;
				Mesh->SetVisibility(false);
				continue;
			}
			Mesh->SetVisibility(true);
			Mesh->SetWorldLocationAndRotation(P,FRotator(48.*FMath::Sin(T*5.),T*127.+L.Phase,71.*FMath::Cos(T*3.)));
		}
}

// Reproducible inspection cameras for checking a real shot or an animal.
// No spawning or modification of the play state.
void FOTGScenery::Inspect(UWorld* World,const FString& Feature)
{
	for (TActorIterator<AOTGRuntimeCourse> It(World); It; ++It)
	{
		auto* Site=It->Scenery.Get();
		if (!Site || !Site->Round.IsValid()) continue;
		auto* Player=Site->Round.Get();
		if (Feature==TEXT("pond") && Site->Ducks.Num() && Site->Ducks[0].Body.IsValid())
			Player->FreeLookAt(Site->Ducks[0].Body->GetComponentLocation(),580,158,43);
		else if (Feature==TEXT("mower") && Site->Mowers.Num() && Site->Mowers[0].Body.IsValid())
			Player->FreeLookAt(Site->Mowers[0].Body->GetComponentLocation(),1160,280,50);
		else
		{
			const bool Landing=Feature==TEXT("landing");
			const FVector P=Landing ? Site->LandingMark:Site->LaunchMark;
			const auto* CameraFloor=IConsoleManager::Get().FindConsoleVariable(TEXT("OTG.Camera.MinHeight"));
			const double Height=FMath::Max(Landing ? 44.:58.,(CameraFloor ? CameraFloor->GetFloat():1.5f)*100.+6.);
			if (!P.IsZero()) Player->FreeLookAt(P,Landing ? 36.:74.,Height,-30.);
		}
	}
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs InspectActivity(TEXT("OTG.Scenery.Inspect"),
	TEXT("Inspect the last strike, landing, pond or mower"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
	{
		if (Args.Num()) FOTGScenery::Inspect(World,Args[0]);
	}));
#endif

namespace otg::scenery
{
	// A pair waiting on a distant fairway. Bags, caps and angled clubs give
	// a readable silhouette without spawning actors or animation blueprints.
	static FModel Golfer(C Shirt, bool Address)
	{
		FModel M;
		const C Skin(.39f,.19f,.106f), Pants(.047f,.055f,.069f);
		const double Bend=Address ? .22:.035;
		const V Neck(Bend,0,Address ? 1.39:1.51), Head=Neck+V(.055,0,.139);
		M.Rod({0,0,.86},Neck,.152,.178,Shirt);
		M.Oval(Head,{.102,.099,.138},Skin);
		M.Oval(Head+Z*.087,{.119,.109,.072},Cream);
		M.Box(Head+V(.106,0,.066),{.16,.185,.012},Cream);
		const V Grip(Bend+.23,0,.84);
		for (double S : {-1.,1.})
		{
			const V Boot(0,.193*S,.063),Knee(.06,.15*S,.51);
			M.Oval(Boot+X*.053,{.147,.062,.052},Cream);
			M.Rod(Boot,Knee,.054,.078,Pants);
			M.Rod(Knee,{0,.084*S,.93},.078,.093,Pants);
			const V Shoulder=Neck+V(-.02,.179*S,-.065),Elbow=Shoulder+V(.065,-.031*S,-.26);
			M.Rod(Shoulder,Elbow,.076,.053,Shirt);
			M.Rod(Elbow,Grip,.048,.033,Skin);
		}
		const V Blade=Grip+V(Address ? .41:.08,0,-.808);
		M.Rod(Grip,Blade,.012,.009,Iron);
		M.Box(Blade,{.045,.11,.042},Iron);
		const V Base(-.74,.72,.04),Rim=Base+V(.22,0,.89);
		M.Rod(Base,Rim,.096,.131,Shirt*.6f);
		for (int32 I=0;I<5;++I)
		{
			const V End=Rim+V(.035*I,(I-2)*.046,.21+.14*(I%2));
			M.Rod(Rim,End,.009,.009,Iron);
			M.Oval(End,{.045,.046,.052},I%2 ? Cream:Iron);
		}
		return M;
	}
}

void FOTGScenery::BuildGroups()
{
	using namespace otg::scenery;
	const auto& D=*Course.Data;
	for (int32 I=0; I<D.Holes.Num() && Groups.Num()<4; ++I)
	{
		const auto& H=D.Holes[I];
		if (!H.Tees.Num()) continue;
		const FVector T=H.Tees.CreateConstIterator()->Value;
		const V2 Green(H.GreenCenter.X-D.HeightX0,D.HeightZ1-H.GreenCenter.Z);
		for (double K : {.57,.74,.42})
		{
			const V2 P=FMath::Lerp(V2(T.X-D.HeightX0,D.HeightZ1-T.Z),Green,K);
			const V2 Axis=(Green-P).GetSafeNormal(), B=P-Axis*4.+V2(-Axis.Y,Axis.X)*2.5;
			auto Clear=[&](V2 Q) {
				return Mask(TEXT("fairway"),Q)>210 && !NearTree(Q,2.) && !Course.Props.UnderHouse(Q)
					&& Course.Ground.GroundDrawnAt(Q.X*100.,Q.Y*100.);
			};
			if (!Clear(P) || !Clear(B) || Groups.ContainsByPredicate([&](const FPair& G){ return (P-G.A).Size()<245.; })) continue;
			auto* A1=Model(Golfer(C(.055f,.167f,.29f),true));
			auto* A2=Model(Golfer(C(.43f,.071f,.036f),false));
			const FRotator Look=V(Axis,0).Rotation();
			if (A1) { A1->SetWorldLocationAndRotation(Ground(P),Look); A1->SetVisibility(false); }
			if (A2) { A2->SetWorldLocationAndRotation(Ground(B),Look); A2->SetVisibility(false); }
			Groups.Add({I,P,B,A1,A2});
			break;
		}
	}
}

void FOTGScenery::MoveGroups(V2 Viewer)
{
	if (!Round.IsValid()) return;
	for (auto& G : Groups)
	{
		const double Dist=(G.A-Viewer).Size();
		const bool Visible=G.Hole!=Round->HoleIndex && Dist>72. && Dist<295. && Round->Weather.RainMm<4.
			&& (Round->SunHour<0 || (Round->SunHour>5. && Round->SunHour<20.));
		for (auto* Body : {G.Lead.Get(),G.Partner.Get()})
			if (Body && Body->IsVisible()!=Visible) Body->SetVisibility(Visible);
		if (Visible && G.Partner.IsValid())
		{
			const auto Facing=FVector(G.A-G.B,0).Rotation();
			G.Partner->SetWorldRotation(Facing+FRotator(0,16.*FMath::Sin(.36*Elapsed+G.Hole),0));
		}
	}
}
