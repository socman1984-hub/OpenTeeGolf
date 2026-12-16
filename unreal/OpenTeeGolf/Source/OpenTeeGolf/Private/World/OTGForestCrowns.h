#pragma once

#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

namespace otg::crowns
{
	// A 15 m reference tree. Each profile shares a mesh across the course.
	// The two closest levels use separate boughs, then a ragged envelope
	// takes over as the gaps between branches become smaller than a pixel.
	enum class EProfile { Spruce, Pine, Broad };
	inline UStaticMesh* Build(UObject* Owner, UMaterialInterface* Material, EProfile Profile)
	{
		const bool Broad = Profile == EProfile::Broad, Pine = Profile == EProfile::Pine;
		const float Width = Broad ? .245f : Pine ? .165f : .145f;
		const float Base = Broad ? .31f : Pine ? .26f : .09f;
		FMeshDescription Levels[4];
		TArray<const FMeshDescription*> Descriptions;
		for (int32 L = 0; L < 4; ++L)
		{
			FMeshDescription& MD = Levels[L];
			Descriptions.Add(&MD);
			FStaticMeshAttributes Attributes(MD);
			Attributes.Register();
			auto Pos = Attributes.GetVertexPositions();
			auto Normal = Attributes.GetVertexInstanceNormals();
			auto Tangent = Attributes.GetVertexInstanceTangents();
			auto Sign = Attributes.GetVertexInstanceBinormalSigns();
			auto UV = Attributes.GetVertexInstanceUVs();
			UV.SetNumChannels(2);
			const FPolygonGroupID Group = MD.CreatePolygonGroup();
			Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Foliage");
			auto Vertex = [&](FVector3f P,FVector3f N,float Edge)
			{
				const FVertexID V = MD.CreateVertex();
				P.X+=.02f*P.Z*P.Z;
				Pos[V] = P*1500.f;
				const FVertexInstanceID I = MD.CreateVertexInstance(V);
				Normal[I] = N.GetSafeNormal();
				Tangent[I] = (FVector3f(1,0,0)-Normal[I]*Normal[I].X).GetSafeNormal(1.e-6f,FVector3f(0,1,0));
				Sign[I] = 1.f;
				UV.Set(I,0,FVector2f(2*P.X+P.Y,P.Z));
				UV.Set(I,1,FVector2f(Edge<0 ? -1.f : float(Profile),FMath::Max(Edge,0.f)));
				return I;
			};
			auto Axis = [](float Angle) { return FVector3f(FMath::Cos(Angle),FMath::Sin(Angle),0); };
			const FVector3f Z(0,0,1);
			FRandomStream Seed(26437+int32(Profile));
			if (L<3)
			{
				const int32 Sides=L==0 ? 6 : 3;
				for (int32 K=0; K<Sides; ++K)
				{
					const FVector3f X=Axis(UE_TWO_PI*K/Sides),Y=Axis(UE_TWO_PI*(K+1)/Sides);
					const auto A=Vertex(X*.012f-Z*.05f,X,-1);
					const auto B=Vertex(Y*.012f-Z*.05f,Y,-1);
					const auto C=Vertex(X*.003f+Z*.92f,X,-1);
					const auto D=Vertex(Y*.003f+Z*.92f,Y,-1);
					MD.CreateTriangle(Group,{A,C,B});
					MD.CreateTriangle(Group,{B,C,D});
				}
			}
			if (L<2)
			{
				// Spiral placement breaks up horizontal tiers. A folded fan
				// catches light from above and remains visible from the side.
				const int32 Count=L==0 ? (Broad ? 74 : 126) : (Broad ? 22 : 36);
				const int32 Sides=L==0 ? 8 : 5;
				for (int32 K=0; K<Count; ++K)
				{
					const float T=(K+.5f)/Count;
					const FVector3f X=Axis(K*2.39996f+Seed.FRandRange(-.32f,.32f)),Y(-X.Y,X.X,0);
					const float H=FMath::Lerp(Base,.985f,T);
					const float R=Width*Seed.FRandRange(.65f,1.18f)*(Broad ?
						FMath::Sqrt(1.f-FMath::Square(2*T-1)) : 1.f-.91f*T);
					const float Thick=(L==0 ? .39f : .63f)*R+.014f;
					const FVector3f Start=Z*H;
					const FVector3f End=Start+X*R+Z*(R*Seed.FRandRange(-.48f,.18f));
					const FVector3f Mid=FMath::Lerp(Start,End,Broad ? .72f : .56f);
					const auto Root=Vertex(Start,X+Z*.45f,.1f);
					const auto Tip=Vertex(End,X+Z*.82f,1.f);
					FVertexInstanceID Ring[8];
					for (int32 J=0; J<Sides; ++J)
					{
						const FVector3f D=Axis(UE_TWO_PI*J/Sides);
						const FVector3f P=Mid+(Y*D.X+Z*D.Y*(Broad ? .89f : .54f))*Thick*Seed.FRandRange(.58f,1.34f);
						Ring[J]=Vertex(P,X+Z*(.54f+.45f*D.Y)+Y*D.X,.82f);
					}
					for (int32 J=0; J<Sides; ++J)
					{
						const auto A=Ring[J],B=Ring[(J+1)%Sides];
						MD.CreateTriangle(Group,{Root,A,B});
						MD.CreateTriangle(Group,{Tip,B,A});
					}
				}
				continue;
			}
			const int32 Sides=L==2 ? 9 : 5;
			auto PreviousTip=Vertex(Z*(L==2 ? Base : -.025f),Z,0);
			TArray<FVertexInstanceID> Previous;
			auto Ring = [&](float H,float R)
			{
				TArray<FVertexInstanceID> Row;
				for (int32 K=0; K<Sides; ++K)
				{
					const FVector3f X=Axis(UE_TWO_PI*K/Sides+.83f*H);
					const float Branch=Seed.FRandRange(.68f,1.19f);
					Row.Add(Vertex(X*(R*Width*Branch)+Z*(H+Seed.FRandRange(-.055f,.055f)),X+Z*.72f,Branch));
				}
				for (int32 K=0; K<Sides; ++K)
				{
					const int32 J=(K+1)%Sides;
					if (Previous.Num())
					{
						MD.CreateTriangle(Group,{Previous[K],Row[K],Previous[J]});
						MD.CreateTriangle(Group,{Previous[J],Row[K],Row[J]});
					}
					else MD.CreateTriangle(Group,{PreviousTip,Row[K],Row[J]});
				}
				Previous=MoveTemp(Row);
			};
			Ring(Base+.1f,Broad ? .81f : 1.f);
			if (L==2) Ring(.63f,Broad ? 1.f : .57f);
			if (Broad) Ring(.84f,.72f);
			const auto Tip=Vertex(Z,Z,.55f);
			for (int32 K=0; K<Sides; ++K)
				MD.CreateTriangle(Group,{Previous[K],Tip,Previous[(K+1)%Sides]});
		}
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Owner);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material,TEXT("Foliage")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		if (!Mesh->BuildFromMeshDescriptions(Descriptions,Params)) return nullptr;
		if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
		{
			Data->ScreenSize[0].Default = 1.f;
			Data->ScreenSize[1].Default = .066f;
			Data->ScreenSize[2].Default = .026f;
			Data->ScreenSize[3].Default = .010f;
		}
		return Mesh;
	}
}
