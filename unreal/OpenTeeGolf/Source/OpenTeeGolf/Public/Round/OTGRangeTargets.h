// Targets the ball meets in its flight, for the driving range's games (FOTGTargetGame, OTGRange.h):
//
// - balloons ("balloons"): bobbing in the air down the range, popped by a ball flying through one;
//   further and higher are worth more, gold ones double. A popped one comes back somewhere else.
// - hoops ("hoops"): rings standing in the air, facing the tee, scored for a ball through one - the
//   smaller and further, the more. They stay all game, lit up gold when the ball's been through.
// - boats ("boats"): sailing to and fro across a pond laid on the range, sunk by a ball that hits one -
//   the small ones worth most. A ball that comes down in the pond splashes in and is gone. A sunk one
//   comes back for the next shot.
//
// The balloons and hoops are drawn from the engine's basic shapes, the boats and the pond's edge made
// here (OTGPropMesh.h); none of them changes the ball's flight (otg physics, worked
// out before it flies): FlyBy, called each frame of the flight with where the ball's gone since the
// last, finds what it's met. Positions are course metres.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OTGRangeTargets.generated.h"

class UOTGCourseData;
class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS()
class OPENTEEGOLF_API AOTGRangeTargets : public AActor
{
	GENERATED_BODY()

public:
	AOTGRangeTargets();
	virtual void Tick(float Dt) override;
	virtual void Destroyed() override;   // (the pond's water, an actor of its own, goes with it)
	// The targets for the game Kind ("balloons", "hoops", "boats"), down the range from the tee
	void Build(const UOTGCourseData* D, const FString& Kind, double TeeX, double TeeZ);
	void Clear();
	// What the ball met going from A to B (course metres) this frame: each thing hit - its points and
	// what to say - and whether it went into the pond (then the ball's to be hidden)
	struct FHit { int32 Index = -1, Points = 0; FString Say; FVector At = FVector::ZeroVector; };
	TArray<FHit> FlyBy(const FVector& A, const FVector& B);
	bool bSplashed = false;
	double NearestMiss = 1e9;   // (this shot: how near it came to a balloon it didn't pop, metres - in the log)
	FVector NearestOff = FVector::ZeroVector;
	// Before a shot: what was popped or sunk comes back, the hoops' lights go out
	void NewShot();
	// (for aiming a test shot: a target not met yet, course metres on the ground - false if none)
	bool PickAim(FVector2D& Out) const;
	// (for the yardage over each: every one still to be hit - where it is over the ground and the top of it, course
	// metres, how high its middle is off the ground, 0 a boat, and its points)
	struct FSpot { FVector2D At = FVector2D::ZeroVector; FVector Top = FVector::ZeroVector; double UpM = 0; int32 Points = 0; double DistM = -1; };   // (DistM: how far off it counts as - a green's own yardage; -1, measured)
	TArray<FSpot> Spots() const;
	FString Kind;
	int32 Num() const { return Items.Num(); }
	double PondY() const { return WaterY; }   // (the pond's water's height, course metres)

private:
	struct FItem
	{
		FVector Home = FVector::ZeroVector;   // (balloon: where it bobs round; hoop: its middle; boat: the middle of its line across the pond)
		double R = 1;                         // (balloon's radius, hoop's inside radius, boat's length)
		int32 Points = 10;
		bool bGold = false, bGone = false, bHitThisShot = false;
		double Phase = 0, Speed = 0, T = 0;   // (bob or sail; boat: where along its line - metres - and how long since sunk)
		double SinkT = -1;
		FLinearColor Colour = FLinearColor::White;
		FVector Now = FVector::ZeroVector;    // (where it is this frame, course metres)
		double Dir = 1;                       // (boat: which way it's sailing)
		int32 Size = 0;                       // (boat: 0 a dinghy, 1 a sloop, 2 a cruiser - OTGRangeTargets.cpp MakeBoat)
		TArray<TObjectPtr<UStaticMeshComponent>> Parts;
		TObjectPtr<UInstancedStaticMeshComponent> Ring;
		TObjectPtr<UMaterialInstanceDynamic> Mat;
	};
	TArray<FItem> Items;
	FRandomStream Rng;
	double TeeX = 0, TeeZ = 0, Clock = 0;
	// (the pond: an ellipse - middle, half sizes across and down the range - and its water's height)
	FVector2D PondC = FVector2D::ZeroVector, PondR = FVector2D::ZeroVector;
	double WaterY = 0;
	UPROPERTY() TObjectPtr<const UOTGCourseData> Data;
	UPROPERTY() TArray<TObjectPtr<UActorComponent>> Comps;   // (kept from the garbage collector)
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMat;
	UStaticMeshComponent* Part(UStaticMesh* Mesh, const FLinearColor& Colour, TObjectPtr<UMaterialInstanceDynamic>* OutMat = nullptr);
	UStaticMeshComponent* MeshPart(UStaticMesh* Mesh, UMaterialInterface* Mat);   // (a mesh made here, with its own material)
	void BuildPond(double Lo, double Hi);   // (the pond as the course's ponds are: Tidewright's water, a dark bed, a stone edge)
	UPROPERTY() TObjectPtr<AActor> PondWater;
	void Place(int32 i);
	void Respawn(int32 i);
	FVector W(const FVector& C) const;   // (course metres to the level)
	bool InPond(double X, double Z) const;
};
