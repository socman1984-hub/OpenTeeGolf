// See OTGStructures.h.

#include "World/OTGStructures.h"
#include "World/OTGBridges.h"
#include "App/OTGMods.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace
{
	const TCHAR* File = TEXT("structures.json");
	double R2(double V) { return FMath::RoundToDouble(V * 100.0) / 100.0; }

	TArray<TSharedPtr<FJsonValue>> PtsJson(const TArray<FVector2D>& Pts, double Scale)
	{
		TArray<TSharedPtr<FJsonValue>> L;
		for (const FVector2D& P : Pts)
			L.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(FMath::RoundToDouble(P.X * Scale) / Scale),
				MakeShared<FJsonValueNumber>(FMath::RoundToDouble(P.Y * Scale) / Scale) }));
		return L;
	}
	bool ReadPts(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, TArray<FVector2D>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if (!O->TryGetArrayField(Field, L)) return false;
		for (const TSharedPtr<FJsonValue>& V : *L)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (!V.IsValid() || !V->TryGetArray(A) || A->Num() < 2) continue;
			const FVector2D P((*A)[0]->AsNumber(), (*A)[1]->AsNumber());
			if (FMath::IsFinite(P.X) && FMath::IsFinite(P.Y)) Out.Add(P);
		}
		return true;
	}

	TSharedRef<FJsonObject> ToJson(const FOTGPlacedBuilding& B)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), B.Id);
		O->SetStringField(TEXT("type"), B.Type);
		O->SetNumberField(TEXT("x"), R2(B.X)); O->SetNumberField(TEXT("z"), R2(B.Z));
		O->SetNumberField(TEXT("yaw"), R2(B.Yaw));
		O->SetNumberField(TEXT("width"), R2(B.Width)); O->SetNumberField(TEXT("depth"), R2(B.Depth));
		if (B.Storeys) O->SetNumberField(TEXT("storeys"), B.Storeys);
		O->SetNumberField(TEXT("seed"), B.Seed);
		if (!B.Style.IsEmpty()) O->SetStringField(TEXT("style"), B.Style);
		if (B.Shape.Num() >= 3) O->SetArrayField(TEXT("shape"), PtsJson(B.Shape, 10000.0));
		if (B.IsMod())
		{
			O->SetNumberField(TEXT("tall"), FMath::RoundToDouble(B.Tall * 10000.0) / 10000.0);
			O->SetBoolField(TEXT("solid"), B.bSolid);
			O->SetBoolField(TEXT("object"), B.bObject);
		}
		return O;
	}
	TSharedRef<FJsonObject> ToJson(const FOTGPlacedLine& L)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), L.Id);
		O->SetStringField(TEXT("kind"), L.Kind);
		if (L.Kind != TEXT("track")) O->SetStringField(TEXT("look"), L.Look);
		if (L.Kind == TEXT("road")) { O->SetNumberField(TEXT("width"), R2(L.Width)); O->SetBoolField(TEXT("lines"), L.bLines); }
		O->SetArrayField(TEXT("pts"), PtsJson(L.Pts, 100.0));
		return O;
	}
	bool FromJson(const TSharedPtr<FJsonObject>& O, FOTGPlacedBuilding& B)
	{
		double V = 0;
		if (!O.IsValid() || !O->TryGetStringField(TEXT("type"), B.Type) || !(FOTGPlacedBuilding::Types().Contains(B.Type) || (B.IsMod() && B.Type.Len() < 300))) return false;
		if (!O->TryGetNumberField(TEXT("x"), B.X) || !O->TryGetNumberField(TEXT("z"), B.Z) || !FMath::IsFinite(B.X + B.Z)) return false;
		O->TryGetStringField(TEXT("id"), B.Id);
		float Lo, Hi;
		FOTGPlacedBuilding::Limits(B.Type, Lo, Hi);
		if (O->TryGetNumberField(TEXT("yaw"), V) && FMath::IsFinite(V)) B.Yaw = float(FMath::Fmod(FMath::Fmod(V, 360.0) + 360.0, 360.0));
		if (O->TryGetNumberField(TEXT("width"), V) && FMath::IsFinite(V)) B.Width = FMath::Clamp(float(V), Lo, Hi);
		if (O->TryGetNumberField(TEXT("depth"), V) && FMath::IsFinite(V)) B.Depth = FMath::Clamp(float(V), Lo, Hi);
		if (O->TryGetNumberField(TEXT("storeys"), V)) B.Storeys = FMath::Clamp(int32(V), 0, FOTGPlacedBuilding::MaxStoreys(B.Type));
		if (O->TryGetNumberField(TEXT("seed"), V)) B.Seed = int32(FMath::Clamp(V, 0.0, 2147483647.0));
		if (O->TryGetStringField(TEXT("style"), B.Style) && !FOTGPlacedBuilding::Styles().Contains(B.Style)) B.Style.Empty();
		ReadPts(O, TEXT("shape"), B.Shape);
		if (B.Shape.Num() < 3) B.Shape.Reset();
		if (B.IsMod())
		{
			if (O->TryGetNumberField(TEXT("tall"), V) && FMath::IsFinite(V)) B.Tall = float(FMath::Clamp(V, 0.0, 1000.0));
			O->TryGetBoolField(TEXT("solid"), B.bSolid);
			O->TryGetBoolField(TEXT("object"), B.bObject);
			B.Storeys = 0;
		}
		return true;
	}
	bool FromJson(const TSharedPtr<FJsonObject>& O, FOTGPlacedLine& L)
	{
		if (!O.IsValid() || !O->TryGetStringField(TEXT("kind"), L.Kind) || !FOTGPlacedLine::Kinds().Contains(L.Kind)) return false;
		O->TryGetStringField(TEXT("id"), L.Id);
		const TArray<FString>& Looks = FOTGPlacedLine::Looks(L.Kind);
		if (!O->TryGetStringField(TEXT("look"), L.Look) || !Looks.Contains(L.Look)) L.Look = Looks[0];
		double V = 0;
		L.Width = FOTGPlacedLine::WidthFor(L.Look);
		if (O->TryGetNumberField(TEXT("width"), V) && FMath::IsFinite(V)) L.Width = FMath::Clamp(float(V), FOTGPlacedLine::RoadLo, FOTGPlacedLine::RoadHi);
		O->TryGetBoolField(TEXT("lines"), L.bLines);
		return ReadPts(O, TEXT("pts"), L.Pts) && L.Pts.Num() >= 2 && L.Length() > 0.3;
	}
	template <typename T> FString Condensed(const T& V)
	{
		FString Out;
		const auto Wr = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(ToJson(V), Wr);
		return Out;
	}

	bool InPoly(const TArray<FVector2D>& Poly, const FVector2D& P)
	{
		bool bIn = false;
		for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
			if ((Poly[i].Y > P.Y) != (Poly[j].Y > P.Y) && P.X < (Poly[j].X - Poly[i].X) * (P.Y - Poly[i].Y) / (Poly[j].Y - Poly[i].Y) + Poly[i].X) bIn = !bIn;
		return bIn;
	}
	double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D D = B - A;
		const double L2 = D.SizeSquared();
		return FVector2D::Distance(P, L2 > 1e-12 ? A + D * FMath::Clamp(FVector2D::DotProduct(P - A, D) / L2, 0.0, 1.0) : A);
	}
}

// ------------------------------------------------------------------ a building

const TArray<FString>& FOTGPlacedBuilding::Types()
{
	static const TArray<FString> T = { TEXT("house"), TEXT("clubhouse"), TEXT("garage"), TEXT("shed"), TEXT("barn"), TEXT("shelter"), TEXT("commercial") };
	return T;
}

FString FOTGPlacedBuilding::TypeLabel(const FString& Type)
{
	if (otg::mods::IsThing(Type)) return otg::mods::ThingName(Type);
	if (Type == TEXT("clubhouse")) return TEXT("Clubhouse");
	if (Type == TEXT("garage")) return TEXT("Garage");
	if (Type == TEXT("shed")) return TEXT("Shed");
	if (Type == TEXT("barn")) return TEXT("Barn");
	if (Type == TEXT("shelter")) return TEXT("Porch or shelter");
	if (Type == TEXT("commercial")) return TEXT("Shop or office");
	return TEXT("House");
}

const TArray<FString>& FOTGPlacedBuilding::Styles()
{
	// (Hearthline's: EHearthlineStyle's names)
	static const TArray<FString> S = { FString(), TEXT("Ranch"), TEXT("Colonial"), TEXT("CapeCod"), TEXT("Craftsman"), TEXT("Farmhouse"), TEXT("Modern"), TEXT("Cottage"), TEXT("SplitLevel") };
	return S;
}

FString FOTGPlacedBuilding::StyleLabel(const FString& Style)
{
	if (Style.IsEmpty()) return TEXT("Any style");
	if (Style == TEXT("CapeCod")) return TEXT("Cape Cod");
	if (Style == TEXT("SplitLevel")) return TEXT("Split level");
	return Style;
}

TArray<TPair<FString, FVector2f>> FOTGPlacedBuilding::Sizes(const FString& Type)
{
	auto Of = [](FVector2f S, FVector2f M, FVector2f L) {
		return TArray<TPair<FString, FVector2f>>{ { TEXT("Small"), S }, { TEXT("Medium"), M }, { TEXT("Large"), L } };
	};
	if (otg::mods::IsThing(Type))
	{
		// (as it was made, half that and twice; where its mod isn't here, nothing to go by)
		const otg::mods::FThing* T = otg::mods::Thing(Type);
		const FVector2f S = T ? FVector2f(T->Width, T->Depth) : FVector2f(5, 5);
		return { { TEXT("Half size"), S * 0.5f }, { TEXT("As made"), S }, { TEXT("Double size"), S * 2.f } };
	}
	if (Type == TEXT("clubhouse")) return Of({ 24, 14 }, { 36, 18 }, { 54, 24 });
	if (Type == TEXT("garage")) return Of({ 4, 6.5f }, { 7, 7 }, { 10.5f, 7.5f });
	if (Type == TEXT("shed")) return Of({ 3, 2.4f }, { 4.5f, 3 }, { 6, 4 });
	if (Type == TEXT("barn")) return Of({ 9, 12 }, { 12, 18 }, { 16, 30 });
	if (Type == TEXT("shelter")) return Of({ 4, 3 }, { 6, 4.5f }, { 10, 7 });
	if (Type == TEXT("commercial")) return Of({ 14, 11 }, { 28, 18 }, { 50, 32 });
	TArray<TPair<FString, FVector2f>> H = Of({ 11, 8.5f }, { 15, 11 }, { 20, 14 });
	H.Emplace(FString(TEXT("Very large")), FVector2f(28, 18));
	return H;
}

void FOTGPlacedBuilding::Limits(const FString& Type, float& OutLo, float& OutHi)
{
	OutLo = 6; OutHi = 40;
	if (otg::mods::IsThing(Type)) { OutLo = 0.02f; OutHi = 400; }   // (either side: its size goes by ModSize)
	else if (Type == TEXT("clubhouse")) { OutLo = 8; OutHi = 90; }
	else if (Type == TEXT("garage")) { OutLo = 3.5f; OutHi = 20; }
	else if (Type == TEXT("shed")) { OutLo = 2; OutHi = 12; }
	else if (Type == TEXT("barn")) { OutLo = 6; OutHi = 60; }
	else if (Type == TEXT("shelter")) { OutLo = 2; OutHi = 24; }
	else if (Type == TEXT("commercial")) { OutLo = 6; OutHi = 110; }
}

int32 FOTGPlacedBuilding::MaxStoreys(const FString& Type)
{
	return Type == TEXT("house") || Type == TEXT("clubhouse") ? 3 : Type == TEXT("commercial") ? 6 : 1;
}

TArray<FVector2D> FOTGPlacedBuilding::Footprint() const
{
	const FVector2D C = At(), F = Front() * Depth, R = Right() * Width;
	TArray<FVector2D> Out;
	if (Shape.Num() >= 3) { for (const FVector2D& P : Shape) Out.Add(C + R * P.X + F * P.Y); return Out; }
	return { C - R / 2 + F / 2, C + R / 2 + F / 2, C + R / 2 - F / 2, C - R / 2 - F / 2 };
}

bool FOTGPlacedBuilding::Over(const FVector2D& P, double MarginM) const
{
	const TArray<FVector2D> F = Footprint();
	if (InPoly(F, P)) return true;
	if (MarginM > 0) for (int32 i = 0; i < F.Num(); i++) if (SegDist(P, F[i], F[(i + 1) % F.Num()]) < MarginM) return true;
	return false;
}

bool FOTGPlacedBuilding::IsMod() const { return otg::mods::IsThing(Type); }

void FOTGPlacedBuilding::FromMod(bool bSize)
{
	const otg::mods::FThing* T = otg::mods::Thing(Type);
	if (!T) return;
	if (bSize) { Width = T->Width; Depth = T->Depth; }
	else Depth = Width * T->Depth / FMath::Max(T->Width, 0.001f);
	Tall = T->Height / FMath::Max(T->Width, 0.001f);
	Shape = T->Outline;
	bSolid = T->bSolid;
	bObject = T->bObject;
	Storeys = 0;
	Style.Empty();
}

void FOTGPlacedBuilding::SetWidth(float W)
{
	if (IsMod()) Depth *= W / FMath::Max(Width, 0.001f);
	Width = W;
}

float FOTGPlacedBuilding::ModSize() const
{
	const otg::mods::FThing* T = otg::mods::Thing(Type);
	return T ? Width / FMath::Max(T->Width, 0.001f) : 0.f;
}

double FOTGPlacedBuilding::HeightM() const
{
	if (IsMod()) return FMath::Clamp(double(Tall) * Width, 0.0, 400.0);
	if (Type == TEXT("house")) return Storeys ? 2.9 * Storeys + 2.3 : 6.0;
	if (Type == TEXT("clubhouse")) return 3.9 * FMath::Max(Storeys, 1) + 2.5;
	if (Type == TEXT("commercial")) return 3.7 * FMath::Max(Storeys, 1) + 1.0;
	if (Type == TEXT("barn")) return 6.5;
	if (Type == TEXT("garage")) return 3.6;
	return 3.0;
}

void FOTGPlacedBuilding::SetType(const FString& To)
{
	if (To == Type || !(Types().Contains(To) || otg::mods::Thing(To))) return;
	if (IsMod() || otg::mods::IsThing(To))
	{
		// (from a mod's or to one: the new one's own size and outline)
		Type = To;
		Shape.Reset();
		Tall = 0; bSolid = true; bObject = false; Storeys = 0;
		const FVector2f S = Sizes(To)[1].Value;
		Width = S.X; Depth = S.Y;
		FromMod(true);
		return;
	}
	if (!Shape.Num())
	{
		const auto Was = Sizes(Type), Now = Sizes(To);
		for (int32 i = 0; i < Was.Num(); i++)
			if (FMath::IsNearlyEqual(Was[i].Value.X, Width, .05f) && FMath::IsNearlyEqual(Was[i].Value.Y, Depth, .05f))
			{
				const FVector2f S = Now[FMath::Min(i, Now.Num() - 1)].Value;
				Width = S.X; Depth = S.Y;
				break;
			}
	}
	Type = To;
	float Lo, Hi;
	Limits(To, Lo, Hi);
	Width = FMath::Clamp(Width, Lo, Hi);
	Depth = FMath::Clamp(Depth, Lo, Hi);
	const int32 Max = MaxStoreys(To);
	Storeys = Max > 1 ? FMath::Min(Storeys, Max) : 0;
}

void FOTGPlacedBuilding::FromOutline(const TArray<FVector2D>& Pts)
{
	if (Pts.Num() < 3) return;
	// (the smallest rectangle round it, along one of its sides; its front the longer side's way)
	double Best = TNumericLimits<double>::Max();
	FVector2D Bu(1, 0), Bmin, Bmax;
	for (int32 i = 0; i < Pts.Num(); i++)
	{
		const FVector2D U = (Pts[(i + 1) % Pts.Num()] - Pts[i]).GetSafeNormal();
		if (U.IsNearlyZero()) continue;
		const FVector2D N(-U.Y, U.X);
		FBox2D B(ForceInit);
		for (const FVector2D& P : Pts) B += FVector2D(FVector2D::DotProduct(P, U), FVector2D::DotProduct(P, N));
		const double A = B.GetSize().X * B.GetSize().Y;
		if (A < Best - 1e-6) { Best = A; Bu = U; Bmin = B.Min; Bmax = B.Max; }
	}
	const FVector2D N(-Bu.Y, Bu.X), Mid = (Bmin + Bmax) / 2, Sz = Bmax - Bmin;
	const FVector2D C = Bu * Mid.X + N * Mid.Y;
	const FVector2D F = Sz.X >= Sz.Y ? N : Bu;   // (front: square to the longer side)
	X = C.X; Z = C.Y;
	Yaw = float(FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(F.X, F.Y)) + 360.0, 360.0));
	float Lo, Hi;
	Limits(Type, Lo, Hi);
	const double W0 = FMath::Max(Sz.X, Sz.Y), D0 = FMath::Max(FMath::Min(Sz.X, Sz.Y), 0.1);
	Width = FMath::Clamp(float(W0), Lo, Hi);
	Depth = FMath::Clamp(float(D0), Lo, Hi);
	Shape.Reset();
	const FVector2D Fr = Front(), Rt = Right();
	for (const FVector2D& P : Pts) Shape.Add(FVector2D(FVector2D::DotProduct(P - C, Rt) / W0, FVector2D::DotProduct(P - C, Fr) / D0));
	// (a rectangle drawn: just that)
	double A2 = 0;
	for (int32 i = 0; i < Shape.Num(); i++) { const FVector2D& P = Shape[i], & Q = Shape[(i + 1) % Shape.Num()]; A2 += P.X * Q.Y - Q.X * P.Y; }
	if (FMath::Abs(A2) / 2 > 0.96) Shape.Reset();
}

void FOTGPlacedBuilding::FaceNearest(const FVector2D& Way)
{
	int32 Turns = 0;
	double Best = -2;
	const FVector2D F0 = Front(), R0 = Right(), Q[4] = { F0, R0, -F0, -R0 };
	for (int32 k = 0; k < 4; k++) if (const double D = FVector2D::DotProduct(Q[k], Way); D > Best + 1e-6) { Best = D; Turns = k; }
	if (!Turns) return;
	const TArray<FVector2D> Walls = Footprint();
	Yaw = float(FMath::Fmod(Yaw + 90.0 * Turns, 360.0));
	if (Turns % 2) Swap(Width, Depth);
	if (Shape.Num())
	{
		Shape.Reset();
		for (const FVector2D& P : Walls) Shape.Add(FVector2D(FVector2D::DotProduct(P - At(), Right()) / Width, FVector2D::DotProduct(P - At(), Front()) / Depth));
	}
}

// ------------------------------------------------------------------ a line

const TArray<FString>& FOTGPlacedLine::Kinds()
{
	static const TArray<FString> K = { TEXT("fence"), TEXT("road"), TEXT("track") };
	return K;
}

FString FOTGPlacedLine::KindLabel(const FString& Kind)
{
	return Kind == TEXT("road") ? TEXT("Road") : Kind == TEXT("track") ? TEXT("Train track") : TEXT("Fence");
}

const TArray<FString>& FOTGPlacedLine::Looks(const FString& Kind)
{
	static const TArray<FString> Fence = { TEXT("wood"), TEXT("picket"), TEXT("chain"), TEXT("stone") };
	static const TArray<FString> Road = { TEXT("street"), TEXT("main"), TEXT("drive") };
	static const TArray<FString> Track = { TEXT("track") };
	return Kind == TEXT("road") ? Road : Kind == TEXT("track") ? Track : Fence;
}

FString FOTGPlacedLine::LookLabel(const FString& Look)
{
	if (Look == TEXT("wood")) return TEXT("Wooden rails");
	if (Look == TEXT("picket")) return TEXT("White picket");
	if (Look == TEXT("chain")) return TEXT("Chain-link");
	if (Look == TEXT("stone")) return TEXT("Stone wall");
	if (Look == TEXT("main")) return TEXT("Main road");
	if (Look == TEXT("street")) return TEXT("Side street");
	if (Look == TEXT("drive")) return TEXT("Driveway");
	return TEXT("Train track");
}

float FOTGPlacedLine::WidthFor(const FString& Look) { return Look == TEXT("main") ? 8.f : Look == TEXT("drive") ? 3.2f : 6.f; }
double FOTGPlacedLine::FenceHeight(const FString& Look) { return Look == TEXT("picket") ? 1.05 : Look == TEXT("chain") ? 1.8 : Look == TEXT("stone") ? 0.95 : 1.2; }

double FOTGPlacedLine::Length() const
{
	double L = 0;
	for (int32 i = 0; i + 1 < Pts.Num(); i++) L += FVector2D::Distance(Pts[i], Pts[i + 1]);
	return L;
}

double FOTGPlacedLine::DistTo(const FVector2D& P) const
{
	const TArray<FVector2D> L = Path();
	double D = TNumericLimits<double>::Max();
	for (int32 i = 0; i + 1 < L.Num(); i++) D = FMath::Min(D, SegDist(P, L[i], L[i + 1]));
	return D;
}

TArray<FVector2D> FOTGPlacedLine::Path(double StepM) const
{
	TArray<FVector2D> In;
	for (const FVector2D& P : Pts) if (!In.Num() || FVector2D::Distance(In.Last(), P) > 0.05) In.Add(P);
	if (Kind == TEXT("fence") || In.Num() < 2) return In;
	// (centripetal Catmull-Rom: through every point, no loops where they're uneven)
	TArray<FVector2D> Fine;
	const int32 N = In.Num();
	for (int32 i = 0; i + 1 < N; i++)
	{
		const FVector2D P1 = In[i], P2 = In[i + 1];
		const FVector2D P0 = i ? In[i - 1] : P1 * 2 - P2, P3 = i + 2 < N ? In[i + 2] : P2 * 2 - P1;
		const double T0 = 0, T1 = T0 + FMath::Sqrt(FVector2D::Distance(P0, P1)), T2 = T1 + FMath::Sqrt(FVector2D::Distance(P1, P2)), T3 = T2 + FMath::Sqrt(FVector2D::Distance(P2, P3));
		const int32 K = FMath::Clamp(FMath::CeilToInt(FVector2D::Distance(P1, P2) / 0.5), 1, 2000);
		for (int32 k = 0; k < K; k++)
		{
			const double T = FMath::Lerp(T1, T2, double(k) / K);
			const FVector2D A1 = P0 * ((T1 - T) / (T1 - T0)) + P1 * ((T - T0) / (T1 - T0));
			const FVector2D A2 = P1 * ((T2 - T) / (T2 - T1)) + P2 * ((T - T1) / (T2 - T1));
			const FVector2D A3 = P2 * ((T3 - T) / (T3 - T2)) + P3 * ((T - T2) / (T3 - T2));
			const FVector2D B1 = A1 * ((T2 - T) / (T2 - T0)) + A2 * ((T - T0) / (T2 - T0));
			const FVector2D B2 = A2 * ((T3 - T) / (T3 - T1)) + A3 * ((T - T1) / (T3 - T1));
			Fine.Add(B1 * ((T2 - T) / (T2 - T1)) + B2 * ((T - T1) / (T2 - T1)));
		}
	}
	Fine.Add(In.Last());
	// (then even steps along it)
	double Total = 0;
	for (int32 i = 0; i + 1 < Fine.Num(); i++) Total += FVector2D::Distance(Fine[i], Fine[i + 1]);
	const int32 Steps = FMath::Clamp(FMath::RoundToInt(Total / FMath::Max(StepM, 0.25)), 1, 20000);
	TArray<FVector2D> Out = { Fine[0] };
	double Run = 0;
	int32 s = 1;
	for (int32 i = 0; i + 1 < Fine.Num() && s < Steps; i++)
	{
		const double L = FVector2D::Distance(Fine[i], Fine[i + 1]);
		while (s < Steps && Run + L >= Total * s / Steps) { Out.Add(FMath::Lerp(Fine[i], Fine[i + 1], L > 1e-9 ? (Total * s / Steps - Run) / L : 0.0)); s++; }
		Run += L;
	}
	Out.Add(Fine.Last());
	return Out;
}

TArray<double> FOTGPlacedLine::TrackTops(const TArray<FVector2D>& P, TFunctionRef<double(double, double)> GroundAt) const
{
	const int32 N = P.Num();
	TArray<double> G, Out;
	for (int32 i = 0; i < N; i++)
	{
		// (the highest across the bed: a track over a cross slope stands on its high side)
		const FVector2D D = (P[FMath::Min(i + 1, N - 1)] - P[FMath::Max(i - 1, 0)]).GetSafeNormal(), S(-D.Y, D.X);
		const FVector2D L = P[i] + S * TrackHalfM, R = P[i] - S * TrackHalfM;
		G.Add(FMath::Max3(GroundAt(P[i].X, P[i].Y), GroundAt(L.X, L.Y), GroundAt(R.X, R.Y)));
	}
	for (int32 i = 0; i < N; i++)
	{
		double Sum = 0, W = 0;
		for (int32 k = -3; k <= 3; k++) { const double w = 4 - FMath::Abs(k); Sum += w * G[FMath::Clamp(i + k, 0, N - 1)]; W += w; }
		Out.Add(FMath::Max(Sum / W, G[i]) + TrackTopM);
	}
	return Out;
}

// ------------------------------------------------------------------ the list

FString FOTGStructures::NewId() { return FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(10).ToLower(); }

// (buildingtypes.js footprintInfo and buildingKey: the outline's middle by area, rounded as Math.round)
FString FOTGStructures::KeyOf(const TArray<FVector2D>& Pts)
{
	double A = 0, Cx = 0, Cz = 0;
	FVector2D Mean = FVector2D::ZeroVector;
	for (int32 i = 0; i < Pts.Num(); i++)
	{
		const FVector2D& P = Pts[i];
		const FVector2D& Q = Pts[(i + 1) % Pts.Num()];
		const double C = P.X * Q.Y - Q.X * P.Y;
		A += C; Cx += (P.X + Q.X) * C; Cz += (P.Y + Q.Y) * C;
		Mean += P / Pts.Num();
	}
	const FVector2D M = FMath::Abs(A) < 1e-6 ? Mean : FVector2D(Cx / (3 * A), Cz / (3 * A));
	return FString::Printf(TEXT("%d,%d"), FMath::FloorToInt32(M.X + 0.5), FMath::FloorToInt32(M.Y + 0.5));
}

namespace
{
	// (the course built again can move a building's middle over a rounding edge)
	bool SameKey(const FString& A, const FString& B)
	{
		if (A == B) return true;
		FString Ax, Az, Bx, Bz;
		return A.Split(TEXT(","), &Ax, &Az) && B.Split(TEXT(","), &Bx, &Bz)
			&& FMath::Abs(FCString::Atoi(*Ax) - FCString::Atoi(*Bx)) <= 1 && FMath::Abs(FCString::Atoi(*Az) - FCString::Atoi(*Bz)) <= 1;
	}
}

bool FOTGStructures::IsGone(const FString& Key) const { return Gone.ContainsByPredicate([&](const FString& G) { return SameKey(G, Key); }); }
void FOTGStructures::PutBack(const FString& Key) { Gone.RemoveAll([&](const FString& G) { return SameKey(G, Key); }); }

bool FOTGStructures::Remove(const FString& Id)
{
	return Buildings.RemoveAll([&](const FOTGPlacedBuilding& B) { return B.Id == Id; }) + Lines.RemoveAll([&](const FOTGPlacedLine& L) { return L.Id == Id; }) > 0;
}

FString FOTGStructures::PickAt(const FVector2D& P, double MarginM) const
{
	for (int32 i = Buildings.Num() - 1; i >= 0; i--) if (Buildings[i].Over(P, MarginM * 0.5)) return Buildings[i].Id;
	FString Hit;
	double Best = MarginM;
	for (const FOTGPlacedLine& L : Lines)
		if (const double D = L.DistTo(P) - L.HalfWidth(); D < Best) { Best = D; Hit = L.Id; }
	return Hit;
}

FString FOTGStructures::Sig(const FOTGPlacedBuilding& B) { return Condensed(B); }
FString FOTGStructures::Sig(const FOTGPlacedLine& L) { return Condensed(L); }

TMap<FString, FString> FOTGStructures::Sigs() const
{
	TMap<FString, FString> M;
	for (const FOTGPlacedBuilding& B : Buildings) M.Add(B.Id, Sig(B));
	for (const FOTGPlacedLine& L : Lines) M.Add(L.Id, Sig(L));
	return M;
}

bool FOTGStructures::Same(const FOTGStructures& O) const { return Gone.Num() == O.Gone.Num() && !Gone.ContainsByPredicate([&](const FString& G) { return !O.Gone.Contains(G); }) && Buildings.Num() == O.Buildings.Num() && Lines.Num() == O.Lines.Num() && Sigs().OrderIndependentCompareEqual(O.Sigs()); }

TArray<FString> FOTGStructures::Changes(const FOTGStructures& Was) const
{
	struct FCount { int32 Added = 0, Changed = 0, Gone = 0; };
	TMap<FString, FCount> By;
	const TMap<FString, FString> Old = Was.Sigs(), New = Sigs();
	auto Name = [](const FOTGStructures& S, const FString& Id) {
		if (const FOTGPlacedBuilding* B = S.Building(Id)) return FOTGPlacedBuilding::TypeLabel(B->Type);
		const FOTGPlacedLine* L = S.Line(Id);
		return L ? FOTGPlacedLine::KindLabel(L->Kind) : FString();
	};
	for (const auto& P : New) { const FString* O = Old.Find(P.Key); if (!O) By.FindOrAdd(Name(*this, P.Key)).Added++; else if (*O != P.Value) By.FindOrAdd(Name(*this, P.Key)).Changed++; }
	for (const auto& P : Old) if (!New.Contains(P.Key)) By.FindOrAdd(Name(Was, P.Key)).Gone++;
	TArray<FString> Out;
	int32 Taken = 0, Back = 0;
	for (const FString& G : Gone) Taken += !Was.Gone.Contains(G);
	for (const FString& G : Was.Gone) Back += !Gone.Contains(G);
	if (Taken) Out.Add(FString::Printf(TEXT("The course's own buildings: %d taken out"), Taken));
	if (Back) Out.Add(FString::Printf(TEXT("The course's own buildings: %d put back"), Back));
	for (const auto& P : By)
	{
		TArray<FString> Bits;
		if (P.Value.Added) Bits.Add(FString::Printf(TEXT("%d added"), P.Value.Added));
		if (P.Value.Changed) Bits.Add(FString::Printf(TEXT("%d changed"), P.Value.Changed));
		if (P.Value.Gone) Bits.Add(FString::Printf(TEXT("%d taken out"), P.Value.Gone));
		Out.Add(FString::Printf(TEXT("%s: %s"), *P.Key, *FString::Join(Bits, TEXT(", "))));
	}
	return Out;
}

FString FOTGStructures::PathIn(const FString& Dir) { return FPaths::Combine(Dir, File); }

FOTGStructures FOTGStructures::Load(const FString& Dir)
{
	FOTGStructures S;
	if (Dir.IsEmpty()) return S;
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (FFileHelper::LoadFileToString(Text, *PathIn(Dir)) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid())
	{
		TSet<FString> Ids;
		auto Own = [&Ids](FString& Id) { if (Id.IsEmpty() || Ids.Contains(Id)) Id = NewId(); Ids.Add(Id); };
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if (J->TryGetArrayField(TEXT("buildings"), L))
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				FOTGPlacedBuilding B;
				if (V.IsValid() && V->TryGetObject(O) && FromJson(*O, B)) { Own(B.Id); S.Buildings.Add(B); }
			}
		if (J->TryGetArrayField(TEXT("lines"), L))
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				FOTGPlacedLine P;
				if (V.IsValid() && V->TryGetObject(O) && FromJson(*O, P)) { Own(P.Id); S.Lines.Add(P); }
			}
	}
	if (const TArray<TSharedPtr<FJsonValue>>* G = nullptr; J.IsValid() && J->TryGetArrayField(TEXT("gone"), G))
		for (const TSharedPtr<FJsonValue>& V : *G) { FString K; if (V.IsValid() && V->TryGetString(K) && K.Contains(TEXT(","))) S.Gone.AddUnique(K); }
	// the fences the Bridges tab made before there was a Structures tab: here now, each run of them
	// (one stretch starting where the last ended) one fence. An id from where it is, so taking them over
	// twice makes the same one
	FOTGBridgeDesign Old = FOTGBridgeDesign::Load(Dir);
	if (Old.Fences.Num())
	{
		for (int32 i = 0; i < Old.Fences.Num();)
		{
			FOTGPlacedLine P;
			P.Pts = { FVector2D(Old.Fences[i].AX, Old.Fences[i].AZ), FVector2D(Old.Fences[i].BX, Old.Fences[i].BZ) };
			for (i++; i < Old.Fences.Num() && FVector2D::Distance(P.Pts.Last(), FVector2D(Old.Fences[i].AX, Old.Fences[i].AZ)) < 0.02; i++) P.Pts.Add(FVector2D(Old.Fences[i].BX, Old.Fences[i].BZ));
			P.Id = FString::Printf(TEXT("f%d_%d_%d_%d"), FMath::RoundToInt(P.Pts[0].X * 10), FMath::RoundToInt(P.Pts[0].Y * 10), FMath::RoundToInt(P.Pts[1].X * 10), FMath::RoundToInt(P.Pts[1].Y * 10));
			if (!S.Line(P.Id)) S.Lines.Add(P);
		}
		if (S.Save(Dir)) { Old.Fences.Reset(); Old.Save(Dir); }
		UE_LOG(LogTemp, Display, TEXT("Structures: the course's fences taken over from its bridges"));
	}
	return S;
}

bool FOTGStructures::Save(const FString& Dir) const
{
	if (Dir.IsEmpty()) return false;
	const FString Path = PathIn(Dir);
	if (IsEmpty()) return !IFileManager::Get().FileExists(*Path) || IFileManager::Get().Delete(*Path);
	const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetNumberField(TEXT("version"), 1);
	TArray<TSharedPtr<FJsonValue>> Bl, Ll;
	for (const FOTGPlacedBuilding& B : Buildings) Bl.Add(MakeShared<FJsonValueObject>(ToJson(B)));
	for (const FOTGPlacedLine& L : Lines) Ll.Add(MakeShared<FJsonValueObject>(ToJson(L)));
	J->SetArrayField(TEXT("buildings"), Bl);
	J->SetArrayField(TEXT("lines"), Ll);
	if (Gone.Num())
	{
		TArray<TSharedPtr<FJsonValue>> Gl;
		for (const FString& G : Gone) Gl.Add(MakeShared<FJsonValueString>(G));
		J->SetArrayField(TEXT("gone"), Gl);
	}
	FString Out;
	FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Out));
	// (beside it, then moved over: never half a file)
	const FString Part = Path + TEXT(".part");
	return FFileHelper::SaveStringToFile(Out, *Part, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && IFileManager::Get().Move(*Path, *Part, true, true);
}

bool FOTGStructures::SaveMerged(const FString& Dir, const FOTGStructures& Base, const FOTGStructures& Mine, FOTGStructures& Out)
{
	Out = Load(Dir);
	const TMap<FString, FString> Was = Base.Sigs();
	for (const auto& P : Was) if (!Mine.Building(P.Key) && !Mine.Line(P.Key)) Out.Remove(P.Key);
	for (const FOTGPlacedBuilding& B : Mine.Buildings)
	{
		const FString* W = Was.Find(B.Id);
		if (W && *W == Sig(B)) continue;
		if (FOTGPlacedBuilding* Have = Out.Building(B.Id)) *Have = B; else Out.Buildings.Add(B);
	}
	for (const FOTGPlacedLine& L : Mine.Lines)
	{
		const FString* W = Was.Find(L.Id);
		if (W && *W == Sig(L)) continue;
		if (FOTGPlacedLine* Have = Out.Line(L.Id)) *Have = L; else Out.Lines.Add(L);
	}
	for (const FString& G : Base.Gone) if (!Mine.Gone.Contains(G)) Out.Gone.Remove(G);
	for (const FString& G : Mine.Gone) if (!Base.Gone.Contains(G)) Out.Gone.AddUnique(G);
	return Out.Save(Dir);
}

void FOTGStructures::Solids(TArray<FOTGPlacedSolid>& Out, TFunctionRef<double(double, double)> GroundAt) const
{
	auto Low = [&](const TArray<FVector2D>& Pts) { double L = 1e300; for (const FVector2D& P : Pts) L = FMath::Min(L, GroundAt(P.X, P.Y)); return L; };
	for (const FOTGPlacedBuilding& B : Buildings)
	{
		if (B.IsMod() && B.bObject)
		{
			// (an object stands on the lowest ground under it: OTGModModels.cpp)
			if (B.bSolid && B.HeightM() > 0.02) Out.Add({ B.Footprint(), B.HeightM(), true });
			continue;
		}
		if (B.IsMod() && !B.bSolid) continue;
		if (B.Type != TEXT("shelter")) 
		{
			// (it stands on the highest ground under it, its foundation down to the lowest)
			const TArray<FVector2D> F = B.Footprint();
			double Hi = -1e300;
			for (const FVector2D& P : F) Hi = FMath::Max(Hi, GroundAt(P.X, P.Y));
			Out.Add({ F, B.HeightM() + Hi - Low(F), true });
			continue;
		}
		// (open at the sides: its corner posts)
		const FVector2D F = B.Front(), R = B.Right();
		for (double Sx : { -1.0, 1.0 }) for (double Sy : { -1.0, 1.0 })
		{
			const FVector2D C = B.At() + R * (Sx * (B.Width / 2 - 0.35)) + F * (Sy * (B.Depth / 2 - 0.35));
			Out.Add({ { C - R * 0.1 - F * 0.1, C + R * 0.1 - F * 0.1, C + R * 0.1 + F * 0.1, C - R * 0.1 + F * 0.1 }, 2.5, true });
		}
	}
	auto Run = [&Out](const FVector2D& A, const FVector2D& B, double HalfThick, double PieceM, double H, bool bBuilding) {
		const double L = FVector2D::Distance(A, B);
		if (L < 0.05) return;
		const FVector2D Side = FVector2D(-(B - A).Y, (B - A).X) / L * HalfThick;
		const int32 N = FMath::Max(1, FMath::CeilToInt(L / PieceM));
		for (int32 i = 0; i < N; i++)
		{
			const FVector2D P0 = FMath::Lerp(A, B, double(i) / N), P1 = FMath::Lerp(A, B, double(i + 1) / N);
			Out.Add({ { P0 - Side, P1 - Side, P1 + Side, P0 + Side }, H, bBuilding });
		}
	};
	for (const FOTGPlacedLine& L : Lines)
	{
		if (L.Kind == TEXT("road")) continue;
		if (L.Kind == TEXT("fence"))
		{
			// (a piece a section long, so each sits on the ground under it, up or down a slope)
			const bool bStone = L.Look == TEXT("stone");
			for (int32 i = 0; i + 1 < L.Pts.Num(); i++) Run(L.Pts[i], L.Pts[i + 1], bStone ? 0.24 : 0.08, 1.65, FOTGPlacedLine::FenceHeight(L.Look), bStone);
			continue;
		}
		// (a track: its rails, 17 cm over the bed the ball rolls on)
		const TArray<FVector2D> P = L.Path(FOTGPlacedLine::TrackStepM);
		const TArray<double> Top = L.TrackTops(P, GroundAt);
		for (int32 i = 0; i + 1 < P.Num(); i++)
		{
			const FVector2D D = (P[i + 1] - P[i]).GetSafeNormal(), S(-D.Y, D.X);
			for (double Sd : { -1.0, 1.0 })
			{
				const FVector2D O = S * (Sd * FOTGPlacedLine::GaugeM / 2), T = S * 0.05;
				const TArray<FVector2D> Q = { P[i] + O - T, P[i + 1] + O - T, P[i + 1] + O + T, P[i] + O + T };
				Out.Add({ Q, FMath::Max(Top[i], Top[i + 1]) + 0.17 - Low(Q), false });
			}
		}
	}
}

void FOTGStructures::NoTrees(TArray<TArray<FVector2D>>& Out) const
{
	for (const FOTGPlacedBuilding& B : Buildings) Out.Add(B.Footprint());
	for (const FOTGPlacedLine& L : Lines)
	{
		if (L.Kind == TEXT("fence")) continue;
		const double H = L.Kind == TEXT("track") ? FOTGPlacedLine::TrackHalfM + 0.45 : L.Width * 0.5;
		const TArray<FVector2D> P = L.Path(4.0);
		for (int32 i = 0; i + 1 < P.Num(); i++)
		{
			const FVector2D D = (P[i + 1] - P[i]).GetSafeNormal(), S = FVector2D(-D.Y, D.X) * H;
			Out.Add({ P[i] + S, P[i + 1] + S, P[i + 1] - S, P[i] - S });
		}
	}
}

bool FOTGStructures::InAny(const TArray<TArray<FVector2D>>& Areas, double X, double Z, double Clear)
{
	const FVector2D P(X, Z);
	for (const TArray<FVector2D>& Pts : Areas)
	{
		bool bIn = false;
		for (int32 a = 0, b = Pts.Num() - 1; a < Pts.Num(); b = a++)
		{
			const FVector2D& A = Pts[a]; const FVector2D& B = Pts[b];
			if ((A.Y > Z) != (B.Y > Z) && X < (B.X - A.X) * (Z - A.Y) / (B.Y - A.Y) + A.X) bIn = !bIn;
			if (FVector2D::DistSquared(P, FMath::ClosestPointOnSegment2D(P, A, B)) < Clear * Clear) return true;
		}
		if (bIn) return true;
	}
	return false;
}

void FOTGStructures::KeepOff(TArray<TArray<FVector2D>>& Out) const
{
	for (const FOTGPlacedBuilding& B : Buildings) Out.Add(B.Footprint());
	for (const FOTGPlacedLine& L : Lines)
	{
		if (L.Kind == TEXT("road")) continue;   // (the road mask keeps it off those)
		if (L.Kind == TEXT("fence") && L.Look != TEXT("stone")) continue;
		const double H = L.Kind == TEXT("track") ? FOTGPlacedLine::TrackHalfM + 0.45 : 0.22;
		const TArray<FVector2D> P = L.Path(FOTGPlacedLine::TrackStepM);
		for (int32 i = 0; i + 1 < P.Num(); i++)
		{
			const FVector2D D = (P[i + 1] - P[i]).GetSafeNormal(), S = FVector2D(-D.Y, D.X) * H, E = D * 0.2;
			Out.Add({ P[i] - S - E, P[i + 1] - S + E, P[i + 1] + S + E, P[i] + S - E });
		}
	}
}
