// A regional baseline for one course. The evidence comes from the export,
// never from the weather selected for the current round.
#pragma once
#include "CoreMinimal.h"

namespace otg::region
{
	enum class ERegion { Temperate, Alpine, Warm, Dry, Links, Pacific };

	struct FEvidence
	{
		double Latitude=0, Longitude=0, Elevation=0, Relief=0;
		double TreesPerHa=0, Tan=0, Blue=0, Green=0;
		bool Sea=false, NamedLinks=false, NamedDesert=false;

		ERegion Classify() const
		{
			const double Lat=FMath::Abs(Latitude);
			const bool Located=Lat>0 || Longitude!=0;
			const bool Low=Elevation<550.;
			const bool Southwest=Latitude>=28 && Latitude<38.5 && Longitude>=-117.5 && Longitude<-103.;
			const bool Gulf=Latitude>=23 && Latitude<32.5 && Longitude>-98 && Longitude<-79.;
			const bool Pacific=Sea && Latitude>31 && Latitude<43 && Longitude<-116 && Longitude>-126;
			const bool Highland=(Elevation>1000 && Relief>210) || (Relief>450 && Lat>40) || Elevation>2250;
			// Irrigation can make a desert fairway greener than its surroundings.
			// Pale bunkers or a winter photograph alone are weak evidence.
			if (NamedDesert || (Southwest && !Sea && Elevation<1550 && TreesPerHa<46
				&& (Tan>.065 || Green<.29 || (Latitude<35.5 && Elevation<850)))) return ERegion::Dry;
			if (Highland) return ERegion::Alpine;
			if (Pacific) return ERegion::Pacific;
			if (NamedLinks || (Low && Lat>=44 && TreesPerHa<17 && (Sea || Blue>.055 || Lat>=50))) return ERegion::Links;
			if (Low && Gulf) return ERegion::Warm;
			if (!Sea && Tan>.23 && Tan>Green*.75 && TreesPerHa<45 && Blue<.08) return ERegion::Dry;
			if (Low && Located && Lat<33) return ERegion::Warm;
			if (Sea && TreesPerHa<14 && Low) return ERegion::Links;
			return ERegion::Temperate;
		}
	};

	struct FProfile
	{
		const TCHAR* Name;
		const TCHAR* Fairway;
		const TCHAR* RoughSpecies;
		FLinearColor Cut, Rough, Native, Leaf, Rock, Soil;
		float Broadleaf, Haze, Mist, WildDensity;
	};

	inline const FProfile& Profile(ERegion Region)
	{
		// Linear multipliers are applied to the course's existing palette.
		// Broadleaf is a prior for unmanaged trees, blended with the survey.
		static const FProfile Profiles[]={
			{TEXT("parkland"),TEXT("ryegrass"),TEXT("ryegrass"),
			 {.89f,1.04f,.96f},{.82f,.98f,.94f},{.90f,.97f,.85f},{.91f,1.04f,.91f},{.97f,.97f,.94f},{.78f,.86f,.78f},
			 .84f,1.02f,1.08f,1.f},
			{TEXT("alpine"),TEXT("bentgrass"),TEXT("fescue"),
			 {.92f,1.f,1.12f},{.87f,.96f,1.09f},{.98f,.98f,1.05f},{.83f,.98f,1.14f},{1.09f,1.15f,1.24f},{.84f,.90f,.94f},
			 .1f,.88f,.83f,.88f},
			{TEXT("warm"),TEXT("bermuda"),TEXT("bermuda"),
			 {.91f,1.12f,.9f},{.83f,1.08f,.88f},{.83f,1.08f,.84f},{.91f,1.09f,.88f},{1.18f,1.10f,.96f},{.79f,.85f,.72f},
			 .69f,1.18f,1.29f,1.15f},
			{TEXT("desert"),TEXT("bermuda"),TEXT("bermuda"),
			 {1.03f,1.02f,.87f},{1.24f,1.03f,.76f},{1.63f,1.08f,.72f},{1.13f,.94f,.79f},{1.41f,.95f,.67f},{1.58f,1.22f,.87f},
			 .34f,.76f,.23f,.31f},
			{TEXT("links"),TEXT("fescue"),TEXT("fescue"),
			 {1.12f,1.04f,.96f},{1.24f,1.08f,.89f},{1.43f,1.13f,.92f},{1.10f,.98f,.86f},{.91f,.96f,1.03f},{1.29f,1.19f,1.03f},
			 .26f,1.16f,1.22f,1.12f},
			{TEXT("pacific"),TEXT("ryegrass"),TEXT("fescue"),
			 {.95f,1.02f,1.05f},{1.09f,1.01f,.88f},{1.32f,1.06f,.83f},{.80f,.93f,.93f},{1.18f,1.09f,.95f},{1.18f,1.08f,.95f},
			 .23f,1.23f,1.36f,.81f}
		};
		return Profiles[static_cast<int32>(Region)];
	}
}
