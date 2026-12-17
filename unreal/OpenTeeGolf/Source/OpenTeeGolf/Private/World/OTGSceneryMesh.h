// Small timber, metal and wildlife models. Local Z up, lengths in metres.
// Store linear colours in the existing bridge material's two UV channels.
#pragma once
#include "Glb/OTGGlb.h"

namespace otg::scenery
{
	using V=FVector;
	using C=FLinearColor;
	inline const V X(1,0,0),Y(0,1,0),Z(0,0,1);
	inline const C Wood(.16f,.074f,.031f),Iron(.023f,.032f,.033f),Pine(.016f,.069f,.052f),Cream(.72f,.65f,.44f);

	struct FModel : FGlbMesh
	{
		static FVector3f Export(V A) { return FVector3f(A.X,A.Z,A.Y); }
		void Face(V A,V B,V D,V E,C Tint)
		{
			const V Normal=((B-A)^(D-A)).GetSafeNormal();
			if (Normal.IsNearlyZero()) return;
			const int32 K=Positions.Num();
			const V P[]={A,B,D,E};
			for (int32 I=0;I<(D==E ? 3:4);++I)
			{
				Positions.Add(Export(P[I]));
				Normals.Add(Export(Normal));
				Colors.Add(Tint);
			}
			// Unreal uses clockwise fronts. Keep the outward normals when
			// the glb loader swaps the vertical and north/south axes back.
			Indices.Append({K,K+2,K+1});
			if (D!=E) Indices.Append({K,K+3,K+2});
		}
		void Box(V P,V Size,C Tint)
		{
			const V A=X*Size.X*.5,B=Y*Size.Y*.5,D=Z*Size.Z*.5;
			Face(P-A-B+D,P+A-B+D,P+A+B+D,P-A+B+D,Tint);
			Face(P-A+B-D,P+A+B-D,P+A-B-D,P-A-B-D,Tint*.64f);
			for (double S : {-1.,1.})
			{
				const V U=A*S,W=B*S;
				Face(P-U-W-D,P+U-W-D,P+U-W+D,P-U-W+D,Tint*.88f);
				Face(P+U-W-D,P+U+W-D,P+U+W+D,P+U-W+D,Tint*.8f);
			}
		}
		void Rod(V A,V B,double R,double Tip,C Tint,int32 Sides=8)
		{
			const V Axis=(B-A).GetSafeNormal();
			V U,W;
			Axis.FindBestAxisVectors(U,W);
			W=Axis^U;
			auto Rim=[&](int32 I){const double T=2.*UE_DOUBLE_PI*I/Sides;return U*FMath::Cos(T)+W*FMath::Sin(T);};
			for (int32 I=0;I<Sides;++I)
			{
				const V L=Rim(I),M=Rim(I+1);
				Face(A+L*R,A+M*R,B+M*Tip,B+L*Tip,Tint);
				Face(A,A+M*R,A+L*R,A+L*R,Tint*.7f);
				if (Tip>0.) Face(B,B+L*Tip,B+M*Tip,B+M*Tip,Tint*1.12f);
			}
		}
		void Oval(V P,V R,C Tint)
		{
			auto At=[&](int32 I,int32 J)
			{
				const double A=I*UE_DOUBLE_PI/6.,B=J*UE_DOUBLE_PI/6.;
				return P+R*V(FMath::Cos(A)*FMath::Cos(B),FMath::Sin(A)*FMath::Cos(B),FMath::Sin(B));
			};
			for (int32 I=0;I<12;++I) for (int32 J=-3;J<3;++J)
			{
				const V A=At(I,J),B=At(I+1,J),D=At(I+1,J+1),E=At(I,J+1);
				if (J==-3) Face(A,D,E,E,Tint);
				else Face(A,B,D,J==2 ? D:E,Tint);
			}
		}
	};
}
