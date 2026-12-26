// Keep the marker in the pause menu the same colour as the tee markers on the course.
#pragma once
#include "CoreMinimal.h"

namespace otg::tees
{
	inline FLinearColor TeeColour(const FString& T)
	{
		if (T == TEXT("Black")) return FLinearColor(0.02f, 0.02f, 0.02f);
		if (T == TEXT("Blue")) return FLinearColor(0.1f, 0.25f, 0.9f);
		if (T == TEXT("White")) return FLinearColor(0.9f, 0.9f, 0.9f);
		if (T == TEXT("Gold") || T == TEXT("Yellow")) return FLinearColor(1.f, 0.72f, 0.1f);
		if (T == TEXT("Green")) return FLinearColor(0.12f, 0.55f, 0.2f);
		if (T == TEXT("Red")) return FLinearColor(0.85f, 0.08f, 0.06f);
		if (T == TEXT("Junior")) return FLinearColor(1.f, 0.45f, 0.1f);
		return FLinearColor(0.6f, 0.6f, 0.6f);
	}
}
