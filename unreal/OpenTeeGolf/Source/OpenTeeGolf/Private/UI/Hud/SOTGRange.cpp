// See SOTGRange.h.

#include "UI/Hud/SOTGRange.h"

#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SBoxPanel.h"

using namespace otg::ui;

namespace
{
	constexpr int32 RowsShown = 8;
	FString Side(double V, const TCHAR* Unit, int32 Places = 0)
	{
		const double R = Places ? FMath::RoundToDouble(FMath::Abs(V) * 10) / 10 : FMath::RoundToDouble(FMath::Abs(V));
		if (R == 0) return FString::Printf(TEXT("0%s"), Unit);
		const TCHAR* Way = V > 0 ? TEXT("R") : TEXT("L");
		return Places ? FString::Printf(TEXT("%.1f%s %s"), R, Unit, Way) : FString::Printf(TEXT("%.0f%s %s"), R, Unit, Way);
	}
	FString Whole(double V) { return FText::AsNumber(FMath::RoundToInt(V)).ToString(); }
	// (the shots are kept in yards, feet and mph: shown in the player's units)
	constexpr double FtPerM = 3.2808399, YdPerM = 1.0936133;
	double Val(double Yards) { return otg::units::DistanceValue(Yards / YdPerM); }
	FString Yd(double Y) { return Whole(Val(Y)) + TEXT(" ") + otg::units::DistanceUnit(); }
}

void SOTGRangePanel::Construct(const FArguments&)
{
	// (scrolled when taller than the room the HUD gives it, its bar outside the panel so the text
	// keeps its width; the empty room under it lets clicks through to the ground)
	TSharedRef<SScrollBar> Bar = SNew(SScrollBar).Thickness(FVector2D(6, 6));
	ChildSlot
	[
		SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(360)
			[
				SNew(SScrollBox).Visibility(EVisibility::SelfHitTestInvisible).ExternalScrollbar(Bar)
				+ SScrollBox::Slot()
				[
					Box(SAssignNew(Body, SVerticalBox), FMargin(16, 12))
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0, 0, 0)[Bar]
	];
	Show({}, FString(), FString());
}

void SOTGRangePanel::Show(const TArray<FOTGRangeShot>& Shots, const FString& Club, const FString& ClubName, const FOTGTargetScore* Game,
	const TSharedPtr<SWidget>& Coach, bool bHideNumbers)
{
	Body->ClearChildren();
	// closest to the pin, long drive: who's to hit, then everyone's best ball, the leader first
	if (Game && Game->Game.TakesTurns())
	{
		const FOTGTargetScore& G = *Game;
		const FOTGTargetGame& R = G.Game;
		const FString Pin = otg::units::Metric() ? otg::units::Distance(G.TargetYards / YdPerM) : FString::Printf(TEXT("%d yd"), G.TargetYards);
		auto Far = [&R](double M) { return M < 20 && !R.IsLong() ? otg::units::Short(M) : otg::units::Distance(M); };
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			Text(G.bOver ? R.Title() + TEXT("  ·  game over")
				: R.NumPlayers() > 1 ? FString::Printf(TEXT("%s  ·  %s to hit"), *R.Title(), *R.PlayerName(G.Turn()))
				: FString::Printf(TEXT("%s  ·  ball %d of %d"), *R.Title(), FMath::Min(G.Shot + 1, R.Shots), R.Shots), 15, Soft, "Bold")
		];
		// (each player: their colour, name, closest ball that counts and balls hit)
		TArray<int32> Order;
		for (int32 p = 0; p < R.NumPlayers(); p++) Order.Add(p);
		Order.Sort([&G](int32 A, int32 B) {
			if (G.Game.UsesTotals() && G.Totals.IsValidIndex(A) && G.Totals.IsValidIndex(B) && G.Totals[A] != G.Totals[B]) return G.Totals[A] > G.Totals[B];
			const int32 a = G.BestOf(A), b = G.BestOf(B);
			if ((a < 0) != (b < 0)) return a >= 0;
			return a >= 0 && b >= 0 ? G.Beats(G.Balls[a].DistM, G.Balls[b].DistM) : A < B;
		});
		TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(1, 1.f);
		static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 6.f);
		const int32 Lead = G.Leader();
		for (int32 r = 0; r < Order.Num(); r++)
		{
			const int32 p = Order[r];
			const int32 Best = G.BestOf(p);
			int32 Hit = 0;
			for (const FOTGTargetScore::FBall& B : G.Balls) if (B.Player == p) Hit++;
			const bool bLeads = Best >= 0 && Best == Lead;
			Table->AddSlot(0, r).Padding(0, 3, 8, 3).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SBorder).BorderImage(&Dot).BorderBackgroundColor(R.PlayerColour(p)).Padding(0)]
			];
			Table->AddSlot(1, r).Padding(0, 3, 10, 3)[Text(R.PlayerName(p), 15, bLeads ? Gold : Ink, "Bold")];
			const FString Ball = Best < 0 ? FString(TEXT("-")) : G.Balls[Best].DistM <= 0 ? FString(TEXT("Holed")) : Far(G.Balls[Best].DistM);
			if (R.IsTwentyOne())
			{
				// (exactly 21: the points, big, and how many to go)
				const int32 Have = G.Totals.IsValidIndex(p) ? G.Totals[p] : 0;
				Table->AddSlot(2, r).Padding(0, 3, 10, 3).VAlign(VAlign_Center)[Text(Have == 21 ? FString(TEXT("21!")) : FString::Printf(TEXT("%d to go"), 21 - Have), 12, bLeads ? Gold : Soft)];
				Table->AddSlot(3, r).Padding(0, 3, 0, 3)[Text(FString::FromInt(Have), 17, Gold, "Bold")];
				continue;
			}
			if (R.IsBocce())
			{
				// (golf bocce: the points, big; this end's closest ball and balls hit, small)
				Table->AddSlot(2, r).Padding(0, 3, 10, 3).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%s  %d/%d"), *Ball, Hit, R.Shots), 12, bLeads ? Gold : Soft)];
				Table->AddSlot(3, r).Padding(0, 3, 0, 3)[Text(FString::FromInt(G.Totals.IsValidIndex(p) ? G.Totals[p] : 0), 17, Gold, "Bold")];
				continue;
			}
			Table->AddSlot(2, r).Padding(0, 3, 10, 3)[Text(Ball, 15, bLeads ? Gold : Ink, "Bold")];
			Table->AddSlot(3, r).Padding(0, 3, 0, 3)[Text(FString::Printf(TEXT("%d/%d"), Hit, R.Shots), 12, Soft)];
		}
		Body->AddSlot().AutoHeight().Padding(0, 2, 0, 4)[Table];
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
		[
			SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).AutoWrapText(true).Text(FText::FromString(R.IsTwentyOne()
				? FString::Printf(TEXT("Aiming at the %s green  ·  shot %d of %d each  ·  rings on every green: 10, 5, 3 and 1  ·  over 21 goes back to 11"), *Pin, FMath::Min(G.Shot / FMath::Max(1, R.NumPlayers()) + 1, R.Shots), R.Shots)
				: R.IsBocce()
				? FString::Printf(TEXT("End %d  ·  pin %s  ·  %s  ·  on the green to count"), G.End, *Pin, *R.Describe())
				: R.IsLong()
				? FString::Printf(TEXT("%s%s"), *R.Describe(), G.BestM >= 0 ? *FString::Printf(TEXT("  ·  longest yet %s"), *Far(G.BestM)) : TEXT(""))
				: FString::Printf(TEXT("Pin %s  ·  %s%s"), *Pin, R.bGreenOnly ? TEXT("on the green to count") : TEXT("anywhere counts"),
				G.BestM >= 0 ? *FString::Printf(TEXT("  ·  closest yet %s"), *Far(G.BestM)) : TEXT(""))))
		];
	}
	// target practice: the game so far
	else if (Game)
	{
		const FOTGTargetScore& G = *Game;
		const FString Target = otg::units::Metric() ? otg::units::Distance(G.TargetYards / YdPerM) : FString::Printf(TEXT("%d yd"), G.TargetYards);
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			Text(G.bOver ? G.Game.Title() + TEXT("  ·  game over") : FString::Printf(TEXT("%s  ·  shot %d of %d"), *G.Game.Title(), FMath::Min(G.Shot + 1, G.Game.Shots), G.Game.Shots), 15, Soft, "Bold")
		];
		TSharedRef<SGridPanel> Top = SNew(SGridPanel);
		TArray<TPair<FString, FString>> Cells = {
			{ TEXT("Points"), FString::FromInt(G.Points) },
			G.Game.IsKnock() ? TPair<FString, FString>(TEXT("Down"), FString::Printf(TEXT("%d/%d"), G.Down, G.Blocks))
			: G.Game.UsesTargets() ? TPair<FString, FString>(G.CountLabel(), FString::FromInt(G.Down))
			: TPair<FString, FString>(G.bOver ? TEXT("Out of") : TEXT("Target"), G.bOver ? FString::FromInt(G.Game.Shots * 10) : Target),
			{ G.bNewBest ? TEXT("New best!") : TEXT("Best"), G.Best > 0 ? FString::FromInt(G.Best) : FString(TEXT("-")) },
		};
		// (knock-down, balloons, hoops, boats: how far to hit it, first)
		if (!G.bOver && (G.Game.IsKnock() || G.Game.UsesTargets())) Cells.Insert({ TEXT("To hit"), Target }, 0);
		for (int32 i = 0; i < Cells.Num(); i++)
			Top->AddSlot(i, 0).Padding(0, 0, 22, 6)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Key, 11, Soft)]
				+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Value, 22, i == 0 || (i == Cells.Num() - 1 && G.bNewBest) ? Gold : Ink, "Bold")]
			];
		Body->AddSlot().AutoHeight()[Top];
		// (each shot's points, in a row: the bullseyes gold)
		if (G.Each.Num())
		{
			TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 2));
			for (int32 i = 0; i < G.Each.Num(); i++)
				Row->AddSlot()[Text(FString::FromInt(G.Each[i]), 14, G.Each[i] >= 10 ? Gold : G.Each[i] ? Ink : Soft, "Bold")];
			Body->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Row];
		}
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Text(G.Game.Describe(), 12, Soft)];
	}
	// the last shot (the coach holding the numbers back for the set: its part only)
	if (Coach && !Game && bHideNumbers && Shots.Num())
	{
		Body->AddSlot().AutoHeight()[Coach.ToSharedRef()];
		return;
	}
	Body->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(Shots.Num() ? FString::Printf(TEXT("Last shot  ·  %s"), *Shots.Last().ClubName) : FString(Game ? TEXT("Your shots") : TEXT("Driving range")), 15, Soft, "Bold")];
	if (!Shots.Num())
	{
		Body->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Game && Game->Game.IsLong()
			? TEXT("Hit a drive down the grid with your launch monitor, or press T for the test shot panel (Space for a quick one). It must finish between the grid's side lines to count.")
			: Game && Game->Game.Kind == TEXT("balloons")
			? TEXT("Fly the ball through the balloons with your launch monitor, or press T for the test shot panel (Space for a quick one). The further and higher a balloon, the more it's worth; gold ones double. One shot can pop several.")
			: Game && Game->Game.Kind == TEXT("hoops")
			? TEXT("Fly the ball through the hoops with your launch monitor, or press T for the test shot panel (Space for a quick one). The small ones score most, and more the further off they are. One shot can go through several.")
			: Game && Game->Game.Kind == TEXT("boats")
			? TEXT("Hit the boats sailing on the pond (the yardage is over each one: carry it that far) with your launch monitor, or press T for the test shot panel (Space for a quick one). The small ones score most. A ball that comes down in the water is gone.")
			: Game && Game->Game.IsTwentyOne()
			? TEXT("Hit at any green's rings with your launch monitor, or press T for the test shot panel (Space for a quick one): 10, 5, 3 and 1 points. Make exactly 21 to win - go over and it's back to 11.")
			: Game && Game->Game.IsKnock()
			? TEXT("Knock the structure down with your launch monitor, or press T for the test shot panel (Space for a quick one). Fly it a little past the front: a ball landing short stops in front of it. 10 points for each block that falls, double if the ball hits it before it lands, and 50 more for knocking it down.")
			: Game
			? TEXT("Hit a ball at the target with your launch monitor, or press T for the test shot panel (Space for a quick one). The club and aim are set for each target: change them as you like.")
			: TEXT("Hit a ball with your launch monitor, or press T for the test shot panel (Space for a quick one). Each shot's numbers show here, with your recent shots and averages for the club in hand.")))
			.Font(Font(13)).ColorAndOpacity(Ink).AutoWrapText(true)];
		if (Coach && !Game) Body->AddSlot().AutoHeight()[Coach.ToSharedRef()];
		return;
	}
	const FOTGRangeShot& L = Shots.Last();
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	const TPair<FString, FString> Cells[] = {
		{ TEXT("Carry"), Yd(L.CarryYd) }, { TEXT("Total"), Yd(L.TotalYd) }, { TEXT("Offline"), Side(Val(L.OfflineYd), *(FString(TEXT(" ")) + otg::units::DistanceUnit())) },
		{ TEXT("Ball speed"), otg::units::Speed(L.Mph, 1) }, { TEXT("Launch"), FString::Printf(TEXT("%.1f°"), L.Launch) }, { TEXT("Apex"), otg::units::Height(L.ApexFt / FtPerM) },
		{ TEXT("Spin"), L.EarlySpin >= 0 ? Whole(L.EarlySpin) + TEXT(" first\n") + Whole(L.Spin) + TEXT(" final") : Whole(L.Spin) + TEXT(" rpm") }, { TEXT("Spin axis"), Side(L.Axis, TEXT("°"), 1) }, { TEXT("Direction"), Side(L.Direction, TEXT("°"), 1) },
	};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Cells); i++)
	{
		Grid->AddSlot(i % 3, i / 3).Padding(0, 0, 14, 8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Key, 11, Soft)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Value, i < 3 ? 20 : 16, i < 3 ? Gold : Ink, "Bold")]
		];
	}
	Body->AddSlot().AutoHeight()[Grid];

	// the coach's part, in place of the club's shots
	if (Coach && !Game)
	{
		Body->AddSlot().AutoHeight()[Coach.ToSharedRef()];
		return;
	}
	// the club in hand's shots
	TArray<const FOTGRangeShot*> Mine;
	for (int32 i = Shots.Num() - 1; i >= 0; i--) if (Shots[i].Club == Club) Mine.Add(&Shots[i]);
	Body->AddSlot().AutoHeight().Padding(0, 8, 0, 4)[Text(FString::Printf(TEXT("%s  ·  %d shot%s"), *ClubName, Mine.Num(), Mine.Num() == 1 ? TEXT("") : TEXT("s")), 15, Soft, "Bold")];
	if (!Mine.Num())
	{
		Body->AddSlot().AutoHeight()[Text(TEXT("No shots with this club yet"), 13, Soft)];
		return;
	}
	TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 0.6f);
	const TCHAR* Head[] = { TEXT("#"), TEXT("Carry"), TEXT("Total"), TEXT("Offline"), TEXT("Speed"), TEXT("Spin") };
	for (int32 c = 0; c < UE_ARRAY_COUNT(Head); c++) Table->AddSlot(c, 0).Padding(0, 0, 10, 3)[Text(Head[c], 11, Soft)];
	auto Row = [&](int32 R, const FString& Label, const FOTGRangeShot& S, const FLinearColor& Colour, const char* Weight) {
		const FString V[] = { Label, Whole(Val(S.CarryYd)), Whole(Val(S.TotalYd)), Side(Val(S.OfflineYd), TEXT("")), Whole(otg::units::SpeedValue(S.Mph)), Whole(S.Spin) };
		for (int32 c = 0; c < UE_ARRAY_COUNT(V); c++) Table->AddSlot(c, R).Padding(0, 1, 10, 1)[Text(V[c], 13, Colour, Weight)];
	};
	for (int32 i = 0; i < FMath::Min(RowsShown, Mine.Num()); i++) Row(i + 1, FString::FromInt(Mine.Num() - i), *Mine[i], i == 0 ? Ink : Soft, "Regular");
	// the averages (all of this club's shots), and how wide they spread
	FOTGRangeShot A;
	double Lo = 1e9, Hi = -1e9;
	for (const FOTGRangeShot* S : Mine)
	{
		A.CarryYd += S->CarryYd; A.TotalYd += S->TotalYd; A.OfflineYd += S->OfflineYd; A.Mph += S->Mph; A.Spin += S->Spin;
		A.Launch += S->Launch; A.ApexFt += S->ApexFt;
		Lo = FMath::Min(Lo, S->OfflineYd); Hi = FMath::Max(Hi, S->OfflineYd);
	}
	const double K = 1.0 / Mine.Num();
	A.CarryYd *= K; A.TotalYd *= K; A.OfflineYd *= K; A.Mph *= K; A.Spin *= K; A.Launch *= K; A.ApexFt *= K;
	Row(FMath::Min(RowsShown, Mine.Num()) + 1, TEXT("Avg"), A, Gold, "Bold");
	Body->AddSlot().AutoHeight()[Table];
	if (Mine.Num() > 1)
		Body->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			Text(FString::Printf(TEXT("Launch %.1f°  ·  apex %s  ·  spread %s"), A.Launch, *otg::units::Height(A.ApexFt / FtPerM), *Yd(Hi - Lo)), 12, Soft)
		];
}
