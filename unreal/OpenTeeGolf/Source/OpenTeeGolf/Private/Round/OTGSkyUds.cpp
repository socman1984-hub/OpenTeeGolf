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
// Two actors: Ultra_Dynamic_Sky (the sun, sky, sky light, clouds - the time of day at the course's
// latitude and longitude, on midsummer's day, at local sun time) and Ultra_Dynamic_Weather (the cloud
// cover, fog, wind and lightning, each held with its manual override). Ours still, as with Meridian:
// the rain (UDW's rain and wet ground are turned off), the weather's sound (UDW's at volume 0), the
// level's height fog (UDS's is hidden), the ground's wetness, the mist and the picture's grade.
//
// The sun: UDS turns its compass with NorthYaw; which way it turns isn't documented, so the sun is
// aimed by looking - each frame for the first few, the sun light's yaw is read back and NorthYaw
// nudged until it lies where it should (UpdateUds). -meridian on the command line: Meridian instead.

#include "Round/OTGRound.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Course/OTGCourseData.h"
#include "Engine/PostProcessVolume.h"
#include "HAL/IConsoleManager.h"
#include "MeridianAstronomy.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"
#include "WeatherSound/OTGWeatherSound.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGUds, Log, All);

static TAutoConsoleVariable<float> CVarUdsSun(TEXT("OTG.Uds.Sun"), 1.f, TEXT("Ultra Dynamic Sky's sun (x the level's sun as the look has it)"));
static TAutoConsoleVariable<float> CVarUdsSky(TEXT("OTG.Uds.Sky"), 1.f, TEXT("Ultra Dynamic Sky's sky light (x)"));
static TAutoConsoleVariable<float> CVarUdsCloud(TEXT("OTG.Uds.Cloud"), 10.f, TEXT("Ultra Dynamic Sky's cloud coverage at full cloud (its scale is 0-10)"));
static TAutoConsoleVariable<float> CVarUdsFog(TEXT("OTG.Uds.Fog"), 3.f, TEXT("Ultra Dynamic Weather's fog at full fog (its scale is 0-10; the level's haze is the rest)"));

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

	// (a Blueprint function of no arguments, when there is one)
	void Call(UObject* O, const TCHAR* Name)
	{
		if (!O) return;
		UFunction* F = O->FindFunction(FName(Name));
		if (F && F->NumParms == 0) O->ProcessEvent(F, nullptr);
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
	SetBool(S, TEXT("DaylightSavingsTime"), false);
	SetNum(S, TEXT("Latitude"), Lat);
	SetNum(S, TEXT("Longitude"), Lon);
	SetNum(S, TEXT("TimeZone"), Lon / 15.0);   // (the clock is the sun's time there: 12 is noon)
	SetNum(S, TEXT("Year"), FDateTime::Now().GetYear());
	SetNum(S, TEXT("Month"), 6);
	SetNum(S, TEXT("Day"), 21);                // (midsummer, as Meridian has it)
	SetNum(S, TEXT("MoonLightIntensity"), 0.0); // (no night: no second light lit through the clouds)
	SetNum(S, TEXT("TimeOfDay"), 1500.0);
	S->FinishSpawning(FTransform::Identity);
	Uds = S;

	if (UClass* WxC = UdsClass(UdsWeatherPath))
	{
		AActor* X = W->SpawnActorDeferred<AActor>(WxC, FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (X)
		{
			SetObj(X, TEXT("UltraDynamicSky"), S);
			// (ours: the rain, its sound and the wet ground - UDW's rain stays off, its sounds silent)
			SetNum(X, TEXT("WeatherSoundsMasterVolume"), 0.0);
			SetNum(X, TEXT("WindDebrisParticleSpawnCount"), 0.0);
			SetBool(X, TEXT("RainRippleNormalDecals"), false);
			X->FinishSpawning(FTransform::Identity);
			UdsWeather = X;
			for (const TCHAR* N : { TEXT("Rain"), TEXT("Snow"), TEXT("Dust"), TEXT("MaterialWetness") }) Hold(X, N, 0.0);
		}
	}

	// (the level's haze stays, as under Meridian: UDS's own fog hidden)
	if (LevelFog.IsValid())
	{
		TInlineComponentArray<UExponentialHeightFogComponent*> Fogs(S);
		for (UExponentialHeightFogComponent* F : Fogs) F->SetVisibility(false);
	}
	// (the sun's shadows as the level's sun had them: what they cost, and the grass's contact shadows)
	if (UDirectionalLightComponent* Sun = UdsSun(S))
	{
		Sun->bUseRayTracedDistanceFieldShadows = bLevelDfShadows;
		Sun->ContactShadowLength = 0.04f;
		Sun->ContactShadowLengthInWS = false;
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

	// ---- the time of day, and where the sun should lie (the yaw towards it in the level: north -Y)
	const double Day0 = FDateTime(FDateTime::Now().GetYear(), 6, 21).GetJulianDay();
	auto At = [&](double H) { return MeridianAstronomy::Compute(Day0 + (H - Lon / 15.0) / 24.0, Lat, Lon); };
	const float Pitch = Cv(TEXT("OTG.Look.SunPitch"), -42.f), Side = Cv(TEXT("OTG.Look.SunSide"), 40.f);
	double Hour = 12;
	if (Round->SunHour >= 0)
	{
		Hour = Round->SunHour;
		UdsTowardSun = At(Hour).SunAzimuth - 90.0;
	}
	else
	{
		// ("sun behind you": the afternoon hour it's that high, shining down the hole from behind the tee)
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
		UdsTowardSun = Yaw + 180.0;   // (the light travels down the hole: the sun's behind)
	}
	SetNum(S, TEXT("TimeOfDay"), Hour * 100.0);   // (UDS's clock: 0-2400)
	UdsAimTries = 0;                               // (UpdateUds aims it)

	// ---- the weather (as OTGSky.cpp has it: rain is overcast whatever the cloud says)
	const double Mm = Round->Weather.RainMm;
	const double Cloudy = Mm > 0.05 ? FMath::Max(Round->Weather.Cloud, 0.92) : Round->Weather.Cloud;
	const float Storm = float(FMath::Clamp((Mm - 0.05) / 6.0, 0.0, 1.0));
	const float Over = float(FMath::SmoothStep(0.45, 0.95, Cloudy));
	const float Dim = float(FMath::SmoothStep(0.3, 0.95, Cloudy));
	const double RainHaze = Round->Weather.RainMist();
	const double Foggy = FMath::Sqrt(FMath::Min(1.0, Round->Weather.Fog + RainHaze));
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
		SetNum(X, TEXT("WindDirection"), ToYaw);
		for (const TCHAR* N : { TEXT("Rain"), TEXT("Snow"), TEXT("Dust"), TEXT("MaterialWetness") }) Hold(X, N, 0.0);
	}
	else
	{
		SetNum(S, TEXT("CloudCoverage"), Cover);
		SetNum(S, TEXT("Fog"), Foggy * CVarUdsFog.GetValueOnGameThread());
	}
	SetNum(S, TEXT("CloudDirection"), ToYaw);

	// ---- the light: the look's strengths on the level's (UDS dims its sun under cloud itself)
	SetNum(S, TEXT("SunLightIntensity"), OrigSun * Cv(TEXT("OTG.Look.Sun"), 1.35f) * CVarUdsSun.GetValueOnGameThread());
	SetNum(S, TEXT("SkyLightIntensity"), OrigSky * Cv(TEXT("OTG.Look.Sky"), 1.3f) * CVarUdsSky.GetValueOnGameThread());
	Call(S, TEXT("Update Static Variables"));
	Call(S, TEXT("Update Active Variables"));
	if (UDirectionalLightComponent* Sun = UdsSun(S))
	{
		Sun->SetShadowSlopeBias(Cv(TEXT("OTG.Look.SlopeBias"), 2.f));
		SkyNow = -1.f;
	}
	ApplySkyAround(Mm, RainHaze, Storm, Dim, Over);
}

void FOTGRoundScene::UpdateUds(float Dt)
{
	// ---- the sun aimed: NorthYaw nudged until the sun light lies where it should (a few frames, after
	// each change of hour or hole; which way NorthYaw turns it is learnt on the first tries)
	if (UdsAimTries < 12)
		if (UDirectionalLightComponent* Sun = UdsSun(Uds))
		{
			// (the light travels away from the sun: towards it is its yaw + 180)
			const double Now = Sun->GetComponentRotation().Yaw + 180.0;
			const float Err = float(Wrap180(UdsTowardSun - Now));
			if (FMath::Abs(Err) < 0.5f)
			{
				UE_LOG(LogOTGUds, Log, TEXT("UDS: the sun aimed in %d tries (NorthYaw turns it %s)"), UdsAimTries, UdsYawSign > 0 ? TEXT("with it") : TEXT("against it"));
				UdsAimTries = 99;
			}
			else
			{
				if (UdsAimTries > 0 && FMath::Abs(Err) > FMath::Abs(UdsLastErr) + 0.1f) UdsYawSign = -UdsYawSign;   // (it went the wrong way)
				const double North = GetNum(Uds, TEXT("NorthYaw"));
				SetNum(Uds, TEXT("NorthYaw"), Wrap180(North + UdsYawSign * Err));
				Call(Uds, TEXT("Update Static Variables"));
				Call(Uds, TEXT("Update Active Variables"));
				UdsLastErr = Err;
				if (++UdsAimTries == 12) UE_LOG(LogOTGUds, Warning, TEXT("UDS: the sun couldn't be aimed (%.1f degrees out)"), Err);
			}
		}

	// ---- the thunder after UDW's lightning: a second for every 343 m, louder the nearer. (A flash is
	// seen by its clock starting again - LightningFlashTimeElapsed back near 0; its Active flag is too
	// brief to catch between frames)
	if (!UdsWeather) return;
	const double Elapsed = GetNum(UdsWeather, TEXT("LightningFlashTimeElapsed"));
	const bool bFlash = Elapsed < UdsFlashElapsed - 0.05 || (GetBool(UdsWeather, TEXT("LightningFlashActive")) && !bUdsFlash);
	UdsFlashElapsed = Elapsed;
	if (bFlash && WxSound)
	{
		const float Km = FMath::FRandRange(1.5f, 6.5f);   // (UDW's flashes: 1.5 to 6.5 km off)
		WxSound->Thunder(Km * 1000.f / 343.f, FMath::Clamp(1.6f / Km, 0.15f, 1.f));
		UE_LOG(LogOTGUds, Log, TEXT("UDS: lightning %.1f km off - thunder in %.1f s"), Km, Km * 1000.f / 343.f);
	}
	bUdsFlash = GetBool(UdsWeather, TEXT("LightningFlashActive"));
}
