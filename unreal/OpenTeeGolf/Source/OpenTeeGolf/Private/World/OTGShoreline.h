// Shared by the pond, creek and bank renderers. All colours are linear.
#pragma once
#include "CoreMinimal.h"

struct FOTGShoreline
{
	enum class ERegion { Parkland = 1, Wetland, Mountain, Coastal, Resort };
	ERegion Region = ERegion::Parkland;
	const TCHAR* Name = TEXT("parkland");
	const TCHAR* Edge = TEXT("mud");
	const TCHAR* Bed = TEXT("silt");
	FLinearColor Scatter{.0048f,.0062f,.0031f};
	FLinearColor Absorption{1.55f,1.04f,1.94f};
	float Stone = .28f, Growth = 1.f, Tall = .54f, Branches = .027f;
	float BankWidth = 1.f;
	bool bDesigned = false;

	bool bSwamp = false;    // (a pond made a swamp in the course designer: Swamp)

	// A swamp's, whatever the course's region: water thick with silt and tannin, hardly a stone, its
	// shallows full of reeds and cattails, dead wood lying about
	static FOTGShoreline Swamp()
	{
		FOTGShoreline S;
		S.Region = ERegion::Wetland; S.Name = TEXT("swamp"); S.Bed = TEXT("mud"); S.bSwamp = true;
		S.Scatter = FLinearColor(.0078f,.0074f,.0026f);
		S.Absorption = FLinearColor(5.2f,5.6f,9.8f);
		S.Stone = .02f; S.Growth = 1.35f; S.Tall = .86f; S.Branches = .05f; S.BankWidth = 1.f;
		return S;
	}

	bool Mountain() const { return Region == ERegion::Mountain; }
	bool Coastal() const { return Region == ERegion::Coastal; }
	bool Wetland() const { return Region == ERegion::Wetland; }
	bool Resort() const { return Region == ERegion::Resort; }
};
