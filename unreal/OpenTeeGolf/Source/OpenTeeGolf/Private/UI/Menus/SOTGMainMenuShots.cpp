// The main menu's Saved shots page (see SOTGMainMenu.h): the shots saved in rounds (OTGShotRecord.h),
// newest first; the one picked drawn from above and from the side, with its numbers and conditions,
// its own name, and the buttons to watch it on its course or delete it.

#include "UI/Menus/SOTGMainMenu.h"
#include "Round/OTGShotRecord.h"
#include "Round/OTGHistory.h"
#include "UI/OTGUnits.h"
#include "App/OTGKeys.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	// The shot drawn: from above on the left (where it went, the aim straight up), from the side on the
	// right (how high, how far) - the flight gold, the bounces and roll pale, where it landed a dot
	class SOTGShotSketch : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGShotSketch) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&, const FOTGShotRecord& InRec) { Rec = InRec; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(560, 230); }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2D Size = G.GetLocalSize();
			if (!Rec.IsValid()) return Layer;
			// (the path in the aim's frame: along it, to its right, up - metres from where it was hit)
			const double H = Rec.Heading;
			// (course metres: x east, z north - HeadingTo)
			const FVector2D Fwd(FMath::Sin(H), FMath::Cos(H)), Right(FMath::Cos(H), -FMath::Sin(H));
			const FVector3f S0 = Rec.Start();
			struct FP { double Along, Side, Up; bool bAir; };
			TArray<FP> P;
			double MaxAlong = 1, MaxSide = 1, MaxUp = 1;
			for (int32 i = 0; i < Rec.Points.Num(); i++)
			{
				const FVector3f D = Rec.Points[i] - S0;
				FP Q{ D.X * Fwd.X + D.Z * Fwd.Y, D.X * Right.X + D.Z * Right.Y, D.Y, !Rec.bHasCarry || Rec.Times[i] <= Rec.CarryT };
				MaxAlong = FMath::Max(MaxAlong, Q.Along);
				MaxSide = FMath::Max(MaxSide, FMath::Abs(Q.Side));
				MaxUp = FMath::Max(MaxUp, Q.Up);
				P.Add(Q);
			}
			const FLinearColor Frame(1, 1, 1, 0.12f), Grid(1, 1, 1, 0.07f), Air(1.f, 0.78f, 0.3f), Roll(0.85f, 0.92f, 0.85f, 0.9f), Label(0.75f, 0.8f, 0.75f, 0.9f);
			const FSlateFontInfo F = otg::ui::Font(10);
			auto Lines = [&](const TArray<FVector2f>& Pts, const FLinearColor& C, float W, int32 L) {
				if (Pts.Num() > 1) FSlateDrawElement::MakeLines(Out, L, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, W);
			};
			auto Words = [&](const FString& S, const FVector2D& At, const FLinearColor& C) {
				FSlateDrawElement::MakeText(Out, Layer + 2, G.ToPaintGeometry(FVector2f(200, 14), FSlateLayoutTransform(FVector2f(At))), S, F, ESlateDrawEffect::None, C);
			};
			auto Rect = [&](const FBox2D& B) {
				Lines({ FVector2f(B.Min), FVector2f(B.Max.X, B.Min.Y), FVector2f(B.Max), FVector2f(B.Min.X, B.Max.Y), FVector2f(B.Min) }, Frame, 1, Layer);
			};
			// (the panels: from above a third of the width, from the side the rest)
			const double Gap = 16, TopW = FMath::Max(120.0, Size.X * 0.3);
			const FBox2D Above(FVector2D(0, 0), FVector2D(TopW, Size.Y)), Side(FVector2D(TopW + Gap, 0), FVector2D(Size.X, Size.Y));
			Rect(Above);
			Rect(Side);
			Words(TEXT("FROM ABOVE"), Above.Min + FVector2D(8, 6), Label);
			Words(TEXT("FROM THE SIDE"), Side.Min + FVector2D(8, 6), Label);
			// (a line across every so far: 50 yards, or 50 metres - 10 for putts)
			const double Step = Rec.bPutt ? (otg::units::Metric() ? 1.0 : 0.9144) * 2 : (otg::units::Metric() ? 50.0 : 45.72);
			// from above: the aim up the middle, the same scale both ways
			{
				const double Pad = 22;
				const double K = FMath::Min((Above.GetSize().Y - 2 * Pad - 12) / MaxAlong, (Above.GetSize().X / 2 - Pad) / MaxSide);
				const FVector2D O(Above.GetCenter().X, Above.Max.Y - Pad);
				auto At = [&](const FP& Q) { return FVector2f(O + FVector2D(Q.Side * K, -Q.Along * K)); };
				for (double D = Step; D < MaxAlong; D += Step) Lines({ FVector2f(Above.Min.X + 4, O.Y - D * K), FVector2f(Above.Max.X - 4, O.Y - D * K) }, Grid, 1, Layer);
				Lines({ FVector2f(O), FVector2f(O.X, O.Y - MaxAlong * K) }, FLinearColor(1, 1, 1, 0.18f), 1, Layer);
				TArray<FVector2f> A, R;
				for (const FP& Q : P) { (Q.bAir ? A : R).Add(At(Q)); if (!Q.bAir && R.Num() == 1 && A.Num()) R.Insert(A.Last(), 0); }
				Lines(A, Air, 2.5f, Layer + 1);
				Lines(R, Roll, 2.f, Layer + 1);
			}
			// from the side: how far across, how high up - the height drawn larger (it'd be a flat line)
			{
				const double Pad = 22;
				const double KX = (Side.GetSize().X - 2 * Pad) / MaxAlong;
				const double KY = FMath::Min((Side.GetSize().Y - 2 * Pad - 14) / MaxUp, KX * 4);
				const FVector2D O(Side.Min.X + Pad, Side.Max.Y - Pad);
				auto At = [&](const FP& Q) { return FVector2f(O + FVector2D(Q.Along * KX, -Q.Up * KY)); };
				for (double D = Step; D < MaxAlong; D += Step)
				{
					Lines({ FVector2f(O.X + D * KX, Side.Min.Y + 22), FVector2f(O.X + D * KX, O.Y) }, Grid, 1, Layer);
					Words(FString::Printf(TEXT("%d"), FMath::RoundToInt(Rec.bPutt ? otg::units::ShortValue(D) : otg::units::DistanceValue(D))), FVector2D(O.X + D * KX - 8, O.Y + 4), Label);
				}
				Lines({ FVector2f(O), FVector2f(Side.Max.X - Pad, O.Y) }, FLinearColor(1, 1, 1, 0.18f), 1, Layer);
				TArray<FVector2f> A, R;
				FP Top{ 0, 0, -1, true };
				for (const FP& Q : P)
				{
					(Q.bAir ? A : R).Add(At(Q));
					if (!Q.bAir && R.Num() == 1 && A.Num()) R.Insert(A.Last(), 0);
					if (Q.Up > Top.Up) Top = Q;
				}
				Lines(A, Air, 2.5f, Layer + 1);
				Lines(R, Roll, 2.f, Layer + 1);
				// (the top, and where it came down)
				if (!Rec.bPutt && Top.Up > 1)
					Words(FString::Printf(TEXT("apex %s"), *otg::units::Height(Rec.Apex)), FVector2D(At(Top)) + FVector2D(-20, -18), Air);
				if (Rec.bHasCarry && !Rec.bPutt)
				{
					const FVector3f D = Rec.CarryAt - S0;
					const FP C{ D.X * Fwd.X + D.Z * Fwd.Y, 0, D.Y, true };
					const FVector2f Pt = At(C);
					FSlateDrawElement::MakeBox(Out, Layer + 2, G.ToPaintGeometry(FVector2f(8, 8), FSlateLayoutTransform(Pt - FVector2f(4, 4))), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Air);
				}
			}
			return Layer + 2;
		}

	private:
		FOTGShotRecord Rec;
	};

	FString ShotFileSize(int64 B) { return B < 1024 ? FString::Printf(TEXT("%lld bytes"), B) : B < 1024 * 1024 ? FString::Printf(TEXT("%.1f KB"), B / 1024.0) : FString::Printf(TEXT("%.2f MB"), B / 1048576.0); }
	FString ShotSideOf(double Deg) { return FMath::Abs(Deg) < 0.05 ? FString(TEXT("0.0°")) : FString::Printf(TEXT("%s%.1f°"), Deg > 0 ? TEXT("R") : TEXT("L"), FMath::Abs(Deg)); }
}

void SOTGMainMenu::WatchRoundShot(const FOTGHistoryRound& R, const FString& RoundFile, int32 ShotIdx, bool bAll)
{
	FOTGShotRecord Rec;
	if (!R.ToShotRecord(ShotIdx, Rec)) return;
	const FString F = otg::history::Folder() / TEXT("Watch") / TEXT("shot.otgshot");
	if (otg::shots::SaveAs(Rec, F)) WatchShot(F, RoundFile, ShotIdx, bAll);
}

void SOTGMainMenu::WatchShot(const FString& Path, const FString& RoundFile, int32 ShotIdx, bool bAll)
{
	FOTGShotRecord R;
	UOTGCourseSubsystem* C = Courses();
	if (!C || !otg::shots::Load(Path, R)) return;
	// (a round of its own: the shot's course, hole, tees and pin - the weather comes from the shot)
	FOTGRoundSetup S = Setup;
	S.CourseId = R.CourseId;
	S.StartHole = FMath::Max(1, R.Hole);
	S.Holes = 18;
	S.Tee = R.Tee;
	S.Pin = R.Pin;
	S.Picked.Reset();
	S.Teams.Reset();
	S.Format = TEXT("stroke");
	S.Weather = TEXT("calm");
	S.bAutoPutt = false;
	S.bGimmes = false;
	C->PendingSetup = S;
	C->bHasPendingSetup = true;
	C->PendingReplay = Path;
	C->PendingReplayRound = RoundFile;
	C->PendingReplayShot = ShotIdx;
	C->bPendingReplayAll = bAll;
	if (!C->PlayCourse(R.CourseId)) { C->PendingReplay.Empty(); C->bHasPendingSetup = false; }
}

TSharedRef<SWidget> SOTGMainMenu::ShotsPage()
{
	const TArray<otg::shots::FSaved> Shots = otg::shots::List();
	int64 AllBytes = 0;
	for (const otg::shots::FSaved& S : Shots) AllBytes += S.Bytes;
	ShotPick = Shots.Num() ? FMath::Clamp(ShotPick, 0, Shots.Num() - 1) : 0;

	TSharedRef<SWidget> Head = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Saved shots"), 22, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Para(Shots.Num()
				? FString::Printf(TEXT("%d shot%s, %s in all. After any shot in a round, %s replays it and %s saves it."), Shots.Num(), Shots.Num() == 1 ? TEXT("") : TEXT("s"), *ShotFileSize(AllBytes), *otg::keys::Names(TEXT("replay")), *otg::keys::Names(TEXT("save_shot")))
				: FString::Printf(TEXT("After any shot in a round, %s replays it and %s saves it here."), *otg::keys::Names(TEXT("replay")), *otg::keys::Names(TEXT("save_shot"))), 13, Dim)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Open the folder"), []() { IFileManager::Get().MakeDirectory(*otg::shots::Folder(), true); FPlatformProcess::ExploreFolder(*otg::shots::Folder()); }, 13)];

	if (!Shots.Num())
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Head]
			+ SVerticalBox::Slot().AutoHeight()[Card(Para(TEXT("No saved shots yet. Play a round: when a shot you like has finished, press the replay key to watch it again, then Save this shot. Or save them from any round on the History page. Each one takes about a kilobyte."))) ];

	// the list: newest first
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (int32 i = 0; i < Shots.Num(); i++)
	{
		const FOTGShotRecord& R = Shots[i].Rec;
		const bool bOn = i == ShotPick;
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SButton).ButtonStyle(&RowStyle(bOn)).ContentPadding(FMargin(12, 8))
			.OnClicked_Lambda([this, i]() { ShotPick = i; bConfirmShotDelete = false; Rebuild(); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(R.Title.IsEmpty() ? R.Describe() : R.Title, 14, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(FString::Printf(TEXT("%s  ·  %s"), *R.CourseName, *R.WhenText(true)), 12, Dim)]
			]
		];
	}

	// the one picked
	const otg::shots::FSaved& Pick = Shots[ShotPick];
	const FOTGShotRecord& R = Pick.Rec;
	const FString Path = Pick.Path;
	const FOTGShot& S = R.Shot;
	TSharedRef<SWrapBox> Nums = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
	auto Num = [&](const FString& Label, const FString& Value) {
		Nums->AddSlot()
		[
			SNew(SBox).MinDesiredWidth(108)
			[
				SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.3f)).Padding(FMargin(10, 6))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(Label, 10)]
					+ SVerticalBox::Slot().AutoHeight()[Text(Value, 16, Ink, "Bold")]
				]
			]
		];
	};
	Num(TEXT("Ball speed"), otg::units::Speed(S.SpeedMph, 1));
	if (S.Club.bValid && FMath::IsFinite(S.Club.SpeedMph)) Num(TEXT("Club speed"), otg::units::Speed(S.Club.SpeedMph, 1));
	Num(TEXT("Launch"), FString::Printf(TEXT("%.1f°"), S.VLA));
	Num(TEXT("Direction"), ShotSideOf(S.HLA));
	Num(TEXT("Spin"), FText::AsNumber(FMath::RoundToInt(S.TotalSpin)).ToString() + TEXT(" rpm"));
	Num(TEXT("Spin axis"), ShotSideOf(S.SpinAxis));
	if (R.bPutt) Num(TEXT("Rolled"), otg::units::Short(R.Total));
	else
	{
		Num(TEXT("Carry"), otg::units::Distance(R.Carry));
		Num(TEXT("Total"), otg::units::Distance(R.Total));
		Num(TEXT("Offline"), FMath::Abs(R.Offline) < 0.5 ? otg::units::Distance(0) : FString::Printf(TEXT("%s %s"), *otg::units::Distance(FMath::Abs(R.Offline)), R.Offline > 0 ? TEXT("R") : TEXT("L")));
		Num(TEXT("Height"), otg::units::Height(R.Apex));
	}
	const FString Ended = R.Result == TEXT("holed") ? FString(TEXT("Holed!")) : R.Result == TEXT("water") ? FString(TEXT("In the water")) : R.Result == TEXT("oob") ? FString(TEXT("Out of bounds")) : FString();
	const FString About = FString::Printf(TEXT("%s  ·  hole %d, par %d  ·  stroke %d from the %s%s%s"), *R.CourseName, R.Hole, R.Par, R.Stroke, *R.Lie.ToLower(),
		R.Player.IsEmpty() ? TEXT("") : *(TEXT("  ·  ") + R.Player), Ended.IsEmpty() ? TEXT("") : *(TEXT("  ·  ") + Ended));
	const FString Conditions = FString::Printf(TEXT("%s  ·  wind %s  ·  %s  ·  %s, %s"), *R.WeatherLabel, R.WindMph < 0.5 ? TEXT("calm") : *otg::units::Speed(R.WindMph),
		*otg::units::Temperature(R.TempC), *R.WhenText(true), *ShotFileSize(Pick.Bytes));

	TSharedRef<SVerticalBox> Detail = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(R.Describe(), 20, Ink, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Para(About, 13, Soft)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 10)[Para(Conditions, 12, Dim)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SBox).HeightOverride(230)[SNew(SOTGShotSketch, R)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Nums]
		// its own name
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Caps(TEXT("Its name"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
		[
			SNew(SBox).MaxDesiredWidth(420)
			[
				SNew(SEditableTextBox).Font(Font(14)).Text(FText::FromString(R.Title)).HintText(FText::FromString(TEXT("e.g. My best drive at Pebble")))
				.OnTextCommitted_Lambda([this, Path](const FText& T, ETextCommit::Type How) {
					if (How == ETextCommit::OnCleared) return;
					FOTGShotRecord Rec;
					if (!otg::shots::Load(Path, Rec) || Rec.Title == T.ToString().TrimStartAndEnd()) return;
					Rec.Title = T.ToString().TrimStartAndEnd().Left(80);
					otg::shots::SaveAs(Rec, Path);
					Rebuild();
				})
			]
		];
	TSharedRef<SHorizontalBox> Btns = SNew(SHorizontalBox);
	Btns->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Watch it on the course"), [this, Path]() { WatchShot(Path); }, 15, true)];
	// (every one saved on its course, one after another, oldest first)
	{
		int32 Here = 0;
		FString Oldest;
		for (const otg::shots::FSaved& X : Shots) if (X.Rec.CourseId == R.CourseId) { Here++; Oldest = X.Path; }
		if (Here > 1) Btns->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(FString::Printf(TEXT("Watch all %d saved on this course"), Here), [this, Oldest]() { WatchShot(Oldest, FString(), -1, true); }, 14)];
	}
	if (!bConfirmShotDelete) Btns->AddSlot().AutoWidth()[Button(TEXT("Delete"), [this]() { bConfirmShotDelete = true; Rebuild(); }, 14)];
	else
	{
		Btns->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 8, 0)[Text(TEXT("Delete it for good?"), 14, Soft)];
		Btns->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Yes, delete"), [this, Path]() { IFileManager::Get().Delete(*Path); bConfirmShotDelete = false; Rebuild(); }, 14)];
		Btns->AddSlot().AutoWidth()[Button(TEXT("Keep it"), [this]() { bConfirmShotDelete = false; Rebuild(); }, 14)];
	}
	Detail->AddSlot().AutoHeight()[Btns];

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Head]
		+ SVerticalBox::Slot().FillHeight(1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.36f).Padding(0, 0, 12, 0)[SAssignNew(ShotsScroll, SScrollBox) + SScrollBox::Slot()[List]]
			+ SHorizontalBox::Slot().FillWidth(0.64f)[SNew(SScrollBox) + SScrollBox::Slot()[Card(Detail)]]
		];
}
