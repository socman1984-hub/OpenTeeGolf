// Shared runtime scenery. Horizontal coordinates are export metres (east, south).
#pragma once
#include "CoreMinimal.h"
#include "World/OTGRegionalEnvironment.h"

class AOTGRuntimeCourse;
class AOTGRound;
class UStaticMeshComponent;
class UStaticMesh;
namespace otg { struct FPicture; struct FGlbMesh; }

struct FOTGScenery
{
	using V2=FVector2D;
	explicit FOTGScenery(AOTGRuntimeCourse& In) : Course(In) {}
	static TSharedPtr<FOTGScenery> Survey(AOTGRuntimeCourse& Course,const otg::FPicture& Photo);
	void Build();
	void Replant();
	void Tick(float Dt);
	bool IsDry() const { return Region == ERegion::Dry; }
	bool IsLinks() const { return Region == ERegion::Links; }
	bool IsAlpine() const { return Region == ERegion::Alpine; }
	bool IsWarm() const { return Region == ERegion::Warm; }
	bool IsPacific() const { return Region == ERegion::Pacific; }
	const otg::region::FProfile& Profile() const { return otg::region::Profile(Region); }

private:
	AOTGRuntimeCourse& Course;
	using ERegion=otg::region::ERegion;
	ERegion Region=ERegion::Temperate;
	int32 Seed=0;
	double Land=0.;
	// A coarse CPU map, just for siting understory after the photo is released.
	int32 Grid=0;
	TArray<uint8> Vegetation;
	TMultiMap<FIntPoint,V2> Trunks;
	TArray<TPair<V2,double>> Fixtures;
	TArray<TWeakObjectPtr<UActorComponent>> Plants;
	static FIntPoint Cell(V2 P) { return {FMath::FloorToInt32(P.X/6.),FMath::FloorToInt32(P.Y/6.)}; }
	bool NearTree(V2 P,double Radius) const;
	bool Free(V2 P,double Radius,bool Forest=false) const;
	double Mask(const TCHAR* Name,V2 P) const;
	double Height(V2 P) const;
	FVector Ground(V2 P) const;
	void Amenities();
	void Forest();
	void Wildlife();
	UStaticMeshComponent* Model(const otg::FGlbMesh& G);
	void Plant(UStaticMesh* Mesh,const TArray<FTransform>& Places,int32 Range,bool Trees=false);

	struct FBird
	{
		TWeakObjectPtr<UStaticMeshComponent> Body,Left,Right;
		FVector Centre;
		double Radius,Phase,Speed;
	};
	TArray<FBird> Birds;
	struct FHare
	{
		TWeakObjectPtr<UStaticMeshComponent> Body,Head;
	};
	TArray<FHare> Hares;
	TArray<V2> Habitats;
	TWeakObjectPtr<AOTGRound> Round;
	TMap<TWeakObjectPtr<AActor>,float> StillWater;
	double Elapsed=0.,NextWeather=0.;
	float Breeze=0.f,LastWind=-1.f,LastYaw=-900.f;
	void Weather();
	void PondWind(float Strength,float Yaw);
};
