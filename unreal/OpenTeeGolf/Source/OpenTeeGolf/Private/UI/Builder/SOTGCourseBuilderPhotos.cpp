// The course builder's aerial photo picker (see SOTGCourseBuilder.h): a built course's aerial
// photos from every source, as the helper downloaded and scored them (lib/imagery.js: clarity -
// haze and cloud - sharpness and natural colour), side by side, the one in use marked. A click on
// another puts it in use (the helper keeps every source's photo, so nothing is downloaded again)
// and, for a course in the game, gets it ready for the game again so its photo.jpg is the new one.

#include "UI/Builder/SOTGCourseBuilder.h"

#include "UI/OTGUi.h"
#include "Course/OTGTextures.h"
#include "App/OTGHelperSubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Engine/Texture2D.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Notifications/SProgressBar.h"

using namespace otg::ui;

namespace
{
	FString Signed(double V) { return FString::Printf(TEXT("%s%.1f"), V > 0 ? TEXT("+") : TEXT(""), V); }
}

void SOTGCourseBuilder::ReadPhotos(const TSharedPtr<FJsonObject>& O)
{
	Photos.Reset();
	PhotoPick = O->GetStringField(TEXT("pick"));
	O->TryGetStringField(TEXT("attribution"), PhotoAttribution);
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!O->TryGetArrayField(TEXT("candidates"), List)) return;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> C = V->AsObject();
		if (!C.IsValid()) continue;
		FPhotoChoice P;
		P.Provider = C->GetStringField(TEXT("provider"));
		P.Name = C->GetStringField(TEXT("name"));
		C->TryGetStringField(TEXT("error"), P.Error);
		C->TryGetStringField(TEXT("thumbFile"), P.ThumbFile);
		double A = 1;
		if (C->TryGetNumberField(TEXT("thumbAspect"), A) && A > 0.2 && A < 5) P.Aspect = float(A);
		C->TryGetBoolField(TEXT("inUse"), P.bInUse);
		C->TryGetBoolField(TEXT("best"), P.bBest);
		C->TryGetBoolField(TEXT("downloaded"), P.bDownloaded);
		C->TryGetBoolField(TEXT("none"), P.bNone);
		const TSharedPtr<FJsonObject>* S = nullptr;
		if (C->TryGetObjectField(TEXT("scores"), S) && S->IsValid())
		{
			P.bScored = true;
			(*S)->TryGetNumberField(TEXT("clarity"), P.Clarity);
			(*S)->TryGetNumberField(TEXT("sharpPts"), P.Sharp);
			(*S)->TryGetNumberField(TEXT("colour"), P.Colour);
			(*S)->TryGetNumberField(TEXT("total"), P.Total);
		}
		// (its preview: a small picture of the whole course the helper keeps)
		if (!P.ThumbFile.IsEmpty())
			if (UTexture2D* T = otg::LoadTexture(P.ThumbFile, otg::ETexKind::Photo, 512, GetTransientPackage()))
			{
				P.Tex.Reset(T);
				P.Brush = MakeShared<FSlateBrush>();
				P.Brush->SetResourceObject(T);
				P.Brush->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
			}
		Photos.Add(MoveTemp(P));
	}
}

void SOTGCourseBuilder::LoadPhotos(const FString& CourseId)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || !H->Available()) return;
	PhotosFor = CourseId;
	bPhotosLoading = true;
	bPhotosFailed = false;
	Photos.Reset();
	PhotoStatus.Empty();
	TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	H->Get(TEXT("/api/courses/") + CourseId + TEXT("/imagery"), [Weak, CourseId](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
		if (!Self.IsValid() || Self->PhotosFor != CourseId) return;
		Self->bPhotosLoading = false;
		const TSharedPtr<FJsonObject> O = J.IsValid() ? J->AsObject() : nullptr;
		FString Err;
		if (Code != 200 || !O.IsValid()) { Self->bPhotosFailed = true; Self->PhotoStatus = O.IsValid() && O->TryGetStringField(TEXT("error"), Err) ? Err : FString(TEXT("The course helper didn't answer")); }
		else Self->ReadPhotos(O);
		Self->Rebuild();
	});
}

void SOTGCourseBuilder::ChoosePhoto(const FString& Provider)
{
	UOTGHelperSubsystem* H = Helper();
	const FString Id = PhotosFor;
	if (!H || Id.IsEmpty() || !PhotoBusy.IsEmpty()) return;
	PhotoBusy = Provider;
	PhotoStatus.Empty();
	const FBuilt* B = Built.FindByPredicate([&](const FBuilt& X) { return X.Id == Id; });
	const bool bInGame = B && B->bInGame;
	TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	H->Request(TEXT("POST"), TEXT("/api/courses/") + Id + TEXT("/imagery"), FString::Printf(TEXT("{\"provider\":\"%s\"}"), *Provider),
		[Weak, Id, bInGame](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->PhotoBusy.Empty();
			const TSharedPtr<FJsonObject> O = J.IsValid() ? J->AsObject() : nullptr;
			FString Err;
			if (Code != 200 || !O.IsValid())
				Self->PhotoStatus = TEXT("Couldn't change it: ") + (O.IsValid() && O->TryGetStringField(TEXT("error"), Err) ? Err : FString(TEXT("the course helper didn't answer")));
			else if (Self->PhotosFor == Id)
			{
				Self->ReadPhotos(O);
				// (the game's copy - photo.jpg and what's made from it - comes from the export)
				if (bInGame)
				{
					if (UOTGHelperSubsystem* H2 = Self->Helper()) H2->Export(Id);
					Self->PhotoStatus = TEXT("Getting it ready for the game again with this photo (a few minutes: it's in the queue below).");
				}
				else Self->PhotoStatus = TEXT("It gets this photo when you put it in the game.");
			}
			Self->Rebuild();
		});
	Rebuild();
}

TSharedRef<SWidget> SOTGCourseBuilder::PhotoPicker(const FString& CourseId, bool bInGame)
{
	if (PhotosFor != CourseId && !bPhotosLoading) LoadPhotos(CourseId);
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("Aerial photo"), 14, Gold, "Bold")];
	if (bPhotosLoading)
	{
		V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
			.Text(FText::FromString(TEXT("Comparing the aerial photos of each source (clarity, sharpness, colour)…")))];
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SBox).HeightOverride(6)[SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))]];
		return V;
	}
	if (bPhotosFailed || !Photos.Num())
	{
		V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
			.Text(FText::FromString(PhotoStatus.IsEmpty() ? FString(TEXT("No aerial photos yet: they're downloaded when it's put in the game.")) : PhotoStatus))];
		return V;
	}
	const bool bMany = Photos.Num() > 1;
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400).Text(FText::FromString(
		bMany ? FString::Printf(TEXT("Each source's photo of the course, scored for clarity (haze, cloud), sharpness and natural colour. %s Click another to use it."),
			PhotoPick == TEXT("user") ? TEXT("You picked the one in use.") : TEXT("The best-scoring one is in use."))
		: FString(TEXT("Only one source has aerial photos here.")))) ];
	// (the photos side by side, as a thumbnail list: the one in use lit)
	const float W = bMany ? FMath::Min(120.f, (370.f - 8.f * (Photos.Num() - 1)) / Photos.Num()) : 200.f;
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FPhotoChoice& P : Photos)
	{
		const FString Prov = P.Provider;
		const float H = FMath::Clamp(W / P.Aspect, W * 0.6f, W * 1.4f);
		const FString Tip = P.bScored
			? FString::Printf(TEXT("%s\nClarity %s · Sharpness %s · Colour %s · Score %.1f\n%s"), *P.Name, *Signed(P.Clarity), *Signed(P.Sharp), *Signed(P.Colour), P.Total,
				P.bDownloaded ? TEXT("Downloaded") : TEXT("Downloaded when picked"))
			: P.Name + TEXT("\n") + (P.Error.IsEmpty() ? FString(TEXT("Not scored")) : P.Error);
		const bool bCan = !P.bInUse && PhotoBusy.IsEmpty() && !(P.bNone && !P.bDownloaded);
		TSharedRef<SWidget> Pic = P.Brush.IsValid()
			? StaticCastSharedRef<SWidget>(SNew(SImage).Image(P.Brush.Get()))
			: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.6f)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(TEXT("No preview"), 10, Soft)]);
		const FString Under = PhotoBusy == Prov ? FString(TEXT("Switching…"))
			: P.bInUse ? (PhotoPick == TEXT("user") ? FString(TEXT("In use (your pick)")) : FString(TEXT("In use")))
			: P.bScored ? FString::Printf(TEXT("Score %.0f%s"), P.Total, P.bBest && bMany ? TEXT(" · best") : TEXT(""))
			: FString(TEXT("No score"));
		Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)
		[
			SNew(SButton).ButtonStyle(&ButtonStyle(P.bInUse)).ContentPadding(FMargin(3)).IsEnabled(bCan || P.bInUse)
			.ToolTipText(FText::FromString(Tip))
			.OnClicked_Lambda([this, Prov, bCan]() { if (bCan) ChoosePhoto(Prov); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(W).HeightOverride(H)[Pic]]
				+ SVerticalBox::Slot().AutoHeight().Padding(2, 3, 2, 0)[SNew(STextBlock).Font(Font(10, "Bold")).ColorAndOpacity(Ink).WrapTextAt(W - 4).Text(FText::FromString(P.Name))]
				+ SVerticalBox::Slot().AutoHeight().Padding(2, 0, 2, 2)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(P.bInUse ? Green : Soft).WrapTextAt(W - 4).Text(FText::FromString(Under))]
			]
		];
	}
	V->AddSlot().AutoHeight()[Row];
	// the scores, for the one in use and the best (the tooltips have each)
	for (const FPhotoChoice& P : Photos)
		if (P.bScored && (P.bInUse || (P.bBest && bMany)))
			V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Soft).WrapTextAt(400).Text(FText::FromString(FString::Printf(
				TEXT("%s: clarity %s, sharpness %s, colour %s = %.1f"), *P.Name, *Signed(P.Clarity), *Signed(P.Sharp), *Signed(P.Colour), P.Total)))];
	if (bMany && PhotoPick == TEXT("user"))
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)[Button(TEXT("Back to the best-scoring one"), [this]() { ChoosePhoto(TEXT("auto")); }, 11)];
	if (!PhotoAttribution.IsEmpty())
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Soft).WrapTextAt(400).Text(FText::FromString(PhotoAttribution))];
	if (!PhotoStatus.IsEmpty())
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(11, "Bold")).ColorAndOpacity(PhotoStatus.StartsWith(TEXT("Couldn't")) ? Warn : Green).WrapTextAt(400).Text(FText::FromString(PhotoStatus))];
	else if (bMany && !bInGame)
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Soft).WrapTextAt(400).Text(FText::FromString(TEXT("The course gets the photo in use when it's put in the game.")))];
	return V;
}
