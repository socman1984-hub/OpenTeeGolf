// See SOTGSecondPanels.h.

#include "UI/Hud/SOTGSecondPanels.h"

#include "Round/OTGHistory.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGSecondPanels, Log, All);

using namespace otg::ui;

namespace
{
	const FLinearColor PGrid(1, 1, 1, 0.08f), PFaint(0.75f, 0.8f, 0.75f, 0.85f), PAmber(1.f, 0.78f, 0.3f, 1.f);
	const FLinearColor PGood(0.40f, 0.86f, 0.48f, 1.f), PBad(0.95f, 0.45f, 0.35f, 1.f), PBlue(0.35f, 0.6f, 1.f, 1.f);
	const FLinearColor Back(0.03f, 0.05f, 0.035f, 0.94f);

	UOTGLaunchMonitorSubsystem* LM()
	{
		UGameInstance* GI = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
	}

	FString ToPar(int32 D) { return D == 0 ? FString(TEXT("E")) : FString::Printf(TEXT("%+d"), D); }
	FString ToParF(double D) { return FMath::Abs(D) < 0.05 ? FString(TEXT("E")) : FString::Printf(TEXT("%+.1f"), D); }
	FString Pct(int32 A, int32 B) { return B ? FString::Printf(TEXT("%d/%d  (%d%%)"), A, B, FMath::RoundToInt(100.0 * A / B)) : FString(TEXT("-")); }
	FString Side(double Off) { return FMath::Abs(Off) < 0.5 ? FString(TEXT("straight")) : FString::Printf(TEXT("%s %s"), *otg::units::Distance(FMath::Abs(Off)), Off > 0 ? TEXT("R") : TEXT("L")); }
	FString Rpm(double R) { return FText::AsNumber(FMath::RoundToInt(R)).ToString() + TEXT(" rpm"); }
	FLinearColor ScoreColour(int32 D)
	{
		return D <= -2 ? FLinearColor(1.f, 0.75f, 0.2f, 0.9f) : D == -1 ? FLinearColor(0.85f, 0.25f, 0.2f, 0.85f) : D == 0 ? FLinearColor(1, 1, 1, 0.06f)
			: D == 1 ? FLinearColor(0.25f, 0.45f, 0.85f, 0.55f) : FLinearColor(0.12f, 0.22f, 0.65f, 0.85f);
	}
	TSharedRef<SWidget> Title(const FString& S, const FString& Right = FString())
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[Text(S.ToUpper(), 12, Soft, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[Text(Right, 12, Gold, "Bold")];
	}
	TSharedRef<SWidget> Pair(const FString& Label, const FString& Value, const FLinearColor& C = Ink)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 1, 14, 1)[Text(Label, 13, Soft)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 1)[Text(Value, 13, C, "Bold")];
	}
	TSharedRef<SWidget> Card2(const TSharedRef<SWidget>& Body, float Width = 0)
	{
		TSharedRef<SBox> B = SNew(SBox)[Box(Body, FMargin(14, 10), Back)];
		if (Width > 0) B->SetWidthOverride(Width);
		return B;
	}
	TSharedRef<SWidget> Note(const FString& S, float Wrap = 360)
	{
		return SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(Wrap).Text(FText::FromString(S));
	}

	// The way a shot was aimed, on the ground (course X, Z): its finish turned back by how far off line it
	// went, so along and across read as its own carry and offline did
	void AimOf(const FOTGHistoryShot& S, FVector2D& Along, FVector2D& Right)
	{
		const FVector2D D = FVector2D(S.Rest.X - S.Start.X, S.Rest.Z - S.Start.Z);
		FVector2D U = D.GetSafeNormal();
		if (U.IsNearlyZero()) U = FVector2D(0, 1);
		const double Delta = FMath::Atan2(double(S.Offline), FMath::Max(0.1, double(S.Total)));
		const double C = FMath::Cos(Delta), Sn = FMath::Sin(Delta);
		Along = FVector2D(U.X * C - U.Y * Sn, U.X * Sn + U.Y * C);
		Right = FVector2D(Along.Y, -Along.X);   // (as the History page's hole map has it)
	}

	struct FPaint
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
		void Dot(const FVector2D& At, float R, const FLinearColor& C, int32 Up = 2) const { Box(At - FVector2D(R, R), FVector2D(2 * R, 2 * R), C, Up); }
		void Words(const FString& S, const FVector2D& At, const FLinearColor& C, int32 Size = 10) const
		{
			FSlateDrawElement::MakeText(Out, Layer + 3, G.ToPaintGeometry(FVector2f(300, Size + 6), FSlateLayoutTransform(FVector2f(At))), S, Font(Size), ESlateDrawEffect::None, C);
		}
	};

	// ---------------------------------------------------------------- the shot traced: side and above
	class SOTGTracer : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGTracer) {}
			SLATE_ATTRIBUTE(double, T)
		SLATE_END_ARGS()
		void Construct(const FArguments& A, const FOTGHistoryShot& InShot, const FLinearColor& InColour)
		{
			S = InShot; Colour = InColour; T = A._T;
			AimOf(S, Along, Right);
			for (int32 k = 0; k < S.Points.Num(); k++)
			{
				const FVector2D D = FVector2D(S.Points[k].X - S.Start.X, S.Points[k].Z - S.Start.Z);
				Pts.Add(FVector3d(D | Along, D | Right, S.Points[k].Y - S.Start.Y));
			}
			if (Pts.Num() < 2)
			{
				Pts = { FVector3d(0, 0, 0), FVector3d(S.Total, S.Offline, 0) };
				Times = { 0.f, 1.f };
			}
			else Times = S.Times.Num() == Pts.Num() ? S.Times : TArray<float>();
			if (Times.Num() != Pts.Num()) { Times.Reset(); for (int32 k = 0; k < Pts.Num(); k++) Times.Add(float(k) / FMath::Max(1, Pts.Num() - 1) * 6.f); }
			for (const FVector3d& P : Pts) { MaxAlong = FMath::Max(MaxAlong, P.X); MaxSide = FMath::Max(MaxSide, FMath::Abs(P.Y)); MaxUp = FMath::Max(MaxUp, P.Z); }
			MaxAlong = FMath::Max(MaxAlong, 10.0);
			SetClipping(EWidgetClipping::ClipToBounds);
		}
		double Duration() const { return Times.Num() ? Times.Last() : 0; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(560, 300); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FPaint P{ G, Out, Layer };
			const FVector2D Size = G.GetLocalSize();
			const double L = 34, Rm = 12, H1 = Size.Y * 0.5;           // (the side view on top, the view from above under it)
			const double W = Size.X - L - Rm;
			const double Far = MaxAlong * 1.06;
			const bool bPutt = S.IsPutt();
			// the side: height over distance (heights drawn bigger, as a flight is long and low)
			const double Up = FMath::Max(MaxUp, bPutt ? 0.5 : 8.0);
			auto SideAt = [&](const FVector3d& Q) { return FVector2D(L + Q.X / Far * W, H1 - 18 - Q.Z / (Up * 1.15) * (H1 - 34)); };
			// above: across over distance, the aim up the middle
			const double Across = FMath::Max(MaxSide * 1.3, Far * 0.08);
			const double Mid = H1 + (Size.Y - H1) / 2 + 4;
			auto TopAt = [&](const FVector3d& Q) { return FVector2D(L + Q.X / Far * W, Mid + Q.Y / Across * ((Size.Y - H1) / 2 - 14)); };
			// (ground lines, distance marks every 50 yards / metres - 5 for a putt)
			P.Box(FVector2D(L, H1 - 18), FVector2D(W, 1), FLinearColor(1, 1, 1, 0.25f));
			P.Lines({ FVector2f(L, Mid), FVector2f(L + W, Mid) }, FLinearColor(1, 1, 1, 0.18f));
			const double Unit = otg::units::Metric() ? 1.0 : 0.9144;
			const double Step = (bPutt ? 5.0 : Far > 220 ? 50.0 : Far > 90 ? 25.0 : 10.0) * Unit;
			for (double D = Step; D < Far; D += Step)
			{
				const double X = L + D / Far * W;
				P.Lines({ FVector2f(X, 8), FVector2f(X, H1 - 18) }, PGrid);
				P.Lines({ FVector2f(X, H1 + 4), FVector2f(X, Size.Y - 6) }, PGrid);
				P.Words(FString::Printf(TEXT("%d"), FMath::RoundToInt(D / Unit)), FVector2D(X - 8, H1 - 16), PFaint, 9);
			}
			P.Words(TEXT("SIDE"), FVector2D(2, 8), PFaint, 9);
			P.Words(TEXT("ABOVE"), FVector2D(2, H1 + 6), PFaint, 9);
			// the flight to now: the air bright, the roll fainter; the ball where it is
			const double Now = T.IsSet() ? T.Get() : Duration();
			TArray<FVector2f> SA, SR, TA, TR;
			FVector3d Ball = Pts[0];
			for (int32 k = 0; k < Pts.Num(); k++)
			{
				if (Times[k] > Now)
				{
					if (k > 0)
					{
						const double F = (Now - Times[k - 1]) / FMath::Max(1e-3f, Times[k] - Times[k - 1]);
						Ball = FMath::Lerp(Pts[k - 1], Pts[k], FMath::Clamp(F, 0.0, 1.0));
						const bool bAir = S.CarryT < 0 || Times[k - 1] <= S.CarryT;
						(bAir ? SA : SR).Add(FVector2f(SideAt(Ball)));
						(bAir ? TA : TR).Add(FVector2f(TopAt(Ball)));
					}
					break;
				}
				Ball = Pts[k];
				const bool bAir = S.CarryT < 0 || Times[k] <= S.CarryT;
				if (!bAir && !SR.Num() && SA.Num()) { SR.Add(SA.Last()); TR.Add(TA.Last()); }
				(bAir ? SA : SR).Add(FVector2f(SideAt(Pts[k])));
				(bAir ? TA : TR).Add(FVector2f(TopAt(Pts[k])));
			}
			P.Lines(SA, Colour, 2.5f, 1);
			P.Lines(SR, Colour * FLinearColor(1, 1, 1, 0.5f), 2.f, 1);
			P.Lines(TA, Colour, 2.5f, 1);
			P.Lines(TR, Colour * FLinearColor(1, 1, 1, 0.5f), 2.f, 1);
			P.Dot(SideAt(Ball), 4, Ink);
			P.Dot(TopAt(Ball), 4, Ink);
			// (the apex marked once it's passed)
			if (!bPutt && MaxUp > 1)
			{
				int32 Top = 0;
				for (int32 k = 1; k < Pts.Num(); k++) if (Pts[k].Z > Pts[Top].Z) Top = k;
				if (Times[Top] <= Now)
				{
					const FVector2D A = SideAt(Pts[Top]);
					P.Words(FString::Printf(TEXT("apex %s"), *otg::units::Height(MaxUp)), A + FVector2D(-24, -18), Gold, 10);
				}
			}
			return Layer + 5;
		}
	private:
		FOTGHistoryShot S;
		FLinearColor Colour = FLinearColor::White;
		TAttribute<double> T;
		FVector2D Along, Right;
		TArray<FVector3d> Pts;     // (along, right, up: metres from where it was hit)
		TArray<float> Times;
		double MaxAlong = 0, MaxSide = 0, MaxUp = 0;
	};

	// ---------------------------------------------------------------- a hole from above, shots on it
	struct FMapShot { const FOTGHistoryShot* S = nullptr; FLinearColor C; bool bBold = false; };
	class SOTGHoleShots : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGHoleShots) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&, const FOTGHistoryHole& InHole, TArray<FOTGHistoryShot> InShots, TArray<TPair<FLinearColor, bool>> InLook)
		{
			Hole = InHole; Shots = MoveTemp(InShots); Look = MoveTemp(InLook);
			SetClipping(EWidgetClipping::ClipToBounds);
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(260, 400); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FPaint P{ G, Out, Layer };
			const FVector2D Size = G.GetLocalSize();
			P.Box(FVector2D(0, 0), Size, FLinearColor(0.05f, 0.12f, 0.07f, 0.7f));
			const FVector2D Tee(Hole.Tee.X, Hole.Tee.Z), Pin(Hole.Pin.X, Hole.Pin.Z);
			FVector2D Up = (Pin - Tee).GetSafeNormal();
			if (Up.IsNearlyZero()) Up = FVector2D(0, 1);
			const FVector2D Rt(Up.Y, -Up.X);
			auto Frame = [&](const FVector3f& V) { const FVector2D D = FVector2D(V.X, V.Z) - Tee; return FVector2D(D | Rt, D | Up); };
			FBox2D B(ForceInit);
			B += FVector2D(0, 0);
			B += Frame(Hole.Pin);
			for (const FOTGHistoryShot& S : Shots) { B += Frame(S.Start); B += Frame(S.Rest); for (const FVector3f& V : S.Points) B += Frame(V); }
			B = B.ExpandBy(20.0);
			const double K = FMath::Min((Size.Y - 16) / FMath::Max(1.0, B.GetSize().Y), (Size.X - 16) / FMath::Max(1.0, B.GetSize().X));
			const double KX = FMath::Min(K * 2.5, (Size.X - 16) / FMath::Max(1.0, B.GetSize().X));
			const FVector2D Mid((B.Min.X + B.Max.X) / 2, (B.Min.Y + B.Max.Y) / 2);
			auto At = [&](const FVector2D& F) { return Size / 2 + FVector2D((F.X - Mid.X) * KX, -(F.Y - Mid.Y) * K); };
			const double Step = otg::units::Metric() ? 50.0 : 45.72;
			for (double D = Step; D < Hole.LengthM + 30; D += Step)
			{
				const FVector2D A = At(FVector2D(B.Min.X, D)), E = At(FVector2D(B.Max.X, D));
				P.Lines({ FVector2f(A), FVector2f(E) }, PGrid);
				P.Words(FString::Printf(TEXT("%d"), FMath::RoundToInt(otg::units::DistanceValue(D))), FVector2D(4, A.Y - 13), PFaint, 8);
			}
			const FVector2D PinAt = At(Frame(Hole.Pin));
			P.Box(PinAt - FVector2D(12 * KX, 12 * K), FVector2D(24 * KX, 24 * K), FLinearColor(0.3f, 0.8f, 0.35f, 0.22f));
			P.Lines({ FVector2f(PinAt), FVector2f(PinAt - FVector2D(0, 15)) }, Ink, 1.5f, 2);
			P.Box(PinAt - FVector2D(0, 15), FVector2D(8, 5), PBad, 2);
			P.Box(At(FVector2D(0, 0)) - FVector2D(5, 3), FVector2D(10, 6), FLinearColor(1, 1, 1, 0.5f));
			// (the faint ones first, so today's are on top)
			for (int32 Pass = 0; Pass < 2; Pass++)
				for (int32 i = 0; i < Shots.Num(); i++)
				{
					const bool bBold = Look[i].Value;
					if (bBold != (Pass == 1)) continue;
					const FOTGHistoryShot& S = Shots[i];
					const FLinearColor C = Look[i].Key;
					TArray<FVector2f> L;
					if (S.Points.Num() >= 2) for (const FVector3f& V : S.Points) L.Add(FVector2f(At(Frame(V))));
					else { L.Add(FVector2f(At(Frame(S.Start)))); L.Add(FVector2f(At(Frame(S.Rest)))); }
					P.Lines(L, C, bBold ? 2.f : 1.f, Pass);
					const FVector2D E = At(Frame(S.Rest));
					if (S.End == EOTGShotEnd::Water || S.End == EOTGShotEnd::Oob)
					{
						P.Lines({ FVector2f(E + FVector2D(-4, -4)), FVector2f(E + FVector2D(4, 4)) }, PBad, 2, 2);
						P.Lines({ FVector2f(E + FVector2D(-4, 4)), FVector2f(E + FVector2D(4, -4)) }, PBad, 2, 2);
					}
					else P.Dot(E, bBold ? 3.5f : 2.f, C, 1 + Pass);
				}
			return Layer + 5;
		}
	private:
		FOTGHistoryHole Hole;
		TArray<FOTGHistoryShot> Shots;
		TArray<TPair<FLinearColor, bool>> Look;
	};

	// ---------------------------------------------------------------- where a club's shots finish
	class SOTGDispersion : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGDispersion) {}
		SLATE_END_ARGS()
		// (each shot: across (+ right) and carry, metres; the newest drawn bright)
		void Construct(const FArguments&, TArray<FVector2D> InPts, int32 InNewest) { Pts = MoveTemp(InPts); Newest = InNewest; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(200, 200); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FPaint P{ G, Out, Layer };
			const FVector2D Size = G.GetLocalSize();
			P.Box(FVector2D(0, 0), Size, FLinearColor(0.05f, 0.12f, 0.07f, 0.6f));
			if (!Pts.Num()) return Layer + 3;
			double Lo = Pts[0].Y, Hi = Pts[0].Y, Side = 5;
			for (const FVector2D& Q : Pts) { Lo = FMath::Min(Lo, Q.Y); Hi = FMath::Max(Hi, Q.Y); Side = FMath::Max(Side, FMath::Abs(Q.X)); }
			Lo -= 8; Hi += 8; Side *= 1.15;
			const double Span = FMath::Max(Hi - Lo, Side * 2);
			const double CY = (Lo + Hi) / 2;
			auto At = [&](const FVector2D& Q) { return FVector2D(Size.X / 2 + Q.X / Span * (Size.X - 16), Size.Y / 2 - (Q.Y - CY) / Span * (Size.Y - 16)); };
			P.Lines({ FVector2f(Size.X / 2, 4), FVector2f(Size.X / 2, Size.Y - 4) }, FLinearColor(1, 1, 1, 0.2f));
			// (the average's ring)
			FVector2D Avg = FVector2D::ZeroVector;
			for (const FVector2D& Q : Pts) Avg += Q;
			Avg /= Pts.Num();
			for (int32 i = 0; i < Pts.Num(); i++)
				if (i != Newest) P.Dot(At(Pts[i]), 3, FLinearColor(PBlue.R, PBlue.G, PBlue.B, 0.6f));
			P.Dot(At(Avg), 5, FLinearColor(1, 1, 1, 0.35f));
			if (Pts.IsValidIndex(Newest)) P.Dot(At(Pts[Newest]), 4.5f, Gold, 3);
			P.Words(otg::units::Distance(Hi - 8), FVector2D(4, 2), PFaint, 8);
			P.Words(otg::units::Distance(Lo + 8), FVector2D(4, Size.Y - 14), PFaint, 8);
			return Layer + 5;
		}
	private:
		TArray<FVector2D> Pts;
		int32 Newest = -1;
	};
}

// ------------------------------------------------------------------ the swing replay

struct FOTGSecondPanels::FSwing
{
	TArray<TSharedPtr<const FOTGSwingClip>> Clips;   // (the newest last; five kept)
	int32 Index = -1, LastSerial = 0, FrameShown = -1;
	double T = 0;
	bool bPlay = true, bSlow = false;
	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	TStrongObjectPtr<UTexture2D> Tex;
	TSharedPtr<STextBlock> Words, Info;
	TSharedPtr<SBox> Picture;
	const FOTGSwingClip* Clip() const { return Clips.IsValidIndex(Index) ? Clips[Index].Get() : nullptr; }
	int32 FrameAt(double At) const
	{
		const FOTGSwingClip* C = Clip();
		if (!C || !C->Times.Num()) return -1;
		int32 F = 0;
		while (F + 1 < C->Times.Num() && C->Times[F + 1] <= At) F++;
		return F;
	}
	void Show(int32 F)
	{
		const FOTGSwingClip* C = Clip();
		if (!C || !C->Jpegs.IsValidIndex(F) || F == FrameShown) return;
		TArray64<uint8> Px;
		int32 W = 0, H = 0;
		if (!UOTGLaunchMonitorSubsystem::DecodePicture(C->Jpegs[F], Px, W, H)) return;
		if (!Tex.IsValid() || Tex->GetSizeX() != W || Tex->GetSizeY() != H)
		{
			UTexture2D* NewTex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
			if (!NewTex) return;
			Tex.Reset(NewTex);
			Brush->SetResourceObject(NewTex);
			Brush->ImageSize = FVector2D(W, H);
		}
		void* Data = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Px.GetData(), int64(W) * H * 4);
		Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
		Tex->UpdateResource();
		FrameShown = F;
	}
};

// ------------------------------------------------------------------ the parts

const TArray<FOTGSecondPanels::FPart>& FOTGSecondPanels::Parts()
{
	static const TArray<FPart> L = {
		{ TEXT("tracer"), TEXT("The shot traced (side and above, played again)"), TEXT("Shot traced"), true, nullptr },
		{ TEXT("swing"), TEXT("Swing replay (the Mevo+ camera or a webcam)"), TEXT("Swing replay"), false, nullptr },
		{ TEXT("roundshots"), TEXT("This round's shots"), TEXT("This round's shots"), false, nullptr },
		{ TEXT("card"), TEXT("The scorecard"), TEXT("Scorecard"), false, nullptr },
		{ TEXT("stats"), TEXT("This round's numbers (fairways, greens, putts)"), TEXT("Round stats"), false, nullptr },
		{ TEXT("holemap"), TEXT("This hole in past rounds"), TEXT("This hole before"), false, nullptr },
		{ TEXT("course"), TEXT("This course in past rounds"), TEXT("This course before"), false, nullptr },
		{ TEXT("club"), TEXT("The club in hand: your averages"), TEXT("Club averages"), false, nullptr },
	};
	return L;
}

FOTGSecondPanels::FOTGSecondPanels()
{
	for (const FPart& P : Parts()) Slots.Add(P.Id, SNew(SBox));
	Swing = MakeShared<FSwing>();
	BuildSwing();
}

TSharedRef<SWidget> FOTGSecondPanels::Widget(const FString& Id) const
{
	const TSharedPtr<SBox> B = Slots.FindRef(Id);
	return B.IsValid() ? StaticCastSharedRef<SWidget>(B.ToSharedRef()) : SNullWidget::NullWidget;
}

void FOTGSecondPanels::Set(const TCHAR* Id, const TSharedRef<SWidget>& W)
{
	if (const TSharedPtr<SBox>* B = Slots.Find(Id)) (*B)->SetContent(W);
}

bool FOTGSecondPanels::SwingAvailable(FString& Why)
{
	const UOTGLaunchMonitorSubsystem* L = LM();
	if (L && L->HasSwingCamera()) { Why.Reset(); return true; }
	Why = TEXT("Needs a webcam plugged in, or the Mevo+ connected directly (its camera is the only one a launch monitor lets other programs see: the R10, Square, MLM2PRO and VX keep their video in their own apps).");
	return false;
}

void FOTGSecondPanels::Update(const FOTGSecondContext& C)
{
	const int32 NShots = C.Live ? C.Live->Shots.Num() : -1;
	const FString Now = FString::Printf(TEXT("%s|%d|%d|%d|%s|%s|%d"), *C.CourseId, NShots, C.HoleRec, C.Player, *C.Club, *C.LivePath, otg::units::Metric() ? 1 : 0);
	if (Now == Stamp) return;
	const bool bNewShot = C.Live && Ctx.Live && NShots != Ctx.Live->Shots.Num();
	Stamp = Now;
	Ctx = C;
	if (bNewShot) { Traced = -1; TraceT = 0; bTracePlaying = true; }
	ReadPast();
	BuildTracer();
	BuildRoundShots();
	BuildCard();
	BuildStats();
	BuildHoleMap();
	BuildCourse();
	BuildClub();
}

void FOTGSecondPanels::ReadPast()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	const FString Key = R && R->Players.IsValidIndex(Ctx.Player) ? R->Players[Ctx.Player].Key() : FString();
	const FString K = Ctx.CourseId + TEXT("|") + Key + TEXT("|") + Ctx.LivePath;
	if (K == PastKey) return;
	PastKey = K;
	Past.Reset();
	AllMine.Reset();
	if (Key.IsEmpty()) return;
	const double T0 = FPlatformTime::Seconds();
	for (const otg::history::FSaved& S : otg::history::List())
	{
		if (!S.Rec || S.Path == Ctx.LivePath || S.Rec->PlayerOf(Key) < 0) continue;
		if (AllMine.Num() < 80) AllMine.Add(S.Rec);
		if (S.Rec->CourseId == Ctx.CourseId) Past.Add(S.Rec);
	}
	UE_LOG(LogOTGSecondPanels, Display, TEXT("Second screen: %d past rounds here, %d in all (%.0f ms)"), Past.Num(), AllMine.Num(), (FPlatformTime::Seconds() - T0) * 1000);
}

// ------------------------------------------------------------------ the shot traced

void FOTGSecondPanels::BuildTracer()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	const int32 Pick = R && R->Shots.Num() ? (R->Shots.IsValidIndex(Traced) ? Traced : R->Shots.Num() - 1) : -1;
	TracedShown = Pick;
	if (Pick < 0)
	{
		Set(TEXT("tracer"), Card2(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Title(TEXT("Shot traced"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Note(TEXT("Each shot is traced here as it's hit: from the side and from above, played again whenever you like."))], 590));
		return;
	}
	const FOTGHistoryShot& S = R->Shots[Pick];
	const FLinearColor C = R->Players.IsValidIndex(S.Player) ? R->Players[S.Player].Colour : PAmber;
	const FOTGHistoryHole* H = R->Holes.IsValidIndex(S.Hole) ? &R->Holes[S.Hole] : nullptr;
	const FString Head = FString::Printf(TEXT("Hole %d  ·  stroke %d  ·  %s"), H ? H->Number : 0, S.Stroke, *otg::history::ClubName(S.Club));
	TSharedRef<SOTGTracer> T = SNew(SOTGTracer, S, C).T_Lambda([this]() { return TraceT; });
	TWeakPtr<FOTGSecondPanels> Self = AsShared();
	// (its numbers under it: how it went, then what the launch monitor said)
	TSharedRef<SWrapBox> Nums = SNew(SWrapBox).PreferredSize(560.f).InnerSlotPadding(FVector2D(16, 4));
	auto Num = [&](const FString& L, const FString& V) {
		Nums->AddSlot()[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(L, 10, Soft, "Bold")]
			+ SVerticalBox::Slot().AutoHeight()[Text(V, 16, Ink, "Bold")]];
	};
	if (S.IsPutt()) Num(TEXT("ROLLED"), otg::units::Short(S.Total));
	else
	{
		Num(TEXT("CARRY"), otg::units::Distance(S.Carry));
		Num(TEXT("TOTAL"), otg::units::Distance(S.Total));
		Num(TEXT("OFFLINE"), Side(S.Offline));
		Num(TEXT("APEX"), otg::units::Height(S.Apex));
	}
	if (S.Sent(OTGShotData::BallSpeed)) Num(TEXT("BALL"), otg::units::Speed(S.BallMph, 1));
	if (S.Sent(OTGShotData::Launch) && !S.IsPutt()) Num(TEXT("LAUNCH"), FString::Printf(TEXT("%.1f°"), S.Vla));
	if (S.Sent(OTGShotData::TotalSpin) && !S.IsPutt()) Num(TEXT("SPIN"), Rpm(S.TotalSpin));
	if (S.Sent(OTGShotData::ClubSpeed)) Num(TEXT("CLUB"), otg::units::Speed(S.ClubMph, 1));
	Num(TEXT("TO PIN"), S.End == EOTGShotEnd::Holed ? FString(TEXT("holed")) : S.IsPutt() || S.ToPin < 30 ? otg::units::Short(S.ToPin) : otg::units::Distance(S.ToPin));
	Set(TEXT("tracer"), Card2(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Title(TEXT("Shot traced"), Head)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SBox).WidthOverride(560).HeightOverride(300)[T]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Nums]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Play again"), [Self]() { if (TSharedPtr<FOTGSecondPanels> P = Self.Pin()) { P->TraceT = 0; P->bTracePlaying = true; } }, 12)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Earlier shot"), [Self]() {
				if (TSharedPtr<FOTGSecondPanels> P = Self.Pin()) if (P->Ctx.Live && P->TracedShown > 0) { P->Traced = P->TracedShown - 1; P->TraceT = 0; P->bTracePlaying = true; P->BuildTracer(); P->BuildRoundShots(); }
			}, 12)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Later shot"), [Self]() {
				if (TSharedPtr<FOTGSecondPanels> P = Self.Pin()) if (P->Ctx.Live && P->Ctx.Live->Shots.IsValidIndex(P->TracedShown + 1)) { P->Traced = P->TracedShown + 1 == P->Ctx.Live->Shots.Num() - 1 ? -1 : P->TracedShown + 1; P->TraceT = 0; P->bTracePlaying = true; P->BuildTracer(); P->BuildRoundShots(); }
			}, 12)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Newest"), [Self]() { if (TSharedPtr<FOTGSecondPanels> P = Self.Pin()) { P->Traced = -1; P->TraceT = 0; P->bTracePlaying = true; P->BuildTracer(); P->BuildRoundShots(); } }, 12)]
		], 590));
	if (!bTracePlaying) TraceT = 1e6;
}

void FOTGSecondPanels::Tick(float Dt)
{
	if (bTracePlaying)
	{
		TraceT += Dt;
		const FOTGHistoryRound* R = Ctx.Live.Get();
		const FOTGHistoryShot* S = R && R->Shots.IsValidIndex(TracedShown) ? &R->Shots[TracedShown] : nullptr;
		const double Dur = S && S->Times.Num() ? S->Times.Last() : 6.0;
		if (TraceT > Dur + 0.5) { TraceT = 1e6; bTracePlaying = false; }
	}
	TickSwing(Dt);
}

void FOTGSecondPanels::TestPose(double TracerT, double SwingT)
{
	TraceT = TracerT;
	bTracePlaying = false;
	if (Swing->Clip()) { Swing->bPlay = false; Swing->T = SwingT; Swing->Show(Swing->FrameAt(SwingT)); }
}

// ------------------------------------------------------------------ this round's shots

void FOTGSecondPanels::BuildRoundShots()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Title(TEXT("This round's shots"), R ? FString::Printf(TEXT("%d"), R->Shots.Num()) : FString())];
	if (!R || !R->Shots.Num())
	{
		V->AddSlot().AutoHeight()[Note(TEXT("Every shot of the round shows here, newest first. Click one to trace it."))];
		Set(TEXT("roundshots"), Card2(V, 520));
		return;
	}
	TSharedRef<SGridPanel> G = SNew(SGridPanel);
	const TCHAR* Heads[] = { TEXT("HOLE"), TEXT("CLUB"), TEXT("FROM"), TEXT("CARRY"), TEXT("TOTAL"), TEXT("OFFLINE"), TEXT("BALL"), TEXT("TO PIN") };
	for (int32 c = 0; c < UE_ARRAY_COUNT(Heads); c++) G->AddSlot(c, 0).Padding(FMargin(0, 0, 12, 4))[Text(Heads[c], 10, Soft, "Bold")];
	static const TCHAR* LieNames[] = { TEXT("-"), TEXT("water"), TEXT("green"), TEXT("fringe"), TEXT("fairway"), TEXT("tee"), TEXT("first cut"), TEXT("rough"), TEXT("deep rough"), TEXT("native"), TEXT("path"), TEXT("bunker"), TEXT("OB") };
	TWeakPtr<FOTGSecondPanels> Self = AsShared();
	int32 Row = 1;
	for (int32 i = R->Shots.Num() - 1; i >= 0 && Row <= 14; i--, Row++)
	{
		const FOTGHistoryShot& S = R->Shots[i];
		const bool bOn = i == TracedShown;
		const FLinearColor C = bOn ? Gold : Ink;
		const FOTGHistoryHole* H = R->Holes.IsValidIndex(S.Hole) ? &R->Holes[S.Hole] : nullptr;
		const FString Cells[] = {
			FString::Printf(TEXT("%d · %d"), H ? H->Number : 0, S.Stroke),
			S.Club,
			LieNames[FMath::Min<int32>(S.Lie, UE_ARRAY_COUNT(LieNames) - 1)],
			S.IsPutt() ? FString(TEXT("-")) : otg::units::Distance(S.Carry),
			S.IsPutt() ? otg::units::Short(S.Total) : otg::units::Distance(S.Total),
			S.IsPutt() ? FString(TEXT("-")) : Side(S.Offline),
			S.Sent(OTGShotData::BallSpeed) ? otg::units::Speed(S.BallMph, 1) : FString(TEXT("-")),
			S.End == EOTGShotEnd::Holed ? FString(TEXT("holed")) : S.End == EOTGShotEnd::Water ? FString(TEXT("water")) : S.End == EOTGShotEnd::Oob ? FString(TEXT("OB")) : S.ToPin < 30 ? otg::units::Short(S.ToPin) : otg::units::Distance(S.ToPin),
		};
		for (int32 c = 0; c < UE_ARRAY_COUNT(Cells); c++)
			G->AddSlot(c, Row).Padding(FMargin(0, 1, 12, 1))
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0)
				.OnMouseButtonDown_Lambda([Self, i](const FGeometry&, const FPointerEvent&) {
					if (TSharedPtr<FOTGSecondPanels> P = Self.Pin()) { P->Traced = i; P->TraceT = 0; P->bTracePlaying = true; P->BuildTracer(); P->BuildRoundShots(); }
					return FReply::Handled();
				})
				[Text(Cells[c], 13, C, bOn ? "Bold" : "Regular")]
			];
	}
	V->AddSlot().AutoHeight()[G];
	if (R->Shots.Num() > 14) V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Text(FString::Printf(TEXT("and %d earlier (the History page has them all)"), R->Shots.Num() - 14), 11, Soft)];
	Set(TEXT("roundshots"), Card2(V));
}

// ------------------------------------------------------------------ the scorecard

void FOTGSecondPanels::BuildCard()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Title(TEXT("Scorecard"), R ? R->CourseName : FString())];
	if (!R || !R->Holes.Num()) { V->AddSlot().AutoHeight()[Note(TEXT("The scorecard fills in as the round's played."))]; Set(TEXT("card"), Card2(V)); return; }
	bool bMulls = false;
	// (nine holes a block: the hole, its par, then each player's score in its colour)
	for (int32 B0 = 0; B0 < R->Holes.Num(); B0 += 9)
	{
		TSharedRef<SGridPanel> G = SNew(SGridPanel);
		const int32 B1 = FMath::Min(B0 + 9, R->Holes.Num());
		G->AddSlot(0, 0).Padding(FMargin(0, 0, 10, 2))[Text(TEXT("HOLE"), 10, Soft, "Bold")];
		G->AddSlot(0, 1).Padding(FMargin(0, 0, 10, 2))[Text(TEXT("PAR"), 10, Soft, "Bold")];
		for (int32 p = 0; p < R->Players.Num(); p++) G->AddSlot(0, 2 + p).Padding(FMargin(0, 1, 10, 1))[Text(R->Players[p].Name, 12, R->Players[p].Colour, "Bold")];
		int32 Par = 0;
		TArray<int32> Tot; Tot.Init(0, R->Players.Num());
		for (int32 h = B0; h < B1; h++)
		{
			const FOTGHistoryHole& H = R->Holes[h];
			const int32 Col = 1 + h - B0;
			const bool bNow = h == Ctx.HoleRec;
			G->AddSlot(Col, 0).HAlign(HAlign_Center).Padding(FMargin(2, 0, 2, 2))[Text(FString::FromInt(H.Number), 11, bNow ? Gold : Soft, "Bold")];
			G->AddSlot(Col, 1).HAlign(HAlign_Center).Padding(FMargin(2, 0, 2, 2))[Text(FString::FromInt(H.Par), 11, Soft)];
			Par += H.Par;
			for (int32 p = 0; p < R->Players.Num() && p < H.Scores.Num(); p++)
			{
				const FOTGHistoryScore& Sc = H.Scores[p];
				const bool bPlayed = Sc.Strokes > 0;
				if (bPlayed) Tot[p] += Sc.Strokes;
				bMulls |= Sc.Mulligans > 0;
				G->AddSlot(Col, 2 + p).Padding(FMargin(2, 1))
				[
					SNew(SBox).MinDesiredWidth(30).HeightOverride(24)
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).HAlign(HAlign_Center).VAlign(VAlign_Center)
						.BorderBackgroundColor(bPlayed ? ScoreColour(Sc.Strokes - H.Par) : FLinearColor(1, 1, 1, 0.03f))
						[
							// (a mulligan taken: a small M beside the score)
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bPlayed ? FString::FromInt(Sc.Strokes) : FString(), 13, Ink, "Bold")]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(Sc.Mulligans ? 1 : 0, 0, 0, 0)[Text(!Sc.Mulligans ? FString() : Sc.Mulligans > 1 ? FString::Printf(TEXT("M%d"), Sc.Mulligans) : FString(TEXT("M")), 7, Ink, "Bold")]
						]
					]
				];
			}
		}
		const int32 TotCol = 1 + B1 - B0;
		G->AddSlot(TotCol, 0).Padding(FMargin(10, 0, 0, 2))[Text(TEXT("TOT"), 10, Soft, "Bold")];
		G->AddSlot(TotCol, 1).Padding(FMargin(10, 0, 0, 2))[Text(FString::FromInt(Par), 11, Soft)];
		for (int32 p = 0; p < R->Players.Num(); p++) G->AddSlot(TotCol, 2 + p).VAlign(VAlign_Center).Padding(FMargin(10, 1, 0, 1))[Text(Tot[p] ? FString::FromInt(Tot[p]) : FString(TEXT("-")), 13, Ink, "Bold")];
		V->AddSlot().AutoHeight().Padding(0, B0 ? 8 : 0, 0, 0)[G];
	}
	// (each player's total to par, of the holes played)
	TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
	for (int32 p = 0; p < R->Players.Num(); p++)
		if (R->HolesPlayed(p))
			Sum->AddSlot().AutoWidth().Padding(0, 0, 16, 0)[Text(FString::Printf(TEXT("%s %s thru %d"), *R->Players[p].Name, *ToPar(R->Strokes(p) - R->Par(p)), R->HolesPlayed(p)), 13, R->Players[p].Colour, "Bold")];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Sum];
	if (bMulls) V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Text(TEXT("M  mulligan taken"), 10, Soft)];
	Set(TEXT("card"), Card2(V));
}

// ------------------------------------------------------------------ this round's numbers

void FOTGSecondPanels::BuildStats()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	const FString Who = R && R->Players.IsValidIndex(Ctx.Player) ? R->Players[Ctx.Player].Name : FString();
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Title(TEXT("Round stats"), Who)];
	if (!R || !R->Players.IsValidIndex(Ctx.Player) || !R->HolesPlayed(Ctx.Player))
	{
		V->AddSlot().AutoHeight()[Note(TEXT("Fairways, greens, putts and more, once a hole is finished."), 300)];
		Set(TEXT("stats"), Card2(V, 330));
		return;
	}
	const otg::history::FStats St = otg::history::Stats(*R, Ctx.Player);
	V->AddSlot().AutoHeight()[Pair(TEXT("Score"), FString::Printf(TEXT("%d  (%s) thru %d"), St.Strokes, *ToPar(St.ToPar()), St.Holes), Gold)];
	V->AddSlot().AutoHeight()[Pair(TEXT("Fairways"), Pct(St.Fairways, St.FairwayChances))];
	if (St.MissLeft + St.MissRight) V->AddSlot().AutoHeight()[Pair(TEXT("   missed left / right"), FString::Printf(TEXT("%d / %d"), St.MissLeft, St.MissRight))];
	V->AddSlot().AutoHeight()[Pair(TEXT("Greens in regulation"), Pct(St.Gir, St.GirChances))];
	if (St.PuttHoles) V->AddSlot().AutoHeight()[Pair(TEXT("Putts"), FString::Printf(TEXT("%d  (%.2f a hole)"), St.Putts, double(St.Putts) / St.PuttHoles))];
	if (St.ThreePutts) V->AddSlot().AutoHeight()[Pair(TEXT("Three-putts"), FString::FromInt(St.ThreePutts), PBad)];
	if (St.ScrambleChances) V->AddSlot().AutoHeight()[Pair(TEXT("Scrambling"), Pct(St.Scrambles, St.ScrambleChances))];
	if (St.SandChances) V->AddSlot().AutoHeight()[Pair(TEXT("Sand saves"), Pct(St.SandSaves, St.SandChances))];
	if (St.Penalties) V->AddSlot().AutoHeight()[Pair(TEXT("Penalties"), FString::FromInt(St.Penalties), PBad)];
	if (St.Drives) V->AddSlot().AutoHeight()[Pair(TEXT("Driving"), FString::Printf(TEXT("%s avg, %s longest"), *otg::units::Distance(St.DriveSum / St.Drives), *otg::units::Distance(St.LongestDrive)))];
	if (St.ClosestApproach >= 0) V->AddSlot().AutoHeight()[Pair(TEXT("Closest approach"), otg::units::Short(St.ClosestApproach))];
	if (St.LongestPutt > 0) V->AddSlot().AutoHeight()[Pair(TEXT("Longest putt holed"), otg::units::Short(St.LongestPutt))];
	if (St.Birdies + St.Eagles) V->AddSlot().AutoHeight()[Pair(TEXT("Birdies or better"), FString::FromInt(St.Birdies + St.Eagles), PGood)];
	if (St.bSg)
	{
		auto Sg = [](double X) { return FMath::Abs(X) < 0.05 ? FString(TEXT("0.0")) : FString::Printf(TEXT("%+.1f"), X); };
		auto SgC = [](double X) { return X > 0.05 ? PGood : X < -0.05 ? PBad : Ink; };
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Text(TEXT("STROKES GAINED (TOUR AVERAGE)"), 10, Soft, "Bold")];
		V->AddSlot().AutoHeight()[Pair(TEXT("Off the tee"), Sg(St.SgTee), SgC(St.SgTee))];
		V->AddSlot().AutoHeight()[Pair(TEXT("Approach"), Sg(St.SgApproach), SgC(St.SgApproach))];
		V->AddSlot().AutoHeight()[Pair(TEXT("Short game"), Sg(St.SgShort), SgC(St.SgShort))];
		V->AddSlot().AutoHeight()[Pair(TEXT("Putting"), Sg(St.SgPutt), SgC(St.SgPutt))];
	}
	Set(TEXT("stats"), Card2(V, 330));
}

// ------------------------------------------------------------------ this hole before

void FOTGSecondPanels::BuildHoleMap()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (!R || !R->Holes.IsValidIndex(Ctx.HoleRec) || !R->Players.IsValidIndex(Ctx.Player))
	{
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Title(TEXT("This hole before"))];
		V->AddSlot().AutoHeight()[Note(TEXT("Every shot you've hit on this hole in past rounds, drawn from above, and how you've scored on it."), 260)];
		Set(TEXT("holemap"), Card2(V, 290));
		return;
	}
	const FOTGHistoryHole& Hole = R->Holes[Ctx.HoleRec];
	const FString Key = R->Players[Ctx.Player].Key();
	TArray<FOTGHistoryShot> Shots;
	TArray<TPair<FLinearColor, bool>> Look;
	int32 Times = 0, Sum = 0, Best = 0, Under = 0, Over = 0;
	double DriveSum = 0; int32 Drives = 0;
	for (const TSharedPtr<const FOTGHistoryRound>& P : Past)
	{
		const int32 Pi = P->PlayerOf(Key);
		for (int32 h = 0; h < P->Holes.Num(); h++)
		{
			const FOTGHistoryHole& PH = P->Holes[h];
			if (PH.Number != Hole.Number) continue;
			if (PH.Scores.IsValidIndex(Pi) && PH.Scores[Pi].Strokes > 0)
			{
				const int32 St = PH.Scores[Pi].Strokes;
				Times++; Sum += St; Best = Best ? FMath::Min(Best, St) : St;
				if (St < PH.Par) Under++; else if (St > PH.Par) Over++;
			}
			for (const FOTGHistoryShot& S : P->Shots)
				if (S.Hole == h && S.Player == Pi)
				{
					if (Shots.Num() < 300) { Shots.Add(S); Look.Emplace(FLinearColor(0.55f, 0.75f, 1.f, 0.4f), false); }
					if (S.Stroke == 1 && Hole.Par >= 4 && !S.IsPutt()) { DriveSum += S.Total; Drives++; }
				}
		}
	}
	for (const FOTGHistoryShot& S : R->Shots)
		if (S.Hole == Ctx.HoleRec) { Shots.Add(S); Look.Emplace(R->Players.IsValidIndex(S.Player) ? R->Players[S.Player].Colour : Gold, true); }
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Title(FString::Printf(TEXT("Hole %d before"), Hole.Number), FString::Printf(TEXT("par %d"), Hole.Par))];
	V->AddSlot().AutoHeight()[SNew(SBox).WidthOverride(260).HeightOverride(380)[SNew(SOTGHoleShots, Hole, Shots, Look)]];
	if (Times)
	{
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Pair(TEXT("Played"), FString::Printf(TEXT("%d time%s"), Times, Times == 1 ? TEXT("") : TEXT("s")))];
		V->AddSlot().AutoHeight()[Pair(TEXT("Average"), FString::Printf(TEXT("%.1f  (%s)"), double(Sum) / Times, *ToParF(double(Sum) / Times - Hole.Par)))];
		V->AddSlot().AutoHeight()[Pair(TEXT("Best"), FString::Printf(TEXT("%d  (%s)"), Best, *ToPar(Best - Hole.Par)), Best < Hole.Par ? PGood : Ink)];
		V->AddSlot().AutoHeight()[Pair(TEXT("Under / over par"), FString::Printf(TEXT("%d / %d"), Under, Over))];
		if (Drives) V->AddSlot().AutoHeight()[Pair(TEXT("Tee shots average"), otg::units::Distance(DriveSum / Drives))];
	}
	else V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Note(TEXT("Your first time on this hole: today's shots are drawn as they're hit."), 260)];
	Set(TEXT("holemap"), Card2(V, 290));
}

// ------------------------------------------------------------------ this course before

void FOTGSecondPanels::BuildCourse()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Title(TEXT("This course before"), Past.Num() ? FString::Printf(TEXT("%d round%s"), Past.Num(), Past.Num() == 1 ? TEXT("") : TEXT("s")) : FString())];
	if (!R || !R->Players.IsValidIndex(Ctx.Player)) { V->AddSlot().AutoHeight()[Note(TEXT("Your rounds on this course, once a round's under way."), 340)]; Set(TEXT("course"), Card2(V, 380)); return; }
	const FString Key = R->Players[Ctx.Player].Key();
	if (!Past.Num())
	{
		V->AddSlot().AutoHeight()[Note(TEXT("Your first round here: from next time, this shows your best, your average and how today compares."), 340)];
		Set(TEXT("course"), Card2(V, 380));
		return;
	}
	int32 Full = 0, Best = TNumericLimits<int32>::Max(), BestPar = 0;
	double SumToPar = 0;
	FString BestWhen;
	for (const TSharedPtr<const FOTGHistoryRound>& P : Past)
	{
		const int32 Pi = P->PlayerOf(Key);
		if (P->HolesPlayed(Pi) < P->HolesPlanned || P->HolesPlanned < 9) continue;
		Full++;
		SumToPar += P->Strokes(Pi) - P->Par(Pi);
		if (P->Strokes(Pi) - P->Par(Pi) < Best - BestPar || Best == TNumericLimits<int32>::Max()) { Best = P->Strokes(Pi); BestPar = P->Par(Pi); BestWhen = P->WhenText(false); }
	}
	V->AddSlot().AutoHeight()[Pair(TEXT("Rounds here"), FString::Printf(TEXT("%d  (%d finished)"), Past.Num(), Full))];
	if (Full)
	{
		V->AddSlot().AutoHeight()[Pair(TEXT("Best"), FString::Printf(TEXT("%d  (%s), %s"), Best, *ToPar(Best - BestPar), *BestWhen), PGood)];
		V->AddSlot().AutoHeight()[Pair(TEXT("Average"), ToParF(SumToPar / Full))];
	}
	// (today against your average after the same holes)
	if (R->HolesPlayed(Ctx.Player))
	{
		double Avg = 0; int32 N = 0;
		TSet<int32> Numbers;
		for (const FOTGHistoryHole& H : R->Holes) if (H.Scores.IsValidIndex(Ctx.Player) && H.Scores[Ctx.Player].Strokes > 0) Numbers.Add(H.Number);
		for (const TSharedPtr<const FOTGHistoryRound>& P : Past)
		{
			const int32 Pi = P->PlayerOf(Key);
			int32 D = 0, Got = 0;
			for (const FOTGHistoryHole& H : P->Holes)
				if (Numbers.Contains(H.Number) && H.Scores.IsValidIndex(Pi) && H.Scores[Pi].Strokes > 0) { D += H.Scores[Pi].Strokes - H.Par; Got++; }
			if (Got == Numbers.Num()) { Avg += D; N++; }
		}
		const int32 Today = R->Strokes(Ctx.Player) - R->Par(Ctx.Player);
		if (N)
		{
			const double Diff = Today - Avg / N;
			V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Pair(FString::Printf(TEXT("Today thru %d"), Numbers.Num()), FString::Printf(TEXT("%s  (usually %s)"), *ToPar(Today), *ToParF(Avg / N)),
				Diff < -0.4 ? PGood : Diff > 0.4 ? PBad : Ink)];
		}
	}
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[Text(TEXT("LAST ROUNDS HERE"), 10, Soft, "Bold")];
	for (int32 i = 0; i < Past.Num() && i < 5; i++)
	{
		const FOTGHistoryRound& P = *Past[i];
		const int32 Pi = P.PlayerOf(Key);
		const int32 Hp = P.HolesPlayed(Pi);
		V->AddSlot().AutoHeight()[Pair(P.WhenText(false), Hp ? FString::Printf(TEXT("%d  (%s)%s"), P.Strokes(Pi), *ToPar(P.Strokes(Pi) - P.Par(Pi)), Hp < P.HolesPlanned ? *FString::Printf(TEXT(" thru %d"), Hp) : TEXT("")) : FString(TEXT("-")))];
	}
	Set(TEXT("course"), Card2(V, 380));
}

// ------------------------------------------------------------------ the club in hand

void FOTGSecondPanels::BuildClub()
{
	const FOTGHistoryRound* R = Ctx.Live.Get();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	const FString Club = Ctx.Club;
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Title(TEXT("Club averages"), otg::history::ClubName(Club))];
	if (!R || !R->Players.IsValidIndex(Ctx.Player) || Club.IsEmpty() || Club == TEXT("PT"))
	{
		V->AddSlot().AutoHeight()[Note(Club == TEXT("PT") ? TEXT("Your averages show for the clubs you swing; not the putter.") : TEXT("Your averages with the club in hand, across every round."), 340)];
		Set(TEXT("club"), Card2(V, 380));
		return;
	}
	const FString Key = R->Players[Ctx.Player].Key();
	// (every full shot with it: not penalised, not from the green; this round's last)
	TArray<const FOTGHistoryShot*> Mine;
	int32 Newest = -1;
	auto Take = [&](const FOTGHistoryRound& Rd, int32 Pi) {
		for (const FOTGHistoryShot& S : Rd.Shots)
			if (S.Player == Pi && S.Club == Club && !S.IsPutt() && S.End == EOTGShotEnd::Rest && S.Carry > 5) Mine.Add(&S);
	};
	for (const TSharedPtr<const FOTGHistoryRound>& P : AllMine) Take(*P, P->PlayerOf(Key));
	const int32 BeforeToday = Mine.Num();
	Take(*R, Ctx.Player);
	if (Mine.Num() > BeforeToday) Newest = Mine.Num() - 1;
	if (!Mine.Num()) { V->AddSlot().AutoHeight()[Note(TEXT("No full shots with this club yet: they're averaged here as you hit them."), 340)]; Set(TEXT("club"), Card2(V, 380)); return; }
	double Carry = 0, Total = 0, Left = 0, Right = 0;
	int32 NL = 0, NR = 0;
	struct FAvg { double S = 0; int32 N = 0; void Add(double X) { S += X; N++; } FString F(TFunction<FString(double)> Fn) const { return N ? Fn(S / N) : FString(); } } Ball, Launch, Spin, ClubSp, Smash, Attack, Path, Face;
	TArray<FVector2D> Pts;
	for (const FOTGHistoryShot* S : Mine)
	{
		Carry += S->Carry; Total += S->Total;
		if (S->Offline < 0) { Left += S->Offline; NL++; } else { Right += S->Offline; NR++; }
		if (S->Sent(OTGShotData::BallSpeed)) Ball.Add(S->BallMph);
		if (S->Sent(OTGShotData::Launch)) Launch.Add(S->Vla);
		if (S->Sent(OTGShotData::TotalSpin)) Spin.Add(S->TotalSpin);
		if (S->Sent(OTGShotData::ClubSpeed)) ClubSp.Add(S->ClubMph);
		if (S->Sent(OTGShotData::Smash)) Smash.Add(S->Smash);
		if (S->Sent(OTGShotData::Attack)) Attack.Add(S->Aoa);
		if (S->Sent(OTGShotData::Path)) Path.Add(S->Path);
		if (S->Sent(OTGShotData::Face)) Face.Add(S->Face);
		Pts.Add(FVector2D(S->Offline, S->Carry));
	}
	const int32 N = Mine.Num();
	TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
	L->AddSlot().AutoHeight()[Pair(TEXT("Shots"), FString::FromInt(N))];
	L->AddSlot().AutoHeight()[Pair(TEXT("Carry"), otg::units::Distance(Carry / N), Gold)];
	L->AddSlot().AutoHeight()[Pair(TEXT("Total"), otg::units::Distance(Total / N))];
	if (NL) L->AddSlot().AutoHeight()[Pair(TEXT("Misses left"), FString::Printf(TEXT("%d, avg %s"), NL, *otg::units::Distance(-Left / NL)))];
	if (NR) L->AddSlot().AutoHeight()[Pair(TEXT("Misses right"), FString::Printf(TEXT("%d, avg %s"), NR, *otg::units::Distance(Right / NR)))];
	auto Deg = [](double X) { return FString::Printf(TEXT("%.1f°"), X); };
	auto LR = [](double X) { return FMath::Abs(X) < 0.05 ? FString(TEXT("0.0°")) : FString::Printf(TEXT("%.1f° %s"), FMath::Abs(X), X > 0 ? TEXT("R") : TEXT("L")); };
	if (Ball.N) L->AddSlot().AutoHeight()[Pair(TEXT("Ball speed"), Ball.F([](double X) { return otg::units::Speed(X, 1); }))];
	if (Launch.N) L->AddSlot().AutoHeight()[Pair(TEXT("Launch"), Launch.F(Deg))];
	if (Spin.N) L->AddSlot().AutoHeight()[Pair(TEXT("Spin"), Spin.F([](double X) { return Rpm(X); }))];
	// (the club's own numbers: only where the launch monitor measures the club)
	if (ClubSp.N) L->AddSlot().AutoHeight()[Pair(TEXT("Club speed"), ClubSp.F([](double X) { return otg::units::Speed(X, 1); }))];
	if (Smash.N) L->AddSlot().AutoHeight()[Pair(TEXT("Smash"), Smash.F([](double X) { return FString::Printf(TEXT("%.2f"), X); }))];
	if (Attack.N) L->AddSlot().AutoHeight()[Pair(TEXT("Attack"), Attack.F([](double X) { return FString::Printf(TEXT("%+.1f°"), X); }))];
	if (Path.N) L->AddSlot().AutoHeight()[Pair(TEXT("Path"), Path.F(LR))];
	if (Face.N) L->AddSlot().AutoHeight()[Pair(TEXT("Face"), Face.F(LR))];
	if (Newest >= 0)
	{
		const FOTGHistoryShot& S = *Mine[Newest];
		const double D = S.Carry - Carry / N;
		L->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Pair(TEXT("Last one"), FString::Printf(TEXT("%s (%s%s)"), *otg::units::Distance(S.Carry), D >= 0 ? TEXT("+") : TEXT("-"), *otg::units::Distance(FMath::Abs(D))), Gold)];
	}
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(230)[L]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(14, 0, 0, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(170).HeightOverride(200)[SNew(SOTGDispersion, Pts, Newest)]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 0)[Text(TEXT("where they land (gold: the last)"), 10, Soft)]
		]
	];
	Set(TEXT("club"), Card2(V));
}

// ------------------------------------------------------------------ the swing replay

void FOTGSecondPanels::BuildSwing()
{
	FSwing& W = *Swing;
	TWeakPtr<FSwing> SW = Swing;
	auto Step = [SW](int32 By) {
		if (TSharedPtr<FSwing> X = SW.Pin()) if (const FOTGSwingClip* C = X->Clip())
		{
			X->bPlay = false;
			const int32 F = FMath::Clamp(X->FrameAt(X->T) + By, 0, C->Times.Num() - 1);
			X->T = C->Times[F];
			X->Show(F);
		}
	};
	Set(TEXT("swing"), Card2(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[Text(TEXT("SWING REPLAY"), 12, Soft, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(W.Info, STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Gold)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SAssignNew(W.Picture, SBox).WidthOverride(480).HeightOverride(360)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.6f))]
				+ SOverlay::Slot()[SNew(SImage).Image(W.Brush.Get()).Visibility_Lambda([SW]() { const TSharedPtr<FSwing> X = SW.Pin(); return X && X->FrameShown >= 0 ? EVisibility::HitTestInvisible : EVisibility::Hidden; })]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(24)
				[
					SAssignNew(W.Words, STextBlock).Font(Font(13)).ColorAndOpacity(Soft).WrapTextAt(420).Justification(ETextJustify::Center)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Play / pause"), [SW]() { if (TSharedPtr<FSwing> X = SW.Pin()) { if (const FOTGSwingClip* C = X->Clip()) { if (!X->bPlay && X->T >= C->Length() - 0.01) X->T = 0; X->bPlay = !X->bPlay; } } }, 12)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Frame -"), [Step]() { Step(-1); }, 12)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Frame +"), [Step]() { Step(1); }, 12)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Impact"), [SW]() { if (TSharedPtr<FSwing> X = SW.Pin()) if (const FOTGSwingClip* C = X->Clip()) { X->bPlay = false; X->T = FMath::Max(0.0, C->ShotT - 0.6); X->Show(X->FrameAt(X->T)); } }, 12)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[Check(TEXT("Slow motion"), false, [SW](bool b) { if (TSharedPtr<FSwing> X = SW.Pin()) X->bSlow = b; }, 12)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Earlier swing"), [SW]() { if (TSharedPtr<FSwing> X = SW.Pin()) if (X->Index > 0) { X->Index--; X->T = 0; X->bPlay = true; X->FrameShown = -1; } }, 12)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Later swing"), [SW]() { if (TSharedPtr<FSwing> X = SW.Pin()) if (X->Index + 1 < X->Clips.Num()) { X->Index++; X->T = 0; X->bPlay = true; X->FrameShown = -1; } }, 12)]
		], 510));
}

void FOTGSecondPanels::TickSwing(float Dt)
{
	FSwing& W = *Swing;
	UOTGLaunchMonitorSubsystem* L = LM();
	// (a new swing caught: kept, and played from the start)
	if (L)
		if (const TSharedPtr<const FOTGSwingClip> C = L->GetSwingClip(); C && C->Serial != W.LastSerial)
		{
			W.LastSerial = C->Serial;
			W.Clips.Add(C);
			if (W.Clips.Num() > 5) W.Clips.RemoveAt(0);
			W.Index = W.Clips.Num() - 1;
			W.T = 0;
			W.bPlay = true;
			W.FrameShown = -1;
		}
	const FOTGSwingClip* C = W.Clip();
	if (W.Words)
	{
		FString Say;
		if (!C) { FString Why; Say = !SwingAvailable(Why) ? Why : L ? L->GetSwingCameraText() : FString(); if (Say.IsEmpty()) Say = TEXT("The camera's on: your next swing plays here."); }
		W.Words->SetText(FText::FromString(Say));
		W.Words->SetVisibility(C ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	}
	if (W.Info) W.Info->SetText(FText::FromString(C ? FString::Printf(TEXT("%s  ·  swing %d of %d%s"), *otg::history::ClubName(C->Club), W.Index + 1, W.Clips.Num(), W.bSlow ? TEXT("  ·  ¼ speed") : TEXT("")) : FString()));
	if (!C || !C->Times.Num()) return;
	if (W.bPlay)
	{
		W.T += Dt * (W.bSlow ? 0.25 : 1.0);
		// (played through, then a moment's pause, then again)
		if (W.T > C->Length() + 1.0) W.T = 0;
	}
	W.Show(W.FrameAt(FMath::Min(W.T, C->Length())));
}
