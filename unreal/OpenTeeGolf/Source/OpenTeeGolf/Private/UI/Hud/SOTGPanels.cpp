// See SOTGPanels.h (public/js/main.js updateHud's wind, and the test panel).

#include "UI/Hud/SOTGPanels.h"

#include "UI/OTGUi.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Rendering/DrawElements.h"
#include "Round/OTGWeather.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"

using namespace otg::ui;

// ------------------------------------------------------------------ the weather panel

// The ground mist (OTGMist.cpp: at dawn and dusk, in fog and rain) as the player wants it: none, light,
// as the weather has it, or heavy - OTG.Mist.Amount, kept in the player's settings ([OpenTeeGolf]
// MistAmount in GameUserSettings.ini)
namespace
{
	const TArray<TPair<FString, float>>& MistChoices()
	{
		static const TArray<TPair<FString, float>> C = {
			{ TEXT("None"), 0.f }, { TEXT("Light"), 0.5f }, { TEXT("As the weather has it"), 1.f }, { TEXT("Heavy"), 1.6f } };
		return C;
	}
	IConsoleVariable* MistCvar() { return IConsoleManager::Get().FindConsoleVariable(TEXT("OTG.Mist.Amount")); }
	FString MistNow()
	{
		const float A = MistCvar() ? MistCvar()->GetFloat() : 1.f;
		const TPair<FString, float>* Best = nullptr;
		for (const auto& C : MistChoices()) if (!Best || FMath::Abs(C.Value - A) < FMath::Abs(Best->Value - A)) Best = &C;
		return Best->Key;
	}
}

void SOTGWeatherPanel::Construct(const FArguments&)
{
	// (the player's mist, as they last left it)
	float Mist = 1.f;
	if (GConfig && MistCvar() && GConfig->GetFloat(TEXT("OpenTeeGolf"), TEXT("MistAmount"), Mist, GGameUserSettingsIni))
		MistCvar()->Set(FMath::Max(0.f, Mist), ECVF_SetByGameSetting);
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(380)];
	Rebuild();
}

void SOTGWeatherPanel::Rebuild()
{
	const FOTGWeatherView W = View();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Weather"), 18, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("changes at once  \u00B7  L: close"), 12, Soft)]
	];
	TSharedRef<SWrapBox> Keys = SNew(SWrapBox).UseAllottedSize(true);
	for (const auto& C : FOTGWeather::Choices())
	{
		if (C.Key == TEXT("custom")) continue;
		const FString K = C.Key;
		const FString Label = K == TEXT("live") ? FString(TEXT("Live")) : C.Value;
		Keys->AddSlot().Padding(0, 0, 4, 4)[Button(Label, [this, K]() { if (OnKey) OnKey(K); Rebuild(); }, 12, W.Key == K)];
	}
	V->AddSlot().AutoHeight()[Keys];
	// a slider: its label and value (shown live), 0..1 mapped to Lo..Hi
	auto Slider = [&](const FString& Label, double Lo, double Hi, TFunction<double(const FOTGWeatherView&)> Get, TFunction<FString(double)> Fmt, TFunction<void(double)>* Set) {
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110)[Text(Label, 13, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([this, Lo, Hi, Get]() { return float((Get(View()) - Lo) / (Hi - Lo)); })
				.OnValueChanged_Lambda([Lo, Hi, Set](float X) { if (*Set) (*Set)(Lo + (Hi - Lo) * X); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(92)[SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this, Get, Fmt]() { return FText::FromString(Fmt(Get(View()))); })]
			]
		];
	};
	Slider(TEXT("Wind"), 0, 40, [](const FOTGWeatherView& X) { return X.WindMph; }, [](double D) { return FString::Printf(TEXT("%d mph"), FMath::RoundToInt(D)); }, &OnWind);
	Slider(TEXT("Wind from"), 0, 360, [](const FOTGWeatherView& X) { return X.From; }, [](double D) {
		const double A = FMath::Fmod(D + 360.0, 360.0);
		return A < 22.5 || A >= 337.5 ? FString(TEXT("into you")) : A < 67.5 ? FString(TEXT("ahead right")) : A < 112.5 ? FString(TEXT("the right")) : A < 157.5 ? FString(TEXT("behind right"))
			: A < 202.5 ? FString(TEXT("behind")) : A < 247.5 ? FString(TEXT("behind left")) : A < 292.5 ? FString(TEXT("the left")) : FString(TEXT("ahead left"));
	}, &OnFrom);
	Slider(TEXT("Cloud"), 0, 1, [](const FOTGWeatherView& X) { return X.Cloud; }, [](double D) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(D * 100)); }, &OnCloud);
	Slider(TEXT("Rain"), 0, 8, [](const FOTGWeatherView& X) { return X.RainMm; }, [](double D) { return D < 0.05 ? FString(TEXT("none")) : FString::Printf(TEXT("%.1f mm/h"), D); }, &OnRain);
	Slider(TEXT("Fog"), 0, 1, [](const FOTGWeatherView& X) { return X.Fog; }, [](double D) { return D < 0.02 ? FString(TEXT("none")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(D * 100)); }, &OnFog);
	Slider(TEXT("Temperature"), -5, 40, [](const FOTGWeatherView& X) { return X.TempC; }, [](double D) { return FString::Printf(TEXT("%d\u00B0F"), FMath::RoundToInt(D * 1.8 + 32)); }, &OnTemp);
	// the time of day: the sun where it is then (its shadows long at dawn and dusk); or, as golf
	// games light a course, behind you on every hole
	Slider(TEXT("Time of day"), 5.5, 19.5, [](const FOTGWeatherView& X) { return X.Hour < 0 ? 13.0 : X.Hour; }, [this](double D) {
		if (View().Hour < 0) return FString(TEXT("behind you"));
		const int32 M = FMath::RoundToInt(D * 60.0) / 15 * 15;
		const int32 H = M / 60 % 24, Mi = M % 60;
		return FString::Printf(TEXT("%d:%02d %s"), H % 12 == 0 ? 12 : H % 12, Mi, H < 12 ? TEXT("am") : TEXT("pm"));
	}, &OnHour);
	V->AddSlot().AutoHeight().Padding(110, 4, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Sun behind you"), [this]() { if (OnHour) OnHour(-1); }, 12)]
	];
	// the ground mist: early and late in the day, in fog and rain - or none
	{
		TArray<FString> Names;
		for (const auto& C : MistChoices()) Names.Add(C.Key);
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110)[Text(TEXT("Ground mist"), 13, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				Dropdown(Names, MistNow(), nullptr, [this](const FString& K) {
					for (const auto& C : MistChoices())
						if (C.Key == K && MistCvar())
						{
							MistCvar()->Set(C.Value, ECVF_SetByGameSetting);
							if (GConfig) { GConfig->SetFloat(TEXT("OpenTeeGolf"), TEXT("MistAmount"), C.Value, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }
						}
					Rebuild();
				}, 12)
			]
		];
	}
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Text(TEXT("The wind, air and wet ground play in every shot."), 11, Soft)];
	Body->SetContent(Box(V, FMargin(14, 10), Solid));
}

// ------------------------------------------------------------------ the shot panel

void SOTGShotPanel::Preset(double InMph, double InVla, double InHla, double InSpin, double InAxis)
{
	Mph = InMph; Vla = InVla; Hla = InHla; Spin = InSpin; Axis = InAxis;
}

void SOTGShotPanel::Construct(const FArguments&)
{
	auto Field = [](const FString& Label, double Min, double Max, double Delta, double* V) {
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Label, 12, Soft)]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).WidthOverride(120)[SNew(SSpinBox<double>).MinValue(Min).MaxValue(Max).Delta(Delta)
					.Value_Lambda([V]() { return *V; }).OnValueChanged_Lambda([V](double X) { *V = X; })]
			];
	};
	ChildSlot
	[
		Box(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Test shot"), 18, Ink, "Bold")]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8, 0, 0, 2)[Text(TEXT("(no launch monitor needed)"), 12, Soft)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Driver"), [this]() { Preset(150, 12, 0, 2700, 0); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("7 iron"), [this]() { Preset(118, 17, 0, 6800, 0); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Wedge"), [this]() { Preset(95, 25, 0, 9000, 0); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Chip"), [this]() { Preset(40, 22, 0, 4000, 0); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Putt"), [this]() { Preset(PuttMph ? FMath::RoundToDouble(PuttMph() * 100) / 100 : 5, 1, 0, 0, 0); }, 13)]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SGridPanel)
				+ SGridPanel::Slot(0, 0).Padding(0, 0, 10, 6)[Field(TEXT("Ball speed (mph)"), 0, 240, 0.5, &Mph)]
				+ SGridPanel::Slot(1, 0).Padding(0, 0, 0, 6)[Field(TEXT("Launch (deg)"), -20, 85, 0.1, &Vla)]
				+ SGridPanel::Slot(0, 1).Padding(0, 0, 10, 6)[Field(TEXT("Direction (deg, +R)"), -60, 60, 0.1, &Hla)]
				+ SGridPanel::Slot(1, 1).Padding(0, 0, 0, 6)[Field(TEXT("Total spin (rpm)"), 0, 15000, 10, &Spin)]
				+ SGridPanel::Slot(0, 2).Padding(0, 0, 10, 6)[Field(TEXT("Spin axis (deg, +R)"), -90, 90, 0.1, &Axis)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 4)[Button(TEXT("Hit"), [this]() { if (OnHit) OnHit(Mph, Vla, Hla, Spin, Axis); }, 16, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Putt: a speed for the distance to the hole.  T: close"), 11, Soft)],
			FMargin(14, 10), Solid)
	];
}
