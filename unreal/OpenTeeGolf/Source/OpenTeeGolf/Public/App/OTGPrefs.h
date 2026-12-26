// The player's own choices that last from one game to the next, kept in GameUserSettings.ini
// ([OpenTeeGolf]) beside the display settings: the main menu's Settings and the HUD both use them.

#pragma once

#include "CoreMinimal.h"
#include "App/OTGAddOns.h"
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

	// Sloped lies: a ball on a slope plays as from that stance - uphill higher, downhill lower, above the feet
	// pulled and hooked, below them pushed and faded (otg::StanceEffectFor). Off: every shot as from flat ground
	inline bool SlopedLies()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("SlopedLies"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetSlopedLies(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("SlopedLies"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The stick swing (the gamepad add-on; OTGRoundStick.cpp): how far off its tempo and path may be before
	// the shot shows it - "easy", "normal" or "hard"
	inline FString StickForgive()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("StickForgive"), S, GGameUserSettingsIni);
		return S == TEXT("easy") || S == TEXT("hard") ? S : FString(TEXT("normal"));
	}
	inline void SetStickForgive(const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("StickForgive"), *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline FString StickForgiveLabel(const FString& S)
	{
		return S == TEXT("easy") ? TEXT("Forgiving") : S == TEXT("hard") ? TEXT("Demanding") : TEXT("Standard");
	}

	// How each hole starts (AOTGRound's FOTGRoundFlyover): "flyover" (the camera flies down the hole from
	// the tee to the green - the course's own flyover where its designer made one - then to the ball),
	// "overview" (the hole from high behind the tee for a few seconds, as the game always did) or "none"
	// (straight to the ball). The round's menu changes it mid-round
	inline FString HoleIntro()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("HoleIntro"), S, GGameUserSettingsIni);
		return S == TEXT("overview") || S == TEXT("none") ? S : FString(TEXT("flyover"));
	}
	inline void SetHoleIntro(const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("HoleIntro"), *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The flight camera on a full shot (FOTGRoundCamera: [OpenTeeGolf.Camera]) - each a dropdown on the main
	// menu's Settings > Camera and the round menu's Camera tab, drawn from this one list. Read every frame
	// of a flight, so a change made mid-shot counts at once
	struct FCameraChoice
	{
		const TCHAR* Key;
		const TCHAR* Label;
		const TCHAR* Help;
		const TCHAR* Default;
		TArray<TPair<FString, FString>> Values;   // (as kept, as shown)
	};
	inline const TArray<FCameraChoice>& CameraChoices()
	{
		static const TArray<FCameraChoice> L = {
			{ TEXT("Coverage"), TEXT("Broadcast coverage"), TEXT("Cut to a telephoto view and a low greenside camera. The full broadcast adds offline instant replays and a closing highlights reel with a musical intro."), TEXT("off"),
				{ { TEXT("off"), TEXT("Standard") }, { TEXT("replays"), TEXT("Replays only") }, { TEXT("live"), TEXT("Live and replays") }, { TEXT("full"), TEXT("Full broadcast") } } },
			{ TEXT("Start"), TEXT("Follow the ball"), TEXT("When the camera leaves you and goes after the ball. A ball that lands sooner is followed from where it lands."), TEXT("top"),
				{ { TEXT("hit"), TEXT("As soon as it's hit") }, { TEXT("1"), TEXT("1 second after") }, { TEXT("2"), TEXT("2 seconds after") }, { TEXT("3"), TEXT("3 seconds after") },
				  { TEXT("top"), TEXT("Just past its peak") }, { TEXT("down"), TEXT("On its way down") }, { TEXT("stay"), TEXT("Never: watch from where you are") } } },
			{ TEXT("Distance"), TEXT("How far behind it"), TEXT("How close the camera flies behind the ball. It drops further back when that's what it takes to show the pin."), TEXT("usual"),
				{ { TEXT("close"), TEXT("Close") }, { TEXT("usual"), TEXT("Medium") }, { TEXT("far"), TEXT("Far") }, { TEXT("veryfar"), TEXT("Very far") } } },
			{ TEXT("Height"), TEXT("How high over it"), TEXT("Low for a feel of speed, high to see more of the ground."), TEXT("usual"),
				{ { TEXT("low"), TEXT("Low") }, { TEXT("usual"), TEXT("Medium") }, { TEXT("high"), TEXT("High") }, { TEXT("veryhigh"), TEXT("Very high") } } },
			{ TEXT("Side"), TEXT("Which side of it"), TEXT("To one side, the tracer stays out of the way of the ball."), TEXT("curve"),
				{ { TEXT("curve"), TEXT("The side it curves to") }, { TEXT("behind"), TEXT("Straight behind") }, { TEXT("left"), TEXT("Left") }, { TEXT("right"), TEXT("Right") } } },
			{ TEXT("Speed"), TEXT("How it catches up"), TEXT("How fast the camera swoops to the ball once it sets off."), TEXT("usual"),
				{ { TEXT("gentle"), TEXT("Gently") }, { TEXT("usual"), TEXT("Medium") }, { TEXT("quick"), TEXT("Quickly") } } },
		};
		return L;
	}
	inline FString CameraGet(const FString& Key)
	{
		const FCameraChoice* C = CameraChoices().FindByPredicate([&](const FCameraChoice& X) { return Key == X.Key; });
		if (!C) return FString();
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf.Camera"), *Key, S, GGameUserSettingsIni);
		for (const TPair<FString, FString>& V : C->Values) if (V.Key == S) return S;
		return C->Default;
	}
	inline void CameraSet(const FString& Key, const FString& V)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf.Camera"), *Key, *V, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// (the pin kept in the picture with the ball as it comes down, lands and rolls)
	inline bool CameraPin()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf.Camera"), TEXT("Pin"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetCameraPin(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf.Camera"), TEXT("Pin"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline void ResetCamera()
	{
		if (!GConfig) return;
		GConfig->EmptySection(TEXT("OpenTeeGolf.Camera"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// Practice on a course: every shot from the same spot (the one the ball was dropped on, or the tee) -
	// off, play on from where it finishes, back to the spot once it's holed
	inline bool PracticeSameSpot()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("PracticeSameSpot"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetPracticeSameSpot(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("PracticeSameSpot"), b, GGameUserSettingsIni);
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

	// The picture's brightness: stops added to the camera's exposure (0 as the game has it) - for a
	// projector, or a bright room, that shows the course too dark. Its choices are the dropdown's, on the
	// main menu's Settings > Display and the round menu's Settings
	inline const TArray<TPair<FString, FString>>& BrightnessChoices()
	{
		static const TArray<TPair<FString, FString>> L = {
			{ TEXT("-0.5"), TEXT("Darker") }, { TEXT("0"), TEXT("Normal") }, { TEXT("0.5"), TEXT("Brighter") },
			{ TEXT("1"), TEXT("Much brighter") }, { TEXT("1.5"), TEXT("Brightest") },
		};
		return L;
	}
	// Where the real ball is hit from, across the screen: percent of its width right of the middle (left if
	// less), 0 the middle. The picture's slid that far at address, so the ball on the screen lines up with it
	// (FOTGRoundCamera::UpdateShift). Not one of the flight camera's: putting those back leaves it be
	inline int32 BallOffset()
	{
		int32 N = 0;
		if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("BallOffset"), N, GGameUserSettingsIni);
		return FMath::Clamp(N, -40, 40);
	}
	inline void SetBallOffset(int32 N)
	{
		if (!GConfig) return;
		GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("BallOffset"), FMath::Clamp(N, -40, 40), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// The same for putts, hit from another mat maybe: "same" as the other shots, or its own percent
	inline FString PuttOffsetKey()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("PuttOffset"), S, GGameUserSettingsIni);
		return S.IsNumeric() ? FString::FromInt(FMath::Clamp(FCString::Atoi(*S), -40, 40)) : FString(TEXT("same"));
	}
	inline void SetPuttOffset(const FString& K)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("PuttOffset"), K.IsNumeric() ? *FString::FromInt(FMath::Clamp(FCString::Atoi(*K), -40, 40)) : TEXT("same"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline bool PuttOffsetOwn() { return PuttOffsetKey().IsNumeric(); }
	inline int32 BallOffsetFor(bool bPutt) { return bPutt && PuttOffsetOwn() ? FCString::Atoi(*PuttOffsetKey()) : BallOffset(); }
	// With the ball off to a side, where the shot's aimed: false, straight ahead of it (the picture's slid);
	// true, at the middle of the screen (the camera stands to the other side of the ball, turned to the aim:
	// FOTGRoundCamera::AddressView). It has to be where the launch monitor's aimed
	inline bool AimMiddle()
	{
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("BallOffsetAimMiddle"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetAimMiddle(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("BallOffsetAimMiddle"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline TArray<FString> AimMiddleKeys() { return { TEXT("ahead"), TEXT("middle") }; }
	inline FString AimMiddleKey() { return AimMiddle() ? TEXT("middle") : TEXT("ahead"); }
	inline FString AimMiddleLabel(const FString& K) { return K == TEXT("middle") ? TEXT("The middle of the screen") : TEXT("Straight ahead of the ball"); }
	inline FString BallOffsetLabel(int32 N)
	{
		return N == 0 ? FString(TEXT("The middle")) : FString::Printf(TEXT("%d%% to the %s"), FMath::Abs(N), N > 0 ? TEXT("right") : TEXT("left"));
	}
	// (for a dropdown: every 5%, left to right, and where it is now if it was lined up in between)
	inline TArray<FString> BallOffsetKeys()
	{
		TArray<int32> N;
		for (int32 i = -40; i <= 40; i += 5) N.Add(i);
		N.AddUnique(BallOffset());
		N.Sort();
		TArray<FString> K;
		for (int32 i : N) K.Add(FString::FromInt(i));
		return K;
	}
	inline TArray<FString> PuttOffsetKeys()
	{
		TArray<int32> N;
		for (int32 i = -40; i <= 40; i += 5) N.Add(i);
		if (PuttOffsetOwn()) N.AddUnique(FCString::Atoi(*PuttOffsetKey()));
		N.Sort();
		TArray<FString> K = { TEXT("same") };
		for (int32 i : N) K.Add(FString::FromInt(i));
		return K;
	}
	inline FString PuttOffsetLabel(const FString& K) { return K.IsNumeric() ? BallOffsetLabel(FCString::Atoi(*K)) : FString(TEXT("Same as other shots")); }

	inline FString BrightnessKey()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("Brightness"), S, GGameUserSettingsIni);
		for (const TPair<FString, FString>& V : BrightnessChoices()) if (V.Key == S) return S;
		return TEXT("0");
	}
	inline float Brightness() { return FCString::Atof(*BrightnessKey()); }
	inline TArray<FString> BrightnessKeys()
	{
		TArray<FString> K;
		for (const TPair<FString, FString>& V : BrightnessChoices()) K.Add(V.Key);
		return K;
	}
	inline FString BrightnessLabel(const FString& Key)
	{
		for (const TPair<FString, FString>& V : BrightnessChoices()) if (V.Key == Key) return V.Value;
		return Key;
	}
	inline void SetBrightness(const FString& Key)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("Brightness"), *Key, GGameUserSettingsIni);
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

	// The ground (course conditions): "weather" as the weather has left it - soft after rain, firm after
	// a dry spell, from the days before where the weather's live (FOTGWeather::Ground) - or always
	// "soft", "normal" or "firm" (FOTGWeather::PlayWet)
	inline FString Ground()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("Ground"), S, GGameUserSettingsIni);
		return S == TEXT("soft") || S == TEXT("normal") || S == TEXT("firm") ? S : FString(TEXT("weather"));
	}
	inline void SetGround(const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("Ground"), *S, GGameUserSettingsIni);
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

	// The caddie aiming the shot too (AOTGRound::CaddieAim): the aim turned for how the player hits the club
	// in hand, and put as far out as it carries. Off as the game comes: at the pin, or down the fairway
	inline bool CaddieAim()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("caddieaim"))) return true;   // (testing)
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("CaddieAim"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetCaddieAim(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("CaddieAim"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The caddie spoken to at all (FOTGRoundCaddieTalk: the talk key, "Hey Caddie", its answers), whether
	// its answers are said out loud, and who answers: "auto" (Claude when it can be asked, else a model
	// on this computer, else the game's own words), "claude", "local" or "plain". The menu's Settings >
	// Caddie page sets them
	inline bool CaddieTalk()
	{
		if (!addons::On(TEXT("caddie"))) return false;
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
	// (the caddie's thoughts on each shot given unasked, as soon as the shot is ready: off as the game
	// comes - then only when asked)
	inline bool CaddieAuto()
	{
		if (!addons::On(TEXT("caddie"))) return false;
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("CaddieAuto"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetCaddieBool(const TCHAR* Key, bool b)   // ("CaddieTalk", "CaddieSpeak", "CaddieAuto")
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
	// The commentators (FOTGRoundCommentary): how much they say - "off" (as the game comes), "highlights"
	// (the shots worth a word) or "all" (every shot) - whether there's one or two of them, and their mood:
	// "serious", "funny" or "mean"
	inline FString Commentary()
	{
		if (!addons::On(TEXT("commentary"))) return TEXT("off");
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("Commentary"), S, GGameUserSettingsIni);
		return S == TEXT("highlights") || S == TEXT("all") ? S : FString(TEXT("off"));
	}
	inline int32 CommentaryCount()
	{
		int32 N = 2;
		if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("CommentaryCount"), N, GGameUserSettingsIni);
		return N == 1 ? 1 : 2;
	}
	inline FString CommentaryMood()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("CommentaryMood"), S, GGameUserSettingsIni);
		return S == TEXT("funny") || S == TEXT("mean") ? S : FString(TEXT("serious"));
	}
	// (a line of the moment written by the caddie's model - Claude, or one on this computer - on top of the
	// stock ones: on as the game comes, and nothing's asked with no model there. SetCaddieBool sets it)
	inline bool CommentaryColour()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("CommentaryColour"), b, GGameUserSettingsIni);
		return b;
	}
	// (two commentators recorded ahead of time, chosen as a pair in place of a voice each: their voices as the helper
	// names them, "recorded:arthur,recorded:walt" - lib/recorded.js - or "" for the voices below. SetCommentary sets it)
	inline FString CommentaryPair()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("CommentaryPair"), S, GGameUserSettingsIni);
		return S;
	}
	// (how much of what they say the caddie's model writes: "talk" - the holes' introductions, what came of each
	// shot and the scores, different every round - "line", a sentence now and then, or "stock", none of it)
	inline FString CommentaryWriting()
	{
		if (!CommentaryPair().IsEmpty()) return TEXT("stock");   // (recorded voices say only what they've recorded)
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("CommentaryWriting"), S, GGameUserSettingsIni);
		// (never picked: what the tick box before it said, if that was turned off)
		return S == TEXT("talk") || S == TEXT("line") || S == TEXT("stock") ? S : FString(CommentaryColour() ? TEXT("talk") : TEXT("stock"));
	}
	inline FString CommentaryWritingName(const FString& S)
	{
		return S == TEXT("talk") ? TEXT("Most of what they say") : S == TEXT("line") ? TEXT("A line now and then") : TEXT("Nothing");
	}
	// (the crowd under the commentators - applause, a roar, groans: on as the game comes. SetCaddieBool sets it)
	inline bool CommentaryCrowd()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("CommentaryCrowd"), b, GGameUserSettingsIni);
		return b;
	}
	// (the level the commentators judge a shot by: "handicap" - each player's own - or "beginner", "average",
	// "good" or "pro" for everyone. What each means is lib/commentary.js's: levelOf)
	inline FString CommentarySkill()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("CommentarySkill"), S, GGameUserSettingsIni);
		return S == TEXT("beginner") || S == TEXT("average") || S == TEXT("good") || S == TEXT("pro") ? S : FString(TEXT("handicap"));
	}
	inline FString CommentarySkillName(const FString& S)
	{
		return S == TEXT("beginner") ? TEXT("A beginner") : S == TEXT("average") ? TEXT("An average golfer") : S == TEXT("good") ? TEXT("A good player")
			: S == TEXT("pro") ? TEXT("A tour pro") : TEXT("From my handicap");
	}
	inline void SetCommentary(const TCHAR* Key, const FString& S)   // ("Commentary", "CommentaryMood", "CommentarySkill", "CommentaryWriting")
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), Key, *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline void SetCommentaryCount(int32 N)
	{
		if (!GConfig) return;
		GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("CommentaryCount"), N == 1 ? 1 : 2, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// A voice picked for someone who speaks - "CaddieVoice", "CommentaryVoice1" (the lead commentator),
	// "CommentaryVoice2" (the analyst): one of the helper's (lib/voice.js), or "" for its own choice
	inline FString Voice(const TCHAR* Key)
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), Key, S, GGameUserSettingsIni);
		return S;
	}
	// (the lead's voice, 0, or the analyst's, 1: the recorded pair's, if that's what's chosen)
	inline FString CommentaryVoice(int32 Who)
	{
		FString A, C;
		if (CommentaryPair().Split(TEXT(","), &A, &C)) return Who ? C : A;
		return Voice(Who ? TEXT("CommentaryVoice2") : TEXT("CommentaryVoice1"));
	}
	inline void SetVoice(const TCHAR* Key, const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), Key, *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// The voice the caddie speaks in: one of the helper's ("kokoro:am_michael", "supertonic:M1" -
	// lib/voice.js lists them), or "" for the helper's own choice
	inline FString CaddieVoice()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("CaddieVoice"), S, GGameUserSettingsIni);
		return S;
	}
	inline void SetCaddieVoice(const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("CaddieVoice"), *S, GGameUserSettingsIni);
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

	// The slopes (FOTGRoundSlopeGrid). PuttSlopes: what shows by itself while a putt's lined up - "grid" (lines on
	// the green, coloured by the slope), "heat" (the heatmap) or "off". Anywhere else nothing does until the G key's
	// pressed, and what it brings up isn't kept for the next round. HeatFairway: whether the heatmap covers the
	// fairway too, or the greens alone
	inline bool HeatFairway()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("HeatFairway"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetHeatFairway(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("HeatFairway"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline FString PuttSlopes()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("PuttSlopes"), S, GGameUserSettingsIni);
		return S == TEXT("heat") || S == TEXT("off") ? S : FString(TEXT("grid"));
	}
	inline void SetPuttSlopes(const FString& S)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("PuttSlopes"), *S, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline FString PuttSlopesLabel(const FString& S)
	{
		return S == TEXT("heat") ? TEXT("Heatmap") : S == TEXT("off") ? TEXT("Nothing") : TEXT("Grid");
	}
	// The heatmap's key by the minimap: what slope each colour is
	inline bool HeatKey()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("HeatKey"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetHeatKey(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("HeatKey"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// How strong the heatmap's colours are, 0.1 to 1 (the opacity on the grass is its square: bright colours
	// over dark grass look nearly solid well before half)
	inline float HeatStrength()
	{
		float F = 0.4f;
		if (GConfig) GConfig->GetFloat(TEXT("OpenTeeGolf"), TEXT("HeatStrength"), F, GGameUserSettingsIni);
		return FMath::Clamp(F, 0.1f, 1.f);
	}
	inline void SetHeatStrength(float F)
	{
		if (!GConfig) return;
		GConfig->SetFloat(TEXT("OpenTeeGolf"), TEXT("HeatStrength"), FMath::Clamp(F, 0.1f, 1.f), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// How loud the course's own sounds are, 0 (none) to 1 (FOTGRoundSounds): the ball's - the club, the landing,
	// the splash, the cup - and the birds'. The club's can be left out alone: with a launch monitor, you've
	// just heard your own
	inline float Volume(const TCHAR* Key, float Def)
	{
		if (GConfig) GConfig->GetFloat(TEXT("OpenTeeGolf"), Key, Def, GGameUserSettingsIni);
		return FMath::Clamp(Def, 0.f, 1.f);
	}
	inline float BallVolume() { return Volume(TEXT("BallVolume"), 0.7f); }
	inline float BirdVolume() { return Volume(TEXT("BirdVolume"), 0.4f); }
	inline void SetVolume(const TCHAR* Key, float F)
	{
		if (!GConfig) return;
		GConfig->SetFloat(TEXT("OpenTeeGolf"), Key, FMath::Clamp(F, 0.f, 1.f), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline bool ClubSound()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("ClubSound"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetClubSound(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("ClubSound"), b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// Putting: the aim set for the green's break (AOTGRound::PuttAutoAim) - off, straight at the hole.
	// The marker where the putt's aimed (a short stick and a line along the green) shows either way
	inline bool PuttAutoAim()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("puttautoaim"))) return true;   // (testing)
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("PuttAutoAim"), b, GGameUserSettingsIni);
		return b;
	}
	inline void SetPuttAutoAim(bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("PuttAutoAim"), b, GGameUserSettingsIni);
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
	// Where the box with the pin's yardage and height shows (SOTGHud::SetPinTag): "above" the flag, to its
	// "left" or "right" so the flag's clear to aim at, or "off". Put back with the HUD's other parts
	inline const TArray<FString>& PinTagPlaces()
	{
		static const TArray<FString> L = { TEXT("above"), TEXT("left"), TEXT("right"), TEXT("off") };
		return L;
	}
	inline FString PinTagPlace()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf.Hud"), TEXT("pintag"), S, GGameUserSettingsIni);
		return PinTagPlaces().Contains(S) ? S : PinTagPlaces()[0];
	}
	inline FString PinTagLabel(const FString& P)
	{
		return P == TEXT("left") ? TEXT("Left of the flag") : P == TEXT("right") ? TEXT("Right of the flag") : P == TEXT("off") ? TEXT("Hidden") : TEXT("Above the flag");
	}
	// How big the shot data's tiles are on the course's screen, in percent (SOTGHud::BuildTiles; the second
	// screen has a size of its own, SecondSize). Put back with the HUD's places
	inline const TArray<FString>& ShotSizes()
	{
		static const TArray<FString> L = { TEXT("75"), TEXT("100"), TEXT("125"), TEXT("150"), TEXT("175"), TEXT("200"), TEXT("250"), TEXT("300") };
		return L;
	}
	inline FString ShotSize()
	{
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf.Hud"), TEXT("shotsize"), S, GGameUserSettingsIni);
		return ShotSizes().Contains(S) ? S : FString(TEXT("100"));
	}
	inline void SetShotSize(const FString& Pct) { SetHudPlace(TEXT("shotsize"), Pct); }
	inline void ResetHudPlaces()
	{
		if (!GConfig) return;
		GConfig->EmptySection(TEXT("OpenTeeGolf.Hud"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// The second screen (SOTGSecondScreen): a window of its own on another monitor showing the parts
	// the player picks - the shot data, the minimap, the hole, the wind, who's winning, the launch
	// monitor ([OpenTeeGolf.SecondScreen]). On or off; which monitor ("auto": the first the course
	// isn't on, else the monitor's ID as Windows gives it); how big its parts are (percent); how the
	// shot data's tiles are laid out there ("row", "column", "2", "3", "4" columns)
	inline FString SecondGet(const TCHAR* Key, const TCHAR* Default)
	{
		FString S;
		if (GConfig && GConfig->GetString(TEXT("OpenTeeGolf.SecondScreen"), Key, S, GGameUserSettingsIni) && !S.IsEmpty()) return S;
		return Default;
	}
	inline void SecondSet(const TCHAR* Key, const FString& V)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf.SecondScreen"), Key, *V, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline bool SecondScreen()
	{
		if (!addons::On(TEXT("secondscreen"))) return false;
		if (FParse::Param(FCommandLine::Get(), TEXT("secondscreentest"))) return true;   // (testing)
		return SecondGet(TEXT("On"), TEXT("off")) == TEXT("on");
	}
	inline void SetSecondScreen(bool b) { SecondSet(TEXT("On"), b ? TEXT("on") : TEXT("off")); }
	inline FString SecondMonitor() { return SecondGet(TEXT("Monitor"), TEXT("auto")); }
	inline void SetSecondMonitor(const FString& Id) { SecondSet(TEXT("Monitor"), Id); }
	inline int32 SecondSize() { return FMath::Clamp(FCString::Atoi(*SecondGet(TEXT("Size"), TEXT("125"))), 75, 250); }
	inline void SetSecondSize(int32 Pct) { SecondSet(TEXT("Size"), FString::FromInt(Pct)); }
	inline FString SecondTiles()
	{
		const FString S = SecondGet(TEXT("Tiles"), TEXT("3"));
		return S == TEXT("row") || S == TEXT("column") || S == TEXT("2") || S == TEXT("4") ? S : FString(TEXT("3"));
	}
	inline void SetSecondTiles(const FString& S) { SecondSet(TEXT("Tiles"), S); }

	// Which screen a part shows on (SOTGHud::ScreenParts): "main" (the course's), "second", "both" or
	// "off" - never set: both. With the second screen off, "second" and "both" show on the main screen
	inline FString HudScreen(const FString& Part)
	{
		if (!addons::On(TEXT("secondscreen"))) return TEXT("both");   // (a part sent to the other screen, or to neither, is back)
		FString S;
		if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf.HudScreen"), *Part, S, GGameUserSettingsIni);
		return S == TEXT("main") || S == TEXT("second") || S == TEXT("off") ? S : FString(TEXT("both"));
	}
	inline void SetHudScreen(const FString& Part, const FString& Screen)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf.HudScreen"), *Part, *Screen, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline void ResetHudScreens()
	{
		if (!GConfig) return;
		GConfig->EmptySection(TEXT("OpenTeeGolf.HudScreen"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline bool OnMainScreen(const FString& Part)
	{
		const FString S = HudScreen(Part);
		return S == TEXT("main") || S == TEXT("both") || (S == TEXT("second") && !SecondScreen());
	}
	inline bool OnSecondScreen(const FString& Part)
	{
		const FString S = HudScreen(Part);
		return SecondScreen() && (S == TEXT("second") || S == TEXT("both"));
	}

	// Where each part sits on the second screen, dragged there: its top left corner as a share of the
	// window's width and height (unset: laid out in a column each side)
	inline bool SecondPlace(const FString& Part, FVector2D& Out)
	{
		FString S;
		if (!GConfig || !GConfig->GetString(TEXT("OpenTeeGolf.SecondPlaces"), *Part, S, GGameUserSettingsIni)) return false;
		FString X, Y;
		if (!S.Split(TEXT(","), &X, &Y)) return false;
		Out = FVector2D(FMath::Clamp(FCString::Atod(*X), 0.0, 1.0), FMath::Clamp(FCString::Atod(*Y), 0.0, 1.0));
		return true;
	}
	inline void SetSecondPlace(const FString& Part, const FVector2D& P)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf.SecondPlaces"), *Part, *FString::Printf(TEXT("%.4f,%.4f"), P.X, P.Y), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	inline void ResetSecondPlaces()
	{
		if (!GConfig) return;
		GConfig->EmptySection(TEXT("OpenTeeGolf.SecondPlaces"), GGameUserSettingsIni);
		GConfig->EmptySection(TEXT("OpenTeeGolf.SecondLocks"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// A part locked in place on the second screen (its lock, shown as the mouse is over it): it can't be
	// dragged, and the others move round it
	inline bool SecondLocked(const FString& Part)
	{
		bool b = false;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf.SecondLocks"), *Part, b, GGameUserSettingsIni);
		return b;
	}
	inline void SetSecondLocked(const FString& Part, bool b)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf.SecondLocks"), *Part, b, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// Parts dragged snap to the window's edges and each other's (on unless turned off), and never sit
	// on top of one another (on unless turned off)
	inline bool SecondSnap() { return SecondGet(TEXT("Snap"), TEXT("on")) == TEXT("on"); }
	inline void SetSecondSnap(bool b) { SecondSet(TEXT("Snap"), b ? TEXT("on") : TEXT("off")); }
	inline bool SecondApart() { return SecondGet(TEXT("Apart"), TEXT("on")) == TEXT("on"); }
	inline void SetSecondApart(bool b) { SecondSet(TEXT("Apart"), b ? TEXT("on") : TEXT("off")); }
	// The parts' stacking, where they overlap: their ids, the one drawn on top last (each part dragged goes on top)
	inline FString SecondFront() { return SecondGet(TEXT("Front"), TEXT("")); }
	inline void SetSecondFront(const FString& Ids) { SecondSet(TEXT("Front"), Ids); }
	// The second screen's own parts (SOTGSecondPanels: the round's shots, the scorecard, this hole and
	// this course before, the club's averages, the shot traced, the swing replay...) shown or not
	inline bool SecondExtra(const FString& Part, bool bDefault)
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("secondscreenall"))) return true;   // (testing: every part)
		FString S;
		if (GConfig && GConfig->GetString(TEXT("OpenTeeGolf.SecondExtras"), *Part, S, GGameUserSettingsIni) && !S.IsEmpty()) return S == TEXT("on");
		return bDefault;
	}
	inline void SetSecondExtra(const FString& Part, bool b)
	{
		if (!GConfig) return;
		GConfig->SetString(TEXT("OpenTeeGolf.SecondExtras"), *Part, b ? TEXT("on") : TEXT("off"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}
