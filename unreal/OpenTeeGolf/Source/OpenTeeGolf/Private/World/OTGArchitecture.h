// Mapped buildings. Geometry is in the export frame (metres, Y up).
#pragma once

#include "Glb/OTGGlb.h"
#include "World/OTGHotelGrounds.h"

namespace otg::architecture
{
	// Numeric tags match the M_Prop_building shader in build_course.py.
	enum class EFinish : uint8 { Trim, Stone, Brick, Lap, Plaster, Batten, Slate, Seam, Tile, Glass, Metal, Membrane };
	enum class ERoof : uint8 { Hip, Gable, Flat };

	struct FBuilder
	{
		FGlbMesh& Mesh;
		const FOTGCourseProps& Props;
		FRandomStream Seed{36183};
		FLinearColor Stone{.19f,.152f,.116f}, Roof{.045f,.054f,.061f};
		FLinearColor Limestone{.32f,.276f,.209f}, Shadow{.028f,.022f,.018f};
		EFinish Cladding=EFinish::Stone,Covering=EFinish::Slate;
		ERoof Shape=ERoof::Hip;
		bool bPavilion=false,bUtility=false;
		bool bGrand = false;
		bool bOwnDoors = false;   // (no door from Wing: whoever builds it puts its own on - FOTGCourseProps::BuildPlaced)
		FGrounds* Grounds = nullptr;
		FGrounds* Entries = nullptr;

		static FVector Point(FVector2D P, double H) { return FVector(P.X,H,P.Y); }

		// Two UV sets hold linear colour and finish. The third stores
		// pane coordinates or distances to the ground and eaves in metres.
		void Face(FVector A, FVector B, FVector C, FVector D, FLinearColor Colour,
			EFinish Kind=EFinish::Trim,double GradeA=0.,double GradeB=0.,double Eaves=0.)
		{
			const FVector3f N = FVector3f(((B-A)^(C-A)).GetSafeNormal());
			if (N.IsNearlyZero()) return;
			const int32 K = Mesh.Positions.Num();
			const bool Tri = C == D;
			const FVector Corners[] = {A,B,C,D};
			Colour.A=float(uint8(Kind));
			for (int32 I=0; I<(Tri ? 3 : 4); ++I)
			{
				Mesh.Positions.Add(FVector3f(Corners[I]));
				Mesh.Normals.Add(N);
				Mesh.Colors.Add(Colour);
				const bool Right=I==1 || I==2;
				if (Kind==EFinish::Glass)
					Mesh.UVs.Emplace(Right ? 1.f:0.f,I>=2 ? 1.f:0.f);
				else
					Mesh.UVs.Emplace(Corners[I].Y-(Right ? GradeB:GradeA),Eaves-Corners[I].Y);
			}
			Mesh.Indices.Append({K,K+1,K+2});
			if (!Tri) Mesh.Indices.Append({K,K+2,K+3});
		}

		void Panel(FVector2D A,FVector2D B,double Base,double Top,FLinearColor C,EFinish Kind=EFinish::Trim)
		{
			if (Top>Base) Face(Point(A,Base),Point(B,Base),Point(B,Top),Point(A,Top),C,Kind,Base,Base,Top);
		}

		void Window(FVector2D Mid,FVector2D U,FVector2D Out,double H,double W,double Height,bool Door=false)
		{
			const FVector2D X = U*(W*.5);
			const FVector2D Frame=Mid+Out*.048,Glass=Mid+Out*.075;
			const double Trim=bGrand ? .145:.094;
			Panel(Frame-X-U*Trim,Frame+X+U*Trim,H-Trim,H+Height+Trim,Limestone);
			const float Reflection=Seed.FRandRange(.63f,1.39f);
			const auto Pane=FLinearColor(.015f,.028f,.039f)*Reflection;
			if (Door && bUtility)
				Panel(Glass-X,Glass+X,H,H+Height,Stone*.58f,EFinish::Batten);
			else
				Panel(Glass-X,Glass+X,H,H+Height,Pane,EFinish::Glass);
			if (bGrand || bPavilion || Door)
			{
				const FVector2D Bar=Mid+Out*.112;
				const FLinearColor Joinery=bPavilion ? Shadow:Limestone*.64f;
				Panel(Bar-U*.037,Bar+U*.037,H,H+Height,Joinery);
				if (!bUtility) Panel(Bar-X,Bar+X,H+Height*.72,H+Height*.72+.064,Joinery);
				if (Door)
				{
					Panel(Bar-X,Bar+X,H,H+.29,Joinery);
					for (double S : {-1.,1.})
						Panel(Bar+U*(S*.13-.016)+Out*.027,Bar+U*(S*.13+.016)+Out*.027,H+.87,H+1.31,Limestone);
				}
				else
				{
					const FVector2D L=Bar-X-U*.18,R=Bar+X+U*.18;
					Panel(L,R,H-.21,H-.09,Limestone*.77f);
					Face(Point(L,H-.09),Point(R,H-.09),Point(R-Out*.112,H-.09),Point(L-Out*.112,H-.09),Limestone);
				}
			}
		}

		// A shallow covered walk. Its posts sit on the sampled grade even
		// where the entry path falls away from the level threshold.
		void Portico(FVector2D P,FVector2D U,FVector2D Out,double H,double Span,double Depth)
		{
			const FVector2D L=P-U*Span,R=P+U*Span,E=Out*Depth;
			const auto Cap=[&](FVector2D Q,double D){return Point(Q+E*D,H-.27*D);};
			Face(Cap(L,1.),Cap(R,1.),Cap(R,0.),Cap(L,0.),Roof,EFinish::Seam);
			Panel(L+E,R+E,H-.47,H-.27,Limestone);
			Panel(L+E,R+E,H-.53,H-.47,Shadow);
			for (double S : {-1.,1.})
			{
				const FVector2D End=P+U*(S*Span);
				Face(Cap(End,0.),Cap(End,1.),Cap(End,1.)-FVector(0,.2,0),Cap(End,0.)-FVector(0,.2,0),Limestone);
				const FVector2D Post=End-U*(S*.23)+E-Out*.15;
				const double Bottom=Props.BuildingGroundAt(Post)-.18;
				for (double Side : {-1.,1.})
				{
					const FVector2D X=U*(.12*Side),Y=Out*(.12*Side);
					Panel(Post+Y-X,Post+Y+X,Bottom,H-.30,Limestone);
					Panel(Post+X+Y,Post+X-Y,Bottom,H-.30,Limestone);
					Panel(Post+(Y-X)*1.44,Post+(Y+X)*1.44,Bottom,Bottom+.81,Stone*.73f,EFinish::Stone);
					Panel(Post+(X+Y)*1.44,Post+(X-Y)*1.44,Bottom,Bottom+.81,Stone*.73f,EFinish::Stone);
				}
			}
		}

		// Keep the eaves level. Sample the entire perimeter so a dip halfway
		// along a wall can't expose its underside. A darker plinth follows grade.
		void Wall(FVector2D A,FVector2D B,double Top,int32 Floors,double Storey,bool Entry=false)
		{
			const double Width=(B-A).Size();
			const FVector2D U=(B-A)/Width, Out(-U.Y,U.X);
			const int32 N=FMath::Max(1,FMath::CeilToInt(Width/2.));
			const double Lobby=Top-Floors*Storey;
			double Previous=Props.BuildingGroundAt(A);
			for (int32 I=1; I<=N; ++I)
			{
				const FVector2D P=FMath::Lerp(A,B,double(I-1)/N), Q=FMath::Lerp(A,B,double(I)/N);
				const double H=Props.BuildingGroundAt(Q);
				const double Foot=FMath::Min(Previous,H)-2.;
				const double Sill=FMath::Min(Top-.15,FMath::Max(Lobby+.32,FMath::Max(Previous,H)+.45));
				Face(Point(P,Foot),Point(Q,Foot),Point(Q,Sill),Point(P,Sill),Stone*.58f,
					EFinish::Stone,Previous,H,Top);
				Face(Point(P,Sill),Point(Q,Sill),Point(Q,Top),Point(P,Top),Stone,Cladding,Previous,H,Top);
				Previous=H;
			}
			const double Band=bGrand ? .48:.24;
			Panel(A+Out*.04,B+Out*.04,Top-Band,Top,Shadow);
			Panel(A+Out*.07,B+Out*.07,Top-Band-.125,Top-Band,Limestone);
			if (bUtility && !Entry) return;
			int32 Bays=FMath::Max(Entry && Width>2.05 ? 1 : 0,FMath::FloorToInt(Width/(bPavilion ? 3.15 : bGrand ? 3.05 : 3.55)));
			if (Entry && Bays>2 && Bays%2==0) --Bays;
			if (bUtility && Entry) Bays=1;
			if (Bays<1) return;
			for (int32 F=0; F<Floors; ++F)
			{
				const double H=Lobby+Storey*F;
				if (F==1 || (bGrand && F==Floors-1))
					Panel(A+Out*.10,B+Out*.10,H-.11,H+.14,Limestone);
				for (int32 I=0; I<Bays; ++I)
				{
					const FVector2D P=FMath::Lerp(A,B,(I+.5)/Bays);
					const bool Door=Entry && I==Bays/2 && F==0;
					if (H+.32<Props.BuildingGroundAt(P)) continue;
					if (Door && Entries) Entries->Doors.Add({P,Out,H+.02});
					const double Sill=Door ? .02 : bPavilion ? .58:.77;
					const double W=Door ? FMath::Min(bUtility ? 3.2:2.14,Width/Bays*.72) :
						bPavilion ? FMath::Min(2.65,Width/Bays*.78) : bGrand ? 1.34 : 1.51;
					const double Aperture=FMath::Min(Door ? 2.54:2.31,Storey-Sill-.78);
					Window(P,U,Out,H+Sill,W,Aperture,Door);
					if (Door && !bUtility && Width>=6.5 && Storey>3.1)
						Portico(P,U,Out,H+Aperture+.66,bPavilion ? FMath::Min(Width*.38,5.6):1.96,bPavilion ? 2.24:1.31);
				}
			}
		}

		void Dormer(FVector2D P,FVector2D U,FVector2D V,double Base,double Slope)
		{
			const FVector2D A=P-U*1.12,B=P+U*1.12,Back=V*(-3.6/Slope);
			const double E=Base+2.35;
			Panel(A,B,Base,E,Stone);
			Panel(A+Back,A,Base,E,Stone*.8f);
			Panel(B,B+Back,Base,E,Stone*.8f);
			Window(P,U,V,Base+.32,1.14,1.57);
			const FVector Peak=Point(P,E+1.25),Ridge=Peak+Point(Back,0);
			Face(Point(A,E),Point(B,E),Peak,Peak,Limestone);
			Face(Point(A,E),Peak,Ridge,Point(A+Back,E),Roof*.85f,Covering);
			Face(Peak,Point(B,E),Point(B+Back,E),Ridge,Roof*.85f,Covering);
		}

		void Stack(FVector2D P,FVector2D U,double Base,double Height,double Radius)
		{
			const FVector2D V(-U.Y,U.X);
			for (double Sign : {-1.,1.})
			{
				const FVector2D X=U*(Radius*Sign), Z=V*(Radius*Sign);
				Panel(P+Z-X,P+Z+X,Base,Base+Height,Stone*.86f);
				Panel(P+X+Z,P+X-Z,Base,Base+Height,Stone*.73f);
				Panel(P+(Z-X)*1.1,P+(Z+X)*1.1,Base+Height-.45,Base+Height,Limestone);
				Panel(P+(X+Z)*1.1,P+(X-Z)*1.1,Base+Height-.45,Base+Height,Limestone);
			}
			const FVector2D X=U*Radius,Z=V*Radius;
			const double H=Base+Height;
			Face(Point(P+Z-X,H),Point(P+Z+X,H),Point(P-Z+X,H),Point(P-Z-X,H),Shadow);
		}

		// Hipped slate roofs with a projecting fascia, broken by dormers
		// and chimney stacks. A and B are the two ends of the ridge axis.
		void Wing(FVector2D A,FVector2D B,double Width,int32 Floors,double Rise,double Height=0.)
		{
			const FVector2D U=(B-A).GetSafeNormal(), V(-U.Y,U.X), Mid=(A+B)*.5;
			const double L=(B-A).Size()*.5, W=Width*.5;
			if (L<.8 || W<.8) return;
			if (Grounds) Grounds->Wings.Add({Mid,U,L,W});
			const double Storey=Height>0 ? Height/Floors : 3.55;
			double Base=Props.BuildingGroundAt(Mid);
			// Follow the uphill end on steep sites. Keep the downhill
			// floors habitable instead of exposing a tall blank basement.
			double Low=Base,High=Base;
			for (FVector2D P : {A,B,Mid})
				for (double S : {-1.,1.})
				{
					const double H=Props.BuildingGroundAt(P+V*(S*W));
					Low=FMath::Min(Low,H);
					High=FMath::Max(High,H);
				}
			const double Top=FMath::Max(Base+Storey*Floors+.55,High+Storey*.84);
			Floors=FMath::Clamp(FMath::RoundToInt((Top-Low)/Storey),1,20);
			const bool Flat=Shape==ERoof::Flat,Gable=Shape==ERoof::Gable;
			const double Over=Flat ? .17 : bPavilion ? .93 : bGrand ? .75 : .48;
			const double Ridge=Gable ? L+Over:FMath::Max(.28*L,L-.74*W);
			const double Peak=Top+Rise;
			if (Flat)
			{
				const auto X=U*(L+Over),Y=V*(W+Over);
				Face(Point(Mid+Y-X,Top),Point(Mid+Y+X,Top),Point(Mid-Y+X,Top),Point(Mid-Y-X,Top),Roof,EFinish::Membrane);
			}
			for (double S : {-1.,1.})
			{
				const FVector2D X=U*S, Z=V*S;
				Wall(Mid+Z*W-X*L,Mid+Z*W+X*L,Top,Floors,Storey,!bOwnDoors);
				Wall(Mid+X*L+Z*W,Mid+X*L-Z*W,Top,Floors,Storey);
				const FVector2D E=Z*(W+Over), T=X*(L+Over);
				const FVector2D P=Mid+E-T,Q=Mid+E+T,R=Mid-E+T;
				Panel(P,Q,Top-.38,Top,Shadow);
				Panel(Q,R,Top-.38,Top,Shadow);
				if (Flat)
				{
					Panel(P,Q,Top,Top+.39,Stone);
					Panel(Q,R,Top,Top+.39,Stone);
					Panel(P,Q,Top+.39,Top+.47,Limestone);
					Panel(Q,R,Top+.39,Top+.47,Limestone);
					continue;
				}
				const FVector Tip=Point(Mid+X*Ridge,Peak);
				const FVector Crown=Point(Mid-X*Ridge,Peak);
				Face(Point(P,Top),Point(Q,Top),Tip,Crown,Roof,Covering);
				if (Gable)
				{
					Face(Point(Q,Top),Point(R,Top),Tip,Tip,Stone*.87f,Cladding,Top,Top,Peak);
					const FVector Strip=Point(X*.056,0),Drop(0,.17,0);
					for (auto End : {Q,R})
					{
						const FVector D=Point(End,Top)+Strip;
						Face(D-Drop,D,Tip+Strip,Tip+Strip-Drop,Limestone);
					}
					for (int32 Row=0;Row<4 && Rise>2.1;++Row)
					{
						const auto Centre=Mid+T+X*.028;
						Panel(Centre-Z*.46,Centre+Z*.46,Top+.62+Row*.115,Top+.692+Row*.115,Shadow);
					}
				}
				else Face(Point(Q,Top),Point(R,Top),Tip,Tip,Roof*.9f,Covering);
				// A capped ridge, a continuous gutter and a downpipe tucked
				// against the corner. Heights follow the grade of each wing.
				const FVector Rim=Point(Z*.115,-.115*Rise/(W+Over)),Cap(0,.066,0);
				Face(Crown+Rim,Tip+Rim,Tip+Cap,Crown+Cap,Roof*1.22f,EFinish::Metal);
				Panel(P+Z*.063,Q+Z*.063,Top-.125,Top+.018,Limestone*.58f,EFinish::Metal);
				if (L>3.)
				{
					const auto BasePipe=Mid+X*(L-.21)+Z*(W+.082);
					const double Foot=Props.BuildingGroundAt(BasePipe)+.09;
					Panel(BasePipe-X*.055,BasePipe+X*.055,Foot,Top-.27,Limestone*.52f,EFinish::Metal);
					Panel(BasePipe-X*.055,BasePipe-X*.055+Z*Over,Top-.34,Top-.22,Limestone*.52f,EFinish::Metal);
				}
				// Close the overhang when viewed from the course below.
				Face(Point(P,Top-.38),Point(Mid+Z*W-X*L,Top-.38),Point(Mid+Z*W+X*L,Top-.38),Point(Q,Top-.38),Shadow);
				Face(Point(Q,Top-.38),Point(Mid+X*L+Z*W,Top-.38),Point(Mid+X*L-Z*W,Top-.38),Point(R,Top-.38),Shadow);
				if (Rise>3.8 && W>4. && !bUtility)
				{
					const int32 Count=FMath::FloorToInt(2.*Ridge/(bGrand ? 5.25 : 7.25));
					for (int32 I=0; I<Count; ++I)
						Dormer(Mid+Z*(W+Over-.38)+X*(Ridge*((2.*I+1.)/Count-1.)),X,Z,Top+.05,Rise/(W+Over));
				}
				if ((bGrand || bPavilion || L>15.) && !bUtility && Rise>2.5 && L>8.)
					Stack(Mid+X*(Ridge*.85),X,Top,Rise+(bGrand ? 2.25 : 1.25),bGrand ? .86 : .56);
			}
		}

		// Octagonal corner towers, stone cornices and a flared metal cap.
		void Turret(FVector2D P,double Radius,int32 Floors,double Spire)
		{
			if (Grounds) Grounds->Wings.Add({P,FVector2D(1,0),Radius,Radius});
			const double Top=Props.BuildingGroundAt(P)+Floors*3.55+.6;
			auto Radial=[](int32 I){return FVector2D(1,0).GetRotated(-45.*I);};
			for (int32 I=0; I<8; ++I)
			{
				const FVector2D X=Radial(I),Y=Radial(I+1);
				Wall(P+X*Radius,P+Y*Radius,Top,Floors,3.55);
				const double E=Radius+.6;
				Panel(P+X*E,P+Y*E,Top-.45,Top,Limestone);
				const FVector A=Point(P+X*Radius*.71,Top+Spire*.17), B=Point(P+Y*Radius*.71,Top+Spire*.17);
				Face(Point(P+X*E,Top),Point(P+Y*E,Top),B,A,Roof,EFinish::Seam);
				const FVector Tip=Point(P,Top+Spire);
				Face(A,B,Tip,Tip,Roof);
			}
			Stack(P,FVector2D(1,0),Top+Spire-.6,1.9,.13);
		}

		// An interpretation of the large Banff footprint, in metres from
		// its NW bound. Lower terraces connect the lodge and the south wing.
		void Banff(FVector2D NW)
		{
			const FVector2D O=NW-FVector2D(423,2655);
			bGrand=true;
			Stone=FLinearColor(.18f,.132f,.091f);
			Roof=FLinearColor(.035f,.052f,.058f);
			Wing(O+FVector2D(446,2693),O+FVector2D(506,2800),39,4,6);
			Wing(O+FVector2D(461,2680),O+FVector2D(517,2786),25,7,9.8);
			Wing(O+FVector2D(454,2727),O+FVector2D(488,2790),19,6,8.);
			Wing(O+FVector2D(466,2757),O+FVector2D(539,2718),19,5,7.5);
			// Tall keep, its paired corner bays and transverse ridge.
			Wing(O+FVector2D(473,2708),O+FVector2D(493,2747),24,11,11.4);
			Wing(O+FVector2D(470,2732),O+FVector2D(498,2717),15,10,9.);
			Turret(O+FVector2D(483,2705),5.1,11,12.);
			Turret(O+FVector2D(502,2741),4.3,9,10.);
			Turret(O+FVector2D(468,2666),7.8,6,11.);
			Turret(O+FVector2D(441,2697),6.7,5,9.);
			Turret(O+FVector2D(527,2785),5.6,7,9.);
			Wing(O+FVector2D(491,2786),O+FVector2D(553,2818),19,3,5.5);
			Wing(O+FVector2D(549,2816),O+FVector2D(594,2834),25,4,6.2);
			Wing(O+FVector2D(575,2845),O+FVector2D(611,2779),16,3,6.6);
			Wing(O+FVector2D(604,2795),O+FVector2D(635,2823),11,3,4.8);
			Wing(O+FVector2D(568,2840),O+FVector2D(575,2876),18,3,5.6);
			Wing(O+FVector2D(559,2871),O+FVector2D(610,2896),13,2,5.2);
			Turret(O+FVector2D(592,2827),6.2,5,8.7);
		}
	};
}
