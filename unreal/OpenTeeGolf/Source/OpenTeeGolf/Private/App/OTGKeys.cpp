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
		{ TEXT("slope_grid"), TEXT("Slope grid"), { EKeys::G }, false, true },
		{ TEXT("weather"), TEXT("Weather and time of day"), { EKeys::L }, false, true },
		{ TEXT("designer"), TEXT("Course designer"), { EKeys::R }, false, true, TEXT("editor") },
		{ TEXT("perf"), TEXT("Frame rate"), { EKeys::P }, false, true },
	};
	return L;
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
		if (A.Id != NotId && Get(A.Id).Contains(Key)) Out.Add(A.Label);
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
		{ TEXT("scorecard"), TEXT("scorecard") }, { TEXT("mulligan"), TEXT("mulligan") }, { TEXT("replay"), TEXT("replay") }, { TEXT("save_shot"), TEXT("save shot") }, { TEXT("replays"), TEXT("replays") }, { TEXT("unplayable"), TEXT("drop") }, { TEXT("flyover"), TEXT("flyover") }, { TEXT("free_view"), TEXT("free view") }, { TEXT("camera"), TEXT("camera") }, { TEXT("slope_grid"), TEXT("slope grid") },
		{ TEXT("weather"), TEXT("weather") }, { TEXT("designer"), TEXT("designer") }, { TEXT("shot_data"), TEXT("shot data") }, { TEXT("perf"), TEXT("frame rate") }, { TEXT("menu"), TEXT("menu") } },
		TEXT("Click the ground or the map to aim     ") + AimAndClubs(TEXT("fine aim")));
}

FString otg::keys::RangeLine()
{
	TArray<FString> NewBall;
	for (const TCHAR* Id : { TEXT("continue"), TEXT("mulligan") }) if (Get(Id).Num()) NewBall.Add(Names(Id));
	FString S = Line({ { TEXT("shot_panel"), TEXT("test shot panel") }, { TEXT("swing"), TEXT("swing meter") }, { TEXT("test_shot"), TEXT("quick test shot") } }, TEXT("Click the ground to aim     ") + AimAndClubs(TEXT("aim")));
	if (NewBall.Num()) S += TEXT("     ") + FString::Join(NewBall, TEXT(" / ")) + TEXT(": new ball");
	return S + TEXT("     ") + Line({ { TEXT("scorecard"), TEXT("hide the numbers") }, { TEXT("shot_data"), TEXT("shot data") }, { TEXT("free_view"), TEXT("free view") }, { TEXT("camera"), TEXT("camera") },
		{ TEXT("weather"), TEXT("weather and time of day") }, { TEXT("perf"), TEXT("frame rate") }, { TEXT("menu"), TEXT("menu") } }, FString());
}
