// AOTGRound (see OTGRound.h), continued: Ultra Dynamic Sky, in place of the Meridian sky (OTGSky.cpp)
// when its pack is in the project.
//
// Ultra Dynamic Sky is a Fab pack, sold separately: its files aren't in the repository (Content/ is
// ignored) and only the released game carries it, cooked (make_game_assets.py: chunk 7). A build from
// the source without it has the Meridian sky, as before. Nothing here names its classes: they're
// Blueprints, found by path, and driven by their variables' names - each one looked for, and logged
// once if this copy of the pack hasn't got it (an older or newer UDS: the sky still comes up, that
// variable left as the pack has it).
//
// Two actors: Ultra_Dynamic_Sky (the sun, sky, sky light, clouds and fog - the time of day at the
// course's latitude and longitude, on midsummer's day, at local sun time) and Ultra_Dynamic_Weather
// (the cloud cover, fog, rain, wind, lightning and wet surfaces, each held with its manual override
// at the round's weather, and the weather's sounds: rain, wind, thunder). They take over what the game
// does itself under Meridian: our rain streaks and splashes, our weather sound and thunder, the
// level's height fog (hidden) and our darker exposure in rain (OTGSky.cpp ApplySkyAround). Ours still:
// the round's weather itself (what the physics plays), the turf's and rough's wetness (MPC_Weather:
// our materials, which UDW's wetness doesn't reach), the rain's rings on ponds, the ground mist, the
// trees' and flag's wind and the picture's grade. UDW's wind camera shake is off (aiming).
//
// The sun: UDS's real-sun simulation at the course, its compass turned with NorthYaw (north the
// level's -Y; "sun behind you" turns it so the sun shines down the hole) and its clock an hour on
// when it keeps summer time. -meridian on the command line: Meridian instead.

#include "Round/OTGRound.h"
#include "Round/OTGLighting.h"
#include "App/OTGPrefs.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Course/OTGCourseData.h"
#include "World/OTGRuntimeCourse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "EngineUtils.h"
#include "Engine/PostProcessVolume.h"
#include "HAL/IConsoleManager.h"
#include "MeridianAstronomy.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGUds, Log, All);

static TAutoConsoleVariable<float> CVarUdsSun(TEXT("OTG.Uds.Sun"), 1.f, TEXT("Ultra Dynamic Sky's sun (x the level's sun as the look has it)"));
static TAutoConsoleVariable<float> CVarUdsSky(TEXT("OTG.Uds.Sky"), 1.f, TEXT("Ultra Dynamic Sky's sky light (x)"));
static TAutoConsoleVariable<float> CVarUdsCloud(TEXT("OTG.Uds.Cloud"), 10.f, TEXT("Ultra Dynamic Sky's cloud coverage at full cloud (its scale is 0-10)"));
static TAutoConsoleVariable<float> CVarUdsFog(TEXT("OTG.Uds.Fog"), 7.f, TEXT("Ultra Dynamic Weather's fog at full fog (its scale is 0-10)"));
static TAutoConsoleVariable<float> CVarUdsClearFog(TEXT("OTG.Uds.ClearFog"), .72f, TEXT("Clear-weather base fog relative to Ultra Dynamic Sky's default"));
static TAutoConsoleVariable<bool> CVarUdsInstant(TEXT("OTG.Uds.InstantSun"), true, TEXT("A new hour or heading (the next hole) puts Ultra Dynamic Sky's sun there at once, instead of easing it round"));
static TAutoConsoleVariable<float> CVarUdsCloudSky(TEXT("OTG.Uds.CloudSky"), 2.5f, TEXT("Ultra Dynamic Sky's sky light under full cloud (x; it goes dim and blue there, and the turf read navy in a storm)"));
static TAutoConsoleVariable<float> CVarUdsCloudWarm(TEXT("OTG.Uds.CloudWarm"), 1400.f, TEXT("White balance warmer under full cloud (K added to OTG.Look.Temp: the storm light's blue taken out, as a camera would)"));
static TAutoConsoleVariable<float> CVarUdsRain(TEXT("OTG.Uds.Rain"), 10.f, TEXT("Ultra Dynamic Weather's rain in a 7 mm/h storm (its scale is 0-10)"));

namespace
{
	const TCHAR* UdsSkyPath = TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Sky");
	const TCHAR* UdsWeatherPath = TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Weather");

	float Cv(const TCHAR* Name, float Default)
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetFloat() : Default;
	}

	UClass* UdsClass(const TCHAR* Path)
	{
		// (asked first, so a build without the pack logs no load failure)
		if (!FPackageName::DoesPackageExist(Path)) return nullptr;
		return LoadClass<AActor>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path) + TEXT("_C")));
	}

	// (each missing variable said once)
	FProperty* Var(UObject* O, const TCHAR* Name)
	{
		if (!O) return nullptr;
		FProperty* P = O->GetClass()->FindPropertyByName(FName(Name));
		if (!P)
		{
			static TSet<FString> Said;
			const FString Key = O->GetClass()->GetName() + TEXT(".") + Name;
			if (!Said.Contains(Key)) { Said.Add(Key); UE_LOG(LogOTGUds, Warning, TEXT("UDS: no %s in this copy of the pack"), *Key); }
		}
		return P;
	}

	void SetNum(UObject* O, const TCHAR* Name, double V)
	{
		FProperty* P = Var(O, Name);
		if (!P) return;
		void* A = P->ContainerPtrToValuePtr<void>(O);
		if (FDoubleProperty* D = CastField<FDoubleProperty>(P)) D->SetPropertyValue(A, V);
		else if (FFloatProperty* F = CastField<FFloatProperty>(P)) F->SetPropertyValue(A, float(V));
		else if (FIntProperty* I = CastField<FIntProperty>(P)) I->SetPropertyValue(A, int32(FMath::RoundToInt(V)));
	}

	void SetBool(UObject* O, const TCHAR* Name, bool V)
	{
		if (FBoolProperty* B = CastField<FBoolProperty>(Var(O, Name))) B->SetPropertyValue_InContainer(O, V);
	}

	double GetNum(UObject* O, const TCHAR* Name)
	{
		FProperty* P = Var(O, Name);
		if (FDoubleProperty* D = CastField<FDoubleProperty>(P)) return D->GetPropertyValue_InContainer(O);
		if (FFloatProperty* F = CastField<FFloatProperty>(P)) return F->GetPropertyValue_InContainer(O);
		return 0;
	}

	bool GetBool(UObject* O, const TCHAR* Name)
	{
		FBoolProperty* B = CastField<FBoolProperty>(Var(O, Name));
		return B && B->GetPropertyValue_InContainer(O);
	}

	void SetObj(UObject* O, const TCHAR* Name, UObject* V)
	{
		if (FObjectPropertyBase* P = CastField<FObjectPropertyBase>(Var(O, Name))) P->SetObjectPropertyValue_InContainer(O, V);
	}

	// (a Blueprint function of no arguments, when there is one - each missing one said once)
	void Call(UObject* O, const TCHAR* Name)
	{
		if (!O) return;
		UFunction* F = O->FindFunction(FName(Name));
		if (F && F->NumParms == 0) { O->ProcessEvent(F, nullptr); return; }
		static TSet<FString> Said;
		const FString Key = O->GetClass()->GetName() + TEXT(".") + Name;
		if (!Said.Contains(Key)) { Said.Add(Key); UE_LOG(LogOTGUds, Warning, TEXT("UDS: no %s() of no arguments in this copy of the pack"), *Key); }
	}

	// (a UDW value held where we put it: the value and its manual override, and its replication
	// notify so the weather takes it now)
	void Hold(UObject* W, const TCHAR* Name, double V)
	{
		SetNum(W, Name, V);
		SetBool(W, *(FString(Name) + TEXT("ManualOverride")), true);
		Call(W, *(FString(TEXT("OnRep_")) + Name + TEXT("ManualOverride")));
	}

	UDirectionalLightComponent* UdsSun(AActor* A)
	{
		if (!A) return nullptr;
		if (FObjectPropertyBase* P = CastField<FObjectPropertyBase>(A->GetClass()->FindPropertyByName(TEXT("SunLightComponent"))))
			if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(P->GetObjectPropertyValue_InContainer(A))) return L;
		return A->FindComponentByClass<UDirectionalLightComponent>();
	}

	double Wrap180(double D) { return FMath::UnwindDegrees(D); }
}

// (testing: OTG.Uds.Var <name> [value] logs one of Ultra Dynamic Sky's (or its weather's) number
// variables, or sets it and has UDS apply it - for trying its own exposure and overcast settings)
static FAutoConsoleCommandWithWorldAndArgs UdsVarCmd(TEXT("OTG.Uds.Var"), TEXT("OTG.Uds.Var <name> [value]: log or set an Ultra Dynamic Sky / Weather number variable (testing)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (!World || Args.Num() < 1) return;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const FString C = It->GetClass()->GetName();
			if (!C.StartsWith(TEXT("Ultra_Dynamic_Sky")) && !C.StartsWith(TEXT("Ultra_Dynamic_Weather"))) continue;
			if (!It->GetClass()->FindPropertyByName(FName(*Args[0]))) continue;
			const double Was = GetNum(*It, *Args[0]);
			if (Args.Num() > 1)
			{
				SetNum(*It, *Args[0], FCString::Atod(*Args[1]));
				if (C.StartsWith(TEXT("Ultra_Dynamic_Sky"))) { Call(*It, TEXT("Update Static Variables")); Call(*It, TEXT("Update Active Variables")); }
			}
			UE_LOG(LogOTGUds, Display, TEXT("UDS: %s.%s was %.4f%s"), *C, *Args[0], Was, Args.Num() > 1 ? *(TEXT(", now ") + Args[1]) : TEXT(""));
			return;
		}
		UE_LOG(LogOTGUds, Display, TEXT("UDS: no %s"), *Args[0]);
	}));

bool FOTGRoundScene::EnsureUds()
{
	UClass* SkyC = UdsClass(UdsSkyPath);
	if (!SkyC) return false;
	UWorld* W = Round->GetWorld();
	const bool bPlace = Round->Data && (Round->Data->Latitude != 0 || Round->Data->Longitude != 0);
	const double Lat = bPlace ? Round->Data->Latitude : 40.0, Lon = bPlace ? Round->Data->Longitude : 0.0;

	// (set before it's built: its construction script reads them)
	AActor* S = W->SpawnActorDeferred<AActor>(SkyC, FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!S)
	{
		UE_LOG(LogOTGUds, Warning, TEXT("Sky: Ultra Dynamic Sky couldn't be spawned - Meridian instead"));
		return false;
	}
	SetBool(S, TEXT("AnimateTimeOfDay"), false);   // (the round sets the hour)
	SetBool(S, TEXT("UseSystemTime"), false);
	SetBool(S, TEXT("SimulateRealSun"), true);
	SetBool(S, TEXT("SimulateRealMoon"), false);
	SetBool(S, TEXT("SimulateRealStars"), false);
	SetNum(S, TEXT("Latitude"), Lat);
	SetNum(S, TEXT("Longitude"), Lon);
	SetNum(S, TEXT("TimeZone"), Lon / 15.0);   // (the clock is the sun's time there: 12 is noon)
	SetNum(S, TEXT("Year"), FDateTime::Now().GetYear());
	SetNum(S, TEXT("Month"), 6);
	SetNum(S, TEXT("Day"), 21);                // (midsummer, as Meridian has it)
	SetNum(S, TEXT("MoonLightIntensity"), 0.0); // (no night: no second light lit through the clouds)
	SetNum(S, TEXT("TimeOfDay"), 1500.0);
	// Use the blueprint's own layer and moving light function. This keeps
	// the shadow tied to the formation as the sun and UDW wind change.
	const float BaseKm = AOTGRuntimeCourse::MountainCloudBaseKm(W);
	if (!otg::prefs::Cartoon())
	{
		SetNum(S,TEXT("CloudShadowsSoftness"),.23);
		SetNum(S,TEXT("CloudShadowsIntensityWhenSunny"),.76);
		SetNum(S,TEXT("CloudShadowsIntensityWhenOvercast"),.64);
	}
	if (BaseKm > GetNum(S,TEXT("BottomAltitude")))
	{
		SetNum(S,TEXT("BottomAltitude"),BaseKm);
		SetNum(S,TEXT("ExtinctionScale"),GetNum(S,TEXT("ExtinctionScale"))*.84);
		// Let the actual moving formation modulate the rays.
		SetBool(S,TEXT("EnableVolumetricCloudLightRays"),true);
	}
	// Repeatable formation for matching camera captures. Wind still moves it.
	if (FParse::Param(FCommandLine::Get(),TEXT("fixedclouds")))
		SetBool(S,TEXT("RandomizeCloudFormationOnRun"),false);
	S->FinishSpawning(FTransform::Identity);
	Uds = S;

	if (UClass* WxC = UdsClass(UdsWeatherPath))
	{
		AActor* X = W->SpawnActorDeferred<AActor>(WxC, FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (X)
		{
			SetObj(X, TEXT("UltraDynamicSky"), S);
			SetNum(X, TEXT("WindCameraShakeScale"), 0.0);   // (no shaking while aiming)
			X->FinishSpawning(FTransform::Identity);
			UdsWeather = X;
			for (const TCHAR* N : { TEXT("Snow"), TEXT("Dust") }) Hold(X, N, 0.0);   // (the round has neither)
		}
	}

	// (the haze is UDS's fog: the level's hidden)
	if (UExponentialHeightFogComponent* LF = LevelFog.Get()) LF->SetVisibility(false);
	// Match the level sun's shadow distances and use the same contact policy.
	if (UDirectionalLightComponent* Sun = UdsSun(S))
	{
		Sun->bUseRayTracedDistanceFieldShadows = bLevelDfShadows;
		if (BaseKm>0.f)
		{
			Sun->bEnableLightShaftOcclusion=true;
			Sun->OcclusionMaskDarkness=.83f;
			Sun->OcclusionDepthRange=420000.f;
		}
		otg::lighting::ContactShadows(Sun);
		if (LevelShadowDist > 0) Sun->DynamicShadowDistanceMovableLight = LevelShadowDist;
		if (LevelDfDist > 0) Sun->DistanceFieldShadowDistance = LevelDfDist;
		if (LevelCascades >= 0) Sun->DynamicShadowCascades = LevelCascades;
		Sun->MarkRenderStateDirty();
	}
	UE_LOG(LogOTGUds, Display, TEXT("Sky: Ultra Dynamic Sky at %.3f, %.3f%s (the level's sun %.1f lux, sky light %.2f, fog %.3f)"),
		Lat, Lon, UdsWeather ? TEXT(" with its weather") : TEXT(" (no Ultra_Dynamic_Weather: no lightning)"), OrigSun, OrigSky, OrigFog);
	return true;
}

void FOTGRoundScene::ApplyUds()
{
	AActor* S = Uds;
	UObject* X = UdsWeather;
	const bool bPlace = Round->Data && (Round->Data->Latitude != 0 || Round->Data->Longitude != 0);
	const double Lat = bPlace ? Round->Data->Latitude : 40.0, Lon = bPlace ? Round->Data->Longitude : 0.0;

	// ---- the time of day, and which way north lies. UDS's sun: its real bearing + NorthYaw, as the
	// yaw towards it in the level (as Meridian's); its clock keeps summer time (DaylightSavingsTime: its
	// own, worked out from the date - set off, it comes back on), an hour ahead of the sun's
	const double Day0 = FDateTime(FDateTime::Now().GetYear(), 6, 21).GetJulianDay();
	auto At = [&](double H) { return MeridianAstronomy::Compute(Day0 + (H - Lon / 15.0) / 24.0, Lat, Lon); };
	const float Pitch = Cv(TEXT("OTG.Look.SunPitch"), -42.f), Side = Cv(TEXT("OTG.Look.SunSide"), 40.f);
	double Hour = 12, North = -90.0;   // (north: the level's -Y)
	if (Round->SunHour >= 0) Hour = Round->SunHour;
	else
	{
		// ("sun behind you": the afternoon hour it's that high, the sky turned so it shines down the hole
		// from behind the tee, OTG.Look.SunSide to the left)
		const double Want = Pitch > 900 ? 42.0 : -Pitch;
		for (double H = 12; H <= 19.5; H += 0.05)
			if (At(H).SunElevation <= Want) { Hour = H; break; }
		double Yaw = OrigSunRot.Yaw;
		if (Side < 900 && Round->Data && Round->Data->Holes.IsValidIndex(Round->HoleIndex))
		{
			const FOTGHole& H = Round->Hole();
			const otg::V3 T = Round->TeeOf(H, Round->TeeName);
			const double Hd = FMath::Atan2(H.GreenCenter.X - T.x, H.GreenCenter.Z - T.z);
			Yaw = FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(Hd), FMath::Sin(Hd))) + Side;
		}
		North = Wrap180(Yaw + 180.0 - At(Hour).SunAzimuth);   // (the light travels down the hole: the sun's behind)
	}
	SetNum(S, TEXT("NorthYaw"), North);
	auto SetClock = [&]() { SetNum(S, TEXT("TimeOfDay"), (Hour + (GetBool(S, TEXT("DaylightSavingsTime")) ? 1.0 : 0.0)) * 100.0); };   // (UDS's clock: 0-2400)
	SetClock();

	// ---- the weather (as OTGSky.cpp has it: rain is overcast whatever the cloud says)
	const double Mm = Round->Weather.RainMm;
	const double Cloudy = Mm > 0.05 ? FMath::Max(Round->Weather.Cloud, 0.92) : Round->Weather.Cloud;
	const float Storm = float(FMath::Clamp((Mm - 0.05) / 6.0, 0.0, 1.0));
	const float Over = float(FMath::SmoothStep(0.45, 0.95, Cloudy));
	const float Dim = float(FMath::SmoothStep(0.3, 0.95, Cloudy));
	const double RainHaze = Round->Weather.RainMist();
	const double Foggy = FMath::Sqrt(Round->Weather.Haze());
	// Let the middle distance keep its colour in fair weather. Always start
	// from the blueprint default so changing holes cannot compound the gain.
	const double DefaultUdsDensity = GetNum(S->GetClass()->GetDefaultObject(), TEXT("BaseFogDensity"));
	const double WeatherFog = FMath::Clamp(FMath::Max3(Foggy, double(Over), Mm > .05 ? 1. : 0.), 0., 1.);
	const double LowSun=1.-FMath::SmoothStep(5.,29.,double(At(Hour).SunElevation));
	if (DefaultUdsDensity > 0.)
	{
		const double Valley=1.+LowSun*(Hour<12. ? .17 : .09);
		SetNum(S, TEXT("BaseFogDensity"), DefaultUdsDensity * FMath::Lerp(CVarUdsClearFog.GetValueOnGameThread()*Valley, 1., WeatherFog));
	}
	double Mps = 0, FromDeg = 0;
	Round->HoleWind(Mps, FromDeg);
	const double F = FMath::DegreesToRadians(FromDeg);
	const double ToYaw = FMath::RadiansToDegrees(FMath::Atan2(FMath::Cos(F), -FMath::Sin(F)));   // (where it blows to: X east, Y south)
	const double Cover = Cloudy * CVarUdsCloud.GetValueOnGameThread();
	if (X)
	{
		Hold(X, TEXT("CloudCoverage"), Cover);
		Hold(X, TEXT("Fog"), Foggy * CVarUdsFog.GetValueOnGameThread());
		Hold(X, TEXT("WindIntensity"), FMath::Clamp(Mps / 1.5, 0.0, 10.0));   // (UDW's 0-10: about a strong gale at 10)
		// (UDW's 0-10: at 10 a flash every 3 to 6 s; a storm's here are fewer, as ours were)
		Hold(X, TEXT("ThunderAndLightning"), Mm >= 5.0 ? 3.0 + 3.0 * Storm : 0.0);
		// (its rain: a shower light, a 7 mm/h storm at OTG.Uds.Rain)
		Hold(X, TEXT("Rain"), Mm > 0.05 ? FMath::Clamp(Mm / 7.0, 0.15, 1.0) * CVarUdsRain.GetValueOnGameThread() : 0.0);
		SetNum(X, TEXT("WindDirection"), ToYaw);
	}
	else
	{
		SetNum(S, TEXT("CloudCoverage"), Cover);
		SetNum(S, TEXT("Fog"), Foggy * CVarUdsFog.GetValueOnGameThread());
	}
	SetNum(S, TEXT("CloudDirection"), ToYaw);
	const double Drift=GetNum(S->GetClass()->GetDefaultObject(),TEXT("CloudSpeed"));
	// Keep the deck moving even in still air at ground level.
	if (Drift>0.) SetNum(S,TEXT("CloudSpeed"),Drift*FMath::Clamp(1.24+.17*Mps,1.24,3.));

	// ---- the light: the look's strengths on the level's (UDS dims its sun under cloud itself)
	SetNum(S, TEXT("SunLightIntensity"), OrigSun * Cv(TEXT("OTG.Look.Sun"), 1.35f) * CVarUdsSun.GetValueOnGameThread());
	// (more of it under cloud: UDS's overcast sky light is dim and blue, and under a storm the turf
	// went navy - the sun's gone, and the light that's left needs to show the grass green)
	const float Fill = otg::lighting::Photographic() ? 1.15f : 1.f;
	SetNum(S, TEXT("SkyLightIntensity"), OrigSky * Cv(TEXT("OTG.Look.Sky"), 1.3f) * CVarUdsSky.GetValueOnGameThread() * FMath::Lerp(Fill, CVarUdsCloudSky.GetValueOnGameThread(), Over));
	if (LookVolume) LookVolume->Settings.WhiteTemp = Cv(TEXT("OTG.Look.Temp"), 6900.f) + CVarUdsCloudWarm.GetValueOnGameThread() * Over;
	const bool bDst = GetBool(S, TEXT("DaylightSavingsTime"));
	Call(S, TEXT("Update Static Variables"));
	if (GetBool(S, TEXT("DaylightSavingsTime")) != bDst) SetClock();   // (its summer time worked out again: the clock with it)
	Call(S, TEXT("Update Active Variables"));
	UE_LOG(LogOTGUds, Verbose, TEXT("Cloud deck: %.2f km, shadow softness %.2f, speed %.2f, wind %.1f m/s"),
		GetNum(S,TEXT("BottomAltitude")),GetNum(S,TEXT("CloudShadowsSoftness")),GetNum(S,TEXT("CloudSpeed")),Mps);
	// (a new hour or a new heading - the next hole, "sun behind you" turning the sky down it: UDS would
	// ease its sun and sky round to it over the next seconds from its cache, the shadows sweeping
	// across the new hole as it comes up. Its cache rebuilt now, the sun is there at once.)
	if (!FMath::IsNearlyEqual(Hour, UdsHour, 0.01) || !FMath::IsNearlyEqual(North, UdsNorth, 0.05))
	{
		UdsHour = Hour;
		UdsNorth = North;
		if (CVarUdsInstant.GetValueOnGameThread()) Call(S, TEXT("Hard Reset Cache"));
	}
	if (UDirectionalLightComponent* Sun = UdsSun(S))
	{
		Daylight = Sun;
		Sun->SetShadowSlopeBias(Cv(TEXT("OTG.Look.SlopeBias"), 2.f));
		Sun->SetLightSourceAngle(FMath::Lerp(Cv(TEXT("OTG.Look.SunSoft"),1.45f)+.32f*float(LowSun),4.5f,Dim));
		SkyNow = -1.f;
		// (where it should be: checked when UDS has moved it, on its next ticks - UpdateUds)
		const FMeridianCelestialState C = At(Hour);
		UdsWant = FVector(Hour, Wrap180(C.SunAzimuth + North), C.SunElevation);
		UdsCheckAt = 0.f;
	}
	ApplySkyAround(Mm, RainHaze, Storm, Dim, Over);
}

void FOTGRoundScene::UpdateUds(float Dt)
{
	// ---- (the log, -LogCmds="LogOTGUds Verbose": the sun where UDS put it, beside the real one - a
	// quarter of a second after a change and again at 2.5 s, which should agree)
	if (UdsCheckAt >= 0.f)
	{
		const float Was = UdsCheckAt;
		UdsCheckAt += Dt;
		for (const float T : { 0.25f, 2.5f })
			if (Was < T && UdsCheckAt >= T)
				if (UDirectionalLightComponent* Sun = UdsSun(Uds))
				{
					const FVector To = -Sun->GetForwardVector();
					UE_LOG(LogOTGUds, Verbose, TEXT("UDS: %.2f h, %.2f s on - the sun's yaw %.1f, height %.1f (the real sun: %.1f, %.1f)"), UdsWant.X, T,
						FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), FMath::RadiansToDegrees(FMath::Asin(To.Z)), UdsWant.Y, UdsWant.Z);
				}
		if (UdsCheckAt > 2.5f) UdsCheckAt = -1.f;
	}
	// ---- UDW's wet surfaces as wet as our ground (FOTGRoundRain::UpdateWet: soaking in, drying out)
	if (UdsWeather && FMath::Abs(Round->RainFx.Wet - UdsWet) > 0.02f)
	{
		UdsWet = FMath::Max(0.f, Round->RainFx.Wet);
		Hold(UdsWeather, TEXT("MaterialWetness"), UdsWet);
	}
}
