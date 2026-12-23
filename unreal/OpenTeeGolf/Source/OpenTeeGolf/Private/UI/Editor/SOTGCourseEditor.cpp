// See SOTGCourseEditor.h: opening a course, its pictures and extras, and saving.

#include "UI/Editor/SOTGCourseEditor.h"

#include "UI/OTGUi.h"
#include "Course/OTGTextures.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "World/OTGTreeDesign.h"
#include "Course/OTGQuickUpdate.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

using namespace otg::ui;

#include "UI/Editor/SOTGEditorShared.h"

UOTGHelperSubsystem* SOTGCourseEditor::Helper() const { UGameInstance* G = GI(); return G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr; }

void SOTGCourseEditor::Construct(const FArguments& Args, const FString& CourseId)
{
	Id = CourseId;
	bReviewFirst = Args._ReviewFirst;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SAssignNew(Top, SBox)]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 12, 0)[SAssignNew(Canvas, SOTGEditCanvas, this)]
				+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(Side, SBox).WidthOverride(440)]
			]
		]
		// (a popup over it all: what's changed, before a save or on closing)
		+ SOverlay::Slot()[SAssignNew(DialogHost, SBox).Visibility(EVisibility::Collapsed)]
	];
	Status = TEXT("Loading the course…");
	Rebuild();
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SOTGCourseEditor::Pulse));
	UOTGHelperSubsystem* H = Helper();
	if (!H) { Status = TEXT("No course helper"); Rebuild(); return; }
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->LoadSource(Id, [Weak](TSharedPtr<FJsonObject> Course, TSharedPtr<FJsonObject> Real, const FString& Error) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		FString Why = Error;
		if (Why.IsEmpty() && !Self->Src.Load(Self->Id, Course, Real, &Why)) {}
		if (!Why.IsEmpty()) { Self->Status = TEXT("Couldn't open the course: ") + Why; Self->Rebuild(); return; }
		Self->Loaded();
	});
}

FString SOTGCourseEditor::FullNeedsFile() const
{
	const UGameInstance* G = GI();
	const UOTGCourseSubsystem* C = G ? G->GetSubsystem<UOTGCourseSubsystem>() : nullptr;
	return C ? FPaths::Combine(C->CoursesFolder(), Id, TEXT("needs_full.txt")) : FString();
}

void SOTGCourseEditor::SetFullNeeds(const TArray<FString>& Needs)
{
	FullNeeds = Needs;
	const FString F = FullNeedsFile();
	if (F.IsEmpty() || !FPaths::DirectoryExists(FPaths::GetPath(F))) return;
	if (Needs.Num()) FFileHelper::SaveStringArrayToFile(Needs, *F);
	else IFileManager::Get().Delete(*F, false, false, true);
}

void SOTGCourseEditor::LoadFullNeeds()
{
	FullNeeds.Reset();
	const FString F = FullNeedsFile();
	if (F.IsEmpty()) return;
	const FString Play = FPaths::Combine(FPaths::GetPath(F), TEXT("play.json"));
	// (not in the game yet: the full export, the first time)
	if (!FPaths::FileExists(Play)) { FullNeeds.Add(TEXT("putting the course in the game the first time")); return; }
	TArray<FString> L;
	if (!FFileHelper::LoadFileToStringArray(L, *F)) return;
	// (a full export since - from here, or the menu - has them all)
	if (IFileManager::Get().GetTimeStamp(*Play) > IFileManager::Get().GetTimeStamp(*F)) { IFileManager::Get().Delete(*F, false, false, true); return; }
	for (const FString& S : L) if (!S.TrimStartAndEnd().IsEmpty()) FullNeeds.AddUnique(S.TrimStartAndEnd());
}

FString SOTGCourseEditor::FullSecondsFile() const
{
	const FString F = FullNeedsFile();
	return F.IsEmpty() ? F : FPaths::Combine(FPaths::GetPath(F), TEXT("full_seconds.txt"));
}

TArray<FString> SOTGCourseEditor::PlanFull() const
{
	TArray<FString> Needs = FullNeeds;
	for (const FString& N : otg::FullNeedsFor(Applied, Src)) Needs.AddUnique(N);
	return Needs;
}

FString SOTGCourseEditor::FullTime() const
{
	FString Text;
	const FString F = FullSecondsFile();
	if (!F.IsEmpty() && FFileHelper::LoadFileToString(Text, *F))
	{
		const int32 S = FCString::Atoi(*Text);
		if (S > 30) return FString::Printf(TEXT("about %d minute%s, as last time"), FMath::Max(1, FMath::RoundToInt(S / 60.0)), FMath::RoundToInt(S / 60.0) > 1 ? TEXT("s") : TEXT(""));
	}
	return TEXT("about 5 to 15 minutes");
}

void SOTGCourseEditor::QueueFull(const TArray<FString>& Why)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || bExporting) return;
	H->Export(Id);
	bExporting = true;
	Applied = Src;
	Status = FString::Printf(TEXT("Rebuilding the course for the game in the background%s: %s. Keep editing or play meanwhile."),
		Why.Num() ? *(TEXT(" (") + FString::Join(Why, TEXT(", ")) + TEXT(")")) : TEXT(""), *FullTime());
	Changed();
}

void SOTGCourseEditor::Loaded()
{
	bLoaded = true;
	Applied = Src;
	Saved = Src;
	LoadFullNeeds();
	Status = Src.CourseJson.IsValid() && Src.CourseJson->HasField(TEXT("GolfSimBuilder")) && Src.CourseJson->GetObjectField(TEXT("GolfSimBuilder"))->HasTypedField<EJson::Boolean>(TEXT("needsReview"))
		&& Src.CourseJson->GetObjectField(TEXT("GolfSimBuilder"))->GetBoolField(TEXT("needsReview")) ? FString(TEXT("Some parts were guessed: check the tees, pins and par on each hole.")) : FString();
	// (shapes the builder traced from the aerial photo or generated, still to look over: said, and the
	// Shapes tab opened on their list)
	if (const int32 NR = ReviewCount(false))
	{
		Status = FString::Printf(TEXT("%d shape%s the map left out %s traced from the aerial photo or generated: look them over on the Shapes tab (Shapes to review)."), NR, NR == 1 ? TEXT("") : TEXT("s"), NR == 1 ? TEXT("was") : TEXT("were"))
			+ (Status.IsEmpty() ? FString() : TEXT(" ") + Status);
		Tab = 1;
	}
	MakeShade();
	LoadExtras();
	// (the course as it is kept as a version, if none has it: what the designers did in a round since)
	if (UOTGHelperSubsystem* H = Helper()) H->Request(TEXT("POST"), FString::Printf(TEXT("/api/courses/%s/history/check"), *Id), TEXT("{}"), [](int32, TSharedPtr<FJsonValue>, const FString&) {});
	FitHole();
	// (opened from Start the round: the first of them shown - the least sure, as the list has them)
	if (bReviewFirst && ReviewCount(false))
	{
		int32 First = INDEX_NONE;
		auto Key = [this](int32 i) { const FOTGSourceShape& S = Src.Shapes[i]; const double C = S.Source() == TEXT("gen") ? -1.0 : S.Conf; return FVector(C < 0.5 ? 0 : 1, S.ForHole, C); };
		for (int32 i = 0; i < Src.Shapes.Num(); i++)
			if (Src.Shapes[i].ToReview() && (First == INDEX_NONE || [&]() { const FVector A = Key(i), B = Key(First); return A.X != B.X ? A.X < B.X : A.Y != B.Y ? A.Y < B.Y : A.Z < B.Z; }())) First = i;
		ShowShape(First);
		const int32 NR = ReviewCount(false);
		Status = FString::Printf(TEXT("Before you play: look over the %d shape%s on the Shapes tab - Keep, reshape or Delete each - then save."), NR, NR == 1 ? TEXT("") : TEXT("s"));
	}
	Changed();
}

void SOTGCourseEditor::MakeShade()
{
	// the ground's shading (editor.js makeHillshade), for courses without their photo in the game
	const FBox2D B = Src.GridBounds();
	if (!B.bIsValid || !Src.HasHeights()) return;
	const int32 W = 512, H = FMath::Clamp(int32(512 * B.GetSize().Y / FMath::Max(1.0, B.GetSize().X)), 64, 1024);
	const double Dx = B.GetSize().X / W, Dz = B.GetSize().Y / H;
	TArray<FColor> Px;
	Px.SetNumUninitialized(W * H);
	for (int32 j = 0; j < H; j++)
		for (int32 i = 0; i < W; i++)
		{
			const double X = B.Min.X + (i + 0.5) * Dx, Z = B.Max.Y - (j + 0.5) * Dz;
			const double Gx = (Src.HeightAt(X + Dx, Z) - Src.HeightAt(X - Dx, Z)) / (2 * Dx), Gz = (Src.HeightAt(X, Z + Dz) - Src.HeightAt(X, Z - Dz)) / (2 * Dz);
			const FVector N = FVector(-Gx * 3, -Gz * 3, 1).GetSafeNormal();
			const double L = FMath::Clamp(FVector::DotProduct(N, FVector(-0.5, 0.5, 0.7).GetSafeNormal()), 0.0, 1.0);
			const uint8 V = uint8(FMath::Clamp(40 + 150 * L, 0.0, 255.0));
			Px[j * W + i] = FColor(uint8(V * 0.75), V, uint8(V * 0.7), 255);
		}
	UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
	if (!T) return;
	void* Data = T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
	T->GetPlatformData()->Mips[0].BulkData.Unlock();
	T->UpdateResource();
	Shade.Reset(T);
	ShadeBrush = MakeShared<FSlateBrush>();
	ShadeBrush->SetResourceObject(T);
	ShadeBrush->ImageSize = FVector2D(W, H);
	ShadeX0 = B.Min.X; ShadeZ1 = B.Max.Y; ShadeW = B.GetSize().X; ShadeH = B.GetSize().Y;
}

// What the game has planted on the course, and what its designers did to it (in the course's game
// folder): taken out trees crossed, added ones there too. Read again when a version is put back
void SOTGCourseEditor::LoadDesigns()
{
	UGameInstance* G = GI();
	UOTGCourseSubsystem* C = G ? G->GetSubsystem<UOTGCourseSubsystem>() : nullptr;
	if (!C || GameDir.IsEmpty()) return;
	const FString Dir = GameDir;
	Found.Reset();
	Design = FOTGTreeDesign::Load(Dir);
	Biomes = FOTGCourseBiomes::Load(Dir);
	Struct = StructSaved = FOTGStructures::Load(Dir);
	if (UOTGCourseData* D = C->LoadCourse(Id))
	{
		LevelX0 = D->HeightX0; LevelZ1 = D->HeightZ1; bLevelKnown = D->HeightSamples > 0;
		for (const FOTGTreeShape& T : D->Trees)
		{
			FFound F;
			F.P = FVector2D(T.X, T.Z);
			F.R = T.bCone ? T.C : T.B;
			F.Kind = T.Kind;
			const FOTGTreeEdit* E = Design.TreeEditAt(T.X, T.Z);
			if (E && !E->Kind.IsEmpty()) F.Kind = E->Kind;
			F.Design = E && E->bRemoved ? 1 : Design.Copies(T.Kind, T.X, T.Z) == 0 ? 2 : 0;
			Found.Add(F);
		}
		for (const FOTGTreeEdit& E : Design.Trees)
		{
			if (!E.bAdded || E.bRemoved) continue;
			const FOTGTreeShape S = UOTGCourseData::AddedShape(E);
			FFound F;
			F.P = FVector2D(E.X, E.Z);
			F.R = S.bCone ? S.C : S.B;
			F.Kind = E.Kind;
			F.Design = 3;
			Found.Add(F);
		}
	}
}

void SOTGCourseEditor::LoadExtras()
{
	// the course as the game has it (exported): its aerial photo, and the trees it plants
	UGameInstance* G = GI();
	UOTGCourseSubsystem* C = G ? G->GetSubsystem<UOTGCourseSubsystem>() : nullptr;
	if (C)
	{
		const FString Dir = FPaths::Combine(C->CoursesFolder(), Id);
		FString Text;
		TSharedPtr<FJsonObject> J;
		if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(Dir, TEXT("course.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid())
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			if (J->TryGetObjectField(TEXT("courseOrigin"), O) && J->TryGetNumberField(TEXT("sizeMetres"), PhotoSizeM))
			{
				PhotoX0 = (*O)->GetNumberField(TEXT("x")); PhotoZ1 = (*O)->GetNumberField(TEXT("z"));
				GameDir = Dir;
				ReloadPhoto();
			}
		}
		GameDir = Dir;
		LoadDesigns();
	}
	// the tall grass the game found in the aerial photo ({ minX, maxZ, res, w, h, runs: [start, length, ...] }), amber
	if (UOTGHelperSubsystem* H = Helper())
	{
		TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
		H->Get(FString::Printf(TEXT("/api/courses/%s/heather"), *Id), [Weak](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			const TSharedPtr<FJsonObject> O = J.IsValid() ? J->AsObject() : nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Runs = nullptr;
			if (!Self.IsValid() || Code != 200 || !O.IsValid() || !O->TryGetArrayField(TEXT("runs"), Runs)) return;
			const int32 W = O->GetIntegerField(TEXT("w")), Hh = O->GetIntegerField(TEXT("h"));
			const double Res = O->GetNumberField(TEXT("res"));
			if (W <= 0 || Hh <= 0 || int64(W) * Hh > 16 * 1024 * 1024) return;
			TArray<FColor> Px;
			Px.Init(FColor(0, 0, 0, 0), W * Hh);
			Self->HeatherPx.Init(0, W * Hh);
			for (int32 k = 0; k + 1 < Runs->Num(); k += 2)
			{
				const int32 A = int32((*Runs)[k]->AsNumber()), L = int32((*Runs)[k + 1]->AsNumber());
				for (int32 q = A; q < A + L && q < Px.Num(); q++) if (q >= 0) { Px[q] = FColor(240, 160, 40, 95); Self->HeatherPx[q] = 1; }   // (amber)
			}
			Self->HeatherPxW = W; Self->HeatherPxH = Hh; Self->HeatherRes = Res;
			UTexture2D* T = UTexture2D::CreateTransient(W, Hh, PF_B8G8R8A8);
			if (!T) return;
			void* Data = T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
			T->GetPlatformData()->Mips[0].BulkData.Unlock();
			T->Filter = TF_Nearest;
			T->UpdateResource();
			Self->Heather.Reset(T);
			Self->HeatherBrush = MakeShared<FSlateBrush>();
			Self->HeatherBrush->SetResourceObject(T);
			Self->HeatherBrush->ImageSize = FVector2D(W, Hh);
			Self->HeatherX0 = O->GetNumberField(TEXT("minX")); Self->HeatherZ1 = O->GetNumberField(TEXT("maxZ"));
			Self->HeatherW = W * Res; Self->HeatherH = Hh * Res;
			Self->Changed();
		});
	}
	// the cart paths and car parks: the map's (paths.json, parking.json), when the course has none of its
	// own yet - as if they'd come with it: in what's saved, what's in the game and every undo step alike
	for (const TCHAR* Kind : { TEXT("cartpath"), TEXT("parking") })
	{
		const bool bPath = FCString::Strcmp(Kind, TEXT("cartpath")) == 0;
		if (bPath ? Src.bPathsKnown : Src.bParkingKnown) continue;
		UOTGHelperSubsystem* H = Helper();
		if (!H) break;
		TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
		const FString K = Kind;
		H->Get(FString::Printf(TEXT("/api/courses/%s/%s"), *Id, bPath ? TEXT("paths") : TEXT("parking")), [Weak, K](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid() || Code != 200 || !J.IsValid()) return;
			const int32 Was = Self->Src.Shapes.Num();
			if (!Self->Src.AddMapped(K, J)) return;
			TArray<FOTGSourceShape> New(Self->Src.Shapes.GetData() + Was, Self->Src.Shapes.Num() - Was);
			for (FOTGCourseSource* O : { &Self->Saved, &Self->Applied }) { O->Shapes.Append(New); (K == TEXT("cartpath") ? O->bPathsKnown : O->bParkingKnown) = true; }
			for (FSnap& Sn : Self->UndoStack) Sn.Shapes.Append(New);
			UE_LOG(LogTemp, Display, TEXT("Course editor: %d %s from the map"), New.Num(), *K);
			Self->Changed();
		});
	}
	// the buildings round the course
	if (UOTGHelperSubsystem* H = Helper())
	{
		TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
		H->Get(FString::Printf(TEXT("/api/courses/%s/buildings"), *Id), [Weak](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (!Self.IsValid() || Code != 200 || !J.IsValid() || !J->TryGetArray(L)) return;
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
				if (!O.IsValid() || !O->TryGetArrayField(TEXT("pts"), P) || P->Num() < 4) continue;
				FBuilding B;
				for (const TSharedPtr<FJsonValue>& Q : *P) { const TArray<TSharedPtr<FJsonValue>>& A = Q->AsArray(); if (A.Num() >= 2) B.Pts.Add(FVector2D(A[0]->AsNumber(), A[1]->AsNumber())); }
				O->TryGetStringField(TEXT("name"), B.Name);
				O->TryGetStringField(TEXT("kind"), B.Kind);
				O->TryGetStringField(TEXT("use"), B.Use);
				// (its key: its centre to the metre, as buildingtypes.js buildingKey)
				const FVector2D Ct = Centroid(B.Pts);
				B.Key = FString::Printf(TEXT("%d,%d"), FMath::FloorToInt32(Ct.X + 0.5), FMath::FloorToInt32(Ct.Y + 0.5));
				B.Area = PolyArea(B.Pts);
				Self->Buildings.Add(B);
			}
			Self->Changed();
		});
		// and the public roads
		H->Get(FString::Printf(TEXT("/api/courses/%s/roads"), *Id), [Weak](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			const TSharedPtr<FJsonObject>* O = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (!Self.IsValid() || Code != 200 || !J.IsValid() || !J->TryGetObject(O) || !(*O)->TryGetArrayField(TEXT("roads"), L)) return;
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject> Ro = V->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
				if (!Ro.IsValid() || !Ro->TryGetArrayField(TEXT("pts"), P)) continue;
				FRoad R;
				for (const TSharedPtr<FJsonValue>& Q : *P) { const TArray<TSharedPtr<FJsonValue>>& A = Q->AsArray(); if (A.Num() >= 2) R.Pts.Add(FVector2D(A[0]->AsNumber(), A[1]->AsNumber())); }
				if (R.Pts.Num() < 2) continue;
				Ro->TryGetStringField(TEXT("kind"), R.Kind);
				Ro->TryGetNumberField(TEXT("width"), R.Width);
				auto At = [](const FVector2D& Q) { return FString::Printf(TEXT("%d,%d"), FMath::FloorToInt32(Q.X + 0.5), FMath::FloorToInt32(Q.Y + 0.5)); };
				R.Key = At(R.Pts[0]) + TEXT(";") + At(R.Pts[R.Pts.Num() / 2]) + TEXT(";") + At(R.Pts.Last());
				Self->Roads.Add(R);
			}
			Self->Changed();
		});
	}
}

// ------------------------------------------------------------------ saving

void SOTGCourseEditor::Save(int32 Then, bool bAssistChecked)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || !bLoaded) return;
	// (the player's AI assistant changes the saved course: asked afresh what it has done, and not
	// saved over what it did after the course was read here)
	if (!bAssistChecked)
	{
		TWeakPtr<SOTGCourseEditor> WeakEd = SharedThis(this);
		AssistRefresh([WeakEd, Then]() {
			TSharedPtr<SOTGCourseEditor> Self = WeakEd.Pin();
			if (!Self.IsValid()) return;
			if (!Self->AssistStale()) { Self->Save(Then, true); return; }
			Self->Status = TEXT("Not saved: your AI assistant changed this course after you opened it here. Load it again on the AI assistant tab first.");
			Self->Tab = AssistTab;
			Self->Changed();
		});
		return;
	}
	if (!Src.Holes.Num()) { Status = TEXT("A course needs at least one hole"); Changed(); return; }
	// (the player's buildings, fences, roads and tracks first: the version kept with the save has them)
	if (!SaveStructures()) { Status = TEXT("Couldn't save your buildings, fences, roads and tracks: is the disk full?"); Changed(); return; }
	Status = TEXT("Saving…");
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	TSharedRef<FOTGCourseSource> Sent = MakeShared<FOTGCourseSource>(Src);
	H->SaveSource(Id, Src.SaveBody(), [Weak, Then, Sent](int32 Code, TSharedPtr<FJsonValue> J, const FString& Body) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		if (Code != 200) { Self->Status = FString::Printf(TEXT("Save failed (%d): %s"), Code, *Body.Left(200)); Self->Changed(); return; }
		Self->Saved = *Sent;
		Self->bHistKnown = false;
		Self->bDirty = Self->ChangeList().Num() > 0;   // (changed again while it saved)
		Self->PutRocksInGame();
		Self->Status = FString::Printf(TEXT("Saved %s"), *FDateTime::Now().ToString(TEXT("%H:%M:%S")));
		// (every save goes in the game at once - only the parts it changed, OTGQuickUpdate - so the next
		// round on the course has it, and the full export after it for what that can't do; closing waits
		// for the quick update, the full export carrying on without the editor)
		if (Then == 2) Self->QueueFull(Self->PlanFull());
		else Self->Quick(Then == 3);
		Self->Changed();
	});
}

void SOTGCourseEditor::ReloadPhoto()
{
	// (the game's photo.jpg, and how far it's already moved onto the map - by a quick update or the export)
	if (GameDir.IsEmpty()) return;
	PhotoApplied = FVector2D::ZeroVector;
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(GameDir, TEXT("photo_shift.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid())
		PhotoApplied = FVector2D(J->GetNumberField(TEXT("x")), J->GetNumberField(TEXT("z")));
	PhotoPx.Reset();
	TraceBrush.Reset(); TracePhoto.Reset();   // (the tracing view made again from the new photo, when next shown)
	if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(GameDir, TEXT("photo.jpg")), otg::ETexKind::Photo, 4096, GetTransientPackage()))
	{
		Photo.Reset(T);
		PhotoBrush = MakeShared<FSlateBrush>();
		PhotoBrush->SetResourceObject(T);
		PhotoBrush->ImageSize = FVector2D(1024, 1024);
		if (bTraceView) SetTraceView(true);
	}
}

void SOTGCourseEditor::Quick(bool bThenClose)
{
	UGameInstance* G = GI();
	UOTGCourseSubsystem* C = G ? G->GetSubsystem<UOTGCourseSubsystem>() : nullptr;
	auto Close = [this, bThenClose]() { if (bThenClose && OnClose) OnClose(bExported); };
	if (!C || bQuicking) { Close(); return; }
	const FString Dir = FPaths::Combine(C->CoursesFolder(), Id);
	// (not in the game yet: the full export, the first time - no quick update without it)
	if (!FPaths::FileExists(FPaths::Combine(Dir, TEXT("play.json")))) { LoadFullNeeds(); QueueFull(FullNeeds); Changed(); Close(); return; }
	bQuicking = true;
	QuickFrac = 0.f;
	QuickStep.Reset();
	QuickStart = FPlatformTime::Seconds();
	Status = TEXT("Saved. Updating the game…");
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	const FOTGCourseSource Before = Applied, After = Src;
	Async(EAsyncExecution::Thread, [Weak, Dir, Before, After, bThenClose]() {
		// (each step to the top bar's progress bar, on the game thread)
		const otg::FQuickResult R = otg::QuickUpdate(Dir, Before, After, [Weak](float F, const FString& What) {
			AsyncTask(ENamedThreads::GameThread, [Weak, F, What]() {
				if (TSharedPtr<SOTGCourseEditor> Self = Weak.Pin()) if (Self->bQuicking) { Self->QuickFrac = FMath::Max(Self->QuickFrac, F); Self->QuickStep = What; }
			});
		});
		AsyncTask(ENamedThreads::GameThread, [Weak, R, After, bThenClose]() {
			// (the game reads the course afresh next time it's played - even if the editor's gone)
			if (R.bOk) if (UGameInstance* G2 = GI()) if (UOTGCourseSubsystem* C2 = G2->GetSubsystem<UOTGCourseSubsystem>()) C2->LastExport = nullptr;
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->bQuicking = false;
			if (R.bOk)
			{
				Self->Applied = After;
				if (!(After.PhotoShift - Self->PhotoApplied).IsNearlyZero(0.005)) Self->ReloadPhoto();   // (its photo moved in the game's folder too)
				// (what this save couldn't do, with what earlier ones couldn't: the full export does them all)
				TArray<FString> Needs = Self->FullNeeds;
				for (const FString& N : R.NeedsFull) Needs.AddUnique(N);
				Self->SetFullNeeds(Needs);
				Self->bExported = true;
				// (and the rest: the full export, in the background, by itself)
				if (!Needs.Num()) Self->AssistInGame();
				if (Needs.Num()) Self->QueueFull(Needs);
				else Self->Status = FString::Printf(TEXT("In the game (%.1f s)."), R.Seconds);
				if (Needs.Num()) Self->Status = FString::Printf(TEXT("Most of it in the game (%.1f s). Rebuilding the course for %s in the background: %s."),
					R.Seconds, *FString::Join(Needs, TEXT(", ")), *Self->FullTime());
			}
			else Self->Status = TEXT("Saved, but the game couldn't be updated: ") + R.Message;
			Self->Changed();
			if (bThenClose && Self->OnClose) Self->OnClose(Self->bExported);
		});
	});
}

EActiveTimerReturnType SOTGCourseEditor::Pulse(double Time, float Dt)
{
	if (bExporting)
		if (UOTGHelperSubsystem* H = Helper())
		{
			const FOTGHelperJob* Jp = H->FindJob(Id);
			const FOTGHelperJob& J = Jp ? *Jp : H->GetJob();
			const FString Now = FString::Printf(TEXT("%s %.0f %s"), *J.State, J.Frac * 100, *J.Message);
			if (Now != JobShown)
			{
				JobShown = Now;
				if (J.Kind == TEXT("export") && J.CourseId == Id)
				{
					ExportFrac = J.IsRunning() ? FMath::Clamp(J.Frac, 0.f, 1.f) : J.IsWaiting() ? 0.f : -1.f;
					if (J.IsWaiting()) Status = TEXT("Queued to be put in the game: ") + J.Message;
					else if (J.IsRunning()) Status = FString::Printf(TEXT("Putting it in the game: %d%%  %s"), FMath::RoundToInt(J.Frac * 100), *J.Message);
					else
					{
						bExporting = false; bExported = J.State == TEXT("done");
						if (bExported)
						{
							ReloadPhoto(); SetFullNeeds({}); AssistInGame();
							// (how long it took, for the next save's estimate)
							const int32 Took = J.Seconds > 0 ? J.Seconds : J.EndedAt > J.StartedAt && J.StartedAt > 0 ? FMath::RoundToInt(J.EndedAt - J.StartedAt) : 0;
							if (Took > 30 && !FullSecondsFile().IsEmpty()) FFileHelper::SaveStringToFile(FString::FromInt(Took), *FullSecondsFile());
						}
						Status = bExported ? FString(TEXT("All of it in the game: play it from the menu")) : TEXT("Rebuilding the course for the game didn't work: ") + J.Message + TEXT(". Save tries again.");
					}
					if (Top.IsValid()) Top->SetContent(TopBar());
				}
			}
		}
	AssistPulse();
	if (bLoaded && Tab == HistoryTab && !bHistKnown && !bHistBusy && !bQuicking) HistRefresh();
	if (PanelKey != PanelBuilt) Rebuild();
	// (the test)
	FString T;
	if (bLoaded && FParse::Value(FCommandLine::Get(), TEXT("editortest="), T) && T == Id && FParse::Param(FCommandLine::Get(), TEXT("editortesthistory")))
	{
		if (HistTestAt == 0) HistTestAt = FPlatformTime::Seconds() + 5;
		HistTestStep();
		return EActiveTimerReturnType::Continue;
	}
	if (bLoaded && FParse::Value(FCommandLine::Get(), TEXT("editortest="), T) && T == Id && FCString::Strifind(FCommandLine::Get(), TEXT("-editortestlasso=")))
	{
		if (FindTestAt == 0) FindTestAt = FPlatformTime::Seconds() + 4;
		LassoTestStep();
		return EActiveTimerReturnType::Continue;
	}
	if (bLoaded && FParse::Value(FCommandLine::Get(), TEXT("editortest="), T) && T == Id && FCString::Strifind(FCommandLine::Get(), TEXT("-editortestfind=")))
	{
		if (FindTestAt == 0) FindTestAt = FPlatformTime::Seconds() + 4;
		FindTestStep();
		return EActiveTimerReturnType::Continue;
	}
	if (bLoaded && FParse::Value(FCommandLine::Get(), TEXT("editortest="), T) && T == Id
		&& (FParse::Param(FCommandLine::Get(), TEXT("editortestalign")) || FParse::Param(FCommandLine::Get(), TEXT("editortestrestore")) || FCString::Strifind(FCommandLine::Get(), TEXT("-editortestalign=")) || FCString::Strifind(FCommandLine::Get(), TEXT("-editortestrestore="))))
	{
		AlignTestStep();
		return EActiveTimerReturnType::Continue;
	}
	if (TestStep == 0 && bLoaded && FParse::Value(FCommandLine::Get(), TEXT("editortest="), T) && T == Id) { TestStep = 1; TestAt = FPlatformTime::Seconds() + 4; }
	if (TestStep > 0 && TestStep < 9 && FPlatformTime::Seconds() >= TestAt)
	{
		auto Shot = [](const TCHAR* N) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
		int32 WantTab = -1;
		if (TestStep == 1 && FParse::Value(FCommandLine::Get(), TEXT("editortesttab="), WantTab) && Tab != WantTab) { Tab = WantTab; Changed(); TestAt = FPlatformTime::Seconds() + 1; }
		// (-editortestopen=tee: that surface's grass opened in the Grass tab; -editortestheight=: its preview from that high)
		// (-editortestopen=bunker: the bunker sand's pictures)
		else if (FString Op; TestStep == 1 && FParse::Value(FCommandLine::Get(), TEXT("editortestopen="), Op) && (Op == TEXT("bunker") ? !bSandOpen : !TurfOpen.Contains(Op)))
		{
			if (Op == TEXT("bunker")) bSandOpen = true;
			else { TurfOpen.Add(Op); TurfFocus = Op; }
			FParse::Value(FCommandLine::Get(), TEXT("editortestheight="), TurfTiles); Changed(); TestAt = FPlatformTime::Seconds() + 3;
		}
		else if (double Z = 0; TestStep == 1 && FParse::Value(FCommandLine::Get(), TEXT("editortestzoom="), Z) && Z > 0 && FMath::Abs(Canvas->Scale - Z) > 1e-3) { Canvas->Scale = Z; Changed(); TestAt = FPlatformTime::Seconds() + 1; }
		// (-editortestat=X,Z: the map centred there, course metres)
		else if (FString At; TestStep == 1 && FParse::Value(FCommandLine::Get(), TEXT("editortestat="), At, false) && At.Contains(TEXT(","))
			&& FVector2D(Canvas->Cx, Canvas->Cz) != FVector2D(FCString::Atod(*At.Left(At.Find(TEXT(",")))), FCString::Atod(*At.Mid(At.Find(TEXT(",")) + 1))))
		{
			Canvas->Cx = FCString::Atod(*At.Left(At.Find(TEXT(",")))); Canvas->Cz = FCString::Atod(*At.Mid(At.Find(TEXT(",")) + 1)); Changed(); TestAt = FPlatformTime::Seconds() + 1;
		}
		// (-editorteststructures=X,Z: a house, a barn, a fence, a road and a track put there)
		else if (FString Sp; TestStep == 1 && !bStructTested && FParse::Value(FCommandLine::Get(), TEXT("editorteststructures="), Sp, false))
		{
			bStructTested = true;
			TArray<FString> A;
			Sp.ParseIntoArray(A, TEXT(","));
			if (A.Num() >= 2) StructTest(FVector2D(FCString::Atod(*A[0]), FCString::Atod(*A[1])));
			TestAt = FPlatformTime::Seconds() + 8;
		}
		else if (FString Fo; TestStep == 1 && !bForestTested && FParse::Value(FCommandLine::Get(), TEXT("editortestforest="), Fo, false))
		{
			bForestTested = true;
			TArray<FString> A;
			Fo.Replace(TEXT("+"), TEXT(" ")).ParseIntoArray(A, TEXT(","));
			const FVector2D Mark = A.Num() >= 2 ? FVector2D(FCString::Atod(*A[0]), FCString::Atod(*A[1])) : FVector2D::ZeroVector;
			MarkForest(Mark);
			if (Design.Forests.IsValidIndex(SelForest))
			{
				FOTGForest& F = Design.Forests[SelForest];
				const TArray<FOTGForestPreset> Lib = OTGLibrary::Forests();
				if (A.Num() >= 3)
					if (const FOTGForestPreset* P = Lib.FindByPredicate([&](const FOTGForestPreset& X) { return X.Name == A[2]; })) { F.Preset = *P; F.bFill = true; }
				F.Amount = 1.5f;
				SaveForests(TEXT("editortest: forest"));
			}
			FString Bi;
			if (FParse::Value(FCommandLine::Get(), TEXT("editortestbiome="), Bi, false))
				if (const FOTGBiome* B = OTGLibrary::FindIn(LibBiomes = OTGLibrary::Biomes(), Bi.Replace(TEXT("+"), TEXT(" "))))
				{
					Biomes.Use(*B);
					Biomes.Areas.Add({ B->Name, { Mark + FVector2D(-70, -70), Mark + FVector2D(70, -70), Mark + FVector2D(70, 70), Mark + FVector2D(-70, 70) } });
					SaveBiomes(TEXT("editortest: biome area"));
				}
			UE_LOG(LogTemp, Display, TEXT("editortest: %d forests, %d biome areas; %s"), Design.Forests.Num(), Biomes.Areas.Num(), *Status);
			Canvas->Cx = Mark.X; Canvas->Cz = Mark.Y; Canvas->Scale = 1.6; Tab = 2;
			Changed();
			TestAt = FPlatformTime::Seconds() + 2;
		}
		// (-editortestjoin=X1,Z1,X2,Z2: the forest at the first joined by the one at the second;
		// -editortestpatch=X,Z[,biome]: the tall grass patch there marked; -editortestdialog: a change, then Close)
		else if (FString Jo; TestStep == 1 && !bExtraTested && (FParse::Value(FCommandLine::Get(), TEXT("editortestjoin="), Jo, false) || FParse::Value(FCommandLine::Get(), TEXT("editortestpatch="), Jo, false)))
		{
			bExtraTested = true;
			TArray<FString> A;
			if (FParse::Value(FCommandLine::Get(), TEXT("editortestjoin="), Jo, false))
			{
				Jo.ParseIntoArray(A, TEXT(","));
				if (A.Num() >= 4)
				{
					const FVector2D P1(FCString::Atod(*A[0]), FCString::Atod(*A[1])), P2(FCString::Atod(*A[2]), FCString::Atod(*A[3]));
					const int32 N0 = Design.Forests.Num();
					for (int32 f = 0; f < Design.Forests.Num(); f++) if (Design.Forests[f].Contains(P1.X, P1.Y)) SelForest = f;
					SetMode(EMode::Join);
					JoinForest(P2);
					UE_LOG(LogTemp, Display, TEXT("editortest: join: %d -> %d forests; %s"), N0, Design.Forests.Num(), *Status);
					if (Design.Forests.IsValidIndex(SelForest)) Canvas->Fit(Design.Forests[SelForest].Pts, 80);
					Tab = 2;
				}
			}
			if (FParse::Value(FCommandLine::Get(), TEXT("editortestpatch="), Jo, false))
			{
				A.Reset();
				Jo.Replace(TEXT("+"), TEXT(" ")).ParseIntoArray(A, TEXT(","));
				if (A.Num() >= 2)
				{
					if (!LibBiomes.Num()) LibBiomes = OTGLibrary::Biomes();
					if (A.Num() >= 3) AreaBiome = A[2]; else if (LibBiomes.Num()) AreaBiome = LibBiomes[0].Name;
					const FVector2D P(FCString::Atod(*A[0]), FCString::Atod(*A[1]));
					MarkPatch(P);
					UE_LOG(LogTemp, Display, TEXT("editortest: patch: %d areas, %d points; %s"), Biomes.Areas.Num(), Biomes.Areas.Num() ? Biomes.Areas.Last().Pts.Num() : 0, *Status);
					Canvas->Cx = P.X; Canvas->Cz = P.Y; Tab = 3;
				}
			}
			Changed();
			TestAt = FPlatformTime::Seconds() + 2;
		}
		// (-editortestphotoonly: Photo only on, as H does)
		else if (TestStep == 1 && FParse::Param(FCommandLine::Get(), TEXT("editortestphotoonly")) && !bPhotoOnly) { SetPhotoOnly(true); TestAt = FPlatformTime::Seconds() + 1; }
		// (-editortestreview: the first of the shapes to review shown, as its Show button does)
		else if (TestStep == 1 && FParse::Param(FCommandLine::Get(), TEXT("editortestreview")) && !bReviewTested)
		{
			bReviewTested = true;
			int32 First = INDEX_NONE;
			for (int32 i = 0; i < Src.Shapes.Num() && First == INDEX_NONE; i++) if (Src.Shapes[i].ToReview()) First = i;
			UE_LOG(LogTemp, Display, TEXT("editortest: %d of %d traced or generated shapes to review"), ReviewCount(false), ReviewCount(true));
			if (First != INDEX_NONE) ShowShape(First);
			Tab = 1;
			Changed();
			TestAt = FPlatformTime::Seconds() + 2;
		}
		else if (TestStep == 1 && FParse::Param(FCommandLine::Get(), TEXT("editortestdialog")) && !bDialogTested)
		{
			bDialogTested = true;
			Change(); Src.Stimp += 1;
			Change(); FOTGGrassStroke St; St.Pts = { FVector2D(0, 0), FVector2D(10, 0) }; St.R = 4; Src.TallGrass.Add(St);
			AskClose();
			UE_LOG(LogTemp, Display, TEXT("editortest: close asks about: %s"), *FString::Join(ChangeList(), TEXT(" | ")));
			TestAt = FPlatformTime::Seconds() + 1;
		}
		// (-editortestnext: the button to press next - Save lit after a change, then lit as if a save had left
		// water for the full export - and what Save says it'll do then, with nothing changed and with a change:
		// shot each; put back, no button in a dialog pressed, nothing saved or written)
		else if (TestStep == 1 && FParse::Param(FCommandLine::Get(), TEXT("editortestnext")) && NextTest < 9)
		{
			// (a step apart: a shot is taken as the next frame draws)
			if (NextTest == 0) { Change(); Src.Stimp += 0.5; Changed(); }
			else if (NextTest == 1) Shot(TEXT("editor_next_save"));
			else if (NextTest == 2) { Undo(); bDirty = false; FullNeeds = { TEXT("water"), TEXT("penalty areas") }; Changed(); }
			else if (NextTest == 3) Shot(TEXT("editor_next_full"));
			else if (NextTest == 4) AskSave(0);
			else if (NextTest == 5) Shot(TEXT("editor_next_finish"));
			else if (NextTest == 6) { HideDialog(); Change(); Src.Stimp += 0.5; Changed(); AskSave(0); }
			else if (NextTest == 7) Shot(TEXT("editor_next_savedialog"));
			else { HideDialog(); Undo(); bDirty = false; LoadFullNeeds(); Changed(); }
			NextTest++;
			TestAt = FPlatformTime::Seconds() + 2;
		}
		// (-editortestpond: a pond's penalty area kept with it - the first pond moved, then taken away, a
		// pond drawn, each logged with the penalty areas; undone, nothing saved)
		else if (TestStep == 1 && FParse::Param(FCommandLine::Get(), TEXT("editortestpond")) && !bPondTested)
		{
			bPondTested = true;
			auto Count = [this](const TCHAR* K) { int32 N = 0; for (const FOTGSourceShape& S : Src.Shapes) N += S.Kind == K && !S.bInner; return N; };
			auto Log = [&](const TCHAR* What) { UE_LOG(LogTemp, Display, TEXT("editortest: pond: %s - %d ponds, %d penalty areas"), What, Count(TEXT("water")), Count(TEXT("penalty"))); };
			auto PenOf = [this](const FOTGSourceShape& P) { return Src.Shapes.IndexOfByPredicate([&](const FOTGSourceShape& S) { return S.Kind == TEXT("penalty") && S.PondUid == P.Uid; }); };
			Log(TEXT("opened"));
			const int32 Steps = UndoStack.Num();
			const int32 Pond = Src.Shapes.IndexOfByPredicate([](const FOTGSourceShape& S) { return S.Kind == TEXT("water") && !S.bInner && S.Pts.Num() >= 3; });
			if (Src.Shapes.IsValidIndex(Pond))
			{
				const int32 Pen = PenOf(Src.Shapes[Pond]);
				UE_LOG(LogTemp, Display, TEXT("editortest: pond: the first pond's penalty area %s"), Pen == INDEX_NONE ? TEXT("not found") : TEXT("found"));
				Change(); for (FVector2D& Q : Src.Shapes[Pond].Pts) Q += FVector2D(5, 0); Changed();
				const int32 Pen2 = PenOf(Src.Shapes[Pond]);
				if (Pen2 != INDEX_NONE) UE_LOG(LogTemp, Display, TEXT("editortest: pond: moved 5 m east, its penalty area's first corner %.2f m from the pond's"), FVector2D::Distance(Src.Shapes[Pen2].Pts[0], Src.Shapes[Pond].Pts[0]));
				ClearPick(); SelShape = Pond; DeleteSelected();
				Log(TEXT("first pond taken away"));
			}
			const FVector2D G = Src.Holes.IsValidIndex(HoleI) ? Src.Holes[HoleI].Green : FVector2D::ZeroVector;
			SetMode(EMode::Draw, TEXT("water"));
			DrawPts = { G + FVector2D(40, 0), G + FVector2D(60, 5), G + FVector2D(58, 25), G + FVector2D(38, 20) };
			FinishDraw();
			Log(TEXT("a pond drawn"));
			while (UndoStack.Num() > Steps) Undo();
			Log(TEXT("all undone"));
			TestAt = FPlatformTime::Seconds() + 1;
		}
		else if (TestStep == 1 && FParse::Param(FCommandLine::Get(), TEXT("editortestlook")) && !bColourSpecies) { bColourSpecies = true; Canvas->Scale = 2.5; Changed(); TestAt = FPlatformTime::Seconds() + 2; }
		else if (TestStep == 1 && FParse::Param(FCommandLine::Get(), TEXT("editortestremove")) && !Src.RemovedRoads.Num())
		{
			// (testing: the building and the road nearest the first green taken out with Delete, brought
			// back, taken out again and photographed - nothing saved)
			const FVector2D G = Src.Holes.Num() ? Src.Holes[0].Green : FVector2D::ZeroVector;
			auto Nearest = [&](const auto& List) { int32 I = INDEX_NONE; double D = 1e9; for (int32 i = 0; i < List.Num(); i++) for (const FVector2D& Q : List[i].Pts) if (FVector2D::Distance(Q, G) < D) { D = FVector2D::Distance(Q, G); I = i; } return I; };
			const int32 Bd = Nearest(Buildings), Rd = Nearest(Roads);
			UE_LOG(LogTemp, Display, TEXT("editortest: remove: %d buildings, %d roads"), Buildings.Num(), Roads.Num());
			if (Bd == INDEX_NONE || Rd == INDEX_NONE) { TestStep = 9; FPlatformMisc::RequestExit(false, TEXT("editortest")); return EActiveTimerReturnType::Continue; }
			for (int32 Go = 0; Go < 2; Go++)
			{
				// (each clicked on the map, then the Delete key, as a player would: the map centred on it, trees hidden)
				bShowTrees = false;
				auto ClickDelete = [&](const FVector2D& P)
				{
					Canvas->Cx = P.X; Canvas->Cz = P.Y;
					const FGeometry Ge = Canvas->GetCachedGeometry();
					const FVector2D At = Ge.LocalToAbsolute(Ge.GetLocalSize() / 2);
					const FPointerEvent Pe(0, At, At, TSet<FKey>(), EKeys::LeftMouseButton, 0, FModifierKeysState());
					Canvas->OnMouseButtonDown(Ge, Pe); Canvas->OnMouseButtonUp(Ge, Pe);
					UE_LOG(LogTemp, Display, TEXT("editortest: remove: clicked: building %d, road %d, shape %d (wanted building %d, road %d)"), SelBuilding, SelRoad, SelShape, Bd, Rd);
					Canvas->OnKeyDown(Ge, FKeyEvent(EKeys::Delete, FModifierKeysState(), 0, false, 0, 0));
				};
				ClickDelete(Centroid(Buildings[Bd].Pts));
				ClickDelete((Roads[Rd].Pts[0] + Roads[Rd].Pts[1]) / 2);
				UE_LOG(LogTemp, Display, TEXT("editortest: remove: building gone %d, road gone %d (%s); the game needs: %s"), IsGone(Buildings[Bd]), IsGone(Roads[Rd]), *Roads[Rd].Key, *FString::Join(otg::FullNeedsFor(Saved, Src), TEXT(", ")));
				if (Go == 0) { Undo(); Undo(); UE_LOG(LogTemp, Display, TEXT("editortest: remove: undone: building gone %d, road gone %d"), IsGone(Buildings[Bd]), IsGone(Roads[Rd])); }
			}
			Tab = 7; Changed();   // (nothing picked: the road's own red line shows)
			TestAt = FPlatformTime::Seconds() + 2;
		}
		else if (TestStep == 1) {
			// (-editortestcopy: what the AI assistant tab's Copy buttons put on the clipboard, in the log)
			// (-editortestrocks: the assistant's rocks put in the game's design as Save does, nothing else saved)
			if (FParse::Param(FCommandLine::Get(), TEXT("editortestrocks"))) UE_LOG(LogTemp, Display, TEXT("editortest: rocks put in the game: %d (level corner %.1f, %.1f)"), PutRocksInGame(), LevelX0, LevelZ1);
			if (FParse::Param(FCommandLine::Get(), TEXT("editortestcopy")))
				for (int32 W = 0; W < 3; W++) UE_LOG(LogTemp, Display, TEXT("editortest: copy %d: %s"), W, Helper() ? *Helper()->AssistantSetupText(W, Src.Name) : TEXT("(no helper)"));
			Shot(TEXT("editor_open")); TestStep = 2; TestAt = FPlatformTime::Seconds() + 2; }
		else if (TestStep == 2)
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("editortestall")) && Src.Holes.IsValidIndex(HoleI))
			{
				// each tool's change, as the mouse would make it: a bunker drawn by the green, a tree,
				// a tall grass stroke, a found tree removed, a building named, a species turned off
				const FVector2D G = Src.Holes[HoleI].Green;
				SetMode(EMode::Draw, TEXT("bunker"));
				DrawPts = { G + FVector2D(12, 0), G + FVector2D(18, 3), G + FVector2D(17, 9), G + FVector2D(11, 7) };
				FinishDraw();
				Change(); FOTGSourceTree NewTree; NewTree.P = G + FVector2D(-30, 10); NewTree.Size = TEXT("large"); NewTree.Kind = TEXT("oak"); Src.UserTrees.Add(NewTree);
				Change(); FOTGGrassStroke St; St.Pts = { G + FVector2D(-40, -20), G + FVector2D(-30, -25), G + FVector2D(-20, -22) }; St.R = 4; Src.TallGrass.Add(St);
				if (Found.Num()) { ClearPick(); SelFound = 0; RemoveFound(false); }
				if (Buildings.Num()) { Change(); Src.BuildingTypes.Add(Buildings[0].Key, TEXT("clubhouse")); }
				if (Found.Num()) { Change(); Src.TreesOff.Add(Found.Last().Kind); }
				UE_LOG(LogTemp, Display, TEXT("editortest: all tools: %d shapes, %d own trees, %d strokes, %d removed, %d building types, %d species off; undo steps %d"),
					Src.Shapes.Num(), Src.UserTrees.Num(), Src.TallGrass.Num(), Src.RemovedTrees.Num(), Src.BuildingTypes.Num(), Src.TreesOff.Num(), UndoStack.Num());
				Undo(); Undo();
				UE_LOG(LogTemp, Display, TEXT("editortest: after two undos: %d species off, %d building types"), Src.TreesOff.Num(), Src.BuildingTypes.Num());
				Changed();
				TestStep = 3; TestAt = FPlatformTime::Seconds() + 3;
				return EActiveTimerReturnType::Continue;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("editortestprogress"))) { Quick(); TestStep = 4; TestAt = FPlatformTime::Seconds() + 0.1; return EActiveTimerReturnType::Continue; }
			if (!FParse::Param(FCommandLine::Get(), TEXT("editortestfix"))) { TestStep = 9; FPlatformMisc::RequestExit(false, TEXT("editortest")); return EActiveTimerReturnType::Continue; }
			for (int32 i = 0; i < Src.Holes.Num(); i++)
				if (Src.Holes[i].Par >= 10)
				{
					HoleI = i; FitHole(); Change();
					UE_LOG(LogTemp, Display, TEXT("editortest: hole %d par %d -> 4"), Src.Holes[i].Number, Src.Holes[i].Par);
					Src.Holes[i].Par = 4; Changed();
				}
			TestStep = 3; TestAt = FPlatformTime::Seconds() + 2;
		}
		else if (TestStep == 3) { Shot(TEXT("editor_fixed")); Save(FParse::Param(FCommandLine::Get(), TEXT("editortestquick")) ? 1 : 0); TestStep = 4; TestAt = FPlatformTime::Seconds() + 5; }
		else if (TestStep == 4 && (bQuicking || Status.StartsWith(TEXT("Saving"))))
		{
			const bool bProgress = FParse::Param(FCommandLine::Get(), TEXT("editortestprogress"));
			if (bProgress && bQuicking && QuickFrac >= TestShotFrac && TestShotFrac < 1)
			{
				UE_LOG(LogTemp, Display, TEXT("editortest: progress %.0f%% %s at %.1f s"), QuickFrac * 100, *QuickStep, FPlatformTime::Seconds() - QuickStart);
				Shot(*FString::Printf(TEXT("editor_progress_%d"), FMath::RoundToInt(TestShotFrac * 100)));
				TestShotFrac = TestShotFrac < 0.5f ? 0.6f : 1.f;
			}
			TestAt = FPlatformTime::Seconds() + (bProgress ? 0.05 : 1);
		}
		else if (TestStep == 4 && FParse::Param(FCommandLine::Get(), TEXT("editortestprogress"))) { UE_LOG(LogTemp, Display, TEXT("editortest: %s"), *Status); Shot(TEXT("editor_progress_done")); TestStep = 5; TestAt = FPlatformTime::Seconds() + 2; }
		else if (TestStep == 5) { TestStep = 9; FPlatformMisc::RequestExit(false, TEXT("editortest")); }
		else if (TestStep == 4) { UE_LOG(LogTemp, Display, TEXT("editortest: %s (dirty %d)"), *Status, bDirty ? 1 : 0); TestStep = 9; FPlatformMisc::RequestExit(false, TEXT("editortest")); }
	}
	return EActiveTimerReturnType::Continue;
}
