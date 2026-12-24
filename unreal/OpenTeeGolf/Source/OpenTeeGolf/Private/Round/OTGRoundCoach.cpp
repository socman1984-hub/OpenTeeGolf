// The swing coach on the driving range (FOTGRoundCoach, OTGRoundParts.h): the shots kept, the coach's
// bar, its part of the range panel (SOTGCoach.h), drills, the skills test, the swing on camera, and
// what Claude is told when it's asked (OTGRoundCaddieTalk.cpp sends it, as the coach, on the range).

#include "Round/OTGRound.h"
#include "Round/OTGCoach.h"
#include "App/OTGKeys.h"
#include "UI/OTGUi.h"
#include "UI/Hud/SOTGCoach.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Dom/JsonObject.h"
#include "IImageWrapperModule.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGCoach, Log, All);

#include "Round/OTGRoundShared.h"

using namespace otg::ui;
using namespace otg::coach;

namespace
{
	const TCHAR* Ini = TEXT("OpenTeeGolf");
	FString ModeKey(FOTGRoundCoach::EMode M) { return M == FOTGRoundCoach::EMode::Coach ? TEXT("coach") : M == FOTGRoundCoach::EMode::Drill ? TEXT("drill") : M == FOTGRoundCoach::EMode::Test ? TEXT("test") : TEXT("off"); }
	FOTGRoundCoach::EMode ModeOf(const FString& S) { return S == TEXT("off") ? FOTGRoundCoach::EMode::Off : S == TEXT("drill") ? FOTGRoundCoach::EMode::Drill : S == TEXT("test") ? FOTGRoundCoach::EMode::Test : FOTGRoundCoach::EMode::Coach; }
	FString FeedKey(FOTGRoundCoach::EFeedback F) { return F == FOTGRoundCoach::EFeedback::Every ? TEXT("every") : F == FOTGRoundCoach::EFeedback::EndOfSet ? TEXT("end") : TEXT("fading"); }
	FOTGRoundCoach::EFeedback FeedOf(const FString& S) { return S == TEXT("every") ? FOTGRoundCoach::EFeedback::Every : S == TEXT("end") ? FOTGRoundCoach::EFeedback::EndOfSet : FOTGRoundCoach::EFeedback::Fading; }
	FString GetPref(const TCHAR* Name, const TCHAR* Default) { FString S; return GConfig && GConfig->GetString(Ini, Name, S, GGameUserSettingsIni) ? S : FString(Default); }
	void SetPref(const TCHAR* Name, const FString& V) { if (GConfig) { GConfig->SetString(Ini, Name, *V, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); } }
	bool IsDriverish(const FString& C) { return C == TEXT("DR") || C == TEXT("MD") || C.StartsWith(TEXT("W")); }
	bool IsWedge(const FString& C) { return C == TEXT("PW") || C == TEXT("AW") || C == TEXT("GW") || C == TEXT("SW") || C == TEXT("LW"); }
	FString Signed1(double V) { return FString::Printf(TEXT("%.1f"), V); }

	// A clip's pictures, how much each changes from the one before (0-1): each brought down to 64 x 48
	// grey first (the camera's noise averaged away)
	TArray<double> MotionOf(const FOTGSwingClip& C)
	{
		TArray<double> M;
		TArray<uint8> Prev;
		for (const TArray<uint8>& J : C.Jpegs)
		{
			TArray64<uint8> Px;
			int32 W = 0, H = 0;
			if (!UOTGLaunchMonitorSubsystem::DecodePicture(J, Px, W, H)) { M.Add(M.Num() ? M.Last() : 0); continue; }
			constexpr int32 GW = 64, GH = 48;
			TArray<uint8> Grey;
			Grey.SetNumUninitialized(GW * GH);
			for (int32 y = 0; y < GH; y++)
				for (int32 x = 0; x < GW; x++)
				{
					// (a little box of pixels averaged for each)
					int32 Sum = 0, N = 0;
					for (int32 dy = 0; dy < 2; dy++)
						for (int32 dx = 0; dx < 2; dx++)
						{
							const int32 Sx = FMath::Min(W - 1, (x * 2 + dx) * W / (GW * 2)), Sy = FMath::Min(H - 1, (y * 2 + dy) * H / (GH * 2));
							const uint8* P = &Px[(int64(Sy) * W + Sx) * 4];
							Sum += (P[0] + P[1] * 2 + P[2]) / 4;
							N++;
						}
					Grey[y * GW + x] = uint8(Sum / N);
				}
			double D = 0;
			if (Prev.Num() == Grey.Num()) { for (int32 i = 0; i < Grey.Num(); i++) D += FMath::Abs(int32(Grey[i]) - int32(Prev[i])); D /= Grey.Num() * 255.0; }
			M.Add(D);
			Prev = MoveTemp(Grey);
		}
		return M;
	}
}

// ------------------------------------------------------------------ the player

FString FOTGRoundCoach::Key() const
{
	const AOTGRound* R = Round;
	if (!R || !R->Turns.Game || !R->Turns.Game->Sides.IsValidIndex(R->Turns.SideIdx)) return TEXT("name:Player");
	const FOTGGame& G = *R->Turns.Game;
	const int32 Pi = G.Hitter(G.Sides[R->Turns.SideIdx]);
	if (!G.Players.IsValidIndex(Pi)) return TEXT("name:Player");
	return G.Players[Pi].Id.IsEmpty() ? TEXT("name:") + G.Players[Pi].Name : G.Players[Pi].Id;   // (FOTGHistoryPlayer::Key)
}

bool FOTGRoundCoach::Lefty() const
{
	const AOTGRound* R = Round;
	if (!R || !R->Turns.Game || !R->Turns.Game->Sides.IsValidIndex(R->Turns.SideIdx)) return false;
	const FOTGGame& G = *R->Turns.Game;
	const int32 Pi = G.Hitter(G.Sides[R->Turns.SideIdx]);
	return G.Players.IsValidIndex(Pi) && G.Players[Pi].bLeftHanded;
}

void FOTGRoundCoach::Load()
{
	if (bLoaded) return;
	bLoaded = true;
	const FString K = Key();
	FString Name = K.StartsWith(TEXT("name:")) ? K.Mid(5) : K;
	const double T0 = FPlatformTime::Seconds();
	Progress = FProgress::Load(K, Name);
	Course = OnCourse(K);
	Bag = otg::caddie::BuildBag(K, nullptr, FString(), Round ? Round->Bag() : TArray<FString>());
	UE_LOG(LogOTGCoach, Display, TEXT("Coach for %s: %d sessions, %d drills, %d tests kept; %d rounds on the course read; bag from %d shots (%.0f ms)"),
		*K, Progress.Sessions.Num(), Progress.DrillsDone.Num(), Progress.Tests.Num(), Course.Rounds, Bag.Shots, (FPlatformTime::Seconds() - T0) * 1000);
}

void FOTGRoundCoach::Start()
{
	Mode = ModeOf(GetPref(TEXT("CoachMode"), TEXT("coach")));
	Feedback = FeedOf(GetPref(TEXT("CoachFeedback"), TEXT("fading")));
	DrillId = GetPref(TEXT("CoachDrill"), TEXT(""));
	if (!FindDrill(DrillId)) DrillId.Reset();
	// (a test isn't picked up halfway: it starts again when chosen)
	if (Mode == EMode::Test) Mode = EMode::Coach;
	Load();
	UpdateBar();
	// (testing, -range -coachtest: seven 7 iron shots with club data - a slice, face open to an
	// out-to-in path - the coach read (Saved/Screenshots/coach_read), a made-up swing clip read for its
	// tempo, a drill set started (coach_drill), the numbers held back (coach_hidden), the skills test's
	// first balls (coach_test), then closed)
	static bool bTesting = false;
	if (!bTesting && FParse::Param(FCommandLine::Get(), TEXT("coachtest")))
	{
		bTesting = true;
		TWeakObjectPtr<AOTGRound> Weak(Round);
		TSharedRef<double> Next = MakeShared<double>(FPlatformTime::Seconds() + 20);
		TSharedRef<int32> Step = MakeShared<int32>(0), Hit = MakeShared<int32>(0);
		const double GiveUp = FPlatformTime::Seconds() + 600;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Next, Step, Hit, GiveUp](float) {
			AOTGRound* X = Weak.Get();
			if (!X) return false;
			const double Now = FPlatformTime::Seconds();
			if (Now > GiveUp) { FPlatformMisc::RequestExit(false, TEXT("coachtest")); return false; }
			if (Now < *Next) return true;
			*Next = Now + 0.5;
			FOTGRoundCoach& C = X->Coach;
			auto Shot = [X](const TCHAR* Name) { if (GEngine) GEngine->Exec(X->GetWorld(), *FString::Printf(TEXT("OTG.Shot %s"), Name)); };
			// (a 7 iron sliced: the face open, the path out-to-in, a little off the heel now and then)
			auto Swing = [X, Hit]() {
				const int32 i = (*Hit)++;
				FOTGShot S;
				S.Source = TEXT("mevo");
				S.ShotNumber = 9000 + i;
				const double Face = 1.5 + 0.9 * FMath::Sin(i * 1.7), Path = -4.2 + 0.8 * FMath::Cos(i * 2.3);
				S.SpeedMph = 111 - (i % 3 == 2 ? 7 : 0);
				S.VLA = 17.5;
				S.HLA = 0.75 * Face + 0.25 * Path;
				S.TotalSpin = 6900;
				S.SpinAxis = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Face - Path)) / FMath::Tan(FMath::DegreesToRadians(27.0))));
				S.BackSpin = S.TotalSpin * FMath::Cos(FMath::DegreesToRadians(S.SpinAxis));
				S.SideSpin = S.TotalSpin * FMath::Sin(FMath::DegreesToRadians(S.SpinAxis));
				S.Club.bValid = true;
				S.Club.SpeedMph = 85; S.Club.AngleOfAttack = -3.5; S.Club.FaceToTarget = Face; S.Club.Path = Path; S.Club.Loft = 23.5; S.Club.SmashFactor = S.SpeedMph / 85;
				S.At = FDateTime::Now();
				X->OnShot(S);
			};
			const bool bReady = X->Phase == AOTGRound::EPhase::Ready;
			switch (*Step)
			{
			case 0:
				if (!bReady) return true;
				X->SetClub(TEXT("I7"));
				C.SetMode(EMode::Coach);
				*Step = 1;
				return true;
			case 1:
				if (bReady) { if (*Hit < 7) Swing(); else { if (GEngine) GEngine->Exec(X->GetWorld(), TEXT("OTG.LM.TestSwingClip")); *Step = 2; *Next = Now + 3; } }
				return true;
			case 2:
				C.Heard(TEXT("(coach test: Claude's answer shows here)"));
				*Step = 20; *Next = Now + 1;
				return true;
			case 20:
				Shot(TEXT("coach_read"));
				*Step = 21; *Next = Now + 1.5;
				return true;
			case 21:
				C.SetMode(EMode::Drill);
				*Step = 3; *Next = Now + 2;
				return true;
			case 3:
				if (bReady) { if (C.Marks.Num() < 3) Swing(); else { *Step = 4; *Next = Now + 2; } }
				return true;
			case 4:
				Shot(TEXT("coach_drill"));
				*Step = 40; *Next = Now + 1.5;
				return true;
			case 40:
				C.Feedback = EFeedback::EndOfSet;
				C.Refresh();
				*Step = 5; *Next = Now + 1.5;
				return true;
			case 5:
				Shot(TEXT("coach_hidden"));
				*Step = 50; *Next = Now + 1.5;
				return true;
			case 50:
				C.Feedback = EFeedback::Fading;
				C.SetMode(EMode::Test);
				*Step = 6; *Next = Now + 2;
				return true;
			case 6:
				if (bReady) { if (C.TestPts.Num() < 2) { X->SetClub(C.TestClubs.IsValidIndex(C.TestPts.Num()) ? C.TestClubs[C.TestPts.Num()] : FString(TEXT("I7"))); Swing(); } else { *Step = 7; *Next = Now + 2; } }
				return true;
			case 7:
				Shot(TEXT("coach_test"));
				UE_LOG(LogOTGCoach, Display, TEXT("Coach test: done, closing"));
				*Step = 8; *Next = Now + 3;
				return true;
			default:
				FPlatformMisc::RequestExit(false, TEXT("coachtest"));
				return false;
			}
		}));
	}
}

void FOTGRoundCoach::Stop()
{
	if (bLoaded && Progress.Sessions.Num()) Progress.Save();
}

TArray<FSwing> FOTGRoundCoach::ClubSwings(const FString& Club) const
{
	TArray<FSwing> Real, All;
	for (const FSwing& S : Swings)
		if (S.Club == Club) { All.Add(S); if (!S.bTest) Real.Add(S); }
	return Real.Num() ? Real : All;   // (test shots only for a player who's hit none)
}

double FOTGRoundCoach::BestMph(const FString& Club) const
{
	double B = 0;
	for (const FSwing& S : ClubSwings(Club)) B = FMath::Max(B, S.Mph);
	if (const otg::caddie::FClub* C = Bag.Find(Club)) if (C->Shots > 0) B = FMath::Max(B, C->Mph * 1.02);
	return B;
}

double FOTGRoundCoach::StockYd(const FString& Club) const
{
	if (const otg::caddie::FClub* C = Bag.Find(Club)) if (C->CarryM > 0) return C->CarryM * M_TO_YD;
	return otg::history::ClubCarryYd(Club);
}

// The launch monitor, when it's known not to measure something (null otherwise)
static const UOTGLaunchMonitorSubsystem* Without(const AOTGRound* R, EOTGLMMeasure What)
{
	const UGameInstance* GI = R ? R->GetGameInstance() : nullptr;
	const UOTGLaunchMonitorSubsystem* L = GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
	return L && L->Measures(What) == EOTGLMAbility::No ? L : nullptr;
}

FString FOTGRoundCoach::DefaultDrill() const
{
	const FString Club = Round->Club;
	const FReport Rep = Analyse(ClubSwings(Club));
	if (const FFault* P = Rep.Priority())
		for (const FString& Id : P->Drills)
			if (const FDrill* D = FindDrill(Id)) if (ClubFits(*D, Club) && !(D->Metric == EMetric::Aoa && Without(Round, EOTGLMMeasure::AttackAngle))) return Id;
	return TEXT("gate_start");
}

// ------------------------------------------------------------------ a shot

void FOTGRoundCoach::OnShot()
{
	AOTGRound* R = Round;
	if (!R || !R->bRange || R->RangeMode.Game) return;
	Load();
	const FOTGShot& L = R->LastShot;
	FSwing S;
	S.Club = R->Club;
	S.Mph = L.SpeedMph; S.Vla = L.VLA; S.Hla = L.HLA; S.BackSpin = L.BackSpin; S.SideSpin = L.SideSpin; S.TotalSpin = L.TotalSpin; S.Axis = L.SpinAxis;
	if (L.Club.bValid)
	{
		S.ClubMph = L.Club.SpeedMph; S.Aoa = L.Club.AngleOfAttack; S.Face = L.Club.FaceToTarget; S.Path = L.Club.Path; S.Loft = L.Club.Loft; S.Smash = L.Club.SmashFactor;
	}
	S.CarryYd = R->Res.carry * M_TO_YD;
	S.TotalYd = R->Res.total * M_TO_YD;
	S.OfflineYd = R->Res.offline * M_TO_YD;
	S.Source = L.Source;
	S.bLefty = Lefty();
	S.bTest = L.Source == TEXT("test");
	Swings.Add(S);
	const FRead Rd = Read(S);
	UE_LOG(LogOTGCoach, Display, TEXT("Coach read, %s: %s - face %.1f, path %.1f, face to path %.1f (%s), start %.1f, axis %.1f, smash %s, attack %s"),
		*S.Club, *Rd.Shape, Rd.Face, Rd.Path, Rd.FaceToPath, Rd.bMeasured ? TEXT("measured") : TEXT("from the ball"), Rd.Start, Rd.Curve,
		FMath::IsFinite(Rd.Smash) ? *FString::Printf(TEXT("%.2f"), Rd.Smash) : TEXT("-"), FMath::IsFinite(Rd.Aoa) ? *FString::Printf(TEXT("%.1f"), Rd.Aoa) : TEXT("-"));
	if (Mode == EMode::Drill) DrillShot(S);
	if (Mode == EMode::Test) TestShot(S);
	if (!S.bTest)
	{
		Progress.Note(Analyse(ClubSwings(S.Club)));
		Progress.Save();
	}
	ReadClip();
}

void FOTGRoundCoach::DrillShot(const FSwing& S)
{
	if (DrillId.IsEmpty()) DrillId = DefaultDrill();
	const FDrill* D = FindDrill(DrillId);
	if (!D) return;
	if (!ClubFits(*D, S.Club))
	{
		DrillNote = D->Clubs == TEXT("DR") ? TEXT("This drill is for the driver: change club.") : TEXT("This drill is for the irons and wedges: change club.");
		return;
	}
	if (Marks.Num() >= SetSize) Marks.Reset();
	FDrillDone& Done = Progress.DrillsDone.FindOrAdd(DrillId);
	bool bIn = false;
	double V = 0;
	const bool bGraded = Grade(*D, Done.Level, S, Read(S), BestMph(S.Club), bIn, V);
	Marks.Add(bGraded ? (bIn ? 1 : 0) : -1);
	DrillNote = bGraded ? FString() : TEXT("That shot couldn't be graded: this drill needs club data from the launch monitor.");
	if (Marks.Num() < SetSize) return;
	int32 In = 0;
	for (int8 M : Marks) if (M == 1) In++;
	Done.Sets++;
	Done.BestSet = FMath::Max(Done.BestSet, In);
	Done.Last = FDateTime::Now();
	if (In >= LevelUpAt && Done.Level < Levels - 1)
	{
		Done.Level++;
		DrillNote = FString::Printf(TEXT("%d of 10 in: up to level %d - the window's tighter now."), In, Done.Level + 1);
	}
	else if (In >= LevelUpAt) DrillNote = FString::Printf(TEXT("%d of 10 at the top level. See if it holds with mixed clubs: take the skills test."), In);
	else DrillNote = FString::Printf(TEXT("%d of 10 in. Same level again: 7 moves you up."), In);
	Progress.Save();
	Round->HudView.Toast(TEXT("Set done: ") + DrillNote, 5.f);
	UE_LOG(LogOTGCoach, Display, TEXT("Drill %s set: %d of 10 (level now %d)"), *DrillId, In, Done.Level + 1);
}

void FOTGRoundCoach::TestShot(const FSwing& S)
{
	if (TestPts.Num() >= TestBalls) return;
	const FString Want = TestClubs.IsValidIndex(TestPts.Num()) ? TestClubs[TestPts.Num()] : S.Club;
	FString Why;
	const int32 P = TestPoints(S, Read(S), BestMph(S.Club), StockYd(S.Club), &Why);
	TestPts.Add(S.Club == Want ? P : FMath::Max(0, P - 2));   // (the wrong club: two points off)
	TestLine = FString::Printf(TEXT("Last ball, %s: %d/10  (%s)%s"), *otg::history::ClubName(S.Club), TestPts.Last(), *Why, S.Club == Want ? TEXT("") : TEXT(" - not the club asked for"));
	if (TestPts.Num() < TestBalls) { NextTestBall(); return; }
	int32 Sum = 0;
	for (int32 X : TestPts) Sum += X;
	const int32 Score = FMath::RoundToInt(Sum * 100.0 / (TestBalls * 10));
	const int32 Before = Progress.Tests.Num() ? Progress.Tests.Last().Score : -1;
	FTest T;
	T.At = FDateTime::Now();
	T.Score = Score;
	T.Points = TestPts;
	Progress.Tests.Add(T);
	Progress.Save();
	TestLine = Before >= 0 ? FString::Printf(TEXT("Test done: %d out of 100 (last time %d: %s)"), Score, Before, Score > Before ? TEXT("better") : Score == Before ? TEXT("the same") : TEXT("down this time"))
		: FString::Printf(TEXT("Test done: %d out of 100. Take it again after some drill sets to see the change."), Score);
	Round->HudView.Toast(TestLine, 6.f);
	UE_LOG(LogOTGCoach, Display, TEXT("Skills test: %d"), Score);
}

// The test's next ball: its club, and the aim at the range's target nearest the player's carry with it
void FOTGRoundCoach::NextTestBall()
{
	AOTGRound* R = Round;
	const int32 i = TestPts.Num();
	if (!TestClubs.IsValidIndex(i)) return;
	const FString C = TestClubs[i];
	R->SetClub(C);
	const double Stock = StockYd(C);
	const otg::range::FTarget* Near = nullptr;
	for (const otg::range::FTarget& T : otg::range::Targets())
		if (!Near || FMath::Abs(T.Yards - Stock) < FMath::Abs(Near->Yards - Stock)) Near = &T;
	if (Near)
	{
		// (from the mat: after a test ball is read, R->Ball is still where that ball came down)
		const otg::V3 Mat = R->TeeOf(R->Hole(), R->TeeName);
		R->Heading = HeadingTo(Mat, Near->X, Near->Z);
		R->AimDist = FMath::Min(Stock / M_TO_YD, FMath::Sqrt(FMath::Square(Near->X - Mat.x) + FMath::Square(Near->Z - Mat.z)) + 40);
		R->ShowAim();
	}
	R->TellLaunchMonitor(R->Phase == AOTGRound::EPhase::Ready);
	R->HudView.Toast(FString::Printf(TEXT("Ball %d of %d: %s%s"), i + 1, TestBalls, *otg::history::ClubName(C),
		Near ? *FString::Printf(TEXT(" at the %d"), Near->Yards) : TEXT("")), 3.f);
}

// ------------------------------------------------------------------ the bar, the modes

void FOTGRoundCoach::SetMode(EMode M)
{
	Mode = M;
	SetPref(TEXT("CoachMode"), ModeKey(M));
	if (M == EMode::Drill)
	{
		if (DrillId.IsEmpty()) DrillId = DefaultDrill();
		Marks.Reset();
		DrillNote.Reset();
	}
	if (M == EMode::Test)
	{
		// twelve balls: six clubs through the bag, each twice, shuffled - never the same club twice running
		TArray<FString> Pool;
		const TArray<FString> Codes = Round->Bag();
		TArray<FString> Have;
		for (const otg::caddie::FClub& C : Bag.Clubs) if (C.Shots > 0) Have.Add(C.Code);
		const TArray<FString>& From = Have.Num() >= 4 ? Have : Codes;
		TArray<FString> Usable;
		for (const FString& C : From) if (C != TEXT("PT")) Usable.Add(C);
		for (int32 k = 0; k < 6 && Usable.Num(); k++) Pool.AddUnique(Usable[FMath::RoundToInt(double(k) * (Usable.Num() - 1) / 5.0)]);
		TestClubs.Reset();
		while (TestClubs.Num() < TestBalls && Pool.Num())
		{
			TArray<FString> Round2 = Pool;
			for (int32 k = Round2.Num() - 1; k > 0; k--) Round2.Swap(k, FMath::RandRange(0, k));
			if (TestClubs.Num() && Round2[0] == TestClubs.Last() && Round2.Num() > 1) Round2.Swap(0, 1);
			TestClubs.Append(Round2);
		}
		TestClubs.SetNum(FMath::Min(TestClubs.Num(), TestBalls));
		TestPts.Reset();
		TestLine = TEXT("Each ball: the club and target are set for you. Points for the start line, the curve, the strike and the carry against your usual.");
		NextTestBall();
	}
	UpdateBar();
	Refresh();
}

void FOTGRoundCoach::SetDrill(const FString& Id)
{
	if (!FindDrill(Id)) return;
	DrillId = Id;
	SetPref(TEXT("CoachDrill"), Id);
	Marks.Reset();
	DrillNote.Reset();
	UpdateBar();
	Refresh();
}

void FOTGRoundCoach::UpdateBar()
{
	AOTGRound* R = Round;
	if (!R || !R->Hud || !R->bRange || R->RangeMode.Game) return;
	TWeakObjectPtr<AOTGRound> Self(R);
	auto Do = [Self](TFunction<void(FOTGRoundCoach&)> F) { return [Self, F]() { if (Self.IsValid()) F(Self->Coach); }; };
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(TEXT("COACH"), 14, Gold, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
		[
			SNew(SBox).WidthOverride(150)
			[
				Dropdown(TArray<FString>{ TEXT("off"), TEXT("coach"), TEXT("drill"), TEXT("test") }, ModeKey(Mode),
					[](const FString& V) { return V == TEXT("off") ? FString(TEXT("Coach off")) : V == TEXT("drill") ? FString(TEXT("Drill")) : V == TEXT("test") ? FString(TEXT("Skills test")) : FString(TEXT("Coach")); },
					[Self](const FString& V) { if (Self.IsValid()) Self->Coach.SetMode(ModeOf(V)); }, 14)
			]
		];
	if (Mode == EMode::Drill)
	{
		TArray<FString> Ids;
		for (const FDrill& D : Drills()) Ids.Add(D.Id);
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
		[
			SNew(SBox).WidthOverride(230)
			[
				Dropdown(Ids, DrillId, [](const FString& V) {
					const FDrill* D = FindDrill(V);
					if (!D) return V;
					return D->Clubs == TEXT("DR") ? D->Name + TEXT(" (driver)") : D->Clubs == TEXT("irons") ? D->Name + TEXT(" (irons)") : D->Name;
				}, [Self](const FString& V) { if (Self.IsValid()) Self->Coach.SetDrill(V); }, 14)
			]
		];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
		[
			SNew(SBox).WidthOverride(200)
			[
				Dropdown(TArray<FString>{ TEXT("every"), TEXT("fading"), TEXT("end") }, FeedKey(Feedback),
					[](const FString& V) { return V == TEXT("every") ? FString(TEXT("Numbers every shot")) : V == TEXT("end") ? FString(TEXT("Numbers after the set")) : FString(TEXT("Numbers fading")); },
					[Self](const FString& V) { if (Self.IsValid()) { Self->Coach.Feedback = FeedOf(V); SetPref(TEXT("CoachFeedback"), V); Self->Coach.Refresh(); } }, 14)
			]
		];
	}
	if (Mode == EMode::Test)
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Button(TEXT("Start again"), Do([](FOTGRoundCoach& C) { C.SetMode(EMode::Test); }), 14)];
	if (Mode != EMode::Off)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[Button(TEXT("Ask the coach"), Do([](FOTGRoundCoach& C) { C.Explain(); }), 14)];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Look at my swing"), Do([](FOTGRoundCoach& C) { C.LookAtSwing(); }), 14)];
	}
	const FString Talk = otg::keys::Get(TEXT("caddie_talk")).Num() ? FString::Printf(TEXT("  Hold %s to talk to the coach."), *otg::keys::Names(TEXT("caddie_talk"))) : FString();
	const FString Hint = Mode == EMode::Off ? TEXT("Turn the coach on to have each swing read: face, path, strike - and the one thing to work on.")
		: Mode == EMode::Drill ? TEXT("Ten balls a set; seven in the window moves the level up.") + Talk
		: Mode == EMode::Test ? TEXT("Twelve balls, a different club and target each: scored out of 100 and kept.") + Talk
		: TEXT("Hit five or more with a club for the coach to read it.") + Talk
			+ (Without(R, EOTGLMMeasure::FaceAndPath) ? TEXT("\nYour launch monitor doesn't measure face and path: they're worked out from the ball's start and curve.") : TEXT(""));
	const TSharedRef<SWidget> Bar = otg::ui::Box(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Row]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Text(Hint, 13, Soft)],
		FMargin(14, 8), Solid);
	R->Hud->SetPracticeBar(Bar);
}

// ------------------------------------------------------------------ its part of the range panel

void FOTGRoundCoach::Refresh()
{
	if (Round && Round->bRange) Round->RangeMode.UpdateRange();
}

bool FOTGRoundCoach::HideNumbers() const
{
	if (Mode != EMode::Drill || !Marks.Num() || Marks.Num() >= SetSize) return false;
	if (Feedback == EFeedback::Every) return false;
	if (Feedback == EFeedback::EndOfSet) return true;
	// (fading: every shot at level 1, every second at 2, every third at 3)
	const FDrillDone* Done = Progress.DrillsDone.Find(DrillId);
	const int32 Every = 1 + (Done ? Done->Level : 0);
	return Marks.Num() % Every != 0;
}

TSharedPtr<SWidget> FOTGRoundCoach::Panel()
{
	AOTGRound* R = Round;
	if (!On() || !R || R->RangeMode.Game) return nullptr;
	const FString Club = R->Club;
	const TArray<FSwing> Mine = ClubSwings(Club);
	const FReport Rep = Analyse(Mine);
	FOTGCoachView V;
	V.Mode = ModeKey(Mode);
	V.bLefty = Lefty();
	V.ClubName = otg::history::ClubName(Club);
	V.bHideNumbers = HideNumbers();
	V.StartLim = IsDriverish(Club) ? 2.5 : 2.0;
	V.CurveLim = IsDriverish(Club) ? 3.0 : IsWedge(Club) ? 2.0 : 2.5;
	if (Mine.Num())
	{
		const FRead L = Read(Mine.Last());
		V.bHasLast = true;
		V.bMeasured = L.bMeasured;
		V.Face = L.Face; V.Path = L.Path; V.FaceToPath = L.FaceToPath; V.Start = L.Start; V.Smash = L.Smash; V.Aoa = L.Aoa; V.Shape = L.Shape;
		for (int32 i = FMath::Max(0, Mine.Num() - 15); i < Mine.Num(); i++) { const FRead X = Read(Mine[i]); V.Dots.Add(FVector2D(X.Start, X.FaceToPath)); }
	}
	if (const FFault* P = Rep.Priority())
	{
		V.Headline = TEXT("Work on: ") + P->Title;
		V.Seen = P->Seen;
		V.Why = P->Why;
		V.Cue = P->Cue;
		const bool bSpread = P->Id.EndsWith(TEXT("_spread"));
		V.Measure = FString::Printf(TEXT("%s%s: yours %s, aim for %s  ·  costs about %.0f yd a shot"), *MetricName(P->Metric), bSpread ? TEXT(" spread") : TEXT(""),
			*(bSpread ? FString::Printf(TEXT("%.1f°"), P->Value) : MetricValue(P->Metric, P->Value, V.bLefty)),
			*(bSpread ? FString::Printf(TEXT("under %.1f°"), P->Hi) : P->Metric == EMetric::Smash ? FString::Printf(TEXT("%.2f or more"), P->Lo)
				: P->Metric == EMetric::SpeedPct ? FString(TEXT("96% or more")) : FString::Printf(TEXT("%s to %s"), *MetricValue(P->Metric, P->Lo, V.bLefty), *MetricValue(P->Metric, P->Hi, V.bLefty))),
			P->CostYd);
		if (Rep.Faults.Num() > 1 && Rep.Faults[1].bSure) V.Measure += TEXT("\nNext after that: ") + Rep.Faults[1].Title.ToLower();
	}
	else V.Headline = Rep.Line();
	if (Rep.Shots && !Rep.bClubData) V.Note = TEXT("No club data from the launch monitor: face and path are worked out from the ball's start and curve.");
	// (and before the first shot, from what it's known to measure)
	else if (const UOTGLaunchMonitorSubsystem* L = Rep.Shots ? nullptr : Without(R, EOTGLMMeasure::FaceAndPath))
		V.Note = FString::Printf(TEXT("Your %s doesn't measure face and path: the coach works them out from the ball's start and curve."), *L->GetInfo().Called());
	if (Mine.Num() && Mine.Last().bTest) V.Note = TEXT("These are test shots: hit real ones for a real read.");
	if (Mode == EMode::Drill)
	{
		if (DrillId.IsEmpty()) DrillId = DefaultDrill();
		if (const FDrill* D = FindDrill(DrillId))
		{
			const FDrillDone* Done = Progress.DrillsDone.Find(DrillId);
			V.Level = Done ? Done->Level : 0;
			V.SetsDone = Done ? Done->Sets : 0;
			V.BestSet = Done ? Done->BestSet : 0;
			V.DrillName = D->Name;
			V.DrillHow = D->Setup + TEXT(" ") + D->How;
			V.DrillWindow = Window(*D, V.Level, V.bLefty);
			V.Cue = D->Cue;
			V.Marks = Marks;
			V.DrillNote = DrillNote;
			if (const UOTGLaunchMonitorSubsystem* L = D->Metric == EMetric::Aoa ? Without(R, EOTGLMMeasure::AttackAngle) : nullptr)
				V.DrillNote = FString::Printf(TEXT("Your %s doesn't measure attack angle, so this drill can't be graded: pick another."), *L->GetInfo().Called());
			if (!ClubFits(*D, Club)) V.DrillNote = D->Clubs == TEXT("DR") ? TEXT("This drill is for the driver: change club.") : TEXT("This drill is for the irons and wedges: change club.");
		}
	}
	if (Mode == EMode::Test)
	{
		V.TestBall = TestPts.Num();
		V.TestOf = TestBalls;
		for (int32 X : TestPts) V.TestPoints += X;
		V.TestLine = TestLine;
		for (int32 i = FMath::Max(0, Progress.Tests.Num() - 6); i < Progress.Tests.Num(); i++) V.PastTests.Add(Progress.Tests[i].Score);
		if (TestClubs.IsValidIndex(TestPts.Num())) V.Headline = FString::Printf(TEXT("Ball %d: %s"), TestPts.Num() + 1, *otg::history::ClubName(TestClubs[TestPts.Num()]));
		V.Seen.Reset(); V.Why.Reset(); V.Cue.Reset(); V.Measure.Reset();
	}
	// the camera
	if (Look)
	{
		const FTempo& T = Look->Tempo;
		V.Tempo = T.bOk ? FString::Printf(TEXT("Tempo %.1f : 1  ·  backswing %.2f s, downswing %.2f s  (good players: about 3 : 1)"), T.Ratio, T.Back, T.Down) : TEXT("Tempo: ") + T.Why;
		V.Frames = Look->Brushes;
		if (Best && Best != Look && Best->Club == Club) V.BestFrames = Best->Brushes;
	}
	V.Answer = Answer_;
	// the trend: this club over the sessions kept
	{
		TArray<const FSession*> Past;
		for (const FSession& S : Progress.Sessions) if (S.Club == Club && S.Shots >= 5) Past.Add(&S);
		if (Past.Num() >= 2)
		{
			TArray<FString> Curve, Spread;
			for (int32 i = FMath::Max(0, Past.Num() - 5); i < Past.Num(); i++)
			{
				Curve.Add(FString::Printf(TEXT("%.1f"), FMath::Abs(Past[i]->FaceToPath)));
				Spread.Add(FString::Printf(TEXT("%.0f"), Past[i]->OfflineSd));
			}
			V.Trend = FString::Printf(TEXT("%s over your last %d sessions: curve (face to path) %s°;  spread %s yd"), *V.ClubName, Curve.Num(),
				*FString::Join(Curve, TEXT(" > ")), *FString::Join(Spread, TEXT(" > ")));
		}
	}
	V.OnCourse = Course.Line(V.bLefty);
	return otg::coachui::Make(V);
}

// ------------------------------------------------------------------ Claude: what it's told

TSharedRef<FJsonObject> FOTGRoundCoach::Situation()
{
	AOTGRound* R = Round;
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	if (!R) return J;
	const bool L = Lefty();
	const FString Club = R->Club;
	const TArray<FSwing> Mine = ClubSwings(Club);
	const FReport Rep = Analyse(Mine);
	J->SetStringField(TEXT("round"), FString::Printf(TEXT("coach-%u"), R->GetUniqueID()));
	J->SetStringField(TEXT("playing"), TEXT("the driving range, with the swing coach"));
	J->SetStringField(TEXT("hand"), L ? TEXT("left-handed") : TEXT("right-handed"));
	J->SetStringField(TEXT("clubInHand"), otg::history::ClubName(Club));
	J->SetStringField(TEXT("coachMode"), Mode == EMode::Drill ? TEXT("a drill") : Mode == EMode::Test ? TEXT("the skills test") : TEXT("reading every shot"));
	if (Mine.Num())
	{
		const FSwing& S = Mine.Last();
		const FRead Rd = Read(S);
		J->SetStringField(TEXT("launchMonitor"), S.Source);
		J->SetBoolField(TEXT("clubDataMeasured"), Rep.bClubData);
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("shape"), Rd.Shape);
		O->SetStringField(TEXT("startLine"), MetricValue(EMetric::Start, Rd.Start, L));
		O->SetStringField(TEXT("faceToTarget"), MetricValue(EMetric::Face, Rd.Face, L));
		O->SetStringField(TEXT("clubPath"), MetricValue(EMetric::Path, Rd.Path, L));
		O->SetStringField(TEXT("faceToPath"), MetricValue(EMetric::FaceToPath, Rd.FaceToPath, L));
		O->SetStringField(TEXT("faceAndPath"), Rd.bMeasured ? TEXT("measured by the launch monitor") : TEXT("worked out from the ball's start and curve"));
		if (FMath::IsFinite(Rd.Smash)) O->SetStringField(TEXT("smashFactor"), FString::Printf(TEXT("%.2f (the club's best about %.2f)"), Rd.Smash, Rd.SmashBest));
		if (FMath::IsFinite(Rd.Aoa)) O->SetStringField(TEXT("attackAngle"), MetricValue(EMetric::Aoa, Rd.Aoa, L));
		O->SetNumberField(TEXT("ballSpeedMph"), FMath::RoundToInt(S.Mph));
		O->SetNumberField(TEXT("launchDegrees"), FMath::RoundToDouble(S.Vla * 10) / 10);
		double Sp; Value(EMetric::Spin, S, Rd, 0, Sp);
		O->SetNumberField(TEXT("spinRpm"), FMath::RoundToInt(Sp));
		O->SetNumberField(TEXT("carryYards"), FMath::RoundToInt(S.CarryYd));
		O->SetStringField(TEXT("offline"), MetricValue(EMetric::Offline, (L ? -1 : 1) * S.OfflineYd, L));
		J->SetObjectField(TEXT("lastShot"), O);
	}
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("shots"), Rep.Shots);
		if (Rep.Shots)
		{
			O->SetStringField(TEXT("usualShape"), Rep.Shape);
			O->SetStringField(TEXT("averageStart"), MetricValue(EMetric::Start, Rep.Start, L) + FString::Printf(TEXT(", spread %.1f°"), Rep.StartSd));
			O->SetStringField(TEXT("averageFaceToPath"), MetricValue(EMetric::FaceToPath, Rep.FaceToPath, L) + FString::Printf(TEXT(", spread %.1f°"), Rep.FaceToPathSd));
			O->SetStringField(TEXT("averagePath"), MetricValue(EMetric::Path, Rep.Path, L));
			O->SetStringField(TEXT("averageFace"), MetricValue(EMetric::Face, Rep.Face, L));
			if (FMath::IsFinite(Rep.Smash)) O->SetStringField(TEXT("averageSmash"), FString::Printf(TEXT("%.2f"), Rep.Smash));
			if (FMath::IsFinite(Rep.Aoa)) O->SetStringField(TEXT("averageAttackAngle"), MetricValue(EMetric::Aoa, Rep.Aoa, L));
			O->SetStringField(TEXT("carry"), FString::Printf(TEXT("%.0f yards average, spread %.0f"), Rep.Carry, Rep.CarrySd));
			O->SetStringField(TEXT("offline"), FString::Printf(TEXT("%s average, spread %.0f yards"), *MetricValue(EMetric::Offline, Rep.Offline, L), Rep.OfflineSd));
		}
		J->SetObjectField(TEXT("thisClubToday"), O);
	}
	TArray<TSharedPtr<FJsonValue>> Fs;
	for (const FFault& F : Rep.Faults)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("fault"), F.Title);
		O->SetStringField(TEXT("seen"), F.Seen);
		O->SetStringField(TEXT("why"), F.Why);
		O->SetStringField(TEXT("cue"), F.Cue);
		O->SetNumberField(TEXT("costsYardsAShot"), FMath::RoundToInt(F.CostYd));
		O->SetBoolField(TEXT("sureEnoughToWorkOn"), F.bSure);
		TArray<TSharedPtr<FJsonValue>> Ds;
		for (const FString& Id : F.Drills)
			if (const FDrill* D = FindDrill(Id))
			{
				const FDrillDone* Done = Progress.DrillsDone.Find(Id);
				Ds.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s: %s %s Graded on: %s (player at level %d of 3)"), *D->Name, *D->Setup, *D->How, *Window(*D, Done ? Done->Level : 0, L), (Done ? Done->Level : 0) + 1)));
			}
		O->SetArrayField(TEXT("drillsInTheGame"), Ds);
		Fs.Add(MakeShared<FJsonValueObject>(O));
	}
	J->SetArrayField(TEXT("faultsMostCostlyFirst"), Fs);
	if (Rep.Shots < 5) J->SetStringField(TEXT("note"), TEXT("Fewer than five shots with this club: too few to be sure of a pattern."));
	if (Mode == EMode::Drill && FindDrill(DrillId))
	{
		int32 In = 0;
		for (int8 M : Marks) if (M == 1) In++;
		J->SetStringField(TEXT("drillNow"), FString::Printf(TEXT("%s: %d of %d balls in the window so far this set"), *FindDrill(DrillId)->Name, In, Marks.Num()));
	}
	if (Progress.Tests.Num())
	{
		TArray<TSharedPtr<FJsonValue>> Ts;
		for (int32 i = FMath::Max(0, Progress.Tests.Num() - 6); i < Progress.Tests.Num(); i++) Ts.Add(MakeShared<FJsonValueNumber>(Progress.Tests[i].Score));
		J->SetArrayField(TEXT("skillsTestScoresOldestFirst"), Ts);
	}
	// the other clubs today
	{
		TArray<FString> Seen;
		TArray<TSharedPtr<FJsonValue>> Os;
		for (const FSwing& S : Swings)
		{
			if (S.Club == Club || Seen.Contains(S.Club)) continue;
			Seen.Add(S.Club);
			const FReport X = Analyse(ClubSwings(S.Club));
			if (X.Shots >= 3) Os.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s (%d shots): %s"), *otg::history::ClubName(S.Club), X.Shots, *X.Line())));
		}
		if (Os.Num()) J->SetArrayField(TEXT("otherClubsToday"), Os);
	}
	// sessions before, this club
	{
		TArray<TSharedPtr<FJsonValue>> Ps;
		for (const FSession& S : Progress.Sessions)
			if (S.Club == Club && S.Shots >= 5)
				Ps.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s: %d shots, face to path %s, start spread %.1f°, offline spread %.0f yd"),
					*S.At.ToString(TEXT("%Y-%m-%d")), S.Shots, *MetricValue(EMetric::FaceToPath, S.FaceToPath, L), S.StartSd, S.OfflineSd)));
		if (Ps.Num() > 6) Ps.RemoveAt(0, Ps.Num() - 6);
		if (Ps.Num()) J->SetArrayField(TEXT("earlierSessionsThisClub"), Ps);
	}
	if (!Course.Line(L).IsEmpty()) J->SetStringField(TEXT("onTheCourse"), Course.Line(L));
	if (Look && Look->Tempo.bOk)
		J->SetStringField(TEXT("tempo"), FString::Printf(TEXT("backswing %.2f s, downswing %.2f s: %.1f to 1 (from the camera's pictures, about 1/30 s each, so roughly)"), Look->Tempo.Back, Look->Tempo.Down, Look->Tempo.Ratio));
	if (SendFrames.Num())
	{
		TArray<TSharedPtr<FJsonValue>> Fr;
		for (const FString& F : SendFrames) Fr.Add(MakeShared<FJsonValueString>(F));
		J->SetArrayField(TEXT("frames"), Fr);
		J->SetStringField(TEXT("framesAre"), TEXT("four pictures of the last swing from the player's camera: address, top of the backswing, impact, finish"));
		SendFrames.Reset();
	}
	// (said as it is when Claude can't be asked)
	const FFault* P = Rep.Priority();
	J->SetStringField(TEXT("plain"), P ? FString::Printf(TEXT("%s. %s %s"), *P->Title, *P->Seen, *P->Cue) : Rep.Line() + TEXT("."));
	return J;
}

void FOTGRoundCoach::Ask(const FString& Question, const TArray<FString>& Frames)
{
	SendFrames = Frames;
	Round->CaddieTalk.Ask(Question);
}

void FOTGRoundCoach::Explain()
{
	if (!On()) return;
	if (Mode == EMode::Drill)
		Ask(TEXT("How's this drill going? Tell me what to feel on the next ball."));
	else
		Ask(TEXT("What is my swing doing with this club? Tell me the one thing to work on and why, and one drill for it."));
}

// ------------------------------------------------------------------ the swing on camera

void FOTGRoundCoach::Tick(float)
{
	if (!On() || !Round || !Round->bRange) return;
	const double Now = FPlatformTime::Seconds();
	if (Now < ClipCheck) return;
	ClipCheck = Now + 0.5;
	ReadClip();
}

void FOTGRoundCoach::ReadClip()
{
	AOTGRound* R = Round;
	if (bReading || !R || !R->GetGameInstance()) return;
	UOTGLaunchMonitorSubsystem* LM = R->GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>();
	const TSharedPtr<const FOTGSwingClip> Clip = LM ? LM->GetSwingClip() : nullptr;
	if (!Clip || Clip->Serial == ClipSerial || !Clip->Jpegs.Num()) return;
	ClipSerial = Clip->Serial;
	bReading = true;
	FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));   // (loaded here: the work's off the game thread)
	TWeakObjectPtr<AOTGRound> Weak(R);
	Async(EAsyncExecution::ThreadPool, [Weak, Clip]() {
		const double T0 = FPlatformTime::Seconds();
		const TArray<double> Motion = MotionOf(*Clip);
		const FTempo Tempo = TempoOf(Clip->Times, Motion, Clip->ShotT);
		TSharedPtr<FLook> L = MakeShared<FLook>();
		L->Tempo = Tempo;
		L->Club = Clip->Club;
		if (Tempo.bOk)
			for (int32 F : { Tempo.AddressFrame, Tempo.TopFrame, Tempo.ImpactFrame, Tempo.FinishFrame })
				if (Clip->Jpegs.IsValidIndex(F)) L->Jpegs.Add(Clip->Jpegs[F]);
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000;
		AsyncTask(ENamedThreads::GameThread, [Weak, L, Ms]() {
			AOTGRound* R = Weak.Get();
			if (!R) return;
			FOTGRoundCoach& C = R->Coach;
			C.bReading = false;
			const FTempo& T = L->Tempo;
			UE_LOG(LogOTGCoach, Display, TEXT("Swing clip read in %.0f ms: %s"), Ms, T.bOk ? *FString::Printf(TEXT("backswing %.2f s, downswing %.2f s, %.1f : 1"), T.Back, T.Down, T.Ratio) : *T.Why);
			if (C.Swings.Num())
			{
				const FSwing& S = C.Swings.Last();
				L->Points = TestPoints(S, Read(S), C.BestMph(S.Club), C.StockYd(S.Club));
			}
			C.MakeBrushes(*L);
			C.Look = L;
			if (L->Jpegs.Num() == 4 && (!C.Best || C.Best->Club != L->Club || L->Points > C.Best->Points)) C.Best = L;
			C.Refresh();
			if (C.bAskLook) { C.bAskLook = false; C.LookAtSwing(); }
		});
	});
}

void FOTGRoundCoach::MakeBrushes(FLook& L)
{
	for (const TArray<uint8>& J : L.Jpegs)
	{
		TArray64<uint8> Px;
		int32 W = 0, H = 0;
		if (!UOTGLaunchMonitorSubsystem::DecodePicture(J, Px, W, H)) continue;
		UTexture2D* Tex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!Tex) continue;
		void* Data = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Px.GetData(), int64(W) * H * 4);
		Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
		Tex->UpdateResource();
		TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
		B->SetResourceObject(Tex);
		B->ImageSize = FVector2D(W, H);
		L.Textures.Add(Tex);
		L.Brushes.Add(B);
	}
}

void FOTGRoundCoach::LookAtSwing()
{
	AOTGRound* R = Round;
	if (!R || !On()) return;
	if (bReading) { bAskLook = true; R->HudView.Toast(TEXT("Reading your swing's pictures..."), 2.f); return; }
	UOTGLaunchMonitorSubsystem* LM = R->GetGameInstance() ? R->GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
	if (!Look || !Look->Jpegs.Num())
	{
		const FString Why = !LM || !LM->HasSwingCamera() ? TEXT("No swing camera: plug in a webcam (or connect the Mevo+ directly), then tick Swing replay in the second screen's menu (Settings > Screen layout turns the second screen on).")
			: !LM->GetSwingCamera() ? TEXT("The swing camera is off: tick Swing replay in the second screen's menu (Settings > Screen layout turns the second screen on), then hit a ball.")
			: Look ? TEXT("Couldn't read that swing: ") + Look->Tempo.Why : TEXT("Hit a ball with the camera on, then ask again.");
		R->HudView.Toast(Why, 9.f);
		return;
	}
	// (the four pictures on disk for the helper: Saved/Coach/Look)
	const FString Dir = FProgress::Folder() / TEXT("Look");
	IFileManager::Get().MakeDirectory(*Dir, true);
	TArray<FString> Files;
	const TCHAR* Names[] = { TEXT("address"), TEXT("top"), TEXT("impact"), TEXT("finish") };
	for (int32 i = 0; i < Look->Jpegs.Num() && i < 4; i++)
	{
		const FString F = FPaths::ConvertRelativePathToFull(Dir / FString::Printf(TEXT("%s.jpg"), Names[i]));
		if (FFileHelper::SaveArrayToFile(Look->Jpegs[i], *F)) Files.Add(F);
	}
	LookFiles = Files;
	Ask(TEXT("Look at these pictures of my last swing - address, the top, impact and the finish - with the numbers. What's the one thing you'd change, and how should I practise it?"), Files);
}

void FOTGRoundCoach::AddReferencedObjects(FReferenceCollector& Collector)
{
	for (FLook* L : { Look.Get(), Best.Get() })
		if (L) for (TObjectPtr<UTexture2D>& T : L->Textures) Collector.AddReferencedObject(T);
}
