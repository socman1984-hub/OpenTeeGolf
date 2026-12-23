// The main menu's Clubs page (see SOTGMainMenu.h): which clubs are in the bag (OTGClubs.h), a tick box
// each - everyone's, or a player's own. Each tick is kept at once.

#include "UI/Menus/SOTGMainMenu.h"
#include "Round/OTGClubs.h"

#include "UI/Menus/SOTGMenuStyle.h"

TSharedRef<SWidget> SOTGMainMenu::ClubsPage()
{
	using namespace otg::clubs;
	if (!ClubsPlayer.IsEmpty() && !Profiles.ContainsByPredicate([this](const FOTGPlayerProfile& P) { return P.Id == ClubsPlayer; })) ClubsPlayer.Reset();
	const FString Who = ClubsPlayer;
	const bool bOwn = HasOwn(Who);
	const bool bEdit = Who.IsEmpty() || bOwn;
	const TArray<FString> Have = Bag(Who);
	TArray<TSharedRef<SWidget>> Cards;

	FSetCard W;
	TArray<FString> Whose = { FString() };
	for (const FOTGPlayerProfile& P : Profiles) Whose.Add(P.Id);
	W.Add(TEXT("Whose bag"), TEXT("Everyone's is used by any player without a bag of their own, and when you play with nobody picked."),
		SetDrop(Dropdown(Whose, Who, [this](const FString& Id) {
			for (const FOTGPlayerProfile& P : Profiles) if (P.Id == Id && !Id.IsEmpty()) return P.Name;
			return FString(TEXT("Everyone's"));
		}, [this](const FString& Id) { ClubsPlayer = Id; Rebuild(); }, 14)));
	if (!Who.IsEmpty())
		W.Add(TEXT("A bag of their own"), TEXT("Off, they play with everyone's."),
			SetTick([Who]() { return HasOwn(Who); }, [this, Who](bool b) { if (b) SetBag(Who, Bag(Who)); else ClearBag(Who); Rebuild(); }));
	Cards.Add(W.Make(TEXT("The bag")));

	// (each kind of club a row of tick boxes; the last club left can't be taken out)
	FSetCard C;
	auto Group = [&](EGroup G, const FString& Name)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(0, 10));
		for (const FClub& K : All())
		{
			if (K.Group != G) continue;
			const FString Code = K.Code;
			const bool bIn = Have.Contains(Code);
			Row->AddSlot()[SNew(SBox).WidthOverride(172).IsEnabled(bEdit && G != EGroup::Putter && !(bIn && Have.Num() <= 2))
				.ToolTipText(FText::FromString(G == EGroup::Putter ? FString(TEXT("Always in the bag")) : FString::Printf(TEXT("Usually carries about %s"), *otg::units::Distance(K.CarryYd / 1.09361))))
				[Check(K.Name, bIn, [this, Who, Code](bool b) {
					TArray<FString> B = Bag(Who);
					if (b) B.AddUnique(Code); else B.Remove(Code);
					SetBag(Who, B);
					Rebuild();
				}, 14)]];
		}
		C.Wide(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(130)[Text(Name, 15, Ink, "Bold")]]
			+ SHorizontalBox::Slot().FillWidth(1)[Row], FMargin(0, 14));
	};
	Group(EGroup::Wood, TEXT("Woods"));
	Group(EGroup::Hybrid, TEXT("Hybrids"));
	Group(EGroup::Iron, TEXT("Irons"));
	Group(EGroup::Wedge, TEXT("Wedges"));
	Group(EGroup::Putter, TEXT("Putter"));
	const FString Count = FString::Printf(TEXT("%d clubs in the bag, with the putter.%s"), Have.Num(),
		Have.Num() > 14 ? TEXT(" The rules of golf allow 14 in a round; the game lets you carry as many as you like.") : TEXT(""));
	Cards.Add(C.Make(TEXT("Clubs"), Count, Button(TEXT("Standard bag"), [this, Who]() { if (Who.IsEmpty()) ClearBag(Who); else SetBag(Who, Standard()); Rebuild(); }, 13)));

	return SetPage(SetHeader(TEXT("Clubs"), TEXT("Tick the clubs you really carry. The game, the caddie and the range only pick from these, and the club keys step through them. Changes are kept at once.")), Cards, 1100.f);
}
