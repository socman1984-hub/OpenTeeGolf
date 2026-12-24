// The courses the game has, and opening one. Two kinds:
//  - exported courses: a folder each in the courses folder (Documents\OpenTeeGolf\Courses by
//    default; -courses=<folder> or the Settings page for another), written by the web version's
//    Export to Unreal. Built when opened, in the template level L_Course (AOTGRuntimeCourse).
//  - course packs (the old way: built by the Unreal Editor, make_pack.ps1): UOTGCourseData assets
//    found through the asset manager as primary assets of type OTGCourse.
// An exported course is used over a pack of the same course (-packs: the pack).
//
// Console: OTG.Courses lists them, OTG.Play <id> opens one, OTG.Range the driving range. Command
// line: -course=<id> opens one at start, -range the driving range.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Round/OTGPlayers.h"
#include "Round/OTGRange.h"
#include "OTGCourseSubsystem.generated.h"

class UOTGCourseData;

USTRUCT(BlueprintType)
struct FOTGCourseInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Id;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FString Location;
	UPROPERTY(BlueprintReadOnly) int32 Holes = 0;
	// an exported course's folder (empty: a course pack)
	UPROPERTY(BlueprintReadOnly) FString ExportDir;
	// a saved copy of another player's version (online games): whose it was (empty: your own)
	UPROPERTY(BlueprintReadOnly) FString SharedFrom;
};

UCLASS()
class OPENTEEGOLF_API UOTGCourseSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf")
	TArray<FOTGCourseInfo> ListCourses() const;

	// Where exported courses are looked for (and the setting that moves it: empty for the default)
	FString CoursesFolder() const;
	static FString DefaultCoursesFolder();
	void SetCoursesFolder(const FString& Folder);

	// The course's data (loaded), or null
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf")
	UOTGCourseData* LoadCourse(const FString& Id) const;

	// Open the course's level; the course is then Current
	UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf")
	bool PlayCourse(const FString& Id);

	// Open the driving range (otg::range, OTGRange.h: written by the game the first time, then built
	// in the template level as an exported course is); with a game, target practice on it
	bool PlayRange(const FOTGTargetGame* Game = nullptr);
	// Golf bocce on a course's par 3 (hole number): practice on that hole, played as the range's games are
	bool PlayGameOn(const FString& Id, int32 Hole, const FOTGTargetGame& Game, const FOTGRoundSetup& Base);

	UPROPERTY(BlueprintReadOnly, Category = "OpenTeeGolf")
	TObjectPtr<UOTGCourseData> Current;

	// What the menu set up for the round (the round reads it when the course's level opens)
	UPROPERTY() FOTGRoundSetup PendingSetup;
	// (the exported course read last: the menu and the round use it again rather than reading it twice)
	UPROPERTY() mutable TObjectPtr<UOTGCourseData> LastExport;
	// (its files as they were when it was read: exported again since, it's read again - LoadCourse)
	mutable FString LastExportFiles;
	// (the putt-putt's play data, made the first time it's played: AOTGMiniGolf)
	UPROPERTY() mutable TObjectPtr<UOTGCourseData> MiniGolf;
	bool bHasPendingSetup = false;
	// (a tip shown once as the next round starts: the menu's How to sets it, starting a round from a lesson)
	FString RoundTip;
	// (a shot to watch - its file: the menu's Saved shots and History set it, and the round that starts
	// only plays replays - FOTGRoundReplay::BeginWatch. From History: the round's own file and which of its
	// shots, so the rest of the round can be watched too; bAll: the ones after it play on by themselves)
	FString PendingReplay, PendingReplayRound;
	int32 PendingReplayShot = -1;
	bool bPendingReplayAll = false;
	// (target practice: the game the range opened last plays - unset, the plain range)
	TOptional<FOTGTargetGame> RangeGame;
};
