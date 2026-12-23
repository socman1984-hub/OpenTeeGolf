// See SOTGEditCanvas.h. The course editor's map: drawing the course, and the mouse and keys on it.

#include "UI/Editor/SOTGEditCanvas.h"
#include "UI/Editor/SOTGCourseEditor.h"

#include "UI/OTGUi.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"

using namespace otg::ui;

namespace
{
	FLinearColor Hex(uint32 C, float A = 1.f) { return FLinearColor(FColor((C >> 16) & 255, (C >> 8) & 255, C & 255, uint8(A * 255))); }
	// the shapes' colours (editor.js SHAPES): fill, outline
	void ShapeColours(const FString& K, FLinearColor& Fill, FLinearColor& Line)
	{
		if (K == TEXT("fairway")) { Fill = Hex(0x76b446, 0.85f); Line = Hex(0xa6dc76); }
		else if (K == TEXT("green")) { Fill = Hex(0x62d65c, 0.92f); Line = Hex(0xc4ffbd); }
		else if (K == TEXT("tee")) { Fill = Hex(0x88c462, 0.92f); Line = Hex(0xdcffd0); }
		else if (K == TEXT("bunker")) { Fill = Hex(0xe8d7a5, 0.95f); Line = Hex(0xfff3cf); }
		else if (K == TEXT("water")) { Fill = Hex(0x3778af, 0.88f); Line = Hex(0x8fd0ff); }
		else if (K == TEXT("penalty")) { Fill = Hex(0xdc3228, 0.16f); Line = Hex(0xff5a48); }
		else if (K == TEXT("trees")) { Fill = Hex(0x287828, 0.28f); Line = Hex(0x8fe37f); }
		else if (K == TEXT("cartpath")) { Fill = Hex(0xd8d4c8, 0.9f); Line = Hex(0x5a5a5a); }
		else if (K == TEXT("parking")) { Fill = Hex(0x7a7a80, 0.7f); Line = Hex(0xd0d0d8); }
		else { Fill = FLinearColor::Transparent; Line = FLinearColor::White; }
	}
	int32 DrawRank(const FString& K)
	{
		static const TArray<FString> Order = { TEXT("oob"), TEXT("trees"), TEXT("parking"), TEXT("fairway"), TEXT("cartpath"), TEXT("tee"), TEXT("green"), TEXT("bunker"), TEXT("water"), TEXT("penalty") };
		return Order.IndexOfByKey(K);
	}
	FLinearColor TeeColour(const FString& T)
	{
		static const TMap<FString, uint32> C = { { TEXT("Black"), 0x1d1d1d }, { TEXT("Blue"), 0x2f62e8 }, { TEXT("White"), 0xffffff }, { TEXT("Green"), 0x22aa33 },
			{ TEXT("Yellow"), 0xeecc22 }, { TEXT("Red"), 0xdd2222 }, { TEXT("Junior"), 0xff8800 }, { TEXT("Par3"), 0x9a9a9a } };
		const uint32* V = C.Find(T);
		return Hex(V ? *V : 0xffffff);
	}
	FLinearColor BuildingColour(const FString& T)
	{
		static const TMap<FString, uint32> C = { { TEXT("house"), 0xe8c46a }, { TEXT("clubhouse"), 0xff7a59 }, { TEXT("garage"), 0x9fb6c9 }, { TEXT("shed"), 0xb8a07a },
			{ TEXT("barn"), 0xc0473a }, { TEXT("porch"), 0x7fd1b9 }, { TEXT("commercial"), 0xb48fe0 } };
		const uint32* V = C.Find(T);
		return Hex(V ? *V : 0xcfcfcf);
	}
	bool InPoly(const TArray<FVector2D>& P, const FVector2D& Q)
	{
		bool In = false;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
			if ((P[i].Y > Q.Y) != (P[j].Y > Q.Y) && Q.X < (P[j].X - P[i].X) * (Q.Y - P[i].Y) / (P[j].Y - P[i].Y) + P[i].X) In = !In;
		return In;
	}
	double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D D = B - A;
		const double L = D.SizeSquared();
		const double T = L > 0 ? FMath::Clamp(FVector2D::DotProduct(P - A, D) / L, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, A + D * T);
	}
	// (a line's nearest distance: a cart path's)
	double LineDist(const TArray<FVector2D>& P, const FVector2D& Q)
	{
		double D = TNumericLimits<double>::Max();
		for (int32 k = 0; k + 1 < P.Num(); k++) D = FMath::Min(D, SegDist(Q, P[k], P[k + 1]));
		return D;
	}
	// Ear clipping: a simple polygon's triangles (indices into P)
	void Triangulate(const TArray<FVector2D>& P, TArray<int32>& Out)
	{
		const int32 N = P.Num();
		if (N < 3) return;
		double A = 0;
		for (int32 i = 0, j = N - 1; i < N; j = i++) A += P[j].X * P[i].Y - P[i].X * P[j].Y;
		TArray<int32> V;
		for (int32 i = 0; i < N; i++) V.Add(A > 0 ? i : N - 1 - i);
		auto Cross = [&](int32 a, int32 b, int32 c) { return (P[b].X - P[a].X) * (P[c].Y - P[a].Y) - (P[b].Y - P[a].Y) * (P[c].X - P[a].X); };
		int32 Guard = 0;
		while (V.Num() > 3 && Guard++ < N * N)
		{
			bool bCut = false;
			for (int32 i = 0; i < V.Num(); i++)
			{
				const int32 a = V[(i + V.Num() - 1) % V.Num()], b = V[i], c = V[(i + 1) % V.Num()];
				if (Cross(a, b, c) <= 0) continue;
				bool bInside = false;
				for (int32 k : V)
				{
					if (k == a || k == b || k == c) continue;
					if (Cross(a, b, k) >= 0 && Cross(b, c, k) >= 0 && Cross(c, a, k) >= 0) { bInside = true; break; }
				}
				if (bInside) continue;
				Out.Append({ a, b, c });
				V.RemoveAt(i);
				bCut = true;
				break;
			}
			if (!bCut) break;   // (not simple: what's left as a fan)
		}
		for (int32 i = 1; i + 1 < V.Num(); i++) Out.Append({ V[0], V[i], V[i + 1] });
	}
	// (a round brush for a dot this many pixels across: a rounded box's corners no bigger than half
	// its side, or Slate draws it wrong - zoomed out, the trees' dots weren't drawn at all)
	const FSlateBrush* Round(float Side)
	{
		static TMap<int32, TSharedPtr<FSlateRoundedBoxBrush>> Cache;
		const int32 K = FMath::Clamp(FMath::RoundToInt32(Side), 2, 400);
		TSharedPtr<FSlateRoundedBoxBrush>& B = Cache.FindOrAdd(K);
		if (!B.IsValid()) B = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, K * 0.5f);
		return B.Get();
	}
}

void SOTGEditCanvas::Construct(const FArguments&, SOTGCourseEditor* InEditor)
{
	Ed = InEditor;
	SetClipping(EWidgetClipping::ClipToBounds);
}

FVector2D SOTGEditCanvas::ToScreen(const FVector2D& W) const
{
	return FVector2D((W.X - Cx) * Scale + Size.X / 2, Size.Y / 2 - (W.Y - Cz) * Scale);
}

FVector2D SOTGEditCanvas::ToWorld(const FVector2D& L) const
{
	return FVector2D((L.X - Size.X / 2) / Scale + Cx, (Size.Y / 2 - L.Y) / Scale + Cz);
}

void SOTGEditCanvas::Fit(const TArray<FVector2D>& Pts, double PadM)
{
	if (!Pts.Num()) return;
	FBox2D B(ForceInit);
	for (const FVector2D& P : Pts) B += P;
	B = B.ExpandBy(PadM);
	Cx = B.GetCenter().X; Cz = B.GetCenter().Y;
	const FVector2D S = B.GetSize();
	Scale = FMath::Clamp(FMath::Min(Size.X / FMath::Max(1.0, S.X), Size.Y / FMath::Max(1.0, S.Y)), 0.02, 40.0);
}

void SOTGEditCanvas::PolyFill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const TArray<FVector2D>& Pts, const FLinearColor& C) const
{
	if (Pts.Num() < 3 || C.A <= 0) return;
	TArray<FVector2D> S;
	for (const FVector2D& P : Pts) S.Add(ToScreen(P));
	TArray<int32> Tri;
	Triangulate(S, Tri);
	const FSlateRenderTransform& RT = G.GetAccumulatedRenderTransform();
	const FColor Col = C.ToFColor(true);
	TArray<FSlateVertex> V;
	for (const FVector2D& P : S) V.Add(FSlateVertex::Make(RT, FVector2f(P), FVector2f(0.5f, 0.5f), Col));
	TArray<SlateIndex> I;
	for (int32 t : Tri) I.Add(SlateIndex(t));
	const FSlateResourceHandle H = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	FSlateDrawElement::MakeCustomVerts(Out, Layer, H, V, I, nullptr, 0, 0);
}

void SOTGEditCanvas::PolyLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const TArray<FVector2D>& Pts, const FLinearColor& C, float W, bool bClosed) const
{
	if (Pts.Num() < 2) return;
	TArray<FVector2f> S;
	for (const FVector2D& P : Pts) S.Add(FVector2f(ToScreen(P)));
	if (bClosed) { const FVector2f First = S[0]; S.Add(First); }
	FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), S, ESlateDrawEffect::None, C, true, W);
}

// A closed outline in dashes (8 px on, 5 off, on the screen)
void SOTGEditCanvas::Dashed(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const TArray<FVector2D>& Pts, const FLinearColor& C, float W) const
{
	if (Pts.Num() < 2) return;
	const double On = 8, Off = 5;
	double Phase = 0;
	for (int32 k = 0; k < Pts.Num(); k++)
	{
		const FVector2D A = ToScreen(Pts[k]), B = ToScreen(Pts[(k + 1) % Pts.Num()]);
		const double Len = FVector2D::Distance(A, B);
		if (Len < 1e-3) continue;
		const FVector2D Dir = (B - A) / Len;
		double T = 0;
		while (T < Len)
		{
			const bool bOn = Phase < On;
			const double Step = FMath::Min(Len - T, bOn ? On - Phase : On + Off - Phase);
			if (bOn) FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), TArray<FVector2f>{ FVector2f(A + Dir * T), FVector2f(A + Dir * (T + Step)) }, ESlateDrawEffect::None, C, true, W);
			T += Step;
			Phase = FMath::Fmod(Phase + Step, On + Off);
		}
	}
}

void SOTGEditCanvas::Dot(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2D& P, float R, const FLinearColor& C, bool bOutline) const
{
	// (tiny: a square, as the web editor draws them)
	if (R < 2.f)
	{
		FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(FVector2D(3, 3), FSlateLayoutTransform(P - FVector2D(1.5, 1.5))), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, C);
		return;
	}
	if (bOutline) FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2D(2 * R + 3, 2 * R + 3), FSlateLayoutTransform(P - FVector2D(R + 1.5, R + 1.5))), Round(2 * R + 3), ESlateDrawEffect::None, FLinearColor(0, 0, 0, 0.8f));
	FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(FVector2D(2 * R, 2 * R), FSlateLayoutTransform(P - FVector2D(R, R))), Round(2 * R), ESlateDrawEffect::None, C);
}

void SOTGEditCanvas::Label(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2D& P, const FString& S, const FLinearColor& C) const
{
	const FSlateFontInfo F = Font(11, "Bold");
	const FVector2D T = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, F);
	FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(T + FVector2D(8, 4), FSlateLayoutTransform(P - FVector2D(4, 2))), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, FLinearColor(0, 0, 0, 0.7f));
	FSlateDrawElement::MakeText(Out, Layer + 1, G.ToPaintGeometry(T, FSlateLayoutTransform(P)), S, F, ESlateDrawEffect::None, C);
}

FVector2D SOTGEditCanvas::TurnKnob(const FOTGPlacedBuilding& B) const
{
	const FVector2D F = B.Front();
	return ToScreen(B.At() + F * (B.Depth / 2.0)) + FVector2D(F.X, -F.Y) * 24.0;
}

// The player's own buildings, fences, roads and tracks, edged in blue; the picked one in yellow with
// its handles: a building's to turn it, a line's points and the middles between them
void SOTGEditCanvas::PaintPlaced(FSlateWindowElementList& Out, int32 L, const FGeometry& G) const
{
	const FLinearColor Blue(0.45f, 0.8f, 1.f, 1.f);
	for (const FOTGPlacedLine& X : Ed->Struct.Lines)
	{
		const bool bSel = X.Id == Ed->SelPlaced;
		if (!bSel && !(X.Kind == TEXT("fence") ? Ed->bShowBuildings : Ed->bShowRoads)) continue;
		const TArray<FVector2D> P = X.Path(3);
		const FLinearColor Edge = bSel ? FLinearColor::Yellow : Blue;
		const float W = float(FMath::Max(2.0, X.HalfWidth() * 2 * Scale));
		if (X.Kind == TEXT("fence")) { PolyLine(Out, L, G, P, FLinearColor(0, 0, 0, 0.7f), 4.5f, false); PolyLine(Out, L + 1, G, P, bSel ? FLinearColor::Yellow : X.Look == TEXT("picket") ? FLinearColor::White : X.Look == TEXT("wood") ? FLinearColor(0.85f, 0.55f, 0.3f, 1.f) : FLinearColor(0.75f, 0.78f, 0.8f, 1.f), 2.5f, false); }
		else
		{
			PolyLine(Out, L, G, P, Edge, W + 3.f, false);
			PolyLine(Out, L + 1, G, P, X.Kind == TEXT("road") ? FLinearColor(0.05f, 0.055f, 0.065f, 1.f) : FLinearColor(0.32f, 0.29f, 0.26f, 1.f), W, false);
			if (X.Kind == TEXT("track") && W >= 5)
				for (double S : { -1.0, 1.0 })
				{
					TArray<FVector2D> R;
					for (int32 k = 0; k < P.Num(); k++) { const FVector2D T = (P[FMath::Min(k + 1, P.Num() - 1)] - P[FMath::Max(k - 1, 0)]).GetSafeNormal(); R.Add(P[k] + FVector2D(-T.Y, T.X) * (S * FOTGPlacedLine::GaugeM / 2)); }
					PolyLine(Out, L + 2, G, R, FLinearColor(0.8f, 0.8f, 0.82f, 1.f), 1.f, false);
				}
			else if (X.Kind == TEXT("track") || X.bLines) PolyLine(Out, L + 2, G, P, X.Kind == TEXT("track") ? FLinearColor(0.8f, 0.8f, 0.82f, 1.f) : FLinearColor(1.f, 0.85f, 0.3f, 0.9f), 1.f, false);
		}
		if (bSel)
			for (int32 k = 0; k < X.Pts.Num(); k++)
			{
				Dot(Out, L + 3, G, ToScreen(X.Pts[k]), 5.f, FLinearColor::Yellow);
				if (k + 1 < X.Pts.Num()) Dot(Out, L + 3, G, ToScreen((X.Pts[k] + X.Pts[k + 1]) / 2), 3.f, FLinearColor(1, 1, 1, 0.8f));
			}
	}
	for (const FOTGPlacedBuilding& B : Ed->Struct.Buildings)
	{
		const bool bSel = B.Id == Ed->SelPlaced;
		if (!bSel && !Ed->bShowBuildings) continue;
		const TArray<FVector2D> P = B.Footprint();
		const FLinearColor C = BuildingColour(B.Type == TEXT("shelter") ? FString(TEXT("porch")) : B.Type);
		PolyFill(Out, L + 1, G, P, FLinearColor(C.R, C.G, C.B, 0.8f));
		PolyLine(Out, L + 2, G, P, bSel ? FLinearColor::Yellow : Blue, 2.f, true);
		// (its front: a tick)
		const FVector2D F = B.Front(), M = B.At() + F * (B.Depth / 2.0);
		if (bSel)
		{
			const FVector2D K = TurnKnob(B);
			FSlateDrawElement::MakeLines(Out, L + 3, G.ToPaintGeometry(), TArray<FVector2f>{ FVector2f(ToScreen(M)), FVector2f(K) }, ESlateDrawEffect::None, FLinearColor::Yellow, true, 2.f);
			Dot(Out, L + 3, G, K, 6.f, FLinearColor::Yellow);
		}
		else PolyLine(Out, L + 2, G, { M, B.At() + F * (B.Depth * 0.25) }, Blue, 1.5f, false);
	}
}

int32 SOTGEditCanvas::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	Size = G.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(), White, ESlateDrawEffect::None, FLinearColor(0.06f, 0.08f, 0.06f, 1.f));
	if (!Ed || !Ed->bLoaded)
	{
		FSlateDrawElement::MakeText(Out, Layer + 1, G.ToPaintGeometry(FVector2D(400, 30), FSlateLayoutTransform(Size / 2 - FVector2D(120, 10))), FString(TEXT("Loading the course…")), Font(16), ESlateDrawEffect::None, FLinearColor::White);
		return Layer + 1;
	}
	const FOTGCourseSource& S = Ed->Src;
	int32 L = Layer + 1;
	// the picture: the aerial photo, or the ground's shading
	auto Picture = [&](const FSlateBrush* B, double X0, double Z1, double W, double H, const FLinearColor& Tint) {
		const FVector2D A = ToScreen(FVector2D(X0, Z1)), Bm = ToScreen(FVector2D(X0 + W, Z1 - H));
		FSlateDrawElement::MakeBox(Out, L, G.ToPaintGeometry(Bm - A, FSlateLayoutTransform(A)), B, ESlateDrawEffect::None, Tint);
	};
	// (the tracing view in its place while finding or drawing a shape, when on - T)
	if (Ed->bShowPhoto && Ed->ShowingTraceView()) Picture(Ed->TraceBrush.Get(), Ed->PhotoX0 + Ed->PhotoOffset().X, Ed->PhotoZ1 + Ed->PhotoOffset().Y, Ed->PhotoSizeM, Ed->PhotoSizeM, FLinearColor::White);
	else if (Ed->bShowPhoto && Ed->PhotoBrush.IsValid()) Picture(Ed->PhotoBrush.Get(), Ed->PhotoX0 + Ed->PhotoOffset().X, Ed->PhotoZ1 + Ed->PhotoOffset().Y, Ed->PhotoSizeM, Ed->PhotoSizeM, FLinearColor(0.85f, 0.85f, 0.85f, 1));
	else if (Ed->ShadeBrush.IsValid()) Picture(Ed->ShadeBrush.Get(), Ed->ShadeX0, Ed->ShadeZ1, Ed->ShadeW, Ed->ShadeH, FLinearColor::White);
	L++;
	// (Photo only - H, or the tick box over the map: nothing drawn over the photo, to see what's under it)
	if (Ed->bPhotoOnly)
	{
		Label(Out, L, G, FVector2D(12, 12), TEXT("Photo only - press H to show the course again"), FLinearColor(1.f, 0.85f, 0.35f, 1.f));
		return L + 2;
	}
	// the shapes, in the web editor's order (selected one last)
	TArray<int32> Order;
	for (int32 i = 0; i < S.Shapes.Num(); i++) Order.Add(i);
	Order.StableSort([&](int32 A, int32 B) { return DrawRank(S.Shapes[A].Kind) < DrawRank(S.Shapes[B].Kind); });
	for (int32 i : Order)
	{
		const FOTGSourceShape& Sh = S.Shapes[i];
		FLinearColor Fill, Line;
		ShapeColours(Sh.Kind, Fill, Line);
		if (Sh.bInner) Fill = FLinearColor(0.1f, 0.25f, 0.1f, 0.85f);   // (a cut-out: rough showing through)
		if (Ed->bShowPhoto && Ed->PhotoBrush.IsValid()) Fill.A *= 0.55f;
		if (Sh.IsLine())
		{
			// (a cart path: its line at its width, a dark edge either side)
			const float Wd = FMath::Max(2.f, float(Sh.Width * Scale));
			PolyLine(Out, L, G, Sh.Pts, Line, Wd + 2.f, false);
			PolyLine(Out, L + 1, G, Sh.Pts, Fill, Wd, false);
			continue;
		}
		PolyFill(Out, L, G, Sh.Pts, Fill);
		// (a shape traced from the aerial photo or generated - not the map's - dashed: bold until it's
		// looked over, amber or red when the tracing wasn't sure; the map's, the player's and the ones
		// looked over and kept solid - a kept one's thin dashes in its own colour vanished into its fill
		// over the photo, so after Accept all the outlines seemed to be gone)
		const FString From = Sh.Source();
		if ((From == TEXT("photo") || From == TEXT("gen")) && !Sh.bOk)
		{
			const bool bDoubt = From == TEXT("gen") || Sh.Conf < 0.5;
			const FLinearColor Dc = bDoubt ? FLinearColor(1.f, 0.35f, 0.25f, 1.f) : FLinearColor(1.f, 0.8f, 0.25f, 1.f);
			Dashed(Out, L + 1, G, Sh.Pts, Dc, 2.f);
		}
		else PolyLine(Out, L + 1, G, Sh.Pts, Line, Sh.Kind == TEXT("oob") ? 2.f : 1.f, true);
	}
	L += 2;
	// (and a badge on each still to be looked over: "Traced 79%" - "?" when unsure - or "Generated")
	for (const FOTGSourceShape& Sh : S.Shapes)
	{
		if (!Sh.ToReview() || Sh.Pts.Num() < 3) continue;
		FVector2D C = FVector2D::ZeroVector;
		for (const FVector2D& P : Sh.Pts) C += P;
		C /= Sh.Pts.Num();
		const bool bGen = Sh.Source() == TEXT("gen"), bDoubt = bGen || Sh.Conf < 0.5;
		const FString B = bGen ? FString(TEXT("Generated")) : FString::Printf(TEXT("Traced %d%%%s"), FMath::RoundToInt32(FMath::Max(0.0, Sh.Conf) * 100), bDoubt ? TEXT(" ?") : TEXT(""));
		// (small on the map: only once zoomed in enough to read, or always for the unsure ones)
		if (Scale < 1.2 && !bDoubt) continue;
		Label(Out, L, G, ToScreen(C) - FVector2D(24, 8), B, bDoubt ? FLinearColor(1.f, 0.45f, 0.35f, 1.f) : FLinearColor(1.f, 0.85f, 0.35f, 1.f));
	}
	L += 2;
	if (Ed->Shapes_Valid(Ed->SelShape))
	{
		const FOTGSourceShape& Sh = S.Shapes[Ed->SelShape];
		const bool bLine = Sh.IsLine();
		// (where it was before it was moved: a dashed ghost - Restore original shapes puts it back)
		if (Sh.Orig.Num() >= 2)
		{
			const TArray<FVector2D>& O = Sh.Orig;
			for (int32 k = 0; k < O.Num() - (bLine ? 1 : 0); k++)
				PolyLine(Out, L, G, TArray<FVector2D>{ O[k], O[k] * 0.4 + O[(k + 1) % O.Num()] * 0.6 }, FLinearColor(1, 1, 1, 0.6f), 1.f, false);
		}
		PolyLine(Out, L, G, Sh.Pts, FLinearColor(1, 0.85f, 0.2f, 1), 2.5f, !bLine);
		// its corners (dragged), and their middles (a new corner)
		for (int32 k = 0; k < Sh.Pts.Num(); k++)
		{
			Dot(Out, L + 1, G, ToScreen(Sh.Pts[k]), 4, FLinearColor::White);
			if (!bLine || k + 1 < Sh.Pts.Num()) Dot(Out, L + 1, G, ToScreen((Sh.Pts[k] + Sh.Pts[(k + 1) % Sh.Pts.Num()]) / 2), 2.5f, FLinearColor(1, 1, 1, 0.5f), false);
		}
		L += 3;
	}
	// the tall grass the game found in the photo, then what's painted (amber) and rubbed out (grey)
	if (Ed->bShowGrass && Ed->HeatherBrush.IsValid()) Picture(Ed->HeatherBrush.Get(), Ed->HeatherX0, Ed->HeatherZ1, Ed->HeatherW, Ed->HeatherH, FLinearColor::White);
	if (Ed->bShowGrass)
		for (const FOTGGrassStroke& St : S.TallGrass)
		{
			const FLinearColor C = St.bErase ? FLinearColor(0.5f, 0.5f, 0.5f, 0.45f) : FLinearColor(0.95f, 0.65f, 0.15f, 0.45f);
			const float W = FMath::Max(2.f, float(St.R * 2 * Scale));
			if (St.Pts.Num() == 1) Dot(Out, L, G, ToScreen(St.Pts[0]), W / 2, C, false);
			else PolyLine(Out, L, G, St.Pts, C, W, false);
		}
	L += 2;
	// the public roads (one taken out: a thin red line)
	if (Ed->bShowRoads)
		for (int32 r = 0; r < Ed->Roads.Num(); r++)
		{
			const SOTGCourseEditor::FRoad& R = Ed->Roads[r];
			const bool bGone = Ed->IsGone(R), bSel = r == Ed->SelRoad;
			PolyLine(Out, L, G, R.Pts, bSel ? FLinearColor(1.f, 1.f, 0.f, 0.8f) : bGone ? FLinearColor(1.f, 0.2f, 0.15f, 0.8f) : FLinearColor(0.16f, 0.17f, 0.2f, 0.6f),
				bGone ? 2.f : FMath::Max(2.f, float(R.Width * Scale)), false);
		}
	L += 1;
	// the buildings, in their type's colour (one taken out: a red outline)
	if (Ed->bShowBuildings)
		for (int32 b = 0; b < Ed->Buildings.Num(); b++)
		{
			const SOTGCourseEditor::FBuilding& B = Ed->Buildings[b];
			if (Ed->IsGone(B)) { PolyLine(Out, L + 1, G, B.Pts, b == Ed->SelBuilding ? FLinearColor::Yellow : FLinearColor(1.f, 0.2f, 0.15f, 0.8f), b == Ed->SelBuilding ? 2.f : 1.f, true); continue; }
			const FString* T = S.BuildingTypes.Find(B.Key);
			const FLinearColor C = BuildingColour(T ? *T : FString());
			PolyFill(Out, L, G, B.Pts, FLinearColor(C.R, C.G, C.B, b == Ed->SelBuilding ? 0.85f : 0.45f));
			PolyLine(Out, L + 1, G, B.Pts, b == Ed->SelBuilding ? FLinearColor::Yellow : C, b == Ed->SelBuilding ? 2.f : 1.f, true);
		}
	L += 2;
	PaintPlaced(Out, L, G);
	L += 5;
	// the trees: found (dark), removed (a cross), your own (bright, sized)
	if (Ed->bShowTrees)
	{
		for (int32 i = 0; i < Ed->Found.Num(); i++)
		{
			const SOTGCourseEditor::FFound& F = Ed->Found[i];
			const FVector2D P = ToScreen(F.P);
			if (P.X < -10 || P.Y < -10 || P.X > Size.X + 10 || P.Y > Size.Y + 10) continue;
			const bool bSel = i == Ed->SelFound || Ed->SelMany.Contains(i);
			const bool bOff = S.TreesOff.Contains(F.Kind);
			// (as the web editor draws them: the crown its size, dark with a light edge; too small for
			// that, a small square; each species its own colour when asked)
			const float R = float(FMath::Max(0.5, F.R) * Scale);
			FLinearColor C = R < 2.f ? FLinearColor(0.12f, 0.35f, 0.12f, 0.9f) : FLinearColor(0.086f, 0.28f, 0.094f, 0.6f);
			if (Ed->bColourSpecies) { C = FLinearColor::MakeFromHSV8(uint8(GetTypeHash(F.Kind) * 37 % 255), 190, 230); C.A = 0.9f; }
			if (bSel) C = FLinearColor(1, 0.85f, 0.2f, 1);
			else if (bOff) C = FLinearColor(0.45f, 0.45f, 0.45f, 0.6f);
			// (taken out in the game's tree designer: faded, a red cross through it; added there: a blue edge)
			const bool bOut = F.Design == 1 || F.Design == 2;
			if (bOut && !bSel) C.A *= 0.45f;
			if (R >= 2.f && !bSel) Dot(Out, L, G, P, R + 1.f, F.Design == 3 ? FLinearColor(0.45f, 0.8f, 1.f, 0.9f) : FLinearColor(0.59f, 0.86f, 0.51f, 0.55f));
			Dot(Out, L + 1, G, P, R, C, bSel);
			if (bOut)
			{
				const double X = FMath::Clamp(double(R) * 0.75, 4.0, 14.0);
				const FLinearColor Xc = bSel ? FLinearColor::Yellow : FLinearColor(1, 0.3f, 0.25f, 0.9f);
				FSlateDrawElement::MakeLines(Out, L + 2, G.ToPaintGeometry(), TArray<FVector2f>{ FVector2f(P + FVector2D(-X, -X)), FVector2f(P + FVector2D(X, X)) }, ESlateDrawEffect::None, Xc, true, 2);
				FSlateDrawElement::MakeLines(Out, L + 2, G.ToPaintGeometry(), TArray<FVector2f>{ FVector2f(P + FVector2D(-X, X)), FVector2f(P + FVector2D(X, -X)) }, ESlateDrawEffect::None, Xc, true, 2);
			}
		}
		for (int32 i = 0; i < S.RemovedTrees.Num(); i++)
		{
			const FVector2D P = ToScreen(S.RemovedTrees[i]);
			const FLinearColor C = i == Ed->SelRemoved ? FLinearColor::Yellow : FLinearColor(1, 0.3f, 0.25f, 0.85f);
			FSlateDrawElement::MakeLines(Out, L + 2, G.ToPaintGeometry(), TArray<FVector2f>{ FVector2f(P + FVector2D(-4, -4)), FVector2f(P + FVector2D(4, 4)) }, ESlateDrawEffect::None, C, true, 2);
			FSlateDrawElement::MakeLines(Out, L + 2, G.ToPaintGeometry(), TArray<FVector2f>{ FVector2f(P + FVector2D(-4, 4)), FVector2f(P + FVector2D(4, -4)) }, ESlateDrawEffect::None, C, true, 2);
		}
		for (int32 i = 0; i < S.UserTrees.Num(); i++)
		{
			const FOTGSourceTree& T = S.UserTrees[i];
			const float R = T.Size == TEXT("small") ? 3.f : T.Size == TEXT("large") ? 6.f : 4.5f;
			Dot(Out, L + 4, G, ToScreen(T.P), FMath::Max(1.5f, float(R * Scale)), i == Ed->SelTree ? FLinearColor(1, 0.85f, 0.2f, 1) : FLinearColor(0.35f, 0.95f, 0.35f, 0.95f));
		}
	}
	L += 5;
	// the grass biomes' areas (each biome its own colour) and the forests (green outlines), the picked
	// one brighter
	if (Ed->bShowGrass)
		for (int32 a = 0; a < Ed->Biomes.Areas.Num(); a++)
		{
			const FOTGBiomeArea& A = Ed->Biomes.Areas[a];
			const FLinearColor C = FLinearColor::MakeFromHSV8(uint8(GetTypeHash(A.Biome) % 255), 150, 230);
			PolyFill(Out, L, G, A.Pts, FLinearColor(C.R, C.G, C.B, a == Ed->SelArea ? 0.32f : 0.18f));
			PolyLine(Out, L + 1, G, A.Pts, FLinearColor(C.R, C.G, C.B, 0.9f), a == Ed->SelArea ? 2.5f : 1.2f, true);
			FVector2D Mid = FVector2D::ZeroVector;
			for (const FVector2D& Q : A.Pts) Mid += Q;
			Label(Out, L + 2, G, ToScreen(Mid / FMath::Max(1, A.Pts.Num())), A.Biome, FLinearColor::White);
		}
	if (Ed->bShowTrees)
		for (int32 f = 0; f < Ed->Design.Forests.Num(); f++)
		{
			const FOTGForest& F = Ed->Design.Forests[f];
			const bool bOn = f == Ed->SelForest;
			// (its outline only: a forest's is rarely convex, and the fill's a fan from its first corner)
			PolyLine(Out, L + 1, G, F.Pts, bOn ? FLinearColor(1, 0.85f, 0.2f, 1) : FLinearColor(0.35f, 1.f, 0.45f, 0.9f), bOn ? 2.5f : 1.5f, true);
			FVector2D Mid = FVector2D::ZeroVector;
			for (const FVector2D& Q : F.Pts) Mid += Q;
			Label(Out, L + 2, G, ToScreen(Mid / FMath::Max(1, F.Pts.Num())), F.Preset.IsSet() ? F.Name + TEXT(": ") + F.Preset.Name : F.Name, FLinearColor::White);
		}
	L += 3;
	// the holes: each one's line, the one being edited with its tees, aim points, green and pins
	for (int32 h = 0; h < S.Holes.Num(); h++)
	{
		const FOTGSourceHole& H = S.Holes[h];
		const bool bOn = h == Ed->HoleI;
		PolyLine(Out, L, G, Ed->HoleLine(H), bOn ? FLinearColor(1, 1, 1, 0.9f) : FLinearColor(1, 1, 1, 0.35f), bOn ? 2.f : 1.f, false);
		Label(Out, L + 1, G, ToScreen(H.Green) + FVector2D(8, -18), FString::FromInt(H.Number), bOn ? FLinearColor::Yellow : FLinearColor::White);
		if (!bOn)
		{
			// (the other holes' tees too, small and faint with their hole's number: the round puts
			// markers on every tee of every hole, so one left in the wrong place has to be findable)
			for (const auto& T : H.Tees)
			{
				FLinearColor C = TeeColour(T.Key); C.A = 0.55f;
				Dot(Out, L + 2, G, ToScreen(T.Value), 4, C);
				Label(Out, L + 2, G, ToScreen(T.Value) + FVector2D(6, -8), FString::FromInt(H.Number), FLinearColor(1, 1, 1, 0.55f));
			}
			continue;
		}
		for (const auto& T : H.Tees) Dot(Out, L + 3, G, ToScreen(T.Value), 6, TeeColour(T.Key));
		for (const FVector2D& A : H.Aims) Dot(Out, L + 3, G, ToScreen(A), 5, FLinearColor(1, 0.85f, 0.29f, 1));
		Dot(Out, L + 3, G, ToScreen(H.Green), 6, FLinearColor(1, 1, 1, 0.25f));
		for (const auto& P : H.Pins) Dot(Out, L + 3, G, ToScreen(P.Value), 4, FLinearColor(0.91f, 0.16f, 0.17f, 1));
	}
	L += 6;
	// what's being drawn, and the brush under the mouse
	// (a find's drag: traced round, a thin line closed back to where it began; a scribble, as wide as it counts)
	if (Ed->Mode == SOTGCourseEditor::EMode::Find && Drag == EDrag::Scribble && Ed->DrawPts.Num() >= 2)
	{
		if (SOTGCourseEditor::IsLasso(Ed->DrawPts))
		{
			PolyLine(Out, L, G, Ed->DrawPts, FLinearColor(0.4f, 1.f, 1.f, 0.95f), 2.5f, false);
			PolyLine(Out, L, G, { Ed->DrawPts.Last(), Ed->DrawPts[0] }, FLinearColor(0.4f, 1.f, 1.f, 0.45f), 1.5f, false);
		}
		else PolyLine(Out, L, G, Ed->DrawPts, FLinearColor(0.4f, 1.f, 1.f, 0.6f), float(FMath::Max(3.0, 2 * Ed->FindStrokeR() * Scale)), false);
	}
	if (Ed->bTraceView && (Ed->Mode == SOTGCourseEditor::EMode::Find || Ed->Mode == SOTGCourseEditor::EMode::Draw) && !Ed->bPhotoOnly)
		Label(Out, L, G, FVector2D(12, 12), Ed->bTraceBusy ? TEXT("Making the tracing view…") : TEXT("Tracing view - press T for the photo"), FLinearColor(0.4f, 1.f, 1.f, 1.f));
	if (Ed->Mode == SOTGCourseEditor::EMode::Draw && Ed->DrawPts.Num())
	{
		TArray<FVector2D> P = Ed->DrawPts;
		if (Hover.X >= 0) P.Add(ToWorld(Hover));
		PolyLine(Out, L, G, P, FLinearColor::Yellow, 2, false);
		for (const FVector2D& Q : Ed->DrawPts) Dot(Out, L + 1, G, ToScreen(Q), 3.5f, FLinearColor::Yellow);
	}
	if (Hover.X >= 0 && (Ed->Mode == SOTGCourseEditor::EMode::Cut || Ed->Mode == SOTGCourseEditor::EMode::Paint || Ed->Mode == SOTGCourseEditor::EMode::Erase))
	{
		const double R = (Ed->Mode == SOTGCourseEditor::EMode::Cut ? Ed->CutR : Ed->BrushR) * Scale;
		TArray<FVector2f> C;
		for (int32 k = 0; k <= 32; k++) C.Add(FVector2f(Hover + FVector2D(FMath::Cos(k * PI / 16), FMath::Sin(k * PI / 16)) * R));
		FSlateDrawElement::MakeLines(Out, L + 2, G.ToPaintGeometry(), C, ESlateDrawEffect::None, Ed->Mode == SOTGCourseEditor::EMode::Cut ? FLinearColor(1, 0.3f, 0.25f, 1) : FLinearColor(1, 0.75f, 0.2f, 1), true, 1.5f);
	}
	if (Drag == EDrag::Box)
	{
		const FVector2D A(FMath::Min(DragFrom.X, DragLast.X), FMath::Min(DragFrom.Y, DragLast.Y)), B(FMath::Max(DragFrom.X, DragLast.X), FMath::Max(DragFrom.Y, DragLast.Y));
		FSlateDrawElement::MakeBox(Out, L + 3, G.ToPaintGeometry(B - A, FSlateLayoutTransform(A)), White, ESlateDrawEffect::None, FLinearColor(1, 0.85f, 0.2f, 0.15f));
	}
	// what the player's own AI assistant changed, while its tab is open: each change ringed where it is -
	// pink what it added or changed, red (dashed) where it took something out, yellow (dashed) those
	// still waiting for the player's yes; the one shown from the list thicker
	if (Ed->CurrentTab() == SOTGCourseEditor::AssistTab && Ed->bAssistMarks && !Ed->bPhotoOnly)
	{
		auto Mark = [&](const SOTGCourseEditor::FAssistItem& Item, const FLinearColor& MarkC, bool bDash, bool bPicked)
		{
			if (!Item.bAt) return;
			TArray<FVector2D> Ring = Item.Pts;
			if (Ring.Num() < 3)
			{
				Ring.Reset();
				const double RingR = FMath::Max(Item.R + 3.0 / Scale, 7.0 / Scale);
				for (int32 q = 0; q < 32; q++) Ring.Add(Item.P + FVector2D(FMath::Cos(q * PI / 16), FMath::Sin(q * PI / 16)) * RingR);
			}
			if (bDash) Dashed(Out, L + 3, G, Ring, MarkC, bPicked ? 3.5f : 2.f);
			else PolyLine(Out, L + 3, G, Ring, MarkC, bPicked ? 3.5f : 2.f, true);
			Dot(Out, L + 3, G, ToScreen(Item.P), 3.5f, MarkC, true);
		};
		const FLinearColor Made(1.f, 0.37f, 0.82f, 1.f), Gone(1.f, 0.35f, 0.28f, 1.f), Waits(1.f, 0.82f, 0.29f, 1.f);
		for (const SOTGCourseEditor::FAssistSet& Set : Ed->AssistSets)
		{
			if (!Set.Undone.IsEmpty() || !Set.Archived.IsEmpty()) continue;   // (archived: put away, unmarked too)
			for (int32 k = 0; k < Set.Changes.Num(); k++)
			{
				const SOTGCourseEditor::FAssistItem& It = Set.Changes[k];
				if (It.bRemoved) continue;   // (taken out by the player: nothing there to mark)
				const bool bOut = It.Type == TEXT("remove_trees") || It.Type == TEXT("clear_tall_grass");
				Mark(It, bOut ? Gone : Made, bOut, Ed->AssistPicked == FString::Printf(TEXT("%s:%d"), *Set.Id, k));
			}
		}
		for (const SOTGCourseEditor::FAssistItem& Wait : Ed->AssistPending) Mark(Wait, Waits, true, Ed->AssistPicked == Wait.Id);
	}
	// what's different between the two versions compared, while the Versions tab is open: green what was
	// added, red what was taken out, yellow what changed - dashed as it was, solid as it is
	if (Ed->CurrentTab() == SOTGCourseEditor::HistoryTab && Ed->bHistMarks && !Ed->bPhotoOnly)
		for (int32 g = 0; g < Ed->HistGroups.Num(); g++)
			for (int32 k = 0; k < Ed->HistGroups[g].Items.Num(); k++)
			{
				const SOTGCourseEditor::FHistItem& It = Ed->HistGroups[g].Items[k];
				if (!It.bAt) continue;
				const FLinearColor HistC = SOTGCourseEditor::HistColour(It.What);
				const float LineW = Ed->HistPicked == FString::Printf(TEXT("%d:%d"), g, k) ? 4.f : 2.25f;
				if (It.Was.Num() >= 2) { if (It.bLine) PolyLine(Out, L + 3, G, It.Was, HistC * FLinearColor(1, 1, 1, 0.45f), LineW, false); else Dashed(Out, L + 3, G, It.Was, HistC, LineW); }
				if (It.bFrom) PolyLine(Out, L + 3, G, { It.From, It.P }, HistC, LineW, false);
				if (It.Pts.Num() >= 2) { PolyLine(Out, L + 3, G, It.Pts, HistC, LineW, !It.bLine); continue; }
				TArray<FVector2D> Ring;
				const double RingR = FMath::Max(It.R + 3.0 / Scale, 6.0 / Scale);
				for (int32 q = 0; q < 24; q++) Ring.Add(It.P + FVector2D(FMath::Cos(q * PI / 12), FMath::Sin(q * PI / 12)) * RingR);
				PolyLine(Out, L + 3, G, Ring, HistC, LineW, true);
			}
	// the scale
	const double M = FMath::Pow(10.0, FMath::FloorToDouble(FMath::LogX(10.0, 120.0 / Scale)));
	const double Bar = (120.0 / Scale >= 5 * M ? 5 * M : 120.0 / Scale >= 2 * M ? 2 * M : M);
	FSlateDrawElement::MakeLines(Out, L + 4, G.ToPaintGeometry(), TArray<FVector2f>{ FVector2f(16, Size.Y - 16), FVector2f(16 + Bar * Scale, Size.Y - 16) }, ESlateDrawEffect::None, FLinearColor::White, true, 3);
	Label(Out, L + 5, G, FVector2D(16, Size.Y - 36), FString::Printf(TEXT("%.0f m"), Bar), FLinearColor::White);
	return L + 6;
}

// ------------------------------------------------------------------ the mouse

FReply SOTGEditCanvas::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	if (!Ed || !Ed->bLoaded) return FReply::Unhandled();
	const FVector2D L = G.AbsoluteToLocal(E.GetScreenSpacePosition());
	const FVector2D W = ToWorld(L);
	FOTGCourseSource& S = Ed->Src;
	DragFrom = DragLast = L;
	bMoved = false;
	FReply Reply = FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	// (photo only: nothing to pick or change - any drag moves the map)
	if (Ed->bPhotoOnly) { Drag = EDrag::Pan; PanFrom = FVector2D(Cx, Cz); bPhotoOnlyDrag = true; return Reply; }
	bPhotoOnlyDrag = false;
	// (the right button: a corner of the picked shape taken away - a line keeps two, an area three -
	// or else the map moving)
	if (E.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (FOTGPlacedLine* X = Ed->Mode == SOTGCourseEditor::EMode::None ? Ed->Struct.Line(Ed->SelPlaced) : nullptr)
			for (int32 k = 0; k < X->Pts.Num(); k++)
				if (FVector2D::Distance(ToScreen(X->Pts[k]), L) < 8)
				{
					Drag = EDrag::None;
					if (X->Pts.Num() <= 2) { Ed->SetStatus(TEXT("It needs its last two points: delete the whole of it instead")); return Reply; }
					Ed->Change();
					X->Pts.RemoveAt(k);
					Ed->Changed();
					return Reply;
				}
		if (Ed->Mode == SOTGCourseEditor::EMode::None && Ed->Shapes_Valid(Ed->SelShape))
		{
			FOTGSourceShape& Sh = S.Shapes[Ed->SelShape];
			for (int32 k = 0; k < Sh.Pts.Num(); k++)
				if (FVector2D::Distance(ToScreen(Sh.Pts[k]), L) < 7)
				{
					if (Sh.Pts.Num() <= (Sh.IsLine() ? 2 : 3)) { Ed->SetStatus(TEXT("A shape needs its last corners: delete the whole shape instead")); Drag = EDrag::None; return Reply; }
					Ed->Change();
					if (!Sh.Orig.Num()) Sh.Orig = Sh.Pts;
					Sh.Pts.RemoveAt(k);
					Sh.bEdited = true;
					Ed->Changed();
					Drag = EDrag::None;
					return Reply;
				}
		}
		Drag = EDrag::Pan; PanFrom = FVector2D(Cx, Cz); return Reply;
	}
	if (E.GetEffectingButton() == EKeys::MiddleMouseButton) { Drag = EDrag::Pan; PanFrom = FVector2D(Cx, Cz); return Reply; }
	if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	using EM = SOTGCourseEditor::EMode;
	switch (Ed->Mode)
	{
	case EM::Draw: Ed->DrawPts.Add(W); Drag = EDrag::None; return Reply;
	case EM::PutBuilding: Ed->PutBuilding(W); Drag = EDrag::None; return Reply;
	case EM::Place: Ed->PlacePoint(W); Drag = EDrag::None; return Reply;
	// (finding: a click finds from there; a drag scribbles inside it, found from that when let go -
	// OnMouseButtonUp. The map moves with the right or middle button)
	case EM::Find: if (Ed->bPhotoBusy) { Drag = EDrag::None; return Reply; } Ed->DrawPts = { W }; Drag = EDrag::Scribble; return Reply;
	// (marking a forest: shift-click or shift-drag picks trees for it instead - Enter makes it)
	case EM::Forest:
		if (E.IsShiftDown()) { Drag = EDrag::Box; return Reply; }
		Ed->MarkForest(W); Drag = EDrag::None; return Reply;
	case EM::Patch: Ed->MarkPatch(W); Drag = EDrag::None; return Reply;
	case EM::Join: Ed->JoinForest(W); Drag = EDrag::None; return Reply;
	case EM::AddTree:
	{
		Ed->Change();
		FOTGSourceTree T; T.P = W; T.Size = Ed->TreeSize; T.Kind = Ed->TreeKind;
		S.UserTrees.Add(T);
		Ed->Changed();
		return Reply;
	}
	case EM::Cut: Ed->Change(); Ed->CutTrees(W); Drag = EDrag::Cut; return Reply;
	case EM::Paint: case EM::Erase:
	{
		Ed->Change();
		FOTGGrassStroke St; St.Pts = { W }; St.R = Ed->BrushR; St.bErase = Ed->Mode == EM::Erase;
		S.TallGrass.Add(St);
		Drag = EDrag::Brush;
		return Reply;
	}
	default: break;
	}
	// the picked thing of the player's own: its handles, or all of it moved
	if (const FOTGPlacedBuilding* B = Ed->Struct.Building(Ed->SelPlaced))
	{
		if (FVector2D::Distance(TurnKnob(*B), L) < 11) { Drag = EDrag::PlacedTurn; return Reply; }
		if (B->Over(W, 3 / Scale)) { Drag = EDrag::Placed; MoveOrig = { B->At() }; MoveFromW = W; return Reply; }
	}
	else if (FOTGPlacedLine* X = Ed->Struct.Line(Ed->SelPlaced))
	{
		for (int32 k = 0; k < X->Pts.Num(); k++) if (FVector2D::Distance(ToScreen(X->Pts[k]), L) < 8) { Ed->Change(); Drag = EDrag::PlacedPt; DragIndex = k; return Reply; }
		for (int32 k = 0; k + 1 < X->Pts.Num(); k++)
			if (FVector2D::Distance(ToScreen((X->Pts[k] + X->Pts[k + 1]) / 2), L) < 7) { Ed->Change(); X->Pts.Insert(W, k + 1); Drag = EDrag::PlacedPt; DragIndex = k + 1; return Reply; }
		if (X->DistTo(W) < X->HalfWidth() + 5 / Scale) { Drag = EDrag::Placed; MoveOrig = X->Pts; MoveFromW = W; return Reply; }
	}
	// the hole's points
	if (S.Holes.IsValidIndex(Ed->HoleI))
	{
		const FOTGSourceHole& H = S.Holes[Ed->HoleI];
		auto Near = [&](const FVector2D& P) { return FVector2D::Distance(ToScreen(P), L) < 9; };
		FString Hit;
		for (const auto& P : H.Pins) if (Near(P.Value)) Hit = TEXT("pin:") + P.Key;
		for (int32 k = 0; k < H.Aims.Num(); k++) if (Near(H.Aims[k])) Hit = FString::Printf(TEXT("aim:%d"), k);
		for (const auto& T : H.Tees) if (Near(T.Value)) Hit = TEXT("tee:") + T.Key;
		if (Hit.IsEmpty() && Near(H.Green)) Hit = TEXT("green");
		if (!Hit.IsEmpty()) { Drag = EDrag::Handle; DragHandle = Hit; return Reply; }
	}
	// another hole's tee: that hole picked, and the tee in hand (to move it, or delete it from the panel)
	for (int32 h = 0; h < S.Holes.Num(); h++)
	{
		if (h == Ed->HoleI) continue;
		for (const auto& T : S.Holes[h].Tees)
			if (FVector2D::Distance(ToScreen(T.Value), L) < 7)
			{
				Ed->HoleI = h;
				Ed->SetStatus(FString::Printf(TEXT("Hole %d's %s tee"), S.Holes[h].Number, *T.Key));
				Ed->Changed();
				Drag = EDrag::Handle; DragHandle = TEXT("tee:") + T.Key;
				return Reply;
			}
	}
	// the selected shape's corners, and their middles (a new corner)
	if (Ed->Shapes_Valid(Ed->SelShape))
	{
		FOTGSourceShape& Sh = S.Shapes[Ed->SelShape];
		TArray<FVector2D>& P = Sh.Pts;
		// (its first change: where it was, kept)
		auto Keep = [&Sh]() { if (!Sh.Orig.Num()) Sh.Orig = Sh.Pts; };
		for (int32 k = 0; k < P.Num(); k++)
			if (FVector2D::Distance(ToScreen(P[k]), L) < 7) { Ed->Change(); Keep(); Drag = EDrag::Vertex; DragIndex = k; return Reply; }
		for (int32 k = 0; k < P.Num() - (Sh.IsLine() ? 1 : 0); k++)
			if (FVector2D::Distance(ToScreen((P[k] + P[(k + 1) % P.Num()]) / 2), L) < 7) { Ed->Change(); Keep(); P.Insert(W, k + 1); Drag = EDrag::Vertex; DragIndex = k + 1; return Reply; }
	}
	// your own trees
	if (Ed->bShowTrees)
		for (int32 i = S.UserTrees.Num() - 1; i >= 0; i--)
			if (FVector2D::Distance(ToScreen(S.UserTrees[i].P), L) < FMath::Max(7.0, 4.5 * Scale))
			{
				Ed->ClearPick(); Ed->SelTree = i; Ed->Change(); Drag = EDrag::Tree; DragIndex = i; Ed->Changed();
				return Reply;
			}
	// inside the selected shape: moved as a whole
	if (Ed->Shapes_Valid(Ed->SelShape) && S.Shapes[Ed->SelShape].Kind != TEXT("oob")
		&& (S.Shapes[Ed->SelShape].IsLine() ? LineDist(S.Shapes[Ed->SelShape].Pts, W) * Scale < FMath::Max(7.0, S.Shapes[Ed->SelShape].Width * Scale / 2 + 3) : InPoly(S.Shapes[Ed->SelShape].Pts, W)))
	{
		Drag = EDrag::Move; MoveOrig = S.Shapes[Ed->SelShape].Pts; MoveFromW = W; return Reply;
	}
	// shift: a box round found trees
	if (E.IsShiftDown()) { Drag = EDrag::Box; return Reply; }
	Drag = EDrag::Pan;   // (a click without moving picks what's under it: OnMouseButtonUp)
	PanFrom = FVector2D(Cx, Cz);
	return Reply;
}

FReply SOTGEditCanvas::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
	const FVector2D L = G.AbsoluteToLocal(E.GetScreenSpacePosition());
	Hover = L;
	if (Drag == EDrag::None || !Ed) return FReply::Handled();
	if (FVector2D::Distance(L, DragFrom) > 3) bMoved = true;
	const FVector2D W = ToWorld(L);
	FOTGCourseSource& S = Ed->Src;
	switch (Drag)
	{
	case EDrag::Pan:
		if (!bMoved) break;
		Cx = PanFrom.X - (L.X - DragFrom.X) / Scale;
		Cz = PanFrom.Y + (L.Y - DragFrom.Y) / Scale;
		break;
	case EDrag::Handle:
	{
		if (!bMoved || !S.Holes.IsValidIndex(Ed->HoleI)) break;
		if (DragLast == DragFrom) Ed->Change();
		FOTGSourceHole& H = S.Holes[Ed->HoleI];
		FString K, V;
		DragHandle.Split(TEXT(":"), &K, &V);
		if (DragHandle == TEXT("green")) H.Green = W;
		else if (K == TEXT("tee")) H.Tees.Add(V, W);
		else if (K == TEXT("pin")) H.Pins.Add(V, W);
		else if (K == TEXT("aim") && H.Aims.IsValidIndex(FCString::Atoi(*V))) H.Aims[FCString::Atoi(*V)] = W;
		// (the panels made again when it's let go)
		break;
	}
	case EDrag::Vertex:
		if (Ed->Shapes_Valid(Ed->SelShape) && S.Shapes[Ed->SelShape].Pts.IsValidIndex(DragIndex)) { S.Shapes[Ed->SelShape].Pts[DragIndex] = W; S.Shapes[Ed->SelShape].bEdited = true; }
		break;
	case EDrag::Move:
		if (!bMoved || !Ed->Shapes_Valid(Ed->SelShape)) break;
		if (DragLast == DragFrom) { Ed->Change(); FOTGSourceShape& Sh0 = S.Shapes[Ed->SelShape]; if (!Sh0.Orig.Num()) Sh0.Orig = MoveOrig; }
		{
			FOTGSourceShape& Sh = S.Shapes[Ed->SelShape];
			Sh.Pts = MoveOrig;
			for (FVector2D& P : Sh.Pts) P += W - MoveFromW;
			Sh.bEdited = true;
		}
		break;
	case EDrag::Placed:
		if (!bMoved || !MoveOrig.Num()) break;
		if (DragLast == DragFrom) Ed->Change();
		if (FOTGPlacedBuilding* B = Ed->Struct.Building(Ed->SelPlaced)) { const FVector2D P = MoveOrig[0] + W - MoveFromW; B->X = P.X; B->Z = P.Y; }
		else if (FOTGPlacedLine* X = Ed->Struct.Line(Ed->SelPlaced)) { X->Pts = MoveOrig; for (FVector2D& P : X->Pts) P += W - MoveFromW; }
		break;
	case EDrag::PlacedPt:
		if (FOTGPlacedLine* X = Ed->Struct.Line(Ed->SelPlaced)) if (X->Pts.IsValidIndex(DragIndex)) X->Pts[DragIndex] = W;
		break;
	case EDrag::PlacedTurn:
		if (!bMoved) break;
		if (DragLast == DragFrom) Ed->Change();
		if (FOTGPlacedBuilding* B = Ed->Struct.Building(Ed->SelPlaced))
		{
			// (by whole degrees; 15 at a time with shift)
			const FVector2D D = W - B->At();
			const float Step = E.IsShiftDown() ? 15.f : 1.f;
			B->Yaw = FMath::Fmod(FMath::RoundToFloat(float(FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y))) / Step) * Step + 360.f, 360.f);
			Ed->StructYaw = B->Yaw;
		}
		break;
	case EDrag::Tree:
		if (bMoved && S.UserTrees.IsValidIndex(DragIndex)) S.UserTrees[DragIndex].P = W;
		break;
	case EDrag::Cut: Ed->CutTrees(W); break;
	case EDrag::Scribble:
		if (bMoved && Ed->DrawPts.Num() && FVector2D::Distance(ToScreen(Ed->DrawPts.Last()), L) >= 3) Ed->DrawPts.Add(W);
		break;
	case EDrag::Brush:
		if (S.TallGrass.Num())
		{
			// (a point every third of the brush's width or so)
			FOTGGrassStroke& St = S.TallGrass.Last();
			if (FVector2D::Distance(St.Pts.Last(), W) >= FMath::Max(0.5, St.R / 3)) St.Pts.Add(W);
		}
		break;
	default: break;
	}
	DragLast = L;
	return FReply::Handled();
}

FReply SOTGEditCanvas::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
	if (!Ed) return FReply::Unhandled();
	const FVector2D L = G.AbsoluteToLocal(E.GetScreenSpacePosition());
	const FVector2D W = ToWorld(L);
	FOTGCourseSource& S = Ed->Src;
	const EDrag Was = Drag;
	Drag = EDrag::None;
	if (Was == EDrag::Scribble)
	{
		const TArray<FVector2D> Stroke = Ed->DrawPts;
		Ed->DrawPts.Reset();
		if (Ed->Mode == SOTGCourseEditor::EMode::Find)
		{
			if (!bMoved || Stroke.Num() < 2) Ed->FindInPhoto(W);
			else if (SOTGCourseEditor::IsLasso(Stroke)) Ed->FindInLasso(Stroke);   // (traced round it)
			else
			{
				FVector2D Mid = FVector2D::ZeroVector;
				for (const FVector2D& Q : Stroke) Mid += Q;
				Ed->FindInPhoto(Mid / Stroke.Num(), Stroke);
			}
		}
		Ed->Changed();
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (Was == EDrag::Box)
	{
		// the found trees in the box: picked
		const FVector2D A(FMath::Min(DragFrom.X, L.X), FMath::Min(DragFrom.Y, L.Y)), B(FMath::Max(DragFrom.X, L.X), FMath::Max(DragFrom.Y, L.Y));
		if (Ed->Mode == SOTGCourseEditor::EMode::Forest)
		{
			// (picking trees for a forest: added to those picked; a click without moving picks the
			// tree under it, or puts it back)
			if (!bMoved)
			{
				int32 Hit = INDEX_NONE;
				double Best = 8;
				for (int32 i = 0; i < Ed->Found.Num(); i++) { const double D = FVector2D::Distance(ToScreen(Ed->Found[i].P), L); if (D < Best) { Best = D; Hit = i; } }
				if (Hit != INDEX_NONE && Ed->SelMany.Remove(Hit) == 0) Ed->SelMany.Add(Hit);
			}
			else for (int32 i = 0; i < Ed->Found.Num(); i++) { const FVector2D P = ToScreen(Ed->Found[i].P); if (P.X >= A.X && P.X <= B.X && P.Y >= A.Y && P.Y <= B.Y) Ed->SelMany.AddUnique(i); }
		}
		else
		{
			// (shift: added to those picked already)
			if (!E.IsShiftDown()) Ed->ClearPick();
			for (int32 i = 0; i < Ed->Found.Num(); i++) { const FVector2D P = ToScreen(Ed->Found[i].P); if (P.X >= A.X && P.X <= B.X && P.Y >= A.Y && P.Y <= B.Y) Ed->SelMany.AddUnique(i); }
		}
	}
	else if (Was == EDrag::Pan && !bMoved && E.GetEffectingButton() == EKeys::LeftMouseButton && !bPhotoOnlyDrag)
	{
		// a click: what's under it (a found tree, a removed one, a building, a shape)
		const TArray<int32> Many = Ed->SelMany;   // (shift-click adds to those picked)
		Ed->ClearPick();
		if (E.IsShiftDown()) Ed->SelMany = Many;
		bool bHit = false;
		// (the player's own first: on top of all but the trees, and small beside a fairway)
		{
			for (const FOTGPlacedBuilding& B : Ed->Struct.Buildings) if (Ed->bShowBuildings && B.Over(W)) { Ed->SelPlaced = B.Id; bHit = true; }
			double Near = 6 / Scale;
			if (!bHit) for (const FOTGPlacedLine& X : Ed->Struct.Lines)
			{
				if (!(X.Kind == TEXT("fence") ? Ed->bShowBuildings : Ed->bShowRoads)) continue;
				const double D = FMath::Max(0.0, X.DistTo(W) - X.HalfWidth());
				if (D < Near) { Near = D; Ed->SelPlaced = X.Id; bHit = true; }
			}
		}
		if (!bHit && Ed->bShowTrees)
		{
			double Best = 6;
			for (int32 i = 0; i < Ed->Found.Num(); i++) { const double D = FVector2D::Distance(ToScreen(Ed->Found[i].P), L); if (D < Best) { Best = D; Ed->SelFound = i; bHit = true; } }
			if (E.IsShiftDown() && bHit) { Ed->SelMany.AddUnique(Ed->SelFound); Ed->SelFound = INDEX_NONE; }
			for (int32 i = 0; !bHit && i < S.RemovedTrees.Num(); i++) if (FVector2D::Distance(ToScreen(S.RemovedTrees[i]), L) < 6) { Ed->SelRemoved = i; bHit = true; }
		}
		if (!bHit && Ed->bShowBuildings)
			for (int32 b = 0; b < Ed->Buildings.Num(); b++) if (InPoly(Ed->Buildings[b].Pts, W)) { Ed->SelBuilding = b; bHit = true; break; }
		// (a forest on the trees' tab, a grass biome's area on the tall grass's)
		if (!bHit && Ed->CurrentTab() == 2)
			for (int32 f = Ed->Design.Forests.Num() - 1; f >= 0 && !bHit; f--) if (InPoly(Ed->Design.Forests[f].Pts, W)) { Ed->SelForest = f; bHit = true; }
		if (!bHit && Ed->CurrentTab() == 3)
			for (int32 a = Ed->Biomes.Areas.Num() - 1; a >= 0 && !bHit; a--) if (InPoly(Ed->Biomes.Areas[a].Pts, W)) { Ed->SelArea = a; bHit = true; }
		if (!bHit)
		{
			// (the shape on top: the boundary only near its line)
			TArray<int32> Order;
			for (int32 i = 0; i < S.Shapes.Num(); i++) Order.Add(i);
			Order.StableSort([&](int32 A2, int32 B2) { return DrawRank(S.Shapes[A2].Kind) > DrawRank(S.Shapes[B2].Kind); });
			for (int32 i : Order)
			{
				const FOTGSourceShape& Sh = S.Shapes[i];
				bool bIn = false;
				if (Sh.Kind == TEXT("oob")) { for (int32 k = 0; k < Sh.Pts.Num() && !bIn; k++) bIn = SegDist(L, ToScreen(Sh.Pts[k]), ToScreen(Sh.Pts[(k + 1) % Sh.Pts.Num()])) < 6; }
				else if (Sh.IsLine()) bIn = LineDist(Sh.Pts, W) * Scale < FMath::Max(6.0, Sh.Width * Scale / 2 + 2);
				else bIn = InPoly(Sh.Pts, W);
				if (bIn) { Ed->SelShape = i; break; }
			}
			// (a public road: where there's no shape over it but a tree area)
			if (Ed->bShowRoads && (!S.Shapes.IsValidIndex(Ed->SelShape) || S.Shapes[Ed->SelShape].Kind == TEXT("trees")))
			{
				double Best = TNumericLimits<double>::Max();
				for (int32 r = 0; r < Ed->Roads.Num(); r++)
				{
					const double D = LineDist(Ed->Roads[r].Pts, W);
					if (D < Best && D * Scale < FMath::Max(6.0, Ed->Roads[r].Width * Scale / 2 + 2)) { Best = D; Ed->SelRoad = r; }
				}
				if (Ed->SelRoad != INDEX_NONE) Ed->SelShape = INDEX_NONE;
			}
		}
	}
	if (Was != EDrag::None && Was != EDrag::Pan) Ed->Changed();
	else Ed->Changed();
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SOTGEditCanvas::OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&)
{
	if (Ed && Ed->Mode == SOTGCourseEditor::EMode::Draw) { Ed->FinishDraw(); return FReply::Handled(); }
	return FReply::Unhandled();
}

FReply SOTGEditCanvas::OnMouseWheel(const FGeometry& G, const FPointerEvent& E)
{
	// (zoomed round the point under the mouse)
	const FVector2D L = G.AbsoluteToLocal(E.GetScreenSpacePosition());
	const FVector2D Before = ToWorld(L);
	Scale = FMath::Clamp(Scale * FMath::Pow(1.25, E.GetWheelDelta()), 0.02, 40.0);
	const FVector2D After = ToWorld(L);
	Cx += Before.X - After.X; Cz += Before.Y - After.Y;
	return FReply::Handled();
}

FReply SOTGEditCanvas::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
	if (!Ed) return FReply::Unhandled();
	const FKey K = E.GetKey();
	using EM = SOTGCourseEditor::EMode;
	if (K == EKeys::Z && E.IsControlDown()) { Ed->Undo(); return FReply::Handled(); }
	if (K == EKeys::H && !E.IsControlDown()) { Ed->SetPhotoOnly(!Ed->bPhotoOnly); return FReply::Handled(); }
	if (K == EKeys::T && !E.IsControlDown() && (Ed->Mode == EM::Find || Ed->Mode == EM::Draw)) { Ed->SetTraceView(!Ed->bTraceView); return FReply::Handled(); }
	if (K == EKeys::Escape) { Ed->SetMode(EM::None); return FReply::Handled(); }
	if (K == EKeys::Enter && Ed->Mode == EM::Draw) { Ed->FinishDraw(); return FReply::Handled(); }
	if (K == EKeys::Enter && Ed->Mode == EM::Forest) { const TArray<int32> Many = Ed->SelMany; Ed->ForestOf(Many); return FReply::Handled(); }
	if (K == EKeys::BackSpace && Ed->Mode == EM::Draw) { if (Ed->DrawPts.Num()) Ed->DrawPts.Pop(); return FReply::Handled(); }
	if (K == EKeys::Delete || K == EKeys::BackSpace) { Ed->DeleteSelected(); return FReply::Handled(); }
	return FReply::Unhandled();
}

FCursorReply SOTGEditCanvas::OnCursorQuery(const FGeometry&, const FPointerEvent&) const
{
	if (Ed && Ed->Mode != SOTGCourseEditor::EMode::None) return FCursorReply::Cursor(EMouseCursor::Crosshairs);
	return FCursorReply::Cursor(Drag == EDrag::Pan && bMoved ? EMouseCursor::GrabHandClosed : EMouseCursor::GrabHand);
}
