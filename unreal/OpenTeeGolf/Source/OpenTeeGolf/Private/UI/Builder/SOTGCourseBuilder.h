// Making a course in the game (the menu's "Course builder" page), as the web version's course builder
// does it, through the course helper (UOTGHelperSubsystem):
//
//  - SOTGWorldMap: a map of the world to find a course on - OpenStreetMap's map or the aerial
//    photos (tiles fetched and kept by the helper), dragged and zoomed with the mouse, every golf
//    course mapped in OpenStreetMap a dot (gold: built already), a click picks one
//  - SOTGCourseBuilder: the map, a search, and the course picked: what's mapped there (holes, greens,
//    fairways ...; which set of holes on a club with more than one), its name, then Build - the map
//    data, heights and aerial photos downloaded and the course built, then exported to the game's
//    courses folder - with how far it is; then Play. A course already in the game is edited or
//    brought up to date from the Play page (SOTGMainMenu::EditLink), not here.
//
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "UI/Builder/SOTGWorldMap.h"

class SBox;
class STextBlock;
class SEditableTextBox;
class UOTGHelperSubsystem;
class FJsonObject;
class UTexture2D;
struct FSlateBrush;

class SOTGCourseBuilder : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGCourseBuilder) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	// (each frame, before the layout - not in Tick, which runs as it's drawn: panels made there
	// are drawn once unmeasured, piled on each other)
	EActiveTimerReturnType Pulse(double Time, float Dt);
	TFunction<void(const FString& CourseId)> OnReady;   // (a course built and exported: play it)
	TFunction<void(const FString& CourseId)> OnEdit;    // (a built course to edit)
	TFunction<void(bool bForests)> OnStudio;            // (the grass biomes and forests: SOTGStudio)
	TFunction<void()> OnHowTo;                          // (the menu's How to, on building a course)
	void Refresh() { LoadBuilt(); }

private:
	UOTGHelperSubsystem* Helper() const;
	void Rebuild();
	TSharedRef<SWidget> PickedCard();
	TSharedRef<SWidget> JobCard();
	void Pick(int32 I, bool bFly);
	// (one of the map key's switches: its dot and name, ticked when shown; a click turns it off or on)
	TSharedRef<SWidget> KeySwitch(const FString& Label, const FSlateBrush* Dot, float DotSize, bool SOTGWorldMap::* Flag);
	void LoadWorld();
	void LoadBuilt();
	void Search();
	void Check();
	void StartBuild();
	// Choosing what to build: the map on the aerial photos with a box round the course - what's in it
	// is built, a neighbouring course too - and how far the distant land reaches (Build opens it)
	void OpenArea();
	void CloseArea();
	bool bChoosing = false;
	SOTGWorldMap::FArea OwnArea;   // (the course's own, as the helper first gave it)
	bool bAreaChanged = false;     // (the player moved or resized the box)
	FString FarKm = TEXT("40");    // (km the distant land reaches: 10, 20, 40)
	FString LayerBefore;
	int32 CheckSerial = 0;         // (a newer look at what's mapped wins over one still coming)
	void JobDone(const struct FOTGHelperJob& Job);

	TSharedPtr<SOTGWorldMap> Map;
	TSharedPtr<SBox> Side, Lower;
	FString NameDraft;
	TSharedPtr<SEditableTextBox> SearchBox, NameBox;
	TArray<FOTGMapCourse> Courses;        // (the world's, then what a search found)
	TMap<int64, int32> ById;              // (osm id -> index in Courses)
	TArray<int32> Found;                  // (the last search's)
	int32 Picked = INDEX_NONE;
	int32 WorldFrom = 0;
	bool bWorldDone = false, bWorldAsking = false;
	double NextWorld = 0;
	FString WorldError;      // (why the list isn't coming: the course helper's failure, shown until it answers)
	float WorldProgress = 0;
	int32 WorldSeeded = 0;   // (courses from the list that comes with the game)
	FString Status;
	// the course picked: what's mapped there
	TSharedPtr<FJsonObject> Checked;
	bool bChecking = false, bCheckFailed = false;
	double CheckStarted = 0;   // (when the look at what's mapped began: the seconds shown with its bar)
	FString Group;
	// the courses built (the helper's), and the ones the game has
	struct FBuilt { FString Id, Name, Location; int64 OsmId = 0; bool bInGame = false; };
	TArray<FBuilt> Built;
	// a build going on: export it when it's done
	FString ReadyId;
	FDelegateHandle JobHandle;
	FString JobShown;
	// a built course's aerial photos: every source's, scored, the one in use marked; a click on
	// another puts it in use and gets the course ready for the game again (SOTGCourseBuilderPhotos.cpp)
	struct FPhotoChoice
	{
		FString Provider, Name, Error, ThumbFile;
		float Aspect = 1;
		bool bScored = false, bInUse = false, bBest = false, bDownloaded = false, bNone = false;
		double Clarity = 0, Sharp = 0, Colour = 0, Total = 0;
		TStrongObjectPtr<UTexture2D> Tex;
		TSharedPtr<FSlateBrush> Brush;
	};
	TArray<FPhotoChoice> Photos;
	FString PhotosFor, PhotoPick, PhotoAttribution, PhotoBusy, PhotoStatus;
	bool bPhotosLoading = false, bPhotosFailed = false;
	void LoadPhotos(const FString& CourseId);
	void ReadPhotos(const TSharedPtr<FJsonObject>& O);
	void ChoosePhoto(const FString& Provider);
	TSharedRef<SWidget> PhotoPicker(const FString& CourseId, bool bInGame);
	// the player's own GeoTIFF heights, which a build uses where they cover the course: picked, listed
	// and removed (SOTGCourseBuilderTerrain.cpp). Covers: -1 not known, else whether it reaches the course picked
	struct FTerrainFile { FString Name, About, Error; int32 Covers = -1; };
	TArray<FTerrainFile> TerrainFiles;
	TSharedPtr<SBox> TerrainBox;
	FString TerrainStatus, TerrainAsk, TestTerrain;   // (TerrainAsk: the one about to be removed, asked about first)
	bool bTerrainBusy = false, bTerrainBad = false;
	int32 TerrainSerial = 0;
	void LoadTerrain();
	void PickTerrain();
	void AddTerrain(const FString& File);
	void RemoveTerrain(const FString& Name);
	void RebuildTerrain();
	// (-buildertest=<words>: search, pick the first, a screenshot; -buildertestbuild: build it too,
	// and quit when it's in the game; -buildertestarea: the box shown, made bigger, and looked at -
	// testing without the mouse)
	FString TestQuery;
	int32 TestStep = 0;
	double TestAt = 0;
	bool bTestBuild = false;
};
