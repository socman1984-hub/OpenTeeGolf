// See OTGKeys.h.

#include "App/OTGKeys.h"
#include "App/OTGAddOns.h"

#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* Section = TEXT("OpenTeeGolf.Keys");
}

const TArray<otg::keys::FAction>& otg::keys::Actions()
{
	static const TArray<FAction> L = {
		{ TEXT("club_up"), TEXT("Club up"), { EKeys::Up, EKeys::W } },
		{ TEXT("club_down"), TEXT("Club down"), { EKeys::Down, EKeys::S } },
		{ TEXT("aim_left"), TEXT("Aim left (hold)"), { EKeys::Left, EKeys::A }, true },
		{ TEXT("aim_right"), TEXT("Aim right (hold)"), { EKeys::Right, EKeys::D }, true },
		{ TEXT("aim_fast"), TEXT("Aim faster (hold with aiming)"), { EKeys::LeftShift, EKeys::RightShift }, true },
		{ TEXT("test_shot"), TEXT("Quick test shot"), { EKeys::SpaceBar } },
		{ TEXT("swing"), TEXT("Swing meter (no launch monitor)"), { EKeys::X } },
		{ TEXT("continue"), TEXT("Skip / continue"), { EKeys::Enter } },
		{ TEXT("scorecard"), TEXT("Scorecard"), { EKeys::Tab } },
		{ TEXT("mulligan"), TEXT("Mulligan"), { EKeys::BackSpace } },
		{ TEXT("replay"), TEXT("Replay the last shot"), { EKeys::V } },
		{ TEXT("save_shot"), TEXT("Save the last shot"), { EKeys::K } },
		{ TEXT("replays"), TEXT("Replays on this course"), { EKeys::H } },
		{ TEXT("flyover"), TEXT("Watch the hole's flyover (again: skip it)"), { EKeys::O } },
		{ TEXT("unplayable"), TEXT("Unplayable: drop (+1 stroke)"), { EKeys::U } },
		{ TEXT("caddie_talk"), TEXT("Talk to the caddie (hold)"), { EKeys::C }, true, true, TEXT("caddie") },
		{ TEXT("menu"), TEXT("Menu (and out of the free view)"), { EKeys::Escape }, false, true },
		{ TEXT("shot_panel"), TEXT("Test shot panel"), { EKeys::T } },
		{ TEXT("shot_data"), TEXT("Shot data settings"), { EKeys::I } },   // (I, not D: D aims right)
		{ TEXT("free_view"), TEXT("Free view"), { EKeys::F }, false, true },
		{ TEXT("camera"), TEXT("Camera settings"), { EKeys::M } },   // (M, not X: X is the swing meter)
		{ TEXT("slope_grid"), TEXT("Slope grid / heatmap"), { EKeys::G }, false, true },
		{ TEXT("weather"), TEXT("Weather and time of day"), { EKeys::L }, false, true },
		{ TEXT("designer"), TEXT("Course designer"), { EKeys::R }, false, true, TEXT("editor") },
		{ TEXT("perf"), TEXT("Frame rate"), { EKeys::P }, false, true },
	};
	return L;
}

namespace
{
	// (the gamepad's buttons as the game has them. A mulligan has none: too easily pressed by accident)
	const TMap<FString, FKey>& PadDefaults()
	{
		static const TMap<FString, FKey> M = {
			{ TEXT("club_up"), EKeys::Gamepad_DPad_Up }, { TEXT("club_down"), EKeys::Gamepad_DPad_Down },
			{ TEXT("aim_left"), EKeys::Gamepad_DPad_Left }, { TEXT("aim_right"), EKeys::Gamepad_DPad_Right },
			{ TEXT("aim_fast"), EKeys::Gamepad_LeftShoulder }, { TEXT("slope_grid"), EKeys::Gamepad_RightShoulder },
			{ TEXT("continue"), EKeys::Gamepad_FaceButton_Bottom }, { TEXT("replay"), EKeys::Gamepad_FaceButton_Right },
			{ TEXT("swing"), EKeys::Gamepad_FaceButton_Left }, { TEXT("scorecard"), EKeys::Gamepad_FaceButton_Top },
			{ TEXT("caddie_talk"), EKeys::Gamepad_LeftTrigger }, { TEXT("free_view"), EKeys::Gamepad_LeftThumbstick },
			{ TEXT("flyover"), EKeys::Gamepad_Special_Left }, { TEXT("menu"), EKeys::Gamepad_Special_Right },
		};
		return M;
	}
	// (each button's name: the letters most gamepads have on them)
	const TMap<FKey, FString>& PadNames()
	{
		static const TMap<FKey, FString> M = {
			{ EKeys::Gamepad_DPad_Up, TEXT("D-pad up") }, { EKeys::Gamepad_DPad_Down, TEXT("D-pad down") },
			{ EKeys::Gamepad_DPad_Left, TEXT("D-pad left") }, { EKeys::Gamepad_DPad_Right, TEXT("D-pad right") },
			{ EKeys::Gamepad_FaceButton_Bottom, TEXT("Pad A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("Pad B") },
			{ EKeys::Gamepad_FaceButton_Left, TEXT("Pad X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Pad Y") },
			{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") },
			{ EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") },
			{ EKeys::Gamepad_LeftThumbstick, TEXT("Left stick click") }, { EKeys::Gamepad_RightThumbstick, TEXT("Right stick click") },
			{ EKeys::Gamepad_Special_Left, TEXT("View") }, { EKeys::Gamepad_Special_Right, TEXT("Menu button") },
		};
		return M;
	}
}

bool otg::keys::IsPadButton(const FKey& Key) { return PadNames().Contains(Key); }

FKey otg::keys::Pad(const FString& Id)
{
	const FAction* A = Find(Id);
	if (!A || !A->On() || !otg::addons::On(TEXT("gamepad"))) return EKeys::Invalid;
	FString S;
	if (GConfig && GConfig->GetString(Section, *(Id + TEXT("_pad")), S, GGameUserSettingsIni))
	{
		const FKey K(*S);
		return IsPadButton(K) ? K : EKeys::Invalid;
	}
	const FKey* K = PadDefaults().Find(Id);
	return K ? *K : EKeys::Invalid;
}

void otg::keys::SetPad(const FString& Id, const FKey& Key)
{
	if (!GConfig || !Find(Id)) return;
	GConfig->SetString(Section, *(Id + TEXT("_pad")), IsPadButton(Key) ? *Key.GetFName().ToString() : TEXT("none"), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

bool otg::keys::FAction::On() const
{
	return !AddOn || otg::addons::On(AddOn);
}

const otg::keys::FAction* otg::keys::Find(const FString& Id)
{
	return Actions().FindByPredicate([&](const FAction& A) { return A.Id == Id; });
}

TArray<FKey> otg::keys::Get(const FString& Id)
{
	const FAction* A = Find(Id);
	if (!A || !A->On()) return {};
	FString S;
	if (!GConfig || !GConfig->GetString(Section, *Id, S, GGameUserSettingsIni)) return A->Defaults;
	TArray<FString> Names;
	S.ParseIntoArray(Names, TEXT(","));
	TArray<FKey> Out;
	for (const FString& N : Names)
	{
		const FKey K(*N.TrimStartAndEnd());
		if (K.IsValid() && !Out.Contains(K) && Out.Num() < MaxKeys) Out.Add(K);
	}
	return Out;
}

void otg::keys::Set(const FString& Id, const TArray<FKey>& Keys)
{
	if (!GConfig || !Find(Id)) return;
	TArray<FString> Names;
	for (const FKey& K : Keys) if (K.IsValid() && Names.Num() < MaxKeys) Names.AddUnique(K.GetFName().ToString());
	GConfig->SetString(Section, *Id, *FString::Join(Names, TEXT(",")), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void otg::keys::ResetAll()
{
	if (!GConfig) return;
	GConfig->EmptySection(Section, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

bool otg::keys::IsDefault(const FString& Id)
{
	const FAction* A = Find(Id);
	return A && Get(Id) == A->Defaults;
}

FString otg::keys::KeyName(const FKey& Key)
{
	// (the engine's names, but the short ones a keyboard has printed on it)
	if (Key == EKeys::SpaceBar) return TEXT("Space");
	if (Key == EKeys::BackSpace) return TEXT("Backspace");
	if (Key == EKeys::Escape) return TEXT("Esc");
	if (Key == EKeys::LeftShift) return TEXT("Left Shift");
	if (Key == EKeys::RightShift) return TEXT("Right Shift");
	if (const FString* N = PadNames().Find(Key)) return *N;
	return Key.GetDisplayName(false).ToString();
}

FString otg::keys::Names(const FString& Id)
{
	TArray<FString> N;
	for (const FKey& K : Get(Id)) N.Add(KeyName(K));
	return N.Num() ? FString::Join(N, TEXT(" / ")) : FString(TEXT("none"));
}

TArray<FString> otg::keys::AlsoOn(const FKey& Key, const FString& NotId)
{
	TArray<FString> Out;
	for (const FAction& A : Actions())
		if (A.Id != NotId && (Get(A.Id).Contains(Key) || Pad(A.Id) == Key)) Out.Add(A.Label);
	return Out;
}

namespace
{
	// "<keys>: <what>", the actions with no key left out
	struct FItem { const TCHAR* Id; const TCHAR* What; };
	FString Line(const TArray<FItem>& Items, const FString& First)
	{
		TArray<FString> Parts;
		if (!First.IsEmpty()) Parts.Add(First);
		for (const auto& I : Items)
			if (otg::keys::Get(I.Id).Num()) Parts.Add(otg::keys::Names(I.Id) + TEXT(": ") + I.What);
		return FString::Join(Parts, TEXT("     "));
	}
	FString Aim()
	{
		// (aim left and right as one: "Left / Right: fine aim" when each has its own first key)
		const TArray<FKey> L = otg::keys::Get(TEXT("aim_left")), R = otg::keys::Get(TEXT("aim_right"));
		if (!L.Num() || !R.Num()) return FString();
		return otg::keys::KeyName(L[0]) + TEXT(" / ") + otg::keys::KeyName(R[0]);
	}
	FString Clubs()
	{
		const TArray<FKey> U = otg::keys::Get(TEXT("club_up")), D = otg::keys::Get(TEXT("club_down"));
		if (!U.Num() || !D.Num()) return FString();
		return otg::keys::KeyName(U[0]) + TEXT(" / ") + otg::keys::KeyName(D[0]);
	}
	FString StickHelp() { return otg::addons::On(TEXT("gamepad")) ? FString(TEXT("Right stick back, then through: swing     ")) : FString(); }
	FString AimAndClubs(const TCHAR* AimWhat)
	{
		TArray<FString> P;
		if (!Aim().IsEmpty()) P.Add(Aim() + TEXT(": ") + AimWhat);
		if (!Clubs().IsEmpty()) P.Add(Clubs() + TEXT(": club"));
		return FString::Join(P, TEXT("     "));
	}
}

FString otg::keys::HudLine()
{
	return Line({ { TEXT("shot_panel"), TEXT("test shot panel") }, { TEXT("swing"), TEXT("swing meter") }, { TEXT("test_shot"), TEXT("quick test shot") }, { TEXT("continue"), TEXT("skip / continue") },
		{ TEXT("scorecard"), TEXT("scorecard") }, { TEXT("mulligan"), TEXT("mulligan") }, { TEXT("replay"), TEXT("replay") }, { TEXT("save_shot"), TEXT("save shot") }, { TEXT("replays"), TEXT("replays") }, { TEXT("unplayable"), TEXT("drop") }, { TEXT("flyover"), TEXT("flyover") }, { TEXT("free_view"), TEXT("free view") }, { TEXT("camera"), TEXT("camera") }, { TEXT("slope_grid"), TEXT("green slopes") },
		{ TEXT("weather"), TEXT("weather") }, { TEXT("designer"), TEXT("designer") }, { TEXT("shot_data"), TEXT("shot data") }, { TEXT("perf"), TEXT("frame rate") }, { TEXT("menu"), TEXT("menu") } },
		TEXT("Click the ground or the map to aim     ") + StickHelp() + AimAndClubs(TEXT("fine aim")));
}

FString otg::keys::RangeLine()
{
	TArray<FString> NewBall;
	for (const TCHAR* Id : { TEXT("continue"), TEXT("mulligan") }) if (Get(Id).Num()) NewBall.Add(Names(Id));
	FString S = Line({ { TEXT("shot_panel"), TEXT("test shot panel") }, { TEXT("swing"), TEXT("swing meter") }, { TEXT("test_shot"), TEXT("quick test shot") } }, TEXT("Click the ground to aim     ") + StickHelp() + AimAndClubs(TEXT("aim")));
	if (NewBall.Num()) S += TEXT("     ") + FString::Join(NewBall, TEXT(" / ")) + TEXT(": new ball");
	return S + TEXT("     ") + Line({ { TEXT("scorecard"), TEXT("hide the numbers") }, { TEXT("shot_data"), TEXT("shot data") }, { TEXT("free_view"), TEXT("free view") }, { TEXT("camera"), TEXT("camera") },
		{ TEXT("weather"), TEXT("weather and time of day") }, { TEXT("perf"), TEXT("frame rate") }, { TEXT("menu"), TEXT("menu") } }, FString());
}

namespace { bool bPadUsed = false; }
bool otg::keys::PadInUse() { return bPadUsed; }
void otg::keys::SetPadInUse(bool b) { bPadUsed = b; }

const TArray<FKey>& otg::keys::PadButtons()
{
	static const TArray<FKey> L = []() { TArray<FKey> K; PadNames().GenerateKeyArray(K); return K; }();
	return L;
}

FString otg::keys::PadLine(EPlace Where)
{
	const bool bRange = Where == EPlace::Range, bWatch = Where == EPlace::Watching;
	TArray<FString> Parts;
	// (just "A": nothing here is a keyboard's)
	auto Name = [](const FKey& K) { FString N = KeyName(K); N.RemoveFromStart(TEXT("Pad ")); return N; };
	auto Add = [&](const TCHAR* Id, const TCHAR* What) { if (const FKey K = Pad(Id); K.IsValid()) Parts.Add(Name(K) + TEXT(": ") + What); };
	// (two that go together: "D-pad up / down: club")
	auto Pair = [&](const TCHAR* A, const TCHAR* B, const TCHAR* What) {
		const FKey KA = Pad(A), KB = Pad(B);
		if (!KA.IsValid() || !KB.IsValid()) { Add(A, What); Add(B, What); return; }
		FString Second = Name(KB);
		if (Name(KA).StartsWith(TEXT("D-pad "))) Second.RemoveFromStart(TEXT("D-pad "));
		Parts.Add(Name(KA) + TEXT(" / ") + Second + TEXT(": ") + What);
	};
	if (!bWatch)
	{
		Parts.Add(TEXT("Right stick back, then through: swing"));
		Parts.Add(TEXT("Left stick: aim"));
		Pair(TEXT("aim_left"), TEXT("aim_right"), TEXT("fine aim"));
		Pair(TEXT("club_up"), TEXT("club_down"), TEXT("club"));
		Add(TEXT("aim_fast"), TEXT("faster fine aim (hold)"));
		Add(TEXT("swing"), TEXT("swing meter"));
		Add(TEXT("test_shot"), TEXT("quick test shot"));
		Add(TEXT("shot_panel"), TEXT("test shot panel"));
	}
	Add(TEXT("continue"), bWatch ? TEXT("skip / the next") : bRange ? TEXT("new ball") : TEXT("skip / continue"));
	if (!bWatch)
	{
		Add(TEXT("scorecard"), bRange ? TEXT("hide the numbers") : TEXT("scorecard"));
		if (!bRange)
		{
			Add(TEXT("mulligan"), TEXT("mulligan"));
			Add(TEXT("replay"), TEXT("replay"));
			Add(TEXT("unplayable"), TEXT("drop"));
			Add(TEXT("flyover"), TEXT("flyover"));
			Add(TEXT("slope_grid"), TEXT("green slopes"));
		}
		Add(TEXT("caddie_talk"), TEXT("talk to the caddie (hold)"));
	}
	if (!bRange) { Add(TEXT("save_shot"), TEXT("save shot")); Add(TEXT("replays"), TEXT("replays")); }
	Add(TEXT("free_view"), TEXT("free view"));
	if (!bWatch)
	{
		Add(TEXT("camera"), TEXT("camera"));
		Add(TEXT("weather"), TEXT("weather"));
		Add(TEXT("designer"), TEXT("designer"));
		Add(TEXT("shot_data"), TEXT("shot data"));
		Add(TEXT("perf"), TEXT("frame rate"));
	}
	Add(TEXT("menu"), TEXT("menu"));
	return FString::Join(Parts, TEXT("     "));
}
