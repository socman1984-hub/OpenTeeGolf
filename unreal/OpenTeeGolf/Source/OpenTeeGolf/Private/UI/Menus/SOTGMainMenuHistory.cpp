// The main menu's History page (see SOTGMainMenu.h): every round played (OTGHistory.h), newest first,
// filtered by player and course, with the space they take and ways to delete them; and either
//  - a round: its scorecard, a player's numbers for it, strokes gained by part of the game, how the
//    score went hole by hole, and each hole's shots drawn from above (any of them watched again), or
//  - a player's trends over their rounds: a handicap-like index, scores, putts, greens, fairways and
//    driving over time, strokes gained, the score mix, putting by distance, club gapping and each
//    club's miss, their best and worst holes on each course, and personal bests.
// The charts are drawn here (Slate leaf widgets), as the Saved shots page's sketch.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "Round/OTGGameHistory.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Round/OTGHistory.h"
#include "Round/OTGDrills.h"
#include "Misc/MessageDialog.h"
#include "Round/OTGShotRecord.h"
#include "UI/OTGUnits.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include <limits>

#include "UI/Menus/SOTGMenuStyle.h"
#include "Course/OTGTextures.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

namespace
{
	const double HNaN = std::numeric_limits<double>::quiet_NaN();
	using otg::history::FStats;

	const FLinearColor HGrid(1, 1, 1, 0.07f), HAxis(1, 1, 1, 0.2f), HFaint(0.75f, 0.8f, 0.75f, 0.85f);
	const FLinearColor HGood(0.40f, 0.86f, 0.48f, 1.f), HBad(0.95f, 0.45f, 0.35f, 1.f), HBlue(0.35f, 0.6f, 1.f, 1.f), HAmber(1.f, 0.78f, 0.3f, 1.f);

	FString HToPar(int32 D) { return D == 0 ? FString(TEXT("E")) : FString::Printf(TEXT("%+d"), D); }
	FString HToParF(double D) { return FMath::Abs(D) < 0.05 ? FString(TEXT("E")) : FString::Printf(TEXT("%+.1f"), D); }
	FString HPct(int32 A, int32 B) { return B ? FString::Printf(TEXT("%d%%"), FMath::RoundToInt(100.0 * A / B)) : FString(TEXT("-")); }
	FString HSized(int64 B) { return B < 1024 ? FString::Printf(TEXT("%lld bytes"), B) : B < 1024 * 1024 ? FString::Printf(TEXT("%.1f KB"), B / 1024.0) : FString::Printf(TEXT("%.2f MB"), B / 1048576.0); }
	FString HSg(double V) { return FMath::Abs(V) < 0.05 ? FString(TEXT("0.0")) : FString::Printf(TEXT("%+.1f"), V); }
	// degrees with a side (+ right): "1.3° R", "0.0°"
	FString HDegLR(double D) { return FMath::Abs(D) < 0.05 ? FString(TEXT("0.0°")) : FString::Printf(TEXT("%.1f° %s"), FMath::Abs(D), D > 0 ? TEXT("R") : TEXT("L")); }
	FString HDegSigned(double D) { return FString::Printf(TEXT("%s%.1f°"), D > 0.05 ? TEXT("+") : D < -0.05 ? TEXT("-") : TEXT(""), FMath::Abs(D)); }
	FString HRpm(double R) { return FText::AsNumber(FMath::RoundToInt(R)).ToString(); }
	// A shot's launch monitor numbers, only those it sent: the ball's, then the club's ("" none)
	void HShotData(const FOTGHistoryShot& S, FString& Ball, FString& Club)
	{
		using namespace OTGShotData;
		TArray<FString> B, C;
		if (S.Sent(BallSpeed)) B.Add(FString::Printf(TEXT("ball %s"), *otg::units::Speed(S.BallMph, 1)));
		if (S.Sent(Launch)) B.Add(FString::Printf(TEXT("launch %.1f°"), S.Vla));
		if (S.Sent(Direction)) B.Add(FString::Printf(TEXT("direction %s"), *HDegLR(S.Hla)));
		if (S.Sent(TotalSpin)) B.Add(FString::Printf(TEXT("spin %s rpm"), *HRpm(S.TotalSpin)));
		if (S.Sent(BackSpin) && S.Sent(SideSpin)) B.Add(FMath::Abs(S.SideSpin) < 5 ? FString::Printf(TEXT("back %s, side 0"), *HRpm(S.BackSpin)) : FString::Printf(TEXT("back %s, side %s %s"), *HRpm(S.BackSpin), *HRpm(FMath::Abs(S.SideSpin)), S.SideSpin > 0 ? TEXT("R") : TEXT("L")));
		else if (S.Sent(BackSpin)) B.Add(FString::Printf(TEXT("back %s"), *HRpm(S.BackSpin)));
		if (S.Sent(SpinAxis)) B.Add(FString::Printf(TEXT("axis %s"), *HDegLR(S.SpinAxis)));
		if (S.Sent(LmCarry)) B.Add(FString::Printf(TEXT("monitor's carry %s"), *otg::units::Distance(S.LmCarryYd / 1.09361)));
		if (S.Sent(ClubSpeed)) C.Add(FString::Printf(TEXT("club %s"), *otg::units::Speed(S.ClubMph, 1)));
		if (S.Sent(Smash)) C.Add(FString::Printf(TEXT("smash %.2f"), S.Smash));
		if (S.Sent(Attack)) C.Add(FString::Printf(TEXT("attack %s"), *HDegSigned(S.Aoa)));
		if (S.Sent(Path)) C.Add(FString::Printf(TEXT("path %s"), *HDegLR(S.Path)));
		if (S.Sent(Face)) C.Add(FString::Printf(TEXT("face %s"), *HDegLR(S.Face)));
		if (S.Sent(Face) && S.Sent(Path)) C.Add(FString::Printf(TEXT("face to path %s"), *HDegSigned(S.Face - S.Path)));
		if (S.Sent(Loft)) C.Add(FString::Printf(TEXT("loft %.1f°"), S.Loft));
		Ball = FString::Join(B, TEXT("  ·  "));
		Club = FString::Join(C, TEXT("  ·  "));
	}
	FString HSide(double Off) { return FMath::Abs(Off) < 0.5 ? FString(TEXT("straight")) : FString::Printf(TEXT("%s %s"), *otg::units::Distance(FMath::Abs(Off)), Off > 0 ? TEXT("right") : TEXT("left")); }
	FString HLieName(uint8 L)
	{
		static const TCHAR* N[] = { TEXT("-"), TEXT("water"), TEXT("green"), TEXT("fringe"), TEXT("fairway"), TEXT("tee"), TEXT("first cut"), TEXT("rough"), TEXT("deep rough"), TEXT("native"), TEXT("path"), TEXT("bunker"), TEXT("out of bounds") };
		return N[FMath::Min<int32>(L, UE_ARRAY_COUNT(N) - 1)];
	}
	FLinearColor HScoreColour(int32 D)
	{
		return D <= -2 ? FLinearColor(1.f, 0.75f, 0.2f, 0.9f) : D == -1 ? FLinearColor(0.85f, 0.25f, 0.2f, 0.85f) : D == 0 ? FLinearColor(1, 1, 1, 0.05f)
			: D == 1 ? FLinearColor(0.25f, 0.45f, 0.85f, 0.55f) : FLinearColor(0.12f, 0.22f, 0.65f, 0.85f);
	}

	// small drawing helpers for the charts
	struct FHistPaint
	{
		const FGeometry& G;
		FSlateWindowElementList& Out;
		int32 Layer;
		void Lines(const TArray<FVector2f>& P, const FLinearColor& C, float W = 1, int32 Up = 0) const
		{
			if (P.Num() > 1) FSlateDrawElement::MakeLines(Out, Layer + Up, G.ToPaintGeometry(), P, ESlateDrawEffect::None, C, true, W);
		}
		void Box(const FVector2D& Min, const FVector2D& Size, const FLinearColor& C, int32 Up = 0) const
		{
			if (Size.X <= 0 || Size.Y <= 0) return;
			FSlateDrawElement::MakeBox(Out, Layer + Up, G.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Min))), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, C);
		}
		void Words(const FString& S, const FVector2D& At, const FLinearColor& C, int32 Size = 10, float W = 240) const
		{
			FSlateDrawElement::MakeText(Out, Layer + 3, G.ToPaintGeometry(FVector2f(W, Size + 6), FSlateLayoutTransform(FVector2f(At))), S, otg::ui::Font(Size), ESlateDrawEffect::None, C);
		}
		// (words ending at X: right-aligned, roughly)
		void WordsLeftOf(const FString& S, double X, double Y, const FLinearColor& C, int32 Size = 10) const
		{
			const FVector2D Sz = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, otg::ui::Font(Size));
			Words(S, FVector2D(X - Sz.X, Y), C, Size);
		}
		void Dot(const FVector2D& At, float R, const FLinearColor& C, int32 Up = 2) const { Box(At - FVector2D(R, R), FVector2D(2 * R, 2 * R), C, Up); }
		void Ring(const FVector2D& C0, double Rx, double Ry, const FLinearColor& C, float W = 1.5f) const
		{
			TArray<FVector2f> P;
			for (int32 i = 0; i <= 32; i++) P.Add(FVector2f(C0 + FVector2D(Rx * FMath::Cos(i * UE_TWO_PI / 32), Ry * FMath::Sin(i * UE_TWO_PI / 32))));
			Lines(P, C, W, 1);
		}
	};

	// round numbers for an axis: lines every Step from Lo to Hi
	void HNiceRange(double& Lo, double& Hi, double& Step, int32 Want = 4, double MinStep = 0)
	{
		if (!(Hi > Lo)) { Lo -= 1; Hi += 1; }
		const double Raw = (Hi - Lo) / Want;
		const double Mag = FMath::Pow(10.0, FMath::FloorToDouble(FMath::LogX(10.0, Raw)));
		const double N = Raw / Mag;
		Step = (N < 1.5 ? 1 : N < 3 ? 2 : N < 7 ? 5 : 10) * Mag;
		Step = FMath::Max(Step, MinStep);
		Lo = FMath::FloorToDouble(Lo / Step) * Step;
		Hi = FMath::CeilToDouble(Hi / Step) * Step;
	}

	// ---------------------------------------------------------------- a line chart over rounds
	class SOTGHistLine : public SLeafWidget
	{
	public:
		struct FSeries { TArray<double> Y; FLinearColor Colour; float Width = 2; bool bDots = true; };
		SLATE_BEGIN_ARGS(SOTGHistLine) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&, const TArray<FSeries>& InS, const TArray<FString>& InX, TFunction<FString(double)> InFmt, float InH = 170, double InMinStep = 0)
		{
			Series = InS; X = InX; Fmt = InFmt; H = InH; MinStep = InMinStep;
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(260, H); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FHistPaint P{ G, Out, Layer };
			const FVector2D Size = G.GetLocalSize();
			double Lo = 1e30, Hi = -1e30;
			int32 N = 0;
			for (const FSeries& S : Series) { N = FMath::Max(N, S.Y.Num()); for (double V : S.Y) if (FMath::IsFinite(V)) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); } }
			if (!N || Lo > Hi) { P.Words(TEXT("Not enough rounds yet"), FVector2D(10, Size.Y / 2 - 8), HFaint, 11); return Layer + 3; }
			double Step;
			HNiceRange(Lo, Hi, Step, 4, MinStep);
			const double L = 46, R = 10, T = 8, B = 20;
			auto Px = [&](double i) { return N == 1 ? (L + Size.X - R) / 2 : L + (Size.X - L - R) * i / (N - 1); };
			auto Py = [&](double v) { return T + (Size.Y - T - B) * (1 - (v - Lo) / (Hi - Lo)); };
			for (double v = Lo; v <= Hi + Step * 0.01; v += Step)
			{
				P.Lines({ FVector2f(L, Py(v)), FVector2f(Size.X - R, Py(v)) }, FMath::Abs(v) < Step * 0.01 ? HAxis : HGrid);
				P.WordsLeftOf(Fmt ? Fmt(v) : FString::Printf(TEXT("%g"), v), L - 6, Py(v) - 8, HFaint, 9);
			}
			// (the rounds' labels: as many as fit)
			const int32 Every = FMath::Max(1, FMath::CeilToInt(N * 60.0 / FMath::Max(60.0, Size.X - L - R)));
			for (int32 i = 0; i < X.Num() && i < N; i += Every) P.Words(X[i], FVector2D(Px(i) - 14, Size.Y - B + 4), HFaint, 8);
			for (const FSeries& S : Series)
			{
				TArray<FVector2f> Run;
				for (int32 i = 0; i < S.Y.Num(); i++)
				{
					if (!FMath::IsFinite(S.Y[i])) { P.Lines(Run, S.Colour, S.Width, 1); Run.Reset(); continue; }
					Run.Add(FVector2f(Px(i), Py(S.Y[i])));
					if (S.bDots) P.Dot(FVector2D(Px(i), Py(S.Y[i])), 3, S.Colour);
				}
				P.Lines(Run, S.Colour, S.Width, 1);
			}
			return Layer + 3;
		}
	private:
		TArray<FSeries> Series;
		TArray<FString> X;
		TFunction<FString(double)> Fmt;
		float H = 170;
		double MinStep = 0;   // (the axis lines no closer: 1 for whole strokes)
	};

	// ---------------------------------------------------------------- bars, one a row
	struct FHistBar
	{
		FString Label;
		double V = 0;
		FLinearColor Colour = HGood;
		FString Note;
		double Lo = HNaN, Hi = HNaN;   // (a whisker: the spread)
		double Mark = HNaN;           // (a tick: e.g. the total past the carry)
	};
	class SOTGHistBars : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGHistBars) {}
		SLATE_END_ARGS()
		// (Min = Max: from the bars' own values, 0 always in)
		void Construct(const FArguments&, const TArray<FHistBar>& InBars, double InMin = 0, double InMax = 0, float InLabelW = 130, float InNoteW = 220)
		{
			Bars = InBars; Min = InMin; Max = InMax; LabelW = InLabelW; NoteW = InNoteW;
			if (Min == Max)
			{
				Min = 0; Max = 0;
				for (const FHistBar& B : Bars)
				{
					Min = FMath::Min(Min, FMath::IsFinite(B.Lo) ? FMath::Min(B.V, B.Lo) : B.V);
					Max = FMath::Max(Max, FMath::IsFinite(B.Hi) ? FMath::Max(B.V, B.Hi) : FMath::IsFinite(B.Mark) ? FMath::Max(B.V, B.Mark) : B.V);
				}
				if (Max - Min < 1e-6) Max = Min + 1;
				const double Pad = (Max - Min) * 0.05;
				if (Min < 0) Min -= Pad;
				if (Max > 0) Max += Pad;
			}
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(LabelW + NoteW + 160, Bars.Num() * 26 + 4); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FHistPaint P{ G, Out, Layer };
			const FVector2D Size = G.GetLocalSize();
			const double X0 = LabelW, X1 = FMath::Max(X0 + 40, Size.X - NoteW);
			auto Px = [&](double v) { return X0 + (X1 - X0) * (FMath::Clamp(v, Min, Max) - Min) / (Max - Min); };
			if (Min < 0) P.Lines({ FVector2f(Px(0), 0), FVector2f(Px(0), Size.Y) }, HAxis);
			for (int32 i = 0; i < Bars.Num(); i++)
			{
				const FHistBar& B = Bars[i];
				const double Y = 2 + i * 26;
				P.Words(B.Label, FVector2D(0, Y + 3), Soft, 11, LabelW - 6);
				P.Box(FVector2D(X0, Y + 5), FVector2D(X1 - X0, 14), FLinearColor(1, 1, 1, 0.03f));
				const double A = Px(FMath::Max(0.0, Min)), Bx = Px(B.V);
				P.Box(FVector2D(FMath::Min(A, Bx), Y + 5), FVector2D(FMath::Abs(Bx - A), 14), B.Colour, 1);
				if (FMath::IsFinite(B.Lo) && FMath::IsFinite(B.Hi))
				{
					const FLinearColor W(1, 1, 1, 0.75f);
					P.Lines({ FVector2f(Px(B.Lo), Y + 12), FVector2f(Px(B.Hi), Y + 12) }, W, 1.5f, 2);
					P.Lines({ FVector2f(Px(B.Lo), Y + 7), FVector2f(Px(B.Lo), Y + 17) }, W, 1.5f, 2);
					P.Lines({ FVector2f(Px(B.Hi), Y + 7), FVector2f(Px(B.Hi), Y + 17) }, W, 1.5f, 2);
				}
				if (FMath::IsFinite(B.Mark)) P.Box(FVector2D(Px(B.Mark) - 1.5, Y + 2), FVector2D(3, 20), FLinearColor(1, 1, 1, 0.9f), 2);
				P.Words(B.Note, FVector2D(X1 + 10, Y + 3), Ink, 11, NoteW - 10);
			}
			return Layer + 3;
		}
	private:
		TArray<FHistBar> Bars;
		double Min = 0, Max = 1;
		float LabelW = 130, NoteW = 220;
	};

	// ---------------------------------------------------------------- a course's aerial photo, where it lies
	// (an exported course's photo.jpg: its top-left corner at course.json's courseOrigin, sizeMetres
	// across - as the game lays it on the ground. One kept: the course last looked at)
	struct FHistPhoto
	{
		FString Dir;
		TStrongObjectPtr<UTexture2D> Tex;
		TSharedPtr<FSlateBrush> Brush;
		double X0 = 0, Z1 = 0, SizeM = 0;
	};
	TSharedPtr<const FHistPhoto> HPhotoOf(const FString& Dir)
	{
		static TSharedPtr<const FHistPhoto> Last;
		static FString Tried;
		if (Dir.IsEmpty()) return nullptr;
		if (Last.IsValid() && Last->Dir == Dir) return Last;
		if (Tried == Dir) return nullptr;   // (no photo there: not tried again each time the page is drawn)
		Tried = Dir;
		FString Text;
		TSharedPtr<FJsonObject> J;
		const TSharedPtr<FJsonObject>* O = nullptr;
		double Size = 0;
		if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(Dir, TEXT("course.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()
			|| !J->TryGetObjectField(TEXT("courseOrigin"), O) || !J->TryGetNumberField(TEXT("sizeMetres"), Size) || Size <= 0) return nullptr;
		UTexture2D* T = otg::LoadTexture(FPaths::Combine(Dir, TEXT("photo.jpg")), otg::ETexKind::Photo, 4096, GetTransientPackage());
		if (!T) return nullptr;
		TSharedRef<FHistPhoto> P = MakeShared<FHistPhoto>();
		P->Dir = Dir; P->Tex.Reset(T);
		P->X0 = (*O)->GetNumberField(TEXT("x")); P->Z1 = (*O)->GetNumberField(TEXT("z")); P->SizeM = Size;
		P->Brush = MakeShared<FSlateBrush>();
		P->Brush->SetResourceObject(T);
		P->Brush->ImageSize = FVector2D(1024, 1024);
		Last = P;
		return Last;
	}

	// ---------------------------------------------------------------- a hole from above, its shots on it
	class SOTGHoleMap : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGHoleMap) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&, TSharedPtr<const FOTGHistoryRound> InR, int32 InHole, int32 InPick, TSharedPtr<const FHistPhoto> InPhoto)
		{
			R = InR; Hole = InHole; Pick = InPick; Photo = InPhoto;
			SetClipping(EWidgetClipping::ClipToBounds);
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(260, 420); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			// (the photo at Layer, the rest above it)
			const FHistPaint P0{ G, Out, Layer }, P{ G, Out, Layer + 1 };
			const FVector2D Size = G.GetLocalSize();
			if (!Photo.IsValid()) P0.Box(FVector2D(0, 0), Size, FLinearColor(0.05f, 0.12f, 0.07f, 0.65f));
			if (!R.IsValid() || !R->Holes.IsValidIndex(Hole)) return Layer + 4;
			const FOTGHistoryHole& H = R->Holes[Hole];
			// (the hole's frame: the tee at the bottom, the pin up the middle)
			const FVector2D Tee(H.Tee.X, H.Tee.Z), Pin(H.Pin.X, H.Pin.Z);
			FVector2D Up = (Pin - Tee).GetSafeNormal();
			if (Up.IsNearlyZero()) Up = FVector2D(0, 1);
			const FVector2D Rt(Up.Y, -Up.X);
			auto Frame = [&](const FVector3f& V) { const FVector2D D = FVector2D(V.X, V.Z) - Tee; return FVector2D(D | Rt, D | Up); };
			TArray<int32> Shots;
			FBox2D Box(ForceInit);
			Box += FVector2D(0, 0);
			Box += Frame(H.Pin);
			for (int32 i = 0; i < R->Shots.Num(); i++)
				if (R->Shots[i].Hole == Hole)
				{
					Shots.Add(i);
					for (const FVector3f& V : R->Shots[i].Points) Box += Frame(V);
					Box += Frame(R->Shots[i].Start);
					Box += Frame(R->Shots[i].Rest);
				}
			Box = Box.ExpandBy(25.0);
			// (across drawn up to 3 times wider than along: a hole is long and narrow, and the misses show -
			// but true to scale on the aerial photo, so each shot is where it really finished)
			const double K = FMath::Min((Size.Y - 20) / FMath::Max(1.0, Box.GetSize().Y), (Size.X - 20) / FMath::Max(1.0, Box.GetSize().X));
			const double KX = Photo.IsValid() ? K : FMath::Min(K * 3, (Size.X - 20) / FMath::Max(1.0, Box.GetSize().X));
			const FVector2D Mid((Box.Min.X + Box.Max.X) / 2, (Box.Min.Y + Box.Max.Y) / 2);
			auto At = [&](const FVector2D& F) { return Size / 2 + FVector2D((F.X - Mid.X) * KX, -(F.Y - Mid.Y) * K); };
			if (Photo.IsValid())
			{
				// (the photo turned so the tee's at the bottom: its top-left corner placed, the rest turned round it)
				const FVector2D Corner = At(Frame(FVector3f(Photo->X0, 0, Photo->Z1)));
				const float Px = float(Photo->SizeM * K);
				const float Angle = float(FMath::Atan2(-Up.X, Up.Y));
				FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Px, Px), FSlateLayoutTransform(FVector2f(Corner)), FSlateRenderTransform(FQuat2f(Angle)), FVector2f(0, 0)),
					Photo->Brush.Get(), ESlateDrawEffect::None, FLinearColor(0.72f, 0.72f, 0.72f, 1));
			}
			// (the green, round the pin; the tee; distance lines every 50 yards / metres from the tee)
			const double Step = otg::units::Metric() ? 50.0 : 45.72;
			for (double D = Step; D < H.LengthM + 30; D += Step)
			{
				const FVector2D A = At(FVector2D(Box.Min.X, D)), B = At(FVector2D(Box.Max.X, D));
				P.Lines({ FVector2f(A), FVector2f(B) }, HGrid);
				P.Words(FString::Printf(TEXT("%d"), FMath::RoundToInt(otg::units::DistanceValue(D))), FVector2D(4, A.Y - 14), HFaint, 8);
			}
			const FVector2D PinAt = At(Frame(H.Pin));
			P.Ring(PinAt, 13 * KX, 13 * K, FLinearColor(0.45f, 0.95f, 0.5f, 0.6f), 2);
			P.Box(PinAt - FVector2D(13 * KX * 0.7, 13 * K * 0.7), FVector2D(13 * KX * 1.4, 13 * K * 1.4), FLinearColor(0.3f, 0.8f, 0.35f, 0.18f));
			P.Lines({ FVector2f(PinAt), FVector2f(PinAt - FVector2D(0, 16)) }, Ink, 1.5f, 2);
			P.Box(PinAt - FVector2D(0, 16), FVector2D(8, 5), HBad, 2);
			P.Box(At(FVector2D(0, 0)) - FVector2D(5, 3), FVector2D(10, 6), FLinearColor(1, 1, 1, 0.5f));
			for (int32 i : Shots)
			{
				const FOTGHistoryShot& S = R->Shots[i];
				const FLinearColor C = R->Players.IsValidIndex(S.Player) ? R->Players[S.Player].Colour : HAmber;
				const bool bOn = i == Pick;
				TArray<FVector2f> Air, Roll;
				if (S.Points.Num() >= 2)
					for (int32 k = 0; k < S.Points.Num(); k++)
					{
						const bool bAir = S.CarryT >= 0 && S.Times.IsValidIndex(k) && S.Times[k] <= S.CarryT;
						const FVector2f Q(At(Frame(S.Points[k])));
						if (bAir) Air.Add(Q);
						else { if (!Roll.Num() && Air.Num()) Roll.Add(Air.Last()); Roll.Add(Q); }
					}
				else { Roll.Add(FVector2f(At(Frame(S.Start)))); Roll.Add(FVector2f(At(Frame(S.Rest)))); }
				P.Lines(Air, bOn ? Ink : C, bOn ? 3.f : 2.f, 1);
				P.Lines(Roll, bOn ? FLinearColor(1, 1, 1, 0.9f) : C * FLinearColor(1, 1, 1, 0.55f), bOn ? 2.f : 1.5f, 1);
				const FVector2D E = At(Frame(S.Rest));
				if (S.End == EOTGShotEnd::Water || S.End == EOTGShotEnd::Oob)
				{
					P.Lines({ FVector2f(E + FVector2D(-5, -5)), FVector2f(E + FVector2D(5, 5)) }, HBad, 2, 2);
					P.Lines({ FVector2f(E + FVector2D(-5, 5)), FVector2f(E + FVector2D(5, -5)) }, HBad, 2, 2);
				}
				else P.Dot(E, bOn ? 4.5f : 3.f, bOn ? Ink : C);
				if (!S.IsPutt()) P.Words(FString::FromInt(S.Stroke), E + FVector2D(6, -7), bOn ? Ink : Soft, 9);
			}
			return Layer + 5;
		}
	private:
		TSharedPtr<const FOTGHistoryRound> R;
		int32 Hole = 0, Pick = -1;
		TSharedPtr<const FHistPhoto> Photo;
	};

	// one number with its label, in a pill (as on Saved shots)
	TSharedRef<SWidget> HTile(const FString& Label, const FString& Value, const FString& Sub = FString(), const FLinearColor& ValueColour = Ink)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Caps(Label, 9)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Value, 17, ValueColour, "Bold")];
		if (!Sub.IsEmpty()) V->AddSlot().AutoHeight()[Text(Sub, 10, Dim)];
		return SNew(SBox).MinDesiredWidth(118)
			[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.3f)).Padding(FMargin(10, 6))[V]];
	}
	TSharedRef<SWidget> HSection(const FString& Title, const FString& About, const TSharedRef<SWidget>& Body)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Caps(Title, 11, Accent)];
		if (!About.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Para(About, 11, Dim)];
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Body];
		return SNew(SBox).Padding(FMargin(0, 0, 0, 18))[V];
	}

	// a stacked bar: the parts side by side, each as wide as its share
	TSharedRef<SWidget> HStack(const TArray<TTuple<FString, double, FLinearColor>>& Parts)
	{
		double Sum = 0;
		for (const auto& X : Parts) Sum += X.Get<1>();
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		TSharedRef<SWrapBox> Key = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(14, 4));
		for (const auto& X : Parts)
		{
			if (X.Get<1>() <= 0) continue;
			const FString Share = FString::Printf(TEXT("%d%%"), FMath::RoundToInt(100 * X.Get<1>() / FMath::Max(1e-9, Sum)));
			Bar->AddSlot().FillWidth(float(X.Get<1>()))
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(X.Get<2>()).Padding(FMargin(4, 3)).HAlign(HAlign_Center)
				[Text(X.Get<1>() / FMath::Max(1e-9, Sum) > 0.07 ? Share : FString(), 10, Ink, "Bold")]
			];
			Key->AddSlot()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(X.Get<2>())]]
				+ SHorizontalBox::Slot().AutoWidth()[Text(FString::Printf(TEXT("%s %s"), *X.Get<0>(), *Share), 11, Soft)]
			];
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(22)[Bar]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Key];
	}

	// A player's round, with its numbers
	struct FHistRow
	{
		TSharedPtr<const FOTGHistoryRound> R;
		FString Path;
		int64 Bytes = 0;
		int32 P = INDEX_NONE;
		FStats St;
	};

	TSharedRef<SWidget> HChart(const FString& Title, const FString& Value, const TSharedRef<SWidget>& Body)
	{
		return SNew(SBorder).BorderImage(InsetBrush()).Padding(FMargin(12, 10))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)[Caps(Title, 10)]
					+ SHorizontalBox::Slot().AutoWidth()[Text(Value, 12, Ink, "Bold")]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Body]
			];
	}
}

// ------------------------------------------------------------------ the page

// Aggregate by hole, so a partial round does not count as an 18-hole score.
TSharedRef<SWidget> SOTGMainMenu::HistoryOverview(const TArray<otg::history::FSaved>& All)
{
	TArray<FString> Keys;
	TMap<FString,FString> Names;
	for (const auto& S : All) for (const auto& P : S.Rec->Players)
		if (!Names.Contains(P.Key())) { Keys.Add(P.Key()); Names.Add(P.Key(),P.Name); }
	const FString Who = Names.Contains(HistoryPlayerKey) ? HistoryPlayerKey : Keys[0];
	auto Details = [this](int32 View, const FString& Path) {
		bHistoryOverview = false;
		HistoryCourse.Reset();
		HistoryView = View;
		HistoryPath = Path;
		HistoryConfirm = HistoryHole = HistoryRoundPlayer = 0;
		HistoryShot = -1;
		HistoryScroll.Reset();
		HistoryListScroll.Reset();
		Rebuild();
	};
	auto Rows = SNew(SVerticalBox);
	int32 Holes = 0, Over = 0, FW = 0, FWCount = 0, GIR = 0, GIRCount = 0;
	SOTGHistLine::FSeries Line;
	Line.Colour = otg::menu::Lime;
	Line.Width = 3;
	TArray<FString> Dates;
	for (const auto& S : All)
	{
		const auto& R = *S.Rec;
		const int32 P = R.PlayerOf(Who);
		if (P == INDEX_NONE || !R.HolesPlayed(P)) continue;
		const auto Stat = otg::history::Stats(R,P);
		if (!Stat.Holes) continue;
		Holes += Stat.Holes; Over += Stat.ToPar();
		FW += Stat.Fairways; FWCount += Stat.FairwayChances;
		GIR += Stat.Gir; GIRCount += Stat.GirChances;
		Line.Y.Insert(double(Stat.ToPar()) / Stat.Holes,0);
		Dates.Insert(R.Start.ToString(TEXT("%m/%d")),0);
		const FString Path = S.Path;
		const bool Installed = CourseList.ContainsByPredicate([&](const FOTGCourseInfo& C) { return C.Id == R.CourseId; });
		Rows->AddSlot().AutoHeight().Padding(0,0,0,8)
		[SNew(SButton).ButtonStyle(&RowStyle(false)).ContentPadding(FMargin(18,12))
			.OnClicked_Lambda([this,Details,Path,Who]() { HistoryPlayerKey = Who; Details(0,Path); return FReply::Handled(); })
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0,0,20,0)[Installed ? CourseThumb(R.CourseId,96,64) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(96))]
				+ SHorizontalBox::Slot().FillWidth(2).VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(18,"Bold")).Text(FText::FromString(R.CourseName)).ColorAndOpacity(Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(R.Start.ToString(TEXT("%m/%d/%Y")),15,Dim)]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(R.FormatName,15)]
				+ SHorizontalBox::Slot().FillWidth(.75f).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d / %d holes"),Stat.Holes,R.HolesPlanned),15,Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d  (%s)"),R.Strokes(P),*HToPar(Stat.ToPar())),18,otg::menu::Lime,"Bold")]]];
		if (Dates.Num() == 10) break;
	}
	auto Metric = [](const FString& Label, const FString& Value) {
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Label,15,Dim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[Text(Value,29,Ink,"Bold")];
	};
	TArray<SOTGHistLine::FSeries> Lines{Line};
	auto Stats = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,24)[Metric(TEXT("Holes played"),FString::FromInt(Holes))]
			+ SVerticalBox::Slot().AutoHeight()[Metric(TEXT("Fairways hit"),HPct(FW,FWCount))]]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,24)[Metric(TEXT("Score to par per hole"),Holes ? FString::Printf(TEXT("%+.2f"),double(Over)/Holes) : FString(TEXT("-")))]
			+ SVerticalBox::Slot().AutoHeight()[Metric(TEXT("Greens in regulation"),HPct(GIR,GIRCount))]]
		+ SHorizontalBox::Slot().FillWidth(2.1f)
		[Dates.Num()>1 ? HChart(TEXT("Score to par per hole"),FString::Printf(TEXT("Last %d rounds"),Dates.Num()),
			SNew(SOTGHistLine, Lines, Dates, [](double V) { return HToParF(V); },155)) :
			StaticCastSharedRef<SWidget>(Para(TEXT("Play another round to see your scoring trend.")))];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0,10,0,26)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(TEXT("History"))).Font(otg::menu::Display(42)).ColorAndOpacity(Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,20,0)[SNew(SBox).MinDesiredWidth(200)
				[Dropdown(Keys,Who,[Names](const FString& Key) { return Names.FindRef(Key); },[this](const FString& Key) { HistoryPlayerKey=Key; Rebuild(); },16)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[otg::menu::Action(TEXT("Trends and stats"),[this,Who,Details]() { HistoryPlayerKey=Who; Details(1,FString()); },false,15)]]
		+ SVerticalBox::Slot().AutoHeight()[Card(Stats,FMargin(32,24))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0,24,0,15)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[Text(TEXT("Recent rounds"),21,Ink,"Bold")]
			+ SHorizontalBox::Slot().AutoWidth()[Ghost(TEXT("View all and export"),[this,Details]() { HistoryPlayerKey.Reset(); Details(0,FString()); },16)]]
		+ SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot()[Rows]];
}

TSharedRef<SWidget> SOTGMainMenu::HistoryPage()
{
	const TArray<otg::history::FSaved> All = otg::history::List();
	if (bModern && bHistoryOverview && All.ContainsByPredicate([](const auto& S) { return !S.Rec->Players.IsEmpty(); }))
		return HistoryOverview(All);
	int64 AllBytes = 0;
	for (const otg::history::FSaved& S : All) AllBytes += S.Bytes;
	// (the players and courses there are, for the filters: most rounds first)
	TMap<FString, FString> PlayerNames, CourseNames;
	TMap<FString, int32> PlayerRounds, CourseRounds;
	for (const otg::history::FSaved& S : All)
	{
		for (const FOTGHistoryPlayer& P : S.Rec->Players) { PlayerNames.Add(P.Key(), P.Name); PlayerRounds.FindOrAdd(P.Key())++; }
		CourseNames.Add(S.Rec->CourseId, S.Rec->CourseName);
		CourseRounds.FindOrAdd(S.Rec->CourseId)++;
	}
	if (!HistoryPlayerKey.IsEmpty() && !PlayerNames.Contains(HistoryPlayerKey)) HistoryPlayerKey.Reset();
	if (!HistoryCourse.IsEmpty() && !CourseNames.Contains(HistoryCourse)) HistoryCourse.Reset();
	TArray<otg::history::FSaved> Shown;
	for (const otg::history::FSaved& S : All)
		if ((HistoryPlayerKey.IsEmpty() || S.Rec->PlayerOf(HistoryPlayerKey) != INDEX_NONE) && (HistoryCourse.IsEmpty() || S.Rec->CourseId == HistoryCourse)) Shown.Add(S);
	HistoryTicked = HistoryTicked.Intersect(TSet<FString>([&]() { TArray<FString> P; for (const auto& S : All) P.Add(S.Path); return P; }()));

	TSharedRef<SWidget> Head = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("History"))).Font(bModern ? otg::menu::Display(34) : Font(22,"Bold")).ColorAndOpacity(Ink)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Para(All.Num()
				? FString::Printf(TEXT("%d round%s kept, %s on disk in all (about %s a round). Every round is kept as you play it, a hole at a time."), All.Num(), All.Num() == 1 ? TEXT("") : TEXT("s"), *HSized(AllBytes), *HSized(AllBytes / All.Num()))
				: FString(TEXT("Every round you play is kept here as you play it, a hole at a time: scores, stats and every shot.")), 13, Dim)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[bModern && All.Num() ? Ghost(TEXT("Overview"),[this]() { bHistoryOverview = true; Rebuild(); },15) : SNullWidget::NullWidget]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Open the folder"), []() { IFileManager::Get().MakeDirectory(*otg::history::Folder(), true); FPlatformProcess::ExploreFolder(*otg::history::Folder()); }, 13)];
	// (exporting: the rounds as the filters show them, in the format picked)
	TSharedRef<SWidget> Export = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Caps(TEXT("Export"), 10)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
		[
			SNew(SBox).MinDesiredWidth(250)[otg::ui::Dropdown(HistoryExportKinds(), HistoryExportKind, [](const FString& K) { return HistoryExportLabel(K); },
				[this](const FString& K) { HistoryExportKind = K; HistoryExportNote.Empty(); Rebuild(); }, 13)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).IsEnabled(Shown.Num() > 0).ToolTipText(FText::FromString(TEXT("The rounds in the list, as filtered by player and course, saved in Documents\\OpenTeeGolf\\Exports")))
			[Button(FString::Printf(TEXT("Export %d round%s"), Shown.Num(), Shown.Num() == 1 ? TEXT("") : TEXT("s")), [this, Shown]() { ExportHistory(Shown, HistoryExportKind, HistoryExportNote); Rebuild(); }, 13)]
		]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Para(HistoryExportNote, 12, Dim)];
	if (!All.Num())
	{
		// (no rounds: the range's games, if there are any, under the note)
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Head]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Card(Para(TEXT("No rounds yet. Play a round on any course - on your own, with friends or online - and it shows up here with its scorecard, your stats and every shot. A round takes about 10 KB."))) ];
		if (otg::gamehistory::List().Num()) V->AddSlot().FillHeight(1)[SNew(SScrollBox) + SScrollBox::Slot()[Card(HistoryGames(FString()))]];
		return V;
	}

	// the filters, and the view
	TArray<FString> PlayerKeys = { FString() }, CourseIds = { FString() };
	{
		TArray<FString> K; PlayerNames.GetKeys(K);
		K.Sort([&](const FString& A, const FString& B) { return PlayerRounds[A] > PlayerRounds[B]; });
		PlayerKeys.Append(K);
		TArray<FString> C; CourseNames.GetKeys(C);
		C.Sort([&](const FString& A, const FString& B) { return CourseNames[A] < CourseNames[B]; });
		CourseIds.Append(C);
	}
	TSharedRef<SHorizontalBox> Filters = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Caps(TEXT("Player"), 10)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)
		[
			SNew(SBox).MinDesiredWidth(170)[otg::ui::Dropdown(PlayerKeys, HistoryPlayerKey,
				[PlayerNames, PlayerRounds](const FString& K) { return K.IsEmpty() ? FString(TEXT("Everyone")) : FString::Printf(TEXT("%s (%d)"), *PlayerNames[K], PlayerRounds[K]); },
				[this](const FString& K) { HistoryPlayerKey = K; HistoryConfirm = 0; Rebuild(); }, 13)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Caps(TEXT("Course"), 10)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)
		[
			SNew(SBox).MinDesiredWidth(200)[otg::ui::Dropdown(CourseIds, HistoryCourse,
				[CourseNames, CourseRounds](const FString& K) { return K.IsEmpty() ? FString(TEXT("All courses")) : FString::Printf(TEXT("%s (%d)"), *CourseNames[K], CourseRounds[K]); },
				[this](const FString& K) { HistoryCourse = K; HistoryConfirm = 0; HistoryHole = 0; Rebuild(); }, 13)]
		]
		+ SHorizontalBox::Slot().FillWidth(1)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Chip(TEXT("Rounds"), [this]() { HistoryView = 0; Rebuild(); }, HistoryView == 0)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Chip(TEXT("Trends and stats"), [this]() { HistoryView = 1; Rebuild(); }, HistoryView == 1)]
		+ SHorizontalBox::Slot().AutoWidth()[otg::addons::On(TEXT("games")) ? StaticCastSharedRef<SWidget>(Chip(TEXT("Range games"), [this]() { HistoryView = 2; HistoryConfirm = 0; Rebuild(); }, HistoryView == 2)) : SNullWidget::NullWidget];

	// the list: newest first, each with a tick box (to delete several)
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	if (!Shown.ContainsByPredicate([&](const otg::history::FSaved& S) { return S.Path == HistoryPath; })) HistoryPath = Shown.Num() ? Shown[0].Path : FString();
	int64 TickedBytes = 0;
	for (const otg::history::FSaved& S : All) if (HistoryTicked.Contains(S.Path)) TickedBytes += S.Bytes;
	for (const otg::history::FSaved& S : Shown)
	{
		const FOTGHistoryRound& R = *S.Rec;
		const bool bOn = S.Path == HistoryPath && HistoryView == 0;
		const FString Path = S.Path;
		// (the score: the filtered player's, or everyone's)
		FString Scores;
		for (int32 p = 0; p < R.Players.Num(); p++)
		{
			if (!HistoryPlayerKey.IsEmpty() && R.Players[p].Key() != HistoryPlayerKey) continue;
			if (!R.HolesPlayed(p)) continue;
			if (!Scores.IsEmpty()) Scores += TEXT("   ");
			Scores += FString::Printf(TEXT("%s%d (%s)"), R.Players.Num() > 1 && HistoryPlayerKey.IsEmpty() ? *(R.Players[p].Name + TEXT(" ")) : TEXT(""), R.Strokes(p), *HToPar(R.Strokes(p) - R.Par(p)));
		}
		const int32 Played = R.Holes.Num();
		const FString Sub = FString::Printf(TEXT("%s  ·  %s  ·  %s%s  ·  %s"), *R.WhenText(true), *R.FormatName, Played == R.HolesPlanned ? *FString::Printf(TEXT("%d holes"), Played) : *FString::Printf(TEXT("%d of %d holes"), Played, R.HolesPlanned),
			R.bOnline ? TEXT("  ·  online") : TEXT(""), *HSized(S.Bytes));
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
			[otg::ui::Check(FString(), HistoryTicked.Contains(Path), [this, Path](bool b) { if (b) HistoryTicked.Add(Path); else HistoryTicked.Remove(Path); HistoryConfirm = 0; Rebuild(); })]
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SButton).ButtonStyle(&RowStyle(bOn)).ContentPadding(FMargin(12, 7))
				.OnClicked_Lambda([this, Path]() { HistoryPath = Path; HistoryView = 0; HistoryConfirm = 0; HistoryHole = 0; HistoryShot = -1; Rebuild(); return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1)[Text(R.CourseName, 14, Ink, "Bold")]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[Text(Scores, 13, Accent, "Bold")]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(Sub, 11, Dim)]
				]
			]
		];
	}
	// (deleting several)
	TSharedRef<SVerticalBox> Many = SNew(SVerticalBox);
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		bool bAllTicked = Shown.Num() > 0;
		for (const auto& S : Shown) bAllTicked &= HistoryTicked.Contains(S.Path);
		TArray<FString> ShownPaths;
		for (const auto& S : Shown) ShownPaths.Add(S.Path);
		int32 Hidden = 0;
		for (const FString& P : HistoryTicked) if (!ShownPaths.Contains(P)) Hidden++;
		const FString HiddenTicked = Hidden ? FString::Printf(TEXT(" (%d not in the list as filtered)"), Hidden) : FString();
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
			[otg::ui::Check(FString::Printf(TEXT("Tick all %d shown"), Shown.Num()), bAllTicked, [this, ShownPaths](bool b) { for (const FString& P : ShownPaths) { if (b) HistoryTicked.Add(P); else HistoryTicked.Remove(P); } HistoryConfirm = 0; Rebuild(); }, 12)];
		if (HistoryTicked.Num())
		{
			if (HistoryConfirm != 2)
				Row->AddSlot().AutoWidth()[Button(FString::Printf(TEXT("Delete the %d ticked (%s)"), HistoryTicked.Num(), *HSized(TickedBytes)), [this]() { HistoryConfirm = 2; Rebuild(); }, 12)];
			else
			{
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(FString::Printf(TEXT("Delete %d round%s for good%s?"), HistoryTicked.Num(), HistoryTicked.Num() == 1 ? TEXT("") : TEXT("s"), *HiddenTicked), 12, Soft)];
				Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Yes, delete"), [this]() { for (const FString& P : HistoryTicked) otg::history::Delete(P); HistoryTicked.Reset(); HistoryConfirm = 0; Rebuild(); }, 12)];
				Row->AddSlot().AutoWidth()[Button(TEXT("Keep them"), [this]() { HistoryConfirm = 0; Rebuild(); }, 12)];
			}
		}
		Many->AddSlot().AutoHeight()[Row];
	}

	TSharedRef<SWidget> Right = SNullWidget::NullWidget;
	if (HistoryView == 1) Right = HistoryTrends(Shown);
	else if (HistoryView == 2) Right = HistoryGames(HistoryPlayerKey.IsEmpty() ? FString() : PlayerNames.FindRef(HistoryPlayerKey));
	else
		for (const otg::history::FSaved& S : Shown)
			if (S.Path == HistoryPath) { Right = HistoryRound(S.Rec, S.Path, S.Bytes); break; }

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Head]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Export]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Filters]
		+ SVerticalBox::Slot().FillHeight(1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.32f).Padding(0, 0, 12, 0)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Many]
				+ SVerticalBox::Slot().FillHeight(1)[SAssignNew(HistoryListScroll, SScrollBox) + SScrollBox::Slot()[List]]
			]
			+ SHorizontalBox::Slot().FillWidth(0.68f)[SAssignNew(HistoryScroll, SScrollBox) + SScrollBox::Slot()[Card(Right)]]
		];
}

// ------------------------------------------------------------------ the range's games

// Every game played on the range (and golf bocce on a course): for each game its count, the best and
// the average, then the games newest first. A player picked in the filter: the games they played (and
// those played on your own)
TSharedRef<SWidget> SOTGMainMenu::HistoryGames(const FString& PlayerName)
{
	TArray<FOTGGameRecord> Games = otg::gamehistory::List();
	if (!PlayerName.IsEmpty())
		Games.RemoveAll([&PlayerName](const FOTGGameRecord& G) {
			return G.Players.Num() > 1 && !G.Players.ContainsByPredicate([&PlayerName](const FOTGGameRecord::FPlayer& P) { return P.Name == PlayerName; });
		});
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Range games"), 22, Ink, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 14)[Para(TEXT("Every game on the Practice page - target practice to sink the boats - keeps its result here when it finishes."), 12, Dim)];
	if (!Games.Num())
	{
		V->AddSlot().AutoHeight()[Para(PlayerName.IsEmpty() ? TEXT("No games yet: start one from the Practice page.") : TEXT("No games for this player yet."), 13)];
		return V;
	}
	static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
	auto When = [](const FDateTime& D) { return FString::Printf(TEXT("%d %s %d, %02d:%02d"), D.GetDay(), Months[FMath::Clamp(D.GetMonth() - 1, 0, 11)], D.GetYear(), D.GetHour(), D.GetMinute()); };
	auto Far = [](double M, bool bLong) { return M < 0 ? FString(TEXT("-")) : M < 20 && !bLong ? otg::units::Short(M) : otg::units::Distance(M); };
	// (who won most, of the games played by more than one)
	auto MostWins = [](const TArray<const FOTGGameRecord*>& Of, int32& Wins) {
		TMap<FString, int32> N;
		for (const FOTGGameRecord* G : Of) if (G->Players.IsValidIndex(G->Winner)) N.FindOrAdd(G->Players[G->Winner].Name)++;
		FString Best;
		Wins = 0;
		for (const TPair<FString, int32>& W : N) if (W.Value > Wins) { Wins = W.Value; Best = W.Key; }
		return Best;
	};
	const TCHAR* Kinds[] = { TEXT("targets"), TEXT("closest"), TEXT("long"), TEXT("bocce"), TEXT("knock"), TEXT("balloons"), TEXT("hoops"), TEXT("boats"), TEXT("twentyone") };
	for (const TCHAR* K : Kinds)
	{
		TArray<const FOTGGameRecord*> Of;
		for (const FOTGGameRecord& G : Games) if (G.Kind == K) Of.Add(&G);
		if (!Of.Num()) continue;
		TSharedRef<SWrapBox> Tiles = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8));
		auto Add = [&Tiles](const FString& L, const FString& Val, const FString& Sub = FString(), const FLinearColor& C = Ink) { Tiles->AddSlot()[HTile(L, Val, Sub, C)]; };
		Add(TEXT("Games"), FString::FromInt(Of.Num()), When(Of[0]->When).LeftChop(7));
		const FString Kind = K;
		const bool bPoints = Kind == TEXT("targets") || Kind == TEXT("knock") || Kind == TEXT("balloons") || Kind == TEXT("hoops") || Kind == TEXT("boats");
		if (bPoints)
		{
			int32 Best = 0, Sum = 0, Extra = 0, Extra2 = 0;
			for (const FOTGGameRecord* G : Of)
			{
				const int32 P = G->Players.Num() ? G->Players[0].Score : 0;
				Best = FMath::Max(Best, P); Sum += P;
				Extra += Kind == TEXT("knock") ? G->Blocks : G->Bullseyes;
				Extra2 += G->Cleared;
			}
			Add(TEXT("Best"), FString::Printf(TEXT("%d"), Best), TEXT("points"), Gold);
			Add(TEXT("Average"), FString::Printf(TEXT("%.0f"), double(Sum) / Of.Num()), TEXT("points a game"));
			if (Kind == TEXT("knock"))
			{
				Add(TEXT("Blocks down"), FString::FromInt(Extra), FString::Printf(TEXT("%.1f a game"), double(Extra) / Of.Num()));
				Add(TEXT("Knocked down"), FString::FromInt(Extra2), TEXT("whole structures"));
			}
			else if (Kind == TEXT("targets")) Add(TEXT("Bullseyes"), FString::FromInt(Extra), FString::Printf(TEXT("%.1f a game"), double(Extra) / Of.Num()));
			else
			{
				int32 Met = 0;
				for (const FOTGGameRecord* G : Of) Met += G->Blocks;
				Add(Kind == TEXT("balloons") ? TEXT("Popped") : Kind == TEXT("hoops") ? TEXT("Through") : TEXT("Sunk"), FString::FromInt(Met), FString::Printf(TEXT("%.1f a game"), double(Met) / Of.Num()));
			}
		}
		else if (Kind == TEXT("closest") || Kind == TEXT("long"))
		{
			const bool bLong = Kind == TEXT("long");
			double Best = -1, Sum = 0;
			int32 N = 0;
			for (const FOTGGameRecord* G : Of)
				for (const FOTGGameRecord::FPlayer& P : G->Players)
				{
					if (!PlayerName.IsEmpty() && G->Players.Num() > 1 && P.Name != PlayerName) continue;
					if (P.BestM < 0) continue;
					if (Best < 0 || (bLong ? P.BestM > Best : P.BestM < Best)) Best = P.BestM;
					Sum += P.BestM; N++;
				}
			Add(bLong ? TEXT("Longest") : TEXT("Closest"), Far(Best, bLong), TEXT("ever"), Gold);
			Add(TEXT("Average"), N ? Far(Sum / N, bLong) : FString(TEXT("-")), bLong ? TEXT("best ball a game") : TEXT("closest ball a game"));
		}
		else if (Kind == TEXT("twentyone"))
		{
			int32 Made = 0;
			for (const FOTGGameRecord* G : Of) for (const FOTGGameRecord::FPlayer& P : G->Players) if (P.Score == 21) { Made++; break; }
			Add(TEXT("Made 21"), FString::FromInt(Made), FString::Printf(TEXT("of %d game%s"), Of.Num(), Of.Num() == 1 ? TEXT("") : TEXT("s")));
		}
		else
		{
			int32 Ends = 0;
			for (const FOTGGameRecord* G : Of) Ends += G->Ends;
			Add(TEXT("Ends"), FString::Printf(TEXT("%.1f"), double(Ends) / Of.Num()), TEXT("a game"));
		}
		if (!bPoints)
		{
			int32 Wins = 0;
			const FString Who = MostWins(Of, Wins);
			if (Wins) Add(TEXT("Most wins"), Who, FString::Printf(TEXT("%d win%s"), Wins, Wins == 1 ? TEXT("") : TEXT("s")));
		}
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[HSection(Of[0]->Title, FString(), Tiles)];
	}
	// the games, newest first
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (int32 i = 0; i < FMath::Min(Games.Num(), 60); i++)
	{
		const FOTGGameRecord& G = Games[i];
		const FString Sub = When(G.When) + TEXT("  ·  ") + G.Describe + (G.Where.IsEmpty() ? FString() : TEXT("  ·  ") + G.Where);
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(G.Title, 14, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight()[Text(Sub, 11, Dim)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
			[
				Text(G.Result() + (G.bNewBest ? TEXT("  ·  new best") : TEXT("")), 14, G.bNewBest ? Gold : Ink, "Bold")
			]
		];
	}
	V->AddSlot().AutoHeight()[HSection(TEXT("Games played"), Games.Num() > 60 ? FString(TEXT("The latest 60")) : FString(), List)];
	// (clearing them all, asked first)
	TSharedRef<SHorizontalBox> Clear = SNew(SHorizontalBox);
	if (HistoryConfirm != 3) Clear->AddSlot().AutoWidth()[Button(TEXT("Clear the range games"), [this]() { HistoryConfirm = 3; Rebuild(); }, 12)];
	else
	{
		Clear->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(TEXT("Clear every range game for good (rounds are kept)?"), 12, Soft)];
		Clear->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Yes, clear them"), [this]() { otg::gamehistory::Clear(); HistoryConfirm = 0; Rebuild(); }, 12)];
		Clear->AddSlot().AutoWidth()[Button(TEXT("Keep them"), [this]() { HistoryConfirm = 0; Rebuild(); }, 12)];
	}
	V->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Clear];
	return V;
}

// ------------------------------------------------------------------ a round

TSharedRef<SWidget> SOTGMainMenu::HistoryRound(TSharedPtr<const FOTGHistoryRound> RP, const FString& Path, int64 Bytes)
{
	const FOTGHistoryRound& R = *RP;
	// whose numbers: the filtered player, or the one picked
	int32 P = HistoryPlayerKey.IsEmpty() ? INDEX_NONE : R.PlayerOf(HistoryPlayerKey);
	if (P == INDEX_NONE) P = FMath::Clamp(HistoryRoundPlayer, 0, FMath::Max(0, R.Players.Num() - 1));
	const FStats St = otg::history::Stats(R, P);
	const FTimespan Took = R.End - R.Start;
	TArray<FString> Bits = { R.WhenText(true) };
	if (Took.GetTotalMinutes() >= 1) Bits.Add(FString::Printf(TEXT("%dh %02dm"), int32(Took.GetTotalHours()), Took.GetMinutes()));
	Bits.Add(R.FormatName + (R.bHandicaps ? TEXT(" with handicaps") : TEXT("")));
	Bits.Add(FString::Printf(TEXT("%s tees, %s pins"), *R.Tee, *R.Pin));
	if (!R.WeatherLabel.IsEmpty()) Bits.Add(FString::Printf(TEXT("%s, wind %s, %s"), *R.WeatherLabel, R.WindMph < 0.5 ? TEXT("calm") : *otg::units::Speed(R.WindMph), *otg::units::Temperature(R.TempC)));
	if (R.bOnline) Bits.Add(TEXT("online"));
	if (R.bAutoPutt) Bits.Add(TEXT("auto-putt"));
	if (R.bGimmes) Bits.Add(TEXT("gimmes"));
	if (R.bBoost) Bits.Add(TEXT("club boost on"));
	if (!R.bFinished) Bits.Add(FString::Printf(TEXT("left after %d of %d holes"), R.Holes.Num(), R.HolesPlanned));
	Bits.Add(HSized(Bytes));

	TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(R.CourseName, 20, Ink, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 12)[Para(FString::Join(Bits, TEXT("  ·  ")), 12, Dim)];

	// the scorecard: nine holes a block, a total for each and for the round
	{
		TSharedRef<SVerticalBox> Card_ = SNew(SVerticalBox);
		const int32 NH = R.Holes.Num();
		bool bMulls = false;   // (any mulligans: the key says what the M is, and the holes are wide enough for it)
		for (const FOTGHistoryHole& X : R.Holes) for (const FOTGHistoryScore& Sc : X.Scores) bMulls |= Sc.Mulligans > 0;
		const float HoleW = bMulls ? 50 : 38;
		auto Cell = [](const FString& S, float W, const FLinearColor& Fill, const FLinearColor& Ink_, bool bBold = false) {
			return SNew(SBox).WidthOverride(W).HeightOverride(26).Padding(1)
				[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Fill).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(S, 12, Ink_, bBold ? "Bold" : "Regular")]];
		};
		for (int32 b = 0; b < NH; b += 9)
		{
			const int32 e = FMath::Min(NH, b + 9);
			const bool bLast = e == NH;
			auto RowOf = [&](const FString& Name, TFunction<TSharedRef<SWidget>(int32)> Each, const TSharedRef<SWidget>& Sum, const TSharedRef<SWidget>& Total) {
				TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
				Row->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(110).VAlign(VAlign_Center)[Text(Name, 12, Soft)]];
				for (int32 h = b; h < e; h++) Row->AddSlot().AutoWidth()[Each(h)];
				Row->AddSlot().AutoWidth()[Sum];
				if (bLast && NH > 9) Row->AddSlot().AutoWidth()[Total];
				Card_->AddSlot().AutoHeight()[Row];
			};
			const FLinearColor Head_(1, 1, 1, 0.08f), None(0, 0, 0, 0);
			int32 ParB = 0, LenB = 0, ParAll = 0, LenAll = 0;
			for (int32 h = 0; h < NH; h++) { ParAll += R.Holes[h].Par; LenAll += FMath::RoundToInt(otg::units::DistanceValue(R.Holes[h].LengthM)); if (h >= b && h < e) { ParB += R.Holes[h].Par; LenB += FMath::RoundToInt(otg::units::DistanceValue(R.Holes[h].LengthM)); } }
			const FString SumName = NH <= 9 ? TEXT("Total") : b == 0 ? TEXT("Out") : TEXT("In");
			RowOf(TEXT("Hole"), [&](int32 h) { return StaticCastSharedRef<SWidget>(Cell(FString::FromInt(R.Holes[h].Number), HoleW, Head_, Ink, true)); }, Cell(SumName, 50, Head_, Ink, true), Cell(TEXT("Total"), 84, Head_, Ink, true));
			RowOf(otg::units::Metric() ? TEXT("Metres") : TEXT("Yards"), [&](int32 h) { return StaticCastSharedRef<SWidget>(Cell(FString::FromInt(FMath::RoundToInt(otg::units::DistanceValue(R.Holes[h].LengthM))), HoleW, None, Dim)); }, Cell(FString::FromInt(LenB), 50, None, Dim), Cell(FString::FromInt(LenAll), 84, None, Dim));
			RowOf(TEXT("Par"), [&](int32 h) { return StaticCastSharedRef<SWidget>(Cell(FString::FromInt(R.Holes[h].Par), HoleW, None, Soft)); }, Cell(FString::FromInt(ParB), 50, None, Soft), Cell(FString::FromInt(ParAll), 84, None, Soft));
			for (int32 p = 0; p < R.Players.Num(); p++)
			{
				int32 SB = 0, SA = 0, PB = 0, PA = 0;
				for (int32 h = 0; h < NH; h++)
				{
					const FOTGHistoryScore& Sc = R.Holes[h].Scores.IsValidIndex(p) ? R.Holes[h].Scores[p] : FOTGHistoryScore();
					if (Sc.Strokes < 0) continue;
					SA += Sc.Strokes; PA += R.Holes[h].Par;
					if (h >= b && h < e) { SB += Sc.Strokes; PB += R.Holes[h].Par; }
				}
				RowOf(R.Players[p].Name, [&](int32 h) {
					const FOTGHistoryScore& Sc = R.Holes[h].Scores.IsValidIndex(p) ? R.Holes[h].Scores[p] : FOTGHistoryScore();
					if (Sc.Strokes < 0) return StaticCastSharedRef<SWidget>(Cell(TEXT("-"), HoleW, None, Dim));
					const FString Score = FString::FromInt(Sc.Strokes) + (Sc.bPicked ? TEXT("*") : TEXT(""));
					const FLinearColor Fill = HScoreColour(Sc.Strokes - R.Holes[h].Par);
					if (!Sc.Mulligans) return StaticCastSharedRef<SWidget>(Cell(Score, HoleW, Fill, Ink, true));
					// (a mulligan taken: a small M beside the score)
					return StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(HoleW).HeightOverride(26).Padding(1)
						[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Fill).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
							[SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth()[Text(Score, 12, Ink, "Bold")]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(1, 0, 0, 0)[Text(Sc.Mulligans > 1 ? FString::Printf(TEXT("M%d"), Sc.Mulligans) : FString(TEXT("M")), 7, Ink, "Bold")]]]);
				}, Cell(PB ? FString::FromInt(SB) : FString(TEXT("-")), 50, Head_, Ink, true), Cell(PA ? FString::Printf(TEXT("%d (%s)"), SA, *HToPar(SA - PA)) : FString(TEXT("-")), 84, Head_, Accent, true));
				// (the picked player's putts under their score)
				if (p == P && R.Players.Num() >= 1)
				{
					int32 PtB = 0, PtA = 0;
					for (int32 h = 0; h < NH; h++) { const int32 Pt = R.Holes[h].Scores.IsValidIndex(p) ? R.Holes[h].Scores[p].Putts : -1; if (Pt > 0) { PtA += Pt; if (h >= b && h < e) PtB += Pt; } }
					RowOf(TEXT("   putts"), [&](int32 h) { const int32 Pt = R.Holes[h].Scores.IsValidIndex(p) ? R.Holes[h].Scores[p].Putts : -1; return StaticCastSharedRef<SWidget>(Cell(Pt >= 0 ? FString::FromInt(Pt) : FString(), HoleW, None, Dim)); },
						Cell(FString::FromInt(PtB), 50, None, Dim), Cell(FString::FromInt(PtA), 84, None, Dim));
				}
			}
			Card_->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SBox).HeightOverride(1)];
		}
		TSharedRef<SWrapBox> Key = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(12, 4));
		const TPair<const TCHAR*, int32> Keys[] = { { TEXT("Eagle or better"), -2 }, { TEXT("Birdie"), -1 }, { TEXT("Bogey"), 1 }, { TEXT("Double or worse"), 2 } };
		for (const auto& K : Keys)
			Key->AddSlot()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)[SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(HScoreColour(K.Value))]]
				+ SHorizontalBox::Slot().AutoWidth()[Text(K.Key, 10, Dim)]];
		Key->AddSlot()[Text(TEXT("*  picked up"), 10, Dim)];
		if (bMulls) Key->AddSlot()[Text(TEXT("M  mulligan taken"), 10, Dim)];
		V->AddSlot().AutoHeight()[HSection(TEXT("Scorecard"), FString(), SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[SNew(SScrollBox).Orientation(Orient_Horizontal) + SScrollBox::Slot()[Card_]] + SVerticalBox::Slot().AutoHeight()[Key])];
	}

	// whose numbers (several players: chips)
	if (R.Players.Num() > 1 && HistoryPlayerKey.IsEmpty())
	{
		TSharedRef<SHorizontalBox> Who = SNew(SHorizontalBox);
		for (int32 p = 0; p < R.Players.Num(); p++)
			Who->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Chip(R.Players[p].Name, [this, p]() { HistoryRoundPlayer = p; HistoryShot = -1; Rebuild(); }, p == P, R.Players[p].Colour)];
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Who];
	}

	// A selected shot, or up to three shots that cost this player the most strokes.
	auto Practice = [this, RP](TArray<int32> Picks) {
		if (!otg::drills::Open(Courses(), RP, MoveTemp(Picks)))
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(TEXT("This course isn't available. Rebuild it before practicing its shots.")));
	};
	TMap<int32, double> Gained;
	otg::history::ShotsGained(R, P, Gained);
	const auto Misses = otg::drills::MissesFor(R, Gained);
	if (Misses.Num())
	{
		TArray<FString> Summary;
		for (int32 Id : Misses)
		{
			const auto& S = R.Shots[Id];
			Summary.Add(FString::Printf(TEXT("Hole %d  %s  (%.2f lost)"), R.Holes[S.Hole].Number, *otg::history::ClubName(S.Club), -Gained[Id]));
		}
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Practice my misses"), [Practice, Misses]() { Practice(Misses); }, 13, true)]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10, 0)[Para(TEXT("Five tries each  /  ") + FString::Join(Summary, TEXT("   /   ")), 11, Dim)]];
	}

	// the numbers
	if (R.Players.IsValidIndex(P) && St.Holes)
	{
		const FString Name = R.Players[P].Name;
		TSharedRef<SWrapBox> Nums = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
		auto Add = [&](const FString& L, const FString& Vv, const FString& Sub = FString(), const FLinearColor& C = Ink) { Nums->AddSlot()[HTile(L, Vv, Sub, C)]; };
		Add(TEXT("Score"), FString::Printf(TEXT("%d"), St.Strokes), FString::Printf(TEXT("%s, %d holes"), *HToPar(St.ToPar()), St.Holes), Accent);
		if (St.FairwayChances) Add(TEXT("Fairways"), FString::Printf(TEXT("%d / %d"), St.Fairways, St.FairwayChances), FString::Printf(TEXT("%s  ·  %dL %dR"), *HPct(St.Fairways, St.FairwayChances), St.MissLeft, St.MissRight));
		if (St.GirChances) Add(TEXT("Greens (GIR)"), FString::Printf(TEXT("%d / %d"), St.Gir, St.GirChances), HPct(St.Gir, St.GirChances));
		if (St.PuttHoles) Add(TEXT("Putts"), FString::FromInt(St.Putts), St.Gir ? FString::Printf(TEXT("%.2f a green hit"), double(St.PuttsOnGir) / St.Gir) : FString::Printf(TEXT("%.1f a hole"), double(St.Putts) / St.PuttHoles));
		if (St.PuttHoles) Add(TEXT("1 / 3-putts"), FString::Printf(TEXT("%d / %d"), St.OnePutts, St.ThreePutts));
		if (St.ScrambleChances) Add(TEXT("Scrambling"), FString::Printf(TEXT("%d / %d"), St.Scrambles, St.ScrambleChances), HPct(St.Scrambles, St.ScrambleChances));
		if (St.SandChances) Add(TEXT("Sand saves"), FString::Printf(TEXT("%d / %d"), St.SandSaves, St.SandChances), HPct(St.SandSaves, St.SandChances));
		Add(TEXT("Penalties"), FString::FromInt(St.Penalties), FString(), St.Penalties ? HBad : Ink);
		if (St.Drives) Add(TEXT("Driving"), otg::units::Distance(St.DriveSum / St.Drives), FString::Printf(TEXT("longest %s"), *otg::units::Distance(St.LongestDrive)));
		if (St.Approaches) Add(TEXT("Approach proximity"), otg::units::Short(St.ProxSum / St.Approaches), FString::Printf(TEXT("closest %s"), *otg::units::Short(St.ClosestApproach)));
		if (St.LongestPutt > 0) Add(TEXT("Longest putt holed"), otg::units::Short(St.LongestPutt));
		for (int32 k = 0; k < 3; k++) if (St.ParCount[k]) Add(FString::Printf(TEXT("Par %ds"), k + 3), FString::Printf(TEXT("%.2f"), double(St.ParToPar[k]) / St.ParCount[k] + k + 3), FString::Printf(TEXT("%s a hole, %d played"), *HToParF(double(St.ParToPar[k]) / St.ParCount[k]), St.ParCount[k]));
		if (St.bDifferential) Add(TEXT("Differential"), FString::Printf(TEXT("%.1f"), St.Differential), TEXT("18 holes, over par"));
		V->AddSlot().AutoHeight()[HSection(FString::Printf(TEXT("%s's round"), *Name), FString(), SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Nums]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[HStack({ MakeTuple(FString(TEXT("Eagles")), double(St.Eagles), HScoreColour(-2)), MakeTuple(FString(TEXT("Birdies")), double(St.Birdies), HScoreColour(-1)),
				MakeTuple(FString(TEXT("Pars")), double(St.Pars), FLinearColor(0.35f, 0.5f, 0.38f, 0.9f)), MakeTuple(FString(TEXT("Bogeys")), double(St.Bogeys), HScoreColour(1)), MakeTuple(FString(TEXT("Doubles+")), double(St.Doubles), HScoreColour(2)) })])];

		// strokes gained, and the score's flow
		TSharedRef<SHorizontalBox> Two = SNew(SHorizontalBox);
		if (St.bSg)
		{
			const auto Bar = [](const FString& L, double Val) { FHistBar B; B.Label = L; B.V = Val; B.Colour = Val >= 0 ? HGood : HBad; B.Note = HSg(Val); return B; };
			Two->AddSlot().FillWidth(1).Padding(0, 0, 10, 0)[HChart(TEXT("Strokes gained"), HSg(St.SgTotal()), SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SOTGHistBars, TArray<FHistBar>{ Bar(TEXT("Off the tee"), St.SgTee), Bar(TEXT("Approach"), St.SgApproach), Bar(TEXT("Around the green"), St.SgShort), Bar(TEXT("Putting"), St.SgPutt) }, 0, 0, 120, 50)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Para(TEXT("Each shot against a tour player's average from the same spot: below 0 lost to one."), 10, Dim)])];
		}
		{
			TArray<SOTGHistLine::FSeries> Flow;
			TArray<FString> Xs;
			for (int32 h = 0; h < R.Holes.Num(); h++) Xs.Add(FString::FromInt(R.Holes[h].Number));
			for (int32 p = 0; p < R.Players.Num(); p++)
			{
				SOTGHistLine::FSeries S;
				S.Colour = R.Players[p].Colour;
				S.Width = p == P ? 2.5f : 1.5f;
				int32 Run = 0;
				for (int32 h = 0; h < R.Holes.Num(); h++)
				{
					const int32 Sc = R.Holes[h].Scores.IsValidIndex(p) ? R.Holes[h].Scores[p].Strokes : -1;
					if (Sc < 0) { S.Y.Add(HNaN); continue; }
					Run += Sc - R.Holes[h].Par;
					S.Y.Add(Run);
				}
				Flow.Add(S);
			}
			Two->AddSlot().FillWidth(1)[HChart(TEXT("Score to par, hole by hole"), HToPar(St.ToPar()), SNew(SOTGHistLine, Flow, Xs, [](double v) { return HToPar(FMath::RoundToInt(v)); }, 150, 1))];
		}
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 18)[Two];

		// each hole's shots, from above
		HistoryHole = FMath::Clamp(HistoryHole, 0, R.Holes.Num() - 1);
		const FOTGHistoryHole& H = R.Holes[HistoryHole];
		TArray<FString> HoleOpts;
		for (int32 h = 0; h < R.Holes.Num(); h++) HoleOpts.Add(FString::FromInt(h));
		TSharedRef<SVerticalBox> ShotList = SNew(SVerticalBox);
		const TArray<otg::shots::FSaved> Kept = otg::shots::List();   // (the Saved shots page's)
		for (int32 i = 0; i < R.Shots.Num(); i++)
		{
			const FOTGHistoryShot& S = R.Shots[i];
			if (S.Hole != HistoryHole) continue;
			const FString Who = R.Players.Num() > 1 ? R.Players.IsValidIndex(S.Player) ? R.Players[S.Player].Name + TEXT(": ") : FString() : FString();
			const FString How = S.IsPutt() ? FString::Printf(TEXT("%s putt from %s"), *otg::units::Short(S.Total), *otg::units::Short(S.FromPin))
				: FString::Printf(TEXT("%s from the %s, %s (%s carry), %s"), *otg::history::ClubName(S.Club), *HLieName(S.Lie), *otg::units::Distance(S.Total), *otg::units::Distance(S.Carry), *HSide(S.Offline));
			const FString Ended = S.End == EOTGShotEnd::Holed ? FString(TEXT("holed!")) : S.End == EOTGShotEnd::Water ? FString(TEXT("in the water (+1)")) : S.End == EOTGShotEnd::Oob ? FString(TEXT("out of bounds (+1)"))
				: FString::Printf(TEXT("%s, %s to the pin"), *HLieName(S.Ended), S.Ended == uint8(otg::Surface::Green) ? *otg::units::Short(S.ToPin) : *otg::units::Distance(S.ToPin));
			const double* G = Gained.Find(i);
			const bool bOn = i == HistoryShot;
			FString BallData, ClubData;
			HShotData(S, BallData, ClubData);
			TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Who + How, 12, Ink)]
				+ SVerticalBox::Slot().AutoHeight()[Text(Ended, 10, Dim)];
			if (!BallData.IsEmpty()) Lines->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Para(BallData, 10, HBlue)];
			if (!ClubData.IsEmpty()) Lines->AddSlot().AutoHeight()[Para(ClubData, 10, HAmber)];
			// (kept in Saved shots, or a button to)
			FOTGShotRecord Rec;
			const bool bRec = R.ToShotRecord(i, Rec);
			TSharedRef<SWidget> Keep = SNullWidget::NullWidget;
			if (bRec && !otg::shots::SavedAs(Rec, Kept).IsEmpty()) Keep = Text(TEXT("Saved"), 12, Accent, "Bold");
			else if (bRec)
				Keep = SNew(SBox).ToolTipText(FText::FromString(TEXT("Keep it in Saved shots, to watch again any time")))
					[Button(TEXT("Save"), [this, RP, i]() { FOTGShotRecord X; if (RP->ToShotRecord(i, X)) otg::shots::Save(X); Rebuild(); }, 12)];
			ShotList->AddSlot().AutoHeight().Padding(0, 0, 0, 3)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
				SNew(SButton).ButtonStyle(&RowStyle(bOn)).ContentPadding(FMargin(10, 5))
				.OnClicked_Lambda([this, i]() { HistoryShot = HistoryShot == i ? -1 : i; Rebuild(); return FReply::Handled(); })
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(22)[Text(FString::FromInt(S.Stroke), 13, Accent, "Bold")]]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						Lines
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Text(G ? HSg(*G) : FString(), 12, G ? (*G >= 0 ? HGood : HBad) : Dim, "Bold")]
				]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(SBox).WidthOverride(64).HAlign(HAlign_Center)[Keep]]
			];
		}
		TSharedRef<SHorizontalBox> ShotBtns = SNew(SHorizontalBox);
		if (R.Shots.IsValidIndex(HistoryShot) && R.Shots[HistoryShot].Hole == HistoryHole)
		{
			const int32 Pick = HistoryShot;
			ShotBtns->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Practice shot"), [Practice, Pick]() { Practice({Pick}); }, 13, true)];
			ShotBtns->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Watch"), [this, RP, Pick, Path]() { WatchRoundShot(*RP, Path, Pick); }, 13, true)];
			ShotBtns->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Para(TEXT("Back and Next go through the round's other shots."), 11, Dim)];
		}
		else ShotBtns->AddSlot().AutoWidth()[Para(TEXT("Pick a shot to see it on the map or watch it again on the course. Save keeps it in Saved shots."), 11, Dim)];
		TSharedRef<SWidget> HolePick = otg::ui::Dropdown(HoleOpts, FString::FromInt(HistoryHole),
			[RP](const FString& K) { const int32 h = FCString::Atoi(*K); const FOTGHistoryHole& X = RP->Holes[h]; return FString::Printf(TEXT("Hole %d  ·  par %d  ·  %s"), X.Number, X.Par, *otg::units::Distance(X.LengthM)); },
			[this](const FString& K) { HistoryHole = FCString::Atoi(*K); HistoryShot = -1; Rebuild(); }, 13);
		// (the course's aerial photo under the shots, if it's an exported course with one)
		const FOTGCourseInfo* CourseInfo = CourseList.FindByPredicate([&](const FOTGCourseInfo& I) { return I.Id == RP->CourseId; });
		const TSharedPtr<const FHistPhoto> Photo = HPhotoOf(CourseInfo ? CourseInfo->ExportDir : FString());
		V->AddSlot().AutoHeight()[HSection(TEXT("Shot by shot"), Photo.IsValid()
			? TEXT("Every shot of the hole on the course's aerial photo, to scale: the flight in each player's color, the roll paler, where it stopped a dot, the water and out of bounds a cross. On the right, each shot's strokes gained.")
			: TEXT("Every shot of the hole from above: the flight in each player's color, the roll paler, where it stopped a dot, the water and out of bounds a cross - drawn wider than it is, so the misses show. On the right, each shot's strokes gained."),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[HolePick]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Text(H.Scores.IsValidIndex(P) && H.Scores[P].Strokes >= 0 ? FString::Printf(TEXT("%s: %d (%s)"), *Name, H.Scores[P].Strokes, *HToPar(H.Scores[P].Strokes - H.Par)) : FString(), 13, Soft)]
				+ SHorizontalBox::Slot().FillWidth(1)
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[Button(TEXT("Watch the whole round"), [this, RP, Path]() { WatchRoundShot(*RP, Path, 0, true); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[Button(TEXT("Saved shots"), [this]() { GoToPage(EPage::Shots); }, 13)]]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.38f).Padding(0, 0, 12, 0)[SNew(SBox).HeightOverride(440)[SNew(SOTGHoleMap, RP, HistoryHole, HistoryShot, Photo)]]
				+ SHorizontalBox::Slot().FillWidth(0.62f)[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[ShotList] + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ShotBtns]]
			])];
	}

	// delete it
	TSharedRef<SHorizontalBox> Btns = SNew(SHorizontalBox);
	if (HistoryConfirm != 1) Btns->AddSlot().AutoWidth()[Button(TEXT("Delete this round"), [this]() { HistoryConfirm = 1; Rebuild(); }, 13)];
	else
	{
		Btns->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 8, 0)[Text(FString::Printf(TEXT("Delete this round (%s) for good?"), *HSized(Bytes)), 13, Soft)];
		Btns->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Yes, delete"), [this, Path]() { otg::history::Delete(Path); HistoryTicked.Remove(Path); HistoryConfirm = 0; Rebuild(); }, 13)];
		Btns->AddSlot().AutoWidth()[Button(TEXT("Keep it"), [this]() { HistoryConfirm = 0; Rebuild(); }, 13)];
	}
	V->AddSlot().AutoHeight()[Btns];
	return V;
}

// ------------------------------------------------------------------ a player over time

TSharedRef<SWidget> SOTGMainMenu::HistoryTrends(const TArray<otg::history::FSaved>& Shown)
{
	// whose: the filtered player, or whoever's played most of the rounds shown
	FString Key = HistoryPlayerKey;
	if (Key.IsEmpty())
	{
		TMap<FString, int32> N;
		for (const auto& S : Shown) for (const FOTGHistoryPlayer& P : S.Rec->Players) N.FindOrAdd(P.Key())++;
		int32 Best = 0;
		for (const auto& X : N) if (X.Value > Best) { Best = X.Value; Key = X.Key; }
	}
	TArray<FHistRow> Rows;   // (oldest first)
	FString Name;
	for (int32 i = Shown.Num() - 1; i >= 0; i--)
	{
		FHistRow Rw;
		Rw.R = Shown[i].Rec; Rw.Path = Shown[i].Path; Rw.Bytes = Shown[i].Bytes;
		Rw.P = Rw.R->PlayerOf(Key);
		if (Rw.P == INDEX_NONE) continue;
		Rw.St = otg::history::Stats(*Rw.R, Rw.P);
		if (!Rw.St.Holes) continue;
		Name = Rw.R->Players[Rw.P].Name;
		Rows.Add(MoveTemp(Rw));
	}
	if (!Rows.Num()) return Para(TEXT("No rounds to look at for this player and course."));
	const int32 N = Rows.Num();
	TArray<FString> Xs;
	for (const FHistRow& Rw : Rows) Xs.Add(Rw.R->Start.ToString(TEXT("%d/%m")));
	auto Series = [&](TFunction<double(const FHistRow&)> F, const FLinearColor& C) {
		SOTGHistLine::FSeries S;
		S.Colour = C;
		for (const FHistRow& Rw : Rows) S.Y.Add(F(Rw));
		return S;
	};
	auto Avg5 = [](const SOTGHistLine::FSeries& In, const FLinearColor& C) {
		SOTGHistLine::FSeries S;
		S.Colour = C; S.bDots = false; S.Width = 2.5f;
		for (int32 i = 0; i < In.Y.Num(); i++)
		{
			double Sum = 0; int32 K = 0;
			for (int32 j = FMath::Max(0, i - 4); j <= i; j++) if (FMath::IsFinite(In.Y[j])) { Sum += In.Y[j]; K++; }
			S.Y.Add(K ? Sum / K : HNaN);
		}
		return S;
	};
	auto Last = [](const SOTGHistLine::FSeries& S) { for (int32 i = S.Y.Num() - 1; i >= 0; i--) if (FMath::IsFinite(S.Y[i])) return S.Y[i]; return HNaN; };
	auto Mean = [](const SOTGHistLine::FSeries& S, int32 From, int32 To) { double Sum = 0; int32 K = 0; for (int32 i = FMath::Max(0, From); i < FMath::Min(To, S.Y.Num()); i++) if (FMath::IsFinite(S.Y[i])) { Sum += S.Y[i]; K++; } return K ? Sum / K : HNaN; };
	const FLinearColor Mine = Rows.Last().R->Players[Rows.Last().P].Colour;

	// the index: after each round, from the differentials so far
	SOTGHistLine::FSeries Diff = Series([](const FHistRow& Rw) { return Rw.St.bDifferential ? Rw.St.Differential : HNaN; }, FLinearColor(1, 1, 1, 0.45f));
	SOTGHistLine::FSeries Idx;
	Idx.Colour = HAmber; Idx.bDots = false; Idx.Width = 2.5f;
	double Index = HNaN;
	for (int32 i = 0; i < N; i++)
	{
		TArray<double> Newest;
		for (int32 j = i; j >= 0; j--) if (FMath::IsFinite(Diff.Y[j])) Newest.Add(Diff.Y[j]);
		double X;
		Idx.Y.Add(otg::history::Index(Newest, X) ? X : HNaN);
		if (FMath::IsFinite(Idx.Y.Last())) Index = Idx.Y.Last();
	}
	const SOTGHistLine::FSeries ToParS = Series([](const FHistRow& Rw) { return Rw.St.ToPar() * 18.0 / Rw.St.Holes; }, Mine);
	const SOTGHistLine::FSeries PuttsS = Series([](const FHistRow& Rw) { return Rw.St.PuttHoles >= 9 ? Rw.St.Putts * 18.0 / Rw.St.PuttHoles : HNaN; }, HBlue);
	const SOTGHistLine::FSeries GirS = Series([](const FHistRow& Rw) { return Rw.St.GirChances >= 9 ? 100.0 * Rw.St.Gir / Rw.St.GirChances : HNaN; }, HGood);
	const SOTGHistLine::FSeries FirS = Series([](const FHistRow& Rw) { return Rw.St.FairwayChances >= 4 ? 100.0 * Rw.St.Fairways / Rw.St.FairwayChances : HNaN; }, HGood);
	const SOTGHistLine::FSeries DriveS = Series([](const FHistRow& Rw) { return Rw.St.Drives ? otg::units::DistanceValue(Rw.St.DriveSum / Rw.St.Drives) : HNaN; }, HAmber);

	// strokes gained a round (per 18 holes), the score mix, scoring by par, putting by distance
	double SgT = 0, SgA = 0, SgS = 0, SgP = 0;
	int32 SgN = 0;
	int32 Mix[5] = { 0, 0, 0, 0, 0 }, ParC[3] = { 0, 0, 0 }, ParO[3] = { 0, 0, 0 };
	int32 Holes = 0, Fw = 0, FwC = 0, Gir = 0, GirC = 0, Putts = 0, PuttH = 0, Three = 0, Scr = 0, ScrC = 0, Sand = 0, SandC = 0, Pens = 0;
	struct FBucket { const TCHAR* Name; double MaxFt; int32 N = 0, Made = 0, Three = 0; };
	FBucket Buckets[] = { { TEXT("0-3 ft"), 3 }, { TEXT("3-6 ft"), 6 }, { TEXT("6-10 ft"), 10 }, { TEXT("10-20 ft"), 20 }, { TEXT("20-40 ft"), 40 }, { TEXT("40 ft +"), 1e9 } };
	struct FClubAgg { FString Code; TArray<double> Carry, Total, Off; };
	TMap<FString, FClubAgg> Clubs;
	// each club's launch monitor numbers (metres, mph, degrees, rpm; + right)
	enum class ELm : uint8 { Speed, Launch, Dir, Spin, Back, Side, Axis, Carry, Total, Off, Apex, LmCarry, ClubSpeed, Smash, Attack, Path, Face, FaceToPath, Loft, Num };
	struct FLmAgg { FString Code; int32 Shots = 0; TArray<double> V[int32(ELm::Num)]; };
	TMap<FString, FLmAgg> Lm;
	struct FHoleAgg { FString Course; int32 Number = 0, Par = 0, N = 0, Over = 0; };
	TMap<FString, FHoleAgg> HoleAgg;
	for (const FHistRow& Rw : Rows)
	{
		const FStats& St = Rw.St;
		if (St.bSg && St.SgHoles) { const double K = 18.0 / St.SgHoles; SgT += St.SgTee * K; SgA += St.SgApproach * K; SgS += St.SgShort * K; SgP += St.SgPutt * K; SgN++; }
		Mix[0] += St.Eagles; Mix[1] += St.Birdies; Mix[2] += St.Pars; Mix[3] += St.Bogeys; Mix[4] += St.Doubles;
		for (int32 k = 0; k < 3; k++) { ParC[k] += St.ParCount[k]; ParO[k] += St.ParToPar[k]; }
		Holes += St.Holes; Fw += St.Fairways; FwC += St.FairwayChances; Gir += St.Gir; GirC += St.GirChances; Putts += St.Putts; PuttH += St.PuttHoles; Three += St.ThreePutts;
		Scr += St.Scrambles; ScrC += St.ScrambleChances; Sand += St.SandSaves; SandC += St.SandChances; Pens += St.Penalties;
		const FOTGHistoryRound& R = *Rw.R;
		// (each putt, by how far: holed, or how close the next left it)
		for (int32 i = 0; i < R.Shots.Num(); i++)
		{
			const FOTGHistoryShot& S = R.Shots[i];
			if (S.Player != Rw.P) continue;
			if (R.Holes.IsValidIndex(S.Hole) && R.Holes[S.Hole].Scores.IsValidIndex(Rw.P) && R.Holes[S.Hole].Scores[Rw.P].bShared) continue;
			// (the launch monitor's numbers, each club: full swings only, or every shot; the putter every putt)
			if (!S.Club.IsEmpty() || S.IsPutt())
			{
				const FString Code = S.IsPutt() ? FString(TEXT("PT")) : S.Club;
				const double Full = otg::history::ClubCarryYd(Code) / 1.09361;
				const bool bFull = S.IsPutt() || (Full > 0 && S.Carry >= Full * 0.6 && (Code != TEXT("DR") || S.Lie == uint8(otg::Surface::Tee)));
				if (bFull || !bHistoryFullSwings)
				{
					FLmAgg& A = Lm.FindOrAdd(Code);
					A.Code = Code;
					A.Shots++;
					auto Put = [&](ELm K, uint16 Bit, double X) { if (!Bit || S.Sent(Bit)) A.V[int32(K)].Add(X); };
					Put(ELm::Speed, OTGShotData::BallSpeed, S.BallMph); Put(ELm::Launch, OTGShotData::Launch, S.Vla); Put(ELm::Dir, OTGShotData::Direction, S.Hla);
					Put(ELm::Spin, OTGShotData::TotalSpin, S.TotalSpin); Put(ELm::Back, OTGShotData::BackSpin, S.BackSpin); Put(ELm::Side, OTGShotData::SideSpin, S.SideSpin);
					Put(ELm::Axis, OTGShotData::SpinAxis, S.SpinAxis);
					if (!S.IsPutt()) { Put(ELm::Carry, 0, S.Carry); Put(ELm::Apex, 0, S.Apex); Put(ELm::LmCarry, OTGShotData::LmCarry, S.LmCarryYd / 1.09361); }
					Put(ELm::Total, 0, S.Total); Put(ELm::Off, 0, S.Offline);
					Put(ELm::ClubSpeed, OTGShotData::ClubSpeed, S.ClubMph); Put(ELm::Smash, OTGShotData::Smash, S.Smash); Put(ELm::Attack, OTGShotData::Attack, S.Aoa);
					Put(ELm::Path, OTGShotData::Path, S.Path); Put(ELm::Face, OTGShotData::Face, S.Face); Put(ELm::Loft, OTGShotData::Loft, S.Loft);
					if (S.Sent(OTGShotData::Face | OTGShotData::Path)) A.V[int32(ELm::FaceToPath)].Add(S.Face - S.Path);
				}
			}
			if (S.IsPutt())
			{
				const double Ft = S.FromPin * 3.28084;
				for (FBucket& B : Buckets) if (Ft < B.MaxFt) { B.N++; if (S.End == EOTGShotEnd::Holed) B.Made++; break; }
				continue;
			}
			// (full swings with the club: not chips, the driver off the tee only)
			const double Nominal = otg::history::ClubCarryYd(S.Club) / 1.09361;
			if (S.Club == TEXT("PT") || Nominal <= 0 || S.Carry < Nominal * 0.6 || (S.Club == TEXT("DR") && S.Lie != uint8(otg::Surface::Tee))) continue;
			FClubAgg& C = Clubs.FindOrAdd(S.Club);
			C.Code = S.Club;
			C.Carry.Add(S.Carry); C.Total.Add(S.Total); C.Off.Add(S.Offline);
		}
		for (int32 Hi = 0; Hi < R.Holes.Num(); Hi++)
		{
			const FOTGHistoryHole& H = R.Holes[Hi];
			if (!H.Scores.IsValidIndex(Rw.P) || H.Scores[Rw.P].Strokes < 0) continue;
			FHoleAgg& A = HoleAgg.FindOrAdd(FString::Printf(TEXT("%s#%d"), *R.CourseId, H.Number));
			A.Course = R.CourseName; A.Number = H.Number; A.Par = H.Par; A.N++; A.Over += H.Scores[Rw.P].Strokes - H.Par;
			// (three-putts by the first putt's distance)
			const FOTGHistoryShot* First = nullptr;
			int32 Np = 0;
			for (const FOTGHistoryShot& S : R.Shots) if (S.Player == Rw.P && S.Hole == Hi && S.IsPutt()) { if (!First) First = &S; Np++; }
			if (First && Np >= 3) { const double Ft = First->FromPin * 3.28084; for (FBucket& B : Buckets) if (Ft < B.MaxFt) { B.Three++; break; } }
		}
	}

	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// ---- the headline
	{
		int32 Best18 = INDEX_NONE;
		for (int32 i = 0; i < N; i++) if (Rows[i].St.Holes == 18 && (Best18 == INDEX_NONE || Rows[i].St.Strokes < Rows[Best18].St.Strokes)) Best18 = i;
		double AvgPar = 0;
		for (const FHistRow& Rw : Rows) AvgPar += Rw.St.ToPar() * 18.0 / Rw.St.Holes;
		AvgPar /= N;
		TSharedRef<SWrapBox> Top = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
		Top->AddSlot()[HTile(TEXT("Index"), FMath::IsFinite(Index) ? FString::Printf(TEXT("%.1f"), Index) : FString(TEXT("-")), FMath::IsFinite(Index) ? TEXT("from your best rounds") : TEXT("after 3 rounds of 9+"), HAmber)];
		Top->AddSlot()[HTile(TEXT("Rounds"), FString::FromInt(N), FString::Printf(TEXT("%d holes"), Holes))];
		Top->AddSlot()[HTile(TEXT("Average"), HToParF(AvgPar), TEXT("over par, a round of 18"))];
		if (Best18 != INDEX_NONE) Top->AddSlot()[HTile(TEXT("Best 18"), FString::Printf(TEXT("%d (%s)"), Rows[Best18].St.Strokes, *HToPar(Rows[Best18].St.ToPar())), Rows[Best18].R->CourseName.Left(22), Accent)];
		if (FwC) Top->AddSlot()[HTile(TEXT("Fairways"), HPct(Fw, FwC))];
		if (GirC) Top->AddSlot()[HTile(TEXT("Greens"), HPct(Gir, GirC))];
		if (PuttH) Top->AddSlot()[HTile(TEXT("Putts"), FString::Printf(TEXT("%.1f"), Putts * 18.0 / PuttH), TEXT("a round of 18"))];
		if (ScrC) Top->AddSlot()[HTile(TEXT("Scrambling"), HPct(Scr, ScrC))];
		if (SandC) Top->AddSlot()[HTile(TEXT("Sand saves"), HPct(Sand, SandC))];
		Top->AddSlot()[HTile(TEXT("Penalties"), FString::Printf(TEXT("%.1f"), Pens * 18.0 / FMath::Max(1, Holes)), TEXT("a round of 18"))];
		V->AddSlot().AutoHeight()[Text(Name, 20, Ink, "Bold")];
		V->AddSlot().AutoHeight().Padding(0, 2, 0, 10)[Para(FString::Printf(TEXT("%d round%s from %s to %s%s. The index is worked out as a handicap is (the best 8 of the last 20 differentials), against par rather than a course rating."),
			N, N == 1 ? TEXT("") : TEXT("s"), *Rows[0].R->WhenText(false), *Rows.Last().R->WhenText(false), HistoryCourse.IsEmpty() ? TEXT("") : *(TEXT(" at ") + Rows[0].R->CourseName)) + (HistoryPlayerKey.IsEmpty() ? TEXT(" (Everyone: the player with the most rounds - pick another above.)") : TEXT("")), 12, Dim)];
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[Top];
	}

	// ---- what stands out (worked out from the numbers)
	{
		TArray<FString> Notes;
		if (N >= 6)
		{
			const double Was = Mean(ToParS, 0, N - 5 >= 5 ? N - 5 : N / 2), Now = Mean(ToParS, N - FMath::Min(5, N / 2), N);
			if (FMath::IsFinite(Was) && FMath::IsFinite(Now) && FMath::Abs(Was - Now) >= 0.8)
				Notes.Add(Now < Was ? FString::Printf(TEXT("Getting better: your latest rounds average %.1f shots fewer than before (%s against %s a round)."), Was - Now, *HToParF(Now), *HToParF(Was))
					: FString::Printf(TEXT("Your latest rounds average %.1f shots more than before (%s against %s a round)."), Now - Was, *HToParF(Now), *HToParF(Was)));
		}
		if (SgN)
		{
			const TPair<const TCHAR*, double> Parts[] = { { TEXT("off the tee"), SgT / SgN }, { TEXT("on approach shots"), SgA / SgN }, { TEXT("around the green"), SgS / SgN }, { TEXT("putting"), SgP / SgN } };
			int32 Worst = 0, Best = 0;
			for (int32 k = 1; k < 4; k++) { if (Parts[k].Value < Parts[Worst].Value) Worst = k; if (Parts[k].Value > Parts[Best].Value) Best = k; }
			Notes.Add(FString::Printf(TEXT("Against a tour player you lose the most %s (%.1f a round) and the least %s (%.1f): practise %s first."), Parts[Worst].Key, Parts[Worst].Value, Parts[Best].Key, Parts[Best].Value,
				Worst == 0 ? TEXT("your driving") : Worst == 1 ? TEXT("your irons") : Worst == 2 ? TEXT("chipping and pitching") : TEXT("your putting")));
		}
		if (const FClubAgg* D = Clubs.Find(TEXT("DR")); D && D->Off.Num() >= 5)
		{
			int32 L = 0, Rt = 0;
			double Sum = 0;
			for (double O : D->Off) { if (O < -5) L++; if (O > 5) Rt++; Sum += O; }
			const int32 Miss = FMath::Max(L, Rt);
			if (Miss * 100 >= D->Off.Num() * 45)
				Notes.Add(FString::Printf(TEXT("With the driver you miss to the %s: %d of %d drives more than 5 m %s, %s on average."), Rt > L ? TEXT("right") : TEXT("left"), Miss, D->Off.Num(), Rt > L ? TEXT("right") : TEXT("left"), *HSide(Sum / D->Off.Num())));
		}
		if (PuttH >= 18 && Three) Notes.Add(FString::Printf(TEXT("%.1f three-putts a round of 18%s."), Three * 18.0 / PuttH, Buckets[4].N + Buckets[5].N ? *FString::Printf(TEXT(" - from 20 ft and further you three-putt %s of the time"), *HPct(Buckets[4].Three + Buckets[5].Three, Buckets[4].N + Buckets[5].N)) : TEXT("")));
		{
			int32 B = -1, W = -1;
			for (int32 k = 0; k < 3; k++) if (ParC[k] >= 3) { const double A = double(ParO[k]) / ParC[k]; if (B < 0 || A < double(ParO[B]) / ParC[B]) B = k; if (W < 0 || A > double(ParO[W]) / ParC[W]) W = k; }
			if (B >= 0 && W >= 0 && B != W) Notes.Add(FString::Printf(TEXT("Par %ds are your best holes (%s a hole) and par %ds your hardest (%s)."), B + 3, *HToParF(double(ParO[B]) / ParC[B]), W + 3, *HToParF(double(ParO[W]) / ParC[W])));
		}
		if (GirC >= 18 && ScrC >= 9) Notes.Add(FString::Printf(TEXT("You hit %s of greens and, missing them, still make par %s of the time."), *HPct(Gir, GirC), *HPct(Scr, ScrC)));
		if (Notes.Num())
		{
			TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
			for (const FString& S : Notes) L->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Text(TEXT("-"), 13, Accent, "Bold")] + SHorizontalBox::Slot().FillWidth(1)[Para(S, 13, Soft)]];
			V->AddSlot().AutoHeight()[HSection(TEXT("What stands out"), FString(), L)];
		}
	}

	// ---- over time
	{
		TArray<SOTGHistLine::FSeries> ScoreSet = { Diff, Idx, ToParS, Avg5(ToParS, FLinearColor(Mine.R, Mine.G, Mine.B, 0.5f)) };
		V->AddSlot().AutoHeight()[HSection(TEXT("Over time"), TEXT("Each round: its score over par (scaled to 18 holes) in your color with the average of the last five, its differential pale, and the index gold."),
			HChart(TEXT("Score to par"), FString::Printf(TEXT("latest %s"), *HToParF(Last(ToParS))), SNew(SOTGHistLine, ScoreSet, Xs, [](double v) { return HToParF(v); }, 200)))];
		auto Small = [&](const FString& T, const SOTGHistLine::FSeries& S, TFunction<FString(double)> F) {
			return HChart(T, FMath::IsFinite(Last(S)) ? F(Last(S)) : FString(TEXT("-")), SNew(SOTGHistLine, TArray<SOTGHistLine::FSeries>{ S, Avg5(S, FLinearColor(S.Colour.R, S.Colour.G, S.Colour.B, 0.45f)) }, Xs, F, 130));
		};
		auto PctF = [](double v) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(v)); };
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 10, 0)[Small(TEXT("Putts a round"), PuttsS, [](double v) { return FString::Printf(TEXT("%.0f"), v); })]
			+ SHorizontalBox::Slot().FillWidth(1)[Small(TEXT("Greens in regulation"), GirS, PctF)]
		];
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 18)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 10, 0)[Small(TEXT("Fairways hit"), FirS, PctF)]
			+ SHorizontalBox::Slot().FillWidth(1)[Small(FString::Printf(TEXT("Driving distance (%s)"), otg::units::Metric() ? TEXT("m") : TEXT("yd")), DriveS, [](double v) { return FString::Printf(TEXT("%.0f"), v); })]
		];
	}

	// ---- strokes gained, the mix, by par
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (SgN)
		{
			const auto Bar = [&](const FString& L, double Val) { FHistBar B; B.Label = L; B.V = Val / SgN; B.Colour = B.V >= 0 ? HGood : HBad; B.Note = HSg(B.V); return B; };
			Row->AddSlot().FillWidth(1).Padding(0, 0, 10, 0)[HChart(TEXT("Strokes gained a round"), HSg((SgT + SgA + SgS + SgP) / SgN), SNew(SOTGHistBars, TArray<FHistBar>{ Bar(TEXT("Off the tee"), SgT), Bar(TEXT("Approach"), SgA), Bar(TEXT("Around the green"), SgS), Bar(TEXT("Putting"), SgP) }, 0, 0, 120, 50))];
		}
		TArray<FHistBar> ByPar;
		for (int32 k = 0; k < 3; k++)
			if (ParC[k])
			{
				FHistBar B;
				B.Label = FString::Printf(TEXT("Par %ds"), k + 3);
				B.V = double(ParO[k]) / ParC[k];
				B.Colour = B.V <= 0 ? HGood : B.V < 0.6 ? HAmber : HBad;
				B.Note = FString::Printf(TEXT("%s (%d)"), *HToParF(B.V), ParC[k]);
				ByPar.Add(B);
			}
		Row->AddSlot().FillWidth(1)[HChart(TEXT("Scoring by par"), TEXT("over par a hole"), SNew(SOTGHistBars, ByPar, 0, 0, 70, 80))];
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Row];
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 18)[HChart(TEXT("Score mix"), FString::Printf(TEXT("%d holes"), Holes), HStack({ MakeTuple(FString(TEXT("Eagles")), double(Mix[0]), HScoreColour(-2)), MakeTuple(FString(TEXT("Birdies")), double(Mix[1]), HScoreColour(-1)),
			MakeTuple(FString(TEXT("Pars")), double(Mix[2]), FLinearColor(0.35f, 0.5f, 0.38f, 0.9f)), MakeTuple(FString(TEXT("Bogeys")), double(Mix[3]), HScoreColour(1)), MakeTuple(FString(TEXT("Doubles+")), double(Mix[4]), HScoreColour(2)) }))];
	}

	// ---- putting by distance
	{
		TArray<FHistBar> Bars;
		for (const FBucket& B : Buckets)
		{
			if (!B.N) continue;
			FHistBar X;
			X.Label = B.Name;
			X.V = 100.0 * B.Made / B.N;
			X.Colour = HBlue;
			X.Note = FString::Printf(TEXT("%d of %d holed%s"), B.Made, B.N, B.Three ? *FString::Printf(TEXT(", %d three-putts"), B.Three) : TEXT(""));
			Bars.Add(X);
		}
		if (Bars.Num()) V->AddSlot().AutoHeight()[HSection(TEXT("Putting by distance"), TEXT("How often a putt from each distance went in (a tour player holes about 99% from 3 ft, 50% from 8 ft and 15% from 20 ft)."), SNew(SOTGHistBars, Bars, 0, 100, 90, 250))];
	}

	// ---- club gapping and misses
	{
		TArray<FClubAgg> L;
		for (const auto& X : Clubs) if (X.Value.Carry.Num() >= 2) L.Add(X.Value);
		L.Sort([](const FClubAgg& A, const FClubAgg& B) { return otg::history::ClubOrder(A.Code) < otg::history::ClubOrder(B.Code); });
		TArray<FHistBar> Gap, Miss;
		auto Mu = [](const TArray<double>& A) { double S = 0; for (double X : A) S += X; return A.Num() ? S / A.Num() : 0; };
		auto Sd = [&](const TArray<double>& A) { const double M = Mu(A); double S = 0; for (double X : A) S += (X - M) * (X - M); return A.Num() > 1 ? FMath::Sqrt(S / (A.Num() - 1)) : 0; };
		double Prev = HNaN;
		for (const FClubAgg& C : L)
		{
			const double Mc = Mu(C.Carry), Sc = Sd(C.Carry), Mo = Mu(C.Off), So = Sd(C.Off);
			FHistBar B;
			B.Label = otg::history::ClubName(C.Code);
			B.V = otg::units::DistanceValue(Mc);
			B.Lo = otg::units::DistanceValue(Mc - Sc);
			B.Hi = otg::units::DistanceValue(Mc + Sc);
			B.Mark = otg::units::DistanceValue(Mu(C.Total));
			B.Colour = FLinearColor(0.30f, 0.62f, 0.40f, 0.9f);
			B.Note = FString::Printf(TEXT("%s carry ±%.0f, %s total%s  (%d)"), *otg::units::Distance(Mc), otg::units::DistanceValue(Sc), *otg::units::Distance(Mu(C.Total)),
				FMath::IsFinite(Prev) ? *FString::Printf(TEXT(", gap %.0f"), otg::units::DistanceValue(Prev - Mc)) : TEXT(""), C.Carry.Num());
			Prev = Mc;
			Gap.Add(B);
			int32 Lf = 0, Rt = 0;
			for (double O : C.Off) { if (O < -3) Lf++; if (O > 3) Rt++; }
			FHistBar M;
			M.Label = B.Label;
			M.V = otg::units::DistanceValue(FMath::Abs(Mo)) * FMath::Sign(Mo);
			M.Lo = otg::units::DistanceValue(Mo - So);
			M.Hi = otg::units::DistanceValue(Mo + So);
			M.Colour = FMath::Abs(Mo) < 4 ? HGood : HAmber;
			M.Note = FString::Printf(TEXT("%s on average  ·  left %s, right %s"), *HSide(Mo), *HPct(Lf, C.Off.Num()), *HPct(Rt, C.Off.Num()));
			Miss.Add(M);
		}
		if (Gap.Num())
		{
			V->AddSlot().AutoHeight()[HSection(TEXT("Club gapping"), FString::Printf(TEXT("Each club's full swings: the bar its average carry, the whisker one spread either side (two-thirds of shots land there), the white tick the total with roll. In %s."), otg::units::Metric() ? TEXT("metres") : TEXT("yards")),
				SNew(SOTGHistBars, Gap, 0, 0, 120, 330))];
			V->AddSlot().AutoHeight()[HSection(TEXT("Where each club misses"), FString::Printf(TEXT("How far left (below 0) or right of the aim each club finishes on average, with its spread, in %s."), otg::units::Metric() ? TEXT("metres") : TEXT("yards")),
				SNew(SOTGHistBars, Miss, 0, 0, 120, 330))];
		}
	}

	// ---- the launch monitor's numbers, averaged for each club: the ball's, then the club's (where it sent them)
	{
		TArray<const FLmAgg*> L;
		for (const auto& X : Lm) L.Add(&X.Value);
		L.Sort([](const FLmAgg& A, const FLmAgg& B) { return otg::history::ClubOrder(A.Code) < otg::history::ClubOrder(B.Code); });
		auto Mu = [](const TArray<double>& A) { double S = 0; for (double X : A) S += X; return A.Num() ? S / A.Num() : 0; };
		auto Sd = [&](const TArray<double>& A) { const double M = Mu(A); double S = 0; for (double X : A) S += (X - M) * (X - M); return A.Num() > 1 ? FMath::Sqrt(S / (A.Num() - 1)) : 0; };
		// a column: its heading, its unit, and how a value and its spread are written
		struct FCol { ELm K; FString Head, Unit; TFunction<FString(double)> Val; TFunction<FString(double)> Spread; float W; };
		const FString DU = otg::units::DistanceUnit(), SU = otg::units::SpeedUnit();
		auto Num = [](int32 Places) { return [Places](double X) { return FString::Printf(TEXT("%.*f"), Places, X); }; };
		auto Dist = [](double M) { return FString::Printf(TEXT("%.0f"), otg::units::DistanceValue(M)); };
		auto DistLR = [](double M) { const double D = otg::units::DistanceValue(FMath::Abs(M)); return D < 0.5 ? FString(TEXT("0")) : FString::Printf(TEXT("%.0f %s"), D, M > 0 ? TEXT("R") : TEXT("L")); };
		auto Spd = [](double Mph) { return FString::Printf(TEXT("%.1f"), otg::units::SpeedValue(Mph)); };
		auto Rpm = [](double R) { return HRpm(R); };
		auto RpmLR = [](double R) { return FMath::Abs(R) < 5 ? FString(TEXT("0")) : FString::Printf(TEXT("%s %s"), *HRpm(FMath::Abs(R)), R > 0 ? TEXT("R") : TEXT("L")); };
		auto DegLR = [](double D) { return HDegLR(D); };
		auto DegS = [](double D) { return HDegSigned(D); };
		auto Deg = [](double D) { return FString::Printf(TEXT("%.1f°"), D); };
		auto SdDeg = [](double D) { return FString::Printf(TEXT("±%.1f°"), D); };
		auto SdDist = [](double M) { return FString::Printf(TEXT("±%.0f"), otg::units::DistanceValue(M)); };
		auto SdSpd = [](double Mph) { return FString::Printf(TEXT("±%.1f"), otg::units::SpeedValue(Mph)); };
		auto SdRpm = [](double R) { return TEXT("±") + HRpm(R); };
		const TArray<FCol> BallCols = {
			{ ELm::Speed, TEXT("Ball speed"), SU, Spd, SdSpd, 78 }, { ELm::Launch, TEXT("Launch"), TEXT("up"), Deg, SdDeg, 66 },
			{ ELm::Dir, TEXT("Direction"), TEXT("start"), DegLR, SdDeg, 72 }, { ELm::Spin, TEXT("Spin"), TEXT("rpm"), Rpm, SdRpm, 70 },
			{ ELm::Back, TEXT("Back spin"), TEXT("rpm"), Rpm, SdRpm, 82 }, { ELm::Side, TEXT("Side spin"), TEXT("rpm"), RpmLR, SdRpm, 74 },
			{ ELm::Axis, TEXT("Spin axis"), TEXT("tilt"), DegLR, SdDeg, 70 }, { ELm::Carry, TEXT("Carry"), DU, Dist, SdDist, 60 },
			{ ELm::Total, TEXT("Total"), DU, Dist, SdDist, 60 }, { ELm::Off, TEXT("Offline"), DU, DistLR, SdDist, 64 },
			{ ELm::Apex, TEXT("Height"), DU, Dist, SdDist, 60 }, { ELm::LmCarry, TEXT("Monitor's carry"), DU, Dist, SdDist, 112 },
		};
		const TArray<FCol> ClubCols = {
			{ ELm::ClubSpeed, TEXT("Club speed"), SU, Spd, SdSpd, 84 }, { ELm::Smash, TEXT("Smash"), TEXT("ball / club"), Num(2), [](double D) { return FString::Printf(TEXT("±%.2f"), D); }, 76 },
			{ ELm::Attack, TEXT("Attack"), TEXT("+ up"), DegS, SdDeg, 70 }, { ELm::Path, TEXT("Path"), TEXT("R in-to-out"), DegLR, SdDeg, 84 },
			{ ELm::Face, TEXT("Face"), TEXT("to target"), DegLR, SdDeg, 76 }, { ELm::FaceToPath, TEXT("Face to path"), TEXT("+ open"), DegS, SdDeg, 88 },
			{ ELm::Loft, TEXT("Loft"), TEXT("at impact"), Deg, SdDeg, 70 },
		};
		auto Table = [&](const TArray<FCol>& Cols, bool bClub) -> TSharedPtr<SWidget>
		{
			TSharedRef<SVerticalBox> T = SNew(SVerticalBox);
			auto Cell = [](const TSharedRef<SWidget>& W, float Wd) { return SNew(SBox).WidthOverride(Wd).Padding(FMargin(0, 0, 6, 0))[W]; };
			TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
			Head->AddSlot().AutoWidth()[Cell(SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Text(TEXT("Club"), 11, Dim, "Bold")], 116)];
			Head->AddSlot().AutoWidth()[Cell(SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Text(TEXT("Shots"), 11, Dim, "Bold")], 46)];
			for (const FCol& C : Cols)
				Head->AddSlot().AutoWidth()[Cell(SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Text(C.Head, 11, Dim, "Bold")] + SVerticalBox::Slot().AutoHeight()[Text(C.Unit, 9, Dim)], C.W)];
			T->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Head];
			int32 Rows_ = 0;
			for (const FLmAgg* A : L)
			{
				int32 Most = 0;
				for (const FCol& C : Cols) Most = FMath::Max(Most, A->V[int32(C.K)].Num());
				if (!Most || (bClub && A->Code == TEXT("PT") && !A->V[int32(ELm::ClubSpeed)].Num())) continue;
				TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
				Row->AddSlot().AutoWidth()[Cell(Text(otg::history::ClubName(A->Code), 12, Ink, "Bold"), 116)];
				Row->AddSlot().AutoWidth()[Cell(Text(FString::FromInt(Most), 12, Dim), 46)];
				for (const FCol& C : Cols)
				{
					const TArray<double>& X = A->V[int32(C.K)];
					TSharedRef<SVerticalBox> Cl = SNew(SVerticalBox);
					if (!X.Num()) Cl->AddSlot().AutoHeight()[Text(TEXT("-"), 12, HFaint)];
					else
					{
						Cl->AddSlot().AutoHeight()[Text(C.Val(Mu(X)), 12, Ink)];
						FString Sub = X.Num() > 1 ? C.Spread(Sd(X)) : FString();
						if (X.Num() != Most) Sub += FString::Printf(TEXT("%s(%d)"), Sub.IsEmpty() ? TEXT("") : TEXT(" "), X.Num());
						if (!Sub.IsEmpty()) Cl->AddSlot().AutoHeight()[Text(Sub, 9, Dim)];
					}
					Row->AddSlot().AutoWidth()[Cell(Cl, C.W)];
				}
				T->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Row];
				Rows_++;
			}
			if (!Rows_) return nullptr;
			return SNew(SScrollBox).Orientation(Orient_Horizontal) + SScrollBox::Slot()[T];
		};
		const TSharedPtr<SWidget> BallT = Table(BallCols, false), ClubT = Table(ClubCols, true);
		const TSharedRef<SWidget> FullTick = otg::ui::Check(TEXT("Full swings only (the putter: every putt)"), bHistoryFullSwings, [this](bool b) { bHistoryFullSwings = b; Rebuild(); }, 12);
		if (BallT)
		{
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			B->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[FullTick];
			B->AddSlot().AutoHeight()[Caps(TEXT("The ball"))];
			B->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[BallT.ToSharedRef()];
			if (ClubT)
			{
				B->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Caps(TEXT("The club"))];
				B->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ClubT.ToSharedRef()];
			}
			else B->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Para(TEXT("No club numbers yet: the launch monitor used sent only the ball's."), 11, Dim)];
			V->AddSlot().AutoHeight()[HSection(TEXT("Launch monitor averages by club"),
				TEXT("Every number the launch monitor sent, averaged for each club, with its spread under it (two-thirds of shots fall within it), and how many shots it comes from when that's fewer than the club's. L and R: left and right of the target; height is the top of the flight."),
				B)];
		}
	}

	// ---- best and worst holes, each course
	{
		TMap<FString, TArray<FHoleAgg>> ByCourse;
		for (const auto& X : HoleAgg) ByCourse.FindOrAdd(X.Value.Course).Add(X.Value);
		TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
		for (auto& C : ByCourse)
		{
			TArray<FHoleAgg>& H = C.Value;
			H.Sort([](const FHoleAgg& A, const FHoleAgg& B) { const double a = double(A.Over) / A.N, b = double(B.Over) / B.N; return a != b ? a < b : A.Number < B.Number; });
			auto Line = [](const FHoleAgg& A) { return FString::Printf(TEXT("Hole %d (par %d): %s  ·  %d played"), A.Number, A.Par, *HToParF(double(A.Over) / A.N), A.N); };
			TSharedRef<SVerticalBox> Best = SNew(SVerticalBox), Worst = SNew(SVerticalBox);
			for (int32 i = 0; i < FMath::Min(3, H.Num()); i++) Best->AddSlot().AutoHeight()[Text(Line(H[i]), 12, HGood)];
			for (int32 i = H.Num() - 1; i >= FMath::Max(0, H.Num() - 3); i--) Worst->AddSlot().AutoHeight()[Text(Line(H[i]), 12, HBad)];
			L->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
			[
				SNew(SBorder).BorderImage(InsetBrush()).Padding(FMargin(12, 8))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(C.Key, 13, Ink, "Bold")]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1)[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Best"), 9)] + SVerticalBox::Slot().AutoHeight()[Best]]
						+ SHorizontalBox::Slot().FillWidth(1)[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Hardest"), 9)] + SVerticalBox::Slot().AutoHeight()[Worst]]
					]
				]
			];
		}
		V->AddSlot().AutoHeight()[HSection(TEXT("Best and hardest holes"), TEXT("Each hole's average score over par, on every course played."), L)];
	}

	// ---- personal bests
	{
		TSharedRef<SWrapBox> PB = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
		auto Where = [](const FHistRow& Rw) { return FString::Printf(TEXT("%s, %s"), *Rw.R->CourseName.Left(20), *Rw.R->WhenText(false)); };
		const FHistRow* Low18 = nullptr; const FHistRow* Low9 = nullptr; const FHistRow* Drive = nullptr; const FHistRow* Putt = nullptr; const FHistRow* Close = nullptr;
		const FHistRow* Birdies = nullptr; const FHistRow* FewPutts = nullptr; const FHistRow* BestSg = nullptr; const FHistRow* MostGir = nullptr;
		int32 Best9 = 1000;
		for (const FHistRow& Rw : Rows)
		{
			const FStats& S = Rw.St;
			if (S.Holes == 18 && (!Low18 || S.ToPar() < Low18->St.ToPar())) Low18 = &Rw;
			// (nine in a row: the front or back of the round)
			const FOTGHistoryRound& R = *Rw.R;
			for (int32 b = 0; b + 9 <= R.Holes.Num(); b += 9)
			{
				int32 O = 0; bool bAll = true;
				for (int32 h = b; h < b + 9; h++) { const int32 Sc = R.Holes[h].Scores.IsValidIndex(Rw.P) ? R.Holes[h].Scores[Rw.P].Strokes : -1; if (Sc < 0) bAll = false; else O += Sc - R.Holes[h].Par; }
				if (bAll && O < Best9) { Best9 = O; Low9 = &Rw; }
			}
			if (S.Drives && (!Drive || S.LongestDrive > Drive->St.LongestDrive)) Drive = &Rw;
			if (S.LongestPutt > 0 && (!Putt || S.LongestPutt > Putt->St.LongestPutt)) Putt = &Rw;
			if (S.ClosestApproach >= 0 && (!Close || S.ClosestApproach < Close->St.ClosestApproach)) Close = &Rw;
			if (S.Birdies + S.Eagles > 0 && (!Birdies || S.Birdies + S.Eagles > Birdies->St.Birdies + Birdies->St.Eagles)) Birdies = &Rw;
			if (S.PuttHoles == 18 && (!FewPutts || S.Putts < FewPutts->St.Putts)) FewPutts = &Rw;
			if (S.bSg && S.SgHoles >= 9 && (!BestSg || S.SgTotal() * 18 / S.SgHoles > BestSg->St.SgTotal() * 18 / BestSg->St.SgHoles)) BestSg = &Rw;
			if (S.GirChances == 18 && (!MostGir || S.Gir > MostGir->St.Gir)) MostGir = &Rw;
		}
		if (Low18) PB->AddSlot()[HTile(TEXT("Lowest round"), FString::Printf(TEXT("%d (%s)"), Low18->St.Strokes, *HToPar(Low18->St.ToPar())), Where(*Low18), Accent)];
		if (Low9) PB->AddSlot()[HTile(TEXT("Best nine"), HToPar(Best9), Where(*Low9), Accent)];
		if (Drive) PB->AddSlot()[HTile(TEXT("Longest drive"), otg::units::Distance(Drive->St.LongestDrive), Where(*Drive))];
		if (Putt) PB->AddSlot()[HTile(TEXT("Longest putt holed"), otg::units::Short(Putt->St.LongestPutt), Where(*Putt))];
		if (Close) PB->AddSlot()[HTile(TEXT("Closest approach"), otg::units::Short(Close->St.ClosestApproach), Where(*Close))];
		if (Birdies) PB->AddSlot()[HTile(TEXT("Most birdies"), FString::FromInt(Birdies->St.Birdies + Birdies->St.Eagles), Where(*Birdies))];
		if (FewPutts) PB->AddSlot()[HTile(TEXT("Fewest putts"), FString::FromInt(FewPutts->St.Putts), Where(*FewPutts))];
		if (MostGir) PB->AddSlot()[HTile(TEXT("Most greens"), FString::Printf(TEXT("%d of 18"), MostGir->St.Gir), Where(*MostGir))];
		if (BestSg) PB->AddSlot()[HTile(TEXT("Best strokes gained"), HSg(BestSg->St.SgTotal() * 18 / BestSg->St.SgHoles), Where(*BestSg))];
		V->AddSlot().AutoHeight()[HSection(TEXT("Personal bests"), FString(), PB)];
	}
	return V;
}

// ------------------------------------------------------------------ testing

void SOTGMainMenu::HistoryTest()
{
	Page = EPage::History;
	// (made-up rounds, in Saved/HistoryTest, on the first courses installed)
	TArray<TPair<FString, FString>> Courses_;
	for (const FOTGCourseInfo& I : CourseList) if (I.Holes >= 9 && Courses_.Num() < 3) Courses_.Emplace(I.Id, I.Name);
	otg::history::MakeTestRounds(Courses_);
	// (and made-up range games, one or two of each)
	otg::gamehistory::Clear();
	{
		auto Game = [](const TCHAR* Kind, const TCHAR* Title, const TCHAR* Describe, int32 DaysAgo, TArray<FOTGGameRecord::FPlayer> Ps, int32 Winner) {
			FOTGGameRecord R;
			R.When = FDateTime::Now() - FTimespan::FromDays(DaysAgo) - FTimespan::FromHours(DaysAgo * 3 % 7);
			R.Kind = Kind; R.Title = Title; R.Describe = Describe; R.Players = Ps; R.Winner = Winner; R.Shots = 10;
			return R;
		};
		auto P = [](const TCHAR* N, FLinearColor C, int32 Score, double BestM = -1, int32 Balls = 0, int32 Counted = 0) {
			FOTGGameRecord::FPlayer X; X.Name = N; X.Colour = C; X.Score = Score; X.BestM = BestM; X.Balls = Balls; X.Counted = Counted; return X;
		};
		const FLinearColor Red(0.9f, 0.2f, 0.15f), Blue(0.15f, 0.45f, 0.95f);
		FOTGGameRecord T1 = Game(TEXT("targets"), TEXT("Target practice"), TEXT("10 shots, random targets"), 6, { P(TEXT("You"), Red, 31, -1, 10, 7) }, -1); T1.Bullseyes = 2;
		FOTGGameRecord T2 = Game(TEXT("targets"), TEXT("Target practice"), TEXT("10 shots, random targets"), 1, { P(TEXT("You"), Red, 43, -1, 10, 8) }, -1); T2.Bullseyes = 3; T2.bNewBest = true;
		FOTGGameRecord K1 = Game(TEXT("knock"), TEXT("Knock-down"), TEXT("10 shots, structures on a green picked at random"), 0, { P(TEXT("You"), Red, 380, -1, 10, 6) }, -1); K1.Blocks = 17; K1.OnTheFull = 5; K1.Cleared = 1; K1.bNewBest = true;
		FOTGGameRecord C1 = Game(TEXT("closest"), TEXT("Closest to the pin"), TEXT("3 balls each, the 137 m pin, on the green to count"), 3, { P(TEXT("Sam"), Red, 0, 4.1, 3, 2), P(TEXT("Alex"), Blue, 0, 2.6, 3, 3) }, 1);
		FOTGGameRecord L1 = Game(TEXT("long"), TEXT("Long drive"), TEXT("3 balls each, a 46 m grid"), 2, { P(TEXT("Sam"), Red, 0, 241.3, 3, 2), P(TEXT("Alex"), Blue, 0, 228.9, 3, 3) }, 0);
		FOTGGameRecord B1 = Game(TEXT("bocce"), TEXT("Golf bocce"), TEXT("3 balls each, first to 11"), 0, { P(TEXT("Sam"), Red, 11), P(TEXT("Alex"), Blue, 7) }, 0); B1.Ends = 9; B1.Where = TEXT("Majestic Springs, hole 3");
		for (const FOTGGameRecord* R : { &T1, &T2, &K1, &C1, &L1, &B1 }) otg::gamehistory::Add(*R);
	}
	// every view photographed in turn (Saved/Screenshots/history_*.png), then the game closed
	TSharedRef<int32> Step = MakeShared<int32>(0);
	RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this, Step](double, float) {
		auto Shot = [](const TCHAR* N) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
		auto Scroll = [this](float To) { if (HistoryScroll) { if (To < 0) HistoryScroll->ScrollToEnd(); else HistoryScroll->SetScrollOffset(To); } };
		switch ((*Step)++)
		{
		case 1: Shot(TEXT("history_round")); break;
		case 2: Scroll(620); break;
		case 3: Shot(TEXT("history_round_stats")); break;
		case 4:
		{
			// (a hole with a few shots on it, one picked)
			const TArray<otg::history::FSaved> L = otg::history::List();
			if (L.Num())
			{
				HistoryHole = FMath::Min(3, L[0].Rec->Holes.Num() - 1);
				for (int32 i = 0; i < L[0].Rec->Shots.Num(); i++) if (L[0].Rec->Shots[i].Hole == HistoryHole && L[0].Rec->Shots[i].Stroke == 2) { HistoryShot = i; break; }
			}
			Rebuild();
			Scroll(1250);
			break;
		}
		case 5: Shot(TEXT("history_round_shots")); break;
		case 6: HistoryView = 1; Rebuild(); Scroll(0); break;
		case 7:
			Shot(TEXT("history_trends"));
			// (and each export of the rounds, logged)
			for (const FString& K : HistoryExportKinds()) { FString Note; ExportHistory(otg::history::List(), K, Note); UE_LOG(LogTemp, Display, TEXT("historytest export %s: %s"), *K, *Note); }
			break;
		case 8: Scroll(700); break;
		case 9: Shot(TEXT("history_trends2")); break;
		case 10: Scroll(1400); break;
		case 11: Shot(TEXT("history_trends3")); break;
		case 12: Scroll(2100); break;
		case 13: Shot(TEXT("history_trends4")); break;
		case 14: Scroll(2800); break;
		case 15: Shot(TEXT("history_trends5")); break;
		case 16: Scroll(3500); break;
		case 17: Shot(TEXT("history_trends6")); break;
		case 18: Scroll(-1); break;
		case 19: Shot(TEXT("history_trends7")); break;
		case 20:
		{
			// (deleting several: two ticked, the question asked)
			HistoryView = 0;
			const TArray<otg::history::FSaved> L = otg::history::List();
			for (int32 i = 1; i < FMath::Min(3, L.Num()); i++) HistoryTicked.Add(L[i].Path);
			HistoryConfirm = 2;
			HistoryPlayerKey = TEXT("test-sam");
			Rebuild();
			Scroll(0);
			break;
		}
		case 21: Shot(TEXT("history_delete")); break;
		case 22: HistoryTicked.Reset(); HistoryConfirm = 0; HistoryPlayerKey.Reset(); HistoryView = 2; Rebuild(); Scroll(0); break;
		case 23: Shot(TEXT("history_games")); break;
		case 24: Scroll(-1); break;
		case 25: Shot(TEXT("history_games2")); break;
		case 27: FPlatformMisc::RequestExit(false, TEXT("historytest")); return EActiveTimerReturnType::Stop;
		default: break;
		}
		return EActiveTimerReturnType::Continue;
	}));
}
