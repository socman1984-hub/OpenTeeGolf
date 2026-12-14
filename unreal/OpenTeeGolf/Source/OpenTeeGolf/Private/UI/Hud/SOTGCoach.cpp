// See SOTGCoach.h.

#include "UI/Hud/SOTGCoach.h"

#include "UI/OTGUi.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

namespace
{
	constexpr float W = 328, H = 150, Half = 160;
	const FLinearColor PathCol(0.35f, 0.7f, 1.f, 1.f);
	const FLinearColor Faint(1, 1, 1, 0.35f);
	const FLinearColor WindowCol(0.4f, 1.f, 0.45f, 0.16f);

	void Lines(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const TArray<FVector2D>& P, const FLinearColor& C, float Th)
	{
		TArray<FVector2f> Q;
		for (const FVector2D& X : P) Q.Add(FVector2f(X));
		FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Q, ESlateDrawEffect::None, C, true, Th);
	}
	void Dot(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2D& At, float Size, const FLinearColor& C)
	{
		static const FSlateRoundedBoxBrush Round(FLinearColor::White, 8.f);
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Size, Size), FSlateLayoutTransform(FVector2f(At - FVector2D(Size / 2)))), &Round, ESlateDrawEffect::None, C);
	}
	void FillRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2D& Min, const FVector2D& Max, const FLinearColor& C)
	{
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Max - Min), FSlateLayoutTransform(FVector2f(Min))), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, C);
	}
	// (up the screen is toward the target; Deg + right, exaggerated so a couple of degrees can be seen)
	FVector2D Along(double Deg) { const double A = FMath::DegreesToRadians(FMath::Clamp(Deg * 4, -50.0, 50.0)); return FVector2D(FMath::Sin(A), -FMath::Cos(A)); }
}

void SOTGFacePath::Construct(const FArguments&, const FOTGCoachView& InView)
{
	View = InView;
}

int32 SOTGFacePath::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const double S = View.bLefty ? -1 : 1;   // (a left-hander's right-hander's frame, back to how they see it)
	FillRect(Out, Layer, G, FVector2D(0, 0), FVector2D(Half, H), FLinearColor(0, 0, 0, 0.25f));
	FillRect(Out, Layer, G, FVector2D(Half + 8, 0), FVector2D(W, H), FLinearColor(0, 0, 0, 0.25f));
	// ---- the impact from above: the target line, the path's arrow, the face's bar, the ball
	const FVector2D Ball(Half / 2, 92);
	for (double Y = 8; Y < H - 6; Y += 12) Lines(Out, Layer + 1, G, { FVector2D(Ball.X, Y), FVector2D(Ball.X, Y + 6) }, Faint, 1.5f);
	if (View.bHasLast)
	{
		const FVector2D P = Along(S * View.Path) * FVector2D(1, 1);
		const FVector2D From = Ball - P * 58, To = Ball + P * 44;
		Lines(Out, Layer + 2, G, { From, To }, PathCol, 3.f);
		const FVector2D Side(-P.Y, P.X);
		Lines(Out, Layer + 2, G, { To + Side * 7 - P * 10, To, To - Side * 7 - P * 10 }, PathCol, 3.f);
		const FVector2D F = Along(S * View.Face);
		const FVector2D Across(-F.Y, F.X);
		const FVector2D Mid = Ball - F * 8;
		Lines(Out, Layer + 3, G, { Mid - Across * 26, Mid + Across * 26 }, Gold, 5.f);
		// (where the face points: where the ball starts)
		Lines(Out, Layer + 3, G, { Ball, Ball + F * 70 }, FLinearColor(Gold.R, Gold.G, Gold.B, 0.5f), 1.5f);
		Dot(Out, Layer + 4, G, Ball, 10, FLinearColor::White);
	}
	// ---- the recent shots: start across, curve up (curving right) and down
	const double MaxStart = 8, MaxCurve = 10;
	const FVector2D C0(Half + 8 + (W - Half - 8) / 2, H / 2);
	const double Sx = (W - Half - 8) / 2 / MaxStart * 0.92, Sy = H / 2 / MaxCurve * 0.9;
	FillRect(Out, Layer + 1, G, C0 - FVector2D(View.StartLim * Sx, View.CurveLim * Sy), C0 + FVector2D(View.StartLim * Sx, View.CurveLim * Sy), WindowCol);
	Lines(Out, Layer + 2, G, { FVector2D(Half + 12, C0.Y), FVector2D(W - 4, C0.Y) }, Faint, 1.f);
	Lines(Out, Layer + 2, G, { FVector2D(C0.X, 4), FVector2D(C0.X, H - 4) }, Faint, 1.f);
	for (int32 i = 0; i < View.Dots.Num(); i++)
	{
		const FVector2D& D = View.Dots[i];
		const FVector2D At = C0 + FVector2D(FMath::Clamp(S * D.X, -MaxStart, MaxStart) * Sx, -FMath::Clamp(S * D.Y, -MaxCurve, MaxCurve) * Sy);
		const bool bLast = i == View.Dots.Num() - 1;
		Dot(Out, Layer + (bLast ? 4 : 3), G, At, bLast ? 9 : 6, bLast ? Gold : FLinearColor(Soft.R, Soft.G, Soft.B, 0.55f + 0.4f * i / FMath::Max(1, View.Dots.Num())));
	}
	return Layer + 5;
}

TSharedRef<SWidget> otg::coachui::Make(const FOTGCoachView& V)
{
	TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
	auto Para = [&B](const FString& S, int32 Size, const FLinearColor& C, float Top = 2, const char* Weight = "Regular") {
		if (S.IsEmpty()) return;
		B->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, Weight)).ColorAndOpacity(C).WrapTextAt(W)];
	};
	const FString ModeName = V.Mode == TEXT("drill") ? TEXT("Drill") : V.Mode == TEXT("test") ? TEXT("Skills test") : TEXT("Coach");
	Para(FString::Printf(TEXT("%s  ·  %s"), *ModeName, *V.ClubName), 15, Soft, 8, "Bold");

	// the last shot, read
	if (V.bHasLast && !V.bHideNumbers)
	{
		auto Deg = [](double X, const TCHAR* Pos, const TCHAR* Neg) { return FMath::Abs(X) < 0.05 ? FString(TEXT("0°")) : FString::Printf(TEXT("%.1f° %s"), FMath::Abs(X), X > 0 ? Pos : Neg); };
		FString L = FString::Printf(TEXT("Last: %s  ·  face %s  ·  path %s  ·  face to path %s"), *V.Shape, *Deg(V.Face, TEXT("open"), TEXT("closed")),
			*Deg(V.Path, TEXT("in-to-out"), TEXT("out-to-in")), *Deg(V.FaceToPath, TEXT("open"), TEXT("closed")));
		if (FMath::IsFinite(V.Smash)) L += FString::Printf(TEXT("  ·  smash %.2f"), V.Smash);
		if (FMath::IsFinite(V.Aoa)) L += FString::Printf(TEXT("  ·  attack %+.1f°"), V.Aoa);
		Para(L, 12, Ink, 2);
		B->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SOTGFacePath, V)];
		B->AddSlot().AutoHeight().Padding(0, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Half)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Soft).WrapTextAt(Half - 4)
				.Text(FText::FromString(V.bMeasured ? TEXT("From above: path arrow (blue), face bar (gold). Measured.") : TEXT("From above: path arrow (blue), face bar (gold). From the ball's flight.")))]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[SNew(SBox).WidthOverride(W - Half - 8)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Soft).WrapTextAt(W - Half - 12)
				.Text(FText::FromString(TEXT("Start across, curve right up / left down. Green: where they should land.")))]]
		];
	}
	else if (V.bHideNumbers) Para(TEXT("Numbers held back till the set's done: feel it, and watch the ball."), 12, Soft, 4);

	// the priority
	Para(V.Headline, 14, Gold, 8, "Bold");
	if (V.Mode == TEXT("coach")) { Para(V.Seen, 12, Ink); Para(V.Why, 12, Soft); }
	if (!V.Cue.IsEmpty()) Para(TEXT("Feel: ") + V.Cue, 12, Green, 4);
	Para(V.Measure, 11, Soft, 2);
	Para(V.Note, 11, Soft, 2);

	// a drill
	if (V.Mode == TEXT("drill") && !V.DrillName.IsEmpty())
	{
		Para(FString::Printf(TEXT("%s  ·  level %d of 3"), *V.DrillName, V.Level + 1), 13, Ink, 8, "Bold");
		Para(V.DrillHow, 12, Soft);
		Para(TEXT("In the window: ") + V.DrillWindow, 12, Ink);
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		static const FSlateRoundedBoxBrush DotB(FLinearColor::White, 7.f);
		int32 In = 0;
		for (int32 i = 0; i < 10; i++)
		{
			const int8 M = V.Marks.IsValidIndex(i) ? V.Marks[i] : -2;
			if (M == 1) In++;
			const FLinearColor C = M == 1 ? Gold : M == 0 ? FLinearColor(0.45f, 0.45f, 0.45f, 1) : M == -1 ? FLinearColor(0.3f, 0.5f, 0.8f, 1) : FLinearColor(1, 1, 1, 0.12f);
			Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[SNew(SBox).WidthOverride(14).HeightOverride(14)[SNew(SBorder).BorderImage(&DotB).BorderBackgroundColor(C).Padding(0)]];
		}
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Text(FString::Printf(TEXT("%d of %d in"), In, FMath::Min(10, V.Marks.Num())), 12, Ink, "Bold")];
		B->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Row];
		Para(FString::Printf(TEXT("Sets done %d  ·  best %d/10  ·  7 in a set moves the level up"), V.SetsDone, V.BestSet), 11, Soft, 4);
		Para(V.DrillNote, 12, Gold, 2);
	}
	// the skills test
	if (V.Mode == TEXT("test"))
	{
		Para(FString::Printf(TEXT("Ball %d of %d  ·  %d points so far"), FMath::Min(V.TestBall + 1, V.TestOf), V.TestOf, V.TestPoints), 13, Ink, 8, "Bold");
		Para(V.TestLine, 12, Soft);
		if (V.PastTests.Num())
		{
			TArray<FString> P;
			for (int32 S : V.PastTests) P.Add(FString::FromInt(S));
			Para(TEXT("Scores before: ") + FString::Join(P, TEXT("  ·  ")), 12, Soft, 4);
		}
	}
	// the camera
	auto Frames = [&B](const TArray<TSharedPtr<FSlateBrush>>& F, const TCHAR* Label) {
		if (F.Num() < 4) return;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(SBox).WidthOverride(44)[Text(Label, 10, Soft)]];
		for (const TSharedPtr<FSlateBrush>& Br : F)
			Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[SNew(SBox).WidthOverride(66).HeightOverride(50)[SNew(SImage).Image(Br.Get())]];
		B->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Row];
	};
	if (!V.Tempo.IsEmpty() || V.Frames.Num())
	{
		Para(V.Tempo, 12, Ink, 8);
		Frames(V.Frames, TEXT("This"));
		Frames(V.BestFrames, TEXT("Best today"));
		if (V.Frames.Num() >= 4) Para(TEXT("address  ·  top  ·  impact  ·  finish"), 10, Soft, 1);
	}
	Para(V.Answer.IsEmpty() ? FString() : TEXT("Coach: ") + V.Answer, 12, Ink, 8);
	Para(V.Trend, 11, Soft, 6);
	Para(V.OnCourse, 11, Soft, 2);
	return B;
}
