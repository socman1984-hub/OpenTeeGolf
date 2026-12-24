// See SOTGSecondScreen.h.

#include "UI/Hud/SOTGSecondScreen.h"

#include "UI/OTGUi.h"
#include "App/OTGPrefs.h"
#include "Algo/StableSort.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ImageUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGSecond, Log, All);

using namespace otg::ui;

namespace
{
	const FLinearColor LitGold(0.85f, 0.68f, 0.25f, 0.9f);
	const double Gap = 6;          // (between parts kept apart, and snapped side by side)
	const double SnapPx = 14;      // (how near an edge a part's dragged to snap to it)

	// A small drawn sign: a padlock (shut or open) or the menu's three lines
	class SOTGGlyph : public SLeafWidget
	{
	public:
		enum class EKind : uint8 { Lock, Menu };
		SLATE_BEGIN_ARGS(SOTGGlyph) {}
			SLATE_ARGUMENT(EKind, Kind)
			SLATE_ATTRIBUTE(bool, Shut)
			SLATE_ATTRIBUTE(FLinearColor, Colour)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Kind = A._Kind; Shut = A._Shut; Colour = A._Colour; SetVisibility(EVisibility::HitTestInvisible); }
		virtual FVector2D ComputeDesiredSize(float) const override { return Kind == EKind::Lock ? FVector2D(14, 16) : FVector2D(20, 16); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FLinearColor C = Colour.Get();
			if (C.A <= 0.01f) return Layer;
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			auto Rect = [&](float X, float Y, float W, float H) {
				FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), White, ESlateDrawEffect::None, C);
			};
			if (Kind == EKind::Menu)
			{
				for (int32 i = 0; i < 3; i++) Rect(1, 2 + i * 5.5f, 18, 2.5f);
				return Layer + 1;
			}
			// (the body, then the shackle: an arch over it - lifted and off to the side when open)
			Rect(1, 7, 12, 9);
			const bool bShut = Shut.Get();
			const float Lift = bShut ? 0.f : 3.f, Cx = 7.f;
			TArray<FVector2f> P;
			for (int32 i = 0; i <= 12; i++)
			{
				const float A = UE_PI * i / 12.f;
				P.Add(FVector2f(Cx - 4.f * FMath::Cos(A), 5.f - Lift - 4.f * FMath::Sin(A)));
			}
			P.Insert(FVector2f(Cx - 4.f, 7.f - Lift * 0.3f), 0);
			if (bShut) P.Add(FVector2f(Cx + 4.f, 7.f));
			FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), P, ESlateDrawEffect::None, C, true, 2.f);
			return Layer + 1;
		}
	private:
		EKind Kind = EKind::Lock;
		TAttribute<bool> Shut;
		TAttribute<FLinearColor> Colour;
	};

	bool Overlaps(const FBox2D& A, const FBox2D& B, double Pad = 0)
	{
		return A.Min.X < B.Max.X + Pad && B.Min.X - Pad < A.Max.X && A.Min.Y < B.Max.Y + Pad && B.Min.Y - Pad < A.Max.Y;
	}
}

// ------------------------------------------------------------------ one part

void SOTGScreenPiece::Construct(const FArguments& Args)
{
	// (its top: its name, "drag to move" or "locked", and its lock - seen while the mouse is over it -
	// and an outline: gold, red while it's dragged onto another part)
	auto Lit = [this]() { return IsHovered() || bDrag; };
	// (hidden while what it shows is - who's winning, playing alone - so it can't be taken hold of unseen)
	const TSharedRef<SWidget> Content = Args._Content.Widget;
	SetVisibility(TAttribute<EVisibility>::CreateLambda([Content]() { return Content->GetVisibility() == EVisibility::Collapsed ? EVisibility::Collapsed : EVisibility::Visible; }));
	const FString Label = Args._Label.ToUpper();
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(8, 2, 3, 2))
				.BorderBackgroundColor_Lambda([this, Lit]() { return Lit() ? (Locked() ? FLinearColor(0.55f, 0.62f, 0.7f, 0.92f) : LitGold) : FLinearColor::Transparent; })
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(11, "Bold"))
						.Text_Lambda([this, Label]() { return FText::FromString(Label + (Locked() ? TEXT("   ·   locked") : TEXT("   ·   drag to move"))); })
						.ColorAndOpacity_Lambda([Lit]() { return Lit() ? FSlateColor(FLinearColor(0.05f, 0.07f, 0.05f)) : FSlateColor(FLinearColor::Transparent); })
					]
					// (the lock: click to lock or unlock; a faint one stays on a locked part)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(5, 1))
						.ToolTipText_Lambda([this]() { return FText::FromString(Locked() ? TEXT("Locked in place: click to unlock") : TEXT("Click to lock it in place")); })
						.BorderBackgroundColor_Lambda([this, Lit]() { return Lit() ? FLinearColor(0, 0, 0, 0.18f) : FLinearColor::Transparent; })
						.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E) {
							if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
							if (OnLock) OnLock();
							return FReply::Handled();
						})
						[
							SNew(SOTGGlyph).Kind(SOTGGlyph::EKind::Lock)
							.Shut_Lambda([this]() { return Locked(); })
							.Colour_Lambda([this, Lit]() { return Lit() ? FLinearColor(0.05f, 0.07f, 0.05f) : Locked() ? FLinearColor(0.75f, 0.8f, 0.85f, 0.45f) : FLinearColor::Transparent; })
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[Args._Content.Widget]
		]
		+ SOverlay::Slot()
		[
			SNew(SImage).Visibility(EVisibility::HitTestInvisible)
			.Image_Lambda([this, Lit]() {
				static const FSlateRoundedBoxBrush On(FLinearColor::Transparent, 4.f, LitGold, 2.f);
				static const FSlateRoundedBoxBrush Cool(FLinearColor::Transparent, 4.f, FLinearColor(0.55f, 0.62f, 0.7f, 0.92f), 2.f);
				static const FSlateRoundedBoxBrush Bad(FLinearColor::Transparent, 4.f, FLinearColor(0.95f, 0.3f, 0.25f, 0.95f), 3.f);
				static const FSlateNoResource None;
				if (bDrag && IsBlocked && IsBlocked()) return static_cast<const FSlateBrush*>(&Bad);
				return Lit() ? static_cast<const FSlateBrush*>(Locked() ? &Cool : &On) : static_cast<const FSlateBrush*>(&None);
			})
		]
	];
}

FReply SOTGScreenPiece::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || Locked()) return FReply::Unhandled();
	bDrag = true;
	Grab = Event.GetScreenSpacePosition() - FVector2D(Geometry.GetAbsolutePosition());
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SOTGScreenPiece::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDrag || !HasMouseCapture()) return FReply::Unhandled();
	if (OnDrag) OnDrag(Event.GetScreenSpacePosition() - Grab, false);
	return FReply::Handled();
}

FReply SOTGScreenPiece::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDrag) return FReply::Unhandled();
	bDrag = false;
	if (OnDrag) OnDrag(Event.GetScreenSpacePosition() - Grab, true);
	return FReply::Handled().ReleaseMouseCapture();
}

FCursorReply SOTGScreenPiece::OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	if (Locked()) return FCursorReply::Cursor(EMouseCursor::Default);
	return FCursorReply::Cursor(bDrag ? EMouseCursor::GrabHandClosed : EMouseCursor::GrabHand);
}

// ------------------------------------------------------------------ the screen

namespace
{
	TSharedPtr<SWindow> TheWindow;
	TSharedPtr<SOTGSecondScreen> TheRoot;
	FPlatformRect TheRect;
	FDelegateHandle ExitHandle;

	// Each part's own place, until it's dragged: down the left the hole, the shot data and the launch
	// monitor; across the top the wind and who's winning; the minimap on the right; the second screen's
	// own parts in the middle and along the bottom (kept apart, any that land on another move off it)
	FVector2D DefaultPlace(const FString& Id)
	{
		if (Id == TEXT("hole")) return FVector2D(0.02, 0.03);
		if (Id == TEXT("caddie")) return FVector2D(0.02, 0.27);
		if (Id == TEXT("wind")) return FVector2D(0.36, 0.03);
		if (Id == TEXT("standings")) return FVector2D(0.56, 0.03);
		if (Id == TEXT("map")) return FVector2D(0.80, 0.05);
		if (Id == TEXT("shots")) return FVector2D(0.02, 0.42);
		if (Id == TEXT("lm")) return FVector2D(0.02, 0.88);
		if (Id == TEXT("tracer")) return FVector2D(0.30, 0.22);
		if (Id == TEXT("swing")) return FVector2D(0.56, 0.22);
		if (Id == TEXT("roundshots")) return FVector2D(0.30, 0.55);
		if (Id == TEXT("card")) return FVector2D(0.30, 0.80);
		if (Id == TEXT("holemap")) return FVector2D(0.80, 0.50);
		if (Id == TEXT("course")) return FVector2D(0.56, 0.55);
		if (Id == TEXT("club")) return FVector2D(0.56, 0.70);
		if (Id == TEXT("stats")) return FVector2D(0.02, 0.62);
		return FVector2D(0.4, 0.4);
	}

	void CloseWindow()
	{
		if (TheWindow.IsValid())
		{
			TheWindow->SetContent(SNullWidget::NullWidget);   // (the root kept for the next time)
			if (FSlateApplication::IsInitialized()) FSlateApplication::Get().RequestDestroyWindow(TheWindow.ToSharedRef());
		}
		TheWindow.Reset();
	}

	// The monitor chosen (the first that isn't the main one for "auto"; the main one when there's no other)
	bool PickMonitor(FPlatformRect& Out)
	{
		FDisplayMetrics M;
		FDisplayMetrics::RebuildDisplayMetrics(M);
		if (!M.MonitorInfo.Num()) return false;
		const FString Want = otg::prefs::SecondMonitor();
		const FMonitorInfo* Pick = nullptr;
		if (Want != TEXT("auto")) Pick = M.MonitorInfo.FindByPredicate([&](const FMonitorInfo& I) { return I.ID == Want; });
		if (!Pick) Pick = M.MonitorInfo.FindByPredicate([](const FMonitorInfo& I) { return !I.bIsPrimary; });
		if (!Pick) Pick = &M.MonitorInfo[0];
		Out = Pick->DisplayRect;
		return Out.Right > Out.Left && Out.Bottom > Out.Top;
	}
}

void SOTGSecondScreen::Construct(const FArguments&)
{
	ChildSlot
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.012f, 0.022f, 0.016f, 1.f)).Padding(0)
		[
			SAssignNew(Scaler, SDPIScaler).DPIScale_Lambda([]() { return otg::prefs::SecondSize() / 100.f; })
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SAssignNew(Canvas, SCanvas)]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(Waiting, SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("Big Splash Golf"), 30, Ink, "Bold")]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Text(TEXT("The shot data, the minimap, the round's history and the launch monitor show here during a round."), 15, Soft)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(TEXT("Pick what goes here with the menu at the top right; drag each part where you like, and lock it there."), 13, Soft)]
				]
				// (the menu's button, top right: faint until the mouse is over it)
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 8, 10, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(9, 7))
						.ToolTipText(FText::FromString(TEXT("The second screen's parts and layout")))
						.BorderBackgroundColor_Lambda([this]() { return IsMenuShown() ? LitGold : FLinearColor(0.1f, 0.14f, 0.11f, 0.7f); })
						.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E) {
							if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
							ShowMenu(!IsMenuShown());
							return FReply::Handled();
						})
						[
							SNew(SOTGGlyph).Kind(SOTGGlyph::EKind::Menu)
							.Colour_Lambda([this]() {
								// (bright while the mouse is anywhere near the top right, or the menu's open)
								const bool bNear = IsMenuShown() || (Canvas.IsValid() && [this]() {
									const FGeometry G = GetTickSpaceGeometry();
									const FVector2D M = FSlateApplication::Get().GetCursorPos();
									if (!G.IsUnderLocation(FVector2f(M))) return false;
									const FVector2D L = FVector2D(G.AbsoluteToLocal(FVector2f(M)));
									return L.X > G.GetLocalSize().X - 260 && L.Y < 160;
								}());
								return IsMenuShown() ? FLinearColor(0.05f, 0.07f, 0.05f) : FLinearColor(1, 1, 1, bNear ? 0.95f : 0.28f);
							})
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 6, 0, 0)[SAssignNew(MenuSlot, SBox).Visibility(EVisibility::Collapsed)]
				]
			]
		]
	];
}

// ------------------------------------------------------------------ laying out

FVector2D SOTGSecondScreen::SizeOf(const FString& Id) const
{
	const TSharedPtr<SOTGScreenPiece> P = Shown.FindRef(Id);
	return P ? FVector2D(P->GetDesiredSize()) : FVector2D::ZeroVector;
}

bool SOTGSecondScreen::IsShownPiece(const FString& Id) const
{
	const TSharedPtr<SOTGScreenPiece> P = Shown.FindRef(Id);
	return P && P->GetVisibility() != EVisibility::Collapsed && P->GetDesiredSize().X > 1;
}

FVector2D SOTGSecondScreen::Clamp(const FVector2D& At, const FVector2D& Size) const
{
	return FVector2D(FMath::Clamp(At.X, 0.0, FMath::Max(0.0, CanvasSize.X - Size.X)), FMath::Clamp(At.Y, 0.0, FMath::Max(0.0, CanvasSize.Y - Size.Y)));
}

FVector2D SOTGSecondScreen::Snap(const FString& Id, FVector2D At, const FVector2D& Size) const
{
	if (!otg::prefs::SecondSnap()) return At;
	// (each edge's candidates: the window's, and every other part's - lined up with it, or beside it)
	TArray<double> Xs = { 0.0, CanvasSize.X - Size.X }, Ys = { 0.0, CanvasSize.Y - Size.Y };
	const bool bOverlapOk = !otg::prefs::SecondApart();
	for (const FString& O : Order)
	{
		if (O == Id || !IsShownPiece(O) || !Actual.Contains(O)) continue;
		const FVector2D A = Actual[O], S = SizeOf(O);
		Xs.Append({ A.X, A.X + S.X - Size.X });
		Ys.Append({ A.Y, A.Y + S.Y - Size.Y });
		// (parts let overlap, and this one put well on top of that one - more than a snap's reach into it
		// both ways: it stays on top, lined up with its edges at most, never snapped out beside it)
		const double Ix = FMath::Min(At.X + Size.X, A.X + S.X) - FMath::Max(At.X, A.X), Iy = FMath::Min(At.Y + Size.Y, A.Y + S.Y) - FMath::Max(At.Y, A.Y);
		if (bOverlapOk && Ix > SnapPx && Iy > SnapPx) continue;
		Xs.Append({ A.X + S.X + Gap, A.X - Gap - Size.X });
		Ys.Append({ A.Y + S.Y + Gap, A.Y - Gap - Size.Y });
	}
	auto Pick = [](double V, const TArray<double>& C) {
		double Best = V, D = SnapPx;
		for (double X : C) if (FMath::Abs(X - V) < D) { D = FMath::Abs(X - V); Best = X; }
		return Best;
	};
	return FVector2D(Pick(At.X, Xs), Pick(At.Y, Ys));
}

FVector2D SOTGSecondScreen::Nearest(const FVector2D& Want, const FVector2D& Size, const TArray<FBox2D>& Taken, bool* bFreeOut) const
{
	if (bFreeOut) *bFreeOut = true;
	auto Free = [&](const FVector2D& P) {
		const FBox2D B(P, P + Size);
		for (const FBox2D& T : Taken) if (Overlaps(B, T, Gap - 0.5)) return false;
		return true;
	};
	const FVector2D W = Clamp(Want, Size);
	if (Free(W)) return W;
	// (beside each part taken, above or below it - and in the corners two of them make - then anywhere
	// on a grid; the nearest that's free)
	TArray<double> Xs = { W.X, 0.0, CanvasSize.X - Size.X }, Ys = { W.Y, 0.0, CanvasSize.Y - Size.Y };
	for (const FBox2D& T : Taken)
	{
		Xs.Append({ T.Max.X + Gap, T.Min.X - Gap - Size.X, T.Min.X });
		Ys.Append({ T.Max.Y + Gap, T.Min.Y - Gap - Size.Y, T.Min.Y });
	}
	FVector2D Best = W;
	double BestD = TNumericLimits<double>::Max();
	auto Try = [&](const FVector2D& P0) {
		const FVector2D P = Clamp(P0, Size);
		const double D = FVector2D::DistSquared(P, W);
		if (D < BestD && Free(P)) { BestD = D; Best = P; }
	};
	for (double X : Xs) for (double Y : Ys) Try(FVector2D(X, Y));
	const double Step = 16;
	for (double Y = 0; Y <= CanvasSize.Y - Size.Y; Y += Step)
		for (double X = 0; X <= CanvasSize.X - Size.X; X += Step)
			if (FVector2D::DistSquared(FVector2D(X, Y), W) < BestD) Try(FVector2D(X, Y));
	if (BestD < TNumericLimits<double>::Max()) return Best;
	// (nowhere free: where it covers the least of the others, nearest first)
	if (bFreeOut) *bFreeOut = false;
	auto Covered = [&](const FVector2D& P) {
		const FBox2D B(P, P + Size);
		double A = 0;
		for (const FBox2D& T : Taken)
		{
			const double Ix = FMath::Min(B.Max.X, T.Max.X) - FMath::Max(B.Min.X, T.Min.X), Iy = FMath::Min(B.Max.Y, T.Max.Y) - FMath::Max(B.Min.Y, T.Min.Y);
			if (Ix > 0 && Iy > 0) A += Ix * Iy;
		}
		return A;
	};
	double BestA = TNumericLimits<double>::Max();
	for (double Y = 0; Y <= FMath::Max(0.0, CanvasSize.Y - Size.Y); Y += Step)
		for (double X = 0; X <= FMath::Max(0.0, CanvasSize.X - Size.X); X += Step)
		{
			const FVector2D P(X, Y);
			const double A = Covered(P) + FVector2D::Distance(P, W) * 0.01;
			if (A < BestA) { BestA = A; Best = P; }
		}
	return Best;
}

void SOTGSecondScreen::Settle(const FString& First)
{
	if (CanvasSize.X < 1 || CanvasSize.Y < 1) return;
	const bool bApart = otg::prefs::SecondApart();
	TArray<FBox2D> Taken;
	Crowded = 0;
	auto Put = [&](const FString& Id, bool bFixed) {
		const FVector2D S = SizeOf(Id);
		const FVector2D Want = Places.FindRef(Id) * CanvasSize;
		bool bFree = true;
		const FVector2D At = bFixed || !bApart ? Clamp(Want, S) : Nearest(Want, S, Taken, &bFree);
		if (!bFree) Crowded++;
		Actual.Add(Id, At);
		Taken.Add(FBox2D(At, At + S));
	};
	TArray<FString> Rest;
	// (the locked where they are; the one just put down next; then the rest from the top left)
	for (const FString& Id : Order)
	{
		if (!IsShownPiece(Id)) continue;
		if (otg::prefs::SecondLocked(Id)) Put(Id, true);
		else if (Id != First) Rest.Add(Id);
	}
	if (!First.IsEmpty() && IsShownPiece(First) && !otg::prefs::SecondLocked(First)) Put(First, false);
	Rest.Sort([this](const FString& A, const FString& B) {
		const FVector2D PA = Places.FindRef(A), PB = Places.FindRef(B);
		return PA.Y != PB.Y ? PA.Y < PB.Y : PA.X < PB.X;
	});
	for (const FString& Id : Rest) Put(Id, false);
}

void SOTGSecondScreen::SetPieces(const TArray<FPiece>& Pieces)
{
	Canvas->ClearChildren();
	Shown.Reset();
	Places.Reset();
	Actual.Reset();
	Sizes.Reset();
	Order.Reset();
	Blocked.Reset();
	// (added in the order they were last stacked, so the one on top where they overlap stays on top)
	TArray<FString> Front;
	otg::prefs::SecondFront().ParseIntoArray(Front, TEXT(","));
	TArray<const FPiece*> Sorted;
	for (const FPiece& P : Pieces) Sorted.Add(&P);
	Algo::StableSortBy(Sorted, [&Front](const FPiece* P) { return Front.IndexOfByKey(P->Id); });
	for (const FPiece* PP : Sorted)
	{
		const FPiece& P = *PP;
		if (!P.Widget.IsValid()) continue;
		const FString Id = P.Id;
		Order.Add(Id);
		FVector2D At;
		Places.Add(Id, otg::prefs::SecondPlace(Id, At) ? At : DefaultPlace(Id));
		TSharedRef<SOTGScreenPiece> Piece = SNew(SOTGScreenPiece).Label(P.Label)[P.Widget.ToSharedRef()];
		TWeakPtr<SOTGSecondScreen> Self = SharedThis(this);
		Piece->OnDrag = [Self, Id](const FVector2D& Abs, bool bDone) { if (TSharedPtr<SOTGSecondScreen> S = Self.Pin()) S->Dragged(Id, Abs, bDone); };
		Piece->OnLock = [Self, Id]() { if (TSharedPtr<SOTGSecondScreen> S = Self.Pin()) S->ToggleLock(Id); };
		Piece->IsLocked = [Id]() { return otg::prefs::SecondLocked(Id); };
		Piece->IsBlocked = [Self, Id]() { const TSharedPtr<SOTGSecondScreen> S = Self.Pin(); return S && S->Blocked == Id; };
		Shown.Add(Id, Piece);
		AddPieceSlot(Id, Piece);
	}
	Waiting->SetVisibility(Shown.Num() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	if (bMenu) BuildMenu();
}

FVector2D SOTGSecondScreen::PlaceOf(const FString& Id) const
{
	if (const FVector2D* A = Actual.Find(Id)) if (CanvasSize.X > 0 && CanvasSize.Y > 0) return *A / CanvasSize;
	return Places.Contains(Id) ? Places[Id] : DefaultPlace(Id);
}

void SOTGSecondScreen::Dragged(const FString& Id, const FVector2D& AbsTopLeft, bool bDone)
{
	const FGeometry G = Canvas->GetTickSpaceGeometry();
	CanvasSize = FVector2D(G.GetLocalSize());
	if (CanvasSize.X < 1 || CanvasSize.Y < 1) return;
	const FVector2D Size = SizeOf(Id);
	ToFront(Id);
	// (kept wholly on the window, snapped to an edge near it)
	FVector2D L = Clamp(FVector2D(G.AbsoluteToLocal(FVector2f(AbsTopLeft))), Size);
	L = Clamp(Snap(Id, L, Size), Size);
	TArray<FBox2D> Others;
	for (const FString& O : Order)
		if (O != Id && IsShownPiece(O) && Actual.Contains(O)) Others.Add(FBox2D(Actual[O], Actual[O] + SizeOf(O)));
	const bool bApart = otg::prefs::SecondApart();
	Blocked.Reset();
	if (bApart) for (const FBox2D& B : Others) if (Overlaps(FBox2D(L, L + Size), B)) { Blocked = Id; break; }
	Actual.Add(Id, L);
	if (!bDone) return;
	// (let go on another part: to the nearest free place; the others then laid out round it)
	Blocked.Reset();
	if (bApart) L = Nearest(L, Size, Others);
	Actual.Add(Id, L);
	const FVector2D F = L / CanvasSize;
	Places.Add(Id, F);
	otg::prefs::SetSecondPlace(Id, F);
	Settle(Id);
	UE_LOG(LogOTGSecond, Display, TEXT("Second screen: %s put at %.3f, %.3f"), *Id, F.X, F.Y);
}

// A part dragged goes on top of the others: its slot moved last on the canvas (drawn last), and the
// stacking kept for next time
void SOTGSecondScreen::ToFront(const FString& Id)
{
	const TSharedPtr<SOTGScreenPiece> P = Shown.FindRef(Id);
	if (!P || Order.Num() && Order.Last() == Id) return;
	const int32 At = Canvas->RemoveSlot(P.ToSharedRef());
	if (At == INDEX_NONE) return;
	AddPieceSlot(Id, P.ToSharedRef());
	Order.Remove(Id);
	Order.Add(Id);
	otg::prefs::SetSecondFront(FString::Join(Order, TEXT(",")));
}

void SOTGSecondScreen::AddPieceSlot(const FString& Id, const TSharedRef<SOTGScreenPiece>& Piece)
{
	// (where it shows: moved out of the others' way - or, before it's laid out, where the player put
	// it, as a share of the window - so it keeps its place on another monitor or at another size)
	TWeakPtr<SOTGScreenPiece> W = Piece;
	Canvas->AddSlot()
		.Position(TAttribute<FVector2D>::CreateLambda([this, Id, W]() {
			if (const FVector2D* A = Actual.Find(Id)) return *A;
			const TSharedPtr<SOTGScreenPiece> P = W.Pin();
			return Clamp(Places.FindRef(Id) * CanvasSize, P ? FVector2D(P->GetDesiredSize()) : FVector2D::ZeroVector);
		}))
		.Size(TAttribute<FVector2D>::CreateLambda([W]() { const TSharedPtr<SOTGScreenPiece> P = W.Pin(); return P ? FVector2D(P->GetDesiredSize()) : FVector2D::ZeroVector; }))
		[
			Piece
		];
}

void SOTGSecondScreen::ToggleLock(const FString& Id)
{
	const bool bLock = !otg::prefs::SecondLocked(Id);
	// (locked where it shows now: that's its place from here on)
	if (bLock && Actual.Contains(Id) && CanvasSize.X > 0 && CanvasSize.Y > 0)
	{
		Places.Add(Id, Actual[Id] / CanvasSize);
		otg::prefs::SetSecondPlace(Id, Places[Id]);
	}
	otg::prefs::SetSecondLocked(Id, bLock);
	Settle();
	UE_LOG(LogOTGSecond, Display, TEXT("Second screen: %s %s"), *Id, bLock ? TEXT("locked") : TEXT("unlocked"));
}

void SOTGSecondScreen::LockAll(bool bLock)
{
	for (const FString& Id : Order)
	{
		if (bLock && Actual.Contains(Id) && CanvasSize.X > 0 && CanvasSize.Y > 0)
		{
			Places.Add(Id, Actual[Id] / CanvasSize);
			otg::prefs::SetSecondPlace(Id, Places[Id]);
		}
		otg::prefs::SetSecondLocked(Id, bLock);
	}
	Settle();
}

void SOTGSecondScreen::TidyUp()
{
	if (CanvasSize.X < 1 || CanvasSize.Y < 1) return;
	// (the locked stay; the rest, biggest first, each in the first free place down the first column,
	// then the next - so they sit close together from the top left)
	TArray<FBox2D> Taken;
	TArray<FString> Rest;
	for (const FString& Id : Order)
	{
		if (!IsShownPiece(Id)) continue;
		if (otg::prefs::SecondLocked(Id)) { const FVector2D A = Actual.Contains(Id) ? Actual[Id] : Places.FindRef(Id) * CanvasSize; Taken.Add(FBox2D(A, A + SizeOf(Id))); }
		else Rest.Add(Id);
	}
	Rest.Sort([this](const FString& A, const FString& B) { return SizeOf(A).X * SizeOf(A).Y > SizeOf(B).X * SizeOf(B).Y; });
	for (const FString& Id : Rest)
	{
		const FVector2D S = SizeOf(Id);
		FVector2D At = FVector2D::ZeroVector;
		bool bFound = false;
		for (double X = 0; X <= CanvasSize.X - S.X && !bFound; X += 8)
			for (double Y = 0; Y <= CanvasSize.Y - S.Y && !bFound; Y += 8)
			{
				const FBox2D B(FVector2D(X, Y), FVector2D(X, Y) + S);
				bool bFree = true;
				for (const FBox2D& T : Taken) if (Overlaps(B, T, Gap - 0.5)) { bFree = false; break; }
				if (bFree) { At = FVector2D(X, Y); bFound = true; }
			}
		if (!bFound) At = Nearest(FVector2D::ZeroVector, S, Taken);   // (no room left: where it covers least)
		Taken.Add(FBox2D(At, At + S));
		Places.Add(Id, At / CanvasSize);
		otg::prefs::SetSecondPlace(Id, Places[Id]);
	}
	Settle();
	UE_LOG(LogOTGSecond, Display, TEXT("Second screen: tidied up (%d parts)"), Rest.Num());
}

void SOTGSecondScreen::ResetLayout()
{
	otg::prefs::ResetSecondPlaces();
	for (const FString& Id : Order) Places.Add(Id, DefaultPlace(Id));
	Settle();
}

void SOTGSecondScreen::Tick(const FGeometry& Geometry, const double Time, const float Dt)
{
	SCompoundWidget::Tick(Geometry, Time, Dt);
	if (!Canvas) return;
	// (laid out again when the window or any part changes size, shows or hides - not mid-drag)
	const FVector2D Now = FVector2D(Canvas->GetTickSpaceGeometry().GetLocalSize());
	bool bChanged = !Now.Equals(CanvasSize, 0.5);
	CanvasSize = Now;
	for (const FString& Id : Order)
	{
		const FVector2D S = IsShownPiece(Id) ? SizeOf(Id) : FVector2D::ZeroVector;
		const FVector2D* Was = Sizes.Find(Id);
		if (!Was || !Was->Equals(S, 0.5)) { Sizes.Add(Id, S); bChanged = true; }
	}
	for (const auto& P : Shown) if (P.Value->IsDragging()) return;
	if (bChanged) Settle();
}

// ------------------------------------------------------------------ the menu

bool SOTGSecondScreen::IsMenuShown() const
{
	return bMenu;
}

void SOTGSecondScreen::ShowMenu(bool bShow)
{
	bMenu = bShow;
	if (bShow) BuildMenu();
	MenuSlot->SetVisibility(bShow ? EVisibility::Visible : EVisibility::Collapsed);
}

void SOTGSecondScreen::BuildMenu()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("Second screen"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Close"), [this]() { ShowMenu(false); }, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 2, 0, 8)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(380)
		.Text(FText::FromString(TEXT("Tick what shows here. Move the mouse over a part to drag it by its top, or click its lock to keep it where it is.")))];
	// the parts, by group
	const TArray<FMenuItem> Items = MenuItems ? MenuItems() : TArray<FMenuItem>();
	if (!Items.Num())
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("The parts come with a round: start one to pick them."), 12, Soft)];
	FString Group;
	for (const FMenuItem& I : Items)
	{
		if (I.Group != Group)
		{
			Group = I.Group;
			V->AddSlot().AutoHeight().Padding(0, 8, 0, 3)[Text(Group.ToUpper(), 11, Gold, "Bold")];
		}
		const TFunction<void(bool)> Set = I.Set;
		TWeakPtr<SOTGSecondScreen> Self = SharedThis(this);
		V->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBox).IsEnabled(I.bAvailable)
			[
				Check(I.Label, I.bOn && I.bAvailable, [Set, Self](bool b) {
					if (Set) Set(b);
					if (TSharedPtr<SOTGSecondScreen> S = Self.Pin()) if (S->bMenu) S->BuildMenu();
				}, 13)
			]
		];
		if (!I.Note.IsEmpty())
			V->AddSlot().AutoHeight().Padding(26, 0, 0, 3)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FLinearColor(0.7f, 0.74f, 0.68f, 0.85f)).WrapTextAt(340).Text(FText::FromString(I.Note))];
		if (I.Extra.IsValid()) V->AddSlot().AutoHeight().Padding(26, 2, 0, 4)[I.Extra.ToSharedRef()];
	}
	// the layout
	V->AddSlot().AutoHeight().Padding(0, 12, 0, 3)[Text(TEXT("LAYOUT"), 11, Gold, "Bold")];
	V->AddSlot().AutoHeight().Padding(0, 1)[Check(TEXT("Snap to the edges and to other parts"), otg::prefs::SecondSnap(), [](bool b) { otg::prefs::SetSecondSnap(b); }, 13)];
	V->AddSlot().AutoHeight().Padding(0, 1)[Check(TEXT("Let parts overlap"), !otg::prefs::SecondApart(), [this](bool b) { otg::prefs::SetSecondApart(!b); Settle(); }, 13)];
	V->AddSlot().AutoHeight().Padding(26, 0, 0, 3)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FLinearColor(0.7f, 0.74f, 0.68f, 0.85f)).WrapTextAt(380)
		.Text_Lambda([]() { return FText::FromString(!otg::prefs::SecondApart()
			? (otg::prefs::SecondSnap() ? TEXT("A part let go on another stays on top of it - snapping only lines it up with that part's edges.") : TEXT("A part let go on another stays on top of it."))
			: TEXT("A part let go on another moves to the nearest free place.")); })];
	{
		const TArray<FString> SizeChoices = { TEXT("75"), TEXT("100"), TEXT("125"), TEXT("150"), TEXT("175"), TEXT("200"), TEXT("250") };
		const FString SizeNow = FString::FromInt(otg::prefs::SecondSize());
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("Size of the parts"), 13, Ink)]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).MinDesiredWidth(90)[Dropdown(SizeChoices, SizeChoices.Contains(SizeNow) ? SizeNow : FString(TEXT("125")), [](const FString& V) { return V + TEXT("%"); },
				[](const FString& V) { otg::prefs::SetSecondSize(FCString::Atoi(*V)); }, 13)]]
		];
	}
	// (the parts don't all fit: some sit on others)
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Warn).WrapTextAt(420)
		.Visibility_Lambda([this]() { return Crowded && otg::prefs::SecondApart() ? EVisibility::Visible : EVisibility::Collapsed; })
		.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("Not everything fits at this size: %d part%s had to go on top of others. Tidy up packs them closer; or untick some, or make the parts smaller."), Crowded, Crowded == 1 ? TEXT("") : TEXT("s"))); })
	];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Lock all"), [this]() { LockAll(true); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Unlock all"), [this]() { LockAll(false); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 5, 0)[Button(TEXT("Tidy up"), [this]() { TidyUp(); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("As it was"), [this]() { ResetLayout(); }, 12)]
	];
	MenuSlot->SetContent(
		SNew(SBox).WidthOverride(470).MaxDesiredHeight(TAttribute<FOptionalSize>::CreateLambda([this]() { return FOptionalSize(float(FMath::Max(300.0, CanvasSize.Y - 80))); }))
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.025f, 0.04f, 0.03f, 0.97f)).Padding(FMargin(16, 12))
			[
				SNew(SScrollBox) + SScrollBox::Slot()[V]
			]
		]);
}

// ------------------------------------------------------------------ the window

TSharedPtr<SOTGSecondScreen> SOTGSecondScreen::Get()
{
	return TheRoot;
}

TSharedPtr<SWindow> SOTGSecondScreen::Window()
{
	return TheWindow;
}

void SOTGSecondScreen::Sync()
{
	if (!FSlateApplication::IsInitialized()) return;
	if (!ExitHandle.IsValid())
		ExitHandle = FCoreDelegates::OnEnginePreExit.AddLambda([]() { CloseWindow(); TheRoot.Reset(); });
	if (!TheRoot.IsValid()) TheRoot = SNew(SOTGSecondScreen);
	FPlatformRect R;
	if (!otg::prefs::SecondScreen() || !PickMonitor(R)) { CloseWindow(); return; }
	if (TheWindow.IsValid() && R.Left == TheRect.Left && R.Top == TheRect.Top && R.Right == TheRect.Right && R.Bottom == TheRect.Bottom) return;
	CloseWindow();
	TheRect = R;
	// (the whole monitor, no border or title: a screen of its own. Never made the active window, so the
	// keys keep going to the course's; the mouse still drags its parts)
	TheWindow = SNew(SWindow)
		.Type(EWindowType::Normal)
		.Title(FText::FromString(TEXT("Big Splash Golf - second screen")))
		.ScreenPosition(FVector2D(R.Left, R.Top))
		.ClientSize(FVector2D(R.Right - R.Left, R.Bottom - R.Top))
		.AdjustInitialSizeAndPositionForDPIScale(false)
		.AutoCenter(EAutoCenter::None)
		.SaneWindowPlacement(false)
		.UseOSWindowBorder(false)
		.CreateTitleBar(false)
		.HasCloseButton(false)
		.SupportsMaximize(false)
		.SupportsMinimize(false)
		.SizingRule(ESizingRule::FixedSize)
		.LayoutBorder(FMargin(0))
		.UserResizeBorder(FMargin(0))
		.FocusWhenFirstShown(false)
		.ActivationPolicy(EWindowActivationPolicy::Never)
		[
			TheRoot.ToSharedRef()
		];
	FSlateApplication::Get().AddWindow(TheWindow.ToSharedRef(), true);
	UE_LOG(LogOTGSecond, Display, TEXT("Second screen opened at %d,%d (%d x %d)"), R.Left, R.Top, R.Right - R.Left, R.Bottom - R.Top);
}

TArray<FString> SOTGSecondScreen::Monitors(TArray<FString>& Labels)
{
	TArray<FString> Ids = { TEXT("auto") };
	Labels = { TEXT("Any other than the main one") };
	FDisplayMetrics M;
	FDisplayMetrics::RebuildDisplayMetrics(M);
	for (int32 i = 0; i < M.MonitorInfo.Num(); i++)
	{
		const FMonitorInfo& I = M.MonitorInfo[i];
		const FString Name = !I.FriendlyName.IsEmpty() ? I.FriendlyName : I.Name;
		Ids.Add(I.ID);
		Labels.Add(FString::Printf(TEXT("Monitor %d: %s (%d x %d)%s"), i + 1, *Name, I.DisplayRect.Right - I.DisplayRect.Left, I.DisplayRect.Bottom - I.DisplayRect.Top,
			I.bIsPrimary ? TEXT(", the main one") : TEXT("")));
	}
	return Ids;
}

bool SOTGSecondScreen::Shot(const FString& Name)
{
	if (!TheWindow.IsValid() || !FSlateApplication::IsInitialized()) return false;
	TArray<FColor> Px;
	FIntVector Size;
	if (!FSlateApplication::Get().TakeScreenshot(TheWindow.ToSharedRef(), Px, Size)) return false;
	for (FColor& C : Px) C.A = 255;
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Screenshots") / (Name + TEXT(".png"));
	const bool bOk = FFileHelper::SaveArrayToFile(Png, *Path);
	UE_LOG(LogOTGSecond, Display, TEXT("Second screen picture %s (%d x %d): %s"), *Path, Size.X, Size.Y, bOk ? TEXT("saved") : TEXT("failed"));
	return bOk;
}

bool SOTGSecondScreen::TestDrag(const FString& Id, const FVector2D& ByPx)
{
	if (!TheRoot.IsValid() || !TheWindow.IsValid() || !FSlateApplication::IsInitialized()) return false;
	const TSharedPtr<SOTGScreenPiece> P = TheRoot->Shown.FindRef(Id);
	if (!P) return false;
	// (taken by its top, where its name shows: pressed, moved in steps, let go - all at once, so the
	// real mouse moving meanwhile can't come between)
	if (P->IsDragging()) UE_LOG(LogOTGSecond, Display, TEXT("Second screen test: %s was still held from before"), *Id);
	const FGeometry G = P->GetTickSpaceGeometry();
	const FVector2D From = FVector2D(G.LocalToAbsolute(FVector2f(30, 8)));
	FSlateApplication& App = FSlateApplication::Get();
	const uint32 U = uint32(App.GetUserIndexForMouse());
	const TSet<FKey> Down = { EKeys::LeftMouseButton };
	App.ProcessMouseMoveEvent(FPointerEvent(U, FSlateApplication::CursorPointerIndex, From, From, TSet<FKey>(), EKeys::Invalid, 0, FModifierKeysState()));
	App.ProcessMouseButtonDownEvent(TheWindow->GetNativeWindow(), FPointerEvent(U, FSlateApplication::CursorPointerIndex, From, From, Down, EKeys::LeftMouseButton, 0, FModifierKeysState()));
	const bool bTaken = P->IsDragging();
	FVector2D Last = From;
	for (int32 s = 1; s <= 8; s++)
	{
		const FVector2D At = From + ByPx * (s / 8.0);
		App.ProcessMouseMoveEvent(FPointerEvent(U, FSlateApplication::CursorPointerIndex, At, Last, Down, EKeys::Invalid, 0, FModifierKeysState()));
		Last = At;
	}
	App.ProcessMouseButtonUpEvent(FPointerEvent(U, FSlateApplication::CursorPointerIndex, Last, Last, TSet<FKey>(), EKeys::LeftMouseButton, 0, FModifierKeysState()));
	UE_LOG(LogOTGSecond, Display, TEXT("Second screen test: %s %s by %.0f, %.0f%s"), *Id, bTaken ? TEXT("dragged") : TEXT("NOT taken hold of"), ByPx.X, ByPx.Y, P->IsDragging() ? TEXT(" (and NOT let go)") : TEXT(""));
	return bTaken;
}

bool SOTGSecondScreen::TestDragOnto(const FString& Id, const FString& Onto, const FVector2D& Inset)
{
	if (!TheRoot.IsValid() || !TheRoot->Actual.Contains(Id) || !TheRoot->Actual.Contains(Onto)) return false;
	return TestDrag(Id, TheRoot->Actual[Onto] + Inset - TheRoot->Actual[Id]);
}

bool SOTGSecondScreen::TestOn(const FString& A, const FString& B)
{
	if (!TheRoot.IsValid() || !TheRoot->Actual.Contains(A) || !TheRoot->Actual.Contains(B)) return false;
	const SOTGSecondScreen& S = *TheRoot;
	return Overlaps(FBox2D(S.Actual[A], S.Actual[A] + S.SizeOf(A)), FBox2D(S.Actual[B], S.Actual[B] + S.SizeOf(B)));
}

int32 SOTGSecondScreen::TestOverlaps()
{
	if (!TheRoot.IsValid()) return -1;
	SOTGSecondScreen& S = *TheRoot;
	int32 N = 0;
	for (int32 a = 0; a < S.Order.Num(); a++)
		for (int32 b = a + 1; b < S.Order.Num(); b++)
		{
			const FString& A = S.Order[a], &B = S.Order[b];
			if (!S.IsShownPiece(A) || !S.IsShownPiece(B) || !S.Actual.Contains(A) || !S.Actual.Contains(B)) continue;
			if (Overlaps(FBox2D(S.Actual[A], S.Actual[A] + S.SizeOf(A)), FBox2D(S.Actual[B], S.Actual[B] + S.SizeOf(B))))
			{
				N++;
				UE_LOG(LogOTGSecond, Display, TEXT("Second screen test: %s overlaps %s"), *A, *B);
			}
		}
	UE_LOG(LogOTGSecond, Display, TEXT("Second screen test: %d overlapping"), N);
	return N;
}
