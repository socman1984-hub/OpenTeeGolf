// The command line is a one-run escape hatch. Only an explicit menu choice changes the ini.
#pragma once
#include "CoreMinimal.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "UI/OTGUi.h"

class UOTGCourseData;
class UTexture2D;

namespace otg::menu
{
	UTexture2D* DrawLayout(const UOTGCourseData& Course);
	inline bool Read(const TCHAR* Key, bool Default)
	{
		bool Value = Default;
		if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"), Key, Value, GGameUserSettingsIni);
		return Value;
	}
	inline void Save(const TCHAR* Key, bool Value)
	{
		if (!GConfig) return;
		GConfig->SetBool(TEXT("OpenTeeGolf"), Key, Value, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// The Classic shortcut starts in Classic. Switching from there only affects this run.
	inline bool bModernForClassicLaunch = false;
	inline bool ClassicLaunch()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("ClassicMenus"));
	}
	inline bool Modern()
	{
		return ClassicLaunch() ? bModernForClassicLaunch : Read(TEXT("ModernMenus"), true);
	}
	inline const FLinearColor Lime(FColor(210,250,114));
	inline const FLinearColor Forest(FColor(9,23,19));
	inline const FLinearColor Mist(FColor(190,208,198));

	inline FSlateFontInfo Display(int32 Size)
	{
		// Use an installed serif face where available. Do not redistribute system fonts.
		static const TSharedPtr<FCompositeFont> Face = []() -> TSharedPtr<FCompositeFont> {
#if PLATFORM_WINDOWS
			const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR")) / TEXT("Fonts/georgia.ttf");
#else
			const FString Path = TEXT("/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf");
#endif
			if (!FPaths::FileExists(Path)) return nullptr;
			return MakeShared<FCompositeFont>(FName("Regular"), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		}();
		FSlateFontInfo Font = Face ? FSlateFontInfo(Face, Size) : ui::Font(Size, "Bold");
		Font.LetterSpacing = -30;
		return Font;
	}

	inline const FButtonStyle& Style(bool Primary)
	{
		static const FButtonStyle CTA = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(Lime, 10.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor(231,255,173)), 10.f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(FColor(174,224,94)), 10.f));
		static const FButtonStyle Secondary = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(.007f,.018f,.013f,.82f), 10.f, FLinearColor(1,1,1,.30f), 1.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor(41,69,57)), 10.f, Lime, 1.f))
			.SetPressed(FSlateRoundedBoxBrush(Forest, 10.f, Lime, 1.f));
		return Primary ? CTA : Secondary;
	}
	inline TSharedRef<SButton> Action(const FString& Label, TFunction<void()> Fn, bool Primary = false, int32 Size = 17)
	{
		return SNew(SButton).ButtonStyle(&Style(Primary)).ContentPadding(FMargin(23, 14)).HAlign(HAlign_Center)
			.OnClicked_Lambda([Fn]() { Fn(); return FReply::Handled(); })
			[ui::Text(Label, Size, Primary ? Forest : ui::Ink, "Bold")];
	}
	inline FString CoverFile(const FString& Id)
	{
		return FPaths::ProjectSavedDir() / TEXT("CourseViews") / (FPaths::MakeValidFileName(Id) + TEXT(".jpg"));
	}
	inline TArray<FString> Covers(const FString& Id, const FString& Folder)
	{
		const FString Art = FPaths::ProjectDir() / TEXT("MenuArt") / FPaths::MakeValidFileName(Id);
		TArray<FString> Files;
		if (!Folder.IsEmpty()) Files.Add(Folder / TEXT("cover.jpg"));
		Files.Add(Art + TEXT(".jpg"));
		Files.Add(Art + TEXT(".png"));
		Files.Add(CoverFile(Id));
		return Files;
	}
}
