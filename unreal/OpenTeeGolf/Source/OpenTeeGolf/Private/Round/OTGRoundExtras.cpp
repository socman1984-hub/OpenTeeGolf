// AOTGRound (see OTGRound.h), continued: the free view, the flag blowing in the wind, and the
// weather changed during the round (the weather panel).

#include "Round/OTGRound.h"
#include "App/OTGPrefs.h"
#include "Round/OTGSplash.h"

#include "Camera/CameraActor.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Course/OTGCourseData.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/Designer/SOTGCourseDesigner.h"
#include "UI/Designer/SOTGRoughDesigner.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "World/OTGRuntimeCourse.h"
#include "EngineUtils.h"
#include "WeatherSound/OTGWeatherSound.h"
#include "Components/AudioComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/SkyLight.h"
#include "Kismet/GameplayStatics.h"

// ------------------------------------------------------------------ storms and the weather's sound

// The weather's sound stopped as the round ends. The audio thread may still be pulling samples from
// it for a moment after the round's world is gone; if the sound were freed then, the engine stops
// the game (AudioMixerSourceBuffer: "SoundGenerator.IsValid() || SoundWave->bProcedural"). So it's
// kept (rooted) for ten seconds before it may go: each round's end lets the old ones go.
void FOTGRoundScene::ReleaseWeatherSound()
{
	static TArray<TPair<UOTGWeatherSound*, double>> Retired;
	const double Now = FPlatformTime::Seconds();
	for (int32 i = Retired.Num() - 1; i >= 0; i--)
		if (Now - Retired[i].Value > 10.0)
		{
			Retired[i].Key->RemoveFromRoot();
			Retired.RemoveAtSwap(i);
		}
	if (WxAudio) WxAudio->Stop();
	if (WxSound)
	{
		WxSound->SetLevels(0.f, 0.f);
		WxSound->AddToRoot();
		Retired.Add({ WxSound.Get(), Now });
	}
	WxSound = nullptr;
	WxAudio = nullptr;
}

// The rain's and wind's sound every frame; in a storm, lightning now and then: the sky light and the
// clouds (M_Clouds' Flash) leap in two or three flickers, and the thunder follows - a second for
// every 343 m to the strike, louder the nearer it was
void FOTGRoundScene::UpdateStorm(float Dt)
{
	UpdatePassingClouds(Dt);
	// (under Ultra Dynamic Sky the rain, wind and thunder are heard from its weather: OTGSkyUds.cpp)
	if (Uds)
	{
		if (WxSound) WxSound->SetLevels(0.f, 0.f);
		UpdateUds(Dt);
		return;
	}
	if (!WxSound)
	{
		// (outside the round: kept a while after it ends, so it mustn't hold the round's world)
		WxSound = NewObject<UOTGWeatherSound>(GetTransientPackage());
		WxAudio = UGameplayStatics::CreateSound2D(Round, WxSound, 0.8f, 1.f, 0.f, nullptr, true, false);
		if (WxAudio) WxAudio->Play();
	}
	const double Mm = Round->Weather.RainMm;
	const float Rain = Mm > 0.05 ? float(FMath::Clamp(0.2 + Mm / 7.0, 0.0, 1.0)) : 0.f;
	const float Wind = Round->bMini ? 0.f : float(FMath::Clamp((Round->Weather.WindMph + 0.3 * FMath::Max(0.0, Round->Weather.GustMph - Round->Weather.WindMph)) / 35.0, 0.0, 1.0));
	WxSound->SetLevels(Rain, Wind);
	// (under the Meridian sky the lightning's its: OnSkyBolt brings the thunder)
	if (Sky) return;
	// lightning: a storm's (heavy rain), every 6 to 22 s
	const bool bStorm = Mm >= 5.0;
	BoltAge += Dt;
	if (bStorm && (NextBolt -= Dt) <= 0.f)
	{
		NextBolt = FMath::FRandRange(6.f, 22.f);
		BoltAge = 0.f;
		const float Km = FMath::FRandRange(0.6f, 9.f);
		BoltNear = FMath::Clamp(1.6f / Km, 0.15f, 1.f);
		WxSound->Thunder(Km * 1000.f / 343.f, BoltNear);
	}
	float F = 0.f;
	if (BoltAge < 1.2f)
		for (const float At : { 0.f, 0.13f, 0.34f })
			if (BoltAge >= At) F += FMath::Exp(-(BoltAge - At) / 0.07f) * (At > 0.2f ? 0.6f : 1.f);
	F *= BoltNear;
	if (BoltAge < 1.5f)
	{
		for (TActorIterator<ASkyLight> It(Round->GetWorld()); It; ++It)
			if (USkyLightComponent* SL = It->GetLightComponent())
			{
				if (SkyNow < 0) SkyNow = SL->Intensity;
				SL->SetIntensity(SkyNow * (1.f + F * 7.f));
				break;
			}
		if (OwnCloudMat) OwnCloudMat->SetScalarParameterValue(TEXT("Flash"), F);
	}
}

// ------------------------------------------------------------------ changing weather

namespace
{
	FOTGWeather LerpWeather(const FOTGWeather& A, const FOTGWeather& B, double T)
	{
		FOTGWeather W = B;
		const double S = FMath::SmoothStep(0.0, 1.0, T);
		W.WindMph = FMath::Lerp(A.WindMph, B.WindMph, S);
		W.GustMph = FMath::Lerp(A.GustMph, B.GustMph, S);
		W.Cloud = FMath::Lerp(A.Cloud, B.Cloud, S);
		W.Fog = FMath::Lerp(A.Fog, B.Fog, S);
		W.TempC = FMath::Lerp(A.TempC, B.TempC, S);
		W.Humidity = FMath::Lerp(A.Humidity, B.Humidity, S);
		// (the rain comes once the clouds are in, and stops before they go)
		W.RainMm = B.RainMm > A.RainMm ? FMath::Lerp(A.RainMm, B.RainMm, FMath::SmoothStep(0.45, 1.0, T)) : FMath::Lerp(A.RainMm, B.RainMm, FMath::SmoothStep(0.0, 0.55, T));
		// (the wind swings round the short way)
		const double D = FMath::Fmod(B.WindFromMet - A.WindFromMet + 540.0, 360.0) - 180.0;
		W.WindFromMet = FMath::Fmod(A.WindFromMet + D * S + 360.0, 360.0);
		W.Label = T < 1.0 ? A.Label : B.Label;
		return W;
	}

	// "changing": fair, clouding over, showers (now and then a storm), clearing, fair again
	FOTGWeather Stage(int32 K, const FOTGWeather& Was)
	{
		FOTGWeather W = Was;
		auto Set = [&](const TCHAR* L, double Wind, double Gust, double T, double H, double Rain, double Cl) {
			W.Label = L; W.WindMph = Wind; W.GustMph = Gust; W.TempC = T; W.Humidity = H; W.RainMm = Rain; W.Cloud = Cl; W.Fog = 0;
		};
		switch (K)
		{
		case 0: Set(TEXT("Changing: fair"), 7, 12, 22, 0.5, 0, 0.25); break;
		case 1: Set(TEXT("Changing: clouding over"), 12, 19, 19, 0.65, 0, 0.62); break;
		case 2: Set(TEXT("Changing: showers"), 14, 24, 16, 0.9, 2.5, 0.96); break;
		case 3: Set(TEXT("Changing: storm"), 22, 36, 14, 1, 7, 1); break;
		default: Set(TEXT("Changing: clearing"), 10, 16, 18, 0.7, 0, 0.45); break;
		}
		W.WindFromMet = FMath::Fmod(Was.WindFromMet + FMath::FRandRange(-35.0, 35.0) + 360.0, 360.0);
		W.Key = TEXT("changing");
		return W;
	}
}

void FOTGRoundChanging::BlendTo(const FOTGWeather& Next, const FString& Say)
{
	WxFrom = Round->Weather;
	WxTo = Next;
	WxBlend = 0.f;
	if (!Say.IsEmpty()) Round->HudView.Toast(Say, 4.f);
}

// Weather that changes as the round goes on: the "changing" choice moves through its stages - each
// held 3 to 6 minutes, a minute and a half from one to the next - and live weather is fetched again
// every 15 minutes and blended in. The scene, the wind box and the HUD follow as it goes; the
// physics plays the weather as it is at each shot.
static TAutoConsoleVariable<float> CVarWxChangeSpeed(TEXT("OTG.Weather.ChangeSpeed"), 1.f, TEXT("How fast changing weather moves on (a test: 20 for twenty times as fast)"));

void FOTGRoundChanging::UpdateChanging(float Dt)
{
	Dt *= FMath::Max(0.01f, CVarWxChangeSpeed.GetValueOnGameThread());
	const bool bChanging = Round->Weather.Key == TEXT("changing");
	if (!bChanging && !Round->Weather.bLive) return;
	if (WxBlend < 1.f)
	{
		WxBlend = FMath::Min(1.f, WxBlend + Dt / 90.f);
		Round->Weather = LerpWeather(WxFrom, WxTo, WxBlend);
		if ((WxApplyIn -= Dt) <= 0.f || WxBlend >= 1.f)
		{
			WxApplyIn = 0.5f;
			Round->Scene.ApplyWeatherToScene();
			Round->HudView.UpdateHudInfo();
			Round->HudView.UpdateWindBox();
		}
		return;
	}
	if (bChanging)
	{
		if (WxHold <= 0.f) WxHold = FMath::FRandRange(180.f, 360.f);
		if ((WxHold -= Dt) > 0.f) return;
		WxHold = FMath::FRandRange(180.f, 360.f);
		// (after the showers: a storm one time in three, otherwise clearing)
		WxStage = WxStage == 2 ? (FMath::FRand() < 0.33f ? 3 : 4) : WxStage >= 3 ? 4 : (WxStage + 1) % 5;
		if (WxStage == 4 && Round->Weather.RainMm < 0.05 && Round->Weather.Cloud < 0.5) WxStage = 0;
		static const TCHAR* Says[] = { TEXT("The sky's clearing"), TEXT("Clouds coming in"), TEXT("Rain on the way"), TEXT("A storm's coming"), TEXT("The rain's easing off") };
		BlendTo(Stage(WxStage, Round->Weather), Says[WxStage]);
		return;
	}
	// live: fetched again every 15 minutes
	if ((WxRefresh += Dt) < 900.f || !Round->Data || (Round->Data->Latitude == 0 && Round->Data->Longitude == 0)) return;
	WxRefresh = 0.f;
	TWeakObjectPtr<AOTGRound> Self(Round);
	FOTGWeather::FetchLive(Round->Data->Latitude, Round->Data->Longitude, [Self](bool bOk, const FOTGWeather& W, const FString&) {
		if (bOk && Self.IsValid()) Self->Changing.BlendTo(W, FString());
	});
}

// ------------------------------------------------------------------ the free view

void FOTGRoundCamera::ToggleFreeView()
{
	bFreeView = !bFreeView;
	if (bFreeView)
	{
		// (from where the camera is, looking where it looks)
		FreePos = CamPos;
		FreeRot = (CamLookNow - CamPos).Rotation();
		FreeRot.Roll = 0;
		Round->HudView.Toast(TEXT("Free view: W A S D to fly, Q / E down and up, hold the right mouse button to look, Shift faster, F to come back"), 5.f);
	}
	else
	{
		bOverhead = false;
		AddressView(false);
		CamPos = FreePos; // (and glide back from there)
	}
}

// Move (forward, right, up: -1..1) and look (degrees) this frame
// (the free view's lowest: about eye height over the ground - lower, it went down among the blades and
// the ground's texture filled the screen)
static TAutoConsoleVariable<float> CVarFreeMinM(TEXT("OTG.Camera.MinHeight"), 1.5f, TEXT("The free view's lowest over the ground, metres"));

void FOTGRoundCamera::FreeFly(float Dt, const FVector& Move, const FVector2D& Look, bool bFast)
{
	if (!bFreeView) return;
	FreeRot.Yaw += Look.X;
	FreeRot.Pitch = bOverhead ? -90.0 : FMath::Clamp(FreeRot.Pitch + Look.Y, -85.0, 85.0);
	// (overhead: forward and right are level - the way the top of the screen points - so the keys
	// slide it across the course instead of diving it into the ground)
	const FRotationMatrix R(bOverhead ? FRotator(0, FreeRot.Yaw, 0) : FreeRot);
	// (faster the higher it is: a metre a second near the ground, tens of metres up high)
	const FVector C = Round->Data->WorldToCourse(FreePos);
	const double G = Round->Course.HeightAt(C.X, C.Z);
	const double Above = FMath::IsFinite(G) ? FMath::Max(1.0, (FreePos.Z - Round->Data->CourseToWorld(FVector(C.X, G, C.Z)).Z) / 100.0) : 30.0;
	const double Speed = FMath::Clamp(Above * 120.0, 400.0, 9000.0) * (bFast ? 6.0 : 1.0);
	FreePos += (R.GetUnitAxis(EAxis::X) * Move.X + R.GetUnitAxis(EAxis::Y) * Move.Y + FVector::UpVector * Move.Z) * Speed * Dt;
	if (FMath::IsFinite(G))
	{
		const double MinZ = Round->Data->CourseToWorld(FVector(C.X, G, C.Z)).Z + FMath::Max(0.4f, CVarFreeMinM.GetValueOnGameThread()) * 100.0;
		if (FreePos.Z < MinZ) FreePos.Z = MinZ;
	}
	// (nor under the water: AOTGRuntimeCourse::WaterTopAt)
	for (TActorIterator<AOTGRuntimeCourse> It(Round->GetWorld()); It; ++It) { FreePos.Z = FMath::Max(FreePos.Z, It->WaterTopAt(FreePos) + 40); break; }
	if (Cam) Cam->SetActorLocationAndRotation(FreePos, FreeRot);
}

// (how high the overhead view starts over the ground: enough to see a green and its bunkers whole)
static TAutoConsoleVariable<float> CVarOverheadM(TEXT("OTG.Camera.OverheadHeight"), 70.f, TEXT("How high over the ground the overhead view starts, metres"));

void FOTGRoundCamera::SetOverhead(bool bOn)
{
	if (bOn == (bFreeView && bOverhead)) return;
	if (!bFreeView) ToggleFreeView();
	if (!Round->Data) return;
	const UOTGCourseData* D = Round->Data;
	// the ground's height (world) under a world point; NaN off the course
	auto GroundZ = [&](const FVector& W) {
		const FVector C = D->WorldToCourse(W);
		const double G = Round->Course.HeightAt(C.X, C.Z);
		return FMath::IsFinite(G) ? D->CourseToWorld(FVector(C.X, G, C.Z)).Z : G;
	};
	if (bOn)
	{
		// over the ground it looked at: where its line meets the ground (stepped along it), or a little
		// ahead when it looked up at the sky
		const FVector Fwd = FreeRot.Vector();
		FVector Target = FreePos + Fwd.GetSafeNormal2D() * 3000.0;
		for (double T = 200.0; T < 60000.0; T += 200.0)
		{
			const FVector P = FreePos + Fwd * T;
			const double Z = GroundZ(P);
			if (FMath::IsFinite(Z) && P.Z <= Z) { Target = P; break; }
		}
		const double Gz = GroundZ(Target);
		FreePos = FVector(Target.X, Target.Y, (FMath::IsFinite(Gz) ? Gz : FreePos.Z) + FMath::Max(10.f, CVarOverheadM.GetValueOnGameThread()) * 100.0);
		bOverhead = true;
		FreeRot = FRotator(-90.0, FreeRot.Yaw, 0);
		Round->HudView.Toast(TEXT("Overhead: W A S D to slide across, Q / E lower and higher, hold the right mouse button to turn, F to come back"), 5.f);
	}
	else
	{
		// (tilted back up where it is, looking ahead and down at what it was over)
		bOverhead = false;
		FreeRot = FRotator(-50.0, FreeRot.Yaw, 0);
		const double Gz = GroundZ(FreePos);
		if (FMath::IsFinite(Gz))
		{
			const double Above = FMath::Max(500.0, FreePos.Z - Gz);
			FreePos -= FRotator(0, FreeRot.Yaw, 0).Vector() * Above / FMath::Tan(FMath::DegreesToRadians(50.0));
		}
	}
	FreeFly(0.f, FVector::ZeroVector, FVector2D::ZeroVector, false);   // (kept off the ground and water, put there)
}

// ------------------------------------------------------------------ wet ground

static TAutoConsoleVariable<float> CVarWxWetLook(TEXT("OTG.Weather.WetLook"), 0.4f, TEXT("How far the ground's material goes wet in rain (x MPC_Weather's Wet: darker and glossier; at 1 the turf's sheen mirrored a storm's blue-grey sky and read navy)"));

// How wet the course is (MPC_Weather's Wet: the ground's material darker and glossier): in rain it
// soaks in over a minute or so - more in heavier rain - and once it stops dries over several. A
// round that starts in rain starts wet.
void FOTGRoundRain::UpdateWet(float Dt)
{
	const float Target = float(FMath::Clamp(Round->Weather.RainMm / 3.0, 0.0, 1.0)) * (Round->Weather.RainMm > 0.05 ? 1.f : 0.f);
	if (Wet < 0) Wet = Target;
	else if (Target > Wet) Wet = FMath::Min(Target, Wet + Dt / 60.f);
	else if (Wet > Target)
	{
		// The free water evaporates first. Shaded, humid conditions leave a
		// longer tail of damp turf. Only the visual wetness changes.
		const auto& Wx=Round->Weather;
		double Elev=42.,Az=0.;
		if (Round->SunHour>=0.) Round->SunAt(Round->SunHour,Elev,Az);
		const double Sun=FMath::SmoothStep(0.,50.,Elev)*(1.-.84*Wx.Cloud);
		const double DryAir=FMath::Clamp(1.-Wx.Humidity,0.,1.);
		const double Heat=FMath::SmoothStep(2.,32.,Wx.TempC);
		const double Rate=.22+.68*Sun+.39*DryAir+.3*Heat+.025*FMath::Min(22.,Wx.WindMph);
		Wet=FMath::Max(Target,Wet-float(Dt*Rate*(.36+.88*Wet)/300.));
	}
	if (!Round->WeatherMPC) Round->WeatherMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/OpenTeeGolf/Game/MPC_Weather.MPC_Weather"));
	if (Round->WeatherMPC)
	{
		const float WetLook = Wet * FMath::Max(0.f, CVarWxWetLook.GetValueOnGameThread());
		UKismetMaterialLibrary::SetScalarParameterValue(Round, Round->WeatherMPC, TEXT("Wet"), WetLook);
		const float Beads = Dew * (1.f - Wet);
		if (Round->WeatherMPC->GetScalarParameterByName(TEXT("Dew")))
			UKismetMaterialLibrary::SetScalarParameterValue(Round, Round->WeatherMPC, TEXT("Dew"), Beads);
		// (Greensward's grass, the rough: as wet - season, dryness and snow as it grows)
		if (!Round->GsMPC) Round->GsMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Greensward/Materials/MPC_Greensward.MPC_Greensward"));
		if (Round->GsMPC) UKismetMaterialLibrary::SetVectorParameterValue(Round, Round->GsMPC, TEXT("Environment"), FLinearColor(0.f, 0.f, 0.f, WetLook + .16f*Beads));
		UKismetMaterialLibrary::SetScalarParameterValue(Round, Round->WeatherMPC, TEXT("Rain"), Round->Weather.RainMm > 0.05 ? float(FMath::Clamp(0.25 + Round->Weather.RainMm / 6.0, 0.0, 1.0)) : 0.f);
		// Older material builds only have Wet and Rain.
		if (Round->WeatherMPC->GetScalarParameterByName(TEXT("Overcast")))
		{
			const double Cover = Round->Weather.RainMm > .05 ? 1. : Round->Weather.Cloud;
			UKismetMaterialLibrary::SetScalarParameterValue(Round, Round->WeatherMPC, TEXT("Overcast"), float(FMath::SmoothStep(.45, .95, Cover)));
		}
	}
}

// The rain away from the camera. No curtains: sheets at a fixed distance read as a wall standing
// across the hole; far rain is the height fog's (thicker in rain, ApplySky), which greys the far end
// of a hole smoothly with distance. Here: splashes where the drops hit hard ground in front of the
// camera - paths (little crowns, a fifth of a second each: three streaks fanning up and out, with the
// rain's own material) and, softer and lower, bunker sand. Grass, greens and rough take the rain
// without a splash (their wetness is MPC_Weather's).
void FOTGRoundRain::UpdateRainFar(float Dt, double Mm)
{
	const bool bOn = Mm > 0.05 && Round->Camera.Cam && Round->Data && RainMat;
	if (!bOn)
	{
		if (SplashVerts) { RainMesh->ClearMeshSection(1); SplashVerts = 0; }
		Splashes.Reset();
		return;
	}
	// ---- splashes: as many as the rain is heavy, on the ground ahead (in a fan 3 to 18 m out)
	const FVector Fwd = Round->Camera.Cam->GetActorForwardVector().GetSafeNormal2D();
	SplashCarry += float(FMath::Min(Mm, 10.0) * 70.0 * Dt);
	while (SplashCarry >= 1.f)
	{
		SplashCarry -= 1.f;
		if (Splashes.Num() >= 500) continue;
		const double D = 300.0 + FMath::Sqrt(FMath::FRand()) * 1500.0;
		FVector P = Round->Camera.EyePos() + Fwd.RotateAngleAxis(FMath::FRandRange(-65.f, 65.f), FVector::UpVector) * D;
		const FVector C = Round->Data->WorldToCourse(P);
		// (only where a drop would splash: a path's hard top; sand a small low puff; anything grown none)
		const otg::Surface Su = Round->Course.SurfaceAt(C.X, C.Z);
		float Size;
		if (Su == otg::Surface::Path) Size = FMath::FRandRange(0.7f, 1.4f);
		else if (Su == otg::Surface::Sand) Size = FMath::FRandRange(0.3f, 0.5f);
		else continue;
		P.Z = Round->World(otg::V3{ C.X, Round->Course.HeightAt(C.X, C.Z), C.Z }).Z + 0.5;
		Splashes.Add({ P, 0.f, Size });
	}
	TArray<FVector> V;
	TArray<int32> T;
	TArray<FVector2D> UV;
	V.Reserve(Splashes.Num() * 12);
	for (int32 i = Splashes.Num() - 1; i >= 0; i--)
	{
		FOTGRoundRain::FSplash& S = Splashes[i];
		S.Age += Dt;
		if (S.Age > 0.2f) { Splashes.RemoveAtSwap(i); continue; }
		const float K = S.Age / 0.2f;
		const double Up = 6.0 * S.Size * FMath::Sin(PI * FMath::Min(1.f, K * 1.4f)), Out = 4.0 * S.Size * K;
		const FVector ToCam = (Round->Camera.EyePos() - S.P).GetSafeNormal();
		for (int32 k = 0; k < 3; k++)
		{
			const FVector Dir = FVector(FMath::Cos(k * 2.1 + i), FMath::Sin(k * 2.1 + i), 0);
			const FVector A = S.P, Bp = S.P + Dir * Out + FVector(0, 0, Up);
			const FVector Side = FVector::CrossProduct((Bp - A).GetSafeNormal(), ToCam).GetSafeNormal() * 0.3;
			const int32 B = V.Num();
			V.Append({ Bp - Side, Bp + Side, A - Side, A + Side });
			UV.Append({ FVector2D(0, 0.3), FVector2D(1, 0.3), FVector2D(0, 1), FVector2D(1, 1) });
			T.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
		}
	}
	if (V.Num())
	{
		RainMesh->CreateMeshSection_LinearColor(1, V, T, TArray<FVector>(), UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		RainMesh->SetMaterial(1, RainMat);
	}
	else if (SplashVerts) RainMesh->ClearMeshSection(1);
	SplashVerts = V.Num();
}

// ------------------------------------------------------------------ the flag

// A cloth flag on the pole: hanging down in calm air, flying out downwind and rippling more the
// harder it blows (and a little with each gust)
void FOTGRoundFlag::UpdateFlag(float Dt)
{
	if (!FlagCloth || !Round->Data) return;
	FlagTime += Dt;
	double Mps, FromDeg;
	Round->HoleWind(Mps, FromDeg);
	const double Mph = Mps / 0.44704;
	// (gusting: the strength wanders a little)
	// Longer lulls and short gusts shared by the cloth, grass and tree
	// materials. Only change displacement, keeping animation phase continuous.
	const double Pulse=.5+.25*FMath::Sin(FlagTime*.67)+.16*FMath::Sin(FlagTime*1.37)+.09*FMath::Sin(FlagTime*2.73);
	// The wind slider preserves the gust range even at zero. Respect
	// HoleWind's calm cutoff before publishing motion to flag and foliage.
	const double Gust=Mps > 0.05 ? FMath::Max(0.,Round->Weather.GustMph-Round->Weather.WindMph)*Pulse*Pulse : 0.;
	const double S = FMath::Clamp((Mph + Gust) / 16.0, 0.0, 1.0);
	const double F = FMath::DegreesToRadians(FromDeg);
	// downwind, in the level (course (-sin, -cos) is world (-sin, +cos)); in calm air any way
	const FVector Down = Mps > 0.05 ? FVector(-FMath::Sin(F), FMath::Cos(F), 0) : FVector(1, 0, 0);
	// (and the same wind for the trees and grass: their materials read it from MPC_Wind - which way,
	// m/s with the gusts)
	if (!Round->WindMPC) Round->WindMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/OpenTeeGolf/Game/MPC_Wind.MPC_Wind"));
	if (Round->WindMPC) UKismetMaterialLibrary::SetVectorParameterValue(Round, Round->WindMPC, TEXT("Wind"), FLinearColor(Down.X, Down.Y, float((Mph + Gust) * 0.44704), 0.f));
	// (and the Megascans grasses': their own collection - which way the wind blows, in degrees, and
	// how hard; their pace left alone, as ours is: a pace that follows the gusts makes them jump)
	if (!Round->FabWindMPC) Round->FabWindMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Fab/MaterialParameterCollection/QMPC_GlobalFoliageActor.QMPC_GlobalFoliageActor"));
	if (Round->FabWindMPC)
	{
		const float K = float(FMath::Clamp((Mph + Gust) * 0.44704 / 12.0, 0.0, 1.0));
		UKismetMaterialLibrary::SetScalarParameterValue(Round, Round->FabWindMPC, TEXT("Wind Direction"), float(FMath::RadiansToDegrees(FMath::Atan2(Down.Y, Down.X))));
		UKismetMaterialLibrary::SetScalarParameterValue(Round, Round->FabWindMPC, TEXT("Wind Strength Plants"), FMath::Lerp(.04f, 2.8f, K));
	}
	FlagPhase += Dt * FMath::Lerp(1.2, 7.5, S);
	// (this hole's flag, and every other hole's - their own way downwind, as hard - each a cloth)
	TArray<FVector> V, N;
	TArray<FVector2D> UV;
	TArray<int32> Tri;
	AddCloth(Round->World(Round->Pin()) + FVector(0, 0, Round->FlagTopCm), Mps > 0.05 ? Down : FVector(1, 0, 0), S, 0.0, V, N, UV, Tri);
	if (!bFlagMade)
	{
		FlagCloth->CreateMeshSection_LinearColor(0, V, Tri, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		FlagCloth->SetMaterial(0, Round->FlagMat);
		bFlagMade = true;
	}
	else FlagCloth->UpdateMeshSection_LinearColor(0, V, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>());
	if (!OtherCloth) return;
	V.Reset(); N.Reset(); UV.Reset(); Tri.Reset();
	for (int32 k = 0; k < Others.Num(); k++)
	{
		const double Fo = FMath::DegreesToRadians(Others[k].W);
		const FVector D = Mps > 0.05 ? FVector(-FMath::Sin(Fo), FMath::Cos(Fo), 0) : FVector(1, 0, 0);
		AddCloth(FVector(Others[k]), D, S, k * 1.7, V, N, UV, Tri);
	}
	if (!V.Num()) { if (OthersMade) { OtherCloth->ClearMeshSection(0); OthersMade = 0; } return; }
	if (OthersMade != Others.Num())
	{
		OtherCloth->CreateMeshSection_LinearColor(0, V, Tri, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		OtherCloth->SetMaterial(0, Round->FlagMat);
		OthersMade = Others.Num();
	}
	else OtherCloth->UpdateMeshSection_LinearColor(0, V, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>());
}

// One flag's cloth (front and back), added to the mesh: Top the top of its pole, Down the way the wind
// blows it (level), S how hard (0 calm, 1 flying straight out). The edge on the pole stays down the
// pole, as a flag's does, whatever the wind: in calm air the cloth hangs beside the pole in soft folds,
// its free end lower; as the wind rises it reaches out downwind, flattens and ripples, until in a
// strong wind it flies almost level. (Before, a calm flag was the flying one tipped down whole - the
// edge on the pole turned out sideways, the cloth standing off the pole like a board.)
void FOTGRoundFlag::AddCloth(const FVector& Top, const FVector& Down, double S, double PhaseOff, TArray<FVector>& V, TArray<FVector>& N, TArray<FVector2D>& UV, TArray<int32>& Tri) const
{
	const FVector Up = FVector::UpVector, Side = FVector::CrossProduct(Up, Down);
	const double L = Round->bMini ? 34 : 55, H = Round->bMini ? 22 : 36;   // cm
	const int32 NU = 12, NV = 6, First = V.Num();
	const double Lift = FMath::Pow(S, 0.8);
	const double Reach = FMath::Lerp(0.3, 0.98, Lift);                    // (how far out the free end is, of its length)
	const double Drop = L * FMath::Lerp(0.42, 0.14, Lift);                 // (and how much lower)
	const double Fold = 6.5 * FMath::Pow(1.0 - S, 1.5);                     // cm: the folds of a hanging flag
	const double Amp = FMath::Lerp(0.5, 9.0, S);
	const double Ph = FlagPhase + PhaseOff;
	for (int32 j = 0; j <= NV; j++)
		for (int32 i = 0; i <= NU; i++)
		{
			const double U = double(i) / NU, W = double(j) / NV;
			// ripples travelling out from the pole, growing toward the free end (and a quicker, smaller
			// flutter near it); barely a stir in calm air
			const double Wave = FMath::Sin(U * 7.0 - Ph + W * 0.8) * Amp * U + FMath::Sin(U * 13.0 - Ph * 1.7) * Amp * 0.3 * U
				+ FMath::Sin(U * 17.0 - Ph * 2.1 + W * 2.0) * Amp * 0.15 * U * U * S;
			// (hanging: gathered into folds across it, none at the pole, the lower part hanging a little closer in)
			const double Folds = Fold * FMath::Sin(U * PI * 4.0 + 0.6) * FMath::Sqrt(U);
			const double Out = U * L * Reach * (1.0 - (1.0 - Lift) * 0.25 * W);
			V.Add(Top + Down * Out + Side * (Wave + Folds) - Up * (W * H + FMath::Pow(U, 1.3) * Drop));
			UV.Add(FVector2D(U, W));
		}
	for (int32 j = 0; j < NV; j++)
		for (int32 i = 0; i < NU; i++)
		{
			const int32 A = First + j * (NU + 1) + i, B = A + 1, C = A + NU + 1, D = C + 1;
			Tri.Append({ A, C, B, B, C, D });
		}
	// normals from the grid
	N.SetNum(V.Num());
	for (int32 j = 0; j <= NV; j++)
		for (int32 i = 0; i <= NU; i++)
		{
			const FVector& P0 = V[First + j * (NU + 1) + FMath::Max(i - 1, 0)];
			const FVector& P1 = V[First + j * (NU + 1) + FMath::Min(i + 1, NU)];
			const FVector& Q0 = V[First + FMath::Max(j - 1, 0) * (NU + 1) + i];
			const FVector& Q1 = V[First + FMath::Min(j + 1, NV) * (NU + 1) + i];
			N[First + j * (NU + 1) + i] = FVector::CrossProduct(P1 - P0, Q1 - Q0).GetSafeNormal();
		}
	// the back: its own copy of the cloth, facing the other way and a hair behind (one surface shared
	// by both sides was lit as the front from behind, and the two fought in the shadows: a flicker)
	const int32 Nv = V.Num() - First, Ti = Tri.Num() - NU * NV * 6;
	for (int32 i = 0; i < Nv; i++)
	{
		const FVector P = V[First + i], Nn = N[First + i];
		const FVector2D T = UV[First + i];
		V.Add(P - Nn * 0.12); N.Add(-Nn); UV.Add(FVector2D(1.0 - T.X, T.Y));   // (turned round: a mod's flag reads the right way from both sides)
	}
	for (int32 t = Ti; t < Ti + NU * NV * 6; t += 3)
	{
		Tri.Add(Tri[t] + Nv); Tri.Add(Tri[t + 2] + Nv); Tri.Add(Tri[t + 1] + Nv);
	}
}

// ------------------------------------------------------------------ the weather, changed in the round

void AOTGRound::ToggleWeatherPanel()
{
	if (Online.FollowsWeather()) { HudView.Toast(TEXT("The host sets the weather in an online game"), 2.5f); return; }
	if (Hud) Hud->ShowWeatherPanel(!Hud->IsWeatherPanelShown());
}

void AOTGRound::ToggleGrassDesigner(int32 Tab)
{
	if (!Hud) return;
	// (online: everyone's course has to stay the same as the host's)
	if (Online.bOn) { HudView.Toast(TEXT("The course designer is off in an online game"), 2.5f); return; }
	const bool bShow = !Hud->IsDesignerShown();
	if (bShow)
	{
		AOTGRuntimeCourse* C = nullptr;
		for (TActorIterator<AOTGRuntimeCourse> It(GetWorld()); It; ++It) { C = *It; break; }
		TWeakObjectPtr<AOTGRound> Self(this);
		for (const TSharedPtr<SOTGTreeDesigner>& T : Hud->Designer()->TreeTabs())
		{
			T->OnChanged = [Self]() { if (Self.IsValid()) Self->RefreshTrees(); };
			T->OnShow = [Self](const FString& Kind) { if (Self.IsValid()) Self->ShowTree(Kind); };
			T->OnShowArea = [Self](const TArray<FVector2D>& Pts) { if (Self.IsValid()) Self->ShowArea(Pts); };
		}
		Hud->Designer()->GrassTab()->OnShow = [Self](const FString& Kind) { if (Self.IsValid()) Self->ShowGrass(Kind); };
		Hud->Designer()->BridgeTab()->OnChanged = [Self]() { if (Self.IsValid()) Self->RefreshBridges(); };
		Hud->Designer()->StructureTab()->OnChanged = [Self]() { if (Self.IsValid()) { Self->FillBallTrees(); Self->RefreshBridges(); } };   // (the trees: gone where one was put)
		Hud->Designer()->GroundTab()->OnChanged = [Self](const TMap<int32, int32>& Changed, bool bFinal) { if (Self.IsValid()) Self->GroundShaped(Changed, bFinal); };
		Hud->Designer()->GroundTab()->OnOverhead = [Self](bool bOn) { if (Self.IsValid()) Self->SetOverhead(bOn); };
		Hud->Designer()->GroundTab()->IsOverhead = [Self]() { return Self.IsValid() && Self->IsOverhead(); };
		Hud->Designer()->RoughTab()->OnChanged = [Self](bool bFinal) { if (Self.IsValid()) Self->SurfacesPainted(bFinal); };
		Hud->Designer()->MakeFlyover = [Self]() { return Self.IsValid() ? Self->Flyovers().DesignerPanel() : SNullWidget::NullWidget; };
		Hud->Designer()->Open(C);
		if (Tab >= 0) Hud->Designer()->ShowTab(Tab);
	}
	Hud->ShowDesigner(bShow);
}

void AOTGRound::RefreshTrees()
{
	if (!Data) return;
	// (the trees, bushes and rocks as the designer has them now - the trunks and rocks the collider's)
	FillBallTrees();
	BuildCollider();
}

void AOTGRound::ShowTree(const FString& Kind)
{
	AOTGRuntimeCourse* C = nullptr;
	for (TActorIterator<AOTGRuntimeCourse> It(GetWorld()); It; ++It) { C = *It; break; }
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector From = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	FVector Base;
	double H = 0;
	if (!C || !C->NearestTree(Kind, From, Base, H)) return;
	// (from the side you're on, far enough back to see it whole)
	const FVector Dir = (Base - From).GetSafeNormal2D();
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	if (Kind == TEXT("rock")) Camera.FreeLookAt(Base + FVector(0, 0, H * 0.3), FMath::Max(700.0, H * 4.0), FMath::Max(150.0, H * 0.8), Yaw);   // (a rock: closer, a little above it)
	else Camera.FreeLookAt(Base + FVector(0, 0, H * 0.5), FMath::Max(2000.0, H * 2.6), H * 0.15, Yaw);
}

void AOTGRound::ShowGrass(const FString& Kind)
{
	AOTGRuntimeCourse* C = nullptr;
	for (TActorIterator<AOTGRuntimeCourse> It(GetWorld()); It; ++It) { C = *It; break; }
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector From = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	FVector At;
	if (!C || !C->FindGrass(Kind, From, At)) { HudView.Toast(TEXT("None of it grows near here"), 3.f); return; }
	// (from the side you're on, low down at a few metres: as you'd see it walking up to it)
	const FVector Dir = (At - From).GetSafeNormal2D();
	const double Yaw = Dir.IsNearlyZero() ? Camera.FreeRot.Yaw : FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	Camera.FreeLookAt(At + FVector(0, 0, 30), 650, 170, Yaw);
}

// The free view flown to see these (course metres: a forest's outline) all at once: from the side
// you're on, up and back as far as they're wide
void AOTGRound::ShowArea(const TArray<FVector2D>& Pts)
{
	AOTGRuntimeCourse* C = nullptr;
	for (TActorIterator<AOTGRuntimeCourse> It(GetWorld()); It; ++It) { C = *It; break; }
	const UOTGCourseData* D = Data;
	if (!C || !D || !Pts.Num()) return;
	auto ToLevel = [&](const FVector2D& P) { return C->GetActorLocation() + FVector((P.X - D->HeightX0) * 100.0, (D->HeightZ1 - P.Y) * 100.0, (D->GroundAt(P.X, P.Y) - D->HeightBase) * 100.0); };
	FBox2D B(ForceInit);
	for (const FVector2D& P : Pts) B += P;
	const FVector Mid = ToLevel(B.GetCenter());
	const double R = FMath::Max(3000.0, B.GetExtent().Size() * 100.0);
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector From = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Mid - FVector(R, 0, 0);
	const FVector Dir = (Mid - From).GetSafeNormal2D();
	const double Yaw = Dir.IsNearlyZero() ? Camera.FreeRot.Yaw : FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	Camera.FreeLookAt(Mid, R * 1.5, R * 1.3, Yaw);
}

// ------------------------------------------------------------------ the ground shaped (the designer's Ground tab)

void AOTGRound::GroundShaped(const TMap<int32, int32>& Changed, bool bFinal)
{
	if (!Data) return;
	// the ball's ground: those samples as the course data has them now (all of it, if it's out of step)
	if (Course.heights.size() == size_t(Data->Heights.Num()))
	{
		for (const auto& P : Changed)
			if (Data->Heights.IsValidIndex(P.Key)) Course.heights[P.Key] = Data->Heights[P.Key];
	}
	else Data->FillPlayCourse(Course);
	if (!bFinal) return;
	// the stroke done: what the ball hits (the rocks stand on the lowest ground round them), the flag,
	// cups, tee and markers, the ball and the aim back on the ground, the slope grid drawn again
	Data->FillBridges(Course);   // (train tracks' beds follow the ground)
	BuildCollider();
	if (!bRange && !bMini && Data->Holes.IsValidIndex(HoleIndex)) PlaceHoleMarks();
	if (Phase == EPhase::Ready)
	{
		Ball = OnGround(Ball.x, Ball.z);
		PlaceBall(Ball);
		ShowAim();
	}
	SlopeGrid.Redraw();
}

double AOTGRound::BallGroundAt(double X, double Z) const
{
	return Course.GroundAt(X, Z);
}

SOTGGroundDesigner* AOTGRound::GroundDesigner() const
{
	return Hud && Hud->Designer() ? Hud->Designer()->GroundTab().Get() : nullptr;
}

void AOTGRound::DesignHover(const FVector& Origin, const FVector& Dir, bool bDown, bool bShift, float Dt)
{
	if (!Hud || !Hud->IsDesignerShown() || !Hud->Designer()->IsBrushShown()) return;
	Hud->Designer()->BrushHover(Origin, Dir, bDown, bShift, Dt);
}

bool AOTGRound::DesignWheel(int32 Dir, bool bCtrl)
{
	if (!Hud || !Hud->IsDesignerShown() || !Hud->Designer()->IsBrushShown()) return false;
	Hud->Designer()->BrushWheel(Dir, bCtrl);
	return true;
}

bool AOTGRound::DesignUndo(bool bRedo)
{
	if (!Hud || !Hud->IsDesignerShown() || !Hud->Designer()->HasUndo()) return false;
	Hud->Designer()->BrushUndo(bRedo);
	return true;
}

SOTGRoughDesigner* AOTGRound::RoughDesigner() const
{
	return Hud && Hud->Designer() ? Hud->Designer()->RoughTab().Get() : nullptr;
}

SOTGWaterDesigner* AOTGRound::WaterDesigner() const
{
	return Hud && Hud->Designer() ? Hud->Designer()->WaterTab().Get() : nullptr;
}

// ------------------------------------------------------------------ the deep rough painted (the designer's Deep rough tab)

void AOTGRound::LogSurfaceAt(double X, double Z) const
{
	if (!Data) return;
	UE_LOG(LogTemp, Display, TEXT("Surface at %.1f %.1f: the ball's %s, the course data's %s; the ball's lie now %s"), X, Z,
		UTF8_TO_TCHAR(otg::SurfaceName(Course.SurfaceAt(X, Z))), UTF8_TO_TCHAR(otg::SurfaceName(otg::Surface(Data->SurfaceCodeAt(X, Z)))), UTF8_TO_TCHAR(otg::SurfaceName(Lie)));
}

void AOTGRound::SurfacesPainted(bool bFinal)
{
	if (!Data) return;
	// the ball's surfaces as the course data has them now
	if (Course.surfaces.size() == size_t(Data->Surfaces.Num())) FMemory::Memcpy(Course.surfaces.data(), Data->Surfaces.GetData(), Data->Surfaces.Num());
	else Data->FillPlayCourse(Course);
	Data->FillStructures(Course);   // (the roads the player drew, over what's painted)
	if (!bFinal) return;
	// (a ball waiting to be hit: its lie read again - painted under it, it's in the deep rough now)
	if (Phase == EPhase::Ready && !bRange && !bMini && Lie != otg::Surface::Tee && Lie != otg::Surface::Green)
	{
		const otg::Surface Now = Course.SurfaceAt(Ball.x, Ball.z);
		if (Now != otg::Surface::None && Now != otg::Surface::Water && Now != otg::Surface::Oob && Now != Lie) { Lie = Now; HudView.UpdateHudInfo(); }
	}
}

bool AOTGRound::DesignClick(const FVector& Origin, const FVector& Dir)
{
	if (!Hud || !Hud->IsDesignerShown()) return false;
	FVector Ground;
	const bool bGround = GroundAlongRay(Origin, Dir, Ground);
	return Hud->Designer()->WorldClick(Origin, Dir, bGround, Ground);
}

void AOTGRound::DesignClickAt(double FX, double FY)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	int32 W = 0, H = 0;
	PC->GetViewportSize(W, H);
	FVector Origin, Dir;
	if (!PC->DeprojectScreenPositionToWorld(FX * W, FY * H, Origin, Dir)) return;
	// (clicked first: a Shipping build leaves out the log, its arguments and all)
	const bool bUsed = DesignClick(Origin, Dir);
	UE_LOG(LogTemp, Display, TEXT("Design click at %.2f %.2f: %s"), FX, FY, bUsed ? TEXT("used") : TEXT("not used"));
}

void AOTGRound::EditPicked(const FString& Field, const FString& Value)
{
	if (Hud && Hud->Designer()) Hud->Designer()->Trees()->EditPicked(Field, Value);
}

void AOTGRound::SetDesignTool(int32 Tool)
{
	if (Hud && Hud->Designer()) Hud->Designer()->Trees()->SetTool(Tool);
}

void AOTGRound::SetBridgeTool(int32 Tool)
{
	if (Hud && Hud->Designer()) Hud->Designer()->BridgeTab()->SetTool(Tool);
}

void AOTGRound::EditBridge(const FString& Field, const FString& Value)
{
	if (Hud && Hud->Designer()) Hud->Designer()->BridgeTab()->EditPicked(Field, Value);
}

void AOTGRound::AddBridgeAt(double AX, double AZ, double BX, double BZ)
{
	if (Hud && Hud->Designer()) Hud->Designer()->BridgeTab()->AddAt(AX, AZ, BX, BZ);
}

void AOTGRound::AddWallAt(double AX, double AZ, double BX, double BZ, const FString& Look)
{
	if (Hud && Hud->Designer()) Hud->Designer()->BridgeTab()->AddWallAt(AX, AZ, BX, BZ, Look);
}

void AOTGRound::AddStructure(const FString& What, const TArray<FVector2D>& Pts)
{
	if (Hud && Hud->Designer()) Hud->Designer()->StructureTab()->TestAdd(What, Pts);
}

void AOTGRound::EditStructure(const FString& Field, const FString& Value)
{
	if (Hud && Hud->Designer()) Hud->Designer()->StructureTab()->TestEdit(Field, Value);
}

void AOTGRound::WeatherChanged()
{
	Changing.WxBlend = 1.f;   // (the player's change: any change under way stops)
	PlaceCourseMarks();       // (the other holes' flags turned to the new wind)
	Scene.ApplyWeatherToScene();
	// (the caddie's pick in the new wind, while the player hasn't picked a club of their own)
	if (Data && Turns.Game && Phase == EPhase::Ready && !bClubPicked && !bRange && !bMini && !Replay.bWatch) AutoClub();
	if (Data && Turns.Game && Phase == EPhase::Ready && !bAimPicked && otg::prefs::CaddieAim() && !OnGreen()) { CaddieAim(); ShowAim(); }
	HudView.UpdateHudInfo();
	HudView.UpdateWindBox();
}

void AOTGRound::SetWeatherKey(const FString& Key)
{
	Setup_.Weather = Key;
	SetupWeather();   // (live: fetched again)
	WeatherChanged();
}

void AOTGRound::SetWindMph(double Mph)
{
	Weather.GustMph = Mph + FMath::Max(0.0, Weather.GustMph - Weather.WindMph);
	Weather.WindMph = Mph;
	WeatherChanged();
}

// The wind's direction against the hole (0: into you from the green, 90: from the right, 180: behind)
void AOTGRound::SetWindFrom(double RelDeg)
{
	Weather.bRelative = true;
	for (double& R : WindRel) R = RelDeg;
	WeatherChanged();
}

void AOTGRound::SetCloud(double Cloud) { Weather.Cloud = FMath::Clamp(Cloud, 0.0, 1.0); WeatherChanged(); }
void AOTGRound::SetRain(double Mm) { Weather.RainMm = FMath::Max(0.0, Mm); WeatherChanged(); }
void AOTGRound::SetFog(double Fog) { Weather.Fog = FMath::Clamp(Fog, 0.0, 1.0); WeatherChanged(); }
void AOTGRound::SetTemp(double C) { Weather.TempC = C; WeatherChanged(); }

void AOTGRound::SetSunHour(double Hour)
{
	SunHour = Hour < 0 ? -1.0 : FMath::Clamp(Hour, 5.5, 19.5);
	Scene.ApplyLook();
	WeatherChanged();   // (the weather's dimming works from the look's light)
}

// Where the sun is at a time of day (local sun time, hours) for the course's latitude, on a
// midsummer day (golf's season, and daylight from dawn to dusk whenever you play):
// its height above the horizon and its bearing from north, degrees (the usual formulas: the sun's
// declination for the day of the year, the hour angle from noon)
void AOTGRound::SunAt(double Hour, double& ElevDeg, double& AzDeg) const
{
	const double Lat = FMath::DegreesToRadians(Data ? Data->Latitude : 40.0);
	const int32 Day = 172;   // (21 June)
	const double Dec = FMath::DegreesToRadians(23.44 * FMath::Sin(FMath::DegreesToRadians(360.0 / 365.0 * (284 + Day))));
	const double H = FMath::DegreesToRadians(15.0 * (Hour - 12.0));
	const double SinE = FMath::Sin(Lat) * FMath::Sin(Dec) + FMath::Cos(Lat) * FMath::Cos(Dec) * FMath::Cos(H);
	ElevDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SinE, -1.0, 1.0)));
	const double Az = FMath::Atan2(FMath::Sin(H), FMath::Cos(H) * FMath::Sin(Lat) - FMath::Tan(Dec) * FMath::Cos(Lat));
	AzDeg = FMath::Fmod(FMath::RadiansToDegrees(Az) + 180.0 + 360.0, 360.0);
}

double AOTGRound::WindFromRelative() const
{
	double Mps, FromDeg;
	HoleWind(Mps, FromDeg);
	const FOTGHole& H = Hole();
	const otg::V3 T = TeeOf(H, TeeName);
	const double Ref = FMath::RadiansToDegrees(FMath::Atan2(H.GreenCenter.X - T.x, H.GreenCenter.Z - T.z));
	return FMath::Fmod(FromDeg - Ref + 720.0, 360.0);
}

namespace
{
	constexpr int32 RingSeg = 120;   // (the pieces a splash's ring is drawn in)
	// How long a splash's rings last (s): the harder the splash, the longer
	float RingLife(const FOTGRoundWaterFx::FRipple& R) { return 2.4f + 0.5f * R.Strength; }
	// How far out its waves can be seen by then (cm)
	double WaveReach(const FOTGRoundWaterFx::FRipple& R, double Age) { return 3.0 * R.Hollow + 110.0 * Age; }
	TAutoConsoleVariable<float> CVarWaveHeight(TEXT("OTG.Look.WaveHeight"), 1.f, TEXT("How high a splash's waves are (1: as water goes)"));
}

// ------------------------------------------------------------------ a ball into the water
// Tidewright's water takes nothing thrown into it (its ripples are its own simulation's), so the
// game draws it: the splash (NS_WaterSplash: a crown of drops leaning the way the ball was going, a jet,
// and fine spray), then the water itself moving: a hollow that closes and sends a swell out over the pond, as a
// stone dropped in one does (otg::splash::WaveAt), and a small ring where each of the bigger drops comes down.
// All of it by the ball's speed and angle (OTGSplash.h): a chip plops, a drive throws up a crown. The waves are
// drawn with M_WaterRing: the picture of the water there, bent by them. (The rain's rings are M_Rain.)
// OTG.Look.Ripple splashes in front of the camera (testing).
void FOTGRoundWaterFx::AddRipple(const FVector& WorldAt, const FVector& Mps)
{
	FVector P = WorldAt;
	const AOTGRuntimeCourse* Course = nullptr;
	for (TActorIterator<AOTGRuntimeCourse> It(Round->GetWorld()); It; ++It)
	{
		const double Top = It->WaterTopAt(P);
		if (Top > -1e9) { P.Z = Top + 2.0; Course = *It; }
		break;
	}
	// (the water ends where the bank comes up through it)
	auto Wet = [&](const FVector& At) {
		return !Course || P.Z > Course->GroundTopAt(At) + 3.0;
	};
	const double Speed = Mps.Size();
	const FVector Along = Mps.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	const double Angle = FMath::RadiansToDegrees(FMath::Atan2(FMath::Max(0.0, -Mps.Z), Mps.Size2D()));
	const otg::splash::FShape Shape = otg::splash::ShapeFor(Speed, Angle);
	const otg::splash::FRings Rings = otg::splash::RingsFor(Speed, Shape);
	FRipple R;
	R.P = P;
	R.Hollow = float(Rings.Hollow);
	R.Turn = FMath::FRandRange(0.f, 2.f * PI);
	R.Strength = float(Rings.Strength);
	for (int32 i = 0; i < Rings.Drops; i++)
	{
		const double A = FMath::FRandRange(0.0, 2 * PI), Out = FMath::Lerp(1.6 * Rings.Hollow, FMath::Max(Rings.DropRadius, 5.0 * Rings.Hollow), FMath::FRand());   // (clear of the hollow, which swallows the rest)
		FRainRing D;
		D.P = P + FVector(FMath::Cos(A), FMath::Sin(A), 0) * Out + Along * Shape.Lean * 0.5 * Out;
		D.Age = -float(Rings.DropStart + FMath::FRand() * Rings.DropLife);
		D.Size = FMath::FRandRange(0.4f, 1.0f);
		if (Wet(D.P)) R.Drops.Add(D);
	}
	if (Course)
	{
		// as far as its rings get in their life
		const double Far = WaveReach(R, RingLife(R));
		R.Shore.Init(float(Far), RingSeg);
		for (int32 s = 0; s < RingSeg; s++)
		{
			const double A = 2 * PI * s / RingSeg;
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0);
			for (double Out = 20.0; Out < Far; Out += 15.0)
				if (!Wet(P + D * Out)) { R.Shore[s] = float(Out); break; }
		}
	}
	Ripples.Add(MoveTemp(R));
	UE_LOG(LogTemp, Display, TEXT("Ball in the water: %.1f m/s, %.0f degrees down, at %s"), Speed, Angle, *P.ToCompactString());
	if (!SplashFx || Speed < otg::splash::SplashMinMps) return;
	UNiagaraComponent* Fx = UNiagaraFunctionLibrary::SpawnSystemAtLocation(Round->GetWorld(), SplashFx, P, FRotator::ZeroRotator, FVector::OneVector, true, false, ENCPoolMethod::AutoRelease);
	if (!Fx) return;
	Fx->SetCastShadow(false);
	Fx->SetVisibleInRayTracing(false);
	Fx->SetVariableFloat(TEXT("User.CrownCount"), float(Shape.CrownCount));
	Fx->SetVariableFloat(TEXT("User.CrownSpeed"), float(Shape.CrownSpeed));
	Fx->SetVariableFloat(TEXT("User.Lean"), float(Shape.Lean));
	Fx->SetVariableFloat(TEXT("User.FineSprayCount"), float(Shape.FineSprayCount));
	Fx->SetVariableFloat(TEXT("User.FineSpraySpeed"), float(Shape.FineSpraySpeed));
	Fx->SetVariableFloat(TEXT("User.JetCount"), float(Shape.JetCount));
	Fx->SetVariableFloat(TEXT("User.JetSpeed"), float(Shape.JetSpeed));
	Fx->SetVariableVec3(TEXT("User.Direction"), Along);
	double WindMps, FromDeg;
	Round->HoleWind(WindMps, FromDeg);
	const double F = FMath::DegreesToRadians(FromDeg);
	Fx->SetVariableVec3(TEXT("User.Wind"), FVector(-FMath::Sin(F), FMath::Cos(F), 0) * WindMps);
	Fx->Activate(true);
}

// How fast the ball was going T seconds into a shot, by its path either side of then (in m/s, the level's axes)
FVector FOTGRoundWaterFx::PathMps(const otg::ShotResult& Res, double T) const
{
	const std::vector<otg::PathPoint>& Pts = Res.points;
	for (int32 n = int32(Pts.size()) - 1; n > 0; n--)
	{
		const otg::PathPoint& A = Pts[n - 1];
		const otg::PathPoint& B = Pts[n];
		if (B.t - A.t < 1e-3 || (A.t >= T && n > 1)) continue;
		return (Round->World(otg::V3{ B.x, B.y, B.z }) - Round->World(otg::V3{ A.x, A.y, A.z })) / (100.0 * (B.t - A.t));
	}
	return FVector::ZeroVector;
}

void FOTGRoundWaterFx::BallIn(const otg::ShotResult& Res)
{
	FVector At = Round->World(Res.rest);
	double T = Res.points.empty() ? 0.0 : Res.points.back().t;
	// (the shot ends on the pond's bed, metres past where a deep pond's surface took the ball: splash where its path
	// came down through that surface)
	for (TActorIterator<AOTGRuntimeCourse> It(Round->GetWorld()); It; ++It)
	{
		const double Top = It->WaterTopAt(At);
		for (int32 n = Top > -1e9 ? int32(Res.points.size()) - 1 : 0; n > 0; n--)
		{
			const otg::PathPoint& A = Res.points[n - 1];
			const otg::PathPoint& B = Res.points[n];
			const FVector PA = Round->World(otg::V3{ A.x, A.y, A.z }), PB = Round->World(otg::V3{ B.x, B.y, B.z });
			if (PA.Z < Top || PB.Z >= Top) continue;
			const double F = (PA.Z - Top) / FMath::Max(PA.Z - PB.Z, 1e-3);
			UE_LOG(LogTemp, Verbose, TEXT("Ball in the water: %.0f cm short of where it stopped, %.0f cm down"), FVector::Dist2D(FMath::Lerp(PA, PB, F), At), Top - At.Z);
			At = FMath::Lerp(PA, PB, F);
			T = FMath::Lerp(A.t, B.t, F);
			break;
		}
		break;
	}
	AddRipple(At, PathMps(Res, T));
}

// Rain on the water: where the drops land, small rings - a couple of centimetres growing to a
// hand's width in under a second, one and a fainter one inside it - scattered over the water ahead
// of the camera out to 35 m, as many as the rain is hard (drizzle a few a second on a pond, heavy
// rain dozens). Only on open water (AOTGRuntimeCourse::OpenWaterAt), at most RainRingMax at once;
// further off a ring's line is drawn wider, so it doesn't break up into flicker.
namespace
{
	constexpr float RainRingLife = 0.75f;
	constexpr int32 RainRingMax = 400;
}

void FOTGRoundWaterFx::SpawnRainRings(float Dt)
{
	const double Mm = Round->Weather.RainMm;
	APlayerController* PC = Round->GetWorld() ? Round->GetWorld()->GetFirstPlayerController() : nullptr;
	if (Mm <= 0.05 || !PC || !PC->PlayerCameraManager) { RainRingCarry = 0; return; }
	AOTGRuntimeCourse* Built = nullptr;
	for (TActorIterator<AOTGRuntimeCourse> It(Round->GetWorld()); It; ++It) { Built = *It; break; }
	if (!Built) return;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const double Yaw = PC->PlayerCameraManager->GetCameraRotation().Yaw;
	// (spots tried a second: 300 a mm of rain an hour, most of them on dry ground)
	RainRingCarry += Dt * float(FMath::Min(Mm, 10.0) * 300.0);
	int32 Tries = FMath::FloorToInt(RainRingCarry);
	RainRingCarry -= Tries;
	Tries = FMath::Min(Tries, 60);
	for (int32 n = 0; n < Tries && RainRings.Num() < RainRingMax; n++)
	{
		// (even over the ground: a sector 50 degrees either side of the view, 2 to 35 m out)
		const double Dist = FMath::Sqrt(FMath::FRandRange(0.0033, 1.0)) * 3500.0;
		const double A = FMath::DegreesToRadians(Yaw + FMath::FRandRange(-50.0, 50.0));
		const FVector At = Eye + FVector(FMath::Cos(A), FMath::Sin(A), 0) * Dist;
		const double Top = Built->OpenWaterAt(At);
		if (Top < -1e9 || Top > Eye.Z) continue;
		FOTGRoundWaterFx::FRainRing R;
		R.P = FVector(At.X, At.Y, Top + 1.0);
		R.Size = FMath::FRandRange(0.7f, 1.3f);
		R.Width = float(FMath::Max(0.6, FVector::Dist(Eye, R.P) * 0.0012));
		RainRings.Add(R);
	}
}

void FOTGRoundWaterFx::UpdateRipples(float Dt)
{
	// (the splash loaded as the round starts, not as the first ball goes in)
	if (!bSplashAsked)
	{
		bSplashAsked = true;
		SplashFx = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/OpenTeeGolf/Game/NS_WaterSplash.NS_WaterSplash"));
		if (!SplashFx) UE_LOG(LogTemp, Warning, TEXT("No NS_WaterSplash (make_splash.py): a ball into the water makes rings only"));
	}
	SpawnRainRings(Dt);
	if (!Ripples.Num() && !RainRings.Num() && !RippleMesh) return;
	if (!RippleMesh)
	{
		RippleMesh = NewObject<UProceduralMeshComponent>(Round);
		RippleMesh->SetupAttachment(Round->RootComponent);
		RippleMesh->SetUsingAbsoluteLocation(true);
		RippleMesh->SetUsingAbsoluteRotation(true);
		RippleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RippleMesh->SetCastShadow(false);
		RippleMesh->bVisibleInRayTracing = false;
		RippleMesh->RegisterComponent();
		RippleMesh->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		RippleMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/M_WaterRing.M_WaterRing"));
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/M_Rain.M_Rain")))
		{
			// (the rain's rings, their own: much darker - unlit, in the dim light of a rainy day the
			// camera's exposure made them chalk-white whatever their opacity)
			RainRingMat = UMaterialInstanceDynamic::Create(M, Round);
			RainRingMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.16f, 0.18f, 0.2f, 1));
			RainRingMat->SetScalarParameterValue(TEXT("Opacity"), 0.3f);
		}
	}
	TArray<FVector> V; TArray<int32> T; TArray<FVector2D> UV;
	TArray<FVector> N; TArray<FLinearColor> Shown;
	auto Quad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D, float Fade) {
		const int32 I = V.Num();
		V.Append({ A, B, C, D });
		UV.Append({ FVector2D(0, Fade), FVector2D(1, Fade), FVector2D(0, Fade), FVector2D(1, Fade) });
		T.Append({ I, I + 2, I + 1, I + 1, I + 2, I + 3 });
	};
	// A drop's own small ring: flat but for its normals, which bend the water's picture (M_WaterRing)
	auto Ring = [&](const FVector& P, double Rad, double W, float Fade, int32 Seg) {
		constexpr int32 Across = 8;
		const int32 I = V.Num();
		for (int32 s = 0; s <= Seg; s++)
		{
			const double A = 2 * PI * (s % Seg) / Seg;
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0);
			for (int32 k = 0; k <= Across; k++)
			{
				const double U = 2.0 * k / Across - 1.0;   // -1 its inside, 0 the crest, 1 its outside
				V.Add(P + D * FMath::Max(0.0, Rad + U * W));
				N.Add((FVector::UpVector + D * FMath::Sin(PI * U) * 0.2 * Fade).GetSafeNormal());
				UV.Add(FVector2D(V.Last() - P) * 0.1);
				Shown.Add(FLinearColor(0, 0, 0, float(1.0 - U * U)));
			}
		}
		for (int32 s = 0; s < Seg; s++)
			for (int32 k = 0; k < Across; k++)
			{
				const int32 A = I + s * (Across + 1) + k, B = A + Across + 1;
				T.Append({ A, B, A + 1, A + 1, B, B + 1 });
			}
	};
	// The water moving after the splash: a round sheet of it, its height the wave's (otg::splash::WaveAt), a little out of
	// round and uneven as real ones are, dying out at the shore
	struct FCell { double Off; int32 A, B, C, D; };
	TArray<FCell> Cells;
	const FVector Eye = Round->Camera.Cam ? Round->Camera.EyePos() : FVector::ZeroVector;
	auto Waves = [&](const FRipple& R) {
		constexpr int32 Out = 70;
		const double Far = WaveReach(R, R.Age), DR = Far / Out;
		TArray<double> H; H.SetNumUninitialized(Out + 1);
		otg::splash::WaveAt(R.Age, R.Hollow, Far * 1.1, H);
		const double Left = FMath::Clamp((RingLife(R) - R.Age) / (0.45 * RingLife(R)), 0.0, 1.0) * CVarWaveHeight.GetValueOnGameThread();
		TArray<double> Z; Z.SetNumUninitialized((Out + 1) * RingSeg);
		for (int32 s = 0; s < RingSeg; s++)
		{
			const double A = 2 * PI * s / RingSeg;
			const double Round1 = 1.0 + 0.03 * FMath::Sin(3 * A + R.Turn) + 0.018 * FMath::Sin(7 * A - 2 * R.Turn);
			const double Even = 1.0 + 0.16 * FMath::Sin(2 * A + 3 * R.Turn) + 0.12 * FMath::Sin(5 * A - R.Turn) + 0.1 * FMath::Sin(13 * A + 5 * R.Turn) + 0.08 * FMath::Sin(21 * A - 4 * R.Turn);
			for (int32 k = 0; k <= Out; k++)
			{
				const double X = FMath::Min(k * Round1 / 1.1, double(Out) - 1e-6);
				const int32 I = int32(X);
				double Up = FMath::Lerp(H[I], H[I + 1], X - I) * Left * FMath::Lerp(1.0, Even, FMath::Square(FMath::Min(1.0, k * DR / (2.5 * R.Hollow)))) * FMath::Min(1.0, (Out - k) / 8.0);
				if (R.Shore.Num() == RingSeg) Up *= FMath::Clamp((R.Shore[s] - k * DR) / 25.0, 0.0, 1.0);
				Z[s * (Out + 1) + k] = Up;
			}
		}
		const int32 I0 = V.Num();
		for (int32 s = 0; s < RingSeg; s++)
		{
			const double A = 2 * PI * s / RingSeg;
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0), Along(-D.Y, D.X, 0);
			const double* Row = &Z[s * (Out + 1)];
			const double* Next = &Z[((s + 1) % RingSeg) * (Out + 1)];
			const double* Prev = &Z[((s + RingSeg - 1) % RingSeg) * (Out + 1)];
			for (int32 k = 0; k <= Out; k++)
			{
				const double Slope = k == 0 ? 0.0 : (Row[FMath::Min(k + 1, Out)] - Row[k - 1]) / (2 * DR);
				const double Turn = k == 0 ? 0.0 : (Next[k] - Prev[k]) / (2 * k * DR * 2 * PI / RingSeg);
				V.Add(R.P + D * (k * DR) + FVector(0, 0, Row[k]));
				N.Add((FVector::UpVector - D * Slope - Along * Turn).GetSafeNormal());
				UV.Add(FVector2D(D * (k * DR)) * 0.1 + FVector2D(R.Turn * 7.0, R.Turn * 3.0));
				Shown.Add(FLinearColor(0, 0, 0, float(FMath::SmoothStep(0.0, 0.025, FMath::Abs(Slope) + FMath::Abs(Turn) + FMath::Abs(Row[k]) * 0.02) * FMath::Min(1.0, (Out - k) / 6.0))));
			}
		}
		for (int32 s = 0; s < RingSeg; s++)
			for (int32 k = 0; k < Out; k++)
			{
				const int32 A = I0 + s * (Out + 1) + k, B = I0 + ((s + 1) % RingSeg) * (Out + 1) + k;
				Cells.Add({ FVector::DistSquared(V[A], Eye), A, B, A + 1, B + 1 });
			}
	};
	for (int32 i = Ripples.Num() - 1; i >= 0; i--)
	{
		Ripples[i].Age += Dt;
		for (FRainRing& D : Ripples[i].Drops) D.Age += Dt;
		// (a harder splash: longer till its rings are gone)
		if (Ripples[i].Age > RingLife(Ripples[i])) Ripples.RemoveAtSwap(i);
	}
	for (const FRipple& R : Ripples) Waves(R);
	// (the far side first: a crest hides what is behind it, and see-through things have no depth to do that by)
	Cells.Sort([](const FCell& A, const FCell& B) { return A.Off > B.Off; });
	for (const FCell& C : Cells) T.Append({ C.A, C.B, C.C, C.C, C.B, C.D });
	for (const FRipple& R : Ripples)
		for (const FRainRing& D : R.Drops)
			if (D.Age > 0.f && D.Age < RainRingLife)
				Ring(D.P, (1.5 + D.Age * 26.0) * D.Size, 2.0 + D.Age * 3.0, FMath::Square(1.f - D.Age / RainRingLife) * FMath::Clamp(D.Age * 12.f, 0.f, 1.f), 20);
	if (V.Num())
	{
		RippleMesh->CreateMeshSection_LinearColor(0, V, T, N, UV, Shown, TArray<FProcMeshTangent>(), false);
		if (RippleMat) RippleMesh->SetMaterial(0, RippleMat);
	}
	else if (RippleMesh->GetNumSections() > 0) RippleMesh->ClearMeshSection(0);
	V.Reset(); T.Reset(); UV.Reset();
	// the rain's rings (section 1): an outer ring and, a moment behind it, a fainter one inside
	for (int32 i = RainRings.Num() - 1; i >= 0; i--)
	{
		FOTGRoundWaterFx::FRainRing& R = RainRings[i];
		R.Age += Dt;
		if (R.Age > RainRingLife) { RainRings.RemoveAtSwap(i); continue; }
		for (int32 k = 0; k < 2; k++)
		{
			const float A = R.Age - k * 0.12f;
			if (A <= 0) continue;
			const double Rad = (2.0 + A * 32.0) * R.Size, W = R.Width * (1.0 + A * 1.5);
			const float Fade = FMath::Clamp(1.f - A / (RainRingLife - k * 0.12f), 0.f, 1.f) * FMath::Clamp(A * 12.f, 0.f, 1.f) * (k == 0 ? 0.7f : 0.4f);
			constexpr int32 Seg = 16;
			for (int32 s = 0; s < Seg; s++)
			{
				const double a0 = 2 * PI * s / Seg, a1 = 2 * PI * (s + 1) / Seg;
				const FVector D0(FMath::Cos(a0), FMath::Sin(a0), 0), D1(FMath::Cos(a1), FMath::Sin(a1), 0);
				Quad(R.P + D0 * FMath::Max(0.0, Rad - W), R.P + D0 * (Rad + W), R.P + D1 * FMath::Max(0.0, Rad - W), R.P + D1 * (Rad + W), Fade);
			}
		}
	}
	if (V.Num())
	{
		RippleMesh->CreateMeshSection_LinearColor(1, V, T, TArray<FVector>(), UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (RainRingMat) RippleMesh->SetMaterial(1, RainRingMat);
	}
	else if (RippleMesh->GetNumSections() > 1) RippleMesh->ClearMeshSection(1);
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs RippleCmd(TEXT("OTG.Look.Ripple"), TEXT("(testing) a ball's splash into the water in front of the camera: its speed in m/s (30), degrees down (45), how far off in metres (15)"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W) {
		auto Arg = [&](int32 i, double Or) { return Args.IsValidIndex(i) ? FCString::Atod(*Args[i]) : Or; };
		const double Mps = Arg(0, 30), Down = FMath::DegreesToRadians(Arg(1, 45));
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (!PC || !PC->PlayerCameraManager) return;
		for (TActorIterator<AOTGRound> It(W); It; ++It)
		{
			const FVector C = PC->PlayerCameraManager->GetCameraLocation(), F = PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
			It->AddRipple(C + F * 100.0 * Arg(2, 15), F * Mps * FMath::Cos(Down) - FVector(0, 0, Mps * FMath::Sin(Down)));
			return;
		}
	}));
}
