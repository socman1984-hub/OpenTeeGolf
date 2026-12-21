// An interpretation of the Banff clubhouse. All distances are metres
// relative to the centre of the roof in the course aerial.
#pragma once

#include "World/OTGArchitecture.h"

namespace otg::architecture
{
	inline void Clubhouse(FBuilder& B, FVector2D Centre, FGrounds& Paths)
	{
		const FLinearColor Cedar(.18f,.083f,.038f), Wood(.065f,.033f,.018f), Iron(.025f,.032f,.029f);
		const FLinearColor Trim(.59f,.51f,.37f), Slate(.021f,.067f,.055f), Stone(.254f,.211f,.171f);
		const FLinearColor Glass(.015f,.039f,.062f), Deck(.238f,.181f,.123f);
		const FVector2D East(1,0);
		auto Radial = [&](int32 I) { return East.GetRotated(22.5+45.*I); };
		auto Grade = [&](FVector2D P) { return B.Props.BuildingGroundAt(P); };
		double Floor = Grade(Centre);
		for (int32 I=0; I<8; ++I)
			Floor = FMath::Max(Floor,Grade(Centre+Radial(I)*19.));
		Floor += .46;
		auto Point = [&](FVector2D P,double H) { return B.Point(P,Floor+H); };
		auto Panel = [&](FVector2D A,FVector2D D,double Lo,double Hi,FLinearColor Col)
		{
			B.Panel(A,D,Floor+Lo,Floor+Hi,Col,Col.B>1.65f*Col.R && Col.R<.033f ? EFinish::Glass:EFinish::Trim);
		};
		// Boxes are oriented along U. All heights refer to the terrace level.
		auto Box = [&](FVector2D P,FVector2D U,double L,double W,double Lo,double Hi,FLinearColor Col)
		{
			const FVector2D X=U*(L*.5),Y=FVector2D(-U.Y,U.X)*(W*.5);
			const FVector2D Q[]={P-X+Y,P+X+Y,P+X-Y,P-X-Y};
			for (int32 K=0; K<4; ++K) Panel(Q[K],Q[(K+1)%4],Lo,Hi,Col);
			B.Face(Point(Q[0],Hi),Point(Q[1],Hi),Point(Q[2],Hi),Point(Q[3],Hi),Col);
			B.Face(Point(Q[3],Lo),Point(Q[2],Lo),Point(Q[1],Lo),Point(Q[0],Lo),Col*.65f);
		};
		auto Railing = [&](FVector2D A,FVector2D D,double H)
		{
			const FVector2D U=(D-A).GetSafeNormal();
			const double L=(D-A).Size();
			const int32 Posts=FMath::CeilToInt(L/1.55);
			for (int32 K=0; K<=Posts; ++K)
				Box(FMath::Lerp(A,D,double(K)/Posts),U,.10,.10,H,H+1.,Wood);
			for (double Z : {.28,.57,.86}) Panel(A,D,H+Z,H+Z+.047,Iron);
			Box((A+D)*.5,U,L+.13,.14,H+.98,H+1.07,Cedar);
		};
		auto Table = [&](FVector2D P,FVector2D U,FLinearColor Fabric)
		{
			Box(P,U,.12,.12,0,2.86,Iron);
			Box(P,U,1.28,1.28,.71,.78,Cedar);
			for (int32 K=0; K<4; ++K)
			{
				const FVector2D X=U.GetRotated(90.*K),Q=P+X*.92;
				Box(Q,X,.48,.53,.42,.49,Wood);
				Box(Q+X*.22,X,.065,.53,.46,.92,Cedar);
				for (double S : {-.19,.19}) Box(Q+X*S,X,.05,.42,0,.42,Iron);
			}
			const FVector Peak=Point(P,2.86);
			for (int32 K=0; K<8; ++K)
			{
				const FVector2D A=P+U.GetRotated(-45.*K)*1.62, D=P+U.GetRotated(-45.*(K+1))*1.62;
				B.Face(Point(A,2.26),Point(D,2.26),Peak,Peak,Fabric*(K%2 ? 1.f : .84f));
				Panel(A,D,2.14,2.26,Fabric*.8f);
			}
		};

		// Each face of the octagon has the same apothem, including the
		// projecting roof seams. The lower deck meets the sloping lawn.
		constexpr double Corner=.41421356237;
		for (int32 I=0; I<8; ++I)
		{
			const FVector2D V=Radial(I), U(V.Y,-V.X);
			auto At = [&](double R,double X=0.) { return Centre+V*R+U*X; };
			auto Ring = [&](double R,double Z,double Next,double Top,FLinearColor Col)
			{
				B.Face(Point(At(R,-Corner*R),Z),Point(At(R,Corner*R),Z),
					Point(At(Next,Corner*Next),Top),Point(At(Next,-Corner*Next),Top),Col,
					Col==Cedar ? EFinish::Batten : Col==Glass ? EFinish::Glass : Col==Stone ? EFinish::Stone :
					Col==Slate ? EFinish::Metal:EFinish::Trim,Floor+Z,Floor+Z,Floor+Top);
			};
			auto Roof = [&](double R,double Z,double Next,double Top)
			{
				Ring(R,Z-.29,R,Z,Wood);
				Ring(R+.02,Z-.12,R+.02,Z,Trim);
				Ring(R,Z,Next,Top,Slate);
				const int32 Seams=FMath::CeilToInt(2*Corner*R/.83);
				for (int32 K=0; K<Seams; ++K)
				{
					const double T=Corner*(2.*K/Seams-1.);
					const double W=K ? .045 : .16;
					B.Face(Point(At(R,R*T),Z+.055),Point(At(R,R*T+W),Z+.055),
						Point(At(Next,Next*T+W),Top+.055),Point(At(Next,Next*T),Top+.055),Slate*.55f);
				}
			};
			const bool Entry=I==0 || I==1 || I==3;
			if (B.Grounds) B.Grounds->Wings.Add({At(16.),U,8.3,4.});
			Ring(20.,-3.5,20.,-.22,Stone);
			Ring(20.12,-.25,20.12,0,Trim);
			Ring(20.12,0,0,0,Deck);
			for (int32 Level=0; Level<2; ++Level)
			{
				const double R=Level ? 12.6 : 15.6, H=Level ? 4.14 : 0., L=R*Corner;
				const bool Door=Entry && !Level;
				Ring(R,H,R,H+3.94,Cedar);
				Ring(R+.07,H,R+.07,H+.62,Level ? Wood : Stone);
				for (int32 K=-3; K<=3; ++K)
				{
					const double X=K*L/3.5, W=L/7.-.075;
					const double Sill=Door && !K ? H+.025 : H+.72;
					Panel(At(R+.09,X-W),At(R+.09,X+W),Sill,H+3.27,Glass*B.Seed.FRandRange(.65f,1.33f));
					Panel(At(R+.11,X-W),At(R+.11,X+W),H+2.65,H+2.74,Trim);
					Box(At(R+.15,X),U,.058,.07,Sill,H+3.28,Wood);
					Box(At(R+.14,X-W-.075),U,.15,.2,H,H+3.73,Wood);
				}
				Box(At(R+.18),U,L*2,.28,H+3.28,H+3.52,Trim);
				Box(At(R+.11,-L),U,.52,.52,H,H+3.85,Wood);
			}
			// Balcony, standing-seam metal roof and glazed lantern.
			Ring(16.85,3.77,16.85,4.14,Wood);
			Ring(16.85,4.14,12.55,4.14,Deck);
			Railing(At(16.6,-16.6*Corner),At(16.6,16.6*Corner),4.14);
			Box(At(15.65,-15.65*Corner),U,.32,.32,4.14,8.13,Wood);
			Roof(16.35,8.04,4.1,12.04);
			Ring(4.12,12.,4.12,13.36,Glass);
			for (int32 K=-1; K<=1; ++K) Box(At(4.15,K*1.55),U,.135,.18,12.,13.37,Trim);
			Roof(4.87,13.5,0.,15.76);

			for (double Side : {-1.,1.})
			{
				const double X=Side*(Entry ? 5.25 : 4.9);
				Railing(At(19.92,Side*(Entry ? 2.3 : 0.)),At(19.92,Side*19.92*Corner),0);
				if (I!=3 && I!=4)
					Table(At(17.91,X),U,(I==1 || I==7) ? FLinearColor(.51f,.088f,.034f) : Trim);
				if (!Entry) continue;
				Box(At(19.6,Side*2.57),U,.74,.74,0,1.08,Stone);
				Box(At(19.6,Side*2.57),U,.42,.42,1.08,3.57,Wood);
				Box(At(18.,Side*2.57),V,4.55,.44,3.24,3.54,Cedar);
				// A timber gable above each covered approach.
				const FVector A=Point(At(20.48,Side*3.32),3.52),D=Point(At(20.48),4.86);
				const FVector Rear=Point(At(15.61,Side*3.32),3.52), Ridge=Point(At(15.61),4.86);
				if (Side>0) B.Face(A,Rear,Ridge,D,Slate);
				else B.Face(D,Ridge,Rear,A,Slate);
				const FVector Gable=Point(At(20.48),3.52);
				if (Side<0) B.Face(A,Gable,D,D,Cedar);
				else B.Face(Gable,A,D,D,Cedar);
				Box(At(20.51,Side*1.29),U,2.58,.17,3.43,3.61,Trim);
			}
			if (!Entry) continue;
			Box(At(20.53),U,.16,.18,3.59,4.75,Trim);
			const double Drop=FMath::Max(.15,Floor-Grade(At(21.4)));
			const int32 Steps=FMath::Clamp(FMath::CeilToInt(Drop/.16),1,12);
			for (int32 K=0; K<Steps; ++K)
				Box(At(20.27+.36*K),U,4.58,.38,-Drop-1.,-Drop*(K+1)/(Steps+1),Stone*1.25f);
			// The west forecourt, south drive and east cart path in the aerial.
			const FVector2D End=I==3 ? FVector2D(-32,16) : I==1 ? FVector2D(10,35) : FVector2D(33,12);
			Paths.Approaches.Emplace(At(19.9),Centre+End);
		}
		Box(Centre,East,.115,.115,15.68,19.3,Iron);
		// A folded pennant on the lantern.
		for (int32 I=0; I<3; ++I)
		{
			const FVector2D A=Centre+FVector2D(.78*I,I%2*.22), D=Centre+FVector2D(.78*(I+1),(I+1)%2*.22);
			Panel(A,D,17.99,19.21,I==1 ? Trim : FLinearColor(.55f,.022f,.009f));
		}
	}
}
