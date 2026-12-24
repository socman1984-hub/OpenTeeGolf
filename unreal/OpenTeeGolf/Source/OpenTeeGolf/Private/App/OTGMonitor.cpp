// See OTGMonitor.h.

#include "App/OTGMonitor.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "UI/Hud/SOTGSecondScreen.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGMonitor, Log, All);

namespace
{
	const TCHAR* Last = TEXT("last");

	FIntPoint SizeOf(const FMonitorInfo& I)
	{
		return FIntPoint(I.DisplayRect.Right - I.DisplayRect.Left, I.DisplayRect.Bottom - I.DisplayRect.Top);
	}

	int32 Find(const FDisplayMetrics& M, const FString& Id)
	{
		return M.MonitorInfo.IndexOfByPredicate([&](const FMonitorInfo& I) { return I.ID == Id; });
	}

	// The game over to the monitor picked, if it's connected and not the one it's on. The resolution goes
	// with it when it was the old monitor's own, or is more than the new one has
	bool Move(UGameUserSettings& GS, const FString& Id, bool bCommandLine)
	{
		FDisplayMetrics M;
		FDisplayMetrics::RebuildDisplayMetrics(M);
		const int32 To = Find(M, Id), From = otg::monitor::Current(M);
		if (To == INDEX_NONE || To == From) return false;
		const FIntPoint New = SizeOf(M.MonitorInfo[To]), Now = GS.GetScreenResolution();
		if ((M.MonitorInfo.IsValidIndex(From) && Now == SizeOf(M.MonitorInfo[From])) || Now.X > New.X || Now.Y > New.Y) GS.SetScreenResolution(New);
		GS.SetDisplayProperties(Id, To);
		GS.ApplyResolutionSettings(bCommandLine);
		UE_LOG(LogOTGMonitor, Display, TEXT("The course goes to %s"), *otg::monitor::Label(M, To));
		return true;
	}

	// (testing: what Settings > Display > Monitor does)
	FAutoConsoleCommand MonitorCmd(TEXT("OTG.Monitor"), TEXT("OTG.Monitor last|1|2...: the monitor the course shows on"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) {
			TArray<FString> Labels;
			const TArray<FString> Ids = otg::monitor::Choices(Labels);
			const int32 i = A.Num() ? FCString::Atoi(*A[0]) : 0;
			if (Ids.IsValidIndex(i)) otg::monitor::Choose(Ids[i]);
		}));
}

FString otg::monitor::Label(const FDisplayMetrics& M, int32 Index)
{
	if (!M.MonitorInfo.IsValidIndex(Index)) return FString();
	const FMonitorInfo& I = M.MonitorInfo[Index];
	const FIntPoint S = SizeOf(I);
	return FString::Printf(TEXT("%d: %s, %d x %d%s"), Index + 1, I.FriendlyName.IsEmpty() ? *I.Name : *I.FriendlyName, S.X, S.Y,
		I.bIsPrimary ? TEXT(" (main)") : TEXT(""));
}

int32 otg::monitor::Current(const FDisplayMetrics& M)
{
	// (the engine keeps the settings' display as the window moves, dragged or not)
	if (const UGameUserSettings* GS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		const int32 i = M.GetClosestMonitorFromIDAndIndex(GS->GetDisplayID(), GS->GetDisplayIndex());
		if (M.MonitorInfo.IsValidIndex(i)) return i;
	}
	const int32 Main = M.MonitorInfo.IndexOfByPredicate([](const FMonitorInfo& I) { return I.bIsPrimary; });
	return Main != INDEX_NONE ? Main : M.MonitorInfo.Num() - 1;
}

FIntPoint otg::monitor::CurrentSize()
{
	FDisplayMetrics M;
	FDisplayMetrics::RebuildDisplayMetrics(M);
	const int32 i = Current(M);
	return M.MonitorInfo.IsValidIndex(i) ? SizeOf(M.MonitorInfo[i]) : FIntPoint::ZeroValue;
}

FString otg::monitor::Chosen()
{
	FString S;
	if (GConfig) GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("CourseMonitor"), S, GGameUserSettingsIni);
	return S.IsEmpty() ? FString(Last) : S;
}

TArray<FString> otg::monitor::Choices(TArray<FString>& Labels)
{
	TArray<FString> Ids = { Last };
	Labels = { TEXT("The one it was last on") };
	FDisplayMetrics M;
	FDisplayMetrics::RebuildDisplayMetrics(M);
	for (int32 i = 0; i < M.MonitorInfo.Num(); i++)
	{
		Ids.Add(M.MonitorInfo[i].ID);
		Labels.Add(Label(M, i));
	}
	if (!Ids.Contains(Chosen()))
	{
		Ids.Add(Chosen());
		Labels.Add(TEXT("Your pick (not connected now)"));
	}
	return Ids;
}

void otg::monitor::Choose(const FString& Id)
{
	if (!GConfig) return;
	GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("CourseMonitor"), *Id, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	UGameUserSettings* GS = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!GS) return;
	if (Id != Last) Move(*GS, Id, false);
	GS->SaveSettings();         // (for "last" too: where it is now is where it opens)
	SOTGSecondScreen::Sync();   // (off the monitor the course took)
}

void otg::monitor::AtStart()
{
	static bool bDone = false;   // (once: a window dragged elsewhere stays there from round to round)
	if (bDone || GIsEditor) return;
	bDone = true;
	const FString Id = Chosen();
	if (Id == Last) return;
	if (UGameUserSettings* GS = GEngine ? GEngine->GetGameUserSettings() : nullptr) Move(*GS, Id, true);
}
