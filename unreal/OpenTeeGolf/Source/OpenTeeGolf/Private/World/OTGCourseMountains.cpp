// The mountains on the horizon, past the land round the course (OTGCourseFarLand.cpp): a ring of the
// Farcrest plugin's eroded mountains (AFarcrestBackdrop), its rows a few km apart, every course its own
// skyline (the seed from its name).
//
//  - With the real land round it (farland.json, 80 km across): the ring stands just past its corners,
//    58 km and more out, where that land ends - so no mountain stands in its sea or on its own hills.
//    Its rim's line of hills hides their feet; they rise over it.
//  - With the made-up hills (12 km out): just past their line of hills.
//  - Which mountains, from the land round the course and how far north or south it is: in mountain
//    country (the real land 1200 m and more over the course, 40 degrees and more from the equator)
//    Alpine peaks in both rows; in hill country (500 m and more) wooded ranges with snowy peaks behind;
//    flat country, green hills with wooded ranges behind them.
//  - Their size: as a real range so far off, a degree or two over the horizon - not over the real
//    hills nearer the course (a ring of 5 km peaks over Monterey Bay looked like a painted backdrop).
//
// What they cost: they're Nanite meshes, one instanced component per mesh (a ring is 20 to 40 of them
// from at most 11 meshes); no shadows (50 km out, past the shadow maps' reach, they'd only draw into
// them), no ray tracing, no distance fields, no collision. Off: otg.FarMountains 0.

#include "World/OTGRuntimeCourse.h"

#include "Course/OTGCourseData.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "FarcrestBackdrop.h"
#include "FarcrestTypes.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Crc.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGMountains, Log, All);

static TAutoConsoleVariable<int32> CVarFarMountains(TEXT("otg.FarMountains"), 1,
	TEXT("The Farcrest mountains on the horizon, past the land round the course: 1 on, 0 off (read when a course is built)"));

namespace
{
	UFarcrestMountainSet* MountainSet(const TCHAR* Name)
	{
		// (cooked: DefaultGame.ini's MapsToCook names these sets - they bring their meshes, materials and textures)
		return LoadObject<UFarcrestMountainSet>(nullptr, *FString::Printf(TEXT("/Farcrest/Sets/%s.%s"), Name, Name));
	}
}

void FOTGCourseFarLand::BuildMountains(const FVector2D& CentreM, double RingM, double BaseM, double ReliefM)
{
	if (Mountains.IsValid()) { Mountains->Destroy(); Mountains = nullptr; }
	if (CVarFarMountains.GetValueOnGameThread() == 0 || !Course || !Course->GetWorld() || !Course->Data) return;
	const bool bAlpine = ReliefM > 1200 && FMath::Abs(Course->Data->Latitude) >= 40;
	const bool bHilly = !bAlpine && ReliefM > 500;
	const TCHAR* NearName = bAlpine ? TEXT("DA_FC_Alpine") : bHilly ? TEXT("DA_FC_Forest") : TEXT("DA_FC_Hills");
	const TCHAR* FarName = bAlpine || bHilly ? TEXT("DA_FC_Alpine") : TEXT("DA_FC_Forest");
	UFarcrestMountainSet* Near = MountainSet(NearName);
	UFarcrestMountainSet* Far = MountainSet(FarName);
	if (!Near)
	{
		UE_LOG(LogOTGMountains, Warning, TEXT("Mountains: no Farcrest mountain sets - none on the horizon"));
		return;
	}
	// (the export's frame - metres, x east, y up, z south - in the level's: cm, X east, Y south, Z up)
	const FVector At = Course->Data->LevelOrigin + FVector(CentreM.X * 100.0, CentreM.Y * 100.0, BaseM * 100.0);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	AFarcrestBackdrop* B = Course->GetWorld()->SpawnActor<AFarcrestBackdrop>(AFarcrestBackdrop::StaticClass(), FTransform(At), SP);
	if (!B) return;
	B->MountainSet = Near;
	B->FarRowSet = Far;
	B->Seed = int32(FCrc::StrCrc32(*Course->Data->CourseName) % 999983u) + 1;
	B->Radius = float(RingM * 100.0);
	B->Rows = 2;
	// (the far land's ring is a long way out: the rows further apart, the mountains a little bigger, so
	// the far row stands a couple of degrees over the horizon - as a range 2 to 3 km high does from 70 km)
	const bool bFarOut = RingM > 30000;
	B->RowSpacing = bFarOut ? 1100000.f : 650000.f;
	B->Density = 1.1f;
	B->RadiusJitter = 0.35f;
	B->ScaleRange = bFarOut ? FVector2D(1.0, 1.25) : FVector2D(0.85, 1.15);
	B->HeightScaleRange = FVector2D(1.05, 1.3);
	B->FarRowScale = 1.25f;
	B->bCastShadows = false;
	B->Regenerate();
	TArray<UInstancedStaticMeshComponent*> Comps;
	B->GetComponents(Comps);
	for (UInstancedStaticMeshComponent* C : Comps)
	{
		C->SetVisibleInRayTracing(false);
		C->bUseAsOccluder = false;
	}
	Mountains = B;
	UE_LOG(LogOTGMountains, Display, TEXT("Mountains: %d Farcrest mountains (%d meshes) %d km out, %s in front, the land round it %.0f m over the course"),
		B->GetMountainCount(), B->GetUniqueMeshCount(), FMath::RoundToInt(RingM / 1000), NearName, ReliefM);
}
