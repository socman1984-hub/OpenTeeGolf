// The player's own choices that last from one game to the next, kept in GameUserSettings.ini
// ([OpenTeeGolf]) beside the display settings: the main menu's Settings and the HUD both use them.

#pragma once

#include "CoreMinimal.h"
#include "Misc/ConfigCacheIni.h"

namespace otg::prefs
{
	// Straight on to the next hole after holing out, without stopping on the scorecard (Tab still shows it)
	inline bool SkipScorecard()
	{
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("SkipScorecard"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetSkipScorecard(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("SkipScorecard"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// How the ball shows when it lies in grass long enough to hide it: "outline" (a ring round it, its
	// own size on the screen), "tag" (a "Ball" label over it) or "none"
	inline FString BallMarker()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("BallMarker"), S, GGameUserSettingsIni);
		return S == TEXT("tag") || S == TEXT("none") ? S : FString(TEXT("outline"));
	}
	inline void SetBallMarker(const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("BallMarker"), *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The greens' speed (stimp): 0 as each course has it (the course editor's Green speed), or one for
	// every course - offline only: online, everyone putts at the course's own (AOTGRound::Stimp)
	inline float GreenSpeed()
	{
		float F = 0.f;
		if (GConfig) GConfig->GetFloat(TEXT("OpenTeeGolf"), TEXT("GreenSpeed"), F, GGameUserSettingsIni);
		return F > 0.f ? FMath::Clamp(F, 5.f, 15.f) : 0.f;
	}
	inline void SetGreenSpeed(float F)
	{
		if (!GConfig) return;
		GConfig->SetFloat(TEXT("OpenTeeGolf"), TEXT("GreenSpeed"), F, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// Club boost: this much more ball speed (percent, 0 = off) on every shot but a putt (AOTGRound::BoostFactor).
	// For playing on your own computer; online, the others are told and each accepts it or leaves the game
	// (UOTGNetSubsystem). A round played with it is marked boosted in its history.
	inline float ClubBoost()
	{
		float F = 0.f;
		// (testing two online games on one computer: -netboost=<percent> instead of the setting)
		if (FParse::Value(FCommandLine::Get(), TEXT("netboost="), F)) return FMath::IsFinite(F) ? FMath::Clamp(F, 0.f, 25.f) : 0.f;
		if (GConfig) GConfig->GetFloat(TEXT("OpenTeeGolf"), TEXT("ClubBoost"), F, GGameUserSettingsIni);
		return FMath::IsFinite(F) ? FMath::Clamp(F, 0.f, 25.f) : 0.f;
	}
	inline void SetClubBoost(float F)
	{
		if (!GConfig) return;
		GConfig->SetFloat(TEXT("OpenTeeGolf"), TEXT("ClubBoost"), F, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The caddie (FOTGRoundCaddie): the club for each shot from the player's own distances, shown in the
	// HUD and picked for them; off, the club whose typical carry reaches, as before
	inline bool Caddie()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("nocaddie"))) return false;   // (testing)
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("Caddie"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetCaddie(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("Caddie"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The caddie spoken to at all (FOTGRoundCaddieTalk: the talk key, "Hey Caddie", its answers), whether
	// its answers are said out loud, and who answers: "auto" (Claude when it can be asked, else a model
	// on this computer, else the game's own words), "claude", "local" or "plain". The menu's Settings >
	// Caddie page sets them
	inline bool CaddieTalk()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("CaddieTalk"), b, GGameUserSettingsIni);
		return b;
	}
	inline bool CaddieSpeak()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("CaddieSpeak"), b, GGameUserSettingsIni);
		return b;
	}
	inline FString CaddieBrain()
	{
		FString S = TEXT("auto");
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("CaddieBrain"), S, GGameUserSettingsIni);
		return S == TEXT("claude") || S == TEXT("local") || S == TEXT("plain") ? S : FString(TEXT("auto"));
	}
	inline void SetCaddieBool(const TCHAR* Key, bool b)   // ("CaddieTalk", "CaddieSpeak")
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), Key, b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline void SetCaddieBrain(const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("CaddieBrain"), *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The caddie listening all round for "Hey Caddie" (FOTGRoundCaddieTalk): the microphone stays open
	// during a round. Off as the game comes: the talk key (C, held) opens it only while it's down
	inline bool CaddieWake()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("heycaddie"))) return true;   // (testing)
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("CaddieWake"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetCaddieWake(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("CaddieWake"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The sound devices (otg::audio, OTGAudioDevices.h): the microphone the caddie listens on, by its
	// name, and the speakers or headphones the whole game plays through, by Windows' id for them.
	// "" for either: Windows' default, followed as it changes
	inline FString Microphone()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("Microphone"), S, GGameUserSettingsIni);
		return S;
	}
	inline FString Speakers()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("Speakers"), S, GGameUserSettingsIni);
		return S;
	}
	inline void SetSoundDevice(const TCHAR* Key, const FString& S)   // ("Microphone", "Speakers")
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), Key, *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// Trees and bushes in the way of a shot being lined up drawn see-through (FOTGCourseTrees::SeeThrough),
	// and how see-through: 0.1 (barely) to 0.9 (nearly gone) - the share of their pixels not drawn
	inline bool SeeThrough()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("SeeThrough"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetSeeThrough(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("SeeThrough"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline float SeeThroughAmount()
	{
		float F = 0.5f;
		if (GConfig) GConfig->GetFloat(TEXT("OpenTeeGolf"), TEXT("SeeThroughAmount"), F, GGameUserSettingsIni);
		return FMath::Clamp(F, 0.1f, 0.9f);
	}
	inline void SetSeeThroughAmount(float F)
	{
		if (!GConfig) return;
		GConfig->SetFloat(TEXT("OpenTeeGolf"), TEXT("SeeThroughAmount"), FMath::Clamp(F, 0.1f, 0.9f), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The Simple (cartoon) graphics quality, for slow PCs: the course drawn in flat colours - no photo,
	// turf textures, grass blades or ground mist, the water a flat colour with no waves - the next time
	// a course is built (-cartoon on the command line: on, for testing)
	inline bool Cartoon()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("cartoon"))) return true;
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("Cartoon"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetCartoon(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("Cartoon"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// Where a part of the round's HUD shows (SOTGHud::HudParts: the hole, the wind, the minimap, who's
	// winning, the keys): "tl" "tc" "tr" "bl" "bc" "br" (top or bottom, left, middle or right) or
	// "off"; never set: the part's own place ([OpenTeeGolf.Hud])
	inline FString HudPlace(const FString& Part, const FString& Default)
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf.Hud"), *Part, S, GGameUserSettingsIni);
		static const TCHAR* Ok[] = { TEXT("tl"), TEXT("tc"), TEXT("tr"), TEXT("bl"), TEXT("bc"), TEXT("br"), TEXT("off") };
		for (const TCHAR* O : Ok) if (S == O) return S;
		return Default;
	}
	inline void SetHudPlace(const FString& Part, const FString& Place)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf.Hud"), *Part, *Place, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline void ResetHudPlaces()
	{
		if (!GConfig) return;
		GConfig->EmptySection(TEXT("OpenTeeGolf.Hud"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}
