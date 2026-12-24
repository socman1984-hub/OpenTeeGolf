// See OTGLMDevice.h.

#include "Devices/OTGLMDevice.h"

const TCHAR* OTGLMSection = TEXT("OpenTeeGolf.LaunchMonitor");

FString FOTGLMPlayer::Mode() const
{
	// The detection mode follows the club: putter -> putting; a wedge for a short shot (or any club
	// inside 25 yd) -> chipping, since full-swing mode can miss slow, low chips; else full swing (the
	// Mevo+'s mode 9, for nets and screens: OTGMevoWire ModeNumber).
	if (Club == TEXT("PT")) return TEXT("putting");
	const bool bWedge = Club == TEXT("PW") || Club == TEXT("AW") || Club == TEXT("GW") || Club == TEXT("SW") || Club == TEXT("LW");
	if (DistanceYd > 0 && (DistanceYd < 25 || (DistanceYd < 50 && bWedge))) return TEXT("chipping");
	return TEXT("full");
}

namespace
{
	struct FMaker
	{
		int32 Order;
		TFunction<TSharedRef<FOTGLMDevice>()> Make;
	};
	// (inside a function: the devices' files register as the module loads, in any order)
	TArray<FMaker>& LaunchMonitorMakers()
	{
		static TArray<FMaker> All;
		return All;
	}
}

FOTGLMRegister::FOTGLMRegister(int32 Order, TFunction<TSharedRef<FOTGLMDevice>()> Make)
{
	LaunchMonitorMakers().Add({ Order, MoveTemp(Make) });
}

TArray<TSharedRef<FOTGLMDevice>> OTGMakeLaunchMonitors()
{
	TArray<FMaker> Makers = LaunchMonitorMakers();
	Makers.StableSort([](const FMaker& A, const FMaker& B) { return A.Order < B.Order; });
	TArray<TSharedRef<FOTGLMDevice>> Devices;
	for (const FMaker& M : Makers) Devices.Add(M.Make());
	return Devices;
}
