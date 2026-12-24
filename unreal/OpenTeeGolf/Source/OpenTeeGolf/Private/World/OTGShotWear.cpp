// Local, cosmetic traces of a shot. All lengths here are world centimetres.
#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Round/OTGRound.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"

void FOTGScenery::Shot(AOTGRuntimeCourse* Owner,AOTGRound& Player,bool Landing)
{
	using namespace otg::scenery;
	using S=otg::Surface;
	auto* Site=Owner ? Owner->Scenery.Get() : nullptr;
	const auto& Path=Player.Res.points;
	if (!Site || Player.Replay.bOn || Path.size()<2) return;
	if (!Landing) Site->bRolling=false;
	const auto& Hit=Player.Res.carryPoint;
	const S Lie=Landing ? Player.Course.SurfaceAt(Hit.x,Hit.z) : Player.Lie;
	const bool Sand=Lie==S::Sand;
	const bool Pitch=Landing && Lie==S::Green;
	const bool Turf=Lie==S::Fairway || Lie==S::FirstCut || Lie==S::Rough || Lie==S::Fringe || Lie==S::Tee;
	const auto& Launch=Player.LastShot;
	if (Landing)
	{
		if ((!Pitch && !Sand) || Hit.t<.23 || !Player.Res.hasCarryPoint) return;
	}
	else if (!Sand && (!Turf || Launch.VLA<8 || Launch.SpeedMph<14 ||
		(Lie==S::Tee && Launch.VLA<19 && Launch.BackSpin<4000))) return;

	// Measure the incoming velocity before the first bounce, not the roll
	// after it. A grazing chip shouldn't leave a wedge-sized pitch mark.
	V Point=Player.Camera.ShotFrom,Travel;
	double Power=FMath::Clamp(Launch.SpeedMph/96.,.25,1.);
	if (Landing)
	{
		Point=Player.World({Hit.x,Hit.y,Hit.z});
		if (Pitch && FVector::DistSquared2D(Point,Player.World(Player.Pin()))<64.) return;
		const otg::PathPoint* Prev=nullptr;
		for (const auto& P : Path)
		{
			if (P.t>Hit.t-.035) break;
			Prev=&P;
		}
		if (!Prev) return;
		Travel=Point-Player.World({Prev->x,Prev->y,Prev->z});
		const double Down=-Travel.Z/(100.*(Hit.t-Prev->t));
		if (Down<(Pitch ? 5.5:1.8)) return;
		Power=FMath::Clamp(Down/23.,.22,1.);
	}
	else Travel=Player.World({Path[1].x,Path[1].y,Path[1].z})-Point;
	const V Aim=Travel.GetSafeNormal2D();
	if (Aim.IsNearlyZero()) return;
	const double Wet=FMath::Max(0.f,Player.RainFx.Wet);
	FRandomStream R(Player.Online.ShotSeed^(Landing ? 91247:481));
	const double Length=Landing ? (Sand ? 4.+Power*3.:2.+Power*1.8+Wet*.6) :
		(Sand ? 14.+Power*8.:8.+Power*7.);
	if (!Landing) Point+=Aim*Length*(Sand ? .21:.56);
	const auto Local=V2(Point-Owner->Data->LevelOrigin)*.01;
	if (!Owner->Ground.GroundDrawnAt(Local.X*100.,Local.Y*100.)) return;
	const V GroundPoint=Site->Ground(Local);
	if (FMath::Abs(Point.Z-GroundPoint.Z)>13.) return;
	Point=GroundPoint;
	// World-space marks follow the ground at every LOD. Keep only the
	// nearest six in the shader, with the rest retained for return visits.
	Site->Mark(Point,Aim,Sand ? -Length:Length);
	if (!Landing && Sand)
	{
		const V Side=Z^Aim;
		const double Hand=Player.HitterLeftHanded() ? -1.:1.;
		// Two planted shoes and their last steps, clipped to the bunker.
		auto Trace=[&](V P,double Radius,float Kind) {
			for (const auto& Offset : {Aim,-Aim,Side,-Side})
			{
				const auto Q=Player.Data->WorldToCourse(P+Offset*Radius);
				if (Player.Course.SurfaceAt(Q.X,Q.Z)!=S::Sand) return;
			}
			Site->Mark(P,Aim,-Radius,Kind);
		};
		for (double Sign : {-1.,1.})
		{
			Trace(Point+Side*Hand*68.+Aim*(Sign*24.-5.),16.,10.f);
			Trace(Point+Side*Hand*(121.+Sign*25.)-Aim*(48.+Sign*8.),16.,10.f);
		}
		Trace(Point-Aim*95.-Side*Hand*23.,58.,20.f);
	}
	(Landing ? Site->LandingMark:Site->LaunchMark)=Point;
	if (!Landing && !Sand && Player.TurfContact)
	{
		UKismetMaterialLibrary::SetVectorParameterValue(&Player,Player.TurfContact,TEXT("TornTurf"),C(Point.X,Point.Y,Point.Z));
		UKismetMaterialLibrary::SetVectorParameterValue(&Player,Player.TurfContact,TEXT("CutAxis"),C(Aim.X,Aim.Y,Length));
	}
	if (!Pitch) Site->Scatter(Point,Aim,Power*(1.-.38*Wet),Sand,Landing,R);
	UE_LOG(LogTemp,Display,TEXT("Shot wear: %s at %s, %.1f cm"),Pitch ? TEXT("pitch mark") : Sand ?
		(Landing ? TEXT("sand landing"):TEXT("sand splash")) : TEXT("divot"),*Point.ToString(),Length*2.);
}

void FOTGScenery::Scatter(FVector P,FVector Axis,double Strength,bool Sand,bool Landing,FRandomStream& R)
{
	using namespace otg::scenery;
	const V Side=Z^Axis;
	ChipStart=Elapsed;
	for (int32 I=0;I<Chips.Num();++I)
	{
		auto& Chip=Chips[I];
		auto* Mesh=Chip.Mesh.Get();
		if (!Mesh) continue;
		const bool Show=Sand==(I>=8) && (!Landing || I%2==0);
		Mesh->SetVisibility(Show);
		if (!Show) {Chip.Life=0;continue;}
		const double K=(Landing ? .41:1.)*(.45+.55*Strength);
		const double Up=K*R.FRandRange(78.,Sand ? 318.:235.);
		Chip.Origin=P+Side*R.FRandRange(-3.,3.)+Z*1.3;
		Chip.Velocity=Axis*(K*R.FRandRange(Landing ? -80.:60.,325.))+Side*R.FRandRange(-95.,95.)*K+Z*Up;
		Chip.Life=2.*Up/980.;
		Chip.Spin=R.FRandRange(-840.,840.);
		Mesh->SetWorldScale3D(V(R.FRandRange(.54,1.31)));
	}
	UpdateChips();
}

void FOTGScenery::UpdateMarks(const FVector& Eye)
{
	if (!Course.GroundMat || Marks.IsEmpty()) return;
	const V2 Here(Eye);
	if (!bRefreshMarks && (Here-MarkEye).SizeSquared()<10000.) return;
	bRefreshMarks=false;
	MarkEye=Here;
	constexpr int32 Slots=6;
	double Distances[Slots];
	FLinearColor Nearby[Slots];
	for (int32 I=0;I<Slots;++I)
	{
		Distances[I]=FMath::Square(3600.);
		Nearby[I]=FLinearColor::Transparent;
	}
	for (const auto& Mark : Marks)
	{
		double Dist2=(Here-V2(Mark.R,Mark.G)).SizeSquared();
		if (Dist2>=Distances[Slots-1]) continue;
		FLinearColor Trace=Mark;
		for (int32 I=0;I<Slots;++I)
			if (Dist2<Distances[I])
			{
				Swap(Distances[I],Dist2);
				Swap(Nearby[I],Trace);
			}
	}
	static const FName Names[Slots]={TEXT("ShotTrace0"),TEXT("ShotTrace1"),TEXT("ShotTrace2"),
		TEXT("ShotTrace3"),TEXT("ShotTrace4"),TEXT("ShotTrace5")};
	for (int32 I=0;I<Slots;++I)
		Course.GroundMat->SetVectorParameterValue(Names[I],Nearby[I]);
}

void FOTGScenery::UpdateChips()
{
	const double Real=Elapsed-ChipStart;
	const bool Slow=Round.IsValid() && Round->Camera.bBroadcast && !Round->Replay.bOn && !Round->Online.bOn
		&& Round->Undo && Round->Undo->Lie==otg::Surface::Sand && Round->AnimT>=0 && Round->AnimT<1.;
	const double T=Slow ? FMath::Min(Real,Round->AnimT) : Real;
	for (auto& Chip : Chips)
	{
		auto* Mesh=Chip.Mesh.Get();
		if (!Mesh || Chip.Life<=0.) continue;
		if (T>=Chip.Life) {Mesh->SetVisibility(false);Chip.Life=0.;continue;}
		const FVector P=Chip.Origin+Chip.Velocity*T-FVector(0,0,490.*T*T);
		Mesh->SetWorldLocationAndRotation(P,FRotator(T*Chip.Spin,Chip.Velocity.Rotation().Yaw,T*Chip.Spin*.66));
	}
}

void FOTGScenery::Mark(FVector P,FVector Axis,double Size,float Kind)
{
	// A circular history across all holes. The shader only sees the nearest six.
	constexpr int32 Limit=512;
	const FLinearColor Trace(P.X,P.Y,FMath::Atan2(Axis.Y,Axis.X)+Kind,Size);
	if (Marks.Num()<Limit) Marks.Add(Trace);
	else Marks[NextMark]=Trace;
	NextMark=(NextMark+1)%Limit;
	bRefreshMarks=true;
}

void FOTGScenery::Roll(AOTGRuntimeCourse* Owner,AOTGRound& Player,const otg::V3& P)
{
	auto* Site=Owner ? Owner->Scenery.Get():nullptr;
	if (!Site || !Owner->GroundMat) return;
	const auto Lie=Player.Course.SurfaceAt(P.x,P.z);
	const double H=Player.Course.HeightAt(P.x,P.z);
	if ((Lie!=otg::Surface::Green && Lie!=otg::Surface::Fairway && Lie!=otg::Surface::Tee)
		|| !FMath::IsFinite(H) || FMath::Abs(H-P.y)>.05)
	{
		Site->bRolling=false;
		return;
	}
	const FVector End=Player.World(P);
	if (!Site->bRolling)
	{
		Site->DewSlot=(Site->DewSlot+1)%4;
		Site->DewStart=End;
		Site->bRolling=true;
		return;
	}
	const FVector A=Site->DewStart;
	const double Length=FVector::Dist2D(A,End);
	if (Length<2.) return;
	static const FName Names[]={TEXT("DewRoll0"),TEXT("DewRoll1"),TEXT("DewRoll2"),TEXT("DewRoll3")};
	if (Length<480.) Owner->GroundMat->SetVectorParameterValue(Names[Site->DewSlot],FLinearColor(A.X,A.Y,End.X,End.Y));
	if (Length>230.)
	{
		Site->DewStart=End;
		Site->DewSlot=(Site->DewSlot+1)%4;
	}
}
