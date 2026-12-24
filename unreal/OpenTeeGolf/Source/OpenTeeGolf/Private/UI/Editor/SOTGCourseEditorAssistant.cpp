// The course editor's AI assistant tab (see SOTGCourseEditor.h; the web editor's
// public/js/assistant-panel.js, the helper's lib/coursemcp.js and /api/courses/<id>/assistant).
// The player's own assistant changes the course's saved source through the helper; here the player
// sees what it did - each change listed and marked on the map, apart from what was there - takes a
// change set back, and, with "Ask me before each change", applies or skips each change first.
//
// The assistant changes the saved course, not the one open here: after its changes are applied or
// taken back the editor loads the source again (ReloadSource), and neither is done over changes not
// saved. Save won't write over changes the assistant made after the editor opened the course.

#include "UI/Editor/SOTGCourseEditor.h"

#include "UI/OTGUi.h"
#include "Course/OTGTextures.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "World/OTGTreeDesign.h"
#include "Course/OTGQuickUpdate.h"
#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

#include "UI/Editor/SOTGEditorShared.h"

namespace
{
	// (what a full export is needed for, when the assistant changed the course while the editor was shut)
	const TCHAR* AssistNeed = TEXT("your AI assistant's changes");

	FString AssistJsonText(const TSharedRef<FJsonObject>& O)
	{
		FString S;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&S);
		FJsonSerializer::Serialize(O, W);
		return S;
	}

	// (a change set's time, here: 2026-12-20 15:20)
	FString AssistWhen(const FString& Iso)
	{
		FDateTime T;
		if (!FDateTime::ParseIso8601(*Iso, T)) return FString();
		T += FDateTime::Now() - FDateTime::UtcNow();
		return T.ToString(TEXT("%Y-%m-%d %H:%M"));
	}

	SOTGCourseEditor::FAssistItem AssistReadItem(const TSharedPtr<FJsonObject>& O)
	{
		SOTGCourseEditor::FAssistItem I;
		if (!O.IsValid()) return I;
		O->TryGetStringField(TEXT("id"), I.Id);
		O->TryGetStringField(TEXT("type"), I.Type);
		O->TryGetStringField(TEXT("text"), I.Text);
		O->TryGetStringField(TEXT("why"), I.Why);
		double X = 0, Z = 0;
		if (O->TryGetNumberField(TEXT("x"), X) && O->TryGetNumberField(TEXT("z"), Z)) { I.bAt = true; I.P = FVector2D(X, Z); }
		O->TryGetNumberField(TEXT("r"), I.R);
		FString When;
		I.bKept = O->TryGetStringField(TEXT("kept"), When);
		I.bRemoved = O->TryGetStringField(TEXT("removed"), When);
		const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
		if (O->TryGetArrayField(TEXT("pts"), Pts))
			for (const TSharedPtr<FJsonValue>& Q : *Pts)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (Q.IsValid() && Q->TryGetArray(A) && A->Num() >= 2) I.Pts.Add(FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber()));
			}
		return I;
	}

	bool AssistTakesOut(const FString& Type) { return Type == TEXT("remove_trees") || Type == TEXT("clear_tall_grass"); }
	FString AssistCapital(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }
}

FString SOTGCourseEditor::AssistSeenFile() const
{
	const FString F = FullNeedsFile();
	return F.IsEmpty() ? F : FPaths::Combine(FPaths::GetPath(F), TEXT("assistant_in_game.txt"));
}

// The game has the course as the editor has it: the assistant's change sets it holds, noted in the
// game's folder (compared when the editor next opens the course)
void SOTGCourseEditor::AssistInGame()
{
	bAssistToGame = false;
	const FString F = AssistSeenFile();
	if (!bAssistKnown || F.IsEmpty() || !FPaths::DirectoryExists(FPaths::GetPath(F))) return;
	FFileHelper::SaveStringToFile(AssistLoaded, *F);
}

void SOTGCourseEditor::AssistRead(const TSharedPtr<FJsonObject>& O)
{
	if (!O.IsValid()) return;
	bAssistApprove = false;
	O->TryGetBoolField(TEXT("approve"), bAssistApprove);
	AssistSets.Reset();
	AssistPending.Reset();
	FString Stamp, Sig = bAssistApprove ? TEXT("ask ") : TEXT("");
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (O->TryGetArrayField(TEXT("sets"), L))
		for (const TSharedPtr<FJsonValue>& V : *L)
		{
			const TSharedPtr<FJsonObject> So = V.IsValid() && V->Type == EJson::Object ? V->AsObject() : nullptr;
			if (!So.IsValid()) continue;
			FAssistSet S;
			So->TryGetStringField(TEXT("id"), S.Id);
			So->TryGetStringField(TEXT("by"), S.By);
			So->TryGetStringField(TEXT("note"), S.Note);
			So->TryGetStringField(TEXT("at"), S.At);
			So->TryGetStringField(TEXT("undone"), S.Undone);
			So->TryGetStringField(TEXT("archived"), S.Archived);
			So->TryGetNumberField(TEXT("made"), S.Made);
			FString When;
			S.bLookKept = So->TryGetStringField(TEXT("lookKept"), When);
			S.bLookRemoved = So->TryGetStringField(TEXT("lookRemoved"), When);
			const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
			if (So->TryGetArrayField(TEXT("changes"), C))
				for (const TSharedPtr<FJsonValue>& Q : *C)
					if (Q.IsValid() && Q->Type == EJson::Object) S.Changes.Add(AssistReadItem(Q->AsObject()));
			if (So->TryGetArrayField(TEXT("look"), C))
				for (const TSharedPtr<FJsonValue>& Q : *C)
					if (Q.IsValid() && Q->Type == EJson::String) S.Look.Add(Q->AsString());
			// (changes the player took out alter the saved course too: counted in)
			int32 Out = S.bLookRemoved ? 1 : 0;
			for (const FAssistItem& I : S.Changes) Out += I.bRemoved ? 1 : 0;
			Stamp += S.Id + (S.Undone.IsEmpty() ? TEXT("+") : TEXT("-")) + (Out ? FString::Printf(TEXT("%d "), Out) : FString(TEXT(" ")));
			AssistSets.Add(MoveTemp(S));
		}
	WishCount = 0;
	WishParts.Reset();
	const TSharedPtr<FJsonObject>* Wl = nullptr;
	if (O->TryGetObjectField(TEXT("wishlist"), Wl))
	{
		(*Wl)->TryGetNumberField(TEXT("count"), WishCount);
		(*Wl)->TryGetStringArrayField(TEXT("parts"), WishParts);
	}
	if (O->TryGetArrayField(TEXT("pending"), L))
		for (const TSharedPtr<FJsonValue>& V : *L)
			if (V.IsValid() && V->Type == EJson::Object)
			{
				AssistPending.Add(AssistReadItem(V->AsObject()));
				Sig += AssistPending.Last().Id + TEXT(" ");
			}
	// (-editortestassistopen: the newest change set's list open, to see its changes)
	if (AssistSets.Num() && !AssistOpen.Num() && AssistSets[0].Archived.IsEmpty() && FParse::Param(FCommandLine::Get(), TEXT("editortestassistopen"))) AssistOpen.Add(AssistSets[0].Id);
	AssistStamp = Stamp;
	Sig += TEXT("| ") + Stamp;
	// (and what changes the list but not the course: a change kept, a set archived, the wish list -
	// else the tab isn't drawn again after Keep, Archive or Clear the list)
	for (const FAssistSet& S : AssistSets)
	{
		int32 Kept = S.bLookKept ? 1 : 0;
		for (const FAssistItem& I : S.Changes) Kept += I.bKept ? 1 : 0;
		if (Kept || !S.Archived.IsEmpty()) Sig += FString::Printf(TEXT(" %s:k%d%s"), *S.Id, Kept, S.Archived.IsEmpty() ? TEXT("") : TEXT("a"));
	}
	Sig += FString::Printf(TEXT(" | wish %d %u"), WishCount, GetTypeHash(FString::Join(WishParts, TEXT(""))));
	if (!bAssistKnown)
	{
		// (the first answer since the course was opened: what the source read then holds - and whether
		// the game has it. The assistant works on the saved source, so what it did while the editor was
		// shut is in none of the game's files until the course is rebuilt for the game)
		bAssistKnown = true;
		AssistLoaded = Stamp;
		// (-editortestclearwish: Clear the list pressed as the tab first hears from the helper, its dialog skipped)
		if (FParse::Param(FCommandLine::Get(), TEXT("editortestclearwish")))
			AssistPost(TEXT("wishlist"), MakeShared<FJsonObject>(), [this](TSharedPtr<FJsonObject>) { UE_LOG(LogTemp, Display, TEXT("editortest: wish list cleared")); AssistRefresh(); });
		const FString F = AssistSeenFile();
		FString Seen;
		if (!F.IsEmpty()) FFileHelper::LoadFileToString(Seen, *F);
		if (!F.IsEmpty() && Seen.TrimStartAndEnd() != Stamp.TrimStartAndEnd() && FPaths::FileExists(FPaths::Combine(FPaths::GetPath(F), TEXT("play.json"))) && !FullNeeds.Contains(AssistNeed))
		{
			TArray<FString> Needs = FullNeeds;
			Needs.Add(AssistNeed);
			SetFullNeeds(Needs);
			if (Status.IsEmpty()) Status = TEXT("Your AI assistant changed this course since it was last put in the game: Save puts its changes in. The AI assistant tab shows them.");
		}
	}
	if (Sig != AssistSig) { AssistSig = Sig; Changed(); }
}

void SOTGCourseEditor::AssistRefresh(TFunction<void()> Then)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H) { if (Then) Then(); return; }
	bAssistBusy = true;
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->Get(FString::Printf(TEXT("/api/courses/%s/assistant"), *Id), [Weak, Then](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		Self->bAssistBusy = false;
		// (a helper from before it had this answers 404: nothing known, nothing in the way)
		if (Code == 200 && J.IsValid() && J->Type == EJson::Object) Self->AssistRead(J->AsObject());
		if (Then) Then();
	});
}

void SOTGCourseEditor::AssistPost(const FString& What, const TSharedRef<FJsonObject>& Body, TFunction<void(TSharedPtr<FJsonObject>)> Then)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H) return;
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->Request(TEXT("POST"), FString::Printf(TEXT("/api/courses/%s/assistant/%s"), *Id, *What), AssistJsonText(Body), [Weak, Then](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		const TSharedPtr<FJsonObject> O = J.IsValid() && J->Type == EJson::Object ? J->AsObject() : nullptr;
		if (Code != 200)
		{
			FString Why;
			if (O.IsValid()) O->TryGetStringField(TEXT("error"), Why);
			Self->Status = Why.IsEmpty() ? FString::Printf(TEXT("The course helper said %d"), Code) : Why;
			Self->Changed();
			Self->AssistRefresh();
			return;
		}
		if (Then) Then(O);
	});
}

// The saved source read again, after the assistant's changes were applied or taken back (or made
// while the editor was open): what's in the game (Applied) stays as it was, so the next Save puts
// the difference in the game
// (Then: once it's read)
void SOTGCourseEditor::ReloadSource(const FString& Say, TFunction<void()> Then)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || !bLoaded) return;
	Status = TEXT("Loading the course again...");
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->LoadSource(Id, [Weak, Say, Then](TSharedPtr<FJsonObject> Course, TSharedPtr<FJsonObject> Real, const FString& Error) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		FOTGCourseSource New;
		FString Why = Error;
		if (Why.IsEmpty()) New.Load(Self->Id, Course, Real, &Why);
		if (!Why.IsEmpty()) { Self->Status = TEXT("Couldn't load the course again: ") + Why; Self->Changed(); return; }
		// (the map's cart paths and car parks, given to a course with none of its own when it was
		// opened - LoadExtras - kept with it)
		for (const TCHAR* Kind : { TEXT("cartpath"), TEXT("parking") })
		{
			const bool bPath = FCString::Strcmp(Kind, TEXT("cartpath")) == 0;
			bool& bKnown = bPath ? New.bPathsKnown : New.bParkingKnown;
			if (bKnown || !(bPath ? Self->Src.bPathsKnown : Self->Src.bParkingKnown)) continue;
			for (const FOTGSourceShape& S : Self->Src.Shapes) if (S.Kind == Kind) New.Shapes.Add(S);
			bKnown = true;
		}
		Self->Src = New;
		Self->Saved = New;
		Self->bDirty = false;
		Self->UndoStack.Reset();
		Self->ClearPick();
		Self->FindShape = INDEX_NONE;
		Self->HoleI = FMath::Clamp(Self->HoleI, 0, FMath::Max(0, Self->Src.Holes.Num() - 1));
		Self->bAssistToGame = true;
		Self->bHistKnown = false;
		Self->Status = Say;
		Self->Changed();
		Self->AssistRefresh([Weak, Then]() {
			if (TSharedPtr<SOTGCourseEditor> S2 = Weak.Pin()) { S2->AssistLoaded = S2->AssistStamp; S2->Changed(); if (Then) Then(); }
		});
	});
}

void SOTGCourseEditor::AssistDecide(const TArray<FString>& Ids, bool bApply)
{
	if (!Ids.Num()) return;
	if (bApply && bDirty) { Status = TEXT("Save your own changes first (or Undo them): applying these changes the saved course."); Changed(); return; }
	TArray<TSharedPtr<FJsonValue>> Answers;
	for (const FString& I : Ids)
	{
		const TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("id"), I);
		A->SetStringField(TEXT("do"), bApply ? TEXT("apply") : TEXT("skip"));
		Answers.Add(MakeShared<FJsonValueObject>(A));
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetArrayField(TEXT("answers"), Answers);
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	AssistPost(TEXT("decide"), Body, [Weak, bApply](TSharedPtr<FJsonObject> O) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		int32 Applied = 0;
		const TArray<TSharedPtr<FJsonValue>>* Left = nullptr;
		if (O.IsValid()) { O->TryGetNumberField(TEXT("applied"), Applied); O->TryGetArrayField(TEXT("left"), Left); }
		const int32 NLeft = Left ? Left->Num() : 0;
		if (bApply && Applied > 0)
		{
			Self->ReloadSource(FString::Printf(TEXT("%d change%s applied%s. Save puts %s in the game."), Applied, Applied == 1 ? TEXT("") : TEXT("s"),
				NLeft ? *FString::Printf(TEXT(" (%d no longer fit the course)"), NLeft) : TEXT(""), Applied == 1 ? TEXT("it") : TEXT("them")));
			return;
		}
		Self->Status = bApply ? TEXT("Nothing applied: they no longer fit the course.") : TEXT("Skipped.");
		Self->Changed();
		Self->AssistRefresh();
	});
}

void SOTGCourseEditor::AssistUndo(const FString& SetId)
{
	const int32 At = AssistSets.IndexOfByPredicate([&](const FAssistSet& S) { return S.Id == SetId; });
	if (!AssistSets.IsValidIndex(At) || !AssistSets[At].Undone.IsEmpty()) return;
	if (bDirty) { Status = TEXT("Save your own changes first (or Undo them): taking these back changes the saved course."); Changed(); return; }
	// (newest first: taking one back takes back those made after it too)
	int32 Later = 0;
	for (int32 i = 0; i < At; i++) Later += AssistSets[i].Undone.IsEmpty() ? 1 : 0;
	const FAssistSet& S = AssistSets[At];
	TArray<FString> Lines;
	for (const FString& T : S.Look) Lines.Add(TEXT("The course's look: ") + T);
	for (const FAssistItem& I : S.Changes) { if (Lines.Num() >= 14) { Lines.Add(FString::Printf(TEXT("... and %d more"), S.Made - Lines.Num())); break; } Lines.Add(AssistCapital(I.Text)); }
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	const FString TheId = SetId;
	ShowDialog(TEXT("Take these changes back?"), S.Note.IsEmpty() ? FString(TEXT("The course goes back to how it was before your assistant made them:")) : S.Note, Lines,
		{ { TEXT("Take back"), [Weak, TheId]() {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("id"), TheId);
			Self->AssistPost(TEXT("undo"), Body, [Weak](TSharedPtr<FJsonObject>) {
				if (TSharedPtr<SOTGCourseEditor> S2 = Weak.Pin()) S2->ReloadSource(TEXT("Taken back. Save puts the course in the game as it is now."));
			});
		} }, { TEXT("Cancel"), nullptr } },
		Later ? FString::Printf(TEXT("This also takes back the %d change set%s your assistant made after it."), Later, Later == 1 ? TEXT("") : TEXT("s")) : FString());
}

void SOTGCourseEditor::AssistOne(const FString& SetId, int32 Index, bool bKeep)
{
	if (!bKeep && bDirty) { Status = TEXT("Save your own changes first (or Undo them): removing this changes the saved course."); Changed(); return; }
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("set"), SetId);
	if (Index == AssistLook) Body->SetStringField(TEXT("change"), TEXT("look"));
	else if (Index == AssistAll) Body->SetStringField(TEXT("change"), TEXT("all"));
	else Body->SetNumberField(TEXT("change"), Index);
	Body->SetStringField(TEXT("do"), bKeep ? TEXT("keep") : TEXT("remove"));
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	AssistPost(TEXT("one"), Body, [Weak, bKeep](TSharedPtr<FJsonObject>) {
		TSharedPtr<SOTGCourseEditor> S = Weak.Pin();
		if (!S.IsValid()) return;
		// (kept: only the list changes; removed: the saved course did, so it's read again)
		if (bKeep) S->AssistRefresh();
		else S->ReloadSource(TEXT("Removed. Save puts the course in the game as it is now."));
	});
}

int32 SOTGCourseEditor::PutRocksInGame()
{
	if (!bLevelKnown || GameDir.IsEmpty()) return 0;
	const int32 Was = Design.Rocks.FilterByPredicate([](const FOTGRockEdit& E) { return E.bSource; }).Num();
	if (!Was && !Src.Rocks.Num()) return 0;
	Design.Rocks.RemoveAll([](const FOTGRockEdit& E) { return E.bSource; });
	for (const FOTGCourseSource::FRock& R : Src.Rocks)
	{
		FOTGRockEdit& E = Design.Rocks.AddDefaulted_GetRef();
		E.X = R.P.X - LevelX0; E.Z = LevelZ1 - R.P.Y;
		E.bAdded = true; E.bSource = true;
		E.Size = FMath::Clamp(R.Size, FOTGRockEdit::SizeLo, FOTGRockEdit::SizeHi);
		E.Model = FOTGTreeDesign::RockModels().Contains(R.Look) ? R.Look : FString();
	}
	if (!Design.Save(GameDir)) { UE_LOG(LogTemp, Warning, TEXT("Couldn't save the assistant's rocks for the game")); return 0; }
	UE_LOG(LogTemp, Display, TEXT("Course editor: %d rocks your assistant laid put in the game (was %d)"), Src.Rocks.Num(), Was);
	return Src.Rocks.Num();
}

void SOTGCourseEditor::AssistArchive(const FString& SetId, bool bOn)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), SetId);
	Body->SetBoolField(TEXT("on"), bOn);
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	AssistPost(TEXT("archive"), Body, [Weak](TSharedPtr<FJsonObject>) { if (TSharedPtr<SOTGCourseEditor> S = Weak.Pin()) S->AssistRefresh(); });
}

void SOTGCourseEditor::AssistShow(const FAssistItem& I, const FString& Key)
{
	AssistPicked = Key;
	if (I.bAt && Canvas.IsValid())
	{
		if (I.Pts.Num() >= 3) Canvas->Fit(I.Pts, 40);
		else Canvas->Fit({ I.P }, FMath::Max(40.0, I.R * 2.5));
	}
	Changed();
}

// (each few seconds while the editor's open: what the assistant has done since - the tab's lists,
// and whether the course open here is out of date)
void SOTGCourseEditor::AssistPulse()
{
	if (!bLoaded || bAssistBusy || FPlatformTime::Seconds() < AssistNext) return;
	AssistNext = FPlatformTime::Seconds() + (Tab == AssistTab ? 4.0 : 15.0);
	AssistRefresh();
}

TSharedRef<SWidget> SOTGCourseEditor::AssistantPanel()
{
	const FLinearColor Made(1.f, 0.37f, 0.82f, 1.f), Gone(1.f, 0.35f, 0.28f, 1.f), Waits(1.f, 0.82f, 0.29f, 1.f);
	auto Wrap = [](const FString& S, int32 Size, const FSlateColor& C, bool bBold, float At) -> TSharedRef<SWidget> {
		return SNew(STextBlock).Font(bBold ? Font(Size, "Bold") : Font(Size)).ColorAndOpacity(C).WrapTextAt(At).Text(FText::FromString(S));
	};
	// One change: a dot in its colour, what it is and why, and its buttons
	// (SetId and Index: a change made, which the player can keep or remove; empty: waiting, or nothing to decide)
	auto ItemRow = [this, &Wrap](const FAssistItem& I, const FString& Key, const FLinearColor& Dot, bool bWaiting, const FString& SetId = FString(), int32 Index = 0) -> TSharedRef<SWidget> {
		const bool bDecide = !SetId.IsEmpty(), bOut = I.bRemoved;
		const float W = bWaiting ? 210.f : 310.f;
		TSharedRef<SVerticalBox> Words = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Wrap((bOut ? TEXT("Removed: ") : TEXT("")) + AssistCapital(I.Text), 12, bOut ? FSlateColor(Soft) : AssistPicked == Key ? FSlateColor(Gold) : FSlateColor(Ink), false, W)];
		if (!I.Why.IsEmpty()) Words->AddSlot().AutoHeight()[Wrap(I.Why, 11, FSlateColor(Soft), false, W)];
		if (bDecide && I.bKept) Words->AddSlot().AutoHeight()[Wrap(TEXT("Kept"), 11, FSlateColor(FLinearColor(0.40f, 0.86f, 0.48f, 1.f)), true, W)];
		// (keep or remove: on a line under the words, the panel being narrow)
		if (bDecide && !I.bKept && !bOut)
			Words->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4, 0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Keep"), [this, SetId, Index]() { AssistOne(SetId, Index, true); }, 11, true)]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Remove"), [this, SetId, Index]() { AssistOne(SetId, Index, false); }, 11)]
			];
		TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 4, 6, 0)
			[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(bOut ? FLinearColor(0.45f, 0.48f, 0.46f, 1.f) : Dot))]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Words];
		const FAssistItem Copy = I;
		if (I.bAt && !bOut) R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Show"), [this, Copy, Key]() { AssistShow(Copy, Key); }, 11, AssistPicked == Key)];
		if (bWaiting)
		{
			const FString TheId = I.Id;
			R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Apply"), [this, TheId]() { AssistDecide({ TheId }, true); }, 11)];
			R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Skip"), [this, TheId]() { AssistDecide({ TheId }, false); }, 11)];
		}
		return R;
	};

	TSharedRef<SVerticalBox> Out = SNew(SVerticalBox);

	// ---- what it is, and the two switches
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Note(TEXT("An AI assistant of your own (Claude Code, Claude Desktop, Codex) can work on this course from its own app, on your own subscription: trees, tall grass, buildings, water, the course's look. Connect it with the steps below."))];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Check(TEXT("Ask me before each change"), bAssistApprove, [this](bool b) {
		bAssistApprove = b;
		const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
		Body->SetBoolField(TEXT("on"), b);
		TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
		AssistPost(TEXT("approve"), Body, [Weak](TSharedPtr<FJsonObject>) { if (TSharedPtr<SOTGCourseEditor> S = Weak.Pin()) S->AssistRefresh(); });
		Changed();
	})];
	V->AddSlot().AutoHeight()[Note(TEXT("Ticked: its changes wait here for you to apply or skip, and nothing changes until you do. Not ticked: it changes the course itself, and you can take any of it back below."))];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Check(TEXT("Mark its changes on the map"), bAssistMarks, [this](bool b) { bAssistMarks = b; Changed(); })];
	V->AddSlot().AutoHeight()[Note(TEXT("While this tab is open. Pink: what it added or changed. Red: where it took something out. Yellow: waiting for you."))];
	if (AssistStale())
	{
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 4)[Wrap(TEXT("Your assistant has changed this course since you opened it here. Load it again to see the changes and to save."), 12, FSlateColor(Warn), true, 400.f)];
		V->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Load it again"), [this]() {
			if (!bDirty) { ReloadSource(TEXT("Loaded again, with your assistant's changes. Save puts them in the game.")); return; }
			ShowDialog(TEXT("Load the course again?"), TEXT("Your changes here that aren't saved are lost. (Saving them instead would write over what your assistant did.)"), ChangeList(),
				{ { TEXT("Load it again"), [this]() { ReloadSource(TEXT("Loaded again, with your assistant's changes. Save puts them in the game.")); } }, { TEXT("Cancel"), nullptr } });
		}, 12, true)];
	}
	Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Your AI assistant"), V)];

	// ---- how to connect it and ask it, with what to paste (the main menu's How to has the same,
	// a step at a time): first while it hasn't changed this course, last once it has
	TSharedRef<SVerticalBox> K = SNew(SVerticalBox);
	{
		const FLinearColor Done(0.40f, 0.86f, 0.48f, 1.f);
		const FString Name = bLoaded ? Src.Name : Id;
		auto Copy = [this](int32 What, const FString& For) {
			UOTGHelperSubsystem* H = Helper();
			const FString T = H ? H->AssistantSetupText(What, For) : FString();
			if (T.IsEmpty()) AssistCopied = TEXT("!This copy of the game has no assistant tools: update the game.");
			else
			{
				FPlatformApplicationMisc::ClipboardCopy(*T);
				AssistCopied = What == 0 ? TEXT("Copied the command. Open PowerShell (Start menu, type PowerShell), right-click in it to paste, and press Enter. You only do this once.")
					: What == 1 ? TEXT("Copied the settings. In Claude Desktop: Settings, Developer, Edit Config. Paste them into that file (if it already has mcpServers, put the openteegolf part inside it), save it, then quit and reopen Claude Desktop.")
					: TEXT("Copied the request. Paste it into your assistant and send it. For Claude Code: in PowerShell type claude and press Enter, then paste.");
			}
			Changed();
		};
		auto Step = [&](int32 N, const FString& Title) {
			K->AddSlot().AutoHeight().Padding(0, N == 1 ? 0 : 10, 0, 4)[Wrap(FString::Printf(TEXT("%d. %s"), N, *Title), 13, FSlateColor(Ink), true, 400.f)];
		};
		Step(1, TEXT("Connect it (once)"));
		K->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Note(TEXT("Claude Code: copy the command and run it in PowerShell. Claude Desktop: copy the settings into its config file."))];
		K->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 4)[Button(TEXT("Copy the command (Claude Code)"), [Copy]() { Copy(0, FString()); }, 12, true)];
		K->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Copy the settings (Claude Desktop)"), [Copy]() { Copy(1, FString()); }, 12)];
		Step(2, TEXT("Ask it to work on this course"));
		K->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Copy a request for this course"), [Copy, Name]() { Copy(2, Name); }, 12, true)];
		K->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Note(TEXT("Or ask in your own words: one hole, only the trees, a photo you found."))];
		if (!AssistCopied.IsEmpty())
		{
			const bool bBad = AssistCopied.StartsWith(TEXT("!"));
			K->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Wrap(bBad ? AssistCopied.Mid(1) : AssistCopied, 12, FSlateColor(bBad ? Warn : Done), true, 400.f)];
		}
		Step(3, TEXT("See what it did"));
		K->AddSlot().AutoHeight()[Note(TEXT("Its changes are listed under What it changed and ringed on the map. If this editor is open while it works, press Load it again when asked. Save puts the changes in the game."))];
	}
	const bool bConnectFirst = !AssistSets.Num() && !AssistPending.Num();
	if (bConnectFirst) Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Connect your assistant"), K)];

	// ---- waiting for the player
	if (AssistPending.Num())
	{
		TSharedRef<SVerticalBox> P = SNew(SVerticalBox);
		TArray<FString> All;
		for (const FAssistItem& I : AssistPending) All.Add(I.Id);
		P->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(FString::Printf(TEXT("Apply all %d"), All.Num()), [this, All]() { AssistDecide(All, true); }, 12, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Skip them all"), [this, All]() { AssistDecide(All, false); }, 12)]
		];
		const int32 Shown = FMath::Min(AssistPending.Num(), 60);
		for (int32 n = 0; n < Shown; n++) P->AddSlot().AutoHeight().Padding(0, 3)[ItemRow(AssistPending[n], AssistPending[n].Id, Waits, true)];
		if (AssistPending.Num() > Shown) P->AddSlot().AutoHeight().Padding(0, 2)[Note(FString::Printf(TEXT("... and %d more: apply or skip those above and they come up."), AssistPending.Num() - Shown))];
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(FString::Printf(TEXT("Waiting for you (%d)"), AssistPending.Num()), P)];
	}

	// ---- what it changed, a change set at a time, newest first
	TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
	int32 NArchived = 0, NUndoneShown = 0;
	for (const FAssistSet& S : AssistSets)
	{
		NArchived += S.Archived.IsEmpty() ? 0 : 1;
		NUndoneShown += (!S.Undone.IsEmpty() && S.Archived.IsEmpty()) ? 1 : 0;
	}
	if (!AssistSets.Num()) C->AddSlot().AutoHeight()[Note(bAssistKnown ? TEXT("Your assistant hasn't changed this course yet.") : TEXT("Asking the course helper..."))];
	else if (NArchived == AssistSets.Num() && !bAssistShowArchived) C->AddSlot().AutoHeight()[Note(TEXT("Every change set is archived."))];
	// (the sets taken back put away at once: they change nothing any more)
	if (NUndoneShown > 1)
		C->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 4)[Button(FString::Printf(TEXT("Archive the %d taken back"), NUndoneShown), [this]() { AssistArchive(TEXT("undone"), true); }, 11)];
	for (const FAssistSet& S : AssistSets)
	{
		const bool bArchived = !S.Archived.IsEmpty();
		if (bArchived && !bAssistShowArchived) continue;
		const bool bOpen = AssistOpen.Contains(S.Id), bUndone = !S.Undone.IsEmpty();
		const FString SetId = S.Id;
		const int32 NList = S.Changes.Num() + S.Look.Num();
		// (its buttons in a column beside the note: the panel is narrow)
		TSharedRef<SVerticalBox> Btns = SNew(SVerticalBox);
		auto AddBtn = [&Btns](TSharedRef<SWidget> B) { Btns->AddSlot().AutoHeight().HAlign(HAlign_Fill).Padding(0, 0, 0, 4)[B]; };
		AddBtn(Button(bOpen ? TEXT("Hide") : TEXT("List"), [this, SetId]() {
			if (AssistOpen.Contains(SetId)) AssistOpen.Remove(SetId); else AssistOpen.Add(SetId);
			Changed(); }, 11, bOpen));
		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Wrap(S.Note.IsEmpty() ? FString(TEXT("No note")) : S.Note, 12, bUndone || bArchived ? FSlateColor(Soft) : FSlateColor(Ink), true, 250.f)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(FString::Printf(TEXT("%d change%s, %s, %s%s%s"), S.Made, S.Made == 1 ? TEXT("") : TEXT("s"), *S.By, *AssistWhen(S.At), bUndone ? TEXT(" - taken back") : TEXT(""), bArchived ? TEXT(" - archived") : TEXT("")), 11, FSlateColor(Soft), false, 250.f)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(SBox).MinDesiredWidth(84)[Btns]];
		int32 Open = (S.Look.Num() && !S.bLookKept && !S.bLookRemoved) ? 1 : 0;
		for (const FAssistItem& I : S.Changes) Open += (!I.bKept && !I.bRemoved) ? 1 : 0;
		if (!bUndone) AddBtn(Button(TEXT("Take back"), [this, SetId]() { AssistUndo(SetId); }, 11));
		AddBtn(Button(bArchived ? TEXT("Unarchive") : TEXT("Archive"), [this, SetId, bArchived]() { AssistArchive(SetId, !bArchived); }, 11));
		C->AddSlot().AutoHeight().Padding(0, 4)[Head];
		if (!bUndone && bOpen && Open > 1)
			C->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(10, 0, 0, 4)[Button(FString::Printf(TEXT("Keep all %d left"), Open), [this, SetId]() { AssistOne(SetId, AssistAll, true); }, 11)];
		if (!bOpen) continue;
		// (one row for the look: it's kept or taken back as one)
		if (S.Look.Num())
		{
			FAssistItem I;
			I.Text = TEXT("The course's look: ") + FString::Join(S.Look, TEXT("; "));
			I.bKept = S.bLookKept; I.bRemoved = S.bLookRemoved;
			C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[ItemRow(I, FString(), Made, false, bUndone ? FString() : S.Id, AssistLook)];
		}
		const int32 Shown = FMath::Min(S.Changes.Num(), 60);
		for (int32 k = 0; k < Shown; k++)
			C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[ItemRow(S.Changes[k], FString::Printf(TEXT("%s:%d"), *S.Id, k), AssistTakesOut(S.Changes[k].Type) ? Gone : Made, false, bUndone ? FString() : S.Id, k)];
		if (S.Changes.Num() > Shown) C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[Note(FString::Printf(TEXT("... and %d more, all marked on the map."), S.Changes.Num() - Shown))];
		if (!NList) C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[Note(TEXT("Made before the game kept each change: nothing to list."))];
	}
	if (NArchived)
		C->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 6, 0, 0)[Button(bAssistShowArchived ? TEXT("Hide archived") : FString::Printf(TEXT("Show archived (%d)"), NArchived), [this]() { bAssistShowArchived = !bAssistShowArchived; Changed(); }, 11, bAssistShowArchived)];
	Out->AddSlot().AutoHeight()[Section(TEXT("What it changed"), C)];

	// ---- the wish list: what the assistant saw that the game can't build yet, to paste in the Discord
	{
		TSharedRef<SVerticalBox> Wv = SNew(SVerticalBox);
		if (!WishCount)
			Wv->AddSlot().AutoHeight()[Note(TEXT("Nothing yet. When your assistant sees something in a photo the game can't build (a stone bridge, a windmill), it's listed here to paste in the Big Splash Golf Discord."))];
		else
		{
			Wv->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Note(TEXT("Things your assistant saw that the game can't build yet. Copy it and paste it in the Big Splash Golf Discord, so the developers know what to add."))];
			// (as it will read there, less Discord's ** for bold)
			for (int32 n = 0; n < WishParts.Num(); n++)
			{
				FString Shown = WishParts[n].Replace(TEXT("**"), TEXT(""));
				if (Shown.Len() > 1600) Shown = Shown.Left(1600) + TEXT("...");
				Wv->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Box(Wrap(Shown, 11, FSlateColor(Ink), false, 380.f), FMargin(8, 6), Solid)];
			}
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 n = 0; n < WishParts.Num(); n++)
			{
				const FString Part = WishParts[n];
				const FString Label = WishParts.Num() == 1 ? FString(TEXT("Copy for Discord")) : FString::Printf(TEXT("Copy part %d of %d"), n + 1, WishParts.Num());
				const int32 Of = WishParts.Num(), N = n + 1;
				Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(Label, [this, Part, N, Of]() {
					FPlatformApplicationMisc::ClipboardCopy(*Part);
					WishNote = Of == 1 ? TEXT("Copied. Paste it in the Big Splash Golf Discord (the Join the Discord button, top right).")
						: FString::Printf(TEXT("Copied part %d of %d. Paste it in the Discord as its own message, then copy the next."), N, Of);
					Changed();
				}, 11, true)];
			}
			Row->AddSlot().AutoWidth()[Button(TEXT("Clear the list"), [this]() {
				ShowDialog(TEXT("Clear the wish list?"), TEXT("Once you've posted it: the list starts again empty. Your assistant adds to it as it finds more."), {},
					{ { TEXT("Clear it"), [this]() { WishNote.Reset(); AssistPost(TEXT("wishlist"), MakeShared<FJsonObject>(), [this](TSharedPtr<FJsonObject>) { AssistRefresh(); }); } }, { TEXT("Cancel"), nullptr } });
			}, 11)];
			Wv->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2, 0, 0)[Row];
			if (!WishNote.IsEmpty()) Wv->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(WishNote, 12, FSlateColor(FLinearColor(0.40f, 0.86f, 0.48f, 1.f)), true, 380.f)];
		}
		Out->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Section(WishCount ? FString::Printf(TEXT("Wish list for the developers (%d)"), WishCount) : FString(TEXT("Wish list for the developers")), Wv)];
	}
	if (!bConnectFirst) Out->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Section(TEXT("Connect your assistant"), K)];
	return Out;
}
