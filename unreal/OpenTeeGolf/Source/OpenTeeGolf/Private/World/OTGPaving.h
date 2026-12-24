// Roads and parking in export metres (east, south). The course already
// samples asphalt in Masks_B. Only the outer survey needs an asphalt mesh.
#pragma once

#include "World/OTGArchitecture.h"
#include "Physics/OTGBallPhysics.h"
#include "App/OTGPrefs.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"

namespace otg::paving
{
	inline bool Enabled()
	{
		return !otg::prefs::Cartoon() && !FParse::Param(FCommandLine::Get(),TEXT("oldpaving"))
			&& !FParse::Param(FCommandLine::Get(),TEXT("boxcars"));
	}

	inline bool Valid(const FPicture* M)
	{
		return M && M->W>1 && M->H>1 && M->Channels==1 && M->Pixels.Num()==int64(M->W)*M->H;
	}

	// Bilinear lookup in the existing signed distance fields.
	inline double Sample(const FPicture* M,FVector2D P,double Land)
	{
		if (!Valid(M) || P.X<0 || P.Y<0 || P.X>=Land || P.Y>=Land) return 0.;
		const double U=FMath::Clamp(P.X*M->W/Land-.5,0.,M->W-1.001);
		const double V=FMath::Clamp(P.Y*M->H/Land-.5,0.,M->H-1.001);
		const int32 X=int32(U),Y=int32(V);
		const uint8* A=&M->Pixels[Y*M->W+X];
		return FMath::Lerp(FMath::Lerp(double(A[0]),double(A[1]),U-X),
			FMath::Lerp(double(A[M->W]),double(A[M->W+1]),U-X),V-Y);
	}

	struct FBay { FVector2D At; double Yaw; };
	struct FPlan
	{
		using V2=FVector2D;
		using Colour=FLinearColor;
		const FOTGCourseProps& Props;
		const UOTGCourseData& Data;
		const FOTGCourseGround& Terrain;
		const double Land;
		architecture::FBuilder Trim,Surface;
		const FPicture *Road,*Path;
		TArray<const FPicture*> Reserved;
		TArray<FBay> Occupied;
		TSet<FIntPoint> Lots, Districts;
		TArray<TPair<V2,V2>> Walks;
		TArray<TPair<FIntPoint,FIntPoint>> WalkIndices;   // (each one's in Trim's mesh and in Surface's)
		int32 Curbs=0,Shoulders=0,Paint=0,Repairs=0,Drives=0;
		const Colour Concrete{.22f,.211f,.188f}, Gravel{.123f,.103f,.078f};
		FPlan(const FOTGCourseProps& In,const UOTGCourseData& D,const FOTGCourseGround& G,
			const TMap<FString,FPicture>& M,double Size,FGlbMesh& Details,FGlbMesh& Paved)
			: Props(In),Data(D),Terrain(G),Land(Size),Trim{Details,In},Surface{Paved,In},
			Road(M.Find(TEXT("road"))),Path(M.Find(TEXT("path")))
		{
			for (const TCHAR* Key : {TEXT("water"),TEXT("stream"),TEXT("green"),TEXT("tee"),TEXT("fairway"),TEXT("bunker"),TEXT("fringe")})
				if (const FPicture* Layer=M.Find(Key)) Reserved.Add(Layer);
		}
		static FIntPoint Tile(V2 P,double Size) { return {FMath::FloorToInt32(P.X/Size),FMath::FloorToInt32(P.Y/Size)}; }
		bool Inside(V2 P) const { return P.X>2. && P.Y>2. && P.X<Land-2. && P.Y<Land-2.; }
		bool Far(V2 P) const { return !Terrain.GroundDrawnAt(P.X*100.,P.Y*100.); }
		bool Clear(V2 P) const
		{
			if (!Inside(P) || (Far(P) && !Props.SurroundingHeight)) return false;
			for (const auto* M : Reserved) if (Sample(M,P,Land)>102.) return false;
			return true;
		}
		double Asphalt(V2 P) const { return Sample(Road,P,Land); }
		double Photo(V2 P) const
		{
			if (!Valid(Road) || !Inside(P)) return .5;
			const int32 I=int32(P.Y*Road->H/Land)*Road->W+int32(P.X*Road->W/Land);
			if (Props.PavingEvidence.IsValidIndex(I)) return Props.PavingEvidence[I]/255.;
			return .5;
		}
		double H(V2 P) const { return Props.BuildingGroundAt(P); }
		FVector Pt(V2 P,double Lift) const { return architecture::FBuilder::Point(P,H(P)+Lift); }
		static V2 Left(V2 D) { return V2(-D.Y,D.X); }
		static double Distance(V2 P,V2 A,V2 B)
		{
			const V2 D=B-A;
			return (P-A-D*FMath::Clamp(((P-A)|D)/FMath::Max(.0001,D.SizeSquared()),0.,1.)).Size();
		}

		// Follow the grade even on a curved drive. The strip is subdivided
		// along its length, with optional side faces down into the ground.
		void Strip(V2 A,V2 B,double Width,double Lift,Colour C,bool Raised=false,bool Paved=false)
		{
			const V2 D=B-A;
			if (D.SizeSquared()<.0001) return;
			const V2 N=Left(D.GetSafeNormal())*(.5*Width);
			const int32 Count=FMath::Clamp(FMath::CeilToInt(D.Size()/.72),1,80);
			auto& Builder=Paved ? Surface : Trim;
			for (int32 I=0; I<Count; ++I)
			{
				const V2 P=A+D*(double(I)/Count),Q=A+D*(double(I+1)/Count);
				const FVector L=Pt(P-N,Lift),R=Pt(P+N,Lift),S=Pt(Q+N,Lift),T=Pt(Q-N,Lift);
				Builder.Face(L,R,S,T,C);
				if (Raised)
				{
					const FVector Drop(0,Lift+.10,0);
					Builder.Face(L,L-Drop,T-Drop,T,C*.64f);
					Builder.Face(R,S,S-Drop,R-Drop,C*.74f);
					if (!I) Builder.Face(L,R,R-Drop,L-Drop,C*.68f);
					if (I==Count-1) Builder.Face(T,T-Drop,S-Drop,S,C*.68f);
				}
			}
		}

		// The parking export stores side lines and the short back of each
		// bay. Only accept a back with two matching sides on the same row.
		void Parking(const TArray<FVector4>& Lines,bool Mark)
		{
			TMultiMap<FIntPoint,V2> Ends;
			auto Side = [](V2 P) {return FIntPoint(FMath::RoundToInt32(P.X*100.),FMath::RoundToInt32(P.Y*100.));};
			// Coordinates are rounded on export. Extrapolated row positions
			// may fall across the next centimetre boundary.
			auto Nearby=[&](V2 P)
			{
				const FIntPoint Key=Side(P);
				for (int32 Y=-1;Y<=1;++Y) for (int32 X=-1;X<=1;++X)
					if (Ends.Contains(Key+FIntPoint(X,Y))) return true;
				return false;
			};
			for (const FVector4& L : Lines)
			{
				const V2 A(L.X,L.Y),B(L.Z,L.W);
				if (!Inside(A) || !Inside(B) || (A-B).Size()>12.) continue;
				const FIntPoint Cell=Tile(A,8.);
				for (int32 J=-1;J<=1;J++) for (int32 I=-1;I<=1;I++) Lots.Add(Cell+FIntPoint(I,J));
				if (FMath::Abs((B-A).Size()-5.2)<.45)
				{
					Ends.Add(Side(A),B-A);
					Ends.Add(Side(B),A-B);
				}
			}
			for (const FVector4& L : Lines)
			{
				const V2 A(L.X,L.Y),B(L.Z,L.W),Mid=(A+B)*.5;
				const double Len=(B-A).Size();
				if (Len<.1 || Len>12. || !Clear(A) || !Clear(B) || !Clear(Mid) || Props.UnderHouse(Mid)) continue;
				if (Valid(Road) && (Asphalt(Mid)<115. || Asphalt(A)<85. || Asphalt(B)<85.)) continue;
				if (FMath::Abs(H(A)-H(B))>.32*Len) continue;
				// The exporter can fit a single bay transversely across a
				// junction. Require at least two consecutive bays for these
				// interior markings. Preserve individual spaces at curbs.
				const V2 U=(B-A)/Len;
				const bool Back=FMath::Abs(Len-2.6)<.22;
				const bool Previous=Back && Nearby(A-(B-A));
				const bool Next=Back && Nearby(B+(B-A));
				if (Valid(Road) && Asphalt(Mid)>186.)
				{
					if (Back && !Previous && !Next) continue;
					if (FMath::Abs(Len-5.2)<.45)
					{
						const V2 Gap=Left(U)*2.6;
						auto Adjacent=[&](V2 D){return Nearby(A+D) || Nearby(B+D);};
						if (!(Adjacent(Gap) && Adjacent(-Gap)) && !Adjacent(Gap*2.) && !Adjacent(Gap*(-2.))) continue;
					}
				}
				FRandomStream Seed(GetTypeHash(Tile(Mid,.04)));
				if (Mark)
				{
					Strip(A,B,.105,.065,Colour(.49f,.47f,.406f)*Seed.FRandRange(.72f,1.06f));
					++Paint;
				}
				if (!Valid(Road) || !Back || (!Previous && !Next)) continue;
				const FIntPoint KeyA=Side(A),KeyB=Side(B);
				for (auto It=Ends.CreateConstKeyIterator(KeyA); It; ++It)
				{
					const V2 Along=It.Value(),V=Along.GetSafeNormal();
					if (FMath::Abs(U|V)>.08) continue;
					bool Matched=false;
					for (auto Other=Ends.CreateConstKeyIterator(KeyB); Other; ++Other)
						if ((Other.Value()-Along).SizeSquared()<.04) Matched=true;
					if (!Matched) continue;
					const V2 P=Mid+Along*.5;
					// Leave the open ends of interior rows clear for turning.
					if ((!Previous || !Next) && Asphalt(Mid-V*1.1)>130.) continue;
					if (Asphalt(P)<140. || !Clear(P) || Props.UnderHouse(P) || Props.UnderHouse(Mid+Along)) continue;
					const auto Lie=otg::Surface(Data.SurfaceCodeAt(Data.HeightX0+P.X,Data.HeightZ1-P.Y));
					if (Lie!=otg::Surface::None && Lie!=otg::Surface::Oob) continue;
					if (FMath::Abs(H(P+V*2.)-H(P-V*2.))>.7 || FMath::Abs(H(P+U)-H(P-U))>.30) continue;
					if (Walks.ContainsByPredicate([&](const auto& W){return Distance(P,W.Key,W.Value)<3.3;})) continue;
					if (Mark && Asphalt(Mid-V*1.1)<130.)
					{
						const V2 Stop=Mid+V*.72;
						Strip(Stop-U*.8,Stop+U*.8,.18,.185,Concrete,true);
					}
					if (Occupied.Num()<220 && Seed.FRand()<.29+.39*Photo(P))
						Occupied.Add({P+U*Seed.FRandRange(-.09f,.09f),FMath::Atan2(V.Y,V.X)+Seed.FRandRange(-.02f,.02f)});
					break;
				}
			}
		}
		// Pick a short walk out of a real ground floor door. Search along
		// its outward normal first, then fan out to meet the nearest drive.
		void Entries(const architecture::FGrounds& Site)
		{
			if (FPaths::FileExists(FPaths::Combine(Data.ExportDir,TEXT("paths_edit.json")))) return;
			for (const auto& Door : Site.Doors)
			{
				const V2 A=Door.At+Door.Out*.14;
				if (!Clear(A) || Door.Sill-H(A)>2.1 || Walks.Num()>=96) continue;
				double Best=40.;
				V2 End=V2::ZeroVector;
				bool Drive=false;
				for (double Angle : {0.,-22.,22.,-45.,45.,-62.,62.})
				{
					const V2 Dir=Door.Out.GetRotated(Angle);
					double Cost=0., Z=H(A);
					for (int32 I=1; I<=32; ++I)
					{
						const V2 P=A+Dir*I;
						if (!Clear(P) || (I>2 && Props.UnderHouse(P))) break;
						const double New=H(P);
						if (FMath::Abs(New-Z)>.32) break;
						Cost+=1.+FMath::Abs(Angle)*.006+FMath::Abs(New-Z)*1.8;
						Z=New;
						if (Cost>=Best) break;
						if (Asphalt(P)<145. && Sample(Path,P,Land)<139.) continue;
						Best=Cost;
						End=P;
						Drive=Asphalt(P)>=145. && I>7 && Photo(P)>.35;
						break;
					}
				}
				if (Best>=40.) continue;
				const V2 U=(End-A).GetSafeNormal(),N=Left(U);
				const double L=(End-A).Size();
				const int32 Trim0=Trim.Mesh.Indices.Num(),Surface0=Surface.Mesh.Indices.Num();
				const double WalkLength=Drive ? L*.53 : L;
				const int32 Slabs=FMath::CeilToInt(WalkLength/1.65);
				for (int32 K=0;K<Slabs;++K)
				{
					const V2 P=A+U*(WalkLength*K/Slabs),Q=A+U*(WalkLength*(K+1)/Slabs);
					Strip(P,Q,1.76,.069,Concrete*(K%3 ? .91f : .95f),true);
					if (K) Strip(P-N*.87,P+N*.87,.026,.075,Concrete*.41f);
				}
				if (Drive)
				{
					const V2 P=A+U*WalkLength;
					Strip(P,End,3.7,.052,Colour::White,false,true);
					for (double S : {-1.,1.}) Strip(P+N*(S*1.85),End+N*(S*1.85),.16,.15,Concrete,true);
					++Drives;
				}
				const double Rise=Door.Sill-H(A);
				const int32 Steps=FMath::Clamp(FMath::CeilToInt((Rise-.08)/.17),0,12);
				for (int32 K=0; K<Steps; ++K)
				{
					const V2 P=A+Door.Out*(.16+.33*K);
					Strip(P-Left(Door.Out)*1.27,P+Left(Door.Out)*1.27,.34,.08+(Rise-.08)*(Steps-K)/(Steps+1),Concrete,true);
				}
				Walks.Emplace(A,End);
				WalkIndices.Emplace(FIntPoint(Trim0,Trim.Mesh.Indices.Num()),FIntPoint(Surface0,Surface.Mesh.Indices.Num()));
			}
		}

		// Follow each contour using the gradient at its ends. Adjacent
		// strips share their vertices even on a bend.
		void Edge(V2 A,V2 B)
		{
			const V2 P=(A+B)*.5;
			if ((A-B).SizeSquared()<.0009 || Sample(Path,P,Land)>100. || Props.UnderHouse(P)) return;
			if (Walks.ContainsByPredicate([&](const auto& W){return Distance(P,W.Key,W.Value)<2.4;})) return;
			auto Outside=[&](V2 X){
				return V2(Asphalt(X-V2(.82,0))-Asphalt(X+V2(.82,0)),Asphalt(X-V2(0,.82))-Asphalt(X+V2(0,.82))).GetSafeNormal();
			};
			const V2 U=Outside(A),V=Outside(B);
			if (U.IsNearlyZero() || V.IsNearlyZero() || (U|V)<.25) return;
			const V2 Out=(U+V).GetSafeNormal();
			if (Asphalt(P+Out*.75)>118. || !Clear(P+Out*.75)) return;
			const bool Kerb=Lots.Contains(Tile(P,8.)) && Asphalt(P-Out*2.)>177.;
			if (Kerb)
			{
				const V2 C=A+U*.19,D=B+V*.19;
				Trim.Face(Pt(A,.03),Pt(A,.174),Pt(B,.174),Pt(B,.03),Concrete*.61f);
				Trim.Face(Pt(A,.174),Pt(C,.174),Pt(D,.174),Pt(B,.174),Concrete);
				Trim.Face(Pt(C,.174),Pt(C,-.045),Pt(D,-.045),Pt(D,.174),Concrete*.74f);
				++Curbs;
			}
			auto Width=[&](V2 X){return .44+.24*Photo(X)+.31*FMath::PerlinNoise2D(X/3.7);};
			const double Start=Kerb ? .18 : -.045;
			const V2 C=A+U*Width(A),D=B+V*Width(B);
			const float Wear=.85f+.21f*FMath::PerlinNoise2D(P/.86);
			Trim.Face(Pt(A+U*Start,.042),Pt(C,.021),Pt(D,.021),Pt(B+V*Start,.042),Gravel*Wear);
			++Shoulders;
		}

		void Roads(const TArray<FVector4>& Lines)
		{
			if (!Valid(Road)) return;
			// Always process the lots first. Bound geometry on very large city
			// maps without allocating a second full-size image.
			const double DX=Land/Road->W,DY=Land/Road->H;
			auto Region=[&](V2 P,int32 Radius)
			{
				if (!Inside(P)) return;
				const FIntPoint K=Tile(P,32.);
				for (int32 Y=-Radius;Y<=Radius;++Y) for (int32 X=-Radius;X<=Radius;++X)
					Districts.Add(K+FIntPoint(X,Y));
			};
			for (const FVector4& L : Lines) Region({L.X,L.Y},2);
			for (const auto& Foot : Props.HouseFeet) Region(Foot.Box.GetCenter(),2);
			// Include mapped roads near the playable landscape without a
			// building footprint (older exports may omit buildings).
			for (int32 I=0; I<Road->Pixels.Num(); ++I)
			{
				if (Road->Pixels[I]<128) continue;
				const V2 P((I%Road->W+.5)*DX,(I/Road->W+.5)*DY);
				if (!Far(P)) Region(P,0);
			}
			// A fractional gap between adjacent traced parking rows can
			// leave a chain of tiny holes. Bridge only narrow gaps surrounded
			// by pavement, within the parking area and away from play.
			auto Field=[&](int32 X,int32 Y)
			{
				const double Value=Road->Pixels[Y*Road->W+X]-127.5;
				if (Value>0. || Value< -31.) return Value;
				const V2 P((X+.5)*DX,(Y+.5)*DY);
				if (!Lots.Contains(Tile(P,8.)) || !Clear(P)) return Value;
				for (const V2 D : {V2(1.95,0), V2(0,1.95), V2(1.38,1.38), V2(1.38,-1.38)})
					if (Asphalt(P-D)>157. && Asphalt(P+D)>157.) return 6.;
				return Value;
			};
			int32 Cells=0;
			for (const FIntPoint& K : Districts)
			{
				const int32 X0=FMath::Max(0,FMath::CeilToInt(K.X*32./DX-.5)),X1=FMath::Min(Road->W-1,FMath::CeilToInt((K.X+1)*32./DX-.5));
				const int32 Y0=FMath::Max(0,FMath::CeilToInt(K.Y*32./DY-.5)),Y1=FMath::Min(Road->H-1,FMath::CeilToInt((K.Y+1)*32./DY-.5));
				for (int32 Y=Y0;Y<Y1;++Y) for (int32 X=X0;X<X1;++X)
				{
					const int32 Index=Y*Road->W+X;
					const uint8* Row=&Road->Pixels[Index];
					if (Row[0]<96 && Row[1]<96 && Row[Road->W]<96 && Row[Road->W+1]<96) continue;
					const double Z[4]={Field(X,Y),Field(X,Y+1),Field(X+1,Y+1),Field(X+1,Y)};
					if (Z[0]<0 && Z[1]<0 && Z[2]<0 && Z[3]<0) continue;
					const V2 P((X+1)*DX,(Y+1)*DY);
					if (!Clear(P)) continue;
					const bool Overlay=Far(P);
					if (++Cells>90000) return;
					if (Overlay && Surface.Mesh.Indices.Num()>330000) continue;
					const bool Detail=Trim.Mesh.Indices.Num()<380000;
					if (!Overlay && !Detail) continue;
					const V2 A((X+.5)*DX,(Y+.5)*DY);
					const V2 Pos[4]={A,A+V2(0,DY),A+V2(DX,DY),A+V2(DX,0)};
					// Clip to the half-value contour, never stair-step the border.
					auto Part=[&](int32 I,int32 J,int32 M)
					{
						V2 Corners[4],Cuts[2]; int32 N=0,E=0;
						const int32 Ids[]={I,J,M,I};
						for (int32 T=0;T<3;++T)
						{
							const int32 L=Ids[T],R=Ids[T+1];
							if (Z[L]>0) Corners[N++]=Pos[L];
							if ((Z[L]>0)!=(Z[R]>0))
							{
								Cuts[E]=FMath::Lerp(Pos[L],Pos[R],Z[L]/(Z[L]-Z[R]));
								Corners[N++]=Cuts[E++];
							}
						}
						if (Overlay && N>=3)
							Surface.Face(Pt(Corners[0],.032),Pt(Corners[1],.032),Pt(Corners[2],.032),Pt(Corners[N-1],.032),Colour::White);
						if (Detail && E==2) Edge(Cuts[0],Cuts[1]);
					};
					if (Z[0]>0 && Z[1]>0 && Z[2]>0 && Z[3]>0)
					{
						if (Overlay) Surface.Face(Pt(Pos[0],.032),Pt(Pos[1],.032),Pt(Pos[2],.032),Pt(Pos[3],.032),Colour::White);
					}
					else { Part(0,1,3); Part(1,2,3); }
					if (!Detail || Z[0]<70. || (!Overlay && Z[0]<85.)) continue;
					FRandomStream Seed(Index);
					if (Seed.FRand()>.016f || Asphalt(P)<204.) continue;
					const V2 U=V2(1,0).GetRotated(Seed.FRandRange(0.f,180.f));
					const Colour Tar(.012f,.013f,.015f);
					if (Seed.FRand()<.26f)
					{
						const Colour Patch=Overlay ? Colour(.021f,.024f,.027f) : Colour(.044f,.045f,.046f);
						Strip(P-U*.77,P+U*.77,Seed.FRandRange(.42f,1.22f),.045,Patch);
						++Repairs;
					}
					else
					{
						V2 From=P-U*.68;
						for (int32 I=0;I<5;++I)
						{
							const V2 To=From+U*.28+Left(U)*Seed.FRandRange(-.15f,.15f);
							Strip(From,To,Seed.FRandRange(.015f,.043f),.046,Tar);
							From=To;
						}
					}
				}
			}
		}
		void Build(const architecture::FGrounds& Site,const TArray<FVector4>& Lines,bool Mark)
		{
			Entries(Site);
			Parking(Lines,Mark);
			Roads(Lines);
			// Reuse the prop colour channels for worn asphalt outside the
			// detailed terrain. Sample in metres so adjoining faces agree.
			for (int32 I=0;I<Surface.Mesh.Positions.Num();++I)
			{
				const auto& V=Surface.Mesh.Positions[I];
				const V2 P(V.X,V.Z);
				const float Wear=1.f+.32f*FMath::PerlinNoise2D(P/7.6)+.24f*FMath::PerlinNoise2D(P/1.47)
					+.14f*FMath::PerlinNoise2D(P/.37);
				Surface.Mesh.Colors[I]=Colour(.022f,.026f,.032f)*Wear;
			}
			UE_LOG(LogTemp,Display,TEXT("Paving: %d lines, %d curb segments, %d shoulder segments, %d repairs, %d entrances (%d drives), %d triangles"),
				Paint,Curbs,Shoulders,Repairs,Walks.Num(),Drives,(Surface.Mesh.Indices.Num()+Trim.Mesh.Indices.Num())/3);
		}
	};
}
