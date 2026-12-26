// The menus' own look and small widgets, shared by their pages (rounded glass cards, small capital
// labels, chips, the Discord button; everything else is OTGUi.h's). Private to UI/Menus.

#pragma once

#include "UI/Menus/SOTGMainMenu.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "Round/OTGMiniGolf.h"
#include "UI/Builder/SOTGCourseBuilder.h"
#include "UI/Editor/SOTGCourseEditor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "GeneralProjectSettings.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "App/OTGUpdateSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Course/OTGTextures.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Course/OTGCourseData.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Round/OTGWeather.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Engine/Texture2D.h"
using namespace otg::ui;

namespace
{
	UGameInstance* GameInstance()
	{
		return GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr;
	}
	const TCHAR* TeeOrder[] = { TEXT("Black"), TEXT("Blue"), TEXT("White"), TEXT("Gold"), TEXT("Green"), TEXT("Yellow"), TEXT("Red"), TEXT("Junior"), TEXT("Par3") };
	const TCHAR* PinDays[] = { TEXT("Thursday"), TEXT("Friday"), TEXT("Saturday"), TEXT("Sunday") };
	const TCHAR* PlayerTees[] = { TEXT(""), TEXT("Black"), TEXT("Blue"), TEXT("White"), TEXT("Gold"), TEXT("Green"), TEXT("Red") };

	TSharedRef<SWidget> Heading(const FString& S) { return Text(S, 14, Soft, "Bold"); }
	const FSpinBoxStyle& SpinStyle()
	{
		static const FSpinBoxStyle S = FSpinBoxStyle(FCoreStyle::Get().GetWidgetStyle<FSpinBoxStyle>("SpinBox"))
			.SetBackgroundBrush(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, 0.35f), 7.f, FLinearColor(1, 1, 1, 0.14f), 1.f))
			.SetHoveredBackgroundBrush(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, 0.42f), 7.f, FLinearColor(1, 1, 1, 0.28f), 1.f))
			.SetActiveBackgroundBrush(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, 0.45f), 7.f, FLinearColor(0.45f, 0.95f, 0.52f, 0.8f), 1.f))
			.SetActiveFillBrush(FSlateRoundedBoxBrush(FLinearColor(0.3f, 0.75f, 0.4f, 0.35f), 7.f))
			.SetHoveredFillBrush(FSlateRoundedBoxBrush(FLinearColor(0.3f, 0.75f, 0.4f, 0.30f), 7.f))
			.SetInactiveFillBrush(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.06f), 7.f))
			.SetForegroundColor(Ink).SetTextPadding(FMargin(10, 6));
		return S;
	}
	// A number box that takes digits only (no point, minus or sums)
	struct FWholeNumbers : TDefaultNumericTypeInterface<int32>
	{
		virtual bool IsCharacterValid(TCHAR C) const override { return C >= TEXT('0') && C <= TEXT('9'); }
	};
	// The gimme circle's size as it's typed: "4 ft" / "75 cm"
	FString GimmeSize(double Ft)
	{
		return otg::units::Metric() ? FString::Printf(TEXT("%d cm"), FMath::RoundToInt32(Ft * 30.48)) : FString::Printf(TEXT("%d ft"), FMath::RoundToInt32(Ft));
	}
	TSharedRef<SWidget> Number(double Min, double Max, double Delta, TFunction<double()> Get, TFunction<void(double)> Set)
	{
		return SNew(SBox).WidthOverride(110)
			[
				SNew(SSpinBox<double>).Style(&SpinStyle()).MinValue(Min).MaxValue(Max).Delta(Delta)
				.Value_Lambda([Get]() { return Get(); })
				.OnValueChanged_Lambda([Set](double V) { Set(V); })
			];
	}
	TSharedRef<SWidget> Row(const FString& Label, const TSharedRef<SWidget>& W)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(190)[Text(Label, 14, Soft)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[W];
	}

	// ---------------------------------------------------------------- the main menu's look
	// (rounded glass cards, small capital labels, chips; everything else is OTGUi.h's)

	const FSlateBrush* CardBrush()
	{
		static const FSlateRoundedBoxBrush Modern(FLinearColor(FColor(21,39,33)), 16.f, FLinearColor(1,1,1,.12f), 1.f);
		if (otg::menu::Modern()) return &Modern;
		static const FSlateRoundedBoxBrush B(FLinearColor(0.018f, 0.03f, 0.022f, 0.90f), 12.f, FLinearColor(1, 1, 1, 0.07f), 1.f);
		return &B;
	}
	const FSlateBrush* InsetBrush()
	{
		static const FSlateRoundedBoxBrush B(FLinearColor(1, 1, 1, 0.045f), 8.f);
		return &B;
	}
	const FSlateBrush* PillBrush()
	{
		static const FSlateRoundedBoxBrush B(FLinearColor::White, 9.f);
		return &B;
	}
	const FLinearColor Dim(0.62f, 0.68f, 0.62f, 1.f);
	const FLinearColor Accent(0.40f, 0.86f, 0.48f, 1.f);

	TSharedRef<SBorder> Card(const TSharedRef<SWidget>& Content, FMargin Pad = FMargin(20, 16))
	{
		return SNew(SBorder).BorderImage(CardBrush()).Padding(Pad)[Content];
	}
	// a small spaced-out capitals label
	TSharedRef<STextBlock> Caps(const FString& S, int32 Size = 11, const FLinearColor& Colour = Dim)
	{
		FSlateFontInfo F = Font(Size, "Bold");
		F.LetterSpacing = 110;
		return SNew(STextBlock).Text(FText::FromString(S.ToUpper())).Font(F).ColorAndOpacity(Colour);
	}
	TSharedRef<STextBlock> Para(const FString& S, int32 Size = 14, const FLinearColor& Colour = Soft)
	{
		return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size)).ColorAndOpacity(Colour).AutoWrapText(true);
	}
	TSharedRef<SWidget> Pill(const FString& S, const FLinearColor& Fill, const FLinearColor& Ink_ = Ink, int32 Size = 10)
	{
		return SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(Fill).Padding(FMargin(9, 3)).VAlign(VAlign_Center)[Caps(S, Size, Ink_)];
	}

	// the top tabs: words, the page shown underlined in the accent
	const FButtonStyle& TabStyle()
	{
		static const FButtonStyle S = FButtonStyle()
			.SetNormal(FSlateNoResource())
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.06f), 6.f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.03f), 6.f))
			.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		return S;
	}
	// a course's row in the list: faint, lighter under the mouse; the one picked green-edged
	const FButtonStyle& RowStyle(bool bOn)
	{
		static const FButtonStyle Selected = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(FColor(39,60,44)), 10.f, otg::menu::Lime, 1.5f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor(52,77,56)), 10.f, otg::menu::Lime, 2.f))
			.SetPressed(FSlateRoundedBoxBrush(otg::menu::Forest, 10.f, otg::menu::Lime, 2.f));
		if (bOn && otg::menu::Modern()) return Selected;
		static const FButtonStyle Off = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.025f), 9.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.08f), 9.f, FLinearColor(1, 1, 1, 0.12f), 1.f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.05f), 9.f, FLinearColor(1, 1, 1, 0.12f), 1.f))
			.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		static const FButtonStyle On = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.13f, 0.34f, 0.18f, 0.80f), 9.f, FLinearColor(0.45f, 0.95f, 0.52f, 0.65f), 1.5f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.15f, 0.38f, 0.20f, 0.85f), 9.f, FLinearColor(0.5f, 1.f, 0.58f, 0.8f), 1.5f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.12f, 0.30f, 0.16f, 0.85f), 9.f, FLinearColor(0.5f, 1.f, 0.58f, 0.8f), 1.5f))
			.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		return bOn ? On : Off;
	}
	// a choice: a rounded chip, the chosen one green (with a colour dot, for tees)
	TSharedRef<SWidget> Chip(const FString& Label, TFunction<void()> OnClick, bool bOn, const FLinearColor& Dot = FLinearColor::Transparent, int32 Size = 13)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		if (Dot.A > 0)
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
			[
				SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(Dot).Padding(0)]
			];
		const bool Modern = otg::menu::Modern();
		H->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(Size, bOn ? "Bold" : "Regular")).ColorAndOpacity(Modern && bOn ? otg::menu::Forest : bOn ? Ink : Soft)];
		if (Modern) return SNew(SButton).ButtonStyle(&otg::menu::Style(bOn)).ContentPadding(FMargin(14, 8))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })[H];
		return SNew(SButton).ButtonStyle(&ButtonStyle(bOn)).ContentPadding(FMargin(12, 6))
			.OnClicked_Lambda([OnClick]() { if (OnClick) OnClick(); return FReply::Handled(); })[H];
	}
	TSharedRef<SWidget> Ghost(const FString& Label, TFunction<void()> OnClick, int32 Size = 12)
	{
		return SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(FMargin(10, 5))
			.OnClicked_Lambda([OnClick]() { if (OnClick) OnClick(); return FReply::Handled(); })
			[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(Size, "Bold")).ColorAndOpacity(otg::menu::Modern() ? otg::menu::Lime : Accent)];
	}
	// where players talk, and every release's notes (opened in the browser)
	const TCHAR* DiscordUrl = TEXT("https://discord.gg/YNsyWkCayd");
	const TCHAR* ReleasesUrl = TEXT("https://github.com/socman1984-hub/BigSplashGolf/releases");
	void OpenUrl(const TCHAR* Url) { FPlatformProcess::LaunchURL(Url, nullptr, nullptr); }
	// the Discord button: its own blurple
	TSharedRef<SWidget> DiscordButton(int32 Size = 14)
	{
		static const FButtonStyle S = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.10f, 0.12f, 0.80f, 0.95f), 7.f, FLinearColor(1, 1, 1, 0.15f), 1.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.14f, 0.17f, 0.92f, 1.f), 7.f, FLinearColor(1, 1, 1, 0.35f), 1.f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.08f, 0.09f, 0.62f, 1.f), 7.f, FLinearColor(1, 1, 1, 0.35f), 1.f))
			.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0, 1, 0, 0));
		return SNew(SButton).ButtonStyle(&S).ContentPadding(FMargin(12, 6))
			.ToolTipText(FText::FromString(TEXT("Questions, problems, course requests and what's coming next: opens discord.gg/YNsyWkCayd in your browser")))
			.OnClicked_Lambda([]() { OpenUrl(DiscordUrl); return FReply::Handled(); })
			[SNew(STextBlock).Text(FText::FromString(TEXT("Join the Discord"))).Font(Font(Size, "Bold")).ColorAndOpacity(Ink)];
	}
	const FEditableTextBoxStyle& SearchStyle()
	{
		static const FEditableTextBoxStyle S = FEditableTextBoxStyle(FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox"))
			.SetBackgroundImageNormal(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, 0.35f), 8.f, FLinearColor(1, 1, 1, 0.12f), 1.f))
			.SetBackgroundImageHovered(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, 0.40f), 8.f, FLinearColor(1, 1, 1, 0.25f), 1.f))
			.SetBackgroundImageFocused(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, 0.45f), 8.f, FLinearColor(0.45f, 0.95f, 0.52f, 0.8f), 1.5f))
			.SetBackgroundImageReadOnly(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, 0.35f), 8.f))
			.SetPadding(FMargin(12, 9))
			.SetForegroundColor(Ink).SetFocusedForegroundColor(Ink).SetBackgroundColor(FLinearColor::White);
		return S;
	}
	FLinearColor TeeColour(const FString& T)
	{
		if (T == TEXT("Black")) return FLinearColor(0.02f, 0.02f, 0.02f, 1.f);
		if (T == TEXT("Blue")) return FLinearColor(0.15f, 0.35f, 0.95f, 1.f);
		if (T == TEXT("White")) return FLinearColor(0.95f, 0.95f, 0.95f, 1.f);
		if (T == TEXT("Gold") || T == TEXT("Yellow")) return FLinearColor(1.f, 0.78f, 0.2f, 1.f);
		if (T == TEXT("Green")) return FLinearColor(0.2f, 0.7f, 0.3f, 1.f);
		if (T == TEXT("Red")) return FLinearColor(0.9f, 0.15f, 0.12f, 1.f);
		if (T == TEXT("Junior")) return FLinearColor(1.f, 0.5f, 0.15f, 1.f);
		return FLinearColor(0.6f, 0.6f, 0.6f, 1.f);
	}
	FString Ago(const FDateTime& Utc)
	{
		const FTimespan D = FDateTime::UtcNow() - Utc;
		if (D.GetTotalHours() < 1) return TEXT("Just now");
		if (D.GetTotalDays() < 1) return FString::Printf(TEXT("%d h ago"), int32(D.GetTotalHours()));
		if (D.GetTotalDays() < 2) return TEXT("Yesterday");
		if (D.GetTotalDays() < 31) return FString::Printf(TEXT("%d days ago"), int32(D.GetTotalDays()));
		return (Utc + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%d %b %Y"));
	}
	// ---------------------------------------------------------------- settings pages' layout
	// A card of settings: its title (and a line on what's in it) over its rows, each row a setting's
	// name and what it does on the left and its control in one column on the right, faint lines
	// between them. Used by Settings' Game, Launch monitor, Keys and Caddie pages.

	TSharedRef<SWidget> Divider()
	{
		return SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.07f)).Padding(0)];
	}
	// (the controls' column: every dropdown the same width, so they line up)
	constexpr float SetControlW = 340.f;
	TSharedRef<SWidget> SetDrop(const TSharedRef<SWidget>& W) { return SNew(SBox).WidthOverride(SetControlW)[W]; }
	// a tick box on its own, for a row whose label says what it is
	TSharedRef<SWidget> SetTick(TFunction<bool()> Get, TFunction<void(bool)> Set)
	{
		return SNew(SCheckBox)
			.IsChecked_Lambda([Get]() { return Get() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([Set](ECheckBoxState St) { Set(St == ECheckBoxState::Checked); })
			[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).Text_Lambda([Get]() { return FText::FromString(Get() ? TEXT("On") : TEXT("Off")); })];
	}
	struct FSetCard
	{
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		int32 N = 0;
		float ControlW = SetControlW;   // (narrower in the round's pause menu)
		void Gap() { if (N++) Rows->AddSlot().AutoHeight().Padding(0, 2)[Divider()]; }
		// a setting: its name, what it does (may be empty), and its control
		void Add(const FString& Label, const FString& Help, const TSharedRef<SWidget>& Control, TAttribute<bool> Enabled = true)
		{
			Gap();
			TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
			L->AddSlot().AutoHeight()[Text(Label, 15, Ink, "Bold")];
			if (!Help.IsEmpty()) L->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[Para(Help, 12, Dim)];
			Rows->AddSlot().AutoHeight().Padding(0, 10)
			[
				SNew(SHorizontalBox).IsEnabled(Enabled)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 28, 0)[L]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(ControlW)[Control]]
			];
		}
		// something the whole card's width (a status line, a camera picture, steps)
		void Wide(const TSharedRef<SWidget>& W, FMargin Pad = FMargin(0, 10)) { Gap(); Rows->AddSlot().AutoHeight().Padding(Pad)[W]; }
		TSharedRef<SWidget> Make(const FString& Title, const FString& About = FString(), const TSharedRef<SWidget>& Action = SNullWidget::NullWidget) const
		{
			TSharedRef<SVerticalBox> Head = SNew(SVerticalBox);
			Head->AddSlot().AutoHeight()[Caps(Title, 12, otg::menu::Modern() ? otg::menu::Lime : Accent)];
			if (!About.IsEmpty()) Head->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(About, 13, Dim)];
			return Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Head]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[Action]
				]
				+ SVerticalBox::Slot().AutoHeight()[Rows], FMargin(24, 18));
		}
	};
	// a settings page's heading: its title and a line under it, an action on the right
	TSharedRef<SWidget> SetHeader(const FString& Title, const FString& About, const TSharedRef<SWidget>& Action = SNullWidget::NullWidget)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Title)).Font(otg::menu::Modern() ? otg::menu::Display(34) : Font(24,"Bold")).ColorAndOpacity(Ink)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[Para(About, 13, Dim)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[Action];
	}
	// a settings page: its heading over its cards, scrolled, no wider than reads well
	TSharedRef<SWidget> SetPage(const TSharedRef<SWidget>& Header, const TArray<TSharedRef<SWidget>>& Cards, float MaxW = 1100.f, TSharedPtr<SScrollBox>* Scroll = nullptr)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[Header];
		for (const TSharedRef<SWidget>& C : Cards) V->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[C];
		TSharedRef<SScrollBox> Box = SNew(SScrollBox) + SScrollBox::Slot().HAlign(HAlign_Left).Padding(FMargin(0, 0, 16, 16))[SNew(SBox).MaxDesiredWidth(MaxW)[V]];
		if (Scroll) *Scroll = Box;   // (for a page that's rebuilt to stay where it was scrolled to)
		return Box;
	}
	// the side list of a page's parts: each a row, the one shown lit
	TSharedRef<SWidget> SideNav(const TArray<TPair<FString, FString>>& Items, int32 On, TFunction<void(int32)> Pick)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		for (int32 i = 0; i < Items.Num(); i++)
		{
			const bool bOn = i == On;
			V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(SButton).ButtonStyle(&RowStyle(bOn)).ContentPadding(FMargin(16, 11))
				.OnClicked_Lambda([Pick, i]() { if (Pick) Pick(i); return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Items[i].Key)).Font(Font(16, "Bold")).ColorAndOpacity(bOn ? Ink : Soft)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[SNew(STextBlock).Text(FText::FromString(Items[i].Value)).Font(Font(11)).ColorAndOpacity(Dim).AutoWrapText(true)]
				]
			];
		}
		return SNew(SBox).WidthOverride(250)[Card(V, FMargin(10, 10))];
	}

	// the weather's short name ("Live (the course's weather now)": "Live")
	FString ShortName(const FString& S)
	{
		int32 At;
		return S.FindChar(TEXT('('), At) ? S.Left(At).TrimStartAndEnd() : S;
	}
}
