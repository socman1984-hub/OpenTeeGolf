// AOTGRound (see OTGRound.h), continued: the sky. One Meridian Sky actor (the MeridianSky plugin)
// draws the sun, the sky, the sky light, the clouds and the lightning, in place of the level's own
// (L_Course's template sun, atmosphere, sky light and clouds: removed when it's spawned). The round still owns the weather - FOTGWeather, live or a preset, changing as the round
// goes on, what the physics plays - and the time of day (SunHour); ApplySky turns them into the
// sky's weather and time each time either changes. Ours still: the weather's sound (UOTGWeatherSound:
// Meridian ships none - its lightning brings our thunder, OnSkyBolt), the rain (its streaks and
// splashes on hard ground), the height fog (the level's light haze: Meridian's is a dark band on a
// clear day), the ground's wetness (MPC_Weather), the trees' and flag's wind (MPC_Wind) and the
// picture's grade (LookVolume, above Meridian's own post process).
//
// The sun: where it really is at the course (Meridian's real-world simulation from its latitude and
// longitude, on midsummer's day, at local sun time), north as the course's (-Y in the level). "Sun
// behind you" (SunHour -1): the afternoon hour the sun stands OTG.Look.SunPitch high, the sky turned
// (Meridian's NorthYaw) so it shines down each hole from behind the tee, OTG.Look.SunSide to the left.
//
// -oldsky on the command line: the level's own sky as before (comparing looks and frame times).
// Ultra Dynamic Sky, when its pack is in the project, takes Meridian's place (OTGSkyUds.cpp);
// -meridian on the command line keeps Meridian.

#include "Round/OTGRound.h"
#include "Round/OTGLighting.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "App/OTGPrefs.h"
#include "MeridianAstronomy.h"
#include "MeridianSkyActor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Course/OTGCourseData.h"
#include "World/OTGRuntimeCourse.h"
#include "WeatherSound/OTGWeatherSound.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGSky, Log, All);

static TAutoConsoleVariable<float> CVarSkyFog(TEXT("OTG.Sky.Fog"), 0.4f, TEXT("Meridian's own fog, when the level has none of its own (x the level's fog as the look has it)"));
static TAutoConsoleVariable<float> CVarUdsCloudExposure(TEXT("OTG.Uds.CloudExposure"), 0.7f, TEXT("Exposure added under full cloud with Ultra Dynamic Sky (stops: the eye adapts to the pale sky and left the turf near black)"));
static TAutoConsoleVariable<float> CVarMistLight(TEXT("OTG.Weather.MistLight"), 1.f, TEXT("How bright the rain's grey mist is lit (x)"));
static TAutoConsoleVariable<float> CVarSkyBoost(TEXT("OTG.Sky.CloudBoost"), 1.5f, TEXT("The Meridian sky's sky light under full cloud (x)"));

namespace
{
	// (the Simple (cartoon) quality's picture a little brighter: its flat colours, unlit by Lumen)
	float ToonLift() { return otg::prefs::Cartoon() ? 0.6f : 0.f; }

	// (the round's look and weather settings: OTGRound.cpp's console variables)
	float Cv(const TCHAR* Name, float Default)
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetFloat() : Default;
	}

	// (the sky's components by name: Meridian keeps them to itself)
	template <typename T>
	T* Part(AActor* A, const TCHAR* Name)
	{
		TInlineComponentArray<T*> All(A);
		for (T* C : All) if (C->GetFName() == Name) return C;
		return nullptr;
	}
}

bool FOTGRoundScene::EnsureSky()
{
	if (Sky || Uds) return true;
	if (bSkyTried) return false;
	bSkyTried = true;
	if (FParse::Param(FCommandLine::Get(), TEXT("oldsky")))
	{
		UE_LOG(LogOTGSky, Display, TEXT("Sky: the level's own (-oldsky)"));
		return false;
	}
	UWorld* W = Round->GetWorld();
	if (!W) return false;
	// (the level's: its strengths kept - the look multiplies them, as it did - and its shadows' and
	// sky capture's settings, so the new sky costs what it did; then it goes)
	bool bDfShadows = false, bRealTime = true;
	float ShadowDist = -1, DfDist = -1;
	int32 Cascades = -1;
	for (TActorIterator<ADirectionalLight> It(W); It; ++It)
	{
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
			if (OrigSun < 0)
			{
				OrigSun = L->Intensity; OrigSunRot = It->GetActorRotation(); OrigSunColour = L->GetLightColor();
				bDfShadows = L->bUseRayTracedDistanceFieldShadows;
				ShadowDist = L->DynamicShadowDistanceMovableLight;
				DfDist = L->DistanceFieldShadowDistance;
				Cascades = L->DynamicShadowCascades;
			}
		It->Destroy();
	}
	for (TActorIterator<ASkyLight> It(W); It; ++It)
	{
		if (USkyLightComponent* SL = It->GetLightComponent()) if (OrigSky < 0) { OrigSky = SL->Intensity; bRealTime = SL->bRealTimeCapture; }
		It->Destroy();
	}
	// (the level's height fog stays: Meridian's takes the sky's colour on a clear day, a dark navy band
	// along the sea's horizon - ours is the light haze the game had, thickened by the weather as before)
	for (TActorIterator<AExponentialHeightFog> It(W); It; ++It)
		if (UExponentialHeightFogComponent* F = It->GetComponent())
		{
			if (OrigFog < 0) OrigFog = F->FogDensity;
			LevelFog = F;
			break;
		}
	for (TActorIterator<AActor> It(W); It; ++It)
		if (It->FindComponentByClass<USkyAtmosphereComponent>() || It->FindComponentByClass<UVolumetricCloudComponent>())
			if (!It->IsA<AMeridianSkyActor>()) It->Destroy();
	if (OrigSun < 0) { OrigSun = 10.f; OrigSunColour = FLinearColor::White; }
	if (OrigSky < 0) OrigSky = 1.f;
	if (OrigFog < 0) OrigFog = 0.02f;
	bLevelDfShadows = bDfShadows; bLevelRealTime = bRealTime;
	LevelShadowDist = ShadowDist; LevelDfDist = DfDist; LevelCascades = Cascades;

	// (Ultra Dynamic Sky when it's there and -meridian isn't asked for: OTGSkyUds.cpp)
	// (not in the Simple (cartoon) quality: Meridian, with no 3D clouds - below)
	const bool bCartoon = otg::prefs::Cartoon();
	if (!bCartoon && !FParse::Param(FCommandLine::Get(), TEXT("meridian")) && EnsureUds()) return true;

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Sky = W->SpawnActor<AMeridianSkyActor>(AMeridianSkyActor::StaticClass(), FTransform::Identity, SP);
	if (!Sky)
	{
		UE_LOG(LogOTGSky, Warning, TEXT("Sky: Meridian Sky couldn't be spawned"));
		return false;
	}
	Sky->bAnimateTimeOfDay = false;         // (the round sets the hour)
	Sky->bLimitExposure = false;            // (no night: the game's own exposure, as before)
	Sky->bRealWorldSimulation = true;
	const bool bPlace = Round->Data && (Round->Data->Latitude != 0 || Round->Data->Longitude != 0);
	Sky->Latitude = bPlace ? float(Round->Data->Latitude) : 40.f;
	Sky->Longitude = bPlace ? float(Round->Data->Longitude) : 0.f;
	Sky->UtcOffsetHours = Sky->Longitude / 15.f;   // (the clock is the sun's time there: SunHour 12 is noon)
	Sky->SetDate(FDateTime::Now().GetYear(), 6, 21);   // (midsummer, as SunAt has it)
	Sky->LightningDistanceRange = FVector2D(600.f, 9000.f);
	// (the rain's ours: grey streaks tinted to the sky, the fog thicker far off, splashes - Meridian's own
	// fell as bright white rods, and darkened the ground in streaks in a storm)
	Sky->RainSystem.Reset();
	Sky->CloudySkyLightBoost = 1.5f;
	Sky->OnLightningStrike.AddDynamic(Round, &AOTGRound::OnSkyBolt);
	if (LevelFog.IsValid())
		if (UExponentialHeightFogComponent* MF = Part<UExponentialHeightFogComponent>(Sky, TEXT("HeightFog"))) MF->SetVisibility(false);
	// (what it costs, kept to what the level's sky cost: no moonlight - the game has no night, and a
	// second atmosphere light is lit through every cloud; no cloud shadows on the air; our clouds'
	// layer, 1.5 km up and 3 km thick, not 6)
	const float CloudBaseKm = AOTGRuntimeCourse::MountainCloudBaseKm(W);
	if (UDirectionalLightComponent* Moon = Part<UDirectionalLightComponent>(Sky, TEXT("MoonLight")))
	{
		Moon->bCastCloudShadows = false;
		Moon->bAtmosphereSunLight = false;
		Moon->bAffectsWorld = false;
		Moon->MarkRenderStateDirty();
	}
	if (UDirectionalLightComponent* Sun = Part<UDirectionalLightComponent>(Sky, TEXT("SunLight")))
	{
		Sun->bCastShadowsOnAtmosphere = false;
		Daylight = Sun;
		// Concentrate the shadow map on the course, widening it for mountain vistas.
		Sun->bCastCloudShadows = !bCartoon;
		Sun->CloudShadowExtent = CloudBaseKm > 0.f ? 14.f : 7.f;
		Sun->CloudShadowOnSurfaceStrength = CloudBaseKm > 0.f ? .72f : .84f;
		if (CloudBaseKm>0.f && !bCartoon)
		{
			Sun->bEnableLightShaftOcclusion=true;
			Sun->OcclusionMaskDarkness=.83f;
			Sun->OcclusionDepthRange=420000.f;
		}
		Sun->CloudShadowMapResolutionScale = 0.5f;   // (soft shadows anyway: a quarter of the cost)
		Sun->bUseRayTracedDistanceFieldShadows = bDfShadows;
		// A short trace fills the gap between the blade roots and the shadow maps.
		otg::lighting::ContactShadows(Sun);
		if (ShadowDist > 0) Sun->DynamicShadowDistanceMovableLight = ShadowDist;
		if (DfDist > 0) Sun->DistanceFieldShadowDistance = DfDist;
		if (Cascades >= 0) Sun->DynamicShadowCascades = Cascades;
		Sun->MarkRenderStateDirty();
	}
	if (USkyLightComponent* SL = Part<USkyLightComponent>(Sky, TEXT("SkyLight")))
		if (!bRealTime)
		{
			SL->bRealTimeCapture = false;   // (captured as the sky changes: ApplySky)
			SL->MarkRenderStateDirty();
		}
	if (UVolumetricCloudComponent* VC = Part<UVolumetricCloudComponent>(Sky, TEXT("VolumetricCloud")))
	{
		VC->SetLayerBottomAltitude(FMath::Max(1.5f, CloudBaseKm));
		VC->SetLayerHeight(3.f);
		// (the Simple (cartoon) quality: none - the clouds are most of what a sky costs; a clear blue sky)
		if (bCartoon) VC->SetVisibility(false);
	}
	if (bCartoon)
		if (UDirectionalLightComponent* Sun = Part<UDirectionalLightComponent>(Sky, TEXT("SunLight")))
		{
			// (plain shadow maps, near only: no cloud shadows, distance field shadows or contact shadows)
			Sun->bCastCloudShadows = false;
			Sun->bUseRayTracedDistanceFieldShadows = false;
			Sun->ContactShadowLength = 0.f;
			Sun->DynamicShadowDistanceMovableLight = 8000.f;
			Sun->DynamicShadowCascades = 2;
			Sun->MarkRenderStateDirty();
		}
	UE_LOG(LogOTGSky, Display, TEXT("Sky: Meridian Sky at %.3f, %.3f (the level's sun %.1f lux, distance field shadows %d, sky light %.2f %s, fog %.3f)"),
		Sky->Latitude, Sky->Longitude, OrigSun, bDfShadows ? 1 : 0, OrigSky, bRealTime ? TEXT("real time") : TEXT("captured"), OrigFog);
	return true;
}

void FOTGRoundScene::ApplySky()
{
	if (Uds) { ApplyUds(); return; }
	if (!Sky) return;
	// ---- the time of day
	const float Pitch = Cv(TEXT("OTG.Look.SunPitch"), -42.f), Side = Cv(TEXT("OTG.Look.SunSide"), 40.f);
	if (Round->SunHour >= 0)
	{
		Sky->NorthYaw = -90.f;   // (north: the level's -Y)
		Sky->SetTimeOfDay(float(Round->SunHour));
	}
	else
	{
		// (the afternoon hour the sun's that high - or noon, where it never gets so high)
		const double Want = Pitch > 900 ? 42.0 : -Pitch;
		const double Day0 = FDateTime(Sky->Year, Sky->Month, Sky->Day).GetJulianDay();
		auto At = [&](double H) { return MeridianAstronomy::Compute(Day0 + (H - Sky->UtcOffsetHours) / 24.0, Sky->Latitude, Sky->Longitude); };
		double Hour = 12;
		for (double H = 12; H <= 19.5; H += 0.05)
			if (At(H).SunElevation <= Want) { Hour = H; break; }
		const FMeridianCelestialState C = At(Hour);
		// (the light travelling down the hole, a little from one side, as ApplyLook had it)
		double Yaw = OrigSunRot.Yaw;
		if (Side < 900 && Round->Data && Round->Data->Holes.IsValidIndex(Round->HoleIndex))
		{
			const FOTGHole& H = Round->Hole();
			const otg::V3 T = Round->TeeOf(H, Round->TeeName);
			const double Hd = FMath::Atan2(H.GreenCenter.X - T.x, H.GreenCenter.Z - T.z);
			Yaw = FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(Hd), FMath::Sin(Hd))) + Side;
		}
		Sky->NorthYaw = float(FMath::Fmod(Yaw + 180.0 - C.SunAzimuth + 720.0, 360.0));   // (the sky's yaw towards the sun: azimuth + NorthYaw)
		Sky->SetTimeOfDay(float(Hour));
	}

	// ---- the weather (as ApplyWeatherToScene had it: rain is overcast whatever the cloud says)
	const double Mm = Round->Weather.RainMm;
	const double Cloudy = Mm > 0.05 ? FMath::Max(Round->Weather.Cloud, 0.92) : Round->Weather.Cloud;
	const float Storm = float(FMath::Clamp((Mm - 0.05) / 6.0, 0.0, 1.0));
	const float Over = float(FMath::SmoothStep(0.45, 0.95, Cloudy));
	const float Dim = float(FMath::SmoothStep(0.3, 0.95, Cloudy));
	FMeridianWeatherState S;
	S.CloudCoverage = float(Cloudy);
	S.Storminess = FMath::Max(Storm, 0.2f * Over);
	// (rain thickens the haze, a storm's most: the far rain, greying a hole's far end smoothly with
	// distance - no sheet of it standing at one distance)
	const double RainHaze = Round->Weather.RainMist();
	// (Meridian squares its fogginess: the root keeps our fog as thick as it was)
	S.Fogginess = FMath::Sqrt(float(Round->Weather.Haze()));
	S.Rain = Mm > 0.05 ? float(FMath::Clamp(0.2 + Mm / 7.0, 0.0, 1.0)) : 0.f;
	S.Snow = 0.f;
	double Mps = 0, FromDeg = 0;
	Round->HoleWind(Mps, FromDeg);
	// A calm tee can still have wind aloft. Only the cloud layer gets this drift.
	S.WindSpeed = float(FMath::Max(Mps, 2.8));
	S.LightningRate = Mm >= 5.0 ? 4.f : 0.f;   // (a storm's: one every 6 to 22 s, as ours were)
	// (where it blows to, in the level: X east, Y south)
	const double F = FMath::DegreesToRadians(FromDeg);
	Sky->WindDirection = float(FMath::RadiansToDegrees(FMath::Atan2(FMath::Cos(F), -FMath::Sin(F))));
	Sky->ChangeWeatherToState(S, 0.f);   // (the round blends its weather itself: UpdateChanging)

	// ---- the light: the look's strengths on the level's, dimmed under cloud as before
	Sky->SunIntensity = OrigSun * Cv(TEXT("OTG.Look.Sun"), 1.35f) * FMath::Lerp(1.f, Cv(TEXT("OTG.Weather.SunOwn"), 0.4f), Dim);
	Sky->SkyLightIntensity = OrigSky * Cv(TEXT("OTG.Look.Sky"), 1.3f) * FMath::Lerp(1.f, 0.85f, Over) * (otg::prefs::Cartoon() ? 2.5f : 1.f);   // (the Simple (cartoon) quality: no Lumen - the sky light is all the shade has)
	Sky->FogDensityRange.X = OrigFog * Cv(TEXT("OTG.Look.Fog"), 0.5f) * CVarSkyFog.GetValueOnGameThread();
	if (otg::lighting::Photographic()) Sky->SkyLightIntensity *= FMath::Lerp(1.15f, 1.f, Over);
	Sky->CloudySkyLightBoost = CVarSkyBoost.GetValueOnGameThread();
	if (UDirectionalLightComponent* Sun = Part<UDirectionalLightComponent>(Sky, TEXT("SunLight")))
	{
		// (soft shadow edges on the hills, more under cloud; warmer than white)
		Sun->SetLightSourceAngle(FMath::Lerp(Cv(TEXT("OTG.Look.SunSoft"), 1.2f), Cv(TEXT("OTG.Weather.Soft"), 20.f), Dim));
		Sun->SetShadowSlopeBias(Cv(TEXT("OTG.Look.SlopeBias"), 2.f));
		Sun->SetLightColor(FMath::Lerp(OrigSunColour, FLinearColor(1.f, 0.86f, 0.68f), Cv(TEXT("OTG.Look.SunWarm"), 0.35f)));
	}
	Sky->UpdateSky();
	if (USkyLightComponent* SL = Part<USkyLightComponent>(Sky, TEXT("SkyLight"))) if (!SL->bRealTimeCapture) SL->RecaptureSky();
	SkyNow = Sky->SkyLightIntensity;
	ApplySkyAround(Mm, RainHaze, Storm, Dim, Over);
}

void FOTGRoundScene::ApplySkyAround(double Mm, double RainHaze, float Storm, float Dim, float Over)
{
	double WindMps = 0., From = 0.;
	Round->HoleWind(WindMps, From);
	const double Bearing = FMath::DegreesToRadians(From);
	CloudVelocity = FVector2D(-FMath::Sin(Bearing), FMath::Cos(Bearing)) * FMath::Clamp(3.6 + WindMps*1.1, 3.6, 18.);
	// Use solar elevation at this course. Preserve the player's white
	// balance and the weather's own overcast compensation on every update.
	double Elev=45.,Az=0.;
	if (Round->SunHour>=0.) Round->SunAt(Round->SunHour,Elev,Az);
	const float Low=float(1.-FMath::SmoothStep(5.,29.,Elev))*(1.f-Over);
	const bool Morning=Round->SunHour<12.;
	if (LookVolume && !otg::prefs::Cartoon())
	{
		auto& Grade=LookVolume->Settings;
		const float Base=Cv(TEXT("OTG.Look.Temp"),6900.f);
		Grade.WhiteTemp=(Uds ? Grade.WhiteTemp : Base)+Low*(Morning ? 170.f:410.f);
		const float Lift=Cv(TEXT("OTG.Look.Shadows"),1.f);
		const bool Photo=otg::lighting::Photographic();
		Grade.ColorGainShadows=Photo
			? FVector4(Lift*1.035f,Lift*1.06f,Lift*(1.074f+.024f*Low),1.f)
			: FVector4(Lift*1.015f,Lift*1.026f,Lift*(1.038f+.036f*Low),1.f);
		const float Contrast=Cv(TEXT("OTG.Look.Contrast"),1.1f)+.018f*(1.f-Dim);
		Grade.ColorContrast=FVector4(Contrast,Contrast,Contrast,Photo ? .925f : 1.f);
	}
	// (Ultra Dynamic Sky: the haze is its fog, and it sets its own exposure for cloud and rain - the
	// look's grade stays, without our darkening for the weather on top. A grey sky is far brighter than
	// the ground under it, though, and the eye adapts to it: the turf read near black, so it's lifted (less the harder it rains: a storm's meant to be dark))
	if (Uds)
	{
		if (LookVolume) LookVolume->Settings.AutoExposureBias = (Cv(TEXT("OTG.Look.Exposure"), -0.8f) + ToonLift()) + otg::prefs::Brightness() + CVarUdsCloudExposure.GetValueOnGameThread() * Over * (1.f - Storm);
		ApplyMist();
		return;
	}
	if (UExponentialHeightFogComponent* LF = LevelFog.Get())
	{
		LF->SetFogDensity(FMath::Lerp(OrigFog * Cv(TEXT("OTG.Look.Fog"), 0.5f)*(1.f+Low*(Morning ? .17f:.09f)), 0.25f, float(Round->Weather.Haze())));
		// (rain's mist grey, not the sky's colour: lit by the dark storm sky, thicker fog only reads as
		// a darker blue - grey spray hanging in the air, the far end of the hole washed out, is what
		// makes heavy rain look heavy)
		if (OrigFogLight.R < 0) { OrigFogLight = LF->FogInscatteringLuminance; OrigFogSkyScale = LF->SkyAtmosphereAmbientContributionColorScale; }
		const float Mist = float(FMath::Clamp(RainHaze / 0.4, 0.0, 1.0));
		const FLinearColor Grey = FLinearColor(0.62f, 0.66f, 0.72f) * FMath::Lerp(0.8f, 0.5f, Storm) * CVarMistLight.GetValueOnGameThread();
		LF->SetFogInscatteringColor(FMath::Lerp(OrigFogLight, Grey, Mist));
		LF->SetSkyAtmosphereAmbientContributionColorScale(FMath::Lerp(OrigFogSkyScale, FLinearColor(0.1f, 0.1f, 0.1f), Mist));
	}
	// (the rain's streaks far off grey under a dark sky; rain and storms are darker days)
	// (and pale against a storm's grey mist, or they're lost in it)
	if (Round->RainFx.RainMat) Round->RainFx.RainMat->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FMath::Lerp(FLinearColor(0.75f, 0.78f, 0.82f), FLinearColor(0.58f, 0.61f, 0.66f), Dim), FLinearColor(0.9f, 0.92f, 0.95f), float(FMath::Clamp(RainHaze / 0.4, 0.0, 1.0))));
	if (LookVolume)
	{
		const float Gloom = float(FMath::Clamp((Mm - 0.05) / 7.0, 0.0, 1.0));
		LookVolume->Settings.AutoExposureBias = (Cv(TEXT("OTG.Look.Exposure"), -0.8f) + ToonLift()) + otg::prefs::Brightness() - (Mm > 0.05 ? 0.3f + 0.9f * Gloom : 0.f) - 0.25f * Over;
	}
	ApplyMist();   // (the ground mist: OTGMist.cpp)
}

void AOTGRound::OnSkyBolt(FVector Location, float DistanceMeters)
{
	// (the thunder: a second for every 343 m, louder the nearer)
	const float Km = FMath::Max(DistanceMeters / 1000.f, 0.05f);
	if (Scene.WxSound) Scene.WxSound->Thunder(DistanceMeters / 343.f, FMath::Clamp(1.6f / Km, 0.15f, 1.f));
}

static TAutoConsoleVariable<float> CVarPassingShade(TEXT("OTG.Weather.PassingShade"), .46f,
	TEXT("Maximum sunlight reduction under broken cloud (0 for native sky shadows only)"));

// A low, broken layer moves with the same bearing as the main cloud deck.
// Modulate direct light only, so glints, shade and indirect sky fill stay coherent.
void FOTGRoundScene::UpdatePassingClouds(float Dt)
{
	UDirectionalLightComponent* Sun = Daylight.Get();
	if (!Sun || otg::prefs::Cartoon()) return;
	const double Cover = Round->Weather.RainMm > .05 ? 1. : Round->Weather.Cloud;
	const float Strength = FMath::Clamp(CVarPassingShade.GetValueOnGameThread(), 0.f, .8f) *
		float(FMath::SmoothStep(.12,.44,Cover) * (1. - FMath::SmoothStep(.64,.91,Cover)));
	if (Strength < .001f)
	{
		if (PassingCloud && Sun->LightFunctionMaterial == PassingCloud)
		{
			Sun->SetLightFunctionMaterial(SkyFunction.Get());
			Sun->SetLightFunctionFadeDistance(SkyFade);
			Sun->SetLightFunctionDisabledBrightness(SkyDisabled);
			SkyFunction = nullptr;
		}
		return;
	}
	if (!bCloudTried)
	{
		bCloudTried = true;
		const TCHAR* Path = TEXT("/Game/OpenTeeGolf/Game/Runtime/M_PassingCloud");
		if (FPackageName::DoesPackageExist(Path))
			if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *(FString(Path) + TEXT(".M_PassingCloud"))))
				PassingCloud = UMaterialInstanceDynamic::Create(M, Round);
		UE_LOG(LogOTGSky, Display, TEXT("Broken cloud shadows: %s"), PassingCloud ? TEXT("projected") : TEXT("sky only"));
	}
	if (!PassingCloud) return;
	if (Sun->LightFunctionMaterial != PassingCloud)
	{
		SkyFunction = Sun->LightFunctionMaterial;
		SkyFade = Sun->LightFunctionFadeDistance;
		SkyDisabled = Sun->DisabledBrightness;
		Sun->SetLightFunctionFadeDistance(240000.f);
		Sun->SetLightFunctionDisabledBrightness(1.f);
		Sun->SetLightFunctionMaterial(PassingCloud.Get());
	}
	CloudOffset += CloudVelocity * Dt;
	const FVector ToSun = -Sun->GetForwardVector();
	const double Z = FMath::Max(.19, ToSun.Z);
	PassingCloud->SetVectorParameterValue(TEXT("CloudDrift"), FLinearColor(CloudOffset.X, CloudOffset.Y, Strength));
	PassingCloud->SetVectorParameterValue(TEXT("SunPlane"), FLinearColor(ToSun.X/Z, ToSun.Y/Z, .72-.43*Cover));
}

void FOTGRoundScene::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(PassingCloud);
	Collector.AddReferencedObject(SkyFunction);
	Collector.AddReferencedObject(CloudMat);
	Collector.AddReferencedObject(OwnCloudMat);
	Collector.AddReferencedObject(LookVolume);
	Collector.AddReferencedObject(Sky);
	Collector.AddReferencedObject(Uds);
	Collector.AddReferencedObject(UdsWeather);
	Collector.AddReferencedObject(WxSound);
	Collector.AddReferencedObject(WxAudio);
}
