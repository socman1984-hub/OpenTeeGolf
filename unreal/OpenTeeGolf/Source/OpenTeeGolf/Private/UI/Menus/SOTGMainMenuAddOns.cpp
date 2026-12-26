// The main menu's Add-ons page (see SOTGMainMenu.h): the optional parts of the game (OTGAddOns.h), each
// a tick box, and the Mods page beside it: the player's own pictures, buildings and objects (OTGMods.h). Also what each page needs: a link to a page whose add-on is off lands here instead.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "App/OTGMods.h"
#include "App/OTGNetSubsystem.h"
#include "App/OTGPrefs.h"
#include "UI/Hud/SOTGSecondScreen.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"

#include "UI/Menus/SOTGMenuStyle.h"

const TCHAR* SOTGMainMenu::PageAddOn(EPage P) const
{
	switch (P)
	{
	case EPage::Online: return Net() && Net()->InSession() ? nullptr : TEXT("online");   // (in a game: its lobby whatever's picked)
	case EPage::Caddie: return TEXT("caddie");
	case EPage::Commentary: return TEXT("commentary");
	case EPage::Studio: return TEXT("editor");
	default: return nullptr;   // (the course editor itself isn't here: a course just built is looked over in it, add-on or not)
	}
}

bool SOTGMainMenu::PageOn(EPage P) const
{
	const TCHAR* Id = PageAddOn(P);
	return !Id || otg::addons::On(Id);
}

void SOTGMainMenu::AskForAddOn(const FString& Id)
{
	AddOnWanted = Id;
	Page = EPage::AddOns;
	Rebuild();
}

void SOTGMainMenu::SetAddOn(const FString& Id, bool b)
{
	otg::addons::Set(Id, b);
	// (one with an off switch of its own is switched on with it: ticked here, it works)
	if (b && Id == TEXT("caddie")) otg::prefs::SetCaddieBool(TEXT("CaddieTalk"), true);
	if (b && Id == TEXT("commentary") && otg::prefs::Commentary() == TEXT("off")) otg::prefs::SetCommentary(TEXT("Commentary"), TEXT("highlights"));
	if (Id == TEXT("secondscreen"))
	{
		// (with one monitor it would open over the game: left to its own switch)
		FDisplayMetrics M;
		FDisplayMetrics::RebuildDisplayMetrics(M);
		if (b && M.MonitorInfo.Num() > 1) otg::prefs::SetSecondScreen(true);
		SOTGSecondScreen::Sync();
	}
	if (AddOnWanted == Id) AddOnWanted.Reset();
	Rebuild();
}

// The player's mods: each what it replaces and a tick box, and the way to add or start one
TSharedRef<SWidget> SOTGMainMenu::ModsPage()
{
	otg::mods::Scan();   // (what's in the folder now)
	FSetCard C;
	// (ticking one changes what another says when two have the same thing: only then drawn again, which scrolls to the top)
	TSet<FString> Seen;
	bool bShared = false;
	for (const otg::mods::FMod& M : otg::mods::All())
	{
		for (const auto& F : M.Files) { bool b = false; Seen.Add(F.Key, &b); bShared |= b; }
		for (const otg::mods::FThing& T : M.Things) if (T.bTurf) { bool b = false; Seen.Add(TEXT("turf/") + FPaths::GetCleanFilename(T.Type), &b); bShared |= b; }
	}
	for (const otg::mods::FMod& M : otg::mods::All())
	{
		TArray<FString> Does, Beaten;
		for (const otg::mods::FPart& P : otg::mods::Parts())
		{
			const FString Key = P.Key;
			if (!M.Files.Contains(Key) && !M.Files.Contains(Key + TEXT("_normal"))) continue;
			Does.Add(P.Name);
			const otg::mods::FMod* By = otg::mods::Has(Key);
			if (otg::mods::On(M.Id) && M.Files.Contains(Key) && By && By->Id != M.Id) Beaten.Add(FString::Printf(TEXT("the %s from %s"), P.Name, *By->Name));
		}
		// (its buildings, objects, trees and tall grass, those that can't be used, and any that would slow a round down)
		TArray<FString> Adds, Trees, Grass, Broken, Heavy, Blades;
		for (const otg::mods::FThing& T : M.Things)
		{
			if (!T.Problem.IsEmpty()) { Broken.Add(T.Name + TEXT(": ") + T.Problem); continue; }
			(T.bTree ? Trees : T.bGrass ? Grass : T.bTurf ? Blades : Adds).AddUnique(T.bTurf ? T.Name.ToLower() : T.Name);
			if (const otg::mods::FThing* By = T.bTurf && otg::mods::On(M.Id) ? otg::mods::Turf(FPaths::GetCleanFilename(T.Type)) : nullptr; By && By->Type != T.Type)
				if (const otg::mods::FMod* From = otg::mods::All().FindByPredicate([&](const otg::mods::FMod& X) { return X.Things.ContainsByPredicate([&](const otg::mods::FThing& Y) { return Y.Type == By->Type; }); }))
					Beaten.Add(FString::Printf(TEXT("the blades on the %s from %s"), *T.Name.ToLower(), *From->Name));
			if (T.IsHeavy()) Heavy.Add(FString::Printf(TEXT("%s (%s triangles)"), *T.Name, *FText::AsNumber(T.Triangles).ToString()));
		}
		auto Some = [](const TArray<FString>& L, int32 Most) { return FString::Join(TArray<FString>(L.GetData(), FMath::Min(L.Num(), Most)), TEXT(", ")) + (L.Num() > Most ? FString::Printf(TEXT(" and %d more"), L.Num() - Most) : FString()); };
		FString Help = M.About.IsEmpty() ? FString() : M.About + TEXT("\n");
		Help += Does.Num() ? TEXT("Changes the ") + FString::Join(Does, TEXT(", ")) + TEXT(".") : M.Bad.Num() || M.Things.Num() ? FString() : FString(TEXT("Nothing in it the game knows. Its pictures' names say what they replace: ball.png, flag.png, fairway.jpg."));
		if (Adds.Num()) Help += FString(Does.Num() ? TEXT(" ") : TEXT("")) + TEXT("To put on a course: ") + Some(Adds, 8) + TEXT(".");
		if (Trees.Num()) Help += FString(Does.Num() || Adds.Num() ? TEXT(" ") : TEXT("")) + TEXT("Trees: ") + Some(Trees, 8) + TEXT(".");
		if (Grass.Num()) Help += FString(Does.Num() || Adds.Num() || Trees.Num() ? TEXT(" ") : TEXT("")) + TEXT("Tall grass: ") + Some(Grass, 8) + TEXT(".");
		if (Blades.Num()) Help += FString(Does.Num() || Adds.Num() || Trees.Num() || Grass.Num() ? TEXT(" ") : TEXT("")) + TEXT("Blades of grass on the ") + Some(Blades, 8) + TEXT(".");
		if (Heavy.Num()) Help += TEXT(" Very detailed, so a few of them can slow the game down: ") + Some(Heavy, 3) + TEXT(".");
		if (Broken.Num()) Help += FString(Does.Num() || Adds.Num() || Trees.Num() || Grass.Num() || Blades.Num() ? TEXT(" ") : TEXT("")) + TEXT("Can't be used: ") + Some(Broken, 3) + TEXT(".");
		if (Beaten.Num()) Help += TEXT(" Another mod comes first, so you'll see ") + FString::Join(Beaten, TEXT(", ")) + TEXT(".");
		if (M.Unused.Num() && Does.Num()) Help += TEXT(" Not used: ") + FString::JoinBy(TArray<FString>(M.Unused.GetData(), FMath::Min(M.Unused.Num(), 5)), TEXT(", "), [](const FString& S) { return S; }) + (M.Unused.Num() > 5 ? TEXT("...") : TEXT("."));
		if (M.Bad.Num()) Help += FString::Printf(TEXT("%sCan't be read as a picture: %s."), Does.Num() ? TEXT(" ") : TEXT(""), *FString::Join(M.Bad, TEXT(", ")));
		C.Add(M.Author.IsEmpty() ? M.Name : FString::Printf(TEXT("%s, by %s"), *M.Name, *M.Author), Help,
			SetTick([Id = M.Id]() { return otg::mods::On(Id); }, [this, bShared, Id = M.Id](bool b) { otg::mods::Set(Id, b); if (bShared) Rebuild(); }), Does.Num() + Adds.Num() + Trees.Num() + Grass.Num() + Blades.Num() > 0);
	}
	if (!otg::mods::All().Num()) C.Wide(Para(TEXT("No mods yet. Put a mod's folder in the mods folder, or start your own: it makes one with a ball and a flag you can paint over, and a list of what else you can change."), 13, Soft));
	C.Wide(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Open the mods folder"), []() { const FString F = otg::mods::Folder(); IFileManager::Get().MakeDirectory(*F, true); FPlatformProcess::ExploreFolder(*F); }, 13)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[Button(TEXT("Start a mod of your own"), [this]() { const FString D = otg::mods::MakeStarter(); if (!D.IsEmpty()) FPlatformProcess::ExploreFolder(*D); Rebuild(); }, 13)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[Button(TEXT("Look again"), [this]() { Rebuild(); }, 13)]);
	return SetPage(SetHeader(TEXT("Mods"), TEXT("Your own pictures on the ball, the flag, the grass and the sand, and your own buildings, objects, trees and tall grass to put on a course: press R in a round, then Structures, Trees or Grass. A mod's blades for the mown grass show on every course. Changes show the next time you start a round or the range.")), { C.Make(TEXT("Your mods")) });
}

TSharedRef<SWidget> SOTGMainMenu::AddOnsPage()
{
	TArray<TSharedRef<SWidget>> Cards;
	// (sent here by a link to something that's off)
	for (const otg::addons::FAddOn& A : otg::addons::All())
		if (A.Id == AddOnWanted && !otg::addons::On(*A.Id))
			Cards.Add(Card(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Para(FString::Printf(TEXT("That needs the %s add-on, which is off."), *A.Name), 15, Gold)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[Button(TEXT("Turn it on"), [this, Id = A.Id]() { SetAddOn(Id, true); }, 14, true)]));
	const bool bOnline = Net() && Net()->InSession();
	FSetCard C;
	for (const otg::addons::FAddOn& A : otg::addons::All())
	{
		const FString Id = A.Id;
		const bool bLocked = bOnline && Id == TEXT("online");
		C.Add(A.Name, bLocked ? FString(TEXT("Can't be turned off while you're in an online game: leave it first.")) : A.About,
			SetTick([Id]() { return otg::addons::On(*Id); }, [this, Id](bool b) { SetAddOn(Id, b); }), !bLocked);
	}
	Cards.Add(C.Make(TEXT("Add-ons")));
	return SetPage(SetHeader(TEXT("Add-ons"), TEXT("Extra parts of the game. Turn off the ones you don't want, to keep them out of the way. Turning one off only hides it: its settings, scores and progress are kept for when you turn it back on."),
		Button(TEXT("Walk me through them"), [this]() { StartTour(ETour::Again); }, 14, true)), Cards);
}
