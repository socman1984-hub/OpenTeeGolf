// AOTGRound's scene (see OTGRoundParts.h), continued: the ground mist. One Mistwright fog volume (the
// Mistwright plugin) over the hole being played: a thin layer lying on the ground - in the dips, over
// the fairway - that the far haze (the level's height fog, OTGSky.cpp) can't give. It isn't there on
// a clear, breezy afternoon: it comes with the morning (thick at dawn, burnt off by mid-morning), a
// little at dusk, more in still, humid air, in fog (thicker and taller) and in rain (a low wet haze),
// and the wind tears it up and carries it.
//
// The ground it lies on is the course's own (the physics' heights: the course has no collision for
// Mistwright's trace scan), laid once for each hole; no terrain shadows (gentle ground, and they'd be
// rebuilt on the game thread as the sun moves). Hidden when there's none - it costs nothing then.
//
// OTG.Mist.Amount scales it (0: none, for comparing looks and frame times); OTG.Mist.Quality is the
// march's steps (0 low, 1 medium, 2 high).

#include "Round/OTGRound.h"

#include "App/OTGPrefs.h"
#include "Course/OTGCourseData.h"
#include "World/OTGRuntimeCourse.h"
#include "World/OTGScenery.h"
#include "Physics/OTGBallPhysics.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "MistwrightSubsystem.h"
#include "MistwrightTypes.h"
#include "MistwrightVolume.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGMist, Log, All);

static TAutoConsoleVariable<float> CVarMistAmount(TEXT("OTG.Mist.Amount"), 1.f, TEXT("The ground mist at dawn, dusk, in fog and rain (x; 0: none)"));
static TAutoConsoleVariable<float> CVarDew(TEXT("OTG.Look.Dew"), 1.f, TEXT("Morning dew on grass (0 off, 1 normal)"));
static TAutoConsoleVariable<int32> CVarMistQuality(TEXT("OTG.Mist.Quality"), 1, TEXT("The ground mist's steps: 0 low (8), 1 medium (14), 2 high (24)"));

namespace
{
	constexpr int32 MistGrid = 96;          // (the ground under it: 96 x 96 heights)
	constexpr double MistTopCm = 900.0;     // (room above the highest ground for the tallest layer)
	constexpr double MistPastCm = 9000.0;   // (past the tee and the green)
	constexpr double MistSideCm = 12000.0;  // (either side of the line from tee to green)
}

void FOTGRoundScene::ApplyMist()
{
	UWorld* W = Round->GetWorld();
	if (!W || !Round->Data || !Round->Data->Holes.IsValidIndex(Round->HoleIndex)) return;
	const FOTGWeather& Wx = Round->Weather;

	// ---- how much: the hour's (dawn, dusk), the fog's and the rain's
	const double Hour = Round->SunHour >= 0 ? Round->SunHour : 15.0;   // ("sun behind you": an afternoon)
	const double Dawn = 1.0 - FMath::SmoothStep(7.0, 10.5, Hour);
	const double Dusk = 0.55 * FMath::SmoothStep(18.0, 19.75, Hour);
	double Mps = 0, FromDeg = 0;
	Round->HoleWind(Mps, FromDeg);
	const double Still = 1.0 - FMath::SmoothStep(2.5, 8.0, Mps);       // (wind tears it up)
	const double Damp = FMath::Lerp(0.45, 1.0, FMath::Clamp((Wx.Humidity - 0.4) / 0.45, 0.0, 1.0));
	const double Clear = 1.0 - 0.5 * FMath::SmoothStep(0.5, 1.0, Wx.Cloud);   // (it forms under a clear night sky)
	float SiteMoisture=1.f;
	for (TActorIterator<AOTGRuntimeCourse> It(W); It; ++It)
		if (const auto* Site=FOTGScenery::For(*It)) { SiteMoisture=Site->Profile().Mist; break; }
	const double TimeMist = FMath::Min(1.,FMath::Max(Dawn, Dusk) * Still * Damp * Clear * SiteMoisture);
	const double FogMist = FMath::Clamp(Wx.Fog, 0.0, 1.0) * FMath::Lerp(1.0, 0.6, 1.0 - Still);
	const double RainMist = 0.6 * FMath::Clamp(Wx.RainMist() / 0.4, 0.0, 1.0);
	// (none in the Simple (cartoon) quality: otg::prefs::Cartoon)
	// Condensation survives longer in humid, still air. Evaluate even
	// when the player turns ground mist off.
	double Elev = 45., Azimuth = 0.;
	if (Dawn > 0.) Round->SunAt(Hour, Elev, Azimuth);
	const double SunDrying = FMath::SmoothStep(16., 48., Elev);
	const double Liquid = FMath::SmoothStep(-2., 3., Wx.TempC);
	const double Dew = SiteMoisture * Dawn * (.25 + .75*Still) * (.34 + .66*Damp) * Liquid * (1. - .78*SunDrying);
	Round->RainFx.Dew = otg::prefs::Cartoon() ? 0.f : FMath::Clamp(float(Dew)*CVarDew.GetValueOnGameThread(), 0.f, 1.f);

	const double Amount = otg::prefs::Cartoon() ? 0.0 : (1.0 - (1.0 - TimeMist) * (1.0 - FogMist) * (1.0 - RainMist)) * FMath::Max(0.f, CVarMistAmount.GetValueOnGameThread());

	AMistwrightVolume* V = MistVol.Get();
	if (Amount < 0.01)
	{
		if (V && !V->IsHidden()) V->SetActorHiddenInGame(true);
		return;
	}

	// ---- the volume, spawned the first time it's wanted
	if (!V)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.bDeferConstruction = true;
		V = W->SpawnActor<AMistwrightVolume>(AMistwrightVolume::StaticClass(), FTransform::Identity, SP);
		if (!V)
		{
			UE_LOG(LogOTGMist, Warning, TEXT("Mist: the Mistwright volume couldn't be spawned"));
			return;
		}
		V->Mode = EMistwrightMode::Marched;   // (no Volumetric Fog needed: the level's height fog has it off)
		V->bTerrainShadows = false;           // (no scan as it begins: the ground's laid below)
		V->bAutoGatherLights = false;
		V->bHugGround = false;
		if (const UMistwrightPreset* P = LoadObject<UMistwrightPreset>(nullptr, TEXT("/Mistwright/Presets/MW_Preset_GroundMist.MW_Preset_GroundMist")))
			V->Look = P->Look;
		else
			UE_LOG(LogOTGMist, Warning, TEXT("Mist: no Ground Mist preset - the plugin's own look"));
		V->FinishSpawning(FTransform::Identity);
		MistVol = V;
		MistHole = -1;
	}

	// ---- the ground under it: from tee to green and past both, for this hole
	const bool bPool = Dawn > .01 && FMath::Max(FogMist, RainMist) < .18;
	if (MistHole != Round->HoleIndex || MistData != Round->Data.Get() || bMistPools != bPool)
	{
		const FOTGHole& H = Round->Hole();
		const FVector T = Round->World(Round->TeeOf(H, Round->TeeName));
		const FVector G = Round->World(Round->OnGround(H.GreenCenter.X, H.GreenCenter.Z));
		FVector Ax = (G - T).GetSafeNormal2D();
		if (Ax.IsNearlyZero()) Ax = FVector::ForwardVector;
		const FRotator Rot = Ax.Rotation();
		const FVector Ay = FRotationMatrix(Rot).GetUnitAxis(EAxis::Y);
		const double HalfX = FVector::Dist2D(T, G) * 0.5 + MistPastCm, HalfY = MistSideCm;
		const FVector Mid = (T + G) * 0.5;
		TArray<double> Gz;
		Gz.SetNumUninitialized(MistGrid * MistGrid);
		TBitArray<> Water(false, Gz.Num());
		AOTGRuntimeCourse* Course = nullptr;
		for (TActorIterator<AOTGRuntimeCourse> It(W); It; ++It) { Course = *It; break; }
		double Lo = TNumericLimits<double>::Max(), Hi = TNumericLimits<double>::Lowest();
		for (int32 Y = 0; Y < MistGrid; ++Y)
			for (int32 X = 0; X < MistGrid; ++X)
			{
				// (texel centres, as Mistwright's own scan has them; rows along the box's Y)
				const double U = (X + 0.5) / MistGrid * 2.0 - 1.0, Vv = (Y + 0.5) / MistGrid * 2.0 - 1.0;
				const FVector P = Mid + Ax * (U * HalfX) + Ay * (Vv * HalfY);
				const FVector C = Round->Data->WorldToCourse(P);
				double Z = Round->World(Round->OnGround(C.X, C.Z)).Z;
				// Anchor to the water surface instead of the bottom of the pond.
				if (Course && otg::Surface(Round->Data->SurfaceCodeAt(C.X,C.Z)) == otg::Surface::Water)
				{
					const double Surface = Course->OpenWaterAt(P);
					if (Surface > -1e9)
					{
						Z = Surface;
						Water[Y * MistGrid + X] = true;
					}
				}
				Gz[Y * MistGrid + X] = Z;
				Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z);
			}
		const double Floor = Lo - 380.0, Top = Hi + MistTopCm;
		TArray<float> Heights;
		Heights.SetNumUninitialized(Gz.Num());
		// Mistwright has one thickness per volume. Bury part of the layer
		// on exposed ground. Compare to the terrain about 25 m away to
		// find local bowls even on holes with a large overall slope.
		const int32 Rx = FMath::Clamp(FMath::RoundToInt(1250.*MistGrid/HalfX), 2, 16);
		const int32 Ry = FMath::Clamp(FMath::RoundToInt(1250.*MistGrid/HalfY), 2, 16);
		for (int32 I = 0; I < Gz.Num(); ++I)
		{
			double Base = Gz[I];
			if (bPool && !Water[I])
			{
				auto Sample = [&](int32 X, int32 Y)
				{
					return FMath::Clamp(I/MistGrid+Y,0,MistGrid-1)*MistGrid + FMath::Clamp(I%MistGrid+X,0,MistGrid-1);
				};
				double Rim = 0., Moisture = 0.;
				for (int32 J=-1; J<=1; ++J)
					for (int32 K=-1; K<=1; ++K)
					{
						if (!K && !J) continue;
						Rim += Gz[Sample(K*Rx,J*Ry)];
						if (Water[Sample(K,J)]) Moisture += .24;
					}
				const double Basin = FMath::SmoothStep(-55., 175., Rim*.125 - Base);
				Base -= 225. * (1. - Basin) * (1. - FMath::Min(Moisture, 1.));
			}
			Heights[I] = float((Base - Floor) / (Top - Floor));
		}
		bMistPools = bPool;
		V->SetActorLocationAndRotation(FVector(Mid.X, Mid.Y, (Floor + Top) * 0.5), Rot);
		V->Extent = FVector(HalfX, HalfY, (Top - Floor) * 0.5);
		V->bHugGround = true;   // (before the heights: they make its ground texture only when it hugs)
		V->SetGroundHeights(Heights, MistGrid);
		MistHole = Round->HoleIndex;
		MistData = Round->Data.Get();
		UE_LOG(LogOTGMist, Display, TEXT("Mist: hole %d, %.0f x %.0f m, ground %.1f to %.1f m, %d water samples, dew %.2f"), MistHole + 1, HalfX / 50.0, HalfY / 50.0, Lo / 100.0, Hi / 100.0, Water.CountSetBits(), Round->RainFx.Dew);
	}

	// ---- its look: dawn's a thin dense sheet the camera looks over; fog a taller, thinner layer the
	// camera stands in (the far end stays the height fog's, so a hole still reads end to end)
	const float Fg = float(FMath::Clamp(FMath::Max(FogMist, RainMist), 0.0, 1.0));
	const int32 Q = FMath::Clamp(CVarMistQuality.GetValueOnGameThread(), 0, 2);
	FMistwrightLook L = V->Look;
	L.Density = FMath::Lerp(bPool ? .023f : .032f, .012f, Fg);
	L.Color = FMath::Lerp(FLinearColor(0.95f, 0.96f, 1.f), FLinearColor(0.82f, 0.85f, 0.9f), float(FMath::Clamp(RainMist / 0.6, 0.0, 1.0)));
	L.HeightFade = FMath::Lerp(0.55f, 0.75f, Fg);
	L.Patchiness = FMath::Lerp(0.65f, 0.4f, Fg);
	L.EdgeSoftness = 0.35f;
	L.Roundness = 0.6f;
	L.NoiseScale = 3500.f;
	L.WindInfluence = 1.f;
	L.SunScatter = 0.3f;   // (the preset's glow into the sun outlined a green's edge in a bright rim)
	const float Layer = FMath::Lerp(bPool ? 230.f : 170.f, 380.f, Fg);
	const bool bChanged = !FMath::IsNearlyEqual(V->LayerHeight, Layer, 5.f) || !FMath::IsNearlyEqual(V->Look.Density, L.Density, 0.002f)
		|| !FMath::IsNearlyEqual(V->Look.HeightFade, L.HeightFade, 0.01f) || !V->Look.Color.Equals(L.Color, 0.01f) || uint8(V->Quality) != Q;
	if (bChanged)
	{
		V->LayerHeight = Layer;
		V->Quality = EMistwrightQuality(Q);
		V->SetLook(L);
	}
	if (V->IsHidden()) V->SetActorHiddenInGame(false);

	// ---- how much of it, and the wind carrying it (slower near the ground)
	if (UMistwrightSubsystem* S = UMistwrightSubsystem::Get(W))
	{
		// (its own amount, not the subsystem's: that multiplies every Mistwright fog - the driving
		// range's cloud banks round its mountains too, OTGCourseMountains.cpp)
		V->SetDensityMultiplier(float(FMath::Min(Amount, 1.0)));
		const double F = FMath::DegreesToRadians(FromDeg);   // (where it blows from; to, in the level: X east, Y south)
		S->SetWind(FVector(-FMath::Sin(F), FMath::Cos(F), 0.0), float(FMath::Clamp(Mps * 0.5, 0.3, 6.0)));
	}
}
