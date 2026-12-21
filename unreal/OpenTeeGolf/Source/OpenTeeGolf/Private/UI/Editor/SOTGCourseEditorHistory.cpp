// The course editor's Versions tab (see SOTGCourseEditor.h; the web editor's public/js/history-panel.js,
// the helper's lib/history.js and /api/courses/<id>/history). Every save keeps the course as it then
// is; here the player sees each version - when, what it changed, the space it takes - compares any two
// with the differences marked on the map, goes back to one, or deletes them.
//
// Going back changes the saved course, not the one open here, so it isn't done over changes not saved;
// the editor then loads the course again and puts it in the game. The course as it was before going
// back is kept as a version too.

#include "UI/Editor/SOTGCourseEditor.h"

#include "UI/OTGUi.h"
#include "HAL/PlatformApplicationMisc.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Misc/CommandLine.h"
#include "Serialization/JsonWriter.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

#include "UI/Editor/SOTGEditorShared.h"

namespace
{
	constexpr int32 HistShown = 12;   // (versions listed till Show all is pressed)
	constexpr int32 HistRows = 40;    // (differences of one group listed; all are marked on the map)

	// (a version's time, here: Dec 20, 2026 3:20 PM)
	FString HistWhen(const FString& Iso)
	{
		FDateTime T;
		if (!FDateTime::ParseIso8601(*Iso, T)) return Iso;
		T += FDateTime::Now() - FDateTime::UtcNow();
		static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
		return FString::Printf(TEXT("%s %d, %d %d:%02d %s"), Months[T.GetMonth() - 1], T.GetDay(), T.GetYear(), T.GetHour12(), T.GetMinute(), T.IsMorning() ? TEXT("AM") : TEXT("PM"));
	}
	FString HistSize(double Bytes)
	{
		if (Bytes < 1024) return FString::Printf(TEXT("%.0f bytes"), Bytes);
		if (Bytes < 1024 * 1024) return FString::Printf(TEXT("%.*f KB"), Bytes < 10240 ? 1 : 0, Bytes / 1024);
		return FString::Printf(TEXT("%.1f MB"), Bytes / (1024.0 * 1024));
	}
	FString HistWhat(const SOTGCourseEditor::FHistVersion& V)
	{
		if (V.Kind == TEXT("first")) return TEXT("The course before versions were kept");
		if (V.Kind == TEXT("assistant")) return TEXT("Changed by ") + (V.By.IsEmpty() ? FString(TEXT("your AI assistant")) : V.By);
		if (V.Kind == TEXT("takeback")) return TEXT("AI assistant's changes taken back");
		if (V.Kind == TEXT("update")) return TEXT("Updated from the map");
		if (V.Kind == TEXT("restore")) return TEXT("Went back to ") + HistWhen(V.Note);
		if (V.Kind == TEXT("designers")) return TEXT("Changed with the designers");
		if (V.Kind == TEXT("other")) return TEXT("Changed outside a save");
		return TEXT("Saved");
	}
	TSharedRef<STextBlock> HistText(const FString& S, int32 Size, const FSlateColor& C, bool bBold = false, float Wrap = 390.f)
	{
		return SNew(STextBlock).Font(bBold ? Font(Size, "Bold") : Font(Size)).ColorAndOpacity(C).WrapTextAt(Wrap).Text(FText::FromString(S));
	}
	void HistPoints(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, TArray<FVector2D>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if (!O->TryGetArrayField(Key, L)) return;
		for (const TSharedPtr<FJsonValue>& Q : *L)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (Q.IsValid() && Q->TryGetArray(A) && A->Num() >= 2) Out.Add(FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber()));
		}
	}
}

FLinearColor SOTGCourseEditor::HistColour(const FString& What)
{
	return What == TEXT("added") ? FLinearColor(0.30f, 0.95f, 0.42f, 1.f) : What == TEXT("removed") ? FLinearColor(1.f, 0.35f, 0.28f, 1.f) : FLinearColor(1.f, 0.82f, 0.29f, 1.f);
}

// One request to /history: what went wrong said in the top bar, bHistBusy while it runs
void SOTGCourseEditor::HistCall(const FString& Verb, const FString& Path, const TSharedPtr<FJsonObject>& Body, TFunction<void(TSharedPtr<FJsonObject>)> Then)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H) return;
	FString Text;
	if (Body.IsValid()) FJsonSerializer::Serialize(Body.ToSharedRef(), TJsonWriterFactory<>::Create(&Text));
	else if (Verb == TEXT("POST")) Text = TEXT("{}");
	bHistBusy = true;
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->Request(Verb, FString::Printf(TEXT("/api/courses/%s/history%s"), *Id, *Path), Text, [Weak, Then](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		Self->bHistBusy = false;
		const TSharedPtr<FJsonObject> O = J.IsValid() && J->Type == EJson::Object ? J->AsObject() : nullptr;
		if (Code == 200 && O.IsValid()) { if (Then) Then(O); return; }
		FString Why;
		if (O.IsValid()) O->TryGetStringField(TEXT("error"), Why);
		Self->HistError = Why.IsEmpty() ? FString::Printf(TEXT("The course helper couldn't do that (%d)"), Code) : Why;
		Self->Status = Self->HistError;
		Self->Changed();
	});
}

// The list asked for again. The course as it is now is kept first if no version has it: the forests,
// grass biomes and turf picked here are saved as they're picked, and the designers save in a round
void SOTGCourseEditor::HistRefresh()
{
	bHistKnown = true;
	HistError.Reset();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	HistCall(TEXT("POST"), TEXT("/check"), nullptr, [Weak](TSharedPtr<FJsonObject>) {
		TSharedPtr<SOTGCourseEditor> S = Weak.Pin();
		if (!S.IsValid()) return;
		S->HistCall(TEXT("GET"), FString(), nullptr, [Weak](TSharedPtr<FJsonObject> O) {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->HistVersions.Reset();
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (O->TryGetArrayField(TEXT("versions"), L))
				for (const TSharedPtr<FJsonValue>& Q : *L)
				{
					const TSharedPtr<FJsonObject> Vo = Q.IsValid() && Q->Type == EJson::Object ? Q->AsObject() : nullptr;
					if (!Vo.IsValid()) continue;
					FHistVersion V;
					Vo->TryGetStringField(TEXT("id"), V.Id);
					Vo->TryGetStringField(TEXT("at"), V.At);
					Vo->TryGetStringField(TEXT("kind"), V.Kind);
					Vo->TryGetStringField(TEXT("by"), V.By);
					Vo->TryGetStringField(TEXT("note"), V.Note);
					Vo->TryGetStringArrayField(TEXT("did"), V.Did);
					Vo->TryGetNumberField(TEXT("own"), V.Bytes);
					Vo->TryGetBoolField(TEXT("current"), V.bCurrent);
					Vo->TryGetBoolField(TEXT("moved"), V.bMoved);
					Self->HistVersions.Add(MoveTemp(V));
				}
			O->TryGetNumberField(TEXT("bytes"), Self->HistBytes);
			const TSharedPtr<FJsonObject>* All = nullptr;
			if (O->TryGetObjectField(TEXT("all"), All)) { (*All)->TryGetNumberField(TEXT("bytes"), Self->HistAllBytes); (*All)->TryGetNumberField(TEXT("courses"), Self->HistCourses); }
			Self->bHistLoaded = true;
			auto Has = [&](const FString& Which) { return Self->HistVersions.ContainsByPredicate([&](const FHistVersion& V) { return V.Id == Which; }); };
			if (!Has(Self->HistA)) Self->HistA = Self->HistVersions.Num() > 1 ? Self->HistVersions[1].Id : FString();
			if (Self->HistB != TEXT("now") && !Has(Self->HistB)) Self->HistB = TEXT("now");
			Self->Changed();
		});
	});
}

void SOTGCourseEditor::HistClear()
{
	HistGroups.Reset();
	HistOpen.Reset();
	HistPicked.Reset();
	HistSaid.Reset();
	HistUnder.Reset();
}

void SOTGCourseEditor::HistCompare(const FString& A, const FString& B, const FString& Under)
{
	if (A.IsEmpty() || bHistBusy) return;
	HistA = A; HistB = B;
	HistClear();
	HistUnder = Under;
	HistError.Reset();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	HistCall(TEXT("GET"), FString::Printf(TEXT("/compare?a=%s&b=%s"), *A, *B), nullptr, [Weak](TSharedPtr<FJsonObject> O) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		int32 N = 0;
		O->TryGetNumberField(TEXT("n"), N);
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if (O->TryGetArrayField(TEXT("groups"), L))
			for (const TSharedPtr<FJsonValue>& Q : *L)
			{
				const TSharedPtr<FJsonObject> Go = Q.IsValid() && Q->Type == EJson::Object ? Q->AsObject() : nullptr;
				if (!Go.IsValid()) continue;
				FHistGroup G;
				Go->TryGetStringField(TEXT("title"), G.Title);
				Go->TryGetStringField(TEXT("text"), G.Text);
				Go->TryGetNumberField(TEXT("n"), G.Count);
				const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
				if (Go->TryGetArrayField(TEXT("items"), Items))
					for (const TSharedPtr<FJsonValue>& Iv : *Items)
					{
						const TSharedPtr<FJsonObject> Io = Iv.IsValid() && Iv->Type == EJson::Object ? Iv->AsObject() : nullptr;
						if (!Io.IsValid()) continue;
						FHistItem I;
						Io->TryGetStringField(TEXT("what"), I.What);
						Io->TryGetStringField(TEXT("text"), I.Text);
						Io->TryGetNumberField(TEXT("r"), I.R);
						Io->TryGetBoolField(TEXT("line"), I.bLine);
						double X = 0, Z = 0;
						if (Io->TryGetNumberField(TEXT("x"), X) && Io->TryGetNumberField(TEXT("z"), Z)) { I.bAt = true; I.P = FVector2D(X, Z); }
						HistPoints(Io, TEXT("pts"), I.Pts);
						HistPoints(Io, TEXT("was"), I.Was);
						const TArray<TSharedPtr<FJsonValue>>* From = nullptr;
						if (Io->TryGetArrayField(TEXT("from"), From) && From->Num() >= 2) { I.bFrom = true; I.From = FVector2D((*From)[0]->AsNumber(), (*From)[1]->AsNumber()); }
						G.Items.Add(MoveTemp(I));
					}
				Self->HistGroups.Add(MoveTemp(G));
			}
		Self->HistSaid = !N ? FString(TEXT("No differences between them.")) : FString::Printf(TEXT("%d difference%s"), N, N == 1 ? TEXT("") : TEXT("s"));
		Self->Changed();
	});
}

void SOTGCourseEditor::HistShow(const FHistItem& I, const FString& Key)
{
	HistPicked = Key;
	if (I.bAt && Canvas.IsValid())
	{
		TArray<FVector2D> P = I.Pts;
		P.Append(I.Was);
		if (I.bFrom) P.Add(I.From);
		if (P.Num() >= 2) { P.Add(I.P); Canvas->Fit(P, 40); }
		else Canvas->Fit({ I.P }, FMath::Max(40.0, I.R * 2.5));
	}
	Changed();
}

// (false, and why in the top bar: going back changes the saved course and rebuilds the game's)
bool SOTGCourseEditor::HistCanGoBack()
{
	if (bDirty) Status = TEXT("Save your own changes first (they're kept as a version too), or Undo them: going back changes the saved course.");
	else if (bQuicking || bExporting) Status = TEXT("The course is still being put in the game: go back when that's done.");
	else return !bHistBusy;
	Changed();
	return false;
}

void SOTGCourseEditor::HistRestore(const FString& Which)
{
	const FHistVersion* V = HistVersions.FindByPredicate([&](const FHistVersion& Q) { return Q.Id == Which; });
	if (!V || !HistCanGoBack()) return;
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	const FString When = HistWhen(V->At);
	ShowDialog(TEXT("Go back to this version?"),
		FString::Printf(TEXT("The course goes back to how it was on %s: its holes, shapes, trees, tall grass, buildings and looks, and what was made with the designers in a round. It's put in the game straight away."), *When), {},
		{ { TEXT("Go back"), [Weak, Which, When]() {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid() || !Self->HistCanGoBack()) return;
			Self->HistDoRestore(Which, When);
		} }, { TEXT("Cancel"), nullptr } },
		TEXT("The course as it is now is kept as a version too, so you can change your mind."));
}

void SOTGCourseEditor::HistDoRestore(const FString& Which, const FString& When)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), Which);
	Status = TEXT("Going back…");
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	HistCall(TEXT("POST"), TEXT("/restore"), Body, [Weak, When](TSharedPtr<FJsonObject>) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		Self->HistClear();
		// (the designers' files are as that version had them: read again before anything here saves them)
		Self->LoadDesigns();
		Self->TurfJson.Reset();
		Self->ReloadSource(TEXT("Back to the version of ") + When, [Weak]() {
			TSharedPtr<SOTGCourseEditor> S = Weak.Pin();
			if (!S.IsValid()) return;
			S->PutRocksInGame();
			S->Quick();
		});
	});
}

// Versions deleted for good: asked twice, the button that keeps them the lit one (Which empty: all the earlier ones)
void SOTGCourseEditor::HistDelete(const FString& Which, bool bAsked)
{
	const FHistVersion* V = HistVersions.FindByPredicate([&](const FHistVersion& Q) { return Q.Id == Which; });
	if (bHistBusy || (!V && !Which.IsEmpty())) return;
	TArray<FString> Lines;
	int32 N = 0;
	for (const FHistVersion& Q : HistVersions)
		if (Which.IsEmpty() ? !Q.bCurrent : Q.Id == Which) { N++; if (Lines.Num() < 12) Lines.Add(HistWhen(Q.At) + TEXT("  ") + HistWhat(Q)); }
	if (!N) return;
	if (N > Lines.Num()) Lines.Add(FString::Printf(TEXT("... and %d more"), N - Lines.Num()));
	const bool bOne = N == 1;
	const FString These = bOne ? FString(TEXT("this version")) : FString::Printf(TEXT("these %d versions"), N);
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	if (bAsked)
	{
		ShowDialog(TEXT("Are you absolutely sure?"), FString::Printf(TEXT("Deleting %s can't be undone."), *These), Lines,
			{ { bOne ? TEXT("Keep it") : TEXT("Keep them"), nullptr }, { bOne ? FString(TEXT("Yes, delete it for good")) : FString::Printf(TEXT("Yes, delete all %d for good"), N), [Weak, Which]() {
				if (TSharedPtr<SOTGCourseEditor> S = Weak.Pin()) S->HistDoDelete(Which);
			} } });
		return;
	}
	ShowDialog(FString::Printf(TEXT("Delete %s?"), *These),
		FString::Printf(TEXT("You won't be able to go back to %s or compare with %s again. The course itself doesn't change."), bOne ? TEXT("it") : TEXT("them"), bOne ? TEXT("it") : TEXT("them")), Lines,
		{ { bOne ? TEXT("Keep it") : TEXT("Keep them"), nullptr }, { TEXT("Delete…"), [Weak, Which]() {
			if (TSharedPtr<SOTGCourseEditor> Self = Weak.Pin()) Self->HistDelete(Which, true);
		} } });
}

void SOTGCourseEditor::HistDoDelete(const FString& Which)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	// (the very ones the player was shown, not whatever is there by now)
	TArray<TSharedPtr<FJsonValue>> Ids;
	for (const FHistVersion& Q : HistVersions) if (Which.IsEmpty() ? !Q.bCurrent : Q.Id == Which) Ids.Add(MakeShared<FJsonValueString>(Q.Id));
	Body->SetArrayField(TEXT("ids"), Ids);
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	HistCall(TEXT("POST"), TEXT("/delete"), Body, [Weak](TSharedPtr<FJsonObject> O) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		int32 N = 0;
		double Freed = 0;
		O->TryGetNumberField(TEXT("deleted"), N);
		O->TryGetNumberField(TEXT("freed"), Freed);
		Self->Status = FString::Printf(TEXT("%d version%s deleted: %s freed."), N, N == 1 ? TEXT("") : TEXT("s"), *HistSize(Freed));
		Self->HistClear();
		Self->HistRefresh();
		Self->Changed();
	});
}

TSharedRef<SWidget> SOTGCourseEditor::HistoryPanel()
{
	TSharedRef<SVerticalBox> Out = SNew(SVerticalBox);
	auto Dot = [](const FLinearColor& C) -> TSharedRef<SWidget> {
		return SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(C))];
	};

	// ---- what they are, and the space they take
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Note(TEXT("Every save keeps the course as it is then, so you can go back to an earlier version or see what's different. Only the parts a save changed are stored, so each takes very little space. The aerial photo and the measured ground heights aren't kept: editing never changes them."))];
	if (!HistError.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[HistText(HistError, 12, FSlateColor(Warn), true)];
	if (!bHistLoaded)
	{
		if (HistError.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[HistText(TEXT("Loading…"), 12, FSlateColor(Ink))];
		return Section(TEXT("Earlier versions"), V);
	}
	const int32 Total = HistVersions.Num(), Older = HistVersions.FilterByPredicate([](const FHistVersion& Q) { return !Q.bCurrent; }).Num();
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Row(TEXT("This course"), HistText(FString::Printf(TEXT("%d version%s, %s in all"), Total, Total == 1 ? TEXT("") : TEXT("s"), *HistSize(HistBytes)), 13, FSlateColor(Ink), true, 280.f))];
	V->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[Row(TEXT("All your courses"), HistText(FString::Printf(TEXT("%s, %d course%s"), *HistSize(HistAllBytes), HistCourses, HistCourses == 1 ? TEXT("") : TEXT("s")), 13, FSlateColor(Ink), false, 280.f))];
	if (Older > 0) V->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 10, 0, 0)[Button(TEXT("Delete all the earlier versions…"), [this]() { HistDelete(FString()); }, 12)];
	Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Earlier versions"), V)];

	// (what a comparison found: in the Compare box, or under the version whose button it was)
	auto Results = [&](const TSharedRef<SVerticalBox>& C) {
		if (!HistSaid.IsEmpty()) C->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[HistText(HistSaid, 13, FSlateColor(Ink), true)];
		if (HistGroups.Num())
		{
			C->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Check(TEXT("Mark them on the map"), bHistMarks, [this](bool b) { bHistMarks = b; Changed(); })];
			TSharedRef<SWrapBox> Key = SNew(SWrapBox).UseAllottedSize(true);
			for (const TPair<const TCHAR*, const TCHAR*>& K : { TPair<const TCHAR*, const TCHAR*>(TEXT("added"), TEXT("Added")), TPair<const TCHAR*, const TCHAR*>(TEXT("changed"), TEXT("Changed (dashed: as it was)")), TPair<const TCHAR*, const TCHAR*>(TEXT("removed"), TEXT("Taken out")) })
				Key->AddSlot().Padding(0, 0, 12, 0)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)[Dot(HistColour(K.Key))] + SHorizontalBox::Slot().AutoWidth()[HistText(K.Value, 11, FSlateColor(Soft))]];
			C->AddSlot().AutoHeight().Padding(0, 2, 0, 4)[Key];
		}
		for (int32 g = 0; g < HistGroups.Num(); g++)
		{
			const FHistGroup& G = HistGroups[g];
			const bool bOpen = HistOpen.Contains(G.Title);
			const FString Title = G.Title;
			C->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Button(bOpen ? TEXT("−") : TEXT("+"), [this, Title]() { if (!HistOpen.Remove(Title)) HistOpen.Add(Title); Changed(); }, 12)]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[HistText(G.Title + TEXT(": ") + G.Text, 12, FSlateColor(Ink), false, 340.f)]
			];
			if (!bOpen) continue;
			for (int32 k = 0; k < FMath::Min(G.Items.Num(), HistRows); k++)
			{
				const FHistItem& I = G.Items[k];
				const FString Mark = FString::Printf(TEXT("%d:%d"), g, k);
				TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(36, 0, 6, 0)[Dot(HistColour(I.What))]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[HistText(I.Text, 12, FSlateColor(HistPicked == Mark ? Gold : Ink), false, 270.f)];
				if (I.bAt) R->AddSlot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Show"), [this, g, k, Mark]() {
					if (HistGroups.IsValidIndex(g) && HistGroups[g].Items.IsValidIndex(k)) { const FHistItem It = HistGroups[g].Items[k]; HistShow(It, Mark); }
				}, 11, HistPicked == Mark)];
				C->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[R];
			}
			if (G.Count > HistRows) C->AddSlot().AutoHeight().Padding(36, 3, 0, 0)[Note(FString::Printf(TEXT("… and %d more, marked on the map"), G.Count - HistRows))];
		}
	};

	// ---- two compared
	if (Total > 1)
	{
		TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
		TArray<FString> From, To = { TEXT("now") };
		for (const FHistVersion& Q : HistVersions) { From.Add(Q.Id); To.Add(Q.Id); }
		const TArray<FHistVersion> Copy = HistVersions;
		auto Name = [Copy](const FString& K) {
			if (K == TEXT("now")) return FString(TEXT("The course now"));
			const FHistVersion* Q = Copy.FindByPredicate([&](const FHistVersion& X) { return X.Id == K; });
			return Q ? HistWhen(Q->At) + TEXT("  ") + (Q->bCurrent ? FString(TEXT("(now)")) : HistWhat(*Q)) : FString();
		};
		C->AddSlot().AutoHeight()[Row(TEXT("From"), Dropdown(From, HistA, Name, [this](const FString& K) { if (K == HistA) return; HistA = K; HistClear(); Changed(); }), 60)];
		C->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Row(TEXT("To"), Dropdown(To, HistB, Name, [this](const FString& K) { if (K == HistB) return; HistB = K; HistClear(); Changed(); }), 60)];
		C->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 8, 0, 0)[Button(TEXT("Compare"), [this]() { HistCompare(HistA, HistB); }, 12, true)];
		if (HistB == TEXT("now") && bDirty) C->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Note(TEXT("The course as last saved: your changes since aren't in it yet."))];
		if (HistUnder.IsEmpty()) Results(C);
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Compare"), C)];
	}

	// ---- the versions, newest first
	TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
	if (!Total) L->AddSlot().AutoHeight()[Note(TEXT("None yet: the next Save keeps the first."))];
	const int32 Shown = bHistAll ? Total : FMath::Min(Total, HistShown);
	for (int32 i = 0; i < Shown; i++)
	{
		const FHistVersion& Q = HistVersions[i];
		const FString Which = Q.Id;
		TSharedRef<SVerticalBox> B = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[HistText(HistWhen(Q.At), 13, FSlateColor(Q.bCurrent ? Gold : Ink), true, 280.f)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[HistText(HistSize(Q.Bytes), 12, FSlateColor(Soft))]
			]
			+ SVerticalBox::Slot().AutoHeight()[HistText(HistWhat(Q) + (Q.bCurrent ? TEXT("  -  the course now") : TEXT("")), 12, FSlateColor(Soft))];
		if (Q.Kind == TEXT("assistant") && !Q.Note.IsEmpty()) B->AddSlot().AutoHeight()[HistText(Q.Note, 12, FSlateColor(Soft))];
		for (int32 k = 0; k < FMath::Min(3, Q.Did.Num()); k++) B->AddSlot().AutoHeight().Padding(8, 1, 0, 0)[HistText(TEXT("-  ") + Q.Did[k], 12, FSlateColor(Ink), false, 370.f)];
		if (Q.Did.Num() > 3) B->AddSlot().AutoHeight().Padding(8, 1, 0, 0)[HistText(FString::Printf(TEXT("-  and %d more"), Q.Did.Num() - 3), 12, FSlateColor(Soft))];
		if (Q.bMoved) B->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Note(TEXT("The course has been built again round another point on the map since, so this one can't be used."))];
		if (!Q.bCurrent)
		{
			const bool bHere = HistUnder == Which && !HistSaid.IsEmpty();
			TSharedRef<SHorizontalBox> Do = SNew(SHorizontalBox);
			if (!Q.bMoved)
			{
				Do->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(bHere ? TEXT("Hide") : TEXT("Compare with now"), [this, Which, bHere]() { if (bHere) { HistClear(); Changed(); } else HistCompare(Which, TEXT("now"), Which); }, 11, bHere)];
				Do->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Go back to this"), [this, Which]() { HistRestore(Which); }, 11)];
			}
			Do->AddSlot().AutoWidth()[Button(TEXT("Delete…"), [this, Which]() { HistDelete(Which); }, 11)];
			B->AddSlot().AutoHeight().Padding(0, 5, 0, 0)[Do];
			if (bHere)
			{
				TSharedRef<SVerticalBox> F = SNew(SVerticalBox);
				Results(F);
				B->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[F];
			}
		}
		L->AddSlot().AutoHeight().Padding(0, i ? 12 : 0, 0, 0)[B];
	}
	if (Shown < Total) L->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 12, 0, 0)[Button(FString::Printf(TEXT("Show all %d"), Total), [this]() { bHistAll = true; Changed(); }, 12)];
	if (Total) L->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Note(TEXT("The size beside each is what deleting it alone frees. What it shares with other versions stays while one of them needs it."))];
	Out->AddSlot().AutoHeight()[Section(TEXT("Versions"), L)];
	return Out;
}

// (-editortesthistory: the list, the oldest version compared with now and its first difference shown, and
// both of delete's questions, a shot of each, nothing deleted. With -editortestgoback too: a change saved,
// the version before gone back to, and one deleted - run it on a copy of a course)
bool SOTGCourseEditor::HistTestStep()
{
	if (HistTest < 0) return false;
	auto Shot = [](const TCHAR* N) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
	const double Now = FPlatformTime::Seconds();
	static FString StepSaid;
	if (bQuicking && QuickStep != StepSaid) { StepSaid = QuickStep; UE_LOG(LogTemp, Display, TEXT("editortest: history: %.1f s: %s"), Now - QuickStart, *QuickStep); }
	if (Now < HistTestAt || bHistBusy || bQuicking || bExporting) return true;
	HistTestAt = Now + 2;
	const bool bGo = FParse::Param(FCommandLine::Get(), TEXT("editortestgoback"));
	auto Say = [this](const TCHAR* What) { UE_LOG(LogTemp, Display, TEXT("editortest: history: %s: %d versions, %s, %d shapes, stimp %.1f, dirty %d; %s"), What, HistVersions.Num(), *HistSize(HistBytes), Src.Shapes.Num(), Src.Stimp, bDirty ? 1 : 0, *Status); };
	switch (HistTest++)
	{
	case 0: Tab = HistoryTab; bHistKnown = false; Changed(); break;
	case 1:
		Say(TEXT("opened"));
		if (bGo)
		{
			Change();
			Src.Stimp += 1;
			const int32 At = Src.Shapes.IndexOfByPredicate([](const FOTGSourceShape& S) { return S.Kind == TEXT("bunker") && !S.bInner; });
			if (At != INDEX_NONE) { for (FVector2D& P : Src.Shapes[At].Pts) P += FVector2D(6, 0); }
			Changed();
			Save(0);
			HistTestAt = Now + 5;
		}
		break;
	case 2: if (bGo) { Say(TEXT("saved")); bHistKnown = false; Changed(); } break;
	case 3: Say(TEXT("listed")); Shot(TEXT("editor_history")); break;
	case 4: if (HistVersions.Num() > 1) { if (SideScroll.IsValid()) SideScroll->ScrollToEnd(); HistCompare(HistVersions.Last().Id, TEXT("now"), HistVersions.Last().Id); } break;
	case 5:
		UE_LOG(LogTemp, Display, TEXT("editortest: history: compared: %s"), *HistSaid);
		for (int32 g = 0; g < HistGroups.Num(); g++) UE_LOG(LogTemp, Display, TEXT("editortest: history:   %s: %s"), *HistGroups[g].Title, *HistGroups[g].Text);
		for (int32 g = HistGroups.Num() - 1; g >= 0; g--)
			if (HistGroups[g].Items.Num() && HistGroups[g].Items[0].Pts.Num()) { HistOpen.Add(HistGroups[g].Title); const FHistItem I = HistGroups[g].Items[0]; HistShow(I, FString::Printf(TEXT("%d:0"), g)); break; }
		break;
	case 6: Shot(TEXT("editor_history_compare")); break;
	case 7: if (HistVersions.Num() > 1) HistDelete(HistVersions.Last().Id); break;
	case 8: Shot(TEXT("editor_history_delete")); break;
	case 9: HideDialog(); if (HistVersions.Num() > 1) HistRestore(HistVersions[1].Id); break;
	case 10: Shot(TEXT("editor_history_goback")); break;
	case 11: HideDialog(); if (bGo && HistVersions.Num() > 1) { HistDoRestore(HistVersions[1].Id, HistWhen(HistVersions[1].At)); HistTestAt = Now + 5; } break;
	case 12: Say(TEXT("gone back")); bHistKnown = false; Changed(); break;
	case 13: Say(TEXT("listed")); Shot(TEXT("editor_history_after")); break;
	case 14: HistDelete(TEXT(""), true); break;
	case 15: Shot(TEXT("editor_history_sure")); break;
	case 16: HideDialog(); if (bGo && HistVersions.Num() > 1) HistDoDelete(HistVersions.Last().Id); break;
	case 17: Say(TEXT("deleted one")); break;
	default: HistTest = -1; FPlatformMisc::RequestExit(false, TEXT("editortest")); return true;
	}
	return true;
}
