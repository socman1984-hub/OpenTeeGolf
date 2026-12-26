// The hole's flyover (FOTGRoundFlyover, OTGRoundParts.h): as a hole starts the camera flies from behind
// the tee down the hole - over the tee, the hole's aim points and on to the green, high enough to clear
// the trees, looking ahead along the hole - and ends in front of the green looking at the flag, then
// cuts to the ball. A course's own flyover for a hole (the course designer's Flyover tab: views picked
// in the free view) is flown instead where there is one.

#include "Round/OTGRound.h"
#include "UI/OTGUi.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "UnrealClient.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGFlyover, Log, All);

#include "Round/OTGRoundShared.h"

using namespace otg::ui;

namespace
{
	// (a uniform Catmull-Rom curve through P1..P2, with P0 and P3 either side)
	FVector CatmullRom(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, double T)
	{
		const double T2 = T * T, T3 = T2 * T;
		return 0.5 * ((2.0 * P1) + (P2 - P0) * T + (2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3) * T2 + (3.0 * P1 - P0 - 3.0 * P2 + P3) * T3);
	}
	constexpr double AutoHeightM = 32;   // (above the highest ground near the line: clear of most trees)
	constexpr double EndHeightM = 16;    // (in front of the green)
}

// ------------------------------------------------------------------ flying it

bool FOTGRoundFlyover::Start()
{
	AOTGRound* R = Round;
	bOn = false;
	if (!R->Data || R->bRange || R->bMini || !R->Data->Holes.IsValidIndex(R->HoleIndex)) return false;
	Load();
	Pos.Reset();
	LookAt.Reset();
	if (const FOTGFlyPath* P = CustomFor(R->Hole().Number)) BuildCustom(*P);
	else BuildAuto();
	if (Pos.Num() < 2) return false;
	Finish();
	T = 0;
	bOn = true;
	R->Camera.OverviewLeft = 0;
	Tick(0.f);
	if (!R->bHeld) R->HudView.Toast(TEXT("Enter: skip the flyover"), 2.5f);
	UE_LOG(LogOTGFlyover, Display, TEXT("Hole %d's flyover: %s, %.1f s over %.0f m"), R->Hole().Number, CustomFor(R->Hole().Number) ? TEXT("the course's own") : TEXT("automatic"), Duration, Along.Last() / 100.0);
	return true;
}

void FOTGRoundFlyover::Stop(bool bToBall)
{
	if (!bOn) return;
	bOn = false;
	AOTGRound* R = Round;
	if (bToBall && R->Phase == AOTGRound::EPhase::Ready && !R->Camera.bFreeView) R->Camera.AddressView(true);
}

bool FOTGRoundFlyover::Tick(float Dt)
{
	if (!bOn) return false;
	AOTGRound* R = Round;
	// (a shot, a replay, the free view: it's over)
	if (R->Phase != AOTGRound::EPhase::Ready || R->Camera.bFreeView || R->Replay.bOn) { Stop(false); return false; }
	T += Dt;
	if (T >= Duration + HoldS) { Stop(true); return false; }
	// (easing in and out: slow off the tee, slowing into the green)
	const double U = FMath::Clamp(T / FMath::Max(0.1, Duration), 0.0, 1.0);
	// Only a rendered game frame, before Slate draws the HUD. Never take over another screenshot
	// request or modify the installed course. Skipped flyovers can seed the cache on a later hole.
	const double CaptureAt = Duration * .65;
	if (T >= CaptureAt && T - Dt < CaptureAt && otg::menu::Modern() && !FScreenshotRequest::IsScreenshotRequested()
		&& !GIsHighResScreenshot && !GIsDumpingMovie && !R->Data->CourseId.IsEmpty())
	{
		const FString File = otg::menu::CoverFile(R->Data->CourseId);
		if (!FPaths::FileExists(File))
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
			FScreenshotRequest::RequestScreenshot(File, false, false);
		}
	}
	const double E = 0.5 - 0.5 * FMath::Cos(U * UE_DOUBLE_PI);
	FVector P, L;
	Sample(E, P, L);
	// (held at the end, drifting on toward the flag)
	if (T > Duration)
	{
		const double H = FMath::SmoothStep(0.0, 1.0, (T - Duration) / HoldS);
		P += (L - P).GetSafeNormal() * H * 400.0;
	}
	// (never under the ground, nor the water)
	const FVector C = R->Data->WorldToCourse(P);
	const double G = R->Course.HeightAt(C.X, C.Z);
	if (FMath::IsFinite(G)) P.Z = FMath::Max(P.Z, R->Data->CourseToWorld(FVector(C.X, G, C.Z)).Z + 250.0);
	if (const AOTGRuntimeCourse* RC = CourseOf(R->GetWorld())) P.Z = FMath::Max(P.Z, RC->WaterTopAt(P) + 150.0);
	R->Camera.CamPos = R->Camera.CamGoal = P;
	R->Camera.CamLookNow = R->Camera.CamLook = L;
	if (R->Camera.Cam) R->Camera.Cam->SetActorLocationAndRotation(P, (L - P).Rotation());
	return true;
}

// The hole's line - the tee, its aim points, the flag - and the camera along it: from 40 m behind the tee
// to just short of the green, 32 m over the highest ground near the line (coming down to 16 m in
// front of the green), smoothed so it turns gently round a dogleg; looking 90 m ahead along the line,
// at the flag over the last of it
void FOTGRoundFlyover::BuildAuto()
{
	AOTGRound* R = Round;
	const FOTGHole& H = R->Hole();
	const otg::V3 Tee = R->Ball, Pin = R->Pin();
	TArray<FVector2D> Line = { FVector2D(Tee.x, Tee.z) };
	const double TeeToPin = FVector2D::Distance(FVector2D(Tee.x, Tee.z), FVector2D(Pin.x, Pin.z));
	for (const FVector& A : H.Aims)
	{
		const FVector2D Q(A.X, A.Z);
		// (aim points well out from the tee and short of the green)
		if (FVector2D::Distance(Q, Line.Last()) > 25.0 && FVector2D::Distance(Q, FVector2D(Pin.x, Pin.z)) > 25.0 && FVector2D::Distance(Q, FVector2D(Tee.x, Tee.z)) < TeeToPin) Line.Add(Q);
	}
	Line.Add(FVector2D(Pin.x, Pin.z));
	TArray<double> Cum = { 0 };
	for (int32 i = 1; i < Line.Num(); i++) Cum.Add(Cum.Last() + FVector2D::Distance(Line[i - 1], Line[i]));
	const double D = Cum.Last();
	if (D < 5) return;
	// (a point on the line D metres along: before the start and past the end, straight on)
	auto At = [&](double S) {
		if (S <= 0) return Line[0] + (Line[1] - Line[0]).GetSafeNormal() * S;
		if (S >= D) return Line.Last() + (Line.Last() - Line[Line.Num() - 2]).GetSafeNormal() * (S - D);
		int32 i = 1;
		while (i < Line.Num() - 1 && Cum[i] < S) i++;
		const double F = (S - Cum[i - 1]) / FMath::Max(1e-6, Cum[i] - Cum[i - 1]);
		return FMath::Lerp(Line[i - 1], Line[i], F);
	};
	auto Ground = [&](const FVector2D& Q) { return R->OnGround(Q.X, Q.Y).y; };
	const double EndS = D > 140 ? D - 55 : D * 0.55;
	const double StartS = -40;
	const int32 N = FMath::Max(4, FMath::CeilToInt((EndS - StartS) / 15.0));
	TArray<FVector2D> Xz;
	TArray<double> Ht;
	for (int32 k = 0; k <= N; k++)
	{
		const double S = FMath::Lerp(StartS, EndS, double(k) / N);
		const FVector2D Q = At(S);
		// (the highest ground near here - along the line and either side)
		const FVector2D Dir = (At(S + 5) - At(S - 5)).GetSafeNormal();
		const FVector2D Side(-Dir.Y, Dir.X);
		double G = -1e9;
		for (const double A : { -20.0, 0.0, 20.0 }) for (const double B : { -15.0, 0.0, 15.0 }) G = FMath::Max(G, Ground(Q + Dir * A + Side * B));
		const double F = double(k) / N;
		Xz.Add(Q);
		Ht.Add(G + FMath::Lerp(AutoHeightM, EndHeightM, FMath::SmoothStep(0.6, 1.0, F)));
	}
	// (smoothed: the corners of a dogleg rounded, the height rising and falling gently - never lower than it was)
	for (int32 Pass = 0; Pass < 4; Pass++)
	{
		TArray<FVector2D> X2 = Xz;
		TArray<double> H2 = Ht;
		for (int32 k = 1; k < Xz.Num() - 1; k++)
		{
			X2[k] = (Xz[k - 1] + Xz[k] * 2 + Xz[k + 1]) / 4;
			H2[k] = FMath::Max(Ht[k], (Ht[k - 1] + Ht[k] * 2 + Ht[k + 1]) / 4);
		}
		Xz = X2;
		Ht = H2;
	}
	const FVector PinW = R->World(Pin);
	for (int32 k = 0; k < Xz.Num(); k++)
	{
		const double S = FMath::Lerp(StartS, EndS, double(k) / N);
		Pos.Add(R->World(otg::V3{ Xz[k].X, Ht[k], Xz[k].Y }));
		// (looking ahead along the hole; over the last part, at the flag)
		const double AheadS = FMath::Min(S + 90.0, D);
		const FVector2D Q = At(AheadS);
		const FVector Ahead = R->World(otg::V3{ Q.X, Ground(Q), Q.Y });
		LookAt.Add(FMath::Lerp(Ahead, PinW + FVector(0, 0, 150), FMath::SmoothStep(0.55, 0.95, double(k) / N)));
	}
	EndLook = PinW;
	Duration = FMath::Clamp(D / 55.0, 4.5, 9.5);
}

// The course's own: its views in order, in its seconds
void FOTGRoundFlyover::BuildCustom(const FOTGFlyPath& P)
{
	AOTGRound* R = Round;
	for (const FOTGFlyKey& K : P.Keys)
	{
		Pos.Add(R->Data->CourseToWorld(K.At));
		LookAt.Add(R->Data->CourseToWorld(K.Look));
	}
	if (Pos.Num() == 1) { Pos.Add(Pos[0]); LookAt.Add(LookAt[0]); }   // (one view: held there)
	EndLook = LookAt.Num() ? LookAt.Last() : FVector::ZeroVector;
	Duration = FMath::Clamp(P.Seconds, 1.0, 60.0);
}

// The curve through the points, made fine and even (so the camera moves at a steady speed along it)
void FOTGRoundFlyover::Finish()
{
	TArray<FVector> P, L;
	const int32 N = Pos.Num();
	for (int32 i = 0; i + 1 < N; i++)
	{
		const int32 Sub = 16;
		for (int32 s = 0; s < Sub; s++)
		{
			const double F = double(s) / Sub;
			P.Add(CatmullRom(Pos[FMath::Max(0, i - 1)], Pos[i], Pos[i + 1], Pos[FMath::Min(N - 1, i + 2)], F));
			L.Add(CatmullRom(LookAt[FMath::Max(0, i - 1)], LookAt[i], LookAt[i + 1], LookAt[FMath::Min(N - 1, i + 2)], F));
		}
	}
	P.Add(Pos.Last());
	L.Add(LookAt.Last());
	Pos = P;
	LookAt = L;
	Along.Reset();
	Along.Add(0);
	for (int32 i = 1; i < Pos.Num(); i++) Along.Add(Along.Last() + FVector::Dist(Pos[i - 1], Pos[i]));
}

void FOTGRoundFlyover::Sample(double U, FVector& OutPos, FVector& OutLook) const
{
	if (!Pos.Num()) return;
	const double Total = Along.Last();
	// (a path that doesn't move - one view held: through the looks by time instead)
	if (Total < 1.0)
	{
		const double F = U * (LookAt.Num() - 1);
		const int32 i = FMath::Clamp(FMath::FloorToInt(F), 0, LookAt.Num() - 2);
		OutPos = Pos[0];
		OutLook = FMath::Lerp(LookAt[i], LookAt[FMath::Min(i + 1, LookAt.Num() - 1)], F - i);
		return;
	}
	const double S = U * Total;
	int32 Lo = 0, Hi = Along.Num() - 1;
	while (Hi - Lo > 1) { const int32 M = (Lo + Hi) / 2; if (Along[M] <= S) Lo = M; else Hi = M; }
	const double F = (S - Along[Lo]) / FMath::Max(1e-6, Along[Hi] - Along[Lo]);
	OutPos = FMath::Lerp(Pos[Lo], Pos[Hi], F);
	OutLook = FMath::Lerp(LookAt[Lo], LookAt[Hi], F);
}

// ------------------------------------------------------------------ the course's own: flyover.json

FString FOTGRoundFlyover::FilePath(bool) const
{
	const UOTGCourseData* D = Round->Data;
	if (!D) return FString();
	// (an exported course: in its folder, with its other designer files - shared online with the course;
	// a course from a pack: in Saved)
	if (!D->ExportDir.IsEmpty()) return FPaths::Combine(D->ExportDir, TEXT("flyover.json"));
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Flyovers"), D->CourseId + TEXT(".json"));
}

const FOTGFlyPath* FOTGRoundFlyover::CustomFor(int32 HoleNumber) const
{
	const FOTGFlyPath* P = Custom.Find(HoleNumber);
	return P && P->Keys.Num() ? P : nullptr;
}

void FOTGRoundFlyover::Load()
{
	if (bLoaded) return;
	bLoaded = true;
	Custom.Reset();
	FString Text;
	const FString File = FilePath(false);
	if (File.IsEmpty() || !FFileHelper::LoadFileToString(Text, *File)) return;
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) { UE_LOG(LogOTGFlyover, Warning, TEXT("%s couldn't be read"), *File); return; }
	auto V = [](const TSharedPtr<FJsonObject>& O, const TCHAR* F) {
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(F, A) || A->Num() < 3) return FVector::ZeroVector;
		return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
	};
	const TArray<TSharedPtr<FJsonValue>>* Holes = nullptr;
	if (!J->TryGetArrayField(TEXT("holes"), Holes)) return;
	for (const TSharedPtr<FJsonValue>& HV : *Holes)
	{
		const TSharedPtr<FJsonObject> H = HV->AsObject();
		if (!H.IsValid()) continue;
		FOTGFlyPath P;
		H->TryGetNumberField(TEXT("seconds"), P.Seconds);
		const TArray<TSharedPtr<FJsonValue>>* Views = nullptr;
		if (H->TryGetArrayField(TEXT("views"), Views))
			for (const TSharedPtr<FJsonValue>& KV : *Views)
				if (const TSharedPtr<FJsonObject> K = KV->AsObject()) P.Keys.Add({ V(K, TEXT("at")), V(K, TEXT("look")) });
		if (P.Keys.Num()) Custom.Add(int32(H->GetNumberField(TEXT("hole"))), P);
	}
	UE_LOG(LogOTGFlyover, Display, TEXT("The course's own flyovers: %d hole(s), from %s"), Custom.Num(), *File);
}

bool FOTGRoundFlyover::Save(FString& Where) const
{
	Where = FilePath(true);
	if (Where.IsEmpty()) return false;
	TArray<TSharedPtr<FJsonValue>> Holes;
	TArray<int32> Nums;
	Custom.GetKeys(Nums);
	Nums.Sort();
	auto Arr = [](const FVector& P) {
		TArray<TSharedPtr<FJsonValue>> A;
		for (const double C : { P.X, P.Y, P.Z }) A.Add(MakeShared<FJsonValueNumber>(FMath::RoundToDouble(C * 100) / 100));
		return A;
	};
	for (const int32 N : Nums)
	{
		const FOTGFlyPath& P = Custom[N];
		if (!P.Keys.Num()) continue;
		TSharedRef<FJsonObject> H = MakeShared<FJsonObject>();
		H->SetNumberField(TEXT("hole"), N);
		H->SetNumberField(TEXT("seconds"), P.Seconds);
		TArray<TSharedPtr<FJsonValue>> Views;
		for (const FOTGFlyKey& K : P.Keys)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetArrayField(TEXT("at"), Arr(K.At));
			O->SetArrayField(TEXT("look"), Arr(K.Look));
			Views.Add(MakeShared<FJsonValueObject>(O));
		}
		H->SetArrayField(TEXT("views"), Views);
		Holes.Add(MakeShared<FJsonValueObject>(H));
	}
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetNumberField(TEXT("version"), 1);
	J->SetStringField(TEXT("about"), TEXT("Each hole's own flyover, made in the course designer: course metres (x, height, z)"));
	J->SetArrayField(TEXT("holes"), Holes);
	FString Text;
	FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Text));
	return FFileHelper::SaveStringToFile(Text, *Where, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

// ------------------------------------------------------------------ the designer's Flyover tab

void FOTGRoundFlyover::AddView()
{
	AOTGRound* R = Round;
	APlayerController* PC = R->GetWorld() ? R->GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager || !R->Data) return;
	Load();
	const FVector W = PC->PlayerCameraManager->GetCameraLocation();
	const FVector LookW = W + PC->PlayerCameraManager->GetCameraRotation().Vector() * 10000.0;   // (100 m along the view)
	FOTGFlyPath& P = Custom.FindOrAdd(R->Hole().Number);
	P.Keys.Add({ R->Data->WorldToCourse(W), R->Data->WorldToCourse(LookW) });
	bDirty = true;
	Note.Reset();
	RefreshDesigner();
}

TSharedRef<SWidget> FOTGRoundFlyover::DesignerPanel()
{
	SAssignNew(PanelBox, SBox).WidthOverride(520);
	RefreshDesigner();
	return PanelBox.ToSharedRef();
}

void FOTGRoundFlyover::RefreshDesigner()
{
	if (!PanelBox.IsValid()) return;
	AOTGRound* R = Round;
	if (!R->Data || !R->Data->Holes.IsValidIndex(R->HoleIndex)) return;
	Load();
	const int32 Num = R->Hole().Number;
	TWeakObjectPtr<AOTGRound> Self(R);
	// (each button reaches the round again: the panel can outlive it)
	auto Do = [Self](TFunction<void(AOTGRound&, FOTGRoundFlyover&)> F) { return [Self, F]() { if (Self.IsValid()) { F(*Self, Self->Flyovers()); Self->Flyovers().RefreshDesigner(); } }; };
	const FOTGFlyPath* Own = CustomFor(Num);
	TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
	auto Words = [&](const FString& S, int32 Size, const FLinearColor& C, const char* W = "Regular") {
		B->AddSlot().AutoHeight().Padding(0, 2, 0, 4)[SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, W)).ColorAndOpacity(C).WrapTextAt(480)];
	};
	Words(FString::Printf(TEXT("Hole %d's flyover"), Num), 18, Ink, "Bold");
	Words(Own ? FString::Printf(TEXT("This hole has its own: %d view%s, %.0f seconds."), Own->Keys.Num(), Own->Keys.Num() == 1 ? TEXT("") : TEXT("s"), Own->Seconds)
		: FString(TEXT("This hole flies the automatic flyover: from behind the tee down the hole to the green.")), 13, Own ? Gold : Soft);
	Words(TEXT("To make its own: press F for the free view, fly to where the camera should be (W A S D, Q / E, hold the right mouse button to look), then Add this view. Add as many as you like - the camera flies through them in order, then cuts to the ball. Menu > Go to hole sets up another hole."), 12, Soft);
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		Line->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Add this view"), Do([](AOTGRound&, FOTGRoundFlyover& F) { F.AddView(); }), 14, true)];
		Line->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Free view (F)"), Do([](AOTGRound& R, FOTGRoundFlyover&) { R.ToggleFreeView(); }), 14, R->Camera.bFreeView)];
		B->AddSlot().AutoHeight().Padding(0, 4)[Line];
	}
	if (Own)
	{
		for (int32 i = 0; i < Own->Keys.Num(); i++)
		{
			const FOTGFlyKey K = Own->Keys[i];
			const double Up = K.At.Y - R->OnGround(K.At.X, K.At.Z).y;
			TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
			Line->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("View %d  ·  %s up"), i + 1, *R->Len(Up)), 13, Ink)];
			Line->AddSlot().AutoWidth().Padding(3, 0)[Button(TEXT("See it"), Do([K](AOTGRound& Rd, FOTGRoundFlyover&) {
				if (!Rd.Camera.bFreeView) Rd.Camera.ToggleFreeView();
				Rd.Camera.FreePos = Rd.Data->CourseToWorld(K.At);
				Rd.Camera.FreeRot = (Rd.Data->CourseToWorld(K.Look) - Rd.Camera.FreePos).Rotation();
				Rd.Camera.FreeRot.Roll = 0;
				Rd.Camera.FreeFly(0.f, FVector::ZeroVector, FVector2D::ZeroVector, false);
			}), 12)];
			Line->AddSlot().AutoWidth().Padding(3, 0)[Button(TEXT("Here instead"), Do([Num, i](AOTGRound& Rd, FOTGRoundFlyover& F) {
				APlayerController* PC = Rd.GetWorld()->GetFirstPlayerController();
				if (!PC || !PC->PlayerCameraManager || !F.Custom.Contains(Num) || !F.Custom[Num].Keys.IsValidIndex(i)) return;
				const FVector W = PC->PlayerCameraManager->GetCameraLocation();
				F.Custom[Num].Keys[i] = { Rd.Data->WorldToCourse(W), Rd.Data->WorldToCourse(W + PC->PlayerCameraManager->GetCameraRotation().Vector() * 10000.0) };
				F.bDirty = true;
			}), 12)];
			Line->AddSlot().AutoWidth().Padding(3, 0)[Button(TEXT("Earlier"), Do([Num, i](AOTGRound&, FOTGRoundFlyover& F) {
				if (i > 0 && F.Custom.Contains(Num)) { F.Custom[Num].Keys.Swap(i, i - 1); F.bDirty = true; }
			}), 12)];
			Line->AddSlot().AutoWidth().Padding(3, 0)[Button(TEXT("Take out"), Do([Num, i](AOTGRound&, FOTGRoundFlyover& F) {
				if (F.Custom.Contains(Num) && F.Custom[Num].Keys.IsValidIndex(i)) { F.Custom[Num].Keys.RemoveAt(i); F.bDirty = true; }
			}), 12)];
			B->AddSlot().AutoHeight().Padding(0, 2)[Line];
		}
		const TArray<FString> Secs = { TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"), TEXT("7"), TEXT("8"), TEXT("10"), TEXT("12"), TEXT("15"), TEXT("20"), TEXT("30") };
		FString Cur = FString::FromInt(FMath::RoundToInt(Own->Seconds));
		B->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("How long"), 13, Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(150)
				[
					Dropdown(Secs, Secs.Contains(Cur) ? Cur : FString(TEXT("8")), [](const FString& V) { return V + TEXT(" seconds"); },
						[Self, Num](const FString& V) {
							if (!Self.IsValid()) return;
							FOTGRoundFlyover& F = Self->Flyovers();
							if (F.Custom.Contains(Num)) { F.Custom[Num].Seconds = FCString::Atod(*V); F.bDirty = true; }
							F.RefreshDesigner();
						}, 13)
				]
			]
		];
	}
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		Line->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Play it"), Do([](AOTGRound& Rd, FOTGRoundFlyover&) {
			if (Rd.Camera.bFreeView) Rd.Camera.ToggleFreeView();
			Rd.WatchFlyover();
		}), 14)];
		if (Own) Line->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Back to the automatic one"), Do([Num](AOTGRound&, FOTGRoundFlyover& F) { F.Custom.Remove(Num); F.bDirty = true; }), 14)];
		TSharedRef<SButton> SaveB = Button(TEXT("Save"), Do([](AOTGRound&, FOTGRoundFlyover& F) {
			FString Where;
			if (F.Save(Where)) { F.bDirty = false; F.Note = TEXT("Saved: ") + Where; UE_LOG(LogOTGFlyover, Display, TEXT("Flyovers saved to %s"), *Where); }
			else F.Note = TEXT("Couldn't save to ") + Where;
		}), 14, bDirty);
		Line->AddSlot().AutoWidth()[SaveB];
		B->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[Line];
	}
	if (bDirty) Words(TEXT("Not saved yet: it plays in this round as it is, and is kept for the course once you Save."), 12, Gold);
	else if (!Note.IsEmpty()) Words(Note, 12, Soft);
	PanelBox->SetContent(Box(B, FMargin(14, 10), Solid));
}
