// See OTGCourseDefaults.h.

#include "World/OTGCourseDefaults.h"
#include "World/OTGBiomes.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGDefaults, Log, All);

namespace otg::defaults
{
	const TCHAR* Files[2] = { TEXT("grass.json"), TEXT("turf.json") };

	namespace
	{
		const TCHAR* Mark = TEXT(".otg_defaults");
		const TCHAR* Started = TEXT(".started");   // (in Dir: the defaults have been looked for before)

		// (the first time this runs: the courses already there only marked, keeping the game's own)
		bool FirstRun()
		{
			static const bool bFirst = [] {
				const FString F = FPaths::Combine(Dir(), Started);
				if (FPaths::FileExists(F)) return false;
				IFileManager::Get().MakeDirectory(*Dir(), true);
				FFileHelper::SaveStringToFile(FString(TEXT("Courses already here when the defaults began keep the game's own grass.")), *F);
				return true;
			}();
			return bFirst;
		}
	}

	FString Dir()
	{
		return FPaths::Combine(OTGLibrary::Dir(), TEXT("Defaults"));
	}

	bool Has()
	{
		for (const TCHAR* F : Files) if (FPaths::FileExists(FPaths::Combine(Dir(), F))) return true;
		return false;
	}

	bool Clear()
	{
		bool bOk = true;
		for (const TCHAR* F : Files)
		{
			const FString P = FPaths::Combine(Dir(), F);
			if (FPaths::FileExists(P)) bOk &= IFileManager::Get().Delete(*P, false, true, true);
		}
		return bOk;
	}

	void Stamp(const FString& CourseDir)
	{
		if (CourseDir.IsEmpty()) return;
		const FString M = FPaths::Combine(CourseDir, Mark);
		if (FPaths::FileExists(M)) return;
		FString Given;
		if (!FirstRun())
			for (const TCHAR* F : Files)
			{
				const FString From = FPaths::Combine(Dir(), F), To = FPaths::Combine(CourseDir, F);
				if (!FPaths::FileExists(From) || FPaths::FileExists(To)) continue;   // (a course's own - a shared one's - kept)
				if (IFileManager::Get().Copy(*To, *From, false, true) == COPY_OK) Given += (Given.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(F);
			}
		FFileHelper::SaveStringToFile(Given.IsEmpty() ? FString(TEXT("none")) : Given, *M);
		if (!Given.IsEmpty()) UE_LOG(LogOTGDefaults, Display, TEXT("%s: the course defaults given it (%s)"), *CourseDir, *Given);
	}
}
