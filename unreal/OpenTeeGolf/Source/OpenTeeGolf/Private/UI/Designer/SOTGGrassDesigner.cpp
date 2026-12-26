// See SOTGGrassDesigner.h.

#include "UI/Designer/SOTGGrassDesigner.h"
#include "UI/Designer/SOTGCourseDesigner.h"

#include "UI/OTGUi.h"
#include "App/OTGMods.h"
#include "World/OTGRuntimeCourse.h"
#include "World/OTGBiomes.h"
#include "World/OTGCourseDefaults.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"

using namespace otg::ui;

#include "UI/Designer/SOTGDesignerShared.h"

void SOTGGrassDesigner::Construct(const FArguments&)
{
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(520).MaxDesiredHeight(760)];
}

void SOTGGrassDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	Course = InCourse;
	Edit = InCourse ? InCourse->GrassKinds() : TArray<otg::FGrassKind>();
	Status.Empty();
	bUnsaved = false;
	Rebuild();
}

void SOTGGrassDesigner::SetTurf(const TMap<FString, FOTGTurfLook>& Looks)
{
	if (!Course.IsValid()) return;
	for (const FString& S : FOTGCourseTurf::TurfSlots())
	{
		const FOTGTurfLook* L = Looks.Find(S);
		Course->SetTurfLook(S, L ? *L : FOTGCourseTurf::DefaultTurfLook(S));   // (none saved: the golf turf pack's)
	}
}

TSharedRef<SWidget> SOTGGrassDesigner::TurfRow(const FString& Surface, const FString& Label)
{
	using G = otg::FGrassKind;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[FoldHead(Surface, Label, true)];
	if (!Opened.Contains(Surface)) return V;
	// its grass texture: one of the Fab grass surfaces, or the game's own
	{
		TArray<FString> Keys = { FString() };
		TMap<FString, FString> Names;
		for (const TPair<FString, FString>& T : FOTGCourseTurf::TurfTextures()) { Keys.Add(T.Key); Names.Add(T.Key, T.Value); }
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(TEXT("Grass texture"), 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				Dropdown(Keys, Course.IsValid() ? Course->TurfLook(Surface).Texture : FString(),
					[Names](const FString& K) { const FString* N = Names.Find(K); return K.IsEmpty() ? FString(TEXT("The game's own")) : N ? *N : K; },
					[this, Surface](const FString& K) {
						if (!Course.IsValid()) return;
						FOTGTurfLook L = Course->TurfLook(Surface);
						L.Texture = K;
						Course->SetTurfLook(Surface, L);
						bUnsaved = true;
						Rebuild();
					})
			]
		];
	}
	// (the colour: the fairways' - the tees take it too - and the greens')
	if (Surface != TEXT("fairway") && Surface != TEXT("green"))
	{
		// (the first cut's and the rough's: their blades' sliders colour the ground under them too - FOTGCourseTurf::TintGround)
		if (Surface == TEXT("cut1") || Surface == TEXT("rough"))
			V->AddSlot().AutoHeight().Padding(130, 2, 0, 0)[Text(Surface == TEXT("cut1") ? TEXT("Its color is with its blades: First cut, below") : TEXT("Its color is with its blades: Rough grass, below"), 11, Soft)];
		V->AddSlot().AutoHeight().Padding(130, 2, 0, 0).HAlign(HAlign_Left)
			[Button(TEXT("Game's own"), [this, Surface]() { if (Course.IsValid()) { Course->SetTurfLook(Surface, FOTGCourseTurf::DefaultTurfLook(Surface)); bUnsaved = true; Rebuild(); } }, 11)];
		return V;
	}
	auto Colour =[this, &V, Surface](const FString& Name, float Lo, float Hi, float FOTGTurfLook::* Field, TFunction<FString(float)> Fmt) {
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(Name, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([this, Surface, Lo, Hi, Field]() { return Course.IsValid() ? FMath::Clamp((Course->TurfLook(Surface).*Field - Lo) / (Hi - Lo), 0.f, 1.f) : 0.f; })
				.OnValueChanged_Lambda([this, Surface, Lo, Hi, Field](float X) {
					if (!Course.IsValid()) return;
					// (a little stickiness at its own colour, so it's easy to go back to)
					float F = Lo + (Hi - Lo) * X;
					const float Own = Field == &FOTGTurfLook::Hue ? 0.f : 1.f;
					if (FMath::Abs(F - Own) < (Hi - Lo) * 0.02f) F = Own;
					FOTGTurfLook L = Course->TurfLook(Surface);
					L.*Field = F;
					Course->SetTurfLook(Surface, L);
					bUnsaved = true;
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(140)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this, Surface, Field, Fmt]() { return FText::FromString(Course.IsValid() ? Fmt(Course->TurfLook(Surface).*Field) : FString()); })]
			]
		];
	};
	Colour(TEXT("Color"), -G::HueMax, G::HueMax, &FOTGTurfLook::Hue, [](float F) {
		const int32 D = FMath::RoundToInt(F);
		return D == 0 ? FString(TEXT("as mown")) : D < 0 ? FString::Printf(TEXT("%d° golder"), -D) : FString::Printf(TEXT("%d° bluer"), D);
	});
	Colour(TEXT("Color strength"), G::SatLo, G::SatHi, &FOTGTurfLook::Sat, [](float F) { return FMath::IsNearlyEqual(F, 1.f) ? FString(TEXT("as mown")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(F * 100)); });
	Colour(TEXT("Brightness"), G::BrightLo, G::BrightHi, &FOTGTurfLook::Bright, [](float F) { return FMath::IsNearlyEqual(F, 1.f) ? FString(TEXT("as mown")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(F * 100)); });
	V->AddSlot().AutoHeight().Padding(130, 2, 0, 0).HAlign(HAlign_Left)
		[Button(TEXT("As mown"), [this, Surface]() { if (Course.IsValid()) { Course->SetTurfLook(Surface, FOTGCourseTurf::DefaultTurfLook(Surface)); bUnsaved = true; Rebuild(); } }, 11)];
	return V;
}

// A row's head, as the Course builder's: +/- then its name, either clicked to open or fold its sliders
TSharedRef<SWidget> SOTGGrassDesigner::FoldHead(const FString& Key, const FString& Label, bool bBright)
{
	const bool bOpen = Opened.Contains(Key);
	auto Fold = [this, Key]() { if (!Opened.Remove(Key)) Opened.Add(Key); Rebuild(); return FReply::Handled(); };
	return SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder").ContentPadding(FMargin(0)).OnClicked_Lambda(Fold)
		.ToolTipText(FText::FromString(bOpen ? TEXT("Fold it away") : TEXT("Open its sliders")))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
			[SNew(SBox).WidthOverride(14)[Text(bOpen ? TEXT("\u2212") : TEXT("+"), 16, Soft, "Bold")]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Label, 14, bBright ? Ink : Soft, bBright ? "Bold" : "Regular")]
		];
}

const otg::FGrassKind* SOTGGrassDesigner::Default(const FString& Name) const
{
	return otg::FGrass::DefaultKinds().FindByPredicate([&](const otg::FGrassKind& K) { return K.Name == Name; });
}

void SOTGGrassDesigner::ApplyColours()
{
	if (!Course.IsValid()) return;
	Course->SetGrassColours(Edit);
	bUnsaved = true;
	Status = TEXT("Not saved yet");
}

void SOTGGrassDesigner::Apply()
{
	if (!Course.IsValid()) return;
	Course->SetGrassKinds(Edit);
	Edit = Course->GrassKinds();   // (with the far-off copies following)
	bUnsaved = true;
	Status = TEXT("Not saved yet");
}

TSharedRef<SWidget> SOTGGrassDesigner::KindRow(int32 I)
{
	const otg::FGrassKind& K = Edit[I];
	const otg::FGrassKind* D = Default(K.Name);
	const otg::FGrassKind Base = D ? *D : otg::FGrass::PlantKind(K.Fab.Num() ? K.Fab[0] : FString());
	const float HeightCm = Course.IsValid() ? Course->GrassHeightCm(K.Name) : 0.f;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// the kind: growing or not (a checkbox), +/- and its name to open its sliders, where it grows
	TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
	Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
	[
		SNew(SCheckBox)
		.ToolTipText(FText::FromString(TEXT("Grown on the course or not")))
		.IsChecked_Lambda([this, I]() { return Edit.IsValidIndex(I) && Edit[I].bOn ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([this, I](ECheckBoxState C) { if (Edit.IsValidIndex(I)) { Edit[I].bOn = C == ECheckBoxState::Checked; Apply(); Rebuild(); } })
	];
	Head->AddSlot().FillWidth(1).VAlign(VAlign_Center)[FoldHead(K.Name, K.Label.IsEmpty() ? K.Name : K.Label, K.bOn)];
	if (K.bEven)
	{
		// (only the rough's own grasses can move between the two)
		const bool bRough = K.Masks.Contains(TEXT("rough"));
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)
			[Button(bRough ? TEXT("Move to tall grass") : TEXT("Move to the rough"), [this, I, bRough]() { Edit[I].Masks = { bRough ? TEXT("native") : TEXT("rough") }; Apply(); Rebuild(); }, 11)];
	}
	if (K.bOn)
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Show me"), [this, I]() { if (OnShow && Edit.IsValidIndex(I)) OnShow(Edit[I].Name); }, 11)];
	if (K.bAdded)
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Remove"), [this, I]() { Edit.RemoveAt(I); Apply(); Rebuild(); }, 11)];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[Head];
	// (its blades out of a mod: they grow whatever the box says)
	if (const otg::mods::FThing* T = K.bMown || K.Name == TEXT("cut1") || K.Name == TEXT("rough") ? otg::mods::Turf(K.Name == TEXT("cut1") ? FString(TEXT("first_cut")) : K.Name) : nullptr)
		V->AddSlot().AutoHeight().Padding(18, 0, 0, 2)[Text(TEXT("Drawn with a mod's blades. To stop that, turn the mod off in Add-ons > Mods."), 11, Soft)];
	if (!K.bOn || !Opened.Contains(K.Name)) return V;

	// its numbers: sliders, the grass grown again when one is let go
	auto Slider = [this, I, &V](const FString& Label, float Lo, float Hi, TFunction<float(const otg::FGrassKind&)> Get, TFunction<void(otg::FGrassKind&, float)> Set, TFunction<FString(const otg::FGrassKind&)> Fmt) {
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([this, I, Lo, Hi, Get]() { return Edit.IsValidIndex(I) ? FMath::Clamp((Get(Edit[I]) - Lo) / (Hi - Lo), 0.f, 1.f) : 0.f; })
				.OnValueChanged_Lambda([this, I, Lo, Hi, Set](float X) { if (Edit.IsValidIndex(I)) Set(Edit[I], Lo + (Hi - Lo) * X); })
				.OnMouseCaptureEnd_Lambda([this]() { Apply(); })
				.OnControllerCaptureEnd_Lambda([this]() { Apply(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(140)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this, I, Fmt]() { return FText::FromString(Edit.IsValidIndex(I) ? Fmt(Edit[I]) : FString()); })]
			]
		];
	};
	Slider(TEXT("How many"), 0, FMath::Max(Base.Density * 3, 100.f),
		[](const otg::FGrassKind& X) { return X.Density; }, [](otg::FGrassKind& X, float F) { X.Density = FMath::RoundToFloat(F); },
		[](const otg::FGrassKind& X) { return X.Density < 1 ? FString(TEXT("none")) : FString::Printf(TEXT("%d per 100 m²"), FMath::RoundToInt(X.Density)); });
	Slider(TEXT("Height"), Mid(Base) * 0.25f, Mid(Base) * 3.f,
		[](const otg::FGrassKind& X) { return Mid(X); }, [](otg::FGrassKind& X, float F) { SetScale(X, F, Spread(X)); },
		[HeightCm, Base](const otg::FGrassKind& X) {
			return HeightCm > 0 ? FString::Printf(TEXT("about %d cm"), FMath::RoundToInt(HeightCm * Mid(X)))
				: FString::Printf(TEXT("%d%%"), FMath::RoundToInt(100 * Mid(X) / FMath::Max(0.01f, Mid(Base))));
		});
	Slider(TEXT("Height varies"), 0, 0.7f,
		[](const otg::FGrassKind& X) { return Spread(X); }, [](otg::FGrassKind& X, float F) { SetScale(X, Mid(X), F); },
		[](const otg::FGrassKind& X) { return FString::Printf(TEXT("±%d%%"), FMath::RoundToInt(100 * Spread(X))); });
	Slider(TEXT("Seen out to"), 20, FMath::Min(800.f, FMath::Max(Base.DrawTo * 2.5f, 150.f)),
		[](const otg::FGrassKind& X) { return X.DrawTo; },
		[](otg::FGrassKind& X, float F) { const float R = X.DrawTo > 0 ? X.DrawFrom / X.DrawTo : 0.7f; X.DrawTo = FMath::RoundToFloat(F); X.DrawFrom = X.DrawTo * R; },
		[](const otg::FGrassKind& X) { return FString::Printf(TEXT("%d m"), FMath::RoundToInt(X.DrawTo)); });
	// (how wide each clump spreads its blades, as tall: fuller ground for next to nothing - more of them costs
	// frame rate. A choice, so it's clear what there is)
	if (K.CanSpread())
	{
		TArray<FString> Ws = { TEXT("1"), TEXT("1.25"), TEXT("1.5"), TEXT("1.6"), TEXT("1.8"), TEXT("2"), TEXT("2.5") };
		const FString Now = FString::SanitizeFloat(FMath::RoundToFloat(K.Spread * 100) / 100, 0);
		if (!Ws.Contains(Now)) { Ws.Add(Now); Ws.Sort([](const FString& A, const FString& B) { return FCString::Atof(*A) < FCString::Atof(*B); }); }
		const float BaseSpread = Base.Spread;
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(TEXT("Clump width"), 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				Dropdown(Ws, Now,
					[BaseSpread](const FString& W) {
						const float F = FCString::Atof(*W);
						const FString L = FMath::IsNearlyEqual(F, 1.f) ? FString(TEXT("As made")) : FString::Printf(TEXT("%s times as wide"), *W);
						return FMath::IsNearlyEqual(F, BaseSpread) ? L + TEXT(" (the game's)") : L;
					},
					[this, I](const FString& W) { if (Edit.IsValidIndex(I)) { Edit[I].Spread = FCString::Atof(*W); Apply(); Rebuild(); } })
			]
		];
	}
	if (K.Name == TEXT("rough"))
		V->AddSlot().AutoHeight().Padding(130, 4, 0, 0).HAlign(HAlign_Left)
		[
			Check(TEXT("Ground under it in the blades' color"), K.bUnder, [this, I](bool bOn) { if (Edit.IsValidIndex(I)) { Edit[I].bUnder = bOn; Apply(); Rebuild(); } })
		];
	if (K.Name == TEXT("rough"))
	{
		// (its far-off copy, 80-400 m: fewer, wider blades, so the rough down the fairway is grass, not flat ground)
		TArray<FString> Fs = { TEXT("0"), TEXT("0.5"), TEXT("1"), TEXT("2"), TEXT("3") };
		const FString Now = FString::SanitizeFloat(FMath::RoundToFloat(K.FarMul * 10) / 10, 0);
		if (!Fs.Contains(Now)) { Fs.Add(Now); Fs.Sort([](const FString& A, const FString& B) { return FCString::Atof(*A) < FCString::Atof(*B); }); }
		const float BaseFar = Base.FarMul;
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(TEXT("Far off (80-400 m)"), 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				Dropdown(Fs, Now,
					[BaseFar](const FString& W) {
						const float F = FCString::Atof(*W);
						const FString L = F <= 0 ? FString(TEXT("None (flat ground)")) : F < 1 ? FString(TEXT("Light")) : F < 1.5f ? FString(TEXT("As made"))
							: F < 2.5f ? FString(TEXT("Dense (twice as many)")) : FString::Printf(TEXT("%s times as many"), *W);
						return FMath::IsNearlyEqual(F, BaseFar) ? L + TEXT(" (the game's)") : L;
					},
					[this, I](const FString& W) { if (Edit.IsValidIndex(I)) { Edit[I].FarMul = FCString::Atof(*W); Apply(); Rebuild(); } })
			]
		];
	}
	if (K.Name == TEXT("rough"))
	{
		// (how wide its blades are drawn: made 4-7 mm, a real rough's - drawn by the material, the rough grown again)
		TArray<FString> Bs = { TEXT("0.5"), TEXT("0.75"), TEXT("1"), TEXT("1.5"), TEXT("2"), TEXT("3") };
		const FString Now = FString::SanitizeFloat(FMath::RoundToFloat(K.BladeWidth * 100) / 100, 0);
		if (!Bs.Contains(Now)) { Bs.Add(Now); Bs.Sort([](const FString& A, const FString& B) { return FCString::Atof(*A) < FCString::Atof(*B); }); }
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(TEXT("Blade width"), 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				Dropdown(Bs, Now,
					[](const FString& W) {
						const float F = FCString::Atof(*W);
						const FString L = F < 0.6f ? FString(TEXT("Very fine")) : F < 0.9f ? FString(TEXT("Fine")) : F < 1.2f ? FString(TEXT("Natural"))
							: F < 1.7f ? FString(TEXT("Broad")) : F < 2.5f ? FString(TEXT("Wide")) : FString(TEXT("Very wide"));
						const FString Mm = FString::Printf(TEXT("%s, about %.1f mm"), *L, 5.5f * F);
						return FMath::IsNearlyEqual(F, 1.f) ? Mm + TEXT(" (the game's)") : Mm;
					},
					[this, I](const FString& W) { if (Edit.IsValidIndex(I)) { Edit[I].BladeWidth = FCString::Atof(*W); Apply(); Rebuild(); } })
			]
		];
	}
	if (K.PatchM > 0)
	{
		Slider(TEXT("Patches"), 4, 60,
			[](const otg::FGrassKind& X) { return X.PatchM; }, [](otg::FGrassKind& X, float F) { X.PatchM = FMath::RoundToFloat(F); },
			[](const otg::FGrassKind& X) { return FString::Printf(TEXT("%d m across"), FMath::RoundToInt(X.PatchM)); });
		Slider(TEXT("Covers"), 0, 1,
			[](const otg::FGrassKind& X) { return Cover(X); }, [](otg::FGrassKind& X, float F) { SetCover(X, F); },
			[](const otg::FGrassKind& X) { return FString::Printf(TEXT("about %d%%"), FMath::RoundToInt(100 * Cover(X))); });
	}

	// its colour: tinted as you drag (nothing grown again), kept to what grass can look like
	auto Colour = [this, I, &V](const FString& Label, float Lo, float Hi, float otg::FGrassKind::* Field, TFunction<FString(float)> Fmt) {
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([this, I, Lo, Hi, Field]() { return Edit.IsValidIndex(I) ? FMath::Clamp((Edit[I].*Field - Lo) / (Hi - Lo), 0.f, 1.f) : 0.f; })
				.OnValueChanged_Lambda([this, I, Lo, Hi, Field](float X) {
					if (!Edit.IsValidIndex(I)) return;
					// (a little stickiness at the kind's own colour, so it's easy to go back to)
					float F = Lo + (Hi - Lo) * X;
					const float Own = Field == &otg::FGrassKind::Hue ? 0.f : 1.f;
					if (FMath::Abs(F - Own) < (Hi - Lo) * 0.02f) F = Own;
					Edit[I].*Field = F;
					ApplyColours();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(140)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this, I, Field, Fmt]() { return FText::FromString(Edit.IsValidIndex(I) ? Fmt(Edit[I].*Field) : FString()); })]
			]
		];
	};
	using G = otg::FGrassKind;
	// (a Megascans plant's material turns its strength and brightness, not its hue)
	if (K.IsKite())
	{
		// (KiteDemo's materials have no tint to turn)
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)[Text(TEXT("Its color: a modelled plant (KiteDemo, Greenleaf) keeps its own colors"), 11, Soft)];
		return V;
	}
	if (K.Fab.Num() && !K.IsGolfTurf() && !K.IsMod())   // (a mod's, and the golf turf pack's tufts take any colour, as our blades do)
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)[Text(TEXT("Its color: a Megascans plant keeps its own hue"), 11, Soft)];
	else
	Colour(TEXT("Color"), -G::HueMax, G::HueMax, &G::Hue, [](float F) {
		const int32 D = FMath::RoundToInt(F);
		return D == 0 ? FString(TEXT("as it grows")) : D < 0 ? FString::Printf(TEXT("%d° golder"), -D) : FString::Printf(TEXT("%d° bluer"), D);
	});
	Colour(TEXT("Color strength"), G::SatLo, G::SatHi, &G::Sat, [](float F) { return FMath::IsNearlyEqual(F, 1.f) ? FString(TEXT("as it grows")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(F * 100)); });
	Colour(TEXT("Brightness"), G::BrightLo, G::BrightHi, &G::Bright, [](float F) { return FMath::IsNearlyEqual(F, 1.f) ? FString(TEXT("as it grows")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(F * 100)); });
	if (!K.IsOwnColour())
		V->AddSlot().AutoHeight().Padding(130, 2, 0, 0).HAlign(HAlign_Left)
			[Button(TEXT("Its own color"), [this, I]() { if (!Edit.IsValidIndex(I)) return; Edit[I].Hue = 0; Edit[I].Sat = 1; Edit[I].Bright = 1; ApplyColours(); Rebuild(); }, 11)];
	return V;
}

// The course's grass biomes (made in the Course builder, given in the course editor): which one its
// tall grass grows, and each area drawn with its own. A change grows the grass again at once and is
// saved for the course (biomes.json), as the course editor does
TSharedRef<SWidget> SOTGGrassDesigner::BiomePanel()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Text(TEXT("Grass biomes"), 15, Gold, "Bold")];
	FOTGCourseBiomes B;
	if (!Course.IsValid() || !Course->CourseBiomes(B))
	{
		V->AddSlot().AutoHeight()[Text(TEXT("Not for this course (still loading)."), 11, Soft)];
		return V;
	}
	if (!LibBiomes.Num()) LibBiomes = OTGLibrary::Biomes();
	TArray<FString> Names = { FString() };
	for (const FOTGBiome& L : LibBiomes) Names.Add(L.Name);
	V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(470).Text(FText::FromString(
		TEXT("The mix of tall grass the deep rough and wild places grow (made in the Course builder > Grass biomes). The rough itself stays one even color.")))];
	auto Row = [&](const FString& Label, TSharedRef<SWidget> W) {
		V->AddSlot().AutoHeight().Padding(18, 3, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(150)[Text(Label, 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1)[W]
		];
	};
	Row(TEXT("All its tall grass"), Dropdown(Names, B.Default, [](const FString& K) { return K.IsEmpty() ? FString(TEXT("The course's own")) : K; },
		[this](const FString& K) {
			FOTGCourseBiomes C;
			if (!Course.IsValid() || !Course->CourseBiomes(C)) return;
			C.Default = K;
			if (const FOTGBiome* L = OTGLibrary::FindIn(LibBiomes, K)) C.Use(*L);
			SetBiomes(C, K.IsEmpty() ? FString(TEXT("The tall grass: the course's own")) : TEXT("The tall grass: ") + K);
		}));
	TArray<FString> AreaNames = Names;
	AreaNames.RemoveAt(0);
	for (int32 i = 0; i < B.Areas.Num(); i++)
		Row(FString::Printf(TEXT("Area %d"), i + 1), Dropdown(AreaNames, B.Areas[i].Biome, [](const FString& K) { return K; },
			[this, i](const FString& K) {
				FOTGCourseBiomes C;
				if (!Course.IsValid() || !Course->CourseBiomes(C) || !C.Areas.IsValidIndex(i)) return;
				if (const FOTGBiome* L = OTGLibrary::FindIn(LibBiomes, K)) { C.Use(*L); C.Areas[i].Biome = K; }
				SetBiomes(C, FString::Printf(TEXT("Area %d: %s"), i + 1, *K));
			}));
	if (!B.Areas.Num())
		V->AddSlot().AutoHeight().Padding(18, 2, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(450).Text(FText::FromString(
			TEXT("Areas with a biome of their own are drawn in the course editor (Play page: Edit this course, then Tall grass).")))];
	return V;
}

void SOTGGrassDesigner::SetBiomes(const FOTGCourseBiomes& B, const FString& Say)
{
	if (!Course.IsValid()) return;
	FOTGCourseBiomes C = B;
	C.Tidy();
	Course->SetCourseBiomes(C);
	Status = Course->SaveCourseBiomes() ? Say + TEXT(" (saved for this course)") : FString(TEXT("Couldn't save the grass biomes"));
	Rebuild();
}

void SOTGGrassDesigner::Rebuild()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Grass designer"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("seen at once  ·  R: close"), 12, Soft)]
		+ SHorizontalBox::Slot().FillWidth(1)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Fold all"), [this]() { Opened.Reset(); Rebuild(); }, 11)]
	];
	if (!Course.IsValid() || !Edit.Num())
	{
		V->AddSlot().AutoHeight()[Text(TEXT("This course has no grass to design (a course pack, or still loading)."), 12, Soft)];
		Body->SetContent(Box(V, FMargin(14, 10), Solid));
		return;
	}
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	auto Section = [&](const FString& Title, const FString& Note, const TCHAR* Surface) {
		List->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Text(Title, 15, Gold, "Bold")];
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Note)).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(470)];
		for (int32 i = 0; i < Edit.Num(); i++)
			if (Edit[i].FarOf.IsEmpty() && Edit[i].Masks.Contains(Surface)) List->AddSlot().AutoHeight()[KindRow(i)];
	};
	// the mown turf: the fairways (and tees) and the greens - their colour, seen at once
	List->AddSlot().AutoHeight().Padding(0, 4, 0, 6)[BiomePanel()];
	List->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Text(TEXT("Grass textures"), 15, Gold, "Bold")];
	List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Each surface's grass texture on the ground - the mown turf, and under the rough and the tall grass - and the color of the fairways (with the tees) and the greens."))).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(470)];
	List->AddSlot().AutoHeight()[TurfRow(TEXT("fairway"), TEXT("Fairways"))];
	List->AddSlot().AutoHeight()[TurfRow(TEXT("tee"), TEXT("Tees"))];
	List->AddSlot().AutoHeight()[TurfRow(TEXT("green"), TEXT("Greens"))];
	List->AddSlot().AutoHeight()[TurfRow(TEXT("fringe"), TEXT("Collars"))];
	List->AddSlot().AutoHeight()[TurfRow(TEXT("cut1"), TEXT("First cut"))];
	List->AddSlot().AutoHeight()[TurfRow(TEXT("rough"), TEXT("Rough (the ground under its blades)"))];
	List->AddSlot().AutoHeight()[TurfRow(TEXT("native"), TEXT("Tall grass (the ground under it)"))];
	// (their blades, each cut at its own height: off, the ground alone draws them - quicker)
	for (int32 i = 0; i < Edit.Num(); i++)
		if (Edit[i].bMown && Edit[i].FarOf.IsEmpty()) List->AddSlot().AutoHeight()[KindRow(i)];
	Section(TEXT("Rough"), TEXT("Kept one even green, as a looked-after rough is: only the rough's own grasses grow on it."), TEXT("rough"));
	Section(TEXT("Tall grass (deep rough, heather)"), TEXT("Out of play and under the trees, where the course lets it grow: mix any of these, each in its own patches."), TEXT("native"));

	// a Megascans plant added to the tall grass
	Plants.Reset();
	for (const FString& P : Course->GrassPlants())
		if (!Edit.ContainsByPredicate([&](const otg::FGrassKind& K) { return K.Fab.Contains(P); })) Plants.Add(MakeShared<FString>(P));
	if (!PlantPick.IsValid() || !Plants.ContainsByPredicate([&](const TSharedPtr<FString>& P) { return *P == *PlantPick; })) PlantPick = Plants.Num() ? Plants[0] : nullptr;
	if (Plants.Num())
	{
		List->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(TEXT("Add a plant"), 13, Soft)]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SComboBox<TSharedPtr<FString>>)
				.OptionsSource(&Plants)
				.InitiallySelectedItem(PlantPick)
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> P) { return StaticCastSharedRef<SWidget>(Text(otg::FGrass::PlantKind(*P).Label, 12)); })
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> P, ESelectInfo::Type) { if (P.IsValid()) PlantPick = P; })
				[SNew(STextBlock).Font(Font(12)).Text_Lambda([this]() { return FText::FromString(PlantPick.IsValid() ? otg::FGrass::PlantKind(*PlantPick).Label : FString()); })]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				Button(TEXT("Add"), [this]() {
					if (!PlantPick.IsValid()) return;
					Edit.Add(otg::FGrass::PlantKind(*PlantPick));
					Apply();
					Rebuild();
				}, 12)
			]
		];
	}
	// (the list's scroll kept: a change rebuilds it, which would start it at the top again)
	const float ScrolledTo = Scroll.IsValid() ? Scroll->GetScrollOffset() : 0.f;
	V->AddSlot().AutoHeight()[SNew(SBox).MaxDesiredHeight(600)[SAssignNew(Scroll, SScrollBox) + SScrollBox::Slot()[List]]];
	Scroll->SetScrollOffset(ScrolledTo);

	// saving, and starting again
	V->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Save for this course"), [this]() {
			FString Where;
			const bool bOk = Course.IsValid() && Course->SaveGrassKinds(&Where) && Course->SaveTurfLooks(&Where);
			bUnsaved = !bOk;
			Status = bOk ? FString(TEXT("Saved: the course grows it like this from now on")) : FString(TEXT("Couldn't save ")) + Where;
		}, 13, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("As saved"), [this]() {
			if (!Course.IsValid()) return;
			Edit = Course->SavedGrassKinds();
			SetTurf(Course->SavedTurfLooks());
			Apply();
			bUnsaved = false;
			Status = TEXT("Back as it was saved");
			Rebuild();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("The game's own"), [this]() {
			Edit = otg::FGrass::DefaultKinds();
			SetTurf({});
			Apply();
			Status = TEXT("The game's own grass (not saved yet)");
			Rebuild();
		}, 12)]
	];
	// the course defaults: what every new course starts with (OTGCourseDefaults.h)
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("New courses start with"), 12, Soft)];
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Save as course defaults"), [this]() {
			FString Where;
			const FString Dir = otg::defaults::Dir();
			const bool bOk = Course.IsValid() && Course->SaveGrassKinds(&Where, Dir) && Course->SaveTurfLooks(&Where, Dir);
			Status = bOk ? FString(TEXT("Saved: every new course starts with this grass")) : FString(TEXT("Couldn't save ")) + Where;
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Use course defaults"), [this]() {
			if (!otg::defaults::Has()) { Status = TEXT("No course defaults saved: new courses get the game's own"); return; }
			Edit = otg::FGrass::LoadKinds(otg::defaults::Dir());
			SetTurf(FOTGCourseTurf::ReadTurfLooks(otg::defaults::Dir()));
			Apply();
			bUnsaved = true;
			Status = TEXT("The course defaults (not saved for this course yet)");
			Rebuild();
		}, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Clear defaults"), [this]() {
			const bool bOk = otg::defaults::Clear();
			Status = bOk ? FString(TEXT("Course defaults cleared: new courses get the game's own")) : FString(TEXT("Couldn't clear the course defaults"));
		}, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).Text_Lambda([this]() {
			const int32 N = Course.IsValid() ? Course->GrassInstances() : 0;
			return FText::FromString(FString::Printf(TEXT("%s%s%d patches drawn round you"), *Status, Status.IsEmpty() ? TEXT("") : TEXT("  ·  "), N));
		})
	];
	Body->SetContent(Box(V, FMargin(14, 10), Solid));
}
