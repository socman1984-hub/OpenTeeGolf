// Practice on a course (the main menu's Practice > On a course; AOTGRound::IsPractice): one player on
// any hole, nothing scored. A bar at the top of the HUD picks the hole, drops the ball anywhere - a
// click on the course (fly there with the free view first) or on the minimap, on whichever hole is
// nearest - sends it back to the tee, and says whether every shot is played from the same spot or on
// from where the last one finished (then back to the spot once it's holed). See OTGRound.h.

#include "Round/OTGRound.h"
#include "App/OTGPrefs.h"
#include "UI/OTGUi.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SCheckBox.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGPractice, Log, All);

#include "Round/OTGRoundShared.h"

using namespace otg::ui;

void AOTGRound::UpdatePracticeBar()
{
	if (!Hud) return;
	if (bRange && !RangeMode.Game) { if (otg::addons::On(TEXT("coach"))) Coach.UpdateBar(); return; }   // (the range: the swing coach's bar)
	if (!bPractice || RangeMode.Game || !Data || !Data->Holes.IsValidIndex(HoleIndex)) { Hud->SetPracticeBar(nullptr); return; }   // (none in a game)
	TWeakObjectPtr<AOTGRound> Self(this);
	auto Do = [Self](TFunction<void(AOTGRound&)> F) { return [Self, F]() { if (Self.IsValid()) F(*Self); }; };
	if (const auto* D = DrillShot())
	{
		const FString Title = FString::Printf(TEXT("PRACTICE  %d/%d   /   Hole %d   /   %s   /   %s   /   Attempt %d of 5"),
			DrillIndex + 1, Setup_.DrillShots.Num(), Hole().Number, *Len(D->FromPin), *SurfaceDisplay(otg::Surface(D->Lie)), FMath::Min(5, DrillTries + (bPracticeReset ? 0 : 1)));
		const FString Detail = FString::Printf(TEXT("%d successful  /  %s%s"), DrillWins, *DrillResult,
			D->bConditions ? TEXT("") : TEXT("  /  Approximate weather"));
		Hud->SetPracticeBar(Box(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Title, 13, Gold, "Bold")]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0)[Button(TEXT("Skip"), Do([](AOTGRound& R) {
					if (R.Phase == EPhase::Ready && !R.Replay.bOn) R.LoadDrill(R.DrillIndex + 1);
				}), 12)]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Free practice"), Do([](AOTGRound& R) {
					if (R.Phase == EPhase::Ready && !R.Replay.bOn) R.LoadDrill(R.Setup_.DrillShots.Num());
				}), 12)]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 5, 0, 0)[Text(Detail, 12, Soft)], FMargin(12, 7), Solid));
		return;
	}
	TArray<FString> Holes;
	for (const FOTGHole& H : Data->Holes) Holes.Add(FString::FromInt(H.Number));
	const UOTGCourseData* D = Data;
	const TSharedRef<SWidget> HolePick = Dropdown(Holes, FString::FromInt(Hole().Number),
		[D](const FString& V) {
			for (const FOTGHole& X : D->Holes) if (X.Number == FCString::Atoi(*V)) return FString::Printf(TEXT("Hole %d  ·  Par %d"), X.Number, X.Par);
			return V;
		},
		[Self](const FString& V) { if (Self.IsValid()) Self->GoToHole(FCString::Atoi(*V)); }, 14);
	FString Where;
	if (bPickingSpot) Where = TEXT("Click where the ball goes - on the course or the minimap. Far off? Press F and fly there first.");
	else if (PracticeSpot) Where = FString::Printf(TEXT("Playing from your spot: %s to the pin, %s"), *Len(Dist(*PracticeSpot, Pin())), *SurfaceDisplay(Course.SurfaceAt(PracticeSpot->x, PracticeSpot->z)).ToLower());
	else Where = TEXT("Playing from the tee");
	const TSharedRef<SWidget> Bar = Box(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(TEXT("PRACTICE"), 14, Gold, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(170)[HolePick]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
			[
				Button(bPickingSpot ? TEXT("Cancel") : TEXT("Drop the ball..."), Do([](AOTGRound& R) { R.PracticePick(!R.bPickingSpot); }), 14, bPickingSpot)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Button(TEXT("Back to the tee"), Do([](AOTGRound& R) { R.PracticeToTee(); }), 14)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				Check(TEXT("Every shot from the same spot"), otg::prefs::PracticeSameSpot(), [Self](bool b) { otg::prefs::SetPracticeSameSpot(b); if (Self.IsValid()) Self->UpdatePracticeBar(); }, 13)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Text(Where, 13, bPickingSpot ? Gold : Soft)],
		FMargin(14, 8), Solid);
	Hud->SetPracticeBar(Bar);
}

void AOTGRound::PracticePick(bool bOn)
{
	if (!bPractice) return;
	bPickingSpot = bOn;
	if (bOn) HudView.Toast(TEXT("Click where the ball goes"), 2.f);
	UpdatePracticeBar();
}

bool AOTGRound::PracticeClick(const FVector& Origin, const FVector& Dir)
{
	if (!bPractice || !bPickingSpot) return false;
	FVector Hit;
	if (!GroundAlongRay(Origin, Dir, Hit)) { HudView.Toast(TEXT("Click on the ground"), 2.f); return true; }
	const FVector C = Data->WorldToCourse(Hit);
	PracticeDropAt(C.X, C.Z);
	return true;
}

// The ball on that spot (course metres) on the hole nearest it - its tee, aim points and green - the
// view behind it, aimed at the pin
void AOTGRound::PracticeDropAt(double X, double Z)
{
	if (!bPractice || !Data) return;
	const otg::Surface S = Course.SurfaceAt(X, Z);
	if (!Playable(S)) { HudView.Toast(S == otg::Surface::Water ? TEXT("That's in the water: pick somewhere else") : TEXT("That's off the course: pick somewhere else"), 2.5f); return; }
	// (the nearest hole: the distance from the spot to the line down each)
	int32 Best = HoleIndex;
	double BestD = 1e18;
	const FVector2D P(X, Z);
	for (int32 i = 0; i < Data->Holes.Num(); i++)
	{
		const FOTGHole& H = Data->Holes[i];
		TArray<FVector2D> Line;
		const otg::V3 T = TeeOf(H, TeeName);
		Line.Add(FVector2D(T.x, T.z));
		for (const FVector& A : H.Aims) Line.Add(FVector2D(A.X, A.Z));
		const FVector* PP = H.Pins.Find(PinName);
		const FVector G = PP ? *PP : H.GreenCenter;
		Line.Add(FVector2D(G.X, G.Z));
		for (int32 k = 0; k + 1 < Line.Num(); k++)
		{
			const FVector2D A = Line[k], B = Line[k + 1], AB = B - A;
			const double F = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(1e-6, AB.SizeSquared()), 0.0, 1.0);
			const double Dd = FVector2D::Distance(P, A + AB * F);
			if (Dd < BestD) { BestD = Dd; Best = i; }
		}
	}
	if (Camera.bFreeView) Camera.ToggleFreeView();
	Flyover.Stop(false);
	Replay.Stop();
	if (Best != HoleIndex || Phase != EPhase::Ready)
	{
		bQuietStart = true;
		StartHole(Best);
		bQuietStart = false;
	}
	PracticeSpot = OnGround(X, Z);
	bPickingSpot = false;
	UE_LOG(LogOTGPractice, Display, TEXT("Practice: the ball dropped at %.1f, %.1f on hole %d (%s, %.0f m from the pin)"), X, Z, Hole().Number, *SurfaceDisplay(S), Dist(*PracticeSpot, Pin()));
	PracticeAgain();
	HudView.Toast(FString::Printf(TEXT("Hole %d: %s to the pin from the %s"), Hole().Number, *Len(Dist(*PracticeSpot, Pin())), *SurfaceDisplay(Lie).ToLower()), 3.f);
}

// (testing) a drop that far (0..1) along the line from this hole's tee through its aim points to the pin
void AOTGRound::PracticeDropAlong(double Frac)
{
	if (!bPractice || !Data) return;
	TArray<FVector2D> Line;
	const otg::V3 T = TeeOf(Hole(), TeeName), G = Pin();
	Line.Add(FVector2D(T.x, T.z));
	for (const FVector& A : Hole().Aims) Line.Add(FVector2D(A.X, A.Z));
	Line.Add(FVector2D(G.x, G.z));
	double Total = 0;
	for (int32 k = 0; k + 1 < Line.Num(); k++) Total += FVector2D::Distance(Line[k], Line[k + 1]);
	double Want = FMath::Clamp(Frac, 0.0, 1.0) * Total;
	for (int32 k = 0; k + 1 < Line.Num(); k++)
	{
		const double L = FVector2D::Distance(Line[k], Line[k + 1]);
		if (Want <= L || k + 2 == Line.Num())
		{
			const FVector2D P = Line[k] + (Line[k + 1] - Line[k]) * (L > 0 ? FMath::Min(1.0, Want / L) : 0.0);
			PracticeDropAt(P.X, P.Y);
			return;
		}
		Want -= L;
	}
}

void AOTGRound::PracticeToTee()
{
	if (!bPractice) return;
	PracticeSpot.Reset();
	bPickingSpot = false;
	if (Camera.bFreeView) Camera.ToggleFreeView();
	Flyover.Stop(false);
	PracticeAgain();
}

void AOTGRound::PracticeAgain()
{
	if (!bPractice || !Data) return;
	if (Penalty.bOn) { Penalty.bOn = false; if (Hud) Hud->HideChoice(); }
	const FOTGSide& Sd = Turns.Game->Sides[Turns.SideIdx];
	const FString OwnTee = Sd.Members.Num() == 1 ? Turns.Game->Players[Sd.Members[0]].Tee : FString();
	Ball = PrevBall = PracticeSpot ? *PracticeSpot : TeeOf(Hole(), OwnTee.IsEmpty() ? TeeName : OwnTee);
	Lie = PracticeSpot ? Course.SurfaceAt(Ball.x, Ball.z) : otg::Surface::Tee;
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	Strokes = 0;
	Undo.Reset();
	bHasRes = false;
	Phase = EPhase::Ready;
	PlaceBall(Ball);
	if (const auto* D = DrillShot()) Lie = otg::Surface(D->Lie);
	Turns.SaveSide();
	ResetAim(PracticeSpot.IsSet());
	if (const auto* D = DrillShot())
	{
		Heading = D->Heading;
		if (!D->Club.IsEmpty()) SetClub(D->Club);
		bClubPicked = true;
		ShowAim();
	}
	Camera.OverviewLeft = 0;
	if (!Camera.bFreeView) Camera.AddressView(true);
	HudView.UpdateHudInfo();
	UpdatePracticeBar();
	TellLaunchMonitor(true);
	if (PendingShot)
	{
		const FOTGShot Sh = *PendingShot;
		PendingShot.Reset();
		OnShot(Sh);
	}
}

const FOTGHistoryShot* AOTGRound::DrillShot() const
{
	if (!Setup_.DrillRound || !Setup_.DrillShots.IsValidIndex(DrillIndex)) return nullptr;
	const auto& Rec = *Setup_.DrillRound;
	const int32 Id = Setup_.DrillShots[DrillIndex];
	return Rec.Shots.IsValidIndex(Id) && Rec.Holes.IsValidIndex(Rec.Shots[Id].Hole) ? &Rec.Shots[Id] : nullptr;
}

void AOTGRound::LoadDrill(int32 Index)
{
	const auto& Rec = *Setup_.DrillRound;
	if (Camera.bFreeView) Camera.ToggleFreeView();
	for (DrillIndex = Index; DrillIndex < Setup_.DrillShots.Num(); ++DrillIndex)
	{
		const auto* D = DrillShot();
		if (!D) continue;
		const auto& H = Rec.Holes[D->Hole];
		const int32 I = Data->Holes.IndexOfByPredicate([&](const FOTGHole& X) { return X.Number == H.Number; });
		if (I < 0 || !Playable(Course.SurfaceAt(D->Start.X, D->Start.Z)) ||
			!FMath::IsFinite(Course.HeightAt(H.Pin.X, H.Pin.Z)) ||
			FVector2D::Distance(FVector2D(H.Pin.X, H.Pin.Z), FVector2D(Data->Holes[I].GreenCenter.X, Data->Holes[I].GreenCenter.Z)) > 80) continue;

		Weather = FOTGWeather::Preset(Rec.WeatherKey);
		Weather.bLive = Weather.bRelative = false;
		Weather.WindMph = Weather.GustMph = D->bConditions ? D->WindMps / 0.44704 : Rec.WindMph;
		Weather.TempC = D->bConditions ? D->TempC : Rec.TempC;
		if (D->bConditions)
		{
			Weather.WindFromMet = D->WindFrom;
			Weather.Humidity = D->Humidity; Weather.PressureHpa = D->Pressure;
			Weather.RainMm = D->Rain; Weather.RecordedWet = D->Wet;
			Weather.Cloud = D->Cloud; Weather.Fog = D->Fog;
		}
		DrillTries = DrillWins = 0;
		DrillResult = D->Penalty ? TEXT("Original penalty - keep it in play") :
			D->End == EOTGShotEnd::Holed ? FString(TEXT("Match the original hole-out")) :
			FString::Printf(TEXT("Original left %s  /  Improve the distance and lie"), *Len(D->ToPin));
		bQuietStart = true;
		StartHole(I);
		bQuietStart = false;
		RainFx.Wet = -1.f;
		WeatherChanged();
		PracticeSpot = OnGround(D->Start.X, D->Start.Z);
		PracticeAgain();
		CaddieTalk.ShotReady();
		return;
	}
	UE_LOG(LogOTGPractice, Display, TEXT("Drill complete: %d attempts"), DrillTotal);
	DrillIndex = -1;
	Setup_.DrillRound.Reset();
	Setup_.DrillShots.Reset();
	Weather.RecordedWet.Reset();
	StartHole(Data->Holes.IsValidIndex(HoleIndex) ? HoleIndex : 0);
	HudView.Banner(DrillTotal ? FString::Printf(TEXT("Goal reached on %d of %d attempts"), DrillBetter, DrillTotal) : FString(TEXT("No attempts recorded")),
		DrillTotal ? TEXT("Free practice") : TEXT("Free practice  /  Unavailable positions skipped"), 6.f);
}

void AOTGRound::ScoreDrill()
{
	const auto& D = *DrillShot();
	const auto At = Course.SurfaceAt(Res.rest.x, Res.rest.z);
	const bool Holed = Res.result == "holed";
	const bool Pen = !Holed && (Res.result != "rest" || !Playable(At));
	const double Left = Holed ? 0 : Dist(Res.rest, Pin());
	// Expected strokes remaining accounts for a bunker versus the green at the same distance.
	const bool Better = !Pen && (Holed || (D.End != EOTGShotEnd::Holed &&
		(D.Penalty || otg::history::Expected(uint8(At), Left) < otg::history::Expected(D.Ended, D.ToPin))));
	++DrillTries; ++DrillTotal;
	UE_LOG(LogOTGPractice, Display, TEXT("Drill %d attempt %d: %.1f m left, wind %.2f at %.1f, improved %d"),
		DrillIndex+1, DrillTries, Left, LastOpts.windMps, LastOpts.windFromDeg, int32(Better));
	if (Better) { ++DrillWins; ++DrillBetter; }
	DrillResult = Pen ? FString(TEXT("Penalty")) : Holed ? FString(TEXT("Holed")) :
		FString::Printf(TEXT("%s left on %s"), *Len(Left), *SurfaceDisplay(At));
	DrillResult += D.Penalty ? TEXT("  /  Original penalty") : FString::Printf(TEXT("  /  Original left %s"), *Len(D.ToPin));
	HudView.ShowShotData(true);
	HudView.Banner(Better ? TEXT("Goal reached") : TEXT("Attempt complete"), DrillResult, 2.2f);
	Phase = EPhase::Between;
	PhaseTimer = 2.4;
	bPracticeReset = true;
	TellLaunchMonitor(false);
	UpdatePracticeBar();
}
