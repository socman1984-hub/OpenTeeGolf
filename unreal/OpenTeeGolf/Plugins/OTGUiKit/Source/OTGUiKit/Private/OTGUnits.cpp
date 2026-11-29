// The units the game shows its numbers in: see UI/OTGUnits.h
#include "UI/OTGUnits.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	constexpr double M_TO_YD = 1.0936133, M_TO_FT = 3.2808399, MPH_TO_KMH = 1.609344;
	const TCHAR* Section = TEXT("OpenTeeGolf.Units");
	// (-1: not read yet)
	int32 GMetric = -1;
}

namespace otg::units
{
	bool Metric()
	{
		if (GMetric < 0)
		{
			FString S;
			GMetric = GConfig && GConfig->GetString(Section, TEXT("Units"), S, GGameUserSettingsIni) && S == TEXT("Metric") ? 1 : 0;
		}
		return GMetric == 1;
	}

	void SetMetric(bool bMetric)
	{
		GMetric = bMetric ? 1 : 0;
		if (!GConfig) return;
		GConfig->SetString(Section, TEXT("Units"), bMetric ? TEXT("Metric") : TEXT("Imperial"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	double DistanceValue(double M) { return Metric() ? M : M * M_TO_YD; }
	double ShortValue(double M) { return Metric() ? M : M * M_TO_FT; }
	double SpeedValue(double Mph) { return Metric() ? Mph * MPH_TO_KMH : Mph; }
	const TCHAR* DistanceUnit() { return Metric() ? TEXT("m") : TEXT("yd"); }
	const TCHAR* ShortUnit() { return Metric() ? TEXT("m") : TEXT("ft"); }
	const TCHAR* SpeedUnit() { return Metric() ? TEXT("km/h") : TEXT("mph"); }
	const TCHAR* DistanceWord() { return Metric() ? TEXT("Metres") : TEXT("Yards"); }

	FString Distance(double M) { return FString::Printf(TEXT("%d %s"), FMath::RoundToInt(DistanceValue(M)), DistanceUnit()); }

	FString Short(double M)
	{
		if (!Metric()) return FString::Printf(TEXT("%d ft"), FMath::RoundToInt(M * M_TO_FT));
		// (metres: to one place for the short ones, as a putt's 1.8 m)
		return FMath::Abs(M) < 9.95 ? FString::Printf(TEXT("%.1f m"), M) : FString::Printf(TEXT("%d m"), FMath::RoundToInt(M));
	}

	FString Height(double M) { return FString::Printf(TEXT("%d %s"), FMath::RoundToInt(ShortValue(M)), ShortUnit()); }

	FString Speed(double Mph, int32 Places)
	{
		const double V = SpeedValue(Mph);
		return Places <= 0 ? FString::Printf(TEXT("%d %s"), FMath::RoundToInt(V), SpeedUnit()) : Places == 1 ? FString::Printf(TEXT("%.1f %s"), V, SpeedUnit()) : FString::Printf(TEXT("%.2f %s"), V, SpeedUnit());
	}

	FString Temperature(double C)
	{
		return Metric() ? FString::Printf(TEXT("%d°C"), FMath::RoundToInt(C)) : FString::Printf(TEXT("%d°F"), FMath::RoundToInt(C * 1.8 + 32));
	}
}
