// The main menu's course files (see SOTGMainMenu.h): a course deleted from this computer (after an
// are-you-sure), shared as one small file, and a shared one loaded.
//
// A shared course (.otgcourse, JSON) is what a course is made of, not what it's built into: its design
// (<id>.course.json: holes, tees, pins, hazards, looks), its shapes, trees and edits (<id>.real.json
// without its heights grid) and the game's own settings for it (grass, turf, trees, ground, bridges,
// biomes: the files listed in DesignFiles) - a few hundred KB where the built course is hundreds of MB.
// Loading one puts the design in CourseSources with <id>.shared.json beside it and the settings in the
// game's folder, then queues an update: the course helper downloads its map data, heights and aerial
// photos afresh where its sharer had it, lays their shapes and edits over them (server.js runShared)
// and puts it in the game.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGNetSubsystem.h"
#include "UI/OTGUi.h"
#include "Course/OTGCourseSubsystem.h"

#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"

using namespace otg::ui;

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	const TCHAR* ShareFormat = TEXT("OpenTeeGolf course");
	const TCHAR* ShareExt = TEXT(".otgcourse");
	// (the game's own settings for a course, kept in its folder: carried in a shared one)
	const TCHAR* DesignFiles[] = { TEXT("grass.json"), TEXT("turf.json"), TEXT("trees_design.json"), TEXT("structures.json"), TEXT("ground_edits.json"),
		TEXT("bridges.json"), TEXT("biomes.json") };

	// (-shareddir=<folder>: the tests' own, and only that one looked in)
	bool TestSharedDir(FString& Dir) { return FParse::Value(FCommandLine::Get(), TEXT("shareddir="), Dir) && !Dir.IsEmpty(); }
	FString SharedDir() { FString T; return TestSharedDir(T) ? T : FPaths::Combine(FPlatformProcess::UserDir(), TEXT("OpenTeeGolf"), TEXT("Shared")); }
	FString DownloadsDir() { return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPlatformProcess::UserDir(), TEXT(".."), TEXT("Downloads"))); }

	TSharedPtr<FJsonObject> ReadJsonObject(const FString& File)
	{
		FString Text;
		TSharedPtr<FJsonObject> J;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J)) return nullptr;
		return J;
	}
	bool WriteJson(const FString& File, const TSharedRef<FJsonObject>& J, bool bPretty = false)
	{
		FString Text;
		if (bPretty) FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Text));
		else FJsonSerializer::Serialize(J, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		return FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	// (an id safe as a folder name: letters, digits, _ and -)
	FString SafeId(const FString& In)
	{
		FString Out;
		for (const TCHAR C : In) Out.AppendChar(FChar::IsAlnum(C) || C == TEXT('_') || C == TEXT('-') ? C : TEXT('_'));
		return Out.Left(80);
	}
	// A course's place on the map as text (its builder's osmType and osmId; empty: none)
	FString MapSource(const TSharedPtr<FJsonObject>& Course, FString* OutId = nullptr)
	{
		const TSharedPtr<FJsonObject>* B = nullptr;
		if (!Course.IsValid() || !Course->TryGetObjectField(TEXT("GolfSimBuilder"), B)) return FString();
		FString Type, Id;
		double N = 0;
		(*B)->TryGetStringField(TEXT("osmType"), Type);
		// (a number on the map, a name for a lost course)
		if ((*B)->HasTypedField<EJson::Number>(TEXT("osmId")) && (*B)->TryGetNumberField(TEXT("osmId"), N)) Id = FString::Printf(TEXT("%lld"), int64(N));
		else (*B)->TryGetStringField(TEXT("osmId"), Id);
		if (OutId) *OutId = Id;
		return Id.IsEmpty() ? FString() : Type + TEXT("/") + Id;
	}
	// The folder a shared course goes in: its sharer's, unless that is another course's here - then with the
	// map's number on the end, as the course builder names them (lib/builder.js courseFolder). bHave: this
	// course is there already, and loading replaces it.
	FString SharedFolder(const FString& Sources, const FString& Games, const FString& Id, const TSharedPtr<FJsonObject>& Course, bool& bHave)
	{
		FString MapId;
		const FString Map = MapSource(Course, &MapId);
		enum class EThere { Free, Same, Other };
		auto Look = [&](const FString& Folder) {
			const FString Src = FPaths::Combine(Sources, Folder, Folder + TEXT(".course.json"));
			if (FPaths::FileExists(Src)) return !Map.IsEmpty() && MapSource(ReadJsonObject(Src)) == Map ? EThere::Same : EThere::Other;
			// (only the game's copy, which doesn't say where on the map it's from: the same course if it's in the same place)
			const FString Game = FPaths::Combine(Games, Folder, TEXT("course.json"));
			if (Games.IsEmpty() || !FPaths::FileExists(Game)) return EThere::Free;
			const TSharedPtr<FJsonObject> G = ReadJsonObject(Game);
			double La = 0, Lo = 0, CLa = 0, CLo = 0;
			if (!G.IsValid() || !G->TryGetNumberField(TEXT("lat"), La) || !G->TryGetNumberField(TEXT("lon"), Lo)
				|| !Course->TryGetNumberField(TEXT("CourseLat"), CLa) || !Course->TryGetNumberField(TEXT("CourseLong"), CLo)) return EThere::Other;
			return FMath::Abs(La - CLa) < 0.005 && FMath::Abs(Lo - CLo) < 0.005 ? EThere::Same : EThere::Other;
		};
		const FString Own = Id + TEXT("_") + SafeId(MapId);
		bHave = true;
		for (const FString& F : { Id, Own }) if (Look(F) == EThere::Same) return F;
		bHave = false;
		if (Look(Id) == EThere::Free) return Id;
		FString F = Own;
		for (int32 N = 2; Look(F) != EThere::Free; ++N) F = FString::Printf(TEXT("%s_%d"), *Own, N);
		return F;
	}
	int64 FolderBytes(const FString& Dir)
	{
		int64 N = 0;
		if (Dir.IsEmpty() || !IFileManager::Get().DirectoryExists(*Dir)) return 0;
		IFileManager::Get().IterateDirectoryStatRecursively(*Dir, [&N](const TCHAR*, const FFileStatData& S) { if (!S.bIsDirectory) N += S.FileSize; return true; });
		return N;
	}
	// (a file just written, shown in its folder - not in the tests, whose Explorer windows would pile up)
	void ShowFile(const FString& F)
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("coursefilestest")) || FParse::Param(FCommandLine::Get(), TEXT("historytest"))) return;
		FPlatformProcess::ExploreFolder(*F);
	}
	FString Megabytes(int64 Bytes) { return Bytes >= 1024 * 1024 * 1024 ? FString::Printf(TEXT("%.1f GB"), Bytes / (1024.0 * 1024 * 1024)) : FString::Printf(TEXT("%.0f MB"), Bytes / (1024.0 * 1024)); }
}

UOTGHelperSubsystem* SOTGMainMenu::Helper() const
{
	UGameInstance* G = GameInstance();
	return G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
}

// Why a course can't be shared (empty: it can) - shared ones are built from the map again, so only
// those the game's course builder made (with their OpenStreetMap source) can
FString SOTGMainMenu::WhyNoShare(const FOTGCourseInfo& Info) const
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || !H->HasSource(Info.Id)) return TEXT("Only courses built in the game can be shared: this one has no map source on this computer");
	const TSharedPtr<FJsonObject> C = ReadJsonObject(FPaths::Combine(H->SourcesDir(), Info.Id, Info.Id + TEXT(".course.json")));
	const TSharedPtr<FJsonObject>* B = nullptr;
	if (!C.IsValid() || !C->TryGetObjectField(TEXT("GolfSimBuilder"), B) || !(*B)->HasField(TEXT("osmId"))) return TEXT("This course wasn't made from OpenStreetMap, so another computer couldn't build it again");
	return FString();
}

// The course as one small file in Documents\OpenTeeGolf\Shared (Where), the folder opened on it
bool SOTGMainMenu::ShareCourse(const FOTGCourseInfo& Info, FString& Where, FString& Why)
{
	Why = WhyNoShare(Info);
	if (!Why.IsEmpty()) return false;
	UOTGHelperSubsystem* H = Helper();
	const FString Src = FPaths::Combine(H->SourcesDir(), Info.Id);
	const TSharedPtr<FJsonObject> Course = ReadJsonObject(FPaths::Combine(Src, Info.Id + TEXT(".course.json")));
	if (!Course.IsValid()) { Why = TEXT("Couldn't read the course's design"); return false; }
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("format"), ShareFormat);
	Out->SetNumberField(TEXT("version"), 1);
	Out->SetStringField(TEXT("id"), Info.Id);
	Out->SetStringField(TEXT("name"), Info.Name);
	Out->SetStringField(TEXT("location"), Info.Location);
	Out->SetNumberField(TEXT("holes"), Info.Holes);
	Out->SetStringField(TEXT("shared"), FDateTime::UtcNow().ToIso8601());
	Out->SetObjectField(TEXT("course"), Course);
	// (its shapes, trees and edits - not its heights, downloaded again where it's loaded)
	if (const TSharedPtr<FJsonObject> Real = ReadJsonObject(FPaths::Combine(Src, Info.Id + TEXT(".real.json"))))
	{
		for (const TCHAR* K : { TEXT("grid"), TEXT("generated") }) Real->RemoveField(K);
		Out->SetObjectField(TEXT("real"), Real);
	}
	// (the game's own settings for it)
	const TSharedRef<FJsonObject> Files = MakeShared<FJsonObject>();
	for (const TCHAR* F : DesignFiles)
		if (const TSharedPtr<FJsonObject> J = Info.ExportDir.IsEmpty() ? nullptr : ReadJsonObject(FPaths::Combine(Info.ExportDir, F))) Files->SetObjectField(F, J);
	Out->SetObjectField(TEXT("files"), Files);
	IFileManager::Get().MakeDirectory(*SharedDir(), true);
	Where = FPaths::Combine(SharedDir(), Info.Id + ShareExt);
	if (!WriteJson(Where, Out)) { Why = TEXT("Couldn't write the file in Documents\\OpenTeeGolf\\Shared"); return false; }
	ShowFile(Where);
	return true;
}

// The course gone from this computer: the game's copy and what it was built from (a course pack's
// folder isn't the game's to delete)
bool SOTGMainMenu::DeleteCourse(const FOTGCourseInfo& Info, FString& Why)
{
	if (Info.ExportDir.IsEmpty()) { Why = TEXT("This course came with the game and can't be deleted"); return false; }
	UOTGHelperSubsystem* H = Helper();
	if (H && H->ActiveFor(Info.Id)) { Why = TEXT("It's being built or updated: wait for that to finish (or remove it from the queue on the Course builder page)"); return false; }
	bool bOk = IFileManager::Get().DeleteDirectory(*Info.ExportDir, false, true);
	if (H && H->HasSource(Info.Id)) bOk &= IFileManager::Get().DeleteDirectory(*FPaths::Combine(H->SourcesDir(), Info.Id), false, true);
	if (!bOk) Why = TEXT("Some of its files couldn't be deleted (open in another program?)");
	return bOk;
}

int64 SOTGMainMenu::CourseBytes(const FOTGCourseInfo& Info) const
{
	UOTGHelperSubsystem* H = Helper();
	return FolderBytes(Info.ExportDir) + (H && H->HasSource(Info.Id) ? FolderBytes(FPaths::Combine(H->SourcesDir(), Info.Id)) : 0);
}

// The picked course's Share and Delete, and the are-you-sure before deleting
TSharedRef<SWidget> SOTGMainMenu::CourseFileRow(const FOTGCourseInfo* Info)
{
	if (!Info || Info->ExportDir.IsEmpty()) return SNullWidget::NullWidget;
	if (Net() && Net()->InSession()) return SNullWidget::NullWidget;
	const FOTGCourseInfo I = *Info;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (ConfirmDelete == I.Id)
	{
		V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Warn).AutoWrapText(true).Text(FText::FromString(FString::Printf(
			TEXT("Delete %s from this computer? Its built course and what it was built from go (%s), with your edits to it. This can't be undone."), *I.Name, *Megabytes(CourseBytes(I)))))];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
			[
				SNew(SButton).ButtonStyle(&ButtonStyle(false)).ContentPadding(FMargin(14, 6))
				.OnClicked_Lambda([this, I]() {
					FString Why;
					ConfirmDelete.Empty();
					if (DeleteCourse(I, Why)) CourseFileNote = FString::Printf(TEXT("Deleted %s."), *I.Name);
					else CourseFileNote = Why;
					if (UOTGCourseSubsystem* S = Courses()) CourseList = S->ListCourses();
					if (Setup.CourseId == I.Id) { Setup.CourseId = CourseList.Num() ? CourseList[0].Id : FString(); Remember(); }
					AddedAt.Reset();
					Rebuild();
					return FReply::Handled();
				})
				[Text(TEXT("Yes, delete it"), 13, Warn, "Bold")]
			]
			+ SHorizontalBox::Slot().AutoWidth()[Ghost(TEXT("Keep it"), [this]() { ConfirmDelete.Empty(); Rebuild(); }, 13)]
		];
		return V;
	}
	const FString NoShare = WhyNoShare(I);
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).IsEnabled(NoShare.IsEmpty()).ToolTipText(FText::FromString(NoShare.IsEmpty()
				? FString(TEXT("Save it as one small file (its design, shapes, trees and settings - not the downloads) to send to a friend. They load it with Load a shared course; their game downloads the map data, heights and photos itself."))
				: NoShare))
			[Ghost(TEXT("Share this course"), [this, I]() { FString Where, Why; CourseFileNote = ShareCourse(I, Where, Why) ? FString::Printf(TEXT("Saved %s (%.0f KB): send that file to a friend."), *FPaths::GetCleanFilename(Where), IFileManager::Get().FileSize(*Where) / 1024.0) : Why; Rebuild(); }, 13)]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
		[Ghost(TEXT("Delete…"), [this, I]() { ConfirmDelete = I.Id; CourseFileNote.Empty(); Rebuild(); }, 13)]
	];
	if (!CourseFileNote.IsEmpty()) V->AddSlot().AutoHeight().Padding(10, 4, 0, 0)[Para(CourseFileNote, 12, Dim)];
	return V;
}

// ------------------------------------------------------------------ loading a shared course

TArray<FString> SOTGMainMenu::SharedFilesFound() const
{
	TArray<FString> Out;
	FString Test;
	for (const FString& Dir : { SharedDir(), TestSharedDir(Test) ? FString() : DownloadsDir() })
	{
		if (Dir.IsEmpty()) continue;
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *FPaths::Combine(Dir, FString(TEXT("*")) + ShareExt), true, false);
		for (const FString& N : Names) Out.AddUnique(FPaths::Combine(Dir, N));
	}
	Out.Sort([](const FString& A, const FString& B) { return IFileManager::Get().GetTimeStamp(*A) > IFileManager::Get().GetTimeStamp(*B); });
	return Out;
}

bool SOTGMainMenu::LoadShared(const FString& File, FString& Note)
{
	const TSharedPtr<FJsonObject> J = ReadJsonObject(File);
	FString Format;
	const TSharedPtr<FJsonObject>* Course = nullptr;
	if (!J.IsValid() || !J->TryGetStringField(TEXT("format"), Format) || Format != ShareFormat || !J->TryGetObjectField(TEXT("course"), Course)) { Note = TEXT("That isn't a shared course file"); return false; }
	const TSharedPtr<FJsonObject>* B = nullptr;
	if (!(*Course)->TryGetObjectField(TEXT("GolfSimBuilder"), B) || !(*B)->HasField(TEXT("osmId"))) { Note = TEXT("This shared course has no map source to build it from"); return false; }
	const FString TheirId = SafeId(J->GetStringField(TEXT("id")));
	if (TheirId.IsEmpty()) { Note = TEXT("This shared course has no name"); return false; }
	UOTGHelperSubsystem* H = Helper();
	FString Why;
	if (!H || !H->Available(&Why)) { Note = Why.IsEmpty() ? FString(TEXT("Loading a shared course needs the course helper")) : Why; return false; }
	UOTGCourseSubsystem* Subs = Courses();
	bool bHave = false;
	const FString Id = SharedFolder(H->SourcesDir(), Subs ? Subs->CoursesFolder() : FString(), TheirId, *Course, bHave);
	if (H->ActiveFor(Id)) { Note = TEXT("That course is being built already: see the Course builder page"); return false; }
	// (its design where the helper keeps courses' sources, with the shared shapes and edits beside it)
	const FString Src = FPaths::Combine(H->SourcesDir(), Id);
	IFileManager::Get().MakeDirectory(*Src, true);
	const TSharedRef<FJsonObject> Shared = MakeShared<FJsonObject>();
	Shared->SetObjectField(TEXT("course"), *Course);
	const TSharedPtr<FJsonObject>* Real = nullptr;
	if (J->TryGetObjectField(TEXT("real"), Real)) Shared->SetObjectField(TEXT("real"), *Real);
	if (!WriteJson(FPaths::Combine(Src, Id + TEXT(".course.json")), (*Course).ToSharedRef(), true) || !WriteJson(FPaths::Combine(Src, Id + TEXT(".shared.json")), Shared))
	{
		Note = TEXT("Couldn't write it in Documents\\OpenTeeGolf\\CourseSources");
		return false;
	}
	// (the game's settings for it, in its folder - the export adds the rest)
	const TSharedPtr<FJsonObject>* Files = nullptr;
	if (Subs && J->TryGetObjectField(TEXT("files"), Files))
	{
		const FString Game = FPaths::Combine(Subs->CoursesFolder(), Id);
		IFileManager::Get().MakeDirectory(*Game, true);
		for (const TCHAR* F : DesignFiles)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			if ((*Files)->TryGetObjectField(F, O)) WriteJson(FPaths::Combine(Game, F), (*O).ToSharedRef());
		}
	}
	FString Name = Id.Replace(TEXT("_"), TEXT(" "));
	J->TryGetStringField(TEXT("name"), Name);
	TWeakObjectPtr<UOTGHelperSubsystem> WeakH(H);
	UE_LOG(LogTemp, Display, TEXT("Shared course %s (%s): into %s%s"), *TheirId, *MapSource(*Course), *Id, bHave ? TEXT(", over the copy here") : TEXT(""));
	// (-sharedloadtest: written, nothing downloaded)
	if (!FParse::Param(FCommandLine::Get(), TEXT("sharedloadtest"))) H->Start([WeakH, Id](bool bOk) { if (bOk && WeakH.IsValid()) WeakH->Update(Id); });
	Note = FString::Printf(TEXT("Loading %s: its map data, heights and photos are downloading, then it's put in the game (see the Course builder page). It shows in your courses when it's ready."), *Name);
	return true;
}

TSharedRef<SWidget> SOTGMainMenu::LoadSharedPanel()
{
	const TArray<FString> Found = SharedFilesFound();
	UOTGHelperSubsystem* H = Helper();
	UOTGCourseSubsystem* Subs = Courses();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("Load a shared course"), 16, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth()[Ghost(TEXT("Open the folder"), []() { IFileManager::Get().MakeDirectory(*SharedDir(), true); FPlatformProcess::ExploreFolder(*SharedDir()); }, 12)]
		+ SHorizontalBox::Slot().AutoWidth()[Ghost(TEXT("Close"), [this]() { bShowLoadShared = false; LoadSharedNote.Empty(); Rebuild(); }, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 8)[Para(TEXT("A friend's .otgcourse file, saved in Documents\\OpenTeeGolf\\Shared or your Downloads folder. Your game downloads the course's map data, heights and aerial photos and builds it with their holes, shapes, trees and settings."), 12, Dim)];
	if (!Found.Num()) V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Para(TEXT("No shared course files found there yet."), 13)];
	for (const FString& F : Found)
	{
		const TSharedPtr<FJsonObject> J = ReadJsonObject(F);
		FString Name = FPaths::GetBaseFilename(F), Where, Id;
		if (J.IsValid()) { J->TryGetStringField(TEXT("name"), Name); J->TryGetStringField(TEXT("location"), Where); J->TryGetStringField(TEXT("id"), Id); }
		bool bHave = false;
		const TSharedPtr<FJsonObject>* Course = nullptr;
		if (H && J.IsValid() && !Id.IsEmpty() && J->TryGetObjectField(TEXT("course"), Course))
			SharedFolder(H->SourcesDir(), Subs ? Subs->CoursesFolder() : FString(), SafeId(Id), *Course, bHave);
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(13, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)]
				+ SVerticalBox::Slot().AutoHeight()[Para(Where.IsEmpty() ? FPaths::GetCleanFilename(F) : Where + TEXT("  ·  ") + FPaths::GetCleanFilename(F), 11, Dim)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).ToolTipText(FText::FromString(bHave ? TEXT("You have this course already: loading replaces your copy's design and settings with these") : TEXT("Build it in your game")))
				[Ghost(bHave ? TEXT("Load (replaces yours)") : TEXT("Load"), [this, F]() { LoadShared(F, LoadSharedNote); Rebuild(); }, 12)]
			]
		];
	}
	if (!LoadSharedNote.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Para(LoadSharedNote, 12, Gold)];
	return Card(V, FMargin(14, 12));
}

// -coursefilestest=<id>: the Play page on that course photographed with its Share and Delete (play_files),
// shared (the file left in Documents\OpenTeeGolf\Shared), its are-you-sure (play_delete - nothing deleted),
// the Load shared panel (play_loadshared - nothing loaded), then the game closed. With -sharedloadtest every
// shared file in -shareddir is loaded too, twice, without its downloads (play_loadedshared)
void SOTGMainMenu::CourseFilesTest(const FString& Id)
{
	Page = EPage::Play;
	Setup.CourseId = Id;
	TSharedRef<int32> Step = MakeShared<int32>(0);
	RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this, Step, Id](double, float) {
		auto Shot = [](const TCHAR* N) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
		const FOTGCourseInfo* Info = CourseList.FindByPredicate([&](const FOTGCourseInfo& C) { return C.Id == Id; });
		switch ((*Step)++)
		{
		case 1: Rebuild(); break;
		case 2: Shot(TEXT("play_files")); break;
		case 3:
			if (Info) { FString Where, Why; const bool bOk = ShareCourse(*Info, Where, Why); CourseFileNote = bOk ? FString::Printf(TEXT("Saved %s (%.0f KB)"), *FPaths::GetCleanFilename(Where), IFileManager::Get().FileSize(*Where) / 1024.0) : Why;
				UE_LOG(LogTemp, Display, TEXT("coursefilestest share: %s"), *CourseFileNote); }
			Rebuild();
			break;
		case 4: Shot(TEXT("play_shared")); break;
		case 5: ConfirmDelete = Id; Rebuild(); break;
		case 6: Shot(TEXT("play_delete")); break;
		case 7: ConfirmDelete.Empty(); bShowLoadShared = true; Rebuild(); break;
		case 8: Shot(TEXT("play_loadshared")); UE_LOG(LogTemp, Display, TEXT("coursefilestest found %d shared files"), SharedFilesFound().Num()); break;
		case 9:
			if (FString T; TestSharedDir(T) && FParse::Param(FCommandLine::Get(), TEXT("sharedloadtest")))
				for (int32 Pass = 0; Pass < 2; ++Pass) for (const FString& F : SharedFilesFound()) LoadShared(F, LoadSharedNote);
			Rebuild();
			break;
		case 10: Shot(TEXT("play_loadedshared")); break;
		case 12: if (GEngine) GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop;
		default: break;
		}
		return EActiveTimerReturnType::Continue;
	}));
}
