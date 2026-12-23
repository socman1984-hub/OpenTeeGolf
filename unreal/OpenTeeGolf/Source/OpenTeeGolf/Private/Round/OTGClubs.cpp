// See OTGClubs.h.

#include "Round/OTGClubs.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* BagSection = TEXT("OpenTeeGolf.Bags");
	FString BagKey(const FString& Player) { return Player.IsEmpty() ? FString(TEXT("all")) : Player; }

	// (in All's order, each once, only clubs there are, the putter last; empty with nothing but the putter)
	TArray<FString> BagTidy(const TArray<FString>& Codes)
	{
		TArray<FString> Out;
		for (const otg::clubs::FClub& C : otg::clubs::All())
			if (C.Group != otg::clubs::EGroup::Putter && Codes.Contains(C.Code)) Out.Add(C.Code);
		if (Out.Num()) Out.Add(TEXT("PT"));
		return Out;
	}
	TArray<FString> BagRead(const FString& Player)
	{
		FString S;
		if (!GConfig || !GConfig->GetString(BagSection, *BagKey(Player), S, GGameUserSettingsIni)) return {};
		TArray<FString> Codes;
		S.ParseIntoArray(Codes, TEXT(","));
		return BagTidy(Codes);
	}
}

const TArray<otg::clubs::FClub>& otg::clubs::All()
{
	// (the clubs outside the standard bag sit on the line between its own: a 3 hybrid between the 5 wood
	// and the 4 hybrid)
	static const TArray<FClub> L = {
		{ TEXT("DR"), TEXT("Driver"), 230, 150, 11, 2600, EGroup::Wood },
		{ TEXT("MD"), TEXT("Mini Driver"), 222, 146, 11.5, 3000, EGroup::Wood },
		{ TEXT("W3"), TEXT("3 Wood"), 215, 142, 12, 3500, EGroup::Wood },
		{ TEXT("W4"), TEXT("4 Wood"), 207, 139, 12.5, 3850, EGroup::Wood },
		{ TEXT("H2"), TEXT("2 Hybrid"), 204, 137.5, 12.5, 4000, EGroup::Hybrid },
		{ TEXT("W5"), TEXT("5 Wood"), 200, 136, 13, 4200, EGroup::Wood },
		{ TEXT("I2"), TEXT("2 Iron"), 198, 135, 13, 4250, EGroup::Iron },
		{ TEXT("H3"), TEXT("3 Hybrid"), 196, 134, 13.5, 4300, EGroup::Hybrid },
		{ TEXT("W7"), TEXT("7 Wood"), 193, 132.5, 14, 4450, EGroup::Wood },
		{ TEXT("H4"), TEXT("4 Hybrid"), 190, 131, 14, 4500, EGroup::Hybrid },
		{ TEXT("I3"), TEXT("3 Iron"), 188, 130, 14, 4550, EGroup::Iron },
		{ TEXT("W9"), TEXT("9 Wood"), 184, 128, 14.5, 4700, EGroup::Wood },
		{ TEXT("I4"), TEXT("4 Iron"), 180, 126, 14, 4800, EGroup::Iron },
		{ TEXT("H5"), TEXT("5 Hybrid"), 178, 125, 14.5, 4900, EGroup::Hybrid },
		{ TEXT("I5"), TEXT("5 Iron"), 170, 121, 15, 5300, EGroup::Iron },
		{ TEXT("H6"), TEXT("6 Hybrid"), 168, 120, 15.5, 5450, EGroup::Hybrid },
		{ TEXT("I6"), TEXT("6 Iron"), 160, 116, 16, 6000, EGroup::Iron },
		{ TEXT("H7"), TEXT("7 Hybrid"), 158, 115, 16.5, 6150, EGroup::Hybrid },
		{ TEXT("I7"), TEXT("7 Iron"), 150, 110, 17, 6900, EGroup::Iron },
		{ TEXT("I8"), TEXT("8 Iron"), 140, 105, 19, 7800, EGroup::Iron },
		{ TEXT("I9"), TEXT("9 Iron"), 130, 100, 21, 8600, EGroup::Iron },
		{ TEXT("PW"), TEXT("Pitching Wedge"), 118, 95, 24, 9300, EGroup::Wedge },
		{ TEXT("AW"), TEXT("Approach Wedge"), 111, 91, 25.5, 9550, EGroup::Wedge },
		{ TEXT("GW"), TEXT("Gap Wedge"), 105, 87, 27, 9800, EGroup::Wedge },
		{ TEXT("SW"), TEXT("Sand Wedge"), 90, 76, 30, 10000, EGroup::Wedge },
		{ TEXT("LW"), TEXT("Lob Wedge"), 70, 64, 34, 10500, EGroup::Wedge },
		{ TEXT("PT"), TEXT("Putter"), 0, 0, 0, 0, EGroup::Putter },
	};
	return L;
}

int32 otg::clubs::Index(const FString& Code)
{
	return All().IndexOfByPredicate([&](const FClub& C) { return Code == C.Code; });
}

const otg::clubs::FClub* otg::clubs::Find(const FString& Code)
{
	const int32 I = Index(Code);
	return I == INDEX_NONE ? nullptr : &All()[I];
}

const TArray<FString>& otg::clubs::Standard()
{
	static const TArray<FString> L = { TEXT("DR"), TEXT("W3"), TEXT("W5"), TEXT("H4"), TEXT("I4"), TEXT("I5"), TEXT("I6"), TEXT("I7"),
		TEXT("I8"), TEXT("I9"), TEXT("PW"), TEXT("GW"), TEXT("SW"), TEXT("LW"), TEXT("PT") };
	return L;
}

TArray<FString> otg::clubs::Bag(const FString& Player)
{
	TArray<FString> B;
	if (!Player.IsEmpty()) B = BagRead(Player);
	if (!B.Num()) B = BagRead(FString());
	return B.Num() ? B : Standard();
}

bool otg::clubs::HasOwn(const FString& Player) { return !Player.IsEmpty() && BagRead(Player).Num() > 0; }

void otg::clubs::SetBag(const FString& Player, const TArray<FString>& Codes)
{
	const TArray<FString> B = BagTidy(Codes);
	if (!GConfig || !B.Num()) return;
	GConfig->SetString(BagSection, *BagKey(Player), *FString::Join(B, TEXT(",")), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void otg::clubs::ClearBag(const FString& Player)
{
	if (!GConfig) return;
	GConfig->RemoveKey(BagSection, *BagKey(Player), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

FString otg::clubs::Nearest(const TArray<FString>& Codes, double Yards)
{
	const FClub* Best = nullptr;
	for (const FString& Code : Codes)
		if (const FClub* C = Find(Code); C && C->Group != EGroup::Putter && (!Best || FMath::Abs(C->CarryYd - Yards) < FMath::Abs(Best->CarryYd - Yards))) Best = C;
	return Best ? FString(Best->Code) : FString(TEXT("I7"));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Round/OTGCaddie.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGClubsTest, "OpenTeeGolf.Round.Clubs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGClubsTest::RunTest(const FString&)
{
	using namespace otg::clubs;
	// each club flies shorter than the one before it - as listed, and as its typical strike really flies
	double LastYd = 1000, LastM = 1000;
	for (const FClub& C : All())
	{
		TestEqual(TEXT("Codes are single"), Index(C.Code), int32(&C - All().GetData()));
		if (C.Group == EGroup::Putter) continue;
		otg::caddie::FClub K;
		K.Mph = C.Mph; K.Vla = C.Vla; K.BackSpin = C.Spin;
		double Carry = 0, Total = 0;
		otg::caddie::Stock(otg::caddie::Strike(K, otg::caddie::FForm()), Carry, Total);
		AddInfo(FString::Printf(TEXT("%s: %.0f yd listed, %.1f yd flown"), C.Name, C.CarryYd, Carry * 1.09361));
		TestTrue(FString::Printf(TEXT("%s listed shorter than the last"), C.Name), C.CarryYd < LastYd);
		TestTrue(FString::Printf(TEXT("%s flies shorter than the last"), C.Name), Carry < LastM);
		LastYd = C.CarryYd; LastM = Carry;
	}
	// a player's own bag, kept in order with the putter, and gone again
	const FString Me = TEXT("test-otg-clubs");
	ClearBag(Me);
	TestFalse(TEXT("None of their own"), HasOwn(Me));
	SetBag(Me, { TEXT("SW"), TEXT("H3"), TEXT("??"), TEXT("DR"), TEXT("H3") });
	TestEqual(TEXT("Tidied"), FString::Join(Bag(Me), TEXT(",")), FString(TEXT("DR,H3,SW,PT")));
	TestEqual(TEXT("Nearest carried"), Nearest(Bag(Me), 150), FString(TEXT("H3")));
	SetBag(Me, { TEXT("PT") });
	TestEqual(TEXT("A putter alone isn't kept"), Bag(Me).Num(), 4);
	const auto Caddie = otg::caddie::BuildBag(Me);
	TestEqual(TEXT("The caddie has only these"), Caddie.Clubs.Num(), 3);
	ClearBag(Me);
	TestFalse(TEXT("Gone"), HasOwn(Me));
	return true;
}
#endif
