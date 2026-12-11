// See OTGDriverCheck.h.

#include "App/OTGDriverCheck.h"

#include "DynamicRHI.h"
#include "GenericPlatform/GenericPlatformDriver.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "RHI.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGDriver, Log, All);

namespace
{
	const TCHAR* SeenSection = TEXT("OpenTeeGolf");
	const TCHAR* SeenKey = TEXT("DriverNoticeSeen");

	otg::driver::FNotice Work()
	{
		otg::driver::FNotice N;
		if (!GDynamicRHI || !GConfig) return N;
		FGPUDriverInfo Info;
		Info.VendorId = GRHIVendorId;
		Info.AdapterGeneration = GRHIGlobals.GpuInfo.AdapterGeneration;
		Info.DeviceDescription = GRHIAdapterName;
		Info.ProviderName = TEXT("Unknown");
		Info.InternalDriverVersion = GRHIAdapterInternalDriverVersion;
		Info.UserDriverVersion = GRHIAdapterUserDriverVersion;
		Info.DriverDate = GRHIAdapterDriverDate;
		Info.RHIName = GDynamicRHI->GetName();
		FString Test;
		const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("drivertest="), Test) && !Test.IsEmpty();
		if (bTest)
		{
			Info.SetNVIDIA();
			Info.InternalDriverVersion = Info.UserDriverVersion = Test;
			if (Info.DeviceDescription.IsEmpty()) Info.DeviceDescription = TEXT("NVIDIA test card");
		}
		if (!Info.IsValid() || !Info.IsNVIDIA()) return N;
		N.Card = Info.DeviceDescription;
		N.Installed = Info.UserDriverVersion;
		N.Date = bTest ? FString() : Info.DriverDate;
		N.Suggested = FGPUDriverHelper(Info).FindSuggestedDriverVersion();
		N.Url = TEXT("https://www.nvidia.com/drivers");
		// (both as major.minor - 546.33 against 591.86 - or it isn't compared)
		const FDriverVersion Have(N.Installed), Want(N.Suggested);
		if (N.Suggested.IsEmpty() || Have.GetVersionValues().Num() != 2 || Want.GetVersionValues().Num() != 2 || Have.GetVersionValue(0) < 100) return N;
		if (!(Have < Want)) return N;
		UE_LOG(LogOTGDriver, Warning, TEXT("Graphics driver out of date: %s has %s, Unreal Engine suggests %s or newer"), *N.Card, *N.Installed, *N.Suggested);
		FString Seen;
		GConfig->GetString(SeenSection, SeenKey, Seen, GGameUserSettingsIni);
		N.bOld = bTest || Seen != N.Installed;
		return N;
	}

	otg::driver::FNotice& Notice()
	{
		static otg::driver::FNotice N = Work();
		return N;
	}
}

const otg::driver::FNotice& otg::driver::Get() { return Notice(); }

void otg::driver::Dismiss()
{
	FNotice& N = Notice();
	if (!N.bOld) return;
	N.bOld = false;
	FString Test;
	if (!GConfig || FParse::Value(FCommandLine::Get(), TEXT("drivertest="), Test)) return;   // (a test's answer isn't kept)
	GConfig->SetString(SeenSection, SeenKey, *N.Installed, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
