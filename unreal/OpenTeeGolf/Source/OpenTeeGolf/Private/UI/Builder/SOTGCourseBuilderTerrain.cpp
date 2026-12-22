// The course builder's Your own terrain card (see SOTGCourseBuilder.h): the player's own GeoTIFF
// heights, picked with Windows' own file window, listed and removed. The course helper checks and
// keeps them (lib/terrainfiles.js, /api/terrain), and every build or update of a course they cover
// uses them. Where the game has no file window (Linux) the helper's page is opened instead.

#include "UI/Builder/SOTGCourseBuilder.h"

#include "UI/OTGUi.h"
#include "Async/Async.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/SWindow.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <shobjidl.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

#include "UI/Builder/SOTGBuilderShared.h"

#if PLATFORM_WINDOWS
namespace
{
	// Windows' Open window for one GeoTIFF, over the game's (Owner). Waits for the player: run on a
	// thread of its own, so the game and its launch monitor carry on. Empty: cancelled; Why: it failed.
	FString AskForTerrainFile(void* Owner, FString& Why)
	{
		FString Out;
		const HRESULT Com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
		IFileOpenDialog* D = nullptr;
		HRESULT Hr = CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&D));
		if (SUCCEEDED(Hr))
		{
			const COMDLG_FILTERSPEC Types[] = { { L"GeoTIFF heights (*.tif, *.tiff)", L"*.tif;*.tiff" } };
			FILEOPENDIALOGOPTIONS Opts = 0;
			D->GetOptions(&Opts);
			D->SetOptions(Opts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR);
			D->SetFileTypes(1, Types);
			D->SetTitle(L"Add your own terrain");
			Hr = D->Show((HWND)Owner);
			IShellItem* Item = nullptr;
			if (SUCCEEDED(Hr) && SUCCEEDED(Hr = D->GetResult(&Item)))
			{
				PWSTR Path = nullptr;
				if (SUCCEEDED(Hr = Item->GetDisplayName(SIGDN_FILESYSPATH, &Path))) { Out = Path; CoTaskMemFree(Path); }
				Item->Release();
			}
			D->Release();
		}
		if (FAILED(Hr) && Hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) Why = FString::Printf(TEXT("Windows' file window didn't open (0x%08x)"), uint32(Hr));
		if (SUCCEEDED(Com)) CoUninitialize();
		return Out;
	}
}
#endif

void SOTGCourseBuilder::LoadTerrain()
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || !H->Available()) { RebuildTerrain(); return; }
	// (with a course picked: whether each file reaches it)
	const FString Q = Courses.IsValidIndex(Picked) ? FString::Printf(TEXT("?lat=%.6f&lon=%.6f"), Courses[Picked].Lat, Courses[Picked].Lon) : FString();
	const int32 Serial = ++TerrainSerial;
	TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	H->Get(TEXT("/api/terrain") + Q, [Weak, Serial](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
		const TSharedPtr<FJsonObject> O = J.IsValid() ? J->AsObject() : nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (!Self.IsValid() || Serial != Self->TerrainSerial || Code != 200 || !O.IsValid() || !O->TryGetArrayField(TEXT("files"), Rows)) return;
		Self->TerrainFiles.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Rows)
		{
			const TSharedPtr<FJsonObject> F = V->AsObject();
			if (!F.IsValid()) continue;
			FTerrainFile T;
			F->TryGetStringField(TEXT("name"), T.Name);
			F->TryGetStringField(TEXT("error"), T.Error);
			if (T.Error.IsEmpty())
			{
				FString Crs;
				double Res = 0, W = 0, Hi = 0, Mb = 0;
				F->TryGetStringField(TEXT("crs"), Crs);
				F->TryGetNumberField(TEXT("resolution"), Res);
				F->TryGetNumberField(TEXT("widthM"), W);
				F->TryGetNumberField(TEXT("heightM"), Hi);
				F->TryGetNumberField(TEXT("mb"), Mb);
				T.About = FString::Printf(TEXT("%s · %g m · %.1f × %.1f km · %.1f MB"), *Crs, Res, W / 1000, Hi / 1000, Mb);
				bool bCovers = false;
				if (F->TryGetBoolField(TEXT("covers"), bCovers)) T.Covers = bCovers ? 1 : 0;
			}
			Self->TerrainFiles.Add(MoveTemp(T));
		}
		Self->RebuildTerrain();
	});
}

void SOTGCourseBuilder::PickTerrain()
{
	if (bTerrainBusy) return;
#if PLATFORM_WINDOWS
	bTerrainBusy = true;
	TerrainStatus.Empty();
	RebuildTerrain();
	void* Owner = nullptr;
	if (const TSharedPtr<SWindow> W = FSlateApplication::Get().FindWidgetWindow(AsShared()))
		if (W->GetNativeWindow().IsValid()) Owner = W->GetNativeWindow()->GetOSWindowHandle();
	TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	Async(EAsyncExecution::Thread, [Weak, Owner]() {
		FString Why;
		const FString File = AskForTerrainFile(Owner, Why);
		AsyncTask(ENamedThreads::GameThread, [Weak, File, Why]() {
			TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->bTerrainBusy = false;
			if (!File.IsEmpty()) { Self->AddTerrain(File); return; }
			Self->TerrainStatus = Why;
			Self->bTerrainBad = !Why.IsEmpty();
			Self->RebuildTerrain();
		});
	});
#else
	UOTGHelperSubsystem* H = Helper();
	if (H && H->GetPort() > 0) FPlatformProcess::LaunchURL(*FString::Printf(TEXT("http://127.0.0.1:%d/builder.html#own-terrain"), H->GetPort()), nullptr, nullptr);
	else { TerrainStatus = TEXT("The course helper isn't running yet: try again in a moment"); bTerrainBad = true; RebuildTerrain(); }
#endif
}

void SOTGCourseBuilder::AddTerrain(const FString& File)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || bTerrainBusy) return;
	bTerrainBusy = true;
	bTerrainBad = false;
	TerrainStatus = FString::Printf(TEXT("Checking and copying %s…"), *FPaths::GetCleanFilename(File));
	RebuildTerrain();
	const TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
	B->SetStringField(TEXT("path"), File);
	FString Body;
	FJsonSerializer::Serialize(B, TJsonWriterFactory<>::Create(&Body));
	TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	H->Request(TEXT("POST"), TEXT("/api/terrain"), Body, [Weak](int32 Code, TSharedPtr<FJsonValue> J, const FString& Text) {
		TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		const TSharedPtr<FJsonObject> O = J.IsValid() ? J->AsObject() : nullptr;
		FString Name, Err;
		if (O.IsValid()) { O->TryGetStringField(TEXT("name"), Name); O->TryGetStringField(TEXT("error"), Err); }
		Self->bTerrainBusy = false;
		Self->bTerrainBad = Code != 200 || Name.IsEmpty();
		Self->TerrainStatus = !Self->bTerrainBad ? FString::Printf(TEXT("Added %s. The next build of a course it covers uses it. For one you've already built, press Update its map data on the Play page."), *Name)
			: !Err.IsEmpty() ? Err : Code == 0 && !Text.IsEmpty() ? Text : FString::Printf(TEXT("The file couldn't be added (%d)"), Code);
		Self->RebuildTerrain();
		Self->LoadTerrain();
	});
}

void SOTGCourseBuilder::RemoveTerrain(const FString& Name)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || bTerrainBusy) return;
	bTerrainBusy = true;
	TerrainAsk.Empty();
	TerrainStatus.Empty();
	RebuildTerrain();
	TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	H->Request(TEXT("DELETE"), TEXT("/api/terrain/") + FGenericPlatformHttp::UrlEncode(Name), FString(), [Weak, Name](int32 Code, TSharedPtr<FJsonValue>, const FString&) {
		TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		Self->bTerrainBusy = false;
		Self->bTerrainBad = Code != 200;
		if (Self->bTerrainBad) Self->TerrainStatus = FString::Printf(TEXT("%s couldn't be removed (is a build using it?)"), *Name);
		Self->RebuildTerrain();
		Self->LoadTerrain();
	});
}

void SOTGCourseBuilder::RebuildTerrain()
{
	if (!TerrainBox.IsValid()) return;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("Your own lidar heights (.tif)"), 13, Soft)]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).IsEnabled(!bTerrainBusy).ToolTipText(FText::FromString(TEXT("A GeoTIFF of ground heights (one band, in meters or feet; UTM or latitude/longitude). Every build or update of a course it covers uses it in place of the downloaded elevation. Where the file stops, the downloaded elevation carries on.")))
			[Button(TEXT("Add terrain file"), [this]() { PickTerrain(); }, 12)]
		]
	];
	if (!TerrainStatus.IsEmpty())
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11, "Bold")).ColorAndOpacity(bTerrainBad ? Warn : bTerrainBusy ? Soft : Green).WrapTextAt(400).Text(FText::FromString(TerrainStatus))];
	if (TerrainFiles.Num())
	{
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (const FTerrainFile& T : TerrainFiles)
		{
			const FString Name = T.Name;
			TSharedRef<SVerticalBox> About = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).WrapTextAt(270).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping).Text(FText::FromString(Name))]
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(T.Error.IsEmpty() ? Soft : Warn).WrapTextAt(270).Text(FText::FromString(T.Error.IsEmpty() ? T.About : TEXT("Can't be used: ") + T.Error))];
			if (T.Covers >= 0)
				About->AddSlot().AutoHeight()[Text(T.Covers ? TEXT("Covers the course picked") : TEXT("Doesn't reach the course picked"), 10, T.Covers ? Green : Warn)];
			TSharedRef<SHorizontalBox> Do = SNew(SHorizontalBox);
			if (TerrainAsk == Name)
			{
				Do->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Button(TEXT("Yes, remove"), [this, Name]() { RemoveTerrain(Name); }, 11)];
				Do->AddSlot().AutoWidth()[Button(TEXT("Keep"), [this]() { TerrainAsk.Empty(); RebuildTerrain(); }, 11)];
			}
			else Do->AddSlot().AutoWidth()[Button(TEXT("Remove"), [this, Name]() { TerrainAsk = Name; RebuildTerrain(); }, 11)];
			Rows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[About]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 4, 0)[SNew(SBox).IsEnabled(!bTerrainBusy)[Do]]
			];
		}
		// (many files scroll, so the course picked below keeps its room)
		V->AddSlot().AutoHeight()[SNew(SBox).MaxDesiredHeight(150)[SNew(SScrollBox) + SScrollBox::Slot()[Rows]]];
	}
	TerrainBox->SetContent(Box(V, FMargin(12, 8), Solid));
}
