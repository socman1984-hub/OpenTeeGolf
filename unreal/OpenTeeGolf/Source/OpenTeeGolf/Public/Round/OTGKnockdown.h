// Knock-down (FOTGTargetGame "knock", OTGRange.h): a structure of blocks stood on a target green of
// the driving range for the ball to knock over.
//
// The blocks are real physics bodies (Unreal's), asleep until the ball hits one. The ball's own flight
// (otg physics, worked out before it flies) meets them as solids: each block a prism on its footprint,
// handed to the round's collider before every shot (Solids), so a ball that hits the structure bounces
// off it. As the ball flies, FlyBy finds the block its path goes into and gives that block the ball's
// push (at the point hit, the faster the ball the harder), and the physics topples the rest. A block
// is down once it has fallen, tipped or been pushed off its place (Down).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include <vector>
#include "OTGKnockdown.generated.h"

class UOTGCourseData;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
namespace otg { struct Solid; }

UCLASS()
class OPENTEEGOLF_API AOTGKnockdown : public AActor
{
	GENERATED_BODY()

public:
	AOTGKnockdown();
	// The kinds of structure ("tower", "wall", "pyramid", "castle", "city"), and one at random
	static const TArray<FString>& Kinds();
	static FString KindName(const FString& Kind);
	// A new structure (the last cleared away): Kind at X, Z (course metres), its face to (FaceX, FaceZ),
	// its blocks Scale times their size (bigger further off, as the shots spread more)
	void Build(const UOTGCourseData* D, const FString& Kind, double X, double Z, double FaceX, double FaceZ, double Scale = 1);
	void Clear();
	// The blocks as the ball's collider has them: a prism on each one's footprint as it is now
	void Solids(std::vector<otg::Solid>& Out) const;
	// The ball moving from A to B (course metres) at Vel (metres a second): the first block it goes into
	// gets its push - true, and where (course metres), if one did
	bool FlyBy(const FVector& A, const FVector& B, const FVector& Vel, FVector* Hit = nullptr);
	void NewShot() { HitThisShot.Reset(); }
	int32 Num() const { return Blocks.Num(); }
	int32 Down();
	// (still moving: the blocks not yet settled)
	bool Moving() const;
	FString Kind;
	// (where the flight camera watches it from once it's chasing the ball: in front, off to the side, up a little - level cm)
	FVector ViewFrom = FVector::ZeroVector;

private:
	struct FBlock { TObjectPtr<UStaticMeshComponent> C; FVector Size; FTransform Start; bool bDown = false; };
	TArray<FBlock> Blocks;
	TSet<int32> HitThisShot;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;   // (kept from the garbage collector)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Floor;
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMat;
	UPROPERTY() TObjectPtr<const UOTGCourseData> Data;
	bool IsDown(const FBlock& B) const;
};
