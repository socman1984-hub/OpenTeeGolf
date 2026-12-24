// The structure designer (the course designer's Structures tab): buildings, fences, roads and train
// tracks put on the course where you click. A building goes down at the size picked and is then turned,
// moved, sized and given other looks (Randomize: another look at the same size; Previous look goes
// back); a line goes from click to click until it's finished. Everything is seen at once and met by
// the ball (OnChanged: AOTGRound::RefreshBridges). The same list as the course editor's map
// (OTGStructures.h): what's put up there shows here, and the other way round.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "World/OTGStructures.h"

class AOTGRuntimeCourse;
class SBox;

class SOTGStructureDesigner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGStructureDesigner) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open(AOTGRuntimeCourse* Course);
	TFunction<void()> OnChanged;   // (what's there changed: what the ball hits too)
	bool WorldClick(const FVector& Origin, const FVector& Dir, bool bGround, const FVector& Ground);
	void Undo();
	void Redo();

	// (testing, as its panel and clicks would: OTG.Structures ...)
	void TestAdd(const FString& What, const TArray<FVector2D>& Pts);
	void TestEdit(const FString& Field, const FString& Value);
	const FString& Picked() const { return Sel; }

private:
	enum class ETool : uint8 { Pick, Add, Move };
	void Rebuild();
	void Apply();
	void Change();                                // (before each change: one undo step)
	void Step(TArray<FOTGStructures>& From, TArray<FOTGStructures>& To, const FString& Say);
	void Place(const FVector2D& At);
	void AddPoint(const FVector2D& At);
	void Randomize(bool bBack);
	void SetTool(ETool T);
	void Finish(const FString& Say);
	bool IsLine() const { return FOTGPlacedLine::Kinds().Contains(What); }
	TSharedRef<SWidget> BuildingPanel();
	TSharedRef<SWidget> LinePanel();
	// The course's own buildings (the map's): picked, taken out, put back, or changed into one of the
	// player's where it stands, to size, turn and give other looks. SelMap: the picked one's key
	TSharedRef<SWidget> MapPanel();
	int32 MapAt() const;                          // (which of the course's MapBuildings SelMap is; -1 none)
	void TakeOutMap();
	void PutBackMap();
	void MakeMine();
	void Pick(const FString& Id) { Sel = Id; SelMap.Empty(); }
	FString SelMap;

	TWeakObjectPtr<AOTGRuntimeCourse> Course;
	FOTGStructures Edit;
	TArray<FOTGStructures> UndoStack, RedoStack;
	ETool Tool = ETool::Pick;
	FString What = TEXT("house");                 // (what Add puts up: a building's type or a line's kind)
	FString Sel;                                  // (the picked thing's id)
	FString Drawing;                              // (the line being drawn: its id once it has two points)
	bool bFirst = false;                          // (its first point clicked, the second to come)
	FVector2D First = FVector2D::ZeroVector;
	TMap<FString, FVector2f> NewSize;             // (the size the next building of a type gets: the last used)
	TMap<FString, FString> NewLook;               // (the look a line's kind gets)
	FString NewStyle;
	int32 NewStoreys = 0;
	float NewYaw = 0;
	TMap<FString, TArray<TPair<int32, FString>>> Looks;   // (each building's looks before this one: seed, style)
	bool bSliding = false;                        // (a slider held: one undo step for all of it)
	TSharedPtr<SBox> Body;
	FString Status;
};
