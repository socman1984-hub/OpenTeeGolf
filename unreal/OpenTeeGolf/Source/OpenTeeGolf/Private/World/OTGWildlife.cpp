#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Round/OTGRound.h"
#include "TidewrightRiver.h"
#include "TidewrightWater.h"

namespace otg::scenery
{
	static FModel Body(bool Gull)
	{
		FModel M;
		const C Feather=Gull ? C(.54f,.55f,.52f) : C(.049f,.032f,.019f);
		M.Oval(V::ZeroVector,{.241,.078,.074},Feather);
		M.Oval({.206,0,.042},{.084,.057,.058},Gull ? Cream : Feather);
		M.Rod({.26,0,.027},{.34,0,.014},.021,.004,C(.45f,.245f,.048f));
		M.Face({-.128,-.05,0},{-.128,.05,0},{-.39,.125,.033},{-.39,-.125,.033},Feather);
		return M;
	}
	static FModel Wing(double S,bool Gull)
	{
		FModel M;
		const C Top=Gull ? C(.35f,.39f,.41f) : C(.068f,.044f,.026f);
		const C Tip(.021f,.018f,.015f);
		M.Face({-.13,0,0},{.122,0,0},{.159,.37*S,.075},{-.142,.42*S,.061},Top);
		M.Face({-.142,.42*S,.061},{.159,.37*S,.075},{.04,.66*S,.028},{-.19,.65*S,.018},Top*.82f);
		for (int32 J=0;J<6;++J)
		{
			const V Root(-.19+.038*J,.63*S,.021);
			const V P=Root+V(-.129+.011*J,(.14+.016*J)*S,-.046+.004*J);
			M.Face(Root,Root+X*.048,P+X*.028,P,Tip);
		}
		return M;
	}
	static FModel Hare(bool Pale,bool Head)
	{
		FModel M;
		const C Coat=Pale ? C(.231f,.156f,.079f) : C(.124f,.076f,.041f);
		if (!Head)
		{
			M.Oval({0,0,.156},{.212,.117,.149},Coat);
			M.Oval({-.195,0,.114},{.065,.05,.051},Cream*.67f);
			for (double S : {-1.,1.})
			{
				M.Oval({-.081,.074*S,.105},{.135,.069,.121},Coat*.91f);
				M.Oval({.134,.052*S,.072},{.045,.036,.096},Coat);
				M.Oval({.157,.052*S,.021},{.058,.037,.025},Coat*1.22f);
			}
			return M;
		}
		M.Oval({.163,0,.275},{.097,.082,.089},Coat*1.25f);
		M.Oval({.225,0,.248},{.048,.055,.037},Cream*.53f);
		M.Oval({.268,0,.262},{.014,.016,.011},Iron);
		for (double S : {-1.,1.})
		{
			M.Oval({.206,.07*S,.301},{.014,.012,.014},Iron);
			M.Oval({.138,.037*S,.394},{.035,.023,.123},Coat);
			M.Oval({.164,.037*S,.402},{.011,.015,.093},C(.26f,.126f,.092f));
		}
		for (auto& P : M.Positions) P-=FModel::Export(V(.123,0,.218));
		return M;
	}
}

void FOTGScenery::Wildlife()
{
	using namespace otg::scenery;
	const bool Gull=IsLinks() || IsPacific() || IsWarm();
	FRandomStream Rand(Seed^113);
	for (int32 I=0;I<Course.Data->Holes.Num() && Birds.Num()<6;I+=4)
	{
		const V Green=Course.Data->Holes[I].GreenCenter;
		const V2 Centre(Green.X-Course.Data->HeightX0,Course.Data->HeightZ1-Green.Z);
		const double Radius=Rand.FRandRange(58,100);
		if (Centre.X<Radius || Centre.Y<Radius || Centre.X+Radius>Land || Centre.Y+Radius>Land) continue;
		V Anchor=Ground(Centre);
		for (int32 J=0;J<24;++J)
			Anchor.Z=FMath::Max(Anchor.Z,Ground(Centre+V2(Radius,0).GetRotated(J*15.)).Z);
		Anchor.Z+=Rand.FRandRange(3650,6400);
		Birds.Add({Model(Body(Gull)),Model(Wing(-1.,Gull)),Model(Wing(1.,Gull)),Anchor,Radius*100.,Rand.FRandRange(0,6.28),Rand.FRandRange(7,11)});
	}
	// Sparse clearings only. Keep small animals away from maintained turf.
	for (int32 I=0;I<FMath::Min(5,Habitats.Num());++I)
	{
		auto* Animal=Model(Hare(Region==ERegion::Dry,false));
		auto* Head=Model(Hare(Region==ERegion::Dry,true));
		if (!Animal || !Head) continue;
		Animal->SetCullDistance(5200.f);
		Animal->SetWorldLocationAndRotation(Ground(Habitats[I]),FRotator(0,Rand.FRand()*360.,0));
		Head->SetCullDistance(5200.f);
		Head->AttachToComponent(Animal,FAttachmentTransformRules::KeepRelativeTransform);
		Head->SetRelativeLocation({12.3,0,21.8});
		Hares.Add({Animal,Head});
	}
	Activity();
	Tick(0.f); // Position the birds before the loading screen fades.
	UE_LOG(LogTemp,Display,TEXT("Wildlife: %d birds, %d hares"),Birds.Num(),Hares.Num());
}

void FOTGScenery::Weather()
{
	if (!Round.IsValid())
		for (TActorIterator<AOTGRound> It(Course.GetWorld()); It; ++It)
			if (It->Data==Course.Data) {Round=*It; break;}
	if (!Round.IsValid() || !Course.Data->Holes.IsValidIndex(Round->HoleIndex)) return;
	double Speed=0.,From=0.;
	Round->HoleWind(Speed,From);
	const float Yaw=FRotator::NormalizeAxis(float(From+90.));
	Breeze=float(FMath::Clamp(Speed/10.+Round->GetWeather().Wetness()*.23,0.,1.));
	// Only retune the spectrum on material changes of wind, never on
	// individual gusts. Use the artist's original heights on every update.
	if (FMath::Abs(Breeze-LastWind)<.06f && FMath::Abs(FMath::FindDeltaAngleDegrees(LastYaw,Yaw))<10.f) return;
	LastWind=Breeze;
	LastYaw=Yaw;
	for (auto& River : Course.Water.Rivers)
		if (IsValid(River.Get()))
		{
			const float Base=StillWater.FindOrAdd(River.Get(),River->River.RippleStrength);
			River->River.RippleStrength=Base*FMath::Lerp(.78f,1.37f,Breeze);
		}
	auto Waves=[&](ATidewrightWater* W,bool Ocean)
	{
		if (!IsValid(W)) return;
		auto Settings=W->Waves;
		const float Base=StillWater.FindOrAdd(W,Settings.HeightScale);
		Settings.HeightScale=Base*FMath::Lerp(Ocean ? .81f:.64f,Ocean ? 1.14f:1.31f,Breeze);
		Settings.WindDirection=Yaw;
		W->SetWaveSettings(Settings,3.f);
	};
	for (auto& Lake : Course.Water.Lakes) Waves(Lake.Get(),false);
	Waves(Course.Water.Sea.Get(),true);
	PondWind(Breeze,Yaw);
	UE_LOG(LogTemp,Display,TEXT("Scenery wind: %.1f m/s, water %.2f, %d channels, %d ponds"),Speed,Breeze,Course.Water.Rivers.Num(),Course.Water.Lakes.Num()+Course.Water.EwsLakes.Num());
}

void FOTGScenery::Tick(float Dt)
{
	Elapsed+=Dt;
	if (Elapsed>=NextWeather) {Weather(); NextWeather=Elapsed+1.;}
	AnimateActivity(Dt);
	if (Elapsed-ChipStart<1.5 || Dt>=.25f) UpdateChips();
	for (int32 I=0;I<Hares.Num();++I)
		if (auto* Head=Hares[I].Head.Get())
		{
			// Lower the head to feed, pausing to look around.
			const double Graze=FMath::SmoothStep(-.28,.43,FMath::Cos(.57*Elapsed+I*1.63));
			Head->SetRelativeRotation(FRotator(-49.*Graze,18.*(1.-Graze)*FMath::Sin(Elapsed*.9+I),0.));
		}
	for (const auto& B : Birds)
	{
		if (!B.Body.IsValid() || !B.Left.IsValid() || !B.Right.IsValid()) continue;
		const double Angle=B.Phase+Elapsed*B.Speed*100./B.Radius;
		const FVector P=B.Centre+FVector(FMath::Cos(Angle)*B.Radius,FMath::Sin(Angle)*B.Radius,225.*FMath::Sin(2.*Angle));
		const double Flap=FMath::SmoothStep(.32,.8,FMath::Cos(Elapsed*.9+B.Phase));
		const double Stroke=8.+(23.+9.*Breeze)*Flap*FMath::Sin(Elapsed*16.+B.Phase);
		const FQuat Heading=FRotator(3.*FMath::Cos(2.*Angle),FMath::RadiansToDegrees(Angle)+90.,-8.).Quaternion();
		B.Body->SetWorldLocationAndRotation(P,Heading);
		B.Left->SetWorldLocationAndRotation(P,Heading*FRotator(0,0,Stroke).Quaternion());
		B.Right->SetWorldLocationAndRotation(P,Heading*FRotator(0,0,-Stroke).Quaternion());
	}
}
