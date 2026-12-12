// The course editor's shapes against the course's aerial photo (see SOTGCourseEditor.h): Auto-align,
// Restore original shapes, Find car parks.
//
// Auto-align, shape by shape: points inside it and in a band round it read from the photo; what tells
// its colours from those round it (a Fisher discriminant over the softened RGB: whatever this green, this
// pond or this bunker looks like in this photo - no fixed idea of "sand" or "water") learned where it is
// now; then the place it's moved to where inside and round it differ most, searched within a few metres
// (the colours learned again there, until it stays put), then sized and turned a little, then - for the
// crisp-edged kinds - each corner eased along its normal to the edge in the photo. A shape whose colours
// don't stand apart (a grass bunker, a pond under trees) stays; when most of the others moved the same
// way (the map as a whole off the photo), it goes that way too.

#include "UI/Editor/SOTGCourseEditor.h"

#include "UI/OTGUi.h"
#include "Course/OTGCourseSubsystem.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"

using namespace otg::ui;

#include "UI/Editor/SOTGEditorShared.h"

TArray<FVector2D> OTGEditorOutlineOf(const TArray<uint8>& Occ, int32 GW, int32 GH, TFunctionRef<FVector2D(const FIntPoint&)> ToM, double Tol);

namespace
{
	using FPx = SOTGCourseEditor::FPhotoPixels;
	const TArray<FString> AlignKinds = { TEXT("bunker"), TEXT("green"), TEXT("tee"), TEXT("fairway"), TEXT("water"), TEXT("cartpath"), TEXT("parking") };

	// the softened photo's colour at a course point (0-1), bilinear
	FVector3d At(const FPx& P, const FVector2D& Q)
	{
		const double M = P.SizeM / P.N;
		const double U = FMath::Clamp((Q.X - P.X0) / M - 0.5, 0.0, P.N - 1.001), V = FMath::Clamp((P.Z1 - Q.Y) / M - 0.5, 0.0, P.N - 1.001);
		const int32 I = int32(U), J = int32(V);
		const double Fu = U - I, Fv = V - J;
		const uint8* A = &(*P.Rgb)[(int64(J) * P.N + I) * 3];
		const uint8* B = A + int64(P.N) * 3;
		FVector3d C;
		for (int32 k = 0; k < 3; k++) C[k] = (FMath::Lerp(FMath::Lerp(double(A[k]), double(A[k + 3]), Fu), FMath::Lerp(double(B[k]), double(B[k + 3]), Fu), Fv)) / 255.0;
		return C;
	}
	bool InP(const TArray<FVector2D>& P, const FVector2D& Q)
	{
		bool In = false;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
			if ((P[i].Y > Q.Y) != (P[j].Y > Q.Y) && Q.X < (P[j].X - P[i].X) * (Q.Y - P[i].Y) / (P[j].Y - P[i].Y) + P[i].X) In = !In;
		return In;
	}
	double SignedArea(const TArray<FVector2D>& P)
	{
		double A = 0;
		for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++) A += P[j].X * P[i].Y - P[i].X * P[j].Y;
		return A / 2;
	}
	FVector2D Mean(const TArray<FVector2D>& P) { FVector2D S = FVector2D::ZeroVector; for (const FVector2D& Q : P) S += Q; return S / FMath::Max(1, P.Num()); }
	void Thin(TArray<FVector2D>& P, int32 Max) { if (P.Num() <= Max) return; TArray<FVector2D> O; const double K = double(P.Num()) / Max; for (int32 i = 0; i < Max; i++) O.Add(P[int32(i * K)]); P = MoveTemp(O); }

	// A placement: turned Rot and sized S round C, then moved T
	struct FPlace
	{
		FVector2D C = FVector2D::ZeroVector, T = FVector2D::ZeroVector;
		double S = 1, Rot = 0;
		FVector2D operator()(const FVector2D& P) const
		{
			const FVector2D D = (P - C) * S;
			const double Cs = FMath::Cos(Rot), Sn = FMath::Sin(Rot);
			return C + FVector2D(D.X * Cs - D.Y * Sn, D.X * Sn + D.Y * Cs) + T;
		}
	};

	// What tells the inside's colours from the band's: w . (c - Out) / Sep, 0 at the band's mean, 1 at the inside's
	struct FTell
	{
		FVector3d W = FVector3d::ZeroVector, Out = FVector3d::ZeroVector;
		double Sep = 0;   // (also the Fisher ratio: how far apart they stand, in their own spread)
		double Score(const FVector3d& C) const { return Sep > 1e-9 ? FMath::Clamp((W | (C - Out)) / Sep, 0.0, 1.0) : 0.0; }
	};
	FTell Learn(const FPx& P, const TArray<FVector2D>& In, const TArray<FVector2D>& Band, const FPlace& Pl)
	{
		auto Stats = [&](const TArray<FVector2D>& L, FVector3d& M, double Cov[3][3]) {
			TArray<FVector3d> C;
			C.Reserve(L.Num());
			M = FVector3d::ZeroVector;
			for (const FVector2D& Q : L) { C.Add(At(P, Pl(Q))); M += C.Last(); }
			M /= FMath::Max(1, L.Num());
			FMemory::Memzero(Cov, sizeof(double) * 9);
			for (const FVector3d& X : C) { const FVector3d D = X - M; for (int32 a = 0; a < 3; a++) for (int32 b = 0; b < 3; b++) Cov[a][b] += D[a] * D[b]; }
			for (int32 a = 0; a < 3; a++) for (int32 b = 0; b < 3; b++) Cov[a][b] /= FMath::Max(1, L.Num() - 1);
		};
		FVector3d Mi, Mo;
		double Ci[3][3], Co[3][3], S[3][3];
		Stats(In, Mi, Ci);
		Stats(Band, Mo, Co);
		for (int32 a = 0; a < 3; a++) for (int32 b = 0; b < 3; b++) S[a][b] = Ci[a][b] + Co[a][b] + (a == b ? 1e-4 : 0);
		// (S^-1 (Mi - Mo): S is symmetric, 3 x 3)
		const double Det = S[0][0] * (S[1][1] * S[2][2] - S[1][2] * S[2][1]) - S[0][1] * (S[1][0] * S[2][2] - S[1][2] * S[2][0]) + S[0][2] * (S[1][0] * S[2][1] - S[1][1] * S[2][0]);
		FTell T;
		T.Out = Mo;
		if (FMath::Abs(Det) < 1e-18) return T;
		double Inv[3][3];
		Inv[0][0] = (S[1][1] * S[2][2] - S[1][2] * S[2][1]) / Det; Inv[0][1] = (S[0][2] * S[2][1] - S[0][1] * S[2][2]) / Det; Inv[0][2] = (S[0][1] * S[1][2] - S[0][2] * S[1][1]) / Det;
		Inv[1][0] = (S[1][2] * S[2][0] - S[1][0] * S[2][2]) / Det; Inv[1][1] = (S[0][0] * S[2][2] - S[0][2] * S[2][0]) / Det; Inv[1][2] = (S[0][2] * S[1][0] - S[0][0] * S[1][2]) / Det;
		Inv[2][0] = (S[1][0] * S[2][1] - S[1][1] * S[2][0]) / Det; Inv[2][1] = (S[0][1] * S[2][0] - S[0][0] * S[2][1]) / Det; Inv[2][2] = (S[0][0] * S[1][1] - S[0][1] * S[1][0]) / Det;
		const FVector3d D = Mi - Mo;
		for (int32 a = 0; a < 3; a++) T.W[a] = Inv[a][0] * D[0] + Inv[a][1] * D[1] + Inv[a][2] * D[2];
		T.Sep = T.W | D;
		return T;
	}
	double Contrast(const FPx& P, const FTell& T, const TArray<FVector2D>& In, const TArray<FVector2D>& Band, const FPlace& Pl)
	{
		double A = 0, B = 0;
		for (const FVector2D& Q : In) A += T.Score(At(P, Pl(Q)));
		for (const FVector2D& Q : Band) B += T.Score(At(P, Pl(Q)));
		return A / FMath::Max(1, In.Num()) - B / FMath::Max(1, Band.Num());
	}

	struct FAligned
	{
		int32 Index = INDEX_NONE;
		bool bOk = false, bWeak = false, bInPlace = false;
		TArray<FVector2D> Pts;
		FPlace Place;
		double Fisher = 0, Before = 0, After = 0;
	};

	FAligned AlignOne(const FPx& P, const FOTGSourceShape& Sh)
	{
		FAligned R;
		const bool bLine = Sh.IsLine();
		// ---- the points read: inside and in a band round it (a cart path: along it, and either side)
		TArray<FVector2D> In, Band;
		const bool bCrisp = Sh.Kind == TEXT("bunker") || Sh.Kind == TEXT("tee") || bLine;
		const TArray<double> Ring = bCrisp ? TArray<double>{ 1.0, 2.0, 3.0 } : TArray<double>{ 1.5, 3.0, 4.5 };
		if (bLine)
		{
			const double H = Sh.Width / 2;
			for (int32 k = 0; k + 1 < Sh.Pts.Num(); k++)
			{
				const FVector2D A = Sh.Pts[k], D = Sh.Pts[k + 1] - A;
				const double L = D.Size();
				if (L < 0.01) continue;
				const FVector2D Nm(-D.Y / L, D.X / L);
				for (double t = 0; t < L; t += 0.75)
				{
					const FVector2D Q = A + D * (t / L);
					for (double o : { 0.0, H * 0.45, -H * 0.45 }) In.Add(Q + Nm * o);
					for (double o : { H + 1.0, H + 2.0 }) { Band.Add(Q + Nm * o); Band.Add(Q - Nm * o); }
				}
			}
		}
		else
		{
			const double Area = FMath::Abs(SignedArea(Sh.Pts));
			FBox2D B(ForceInit);
			for (const FVector2D& Q : Sh.Pts) B += Q;
			double Step = FMath::Max(0.5, FMath::Sqrt(Area / 600));
			for (int32 Try = 0; Try < 3 && In.Num() < 12; Try++, Step /= 2)
			{
				In.Reset();
				for (double y = B.Min.Y + Step / 2; y < B.Max.Y; y += Step)
					for (double x = B.Min.X + Step / 2; x < B.Max.X; x += Step)
						if (InP(Sh.Pts, FVector2D(x, y))) In.Add(FVector2D(x, y));
			}
			const double Sg = SignedArea(Sh.Pts) > 0 ? 1 : -1;
			for (int32 k = 0; k < Sh.Pts.Num(); k++)
			{
				const FVector2D A = Sh.Pts[k], D = Sh.Pts[(k + 1) % Sh.Pts.Num()] - A;
				const double L = D.Size();
				if (L < 0.01) continue;
				const FVector2D Out = FVector2D(D.Y, -D.X) / L * Sg;   // (outward)
				for (double t = 0; t < L; t += FMath::Max(0.5, Step)) for (double o : Ring) Band.Add(A + D * (t / L) + Out * o);
			}
		}
		Thin(In, 900);
		Thin(Band, 1500);
		if (In.Num() < 6 || Band.Num() < 6) return R;

		// ---- the search: moved (the colours learned again where it lands, until it stays), then sized and turned
		const FString& K = Sh.Kind;
		const double Reach = K == TEXT("fairway") ? 12 : K == TEXT("water") || K == TEXT("parking") ? 10 : K == TEXT("tee") || bLine ? 6 : 8;
		FPlace Pl;
		Pl.C = Mean(bLine ? Sh.Pts : In);
		const FTell T0 = Learn(P, In, Band, Pl);
		FTell T = T0;
		for (int32 It = 0; It < 3; It++)
		{
			if (T.Sep < 0.3) break;
			FVector2D Best = Pl.T;
			double BestV = Contrast(P, T, In, Band, Pl);
			const double Coarse = In.Num() + Band.Num() > 1500 ? 1.0 : 0.5;
			for (double dy = -Reach; dy <= Reach + 1e-6; dy += Coarse)
				for (double dx = -Reach; dx <= Reach + 1e-6; dx += Coarse)
				{
					FPlace Q = Pl; Q.T = FVector2D(dx, dy);
					const double V = Contrast(P, T, In, Band, Q);
					if (V > BestV + 1e-6) { BestV = V; Best = Q.T; }
				}
			// (a finer look round the best, when the coarse steps were a metre)
			if (Coarse > 0.5)
				for (double dy = -1; dy <= 1 + 1e-6; dy += 0.5)
					for (double dx = -1; dx <= 1 + 1e-6; dx += 0.5)
					{
						FPlace Q = Pl; Q.T = Best + FVector2D(dx, dy);
						const double V = Contrast(P, T, In, Band, Q);
						if (V > BestV + 1e-6) { BestV = V; Best = Q.T; }
					}
			const bool bStill = Best.Equals(Pl.T, 1e-3);
			Pl.T = Best;
			if (bStill) break;
			T = Learn(P, In, Band, Pl);
		}
		if (!bLine && T.Sep >= 0.3)
		{
			FPlace Best = Pl;
			double BestV = Contrast(P, T, In, Band, Pl);
			for (double S : { 0.92, 0.96, 1.0, 1.04, 1.08 })
				for (double Deg = -6; Deg <= 6 + 1e-6; Deg += 2)
					for (double dy = -0.75; dy <= 0.75 + 1e-6; dy += 0.25)
						for (double dx = -0.75; dx <= 0.75 + 1e-6; dx += 0.25)
						{
							FPlace Q = Pl; Q.S = S; Q.Rot = FMath::DegreesToRadians(Deg); Q.T = Pl.T + FVector2D(dx, dy);
							const double V = Contrast(P, T, In, Band, Q);
							if (V > BestV + 1e-6) { BestV = V; Best = Q; }
						}
			Pl = Best;
		}
		// ---- how well it stands out now, and did before (by what tells it apart where it lands)
		T = Learn(P, In, Band, Pl);
		R.Fisher = T.Sep;
		R.Place = Pl;
		R.Before = Contrast(P, T, In, Band, FPlace{ Pl.C });
		R.After = Contrast(P, T, In, Band, Pl);
		R.Pts.Reset();
		for (const FVector2D& Q : Sh.Pts) R.Pts.Add(Pl(Q));
		// ---- the edge: each corner of a bunker, green or pond eased along its normal (1.5 m at most) to
		// where the photo's colours turn, the moves smoothed with their neighbours'
		if (!bLine && T.Sep >= 2.5 && Sh.Pts.Num() >= 4 && (K == TEXT("bunker") || K == TEXT("green") || K == TEXT("water")))
		{
			const int32 N = R.Pts.Num();
			const double Sg = SignedArea(R.Pts) > 0 ? 1 : -1;
			TArray<FVector2D> Nm;
			TArray<double> Off;
			for (int32 k = 0; k < N; k++)
			{
				const FVector2D D = R.Pts[(k + 1) % N] - R.Pts[(k + N - 1) % N];
				const FVector2D No = D.IsNearlyZero() ? FVector2D::ZeroVector : FVector2D(D.Y, -D.X).GetSafeNormal() * Sg;
				Nm.Add(No);
				double Bt = 0, Bd = 1e9;
				double Prev = T.Score(At(P, R.Pts[k] - No * 1.5));
				for (double t = -1.25; t <= 1.5 + 1e-6; t += 0.25)
				{
					const double V = T.Score(At(P, R.Pts[k] + No * t));
					if (Prev >= 0.5 && V < 0.5)
					{
						const double X = t - 0.25 + 0.25 * (Prev - 0.5) / FMath::Max(1e-6, Prev - V);
						if (FMath::Abs(X) < Bd) { Bd = FMath::Abs(X); Bt = X; }
					}
					Prev = V;
				}
				Off.Add(Bd < 1e8 ? Bt : 0.0);
			}
			TArray<FVector2D> Eased = R.Pts;
			for (int32 k = 0; k < N; k++) Eased[k] += Nm[k] * FMath::Clamp((Off[(k + N - 1) % N] + 2 * Off[k] + Off[(k + 1) % N]) / 4, -1.5, 1.5);
			// (kept if it stands out better for it)
			auto Score = [&](const TArray<FVector2D>& Poly) {
				double A = 0, B = 0; int32 Na = 0, Nb = 0;
				FBox2D Bx(ForceInit); for (const FVector2D& Q : Poly) Bx += Q;
				Bx = Bx.ExpandBy(2);
				const double St = FMath::Max(0.4, FMath::Sqrt(Bx.GetArea() / 3000));
				for (double y = Bx.Min.Y; y < Bx.Max.Y; y += St)
					for (double x = Bx.Min.X; x < Bx.Max.X; x += St)
					{
						const double V = T.Score(At(P, FVector2D(x, y)));
						if (InP(Poly, FVector2D(x, y))) { A += V; Na++; } else { B += 1 - V; Nb++; }
					}
				return (Na ? A / Na : 0) + (Nb ? B / Nb : 0);
			};
			if (Score(Eased) > Score(R.Pts) + 0.002) R.Pts = MoveTemp(Eased);
		}
		R.bWeak = R.Fisher < 1.2 || R.After < 0.35;
		R.bInPlace = !R.bWeak && Pl.T.Size() < 0.2 && FMath::Abs(Pl.S - 1) < 0.01 && FMath::Abs(Pl.Rot) < 0.01 && R.After - R.Before < 0.02;
		R.bOk = !R.bWeak && !R.bInPlace && R.After >= R.Before + 0.01;
		return R;
	}
}

// ------------------------------------------------------------------ the photo's pixels

TSharedPtr<const SOTGCourseEditor::FPhotoPixels> SOTGCourseEditor::PhotoPixels()
{
	// (the pixels as the game's photo.jpg has them, read once; seen where the photo is now - moved by the
	// course's photo shift, less what photo.jpg already has)
	auto Now = [this]() {
		TSharedRef<FPhotoPixels> V = MakeShared<FPhotoPixels>(*PhotoPx);
		V->X0 += PhotoOffset().X; V->Z1 += PhotoOffset().Y;
		return TSharedPtr<const FPhotoPixels>(V);
	};
	if (PhotoPx.IsValid()) return Now();
	if (GameDir.IsEmpty() || PhotoSizeM <= 0) return nullptr;
	TArray<uint8> File;
	if (!FFileHelper::LoadFileToArray(File, *FPaths::Combine(GameDir, TEXT("photo.jpg")))) return nullptr;
	IImageWrapperModule& M = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> J = M.CreateImageWrapper(EImageFormat::JPEG);
	TArray<uint8> Raw;
	if (!J.IsValid() || !J->SetCompressed(File.GetData(), File.Num()) || !J->GetRaw(ERGBFormat::RGBA, 8, Raw)) return nullptr;
	const int32 W = J->GetWidth(), H = J->GetHeight();
	if (W != H || W < 64) return nullptr;
	TSharedRef<FPhotoPixels> P = MakeShared<FPhotoPixels>();
	P->N = W; P->X0 = PhotoX0; P->Z1 = PhotoZ1; P->SizeM = PhotoSizeM;
	// (softened 3 x 3: the photo's JPEG blocks and single blades of grass out of it)
	TSharedRef<TArray<uint8>> Rgb = MakeShared<TArray<uint8>>();
	Rgb->SetNumUninitialized(int64(W) * H * 3);
	P->Rgb = Rgb;
	ParallelFor(H, [&](int32 j) {
		for (int32 i = 0; i < W; i++)
			for (int32 k = 0; k < 3; k++)
			{
				int32 S = 0;
				for (int32 dj = -1; dj <= 1; dj++)
					for (int32 di = -1; di <= 1; di++)
						S += Raw[(int64(FMath::Clamp(j + dj, 0, H - 1)) * W + FMath::Clamp(i + di, 0, W - 1)) * 4 + k];
				(*Rgb)[(int64(j) * W + i) * 3 + k] = uint8((S + 4) / 9);
			}
	});
	PhotoPx = P;
	return Now();
}

// ------------------------------------------------------------------ auto-align

const TArray<FString>& SOTGCourseEditor::AlignChoices()
{
	static const TArray<FString> C = { TEXT("all"), TEXT("hole"), TEXT("picked"), TEXT("bunker"), TEXT("green"), TEXT("tee"), TEXT("fairway"), TEXT("water"), TEXT("cartpath"), TEXT("parking") };
	return C;
}

FString SOTGCourseEditor::AlignLabel(const FString& K)
{
	if (K == TEXT("all")) return TEXT("Every shape");
	if (K == TEXT("hole")) return TEXT("This hole's shapes");
	if (K == TEXT("picked")) return TEXT("The picked shape");
	if (K == TEXT("bunker")) return TEXT("Bunkers");
	if (K == TEXT("green")) return TEXT("Greens");
	if (K == TEXT("tee")) return TEXT("Tee boxes");
	if (K == TEXT("fairway")) return TEXT("Fairways");
	if (K == TEXT("water")) return TEXT("Water");
	if (K == TEXT("cartpath")) return TEXT("Cart paths");
	if (K == TEXT("parking")) return TEXT("Car parks");
	return K;
}

int32 SOTGCourseEditor::OriginalsCount() const
{
	int32 N = 0;
	for (const FOTGSourceShape& S : Src.Shapes) if (S.Orig.Num() && S.Orig != S.Pts) N++;
	return N;
}

void SOTGCourseEditor::AutoAlign()
{
	if (bPhotoBusy) return;
	const TSharedPtr<const FPhotoPixels> P = PhotoPixels();
	if (!P.IsValid()) { Status = TEXT("Auto-align needs the course's aerial photo: put it in the game first"); Changed(); return; }
	// which shapes
	TArray<int32> Which;
	TArray<FVector2D> Line;
	if (AlignWhat == TEXT("hole") && Src.Holes.IsValidIndex(HoleI)) Line = HoleLine(Src.Holes[HoleI]);
	auto NearHole = [&](const FOTGSourceShape& S) {
		const FVector2D C = Mean(S.Pts);
		for (int32 k = 0; k + 1 < Line.Num(); k++)
		{
			const FVector2D A = Line[k], D = Line[k + 1] - A;
			const double T = D.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(C - A, D) / D.SizeSquared(), 0.0, 1.0) : 0.0;
			if (FVector2D::Distance(C, A + D * T) < 70) return true;
		}
		return false;
	};
	for (int32 i = 0; i < Src.Shapes.Num(); i++)
	{
		const FOTGSourceShape& S = Src.Shapes[i];
		if (S.bInner || !AlignKinds.Contains(S.Kind) || S.Pts.Num() < (S.IsLine() ? 2 : 3)) continue;
		const bool bIn = AlignWhat == TEXT("all") || (AlignWhat == TEXT("picked") && i == SelShape) || (AlignWhat == TEXT("hole") && NearHole(S)) || AlignWhat == S.Kind;
		if (bIn) Which.Add(i);
	}
	if (!Which.Num()) { Status = AlignWhat == TEXT("picked") ? TEXT("Pick a shape to align first") : TEXT("No shapes of that kind to align"); Changed(); return; }
	bPhotoBusy = true;
	Status = FString::Printf(TEXT("Aligning %d shapes to the photo…"), Which.Num());
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	TArray<FOTGSourceShape> Shapes = Src.Shapes;
	const bool bMany = Which.Num() >= 6, bShift = bShiftPhoto && bMany;
	Async(EAsyncExecution::Thread, [Weak, P, Shapes, Which, bMany, bShift]() {
		const double T0 = FPlatformTime::Seconds();
		TArray<FAligned> Res;
		auto Search = [&](const FPhotoPixels& Px) {
			Res.Reset();
			Res.SetNum(Which.Num());
			ParallelFor(Which.Num(), [&](int32 k) { Res[k] = AlignOne(Px, Shapes[Which[k]]); Res[k].Index = Which[k]; });
			// (two bunkers landed on the same sand: the one that moved less keeps it)
			for (int32 a = 0; a < Res.Num(); a++)
				for (int32 b = a + 1; b < Res.Num(); b++)
				{
					FAligned& A = Res[a]; FAligned& B = Res[b];
					if (!A.bOk || !B.bOk || Shapes[A.Index].Kind != Shapes[B.Index].Kind) continue;
					if (FVector2D::Distance(Mean(A.Pts), Mean(B.Pts)) < 2.0) (A.Place.T.Size() <= B.Place.T.Size() ? B : A).bOk = false;
				}
		};
		Search(*P);
		// (the course as a whole off the photo - most moved alike: those the photo couldn't place go the same way)
		TArray<double> Xs, Ys;
		for (const FAligned& A : Res) if (A.bOk && Shapes[A.Index].Kind != TEXT("parking")) { Xs.Add(A.Place.T.X); Ys.Add(A.Place.T.Y); }
		FVector2D Common = FVector2D::ZeroVector;
		bool bCommon = false;
		if (bMany && Xs.Num() >= 6)
		{
			Xs.Sort(); Ys.Sort();
			Common = FVector2D(Xs[Xs.Num() / 2], Ys[Ys.Num() / 2]);
			int32 Near = 0;
			for (const FAligned& A : Res) if (A.bOk && FVector2D::Distance(A.Place.T, Common) < 1.0) Near++;
			bCommon = Near * 2 >= Xs.Num() && Common.Size() >= 0.3;
		}
		// (the photo moved by that instead - the shapes stay on the ground the game built under them - and
		// each shape then put onto the moved photo: only what's its own left to move)
		FVector2D PhotoMove = FVector2D::ZeroVector;
		if (bShift && bCommon)
		{
			FPhotoPixels Moved = *P;
			Moved.X0 -= Common.X; Moved.Z1 -= Common.Y;
			PhotoMove = -Common;
			bCommon = false;
			Search(Moved);
		}
		AsyncTask(ENamedThreads::GameThread, [Weak, Res, Shapes, Common, bCommon, PhotoMove, Secs = FPlatformTime::Seconds() - T0]() {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->bPhotoBusy = false;
			FOTGCourseSource& S = Self->Src;
			int32 Moved = 0, Placed = 0, InPlace = 0, Weak2 = 0, Skipped = 0;
			bool bChanged = false;
			if (!PhotoMove.IsZero()) { Self->Change(); bChanged = true; S.PhotoShift += PhotoMove; }
			double MovedM = 0;
			auto Apply = [&](int32 I, const TArray<FVector2D>& Now, const FPlace* Pl) {
				// (only if it's as it was when the search began: not changed since)
				if (!S.Shapes.IsValidIndex(I) || S.Shapes[I].Pts != Shapes[I].Pts || S.Shapes[I].Kind != Shapes[I].Kind) { Skipped++; return; }
				if (!bChanged) { Self->Change(); bChanged = true; }
				const TArray<FVector2D> Was = S.Shapes[I].Pts;
				FOTGSourceShape& Sh = S.Shapes[I];
				if (!Sh.Orig.Num()) Sh.Orig = Was;
				Sh.Pts = Now;
				Sh.bEdited = true;
				// (its cut-outs go with it: one the same outline - a fairway's round its green - or one inside it;
				// and a pond's penalty area, drawn round it)
				const double WasArea = PolyArea(Was);
				for (FOTGSourceShape& O : S.Shapes)
				{
					if (&O == &Sh || O.Pts.Num() < 3) continue;
					if (!O.bInner && Pl && Sh.Kind == TEXT("water") && O.Kind == TEXT("penalty") && O.Pts.Num() >= 3 && InP(O.Pts, Mean(Was)) && PolyArea(O.Pts) < WasArea * 2.5 && PolyArea(O.Pts) > WasArea * 0.5)
					{
						if (!O.Orig.Num()) O.Orig = O.Pts;
						for (FVector2D& Q : O.Pts) Q = (*Pl)(Q);
						continue;
					}
					if (!O.bInner) continue;
					bool bSame = O.Pts.Num() == Was.Num();
					for (int32 k = 0; bSame && k < Was.Num(); k++) bSame = FVector2D::Distance(O.Pts[k], Was[k]) < 0.6;
					const bool bInside = !bSame && Pl && O.Kind == Sh.Kind && InP(Was, Mean(O.Pts));
					if (!bSame && !bInside) continue;
					if (!O.Orig.Num()) O.Orig = O.Pts;
					if (bSame) O.Pts = Now; else for (FVector2D& Q : O.Pts) Q = (*Pl)(Q);
					O.bEdited = true;
				}
			};
			for (const FAligned& A : Res)
			{
				if (A.bOk) { Apply(A.Index, A.Pts, &A.Place); Moved++; MovedM += A.Place.T.Size(); }
				else if (A.bInPlace) InPlace++;
				else if (A.bWeak && bCommon && Shapes[A.Index].Kind != TEXT("parking"))
				{
					TArray<FVector2D> Now = Shapes[A.Index].Pts;
					for (FVector2D& Q : Now) Q += Common;
					FPlace Pl; Pl.T = Common;
					Apply(A.Index, Now, &Pl);
					Placed++;
				}
				else Weak2++;
			}
			auto Dir = [](const FVector2D& V) { return FString::Printf(TEXT("%.1f m %s, %.1f m %s"), FMath::Abs(V.X), V.X >= 0 ? TEXT("east") : TEXT("west"), FMath::Abs(V.Y), V.Y >= 0 ? TEXT("north") : TEXT("south")); };
			FString Say = PhotoMove.IsZero() ? FString::Printf(TEXT("Auto-align: %d shapes moved onto the photo"), Moved)
				: FString::Printf(TEXT("Auto-align: the photo moved %s onto the map; %d shapes moved onto it (%.1f m on average)"), *Dir(PhotoMove), Moved, Moved ? MovedM / Moved : 0.0);
			if (Placed) Say += FString::Printf(TEXT(", %d more by the course's offset (%.1f m %s, %.1f m %s)"), Placed, FMath::Abs(Common.X), Common.X >= 0 ? TEXT("east") : TEXT("west"), FMath::Abs(Common.Y), Common.Y >= 0 ? TEXT("north") : TEXT("south"));
			if (InPlace) Say += FString::Printf(TEXT(", %d already in place"), InPlace);
			if (Weak2) Say += FString::Printf(TEXT(", %d left (no clear edge in the photo)"), Weak2);
			if (Skipped) Say += FString::Printf(TEXT(", %d changed meanwhile and left"), Skipped);
			Say += FString::Printf(TEXT(" (%.1f s)."), Secs);
			if (bChanged) Say += PhotoMove.IsZero() ? TEXT(" Undo puts them back; Restore original shapes, any time.") : TEXT(" Undo puts them and the photo back; Restore original shapes, any time.");
			Self->Status = Say;
			UE_LOG(LogTemp, Display, TEXT("Course editor: %s"), *Say);
			for (const FAligned& A : Res)
				UE_LOG(LogTemp, Verbose, TEXT("  %s %d: fisher %.2f, %.3f -> %.3f, moved %.2f,%.2f x%.2f %.1f deg: %s"), *Shapes[A.Index].Kind, A.Index, A.Fisher, A.Before, A.After, A.Place.T.X, A.Place.T.Y, A.Place.S, FMath::RadiansToDegrees(A.Place.Rot),
					A.bOk ? TEXT("moved") : A.bInPlace ? TEXT("in place") : TEXT("weak"));
			Self->Changed();
		});
	});
}

void SOTGCourseEditor::RestoreOriginals()
{
	const int32 N = OriginalsCount();
	if (!N) { Status = TEXT("Every shape is where it was first: nothing to restore"); Changed(); return; }
	Change();
	for (FOTGSourceShape& S : Src.Shapes)
	{
		if (!S.Orig.Num()) continue;
		S.Pts = S.Orig;
		S.Orig.Reset();
		S.bEdited = false;
	}
	Status = FString::Printf(TEXT("%d shapes back where they were first (Undo takes it back)"), N);
	Changed();
}

// ------------------------------------------------------------------ car parks in the photo

void SOTGCourseEditor::FindCarParks()
{
	if (bPhotoBusy) return;
	const TSharedPtr<const FPhotoPixels> P = PhotoPixels();
	if (!P.IsValid()) { Status = TEXT("Finding car parks needs the course's aerial photo: put it in the game first"); Changed(); return; }
	// where to look: inside the course's boundary, else round its holes
	TArray<FVector2D> Oob;
	for (const FOTGSourceShape& S : Src.Shapes) if (S.Kind == TEXT("oob")) Oob = S.Pts;
	FBox2D Area(ForceInit);
	if (Oob.Num() >= 3) for (const FVector2D& Q : Oob) Area += Q;
	else
	{
		for (const FOTGSourceHole& H : Src.Holes) { Area += H.Green; for (const auto& T : H.Tees) Area += T.Value; }
		if (Area.bIsValid) Area = Area.ExpandBy(120);
	}
	if (!Area.bIsValid) { Status = TEXT("The course has no holes or boundary to look round"); Changed(); return; }
	// what's not a car park: the shapes, the buildings (a metre round them)
	TArray<TArray<FVector2D>> Not, Lots;
	for (const FOTGSourceShape& S : Src.Shapes)
	{
		if (S.Kind == TEXT("parking")) Lots.Add(S.Pts);
		else if (!S.bInner && (S.Kind == TEXT("green") || S.Kind == TEXT("fairway") || S.Kind == TEXT("tee") || S.Kind == TEXT("bunker") || S.Kind == TEXT("water"))) Not.Add(S.Pts);
	}
	TArray<TArray<FVector2D>> Roofs;
	for (const FBuilding& B : Buildings) Roofs.Add(B.Pts);
	bPhotoBusy = true;
	Status = TEXT("Looking for car parks in the photo…");
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	Async(EAsyncExecution::Thread, [Weak, P, Oob, Area, Not, Lots, Roofs]() {
		// ---- a metre a cell over the area: paved (grey, not dark, not bright sand), not a shape or a roof
		const double Cell = 1.0;
		const int32 W = FMath::Clamp(FMath::CeilToInt32(Area.GetSize().X / Cell), 1, 4000), H = FMath::Clamp(FMath::CeilToInt32(Area.GetSize().Y / Cell), 1, 4000);
		auto ToM = [&](double i, double j) { return FVector2D(Area.Min.X + (i + 0.5) * Cell, Area.Max.Y - (j + 0.5) * Cell); };
		TArray<uint8> Pave;
		Pave.SetNumZeroed(W * H);
		ParallelFor(H, [&](int32 j) {
			for (int32 i = 0; i < W; i++)
			{
				const FVector2D Q = ToM(i, j);
				const FVector3d C = At(*P, Q);
				const double Mx = FMath::Max3(C.X, C.Y, C.Z), Mn = FMath::Min3(C.X, C.Y, C.Z);
				const double Lum = 0.299 * C.X + 0.587 * C.Y + 0.114 * C.Z, Sat = (Mx - Mn) / (Mx + 1e-3);
				Pave[j * W + i] = Sat < 0.24 && Lum > 0.40 && Lum < 0.93 ? 1 : 0;
			}
		});
		auto Clear = [&](const TArray<FVector2D>& Poly, double Pad) {
			FBox2D B(ForceInit); for (const FVector2D& Q : Poly) B += Q;
			B = B.ExpandBy(Pad);
			const int32 I0 = FMath::Max(0, int32((B.Min.X - Area.Min.X) / Cell)), I1 = FMath::Min(W - 1, int32((B.Max.X - Area.Min.X) / Cell));
			const int32 J0 = FMath::Max(0, int32((Area.Max.Y - B.Max.Y) / Cell)), J1 = FMath::Min(H - 1, int32((Area.Max.Y - B.Min.Y) / Cell));
			for (int32 j = J0; j <= J1; j++) for (int32 i = I0; i <= I1; i++) if (InP(Poly, ToM(i, j)) || (Pad > 0 && InP(Poly, ToM(i, j) + FVector2D(Pad, 0)))) Pave[j * W + i] = 0;
		};
		for (const TArray<FVector2D>& Poly : Not) Clear(Poly, 0);
		for (const TArray<FVector2D>& Poly : Roofs) Clear(Poly, 0);
		// ---- the cars filled in (closed 3 m), then what's narrower than 8 m taken away - paths, roads,
		// driveways (opened 4 m)
		auto Grow = [&](const TArray<uint8>& In, int32 R, bool bOr) {
			TArray<uint8> Out;
			Out.SetNumZeroed(W * H);
			TArray<FIntPoint> Disc;
			for (int32 dy = -R; dy <= R; dy++) for (int32 dx = -R; dx <= R; dx++) if (dx * dx + dy * dy <= R * R) Disc.Add(FIntPoint(dx, dy));
			ParallelFor(H, [&](int32 j) {
				for (int32 i = 0; i < W; i++)
				{
					bool V = !bOr;
					for (const FIntPoint& D : Disc)
					{
						const int32 X = i + D.X, Y = j + D.Y;
						const bool C = X >= 0 && Y >= 0 && X < W && Y < H ? In[Y * W + X] != 0 : !bOr;
						if (bOr ? C : !C) { V = bOr; break; }
					}
					Out[j * W + i] = V ? 1 : 0;
				}
			});
			return Out;
		};
		TArray<uint8> M = Grow(Grow(Pave, 3, true), 3, false);
		M = Grow(Grow(M, 4, false), 4, true);
		// ---- each piece left: big enough (600 m2), thick enough (its area over half its edge: 5 m), in the
		// boundary, not a car park already
		TArray<int32> Label;
		Label.Init(-1, W * H);
		TArray<TArray<FVector2D>> Found;
		for (int32 s = 0; s < W * H; s++)
		{
			if (!M[s] || Label[s] >= 0) continue;
			TArray<int32> Q = { s };
			Label[s] = s;
			int32 Edge = 0;
			for (int32 n = 0; n < Q.Num(); n++)
			{
				const int32 i = Q[n] % W, j = Q[n] / W;
				for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
				{
					const int32 X = i + D.X, Y = j + D.Y;
					if (X < 0 || Y < 0 || X >= W || Y >= H || !M[Y * W + X]) { Edge++; continue; }
					if (Label[Y * W + X] < 0) { Label[Y * W + X] = s; Q.Add(Y * W + X); }
				}
			}
			const double AreaM2 = Q.Num() * Cell * Cell;
			if (AreaM2 < 600 || AreaM2 / FMath::Max(1.0, Edge * Cell / 2) < 5) continue;
			FVector2D C = FVector2D::ZeroVector;
			for (int32 q : Q) C += ToM(q % W, q / W);
			C /= Q.Num();
			if (Oob.Num() >= 3 && !InP(Oob, C)) continue;
			int32 Taken = 0;
			for (int32 k = 0; k < Q.Num(); k += 7) for (const TArray<FVector2D>& L : Lots) if (InP(L, ToM(Q[k] % W, Q[k] / W))) { Taken++; break; }
			if (Taken * 7 > Q.Num() * 0.3) continue;
			// (its outline: this piece's cells only)
			FIntPoint Lo(W, H), Hi(-1, -1);
			for (int32 q : Q) { Lo.X = FMath::Min(Lo.X, q % W); Lo.Y = FMath::Min(Lo.Y, q / W); Hi.X = FMath::Max(Hi.X, q % W); Hi.Y = FMath::Max(Hi.Y, q / W); }
			const int32 GW = Hi.X - Lo.X + 1, GH = Hi.Y - Lo.Y + 1;
			TArray<uint8> Occ;
			Occ.SetNumZeroed(GW * GH);
			for (int32 q : Q) Occ[(q / W - Lo.Y) * GW + (q % W - Lo.X)] = 1;
			TArray<FVector2D> Hull = OTGEditorOutlineOf(Occ, GW, GH, [&](const FIntPoint& G) { return FVector2D(Area.Min.X + (G.X + Lo.X) * Cell, Area.Max.Y - (G.Y + Lo.Y) * Cell); }, 2.5);
			if (Hull.Num() >= 3) Found.Add(MoveTemp(Hull));
		}
		AsyncTask(ENamedThreads::GameThread, [Weak, Found]() {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->bPhotoBusy = false;
			if (!Found.Num()) { Self->Status = TEXT("No car parks found in the photo that aren't drawn already"); Self->Changed(); return; }
			Self->Change();
			Self->ClearPick();
			for (const TArray<FVector2D>& F : Found)
			{
				FOTGSourceShape S;
				S.Kind = TEXT("parking");
				S.Pts = F;
				S.Surface = TEXT("asphalt");
				S.bAuto = true;
				S.bEdited = true;
				Self->Src.Shapes.Add(S);
			}
			// (the course's car parks from now on its own: the map's, and these)
			Self->Src.bParkingKnown = true;
			Self->SelShape = Self->Src.Shapes.Num() - Found.Num();
			double M2 = 0;
			for (const TArray<FVector2D>& F : Found) M2 += PolyArea(F);
			Self->Status = FString::Printf(TEXT("Found %d car park%s in the photo (%s m²): drawn as car parks - check them, reshape or delete; Undo takes them away"),
				Found.Num(), Found.Num() == 1 ? TEXT("") : TEXT("s"), *FText::AsNumber(FMath::RoundToInt(M2)).ToString());
			UE_LOG(LogTemp, Display, TEXT("Course editor: %s"), *Self->Status);
			Self->Changed();
		});
	});
}

// ------------------------------------------------------------------ find a shape from a click

// The colours (and how even they are) where the player clicked, learned from a disc round the click;
// the ground round it scored by how far it is from those (each measure against how much it varies in
// the disc); the area grown from the click over what's close enough, at many strictnesses - each a
// candidate while it stays in the window and under the kind's biggest. The one drawn: the candidate
// whose edge sits most on edges in the photo (a mowing line, the rough, trees, a path) of those no
// wider than the kind can be; Smaller and Bigger step through the others (where fairway and rough
// look alike, the player decides). Each smoothed, its holes filled, and outlined. Other shapes are
// walls: greens, tees, bunkers and water always, fairways for a fairway.
struct SOTGCourseEditor::FFindCtx
{
	FString Kind;
	int32 N = 0, C0 = 0, R0 = 0, SR = 1;
	bool bForce = false;                // (the seeds all in, however unlike: an outline the player drew)
	double Cell = 1, Tol = 1, Smooth = 1, MinA = 0;
	FVector2D Min = FVector2D::ZeroVector;
	TArray<float> Dist;                 // (how unlike the click each cell is)
	TArray<uint8> Wall;
	TArray<int32> Seeds;
	TArray<double> Taus, Areas;         // (the candidates, smallest first)
	int32 Pick = INDEX_NONE;
	TArray<FVector2D> Pts;              // (the shape drawn: changed since, Smaller and Bigger leave it)
};

namespace
{
	using FFind = SOTGCourseEditor::FFindCtx;
	const FIntPoint Four[] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };

	// The cells grown from the click over what's within Tau; its cell count (bEdge: it reached the window's side)
	int32 GrowFind(const FFind& C, double Tau, TArray<uint8>& M, bool& bEdge)
	{
		const int32 N = C.N;
		M.Init(0, N * N);
		bEdge = false;
		TArray<int32> Q;
		for (int32 k : C.Seeds) if ((C.bForce || C.Dist[k] <= Tau) && !M[k]) { M[k] = 1; Q.Add(k); }
		for (int32 n = 0; n < Q.Num(); n++)
		{
			const int32 i = Q[n] % N, j = Q[n] / N;
			if (i == 0 || j == 0 || i == N - 1 || j == N - 1) bEdge = true;
			for (const FIntPoint& D : Four)
			{
				const int32 X = i + D.X, Y = j + D.Y;
				if (X < 0 || Y < 0 || X >= N || Y >= N) continue;
				const int32 k = Y * N + X;
				if (!M[k] && C.Dist[k] <= Tau) { M[k] = 1; Q.Add(k); }
			}
		}
		return Q.Num();
	}

	// What's outside M (reached from the window's sides): the rest of it is M with its holes filled
	void OutsideOf(int32 N, const TArray<uint8>& M, TArray<uint8>& Out)
	{
		Out.Init(0, N * N);
		TArray<int32> Q;
		for (int32 k = 0; k < N; k++) for (const int32 c : { k, (N - 1) * N + k, k * N, k * N + N - 1 }) if (!M[c] && !Out[c]) { Out[c] = 1; Q.Add(c); }
		for (int32 n = 0; n < Q.Num(); n++)
		{
			const int32 i = Q[n] % N, j = Q[n] / N;
			for (const FIntPoint& D : Four)
			{
				const int32 X = i + D.X, Y = j + D.Y;
				if (X < 0 || Y < 0 || X >= N || Y >= N) continue;
				const int32 k = Y * N + X;
				if (!M[k] && !Out[k]) { Out[k] = 1; Q.Add(k); }
			}
		}
	}

	// The widest M is across (m): twice the furthest any cell is from its outside edge (chamfer
	// distances), over it with its holes filled - trees or a green inside don't make it narrower
	double WidestOf(int32 N, double Cell, const TArray<uint8>& M)
	{
		TArray<uint8> Out;
		OutsideOf(N, M, Out);
		TArray<float> F;
		F.SetNumUninitialized(N * N);
		for (int32 k = 0; k < N * N; k++) F[k] = Out[k] ? 0.f : 1e9f;
		const float D1 = 1.f, D2 = 1.41421f;
		for (int32 j = 0; j < N; j++) for (int32 i = 0; i < N; i++)
		{
			float& V = F[j * N + i];
			if (V == 0) continue;
			if (i == 0 || j == 0) { V = 1; continue; }
			V = FMath::Min(V, FMath::Min(F[j * N + i - 1] + D1, F[(j - 1) * N + i] + D1));
			V = FMath::Min(V, FMath::Min(F[(j - 1) * N + i - 1] + D2, i + 1 < N ? F[(j - 1) * N + i + 1] + D2 : 1e9f));
		}
		float Mx = 0;
		for (int32 j = N - 1; j >= 0; j--) for (int32 i = N - 1; i >= 0; i--)
		{
			float& V = F[j * N + i];
			if (V == 0) continue;
			if (i == N - 1 || j == N - 1) V = 1;
			else
			{
				V = FMath::Min(V, FMath::Min(F[j * N + i + 1] + D1, F[(j + 1) * N + i] + D1));
				V = FMath::Min(V, FMath::Min(F[(j + 1) * N + i + 1] + D2, i > 0 ? F[(j + 1) * N + i - 1] + D2 : 1e9f));
			}
			Mx = FMath::Max(Mx, V);
		}
		return 2.0 * Mx * Cell;
	}

	// A candidate's outline: smoothed (gaps and notches closed fully; spurs opened off by half as much,
	// so a narrow neck of fairway between trees and a path stays), its holes filled, the piece with the
	// click in it (or nearest it); empty, with why, if there's only a scrap
	TArray<FVector2D> OutlineFind(const FFind& C, const TArray<uint8>& In, FString& Why)
	{
		const int32 N = C.N;
		auto Morph = [&](const TArray<uint8>& A, int32 R, bool bGrow) {
			TArray<uint8> B;
			B.SetNumZeroed(N * N);
			ParallelFor(N, [&](int32 j) {
				for (int32 i = 0; i < N; i++)
				{
					bool V = !bGrow;
					for (int32 dj = -R; dj <= R && V != bGrow; dj++) for (int32 di = -R; di <= R; di++)
					{
						if (di * di + dj * dj > R * R) continue;
						const int32 X = i + di, Y = j + dj;
						const bool Cv = X >= 0 && Y >= 0 && X < N && Y < N && A[Y * N + X];
						if (Cv == bGrow) { V = bGrow; break; }
					}
					B[j * N + i] = V && !C.Wall[j * N + i] ? 1 : 0;
				}
			});
			return B;
		};
		const int32 SmR = FMath::Max(1, FMath::RoundToInt32(C.Smooth / C.Cell)), OpR = FMath::Max(1, SmR / 2);
		TArray<uint8> M = Morph(Morph(In, SmR, true), SmR, false);
		M = Morph(Morph(M, OpR, false), OpR, true);
		TArray<uint8> Out;
		OutsideOf(N, M, Out);
		for (int32 k = 0; k < N * N; k++) M[k] = Out[k] ? 0 : 1;
		int32 Start = INDEX_NONE;
		for (int32 r = 0; r <= C.SR * 3 && Start == INDEX_NONE; r++)
			for (int32 dj = -r; dj <= r && Start == INDEX_NONE; dj++) for (int32 di = -r; di <= r; di++)
			{
				const int32 X = C.C0 + di, Y = C.R0 + dj;
				if (X >= 0 && Y >= 0 && X < N && Y < N && M[Y * N + X]) { Start = Y * N + X; break; }
			}
		if (Start == INDEX_NONE) { Why = FString::Printf(TEXT("Couldn't make out a %s there: click nearer its middle - or draw it"), *KindLabel(C.Kind).ToLower()); return {}; }
		TArray<uint8> Occ;
		Occ.SetNumZeroed(N * N);
		Occ[Start] = 1;
		TArray<int32> Q = { Start };
		for (int32 n = 0; n < Q.Num(); n++)
		{
			const int32 i = Q[n] % N, j = Q[n] / N;
			for (const FIntPoint& D : Four)
			{
				const int32 X = i + D.X, Y = j + D.Y;
				if (X < 0 || Y < 0 || X >= N || Y >= N) continue;
				const int32 k = Y * N + X;
				if (M[k] && !Occ[k]) { Occ[k] = 1; Q.Add(k); }
			}
		}
		if (Q.Num() * C.Cell * C.Cell < C.MinA) { Why = FString::Printf(TEXT("Only a scrap of %s there: click nearer its middle - or draw it"), *KindLabel(C.Kind).ToLower()); return {}; }
		return OTGEditorOutlineOf(Occ, N, N, [&](const FIntPoint& G) { return FVector2D(C.Min.X + G.X * C.Cell, C.Min.Y + G.Y * C.Cell); }, C.Tol);
	}
}

double SOTGCourseEditor::FindStrokeR() const
{
	return ModeKind == TEXT("fairway") || ModeKind == TEXT("water") ? 2.5 : ModeKind == TEXT("green") ? 1.25 : 0.75;
}

// How far Q is from the stroke's line (m)
static double StrokeDist(const TArray<FVector2D>& S, const FVector2D& Q)
{
	if (S.Num() == 1) return FVector2D::Distance(S[0], Q);
	double Best = TNumericLimits<double>::Max();
	for (int32 k = 0; k + 1 < S.Num(); k++)
	{
		const FVector2D A = S[k], D = S[k + 1] - A;
		const double L2 = D.SizeSquared();
		const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(Q - A, D) / L2, 0.0, 1.0) : 0.0;
		Best = FMath::Min(Best, FVector2D::Distance(A + D * T, Q));
	}
	return Best;
}

void SOTGCourseEditor::FindInPhoto(const FVector2D& ClickIn, const TArray<FVector2D>& Stroke)
{
	if (bPhotoBusy) return;
	const FString Kind = ModeKind;
	const TSharedPtr<const FPhotoPixels> P = PhotoPixels();
	if (!P.IsValid()) { Status = TEXT("Finding shapes needs the course's aerial photo: put the course in the game first"); Changed(); return; }
	// (how far to look, how fine, the disc learned from, the sizes it can be, how closely it's outlined,
	// how much it's smoothed, the widest across it's drawn at first - m)
	struct FSize { double R, Cell, SeedR, MinA, MaxA, Tol, Smooth, MaxW; };
	FSize Z = Kind == TEXT("fairway") ? FSize{ 280, 1.0, 5, 250, 45000, 1.5, 4, 70 }
		: Kind == TEXT("water") ? FSize{ 260, 1.0, 3, 40, 90000, 1.2, 3, 1e9 }
		: Kind == TEXT("green") ? FSize{ 50, 0.5, 2.5, 60, 3000, 0.45, 2, 55 }
		: Kind == TEXT("tee") ? FSize{ 35, 0.5, 1.5, 20, 1200, 0.35, 1, 35 }
		: FSize{ 35, 0.5, 1.0, 6, 1200, 0.35, 1, 45 };   // bunker
	FVector2D Click = ClickIn;
	const bool bStroke = Stroke.Num() >= 2;   // (a scribble)
	const double StrokeR = FMath::Max(FindStrokeR(), Z.Cell * 0.75);
	if (bStroke)
	{
		// (a scribble: looked for round its middle, far enough out to grow well past it - the window
		// kept to 1100 cells across; the sizes it can be at least as wide as it)
		FBox2D Ob(ForceInit);
		for (const FVector2D& Q : Stroke) Ob += Q;
		Click = Ob.GetCenter();
		const FVector2D Ext = Ob.GetExtent();
		Z.R = FMath::Min(FMath::Max(Z.R, FMath::Max(Ext.X, Ext.Y) + Z.R * 0.6), 550 * Z.Cell);
		Z.MinA *= 0.5;
		Z.MaxW = FMath::Max(Z.MaxW, 1.2 * 2 * (FMath::Min(Ext.X, Ext.Y) + StrokeR));
	}
	TArray<TArray<FVector2D>> Walls;
	for (const FOTGSourceShape& S : Src.Shapes)
	{
		if (S.bInner || S.Pts.Num() < 3) continue;
		const bool bWall = S.Kind == TEXT("green") || S.Kind == TEXT("tee") || S.Kind == TEXT("bunker") || S.Kind == TEXT("water") || (S.Kind == TEXT("fairway") && Kind == TEXT("fairway"));
		if (!bWall) continue;
		if (!bStroke && InP(S.Pts, Click)) { Status = FString::Printf(TEXT("There's a %s there already: click where there's no shape"), *KindLabel(S.Kind).ToLower()); Changed(); return; }
		FBox2D B(ForceInit); for (const FVector2D& Q : S.Pts) B += Q;
		if (B.Intersect(FBox2D(Click - FVector2D(Z.R), Click + FVector2D(Z.R)))) Walls.Add(S.Pts);
	}
	bPhotoBusy = true;
	Status = bStroke ? FString::Printf(TEXT("Looking for the rest of the %s in the photo…"), *KindLabel(Kind).ToLower()) : FString::Printf(TEXT("Looking for the %s in the photo…"), *KindLabel(Kind).ToLower());
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	Async(EAsyncExecution::Thread, [Weak, P, Click, Kind, Z0 = Z, Walls, Stroke, bStroke, StrokeR]() {
		FSize Z = Z0;
		TSharedRef<FFind> C = MakeShared<FFind>();
		C->bForce = bStroke;
		C->Kind = Kind; C->Cell = Z.Cell; C->Tol = Z.Tol; C->Smooth = Z.Smooth; C->MinA = Z0.MinA;
		const int32 N = C->N = FMath::Max(8, FMath::CeilToInt32(2 * Z.R / Z.Cell));
		C->Min = Click - FVector2D(Z.R);
		auto ToM = [&](int32 i, int32 j) { return FVector2D(C->Min.X + (i + 0.5) * Z.Cell, C->Min.Y + (j + 0.5) * Z.Cell); };   // (row 0 south)
		C->C0 = FMath::Clamp(int32((Click.X - C->Min.X) / Z.Cell), 0, N - 1); C->R0 = FMath::Clamp(int32((Click.Y - C->Min.Y) / Z.Cell), 0, N - 1);
		// ---- each cell: its colour, and how uneven the ground round it is (rough is patchier than mown turf)
		TArray<FVector4d> Fe;
		Fe.SetNumUninitialized(N * N);
		TArray<double> Lum;
		Lum.SetNumUninitialized(N * N);
		C->Wall.SetNumZeroed(N * N);
		ParallelFor(N, [&](int32 j) {
			for (int32 i = 0; i < N; i++)
			{
				const FVector2D Q = ToM(i, j);
				const FVector3d Col = At(*P, Q);
				Fe[j * N + i] = FVector4d(Col.X, Col.Y, Col.Z, 0);
				Lum[j * N + i] = 0.299 * Col.X + 0.587 * Col.Y + 0.114 * Col.Z;
				for (const TArray<FVector2D>& Wp : Walls) if (InP(Wp, Q)) { C->Wall[j * N + i] = 1; break; }
			}
		});
		const int32 TR = FMath::Max(1, FMath::RoundToInt32(1.2 / Z.Cell));
		ParallelFor(N, [&](int32 j) {
			for (int32 i = 0; i < N; i++)
			{
				double S = 0, S2 = 0; int32 K = 0;
				for (int32 dj = -TR; dj <= TR; dj++) for (int32 di = -TR; di <= TR; di++)
				{
					const int32 X = i + di, Y = j + dj;
					if (X < 0 || Y < 0 || X >= N || Y >= N) continue;
					const double L = Lum[Y * N + X]; S += L; S2 += L * L; K++;
				}
				const double M = S / K;
				Fe[j * N + i].W = FMath::Sqrt(FMath::Max(0.0, S2 / K - M * M));
			}
		});
		// ---- what it looks like where clicked
		C->SR = FMath::Max(1, FMath::RoundToInt32(Z.SeedR / Z.Cell));
		FVector4d Mu(0, 0, 0, 0), Var(0, 0, 0, 0);
		if (bStroke)
		{
			// (a scribble: every cell under its stroke, and the one nearest its middle where the found
			// piece is looked for after)
			FBox2D Ob(ForceInit);
			for (const FVector2D& Q : Stroke) Ob += Q;
			Ob = Ob.ExpandBy(StrokeR);
			const int32 I0 = FMath::Max(0, int32((Ob.Min.X - C->Min.X) / Z.Cell) - 1), I1 = FMath::Min(N - 1, int32((Ob.Max.X - C->Min.X) / Z.Cell) + 1);
			const int32 J0 = FMath::Max(0, int32((Ob.Min.Y - C->Min.Y) / Z.Cell) - 1), J1 = FMath::Min(N - 1, int32((Ob.Max.Y - C->Min.Y) / Z.Cell) + 1);
			double BestD = TNumericLimits<double>::Max();
			for (int32 j = J0; j <= J1; j++) for (int32 i = I0; i <= I1; i++)
			{
				const int32 k = j * N + i;
				if (C->Wall[k] || StrokeDist(Stroke, ToM(i, j)) > StrokeR) continue;
				C->Seeds.Add(k); Mu += Fe[k];
				const double D = FVector2D::DistSquared(ToM(i, j), Click);
				if (D < BestD) { BestD = D; C->C0 = i; C->R0 = j; }
			}
			C->SR = FMath::Max(C->SR, FMath::RoundToInt32(0.25 * FMath::Min(Ob.GetSize().X, Ob.GetSize().Y) / Z.Cell));
			// (bigger than the scribble itself, at the least)
			Z.MinA = FMath::Max(Z.MinA, C->Seeds.Num() * Z.Cell * Z.Cell * 1.2);
			Z.MaxA = FMath::Max(Z.MaxA, C->Seeds.Num() * Z.Cell * Z.Cell * 4);
		}
		else
		for (int32 dj = -C->SR; dj <= C->SR; dj++) for (int32 di = -C->SR; di <= C->SR; di++)
		{
			const int32 X = C->C0 + di, Y = C->R0 + dj;
			if (di * di + dj * dj > C->SR * C->SR || X < 0 || Y < 0 || X >= N || Y >= N || C->Wall[Y * N + X]) continue;
			C->Seeds.Add(Y * N + X); Mu += Fe[Y * N + X];
		}
		FString Why;
		TArray<FVector2D> Found;
		if (C->Seeds.Num() >= 3)
		{
			Mu = Mu * (1.0 / C->Seeds.Num());
			for (int32 k : C->Seeds) { const FVector4d D = Fe[k] - Mu; Var += FVector4d(D.X * D.X, D.Y * D.Y, D.Z * D.Z, D.W * D.W); }
			Var = Var * (1.0 / C->Seeds.Num());
			const FVector4d Floor(0.025, 0.025, 0.025, 0.012);
			FVector4d Sd;
			for (int32 k = 0; k < 4; k++) Sd[k] = FMath::Max(FMath::Sqrt(Var[k]), Floor[k]);
			C->Dist.SetNumUninitialized(N * N);
			ParallelFor(N * N, [&](int32 k) {
				double S = 0;
				for (int32 c = 0; c < 4; c++) { const double D = (Fe[k][c] - Mu[c]) / Sd[c]; S += D * D; }
				C->Dist[k] = C->Wall[k] ? 1e9f : float(FMath::Sqrt(S / 4));
			});
			// ---- how sharp the photo changes at each cell (its colour's slope, over a cell each way)
			TArray<float> Grad;
			Grad.SetNumZeroed(N * N);
			ParallelFor(N, [&](int32 j) {
				if (j == 0 || j == N - 1) return;
				for (int32 i = 1; i < N - 1; i++)
				{
					double S = 0;
					for (int32 c = 0; c < 3; c++)
					{
						const double Gx = Fe[j * N + i + 1][c] - Fe[j * N + i - 1][c], Gy = Fe[(j + 1) * N + i][c] - Fe[(j - 1) * N + i][c];
						S += Gx * Gx + Gy * Gy;
					}
					Grad[j * N + i] = float(FMath::Sqrt(S));
				}
			});
			// ---- the candidates: grown at each strictness, from the click (a new one only when it's
			// grown a tenth or more); the one drawn first scored by how sharp the photo is along its edge
			const double CellA = Z.Cell * Z.Cell;
			double BestScore = -1;
			TArray<uint8> M;
			for (double T = 0.75; T <= 6.01; T += 0.25)
			{
				bool bEdge = false;
				const double A = GrowFind(*C, T, M, bEdge) * CellA;
				if (bEdge || A > Z.MaxA) break;   // (spilt: looser only spills more)
				if (A < Z.MinA || (C->Areas.Num() && A < C->Areas.Last() * 1.1)) continue;
				double Sum = 0; int32 Cnt = 0;
				for (int32 k = 0; k < N * N; k++)
				{
					if (!M[k]) continue;
					const int32 i = k % N, j = k / N;
					for (const FIntPoint& D : Four)
					{
						const int32 X = i + D.X, Y = j + D.Y;
						if (X < 0 || Y < 0 || X >= N || Y >= N || M[Y * N + X]) continue;
						Sum += FMath::Max(Grad[k], Grad[Y * N + X]); Cnt++;
					}
				}
				C->Taus.Add(T); C->Areas.Add(A);
				const double Score = Cnt ? Sum / Cnt : 0;
				if (Score > BestScore && WidestOf(N, Z.Cell, M) <= Z.MaxW) { BestScore = Score; C->Pick = C->Taus.Num() - 1; }
			}
			if (!C->Taus.Num()) Why = FString::Printf(TEXT("Couldn't make out a %s there: click nearer its middle, where it looks most like itself - or draw it"), *KindLabel(Kind).ToLower());
			else
			{
				if (C->Pick == INDEX_NONE) C->Pick = 0;   // (all wider than it can be: the smallest)
				bool bEdge = false;
				GrowFind(*C, C->Taus[C->Pick], M, bEdge);
				Found = OutlineFind(*C, M, Why);
			}
		}
		else Why = bStroke ? FString(TEXT("Scribble over the photo where the shape is (not over another shape)")) : FString(TEXT("Click on the photo where the shape is (not on another shape)"));
		AsyncTask(ENamedThreads::GameThread, [Weak, Found, Why, Kind, C]() {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->bPhotoBusy = false;
			if (Found.Num() < 3) { Self->Status = Why.IsEmpty() ? FString(TEXT("Couldn't outline it: draw it instead")) : Why; Self->Changed(); return; }
			Self->Change();
			FOTGSourceShape S;
			S.Kind = Kind;
			S.Pts = Found;
			S.bEdited = true;
			S.Src = TEXT("user");   // (found where the player said: theirs, not one to review)
			Self->Src.Shapes.Add(S);
			Self->ClearPick();
			Self->SelShape = Self->Src.Shapes.Num() - 1;
			C->Pts = Found;
			Self->FindLast = C;
			Self->FindShape = Self->SelShape;
			Self->Status = FString::Printf(TEXT("Found a %s of %s m² in the photo. Too much or too little? Smaller / Bigger on the Shapes panel, or drag its corners, or Undo. Click another to find more, Esc when done."),
				*KindLabel(Kind).ToLower(), *FText::AsNumber(FMath::RoundToInt(PolyArea(Found))).ToString());
			UE_LOG(LogTemp, Display, TEXT("Course editor: %s (candidate %d of %d)"), *Self->Status, C->Pick + 1, C->Taus.Num());
			Self->Changed();
		});
	});
}

bool SOTGCourseEditor::CanFindStep(int32 Dir) const
{
	if (!FindLast.IsValid() || !Src.Shapes.IsValidIndex(FindShape) || Src.Shapes[FindShape].Pts != FindLast->Pts) return false;
	return FindLast->Taus.IsValidIndex(FindLast->Pick + Dir);
}

// The shape just found redrawn at the next candidate smaller or bigger (one step of Undo)
void SOTGCourseEditor::FindStep(int32 Dir)
{
	if (bPhotoBusy || !CanFindStep(Dir)) return;
	const TSharedPtr<FFindCtx> C = FindLast;
	const int32 To = C->Pick + Dir;
	bPhotoBusy = true;
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	Async(EAsyncExecution::Thread, [Weak, C, To]() {
		TArray<uint8> M;
		bool bEdge = false;
		GrowFind(*C, C->Taus[To], M, bEdge);
		FString Why;
		const TArray<FVector2D> Found = OutlineFind(*C, M, Why);
		AsyncTask(ENamedThreads::GameThread, [Weak, C, To, Found, Why]() {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->bPhotoBusy = false;
			if (Found.Num() < 3 || !Self->Src.Shapes.IsValidIndex(Self->FindShape) || Self->FindLast != C) { Self->Status = Why.IsEmpty() ? FString(TEXT("Couldn't outline it at that size")) : Why; Self->Changed(); return; }
			Self->Change();
			Self->Src.Shapes[Self->FindShape].Pts = Found;
			C->Pick = To;
			C->Pts = Found;
			Self->ClearPick();
			Self->SelShape = Self->FindShape;
			Self->Status = FString::Printf(TEXT("The %s now %s m² (size %d of %d): Smaller / Bigger again, drag its corners, or Undo."),
				*KindLabel(C->Kind).ToLower(), *FText::AsNumber(FMath::RoundToInt(PolyArea(Found))).ToString(), To + 1, C->Taus.Num());
			UE_LOG(LogTemp, Display, TEXT("Course editor: %s"), *Self->Status);
			Self->Changed();
		});
	});
}

// ------------------------------------------------------------------ the test

// -editortestfind=<kind>@X,Z[;X,Z...]: each point clicked with Find in the photo, the map centred on it and
// photographed after (Saved/Screenshots/editor_find_<n>.png), then the game closed
void SOTGCourseEditor::FindTestStep()
{
	FString Arg;
	if (!FParse::Value(FCommandLine::Get(), TEXT("editortestfind="), Arg, false) || FindTest > 99 || FPlatformTime::Seconds() < FindTestAt || bPhotoBusy) return;
	if (FindTest == 99) { FindTest = 100; FPlatformMisc::RequestExit(false, TEXT("editortestfind")); return; }
	FString Kind, Pts;
	if (!Arg.Split(TEXT("@"), &Kind, &Pts)) return;
	TArray<FString> List;
	Pts.ParseIntoArray(List, TEXT(";"));
	const int32 K = FindTest / 2;
	// (-editortestfindstep=D: then Smaller (-1) or Bigger (1) D times on the last one found, photographed)
	int32 Steps = 0;
	if (K >= List.Num() && FParse::Value(FCommandLine::Get(), TEXT("editortestfindstep="), Steps) && Steps != 0 && FindTest - 2 * List.Num() < FMath::Abs(Steps))
	{
		FindStep(Steps > 0 ? 1 : -1);
		FindTest++; FindTestAt = FPlatformTime::Seconds() + 2; return;
	}
	if (K >= List.Num())
	{
		if (Steps != 0) { UE_LOG(LogTemp, Display, TEXT("editortest find step: %s"), *Status); if (GEngine) GEngine->Exec(nullptr, TEXT("OTG.Shot editor_find_step")); }
		FindTest = 99; FindTestAt = FPlatformTime::Seconds() + 2; return;
	}
	FString Xs, Zs;
	List[K].Split(TEXT(","), &Xs, &Zs);
	const FVector2D Q(FCString::Atod(*Xs), FCString::Atod(*Zs));
	if (FindTest % 2 == 0)
	{
		SetMode(EMode::Find, Kind);
		Canvas->Cx = Q.X; Canvas->Cz = Q.Y; Canvas->Scale = Kind == TEXT("fairway") || Kind == TEXT("water") ? 2.6 : 6;
		FindInPhoto(Q);
		FindTest++; FindTestAt = FPlatformTime::Seconds() + 2; return;
	}
	UE_LOG(LogTemp, Display, TEXT("editortest find %s at %.0f,%.0f: %s"), *Kind, Q.X, Q.Y, *Status);
	if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot editor_find_%d"), K));
	FindTest++; FindTestAt = FPlatformTime::Seconds() + 2;
}

void SOTGCourseEditor::AlignTestStep()
{
	FString At;
	const bool bAlign = FParse::Param(FCommandLine::Get(), TEXT("editortestalign")) || FParse::Value(FCommandLine::Get(), TEXT("editortestalign="), At, false);
	const bool bRestore = FParse::Param(FCommandLine::Get(), TEXT("editortestrestore")) || FParse::Value(FCommandLine::Get(), TEXT("editortestrestore="), At, false);
	if ((!bAlign && !bRestore) || AlignTest >= 99 || FPlatformTime::Seconds() < AlignTestAt || bPhotoBusy || bQuicking || Status.StartsWith(TEXT("Saving"))) return;
	auto Shot = [](const TCHAR* N) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
	auto Wait = [this](double S) { AlignTestAt = FPlatformTime::Seconds() + S; };
	auto Count = [this]() {
		int32 Paths = 0, Lots = 0, Auto = 0;
		for (const FOTGSourceShape& S : Src.Shapes) { Paths += S.IsLine(); Lots += S.Kind == TEXT("parking"); Auto += S.bAuto; }
		return FString::Printf(TEXT("%d shapes, %d cart paths, %d car parks (%d found in the photo), %d moved from their originals, %d undo steps"), Src.Shapes.Num(), Paths, Lots, Auto, OriginalsCount(), UndoStack.Num());
	};
	switch (AlignTest)
	{
	case 0:
		if (At.Contains(TEXT(","))) { Canvas->Cx = FCString::Atod(*At.Left(At.Find(TEXT(",")))); Canvas->Cz = FCString::Atod(*At.Mid(At.Find(TEXT(",")) + 1)); }
		Canvas->Scale = 9; Tab = 1;
		UE_LOG(LogTemp, Display, TEXT("editortest align: opened: %s"), *Count());
		Changed(); AlignTest = 1; Wait(3); return;
	case 1:
		Shot(bRestore ? TEXT("editor_reopened") : TEXT("editor_before_align"));
		AlignTest = 10; Wait(2); return;
	case 10:
		if (bRestore) { RestoreOriginals(); UE_LOG(LogTemp, Display, TEXT("editortest align: restored: %s; %s"), *Status, *Count()); AlignTest = 20; Wait(2); return; }
		AlignWhat = TEXT("all"); AutoAlign(); AlignTest = 2; Wait(1); return;
	case 2: UE_LOG(LogTemp, Display, TEXT("editortest align: %s; %s"), *Status, *Count()); AlignTest = 3; Wait(2); return;
	// (-editortestclean: no Undo, re-align or test move - only Auto-align, Find car parks and Save, as a player would)
	case 3: Shot(TEXT("editor_aligned")); AlignTest = FParse::Param(FCommandLine::Get(), TEXT("editortestclean")) ? 50 : 30; Wait(2); return;
	case 50: FindCarParks(); AlignTest = 6; Wait(1); return;
	case 30: Undo(); UE_LOG(LogTemp, Display, TEXT("editortest align: undone: %s"), *Count()); AlignTest = 4; Wait(2); return;
	case 4: Shot(TEXT("editor_undone")); AlignTest = 40; Wait(2); return;
	case 40: AutoAlign(); AlignTest = 5; Wait(1); return;
	case 5:
	{
		// (a cart path picked and moved 3 m, as a drag would)
		int32 Path = INDEX_NONE;
		double Best = 1e9;
		const FVector2D C(Canvas->Cx, Canvas->Cz);
		for (int32 i = 0; i < Src.Shapes.Num(); i++)
			if (Src.Shapes[i].IsLine()) { const double D = FVector2D::Distance(Mean(Src.Shapes[i].Pts), C); if (D < Best) { Best = D; Path = i; } }
		if (Path != INDEX_NONE) { Change(); FOTGSourceShape& S = Src.Shapes[Path]; if (!S.Orig.Num()) S.Orig = S.Pts; for (FVector2D& Q : S.Pts) Q += FVector2D(3, 0); ClearPick(); SelShape = Path; }
		UE_LOG(LogTemp, Display, TEXT("editortest align: again: %s; cart path %d moved; %s"), *Status, Path, *Count());
		FindCarParks(); AlignTest = 6; Wait(1); return;
	}
	case 6:
	{
		UE_LOG(LogTemp, Display, TEXT("editortest align: %s; %s"), *Status, *Count());
		FString Lot;
		if (FParse::Value(FCommandLine::Get(), TEXT("editortestlot="), Lot, false) && Lot.Contains(TEXT(","))) { Canvas->Cx = FCString::Atod(*Lot.Left(Lot.Find(TEXT(",")))); Canvas->Cz = FCString::Atod(*Lot.Mid(Lot.Find(TEXT(",")) + 1)); Canvas->Scale = 3; }
		Changed(); AlignTest = 7; Wait(2); return;
	}
	case 7: Shot(TEXT("editor_carparks")); Save(1); AlignTest = 20; Wait(3); return;
	case 20: Shot(bRestore ? TEXT("editor_restored") : TEXT("editor_saved")); if (bRestore) Save(1); AlignTest = 21; Wait(3); return;
	case 21: UE_LOG(LogTemp, Display, TEXT("editortest align: done: %s; %s"), *Status, *Count()); AlignTest = 99; FPlatformMisc::RequestExit(false, TEXT("editortest")); return;
	default: return;
	}
}
