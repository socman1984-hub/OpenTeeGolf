// Shared runtime scenery. Horizontal coordinates are export metres (east, south).
#pragma once
#include "CoreMinimal.h"
#include "World/OTGRegionalEnvironment.h"

class UMaterialInterface;

class AOTGRuntimeCourse;
class AOTGRound;
class UStaticMeshComponent;
class UStaticMesh;
namespace otg { struct V3; struct FPicture; struct FGlbMesh; }

struct FOTGScenery
{
	using V2=FVector2D;
	explicit FOTGScenery(AOTGRuntimeCourse& In) : Course(In) {}
	static TSharedPtr<FOTGScenery> Survey(AOTGRuntimeCourse& Course,const otg::FPicture& Photo);
	static UStaticMesh* TeeMarker(AOTGRuntimeCourse* Owner,FLinearColor Colour);
	void Build();
	void Replant();
	void Tick(float Dt);
	static void Roll(AOTGRuntimeCourse* Owner,AOTGRound& Player,const otg::V3& P);
	static void Shot(AOTGRuntimeCourse* Owner,AOTGRound& Player,bool Landing);
	static void Inspect(UWorld* World,const FString& Feature);
	// Months mapped to the northern growing season, zero for evergreen climates.
	int32 SeasonMonth=0;
	bool Fall() const { return SeasonMonth>=9 && SeasonMonth<=11; }
	bool IsDry() const { return Region == ERegion::Dry; }
	bool IsLinks() const { return Region == ERegion::Links; }
	bool IsAlpine() const { return Region == ERegion::Alpine; }
	bool IsWarm() const { return Region == ERegion::Warm; }
	bool IsPacific() const { return Region == ERegion::Pacific; }
	const otg::region::FProfile& Profile() const { return otg::region::Profile(Region); }
	static const FOTGScenery* For(const AOTGRuntimeCourse* Owner);
	UMaterialInterface* RegionalStone(UMaterialInterface* Base) const;
	FLinearColor GrassTint(const FString& Surface) const;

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
	bool Free(V2 P,double Radius,bool Forest=false,bool AtTrunk=false) const;
	double Mask(const TCHAR* Name,V2 P) const;
	double Height(V2 P) const;
	FVector Ground(V2 P) const;
	void Amenities();
	void Forest();
	void RegionalPlanting();
	void Wildlife();
	UStaticMeshComponent* Model(const otg::FGlbMesh& G,bool RootBark=false);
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

	// All transient components belong to the course. Never put shot wear in
	// the export or add the fragments to the ball collider.
	TArray<FLinearColor> Marks;
	V2 MarkEye=V2::ZeroVector;
	bool bRefreshMarks=false;
	void UpdateMarks(const FVector& Eye);
	int32 NextMark=0;
	void Mark(FVector P,FVector Axis,double Size,float Kind=0);
	int32 DewSlot=0;
	FVector DewStart=FVector::ZeroVector;
	bool bRolling=false;
	struct FChip
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector Origin,Velocity;
		double Life,Spin;
	};
	TArray<FChip> Chips;
	double ChipStart=-10.;
	FVector LaunchMark=FVector::ZeroVector,LandingMark=FVector::ZeroVector;
	void Scatter(FVector P,FVector Axis,double Strength,bool Sand,bool Landing,FRandomStream& R);
	void UpdateChips();
	void Activity();
	void AnimateActivity(float Dt);
	struct FDrifter
	{
		TWeakObjectPtr<UStaticMeshComponent> Body;
		FVector Centre;
		double Phase;
	};
	struct FDuck
	{
		TWeakObjectPtr<UStaticMeshComponent> Body,Left,Right;
		FVector Centre;
		double Phase;
	};
	TArray<FDuck> Ducks;
	TArray<FDrifter> Leaves;
	struct FMower
	{
		TWeakObjectPtr<UStaticMeshComponent> Body;
		V2 A,B;
		double Phase;
	};
	TArray<FMower> Mowers;
	struct FPair
	{
		int32 Hole;
		V2 A,B;
		TWeakObjectPtr<UStaticMeshComponent> Lead,Partner;
	};
	TArray<FPair> Groups;
	void BuildGroups();
	void MoveGroups(V2 Viewer);
	double NextFall=0.;
	int32 NextLeaf=0;
	FRandomStream Autumn;
};
