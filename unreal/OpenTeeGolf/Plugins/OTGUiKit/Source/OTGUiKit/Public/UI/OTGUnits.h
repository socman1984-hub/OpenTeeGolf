// How the game shows its numbers: imperial (yards, feet, mph, °F) or metric (metres, km/h, °C).
// One player setting (GameUserSettings.ini, [OpenTeeGolf.Units] Units=Imperial|Metric), read by
// every screen through these, so they all switch together. Display only: what's measured and
// saved stays in its own units (course metres, mph from the launch monitor, °C from the weather).

#pragma once

#include "CoreMinimal.h"

namespace otg::units
{
	// (the setting: false imperial, the default; true metric)
	OTGUIKIT_API bool Metric();
	OTGUIKIT_API void SetMetric(bool bMetric);

	// A distance in metres: "375 yd" / "343 m"
	OTGUIKIT_API FString Distance(double Metres);
	// A short length in metres (a putt, a height, a rise): "6 ft" / "1.8 m" (metres to one place under 10)
	OTGUIKIT_API FString Short(double Metres);
	// The same, as a whole number for the shot's height: "94 ft" / "29 m"
	OTGUIKIT_API FString Height(double Metres);
	// A speed in mph: "148.2 mph" / "238.5 km/h" (Places: decimals)
	OTGUIKIT_API FString Speed(double Mph, int32 Places = 0);
	// A temperature in °C: "68°F" / "20°C"
	OTGUIKIT_API FString Temperature(double Celsius);

	// The numbers alone, in the units shown (for a total, a slider, a field)
	OTGUIKIT_API double DistanceValue(double Metres);    // yards / metres
	OTGUIKIT_API double ShortValue(double Metres);       // feet / metres
	OTGUIKIT_API double SpeedValue(double Mph);          // mph / km/h
	// The units' names: "yd" / "m", "ft" / "m", "mph" / "km/h", "Yards" / "Metres"
	OTGUIKIT_API const TCHAR* DistanceUnit();
	OTGUIKIT_API const TCHAR* ShortUnit();
	OTGUIKIT_API const TCHAR* SpeedUnit();
	OTGUIKIT_API const TCHAR* DistanceWord();
}
