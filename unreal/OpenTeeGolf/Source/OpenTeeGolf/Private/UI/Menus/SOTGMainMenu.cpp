// See SOTGMainMenu.h: the menu's frame, its tabs and the update bar. (The web version's menu:
// public/index.html and players-menu.js.)

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "Round/OTGShotRecord.h"
#include "Round/OTGRoundKeep.h"
#include "TimerManager.h"
#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "Round/OTGMiniGolf.h"
#include "UI/Builder/SOTGCourseBuilder.h"
#include "UI/Editor/SOTGCourseEditor.h"
#include "UI/Builder/SOTGStudio.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "GeneralProjectSettings.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "App/OTGUpdateSubsystem.h"
#include "App/OTGDriverCheck.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGNetSubsystem.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Dom/JsonValue.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Course/OTGTextures.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Course/OTGCourseData.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "UI/OTGUi.h"
#include "Round/OTGWeather.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Engine/Texture2D.h"

using namespace otg::ui;

#include "UI/Menus/SOTGMenuStyle.h"

// ------------------------------------------------------------------ the main menu

UOTGCourseSubsystem* SOTGMainMenu::Courses() const
{
	UGameInstance* GI = GameInstance();
	return GI ? GI->GetSubsystem<UOTGCourseSubsystem>() : nullptr;
}

const FSlateBrush* SOTGMainMenu::ThumbOf(const FString& Id)
{
	const FString Key = Id + (bModern ? TEXT("#modernThumb") : TEXT("#thumb"));
	if (const TSharedPtr<FSlateBrush>* B = Photos.Find(Key)) return B->Get();
	ThumbsWanted.AddUnique(Id);
	static FSlateBrush Waiting = []() { FSlateBrush B; B.TintColor = FLinearColor(0.06f, 0.1f, 0.07f, 1.f); return B; }();
	return &Waiting;
}

void SOTGMainMenu::Tick(const FGeometry& Geometry, const double Time, const float Dt)
{
	SCompoundWidget::Tick(Geometry, Time, Dt);
	// (the rows asked for their photos as they were drawn, the latest first: as many as fit in 8 ms a
	// frame - a small cached file each, after the first time)
	for (const double Until = FPlatformTime::Seconds() + 0.008; ThumbsWanted.Num() && FPlatformTime::Seconds() < Until;) PhotoOf(ThumbsWanted.Pop(), EPhoto::Thumb);
	// (pictures asked of the helper: each course's folder looked at every few seconds for 3 minutes;
	// one that comes shown at once)
	if (CardsAsked.Num() && FPlatformTime::Seconds() >= CardsNextLook)
	{
		CardsNextLook = FPlatformTime::Seconds() + 4;
		bool bNew = false;
		for (auto It = CardsAsked.CreateIterator(); It; ++It)
		{
			const FString Id = *It;
			const FOTGCourseInfo* Info = CourseList.FindByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Id; });
			if (!Info || FPaths::FileExists(FPaths::Combine(Info->ExportDir, TEXT("card.json"))))
			{
				It.RemoveCurrent();
				CourseCards.Remove(Id);
				if (CardOf(Id)) { Photos.Remove(Id + TEXT("#thumb")); Photos.Remove(Id + TEXT("#modernThumb")); Photos.Remove(Id + TEXT("#header")); bNew = true; }
			}
		}
		if (FPlatformTime::Seconds() - CardsAskedAt > 180) CardsAsked.Reset();
		if (bNew) { if (Page == EPage::Play) Rebuild(); }
	}
	// (the caddie's setup with a download going: its progress asked for again)
	if ((Page == EPage::Caddie || Page == EPage::Commentary) && CaddieNextPoll > 0 && FPlatformTime::Seconds() >= CaddieNextPoll) { CaddieNextPoll = 0; CaddieRefresh(); }
	// (the online game changed: its page again; and a new course here, the course list again)
	if (UOTGNetSubsystem* N = Net(); N && N->Revision() != SeenNetRev)
	{
		const bool bHadCourse = SeenNetRev >= 0;
		SeenNetRev = N->Revision();
		if (bHadCourse && N->CourseReady()) if (UOTGCourseSubsystem* C = Courses())
		{
			CourseList = C->ListCourses();
			// The Play arrows use indices into the current library.
			if (bModern && Page == EPage::Play && PlayView == EPlayView::Home) Rebuild();
		}
		if (Page == EPage::Online) Rebuild();
	}
}

const FSlateBrush* SOTGMainMenu::PhotoOf(const FString& Id, EPhoto Kind)
{
	const FString Key = Id + (Kind == EPhoto::Thumb ? (bModern ? TEXT("#modernThumb") : TEXT("#thumb")) : Kind == EPhoto::Header ? TEXT("#header") : TEXT(""));
	if (const TSharedPtr<FSlateBrush>* B = Photos.Find(Key)) return B->Get();
	UTexture2D* Tex = nullptr;
	if (bModern && Kind == EPhoto::Thumb)
	{
		const FOTGCourseInfo* Entry = CourseList.FindByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Id; });
		if (Entry) for (const FString& File : otg::menu::Covers(Id, Entry->ExportDir))
		{
			if (!FPaths::FileExists(File)) continue;
			Tex = otg::LoadTexture(File, otg::ETexKind::Photo, 512, GetTransientPackage());
			if (!Tex) continue;
			FolderPhotos.Add(Key, TStrongObjectPtr<UTexture2D>(Tex));
			TSharedPtr<FSlateBrush> Small = MakeShared<FSlateBrush>();
			Small->SetResourceObject(Tex);
			Small->ImageSize = FVector2D(108,72);
			Photos.Add(Key,Small);
			return Small.Get();
		}
	}
	// (its picture from the web: the list's thumbnail, and the course picked's if it's a photo - a
	// logo there goes over the aerial photo instead)
	if (const FCard* C = Kind != EPhoto::Backdrop ? CardOf(Id) : nullptr; C && (Kind == EPhoto::Thumb || !C->bLogo))
	{
		const FString TexKey = Id + TEXT("#cardtex");
		if (const TStrongObjectPtr<UTexture2D>* Have = FolderPhotos.Find(TexKey)) Tex = Have->Get();
		else
		{
			otg::FPicture Px;
			if ((Tex = otg::LoadTexture(C->File, otg::ETexKind::Photo, 512, GetTransientPackage(), &Px)))
			{
				FolderPhotos.Add(TexKey, TStrongObjectPtr<UTexture2D>(Tex));
				// (a logo's background: if it's see-through round the edges, light behind a dark logo and
				// dark behind a light one; if not, its own edge colour, so it runs on into the box)
				if (C->bLogo && Px.Channels == 4 && Px.W > 0 && Px.H > 0)
				{
					double Clear = 0, Lum = 0, Wt = 0, Edge[3] = { 0, 0, 0 }, EdgeN = 0;
					const int32 N = Px.W * Px.H;
					for (int32 i = 0; i < N; i++)
					{
						const uint8* P = &Px.Pixels[i * 4];   // (BGRA)
						const double A = P[3] / 255.0;
						if (A < 0.1) Clear++;
						Lum += A * (0.2126 * P[2] + 0.7152 * P[1] + 0.0722 * P[0]) / 255.0;
						Wt += A;
						const int32 x = i % Px.W, y = i / Px.W;
						if (x == 0 || y == 0 || x == Px.W - 1 || y == Px.H - 1) { Edge[0] += P[2]; Edge[1] += P[1]; Edge[2] += P[0]; EdgeN++; }
					}
					FCard& Mine = CourseCards.FindChecked(Id).GetValue();
					if (Clear / N > 0.05) Mine.Bg = (Wt > 0 && Lum / Wt > 0.55) ? FLinearColor(0.05f, 0.09f, 0.06f, 1.f) : FLinearColor(0.92f, 0.93f, 0.9f, 1.f);
					else if (EdgeN > 0) Mine.Bg = FLinearColor(FColor(uint8(Edge[0] / EdgeN), uint8(Edge[1] / EdgeN), uint8(Edge[2] / EdgeN)));
				}
			}
		}
		if (Tex)
		{
			TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
			Brush->SetResourceObject(Tex);
			const float TW = float(Tex->GetSizeX()), TH = float(FMath::Max(1, Tex->GetSizeY()));
			if (C->bLogo) Brush->ImageSize = FVector2D(TW, TH);   // (whole: the row scales it to fit)
			else
			{
				// (a photo: the middle of it, cut to the box's 3:2)
				Brush->ImageSize = Kind == EPhoto::Thumb ? FVector2D(108, 72) : FVector2D(300, 200);
				const float Want = 1.5f, Have = TW / TH;
				const float U = Have > Want ? Want / Have : 1.f, V = Have > Want ? 1.f : Have / Want;
				Brush->SetUVRegion(FBox2f(FVector2f(0.5f - U / 2, 0.5f - V / 2), FVector2f(0.5f + U / 2, 0.5f + V / 2)));
			}
			Photos.Add(Key, Brush);
			return Brush.Get();
		}
	}
	// (an exported course: its photo from the folder, smaller; a pack: the pack's)
	if (const FOTGCourseInfo* Info = CourseList.FindByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Id; }); Info && !Info->ExportDir.IsEmpty())
	{
		const FString Photo = FPaths::Combine(Info->ExportDir, TEXT("photo.jpg"));
		if (Kind == EPhoto::Thumb && !FolderPhotos.Contains(Id))
		{
			// (a list's thumbnail: a small copy kept in Saved/CourseThumbs, named for the photo's size and
			// date and its colour file's, so a new photo makes a new one - never the whole photo)
			IFileManager& FM = IFileManager::Get();
			const FString Colour = FPaths::Combine(Info->ExportDir, TEXT("photo_colour.png"));
			const uint32 Stamp = GetTypeHash(FString::Printf(TEXT("%lld|%s|%s|1"), FM.FileSize(*Photo), *FM.GetTimeStamp(*Photo).ToString(), *FM.GetTimeStamp(*Colour).ToString()));
			const FString Cache = FPaths::ProjectSavedDir() / TEXT("CourseThumbs") / FString::Printf(TEXT("%s-%08x.jpg"), *Id, Stamp);
			const FString ThumbKey = Id + TEXT("#thumbtex");
			if (const TStrongObjectPtr<UTexture2D>* Have = FolderPhotos.Find(ThumbKey)) Tex = Have->Get();
			else if ((Tex = otg::LoadPhotoThumb(Photo, Cache, 512, GetTransientPackage()))) FolderPhotos.Add(ThumbKey, TStrongObjectPtr<UTexture2D>(Tex));
		}
		else if (const TStrongObjectPtr<UTexture2D>* Have = FolderPhotos.Find(Id)) Tex = Have->Get();
		else if ((Tex = otg::LoadTexture(Photo, otg::ETexKind::Photo, 1024, GetTransientPackage())))
			FolderPhotos.Add(Id, TStrongObjectPtr<UTexture2D>(Tex));
	}
	if (!Tex) Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Courses/%s/Build/Textures/T_CoursePhoto.T_CoursePhoto"), *Id));
	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	if (Tex)
	{
		Brush->SetResourceObject(Tex);
		// (a thumbnail: the middle of the course; the header: more of it, 3:2; the backdrop: most of it)
		Brush->ImageSize = Kind == EPhoto::Thumb ? FVector2D(108, 72) : Kind == EPhoto::Header ? FVector2D(300, 200) : FVector2D(1920, 1920);
		Brush->SetUVRegion(Kind == EPhoto::Thumb ? FBox2f(FVector2f(0.33f, 0.36f), FVector2f(0.67f, 0.59f))
			: Kind == EPhoto::Header ? FBox2f(FVector2f(0.22f, 0.32f), FVector2f(0.78f, 0.69f))
			: FBox2f(FVector2f(0.15f, 0.15f), FVector2f(0.85f, 0.85f)));
		if (!Tex->IsA<UTexture2D>() || Tex->GetOutermost() != GetTransientPackage()) Tex->SetForceMipLevelsToBeResident(600.f);
	}
	else Brush->TintColor = FLinearColor(0.05f, 0.1f, 0.06f, 1.f);
	Photos.Add(Key, Brush);
	return Brush.Get();
}

const SOTGMainMenu::FCard* SOTGMainMenu::CardOf(const FString& Id)
{
	if (const TOptional<FCard>* Have = CourseCards.Find(Id)) return Have->IsSet() ? &Have->GetValue() : nullptr;
	TOptional<FCard>& Out = CourseCards.Add(Id);
	if (FParse::Param(FCommandLine::Get(), TEXT("nocards"))) return nullptr;
	const FOTGCourseInfo* Info = CourseList.FindByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Id; });
	if (!Info || Info->ExportDir.IsEmpty()) return nullptr;
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(Info->ExportDir, TEXT("card.json")))) return nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) return nullptr;
	FString File;
	if (!J->TryGetStringField(TEXT("file"), File) || File.IsEmpty()) return nullptr;
	File = FPaths::Combine(Info->ExportDir, FPaths::GetCleanFilename(File));
	if (!FPaths::FileExists(File)) return nullptr;
	FCard C;
	C.File = File;
	C.bLogo = J->GetStringField(TEXT("kind")) == TEXT("logo");
	// (who to thank: Wikimedia's photos are free to use with their author and licence named)
	const FString Credit = J->GetStringField(TEXT("credit")), Source = J->GetStringField(TEXT("source"));
	C.Credit = Source == TEXT("wikimedia") ? TEXT("Photo: ") + (Credit.IsEmpty() ? FString(TEXT("Wikimedia Commons")) : Credit + TEXT(", Wikimedia Commons"))
		: Source == TEXT("wikipedia") ? FString(TEXT("Photo: Wikipedia")) : Credit;
	Out = C;
	return &Out.GetValue();
}

TSharedRef<SWidget> SOTGMainMenu::CourseThumb(const FString& Id, float W, float H)
{
	const FCard* C = CardOf(Id);
	if (!C || !C->bLogo) return SNew(SBox).WidthOverride(W).HeightOverride(H)[SNew(SImage).Image_Lambda([this, Id]() { return ThumbOf(Id); })];
	return SNew(SBox).WidthOverride(W).HeightOverride(H)
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(H * 0.08f))
		.BorderBackgroundColor_Lambda([this, Id]() { const FCard* Card = CardOf(Id); return Card ? Card->Bg : FLinearColor(0.06f, 0.1f, 0.07f, 1.f); })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image_Lambda([this, Id]() { return ThumbOf(Id); })]
		]
	];
}

void SOTGMainMenu::AskForCards()
{
	// (once a start: courses in the game with no card.json yet, or whose last look found nothing a
	// fortnight ago - the helper keeps what it found and only looks again after that)
	static bool bAsked = false;
	UOTGHelperSubsystem* H = Helper();
	if (bAsked || !H || FParse::Param(FCommandLine::Get(), TEXT("nocards")) || !H->Available()) return;
	bAsked = true;
	TArray<TSharedPtr<FJsonValue>> Ids;
	for (const FOTGCourseInfo& I : CourseList)
	{
		if (I.ExportDir.IsEmpty() || !H->HasSource(I.Id)) continue;
		const FString File = FPaths::Combine(I.ExportDir, TEXT("card.json"));
		const FDateTime At = IFileManager::Get().GetTimeStamp(*File);
		if (FPaths::FileExists(File) && (CardOf(I.Id) || (FDateTime::UtcNow() - At).GetTotalDays() < 14)) continue;
		Ids.Add(MakeShared<FJsonValueString>(I.Id));
		CardsAsked.Add(I.Id);
	}
	if (!Ids.Num()) return;
	UE_LOG(LogTemp, Display, TEXT("Course pictures: asking the helper for %d course(s)"), Ids.Num());
	CardsAskedAt = FPlatformTime::Seconds();
	CardsNextLook = CardsAskedAt + 4;
	TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
	B->SetArrayField(TEXT("ids"), Ids);
	FString Ask;
	FJsonSerializer::Serialize(B, TJsonWriterFactory<>::Create(&Ask));
	H->Request(TEXT("POST"), TEXT("/api/helper/cards"), Ask, nullptr);
}

void SOTGMainMenu::Construct(const FArguments&)
{
	otg::addons::Begin();   // (before RenderScaleChosen below: it tells a new player by that)
	// (the first start: render at 75% - see Settings > Render resolution)
	if (UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		bool bSet = false;
		GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("RenderScaleChosen"), bSet, GGameUserSettingsIni);
		if (!bSet)
		{
			G->SetResolutionScaleValueEx(75.f);
			G->ApplySettings(false);
			G->SaveSettings();
			GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("RenderScaleChosen"), true, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
	Setup = FOTGPlayers::LoadSetup();
	bModern = otg::menu::Modern();
	bCourseMap = otg::menu::Read(TEXT("CourseMap"), false);
	GConfig->GetArray(TEXT("OpenTeeGolf"), TEXT("FavoriteCourses"), Favorites, GGameUserSettingsIni);
	Profiles = FOTGPlayers::Load();
	LoadOnline();
	// (back from an online round, or in a game still: its lobby)
	if (UOTGNetSubsystem* N = Net(); N && N->InSession()) Page = EPage::Online;
	Setup.Picked.RemoveAll([&](const FString& Id) { return !Profiles.ContainsByPredicate([&](const FOTGPlayerProfile& P) { return P.Id == Id; }); });
	if (UOTGCourseSubsystem* C = Courses()) CourseList = C->ListCourses();
	if (CourseList.Num() && !CourseList.ContainsByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Setup.CourseId; })) Setup.CourseId = CourseList[0].Id;
	AskForCards();
	// (testing, even in a Shipping build, which has no console: -buildertest opens the Course builder)
	FString BuilderTest;
	if (FParse::Value(FCommandLine::Get(), TEXT("buildertest="), BuilderTest) || FParse::Value(FCommandLine::Get(), TEXT("terraintest="), BuilderTest)) Page = EPage::Build;
	// (-studio=biomes|forests[:<name>]: the studio, open on it)
	FString StudioArg;
	if (FParse::Value(FCommandLine::Get(), TEXT("studio="), StudioArg)) { Page = EPage::Studio; bStudioForests = StudioArg.StartsWith(TEXT("forests")); }
	// (-howto=<lesson>[.<step>], from 1: opens How to there; -howtotest photographs every step)
	FString HowTo;
	if (FParse::Value(FCommandLine::Get(), TEXT("howto="), HowTo))
	{
		FString Le, St;
		if (!HowTo.Split(TEXT("."), &Le, &St)) Le = HowTo;
		Page = EPage::Guide;
		GuideLesson = FMath::Max(0, FCString::Atoi(*Le) - 1);
		GuideStep = FMath::Max(0, St.IsEmpty() ? 0 : FCString::Atoi(*St) - 1);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("howtotest"))) Page = EPage::Guide;
	// (-menusettings: opens on the Settings page)
	if (FParse::Param(FCommandLine::Get(), TEXT("menusettings"))) Page = EPage::Settings;
#if !UE_BUILD_SHIPPING
	// Exercise both views with the actual installed course data, without writing a new selection.
	FString Preview;
	if (FParse::Value(FCommandLine::Get(), TEXT("menupreview="), Preview))
	{
		if (CourseList.ContainsByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Preview; })) Setup.CourseId = Preview;
		Page = EPage::Play;
		bCourseMap = false;
		RegisterActiveTimer(1.f, FWidgetActiveTimerDelegate::CreateLambda([this, Step = -3](double, float) mutable {
			if (!GEngine || ++Step < 0) return EActiveTimerReturnType::Continue;
			if (!bModern)
			{
				if (Step == 0) GEngine->Exec(nullptr,TEXT("OTG.Shot classic_play"));
				else { GEngine->Exec(nullptr,TEXT("quit")); return EActiveTimerReturnType::Stop; }
				return EActiveTimerReturnType::Continue;
			}
			switch (Step)
			{
			case 0: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_play")); break;
			case 1: bCourseMap = true; Rebuild(); break;
			case 2: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_map")); break;
			case 3: bCourseMap = false; OpenPlay(EPlayView::Library); break;
			case 4: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_library")); break;
			case 5: OpenPlay(EPlayView::Setup); break;
			case 6: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_setup")); break;
			case 7: GoToPage(EPage::Practice); break;
			case 8: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_practice")); break;
			case 9: GoToPage(EPage::Settings); break;
			case 10: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_settings")); break;
			case 11: GoToPage(EPage::History); break;
			case 12: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_history")); break;
			case 13: GoToPage(EPage::Players); break;
			case 14: GEngine->Exec(nullptr,TEXT("OTG.Shot modern_players")); break;
			default: GEngine->Exec(nullptr,TEXT("quit")); return EActiveTimerReturnType::Stop;
			}
			return EActiveTimerReturnType::Continue;
		}));
	}
#endif
	// (testing, -settingstest: every Settings view photographed - Saved/Screenshots/settings_<n>.png -
	// then the game closed; -menutest also the other tabs' pages)
	if (FParse::Param(FCommandLine::Get(), TEXT("settingstest")) || FParse::Param(FCommandLine::Get(), TEXT("menutest")))
	{
		const bool bAll = FParse::Param(FCommandLine::Get(), TEXT("menutest"));
		RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this, bAll](double, float) {
			// (-menutestwait=<n>: n more 1.5 s steps before the first, for the course list's pictures to load)
			static int32 Wait = 0;
			static int32 Step = (FParse::Value(FCommandLine::Get(), TEXT("menutestwait="), Wait), -2 - FMath::Max(0, Wait));
			if (!GEngine) return EActiveTimerReturnType::Continue;
			const TArray<TFunction<void()>> Views = bAll
				? TArray<TFunction<void()>>{ [this]() { GoToPage(EPage::Play); }, [this]() { GoToPage(EPage::Online); }, [this]() { GoToPage(EPage::Practice); }, [this]() { GoToPage(EPage::Shots); },
					[this]() { GoToPage(EPage::History); }, [this]() { GoToPage(EPage::Players); }, [this]() { GoToPage(EPage::Clubs); }, [this]() { GoToPage(EPage::Guide); }, [this]() { GoToPage(EPage::WhatsNew); }, [this]() { GoToPage(EPage::AddOns); }, [this]() { GoToPage(EPage::Build); } }
				: TArray<TFunction<void()>>{ [this]() { SettingsCat = 0; GoToPage(EPage::Settings); }, [this]() { SettingsCat = 1; GoToPage(EPage::Settings); }, [this]() { SettingsCat = 2; GoToPage(EPage::Settings); },
					[this]() { SettingsCat = 3; GoToPage(EPage::Settings); }, [this]() { SettingsCat = 4; GoToPage(EPage::Settings); }, [this]() { SettingsCat = 5; GoToPage(EPage::Settings); },
					[this]() { GoToPage(EPage::LaunchMonitor); }, [this]() { GoToPage(EPage::Keys); }, [this]() { GoToPage(EPage::Caddie); }, [this]() { GoToPage(EPage::Commentary); },
					[]() {}, []() {} };   // (the last again, once the voices have been checked)
			++Step;
			if (Step < 0) return EActiveTimerReturnType::Continue;
			const int32 I = Step / 2;
			if (I >= Views.Num()) { GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop; }
			if (Step % 2 == 0) Views[I]();
			else GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s_%d"), bAll ? TEXT("menu") : TEXT("settings"), I));
			return EActiveTimerReturnType::Continue;
		}));
	}
	// (testing, -gimmetest: numbers typed into the Play page's gimme circle, what each came to logged, the
	// page photographed - Saved/Screenshots/gimme.png - the setup put back, then the game closed)
	if (FParse::Param(FCommandLine::Get(), TEXT("gimmetest")))
	{
		PlayView = EPlayView::Setup;
		Page = EPage::Play;
		const FOTGRoundSetup Was = Setup;
		Setup.bGimmes = true; Setup.bAutoPutt = false;
		RegisterActiveTimer(1.f, FWidgetActiveTimerDelegate::CreateLambda([this, Was](double, float) {
			static int32 Step = -3;
			static const TCHAR* Typed[] = { TEXT("99"), TEXT("0"), TEXT("-5.x"), TEXT("7") };
			if (!GEngine || ++Step < 0) return EActiveTimerReturnType::Continue;
			FSlateApplication& A = FSlateApplication::Get();
			if (Step < UE_ARRAY_COUNT(Typed) && GimmeBox)
			{
				A.SetKeyboardFocus(GimmeBox, EFocusCause::SetDirectly);
				for (const TCHAR* C = Typed[Step]; *C; ++C) A.ProcessKeyCharEvent(FCharacterEvent(*C, FModifierKeysState(), 0, false));
				A.ProcessKeyDownEvent(FKeyEvent(EKeys::Enter, FModifierKeysState(), 0, false, 13, 13));
				UE_LOG(LogTemp, Display, TEXT("gimmetest: typed \"%s\": %s (%.3f ft)"), Typed[Step], *GimmeSize(Setup.GimmeFt), Setup.GimmeFt);
				if (OptionsScroll) OptionsScroll->ScrollToEnd();
			}
			else if (Step == 5) GEngine->Exec(nullptr, TEXT("OTG.Shot gimme"));
			else if (Step == 8) { Setup = Was; Remember(); GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop; }
			return EActiveTimerReturnType::Continue;
		}));
	}
	// (testing, -courseviewtest: the Play page in each course list view - Saved/Screenshots/courses_large,
	// _compact, _list - the view put back as it was, then the game closed)
	if (FParse::Param(FCommandLine::Get(), TEXT("courseviewtest")))
	{
		PlayView = EPlayView::Library;
		Page = EPage::Play;
		const FString Was = CourseView();
		// (-courseviewpick=<id>,<id>...: those courses picked in turn too, shots courses_pick_<n> - their pictures)
		FString PickArg;
		FParse::Value(FCommandLine::Get(), TEXT("courseviewpick="), PickArg, false);
		TArray<FString> Picks;
		PickArg.ParseIntoArray(Picks, TEXT(","));
		const FString WasCourse = Setup.CourseId;
		RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this, Was, Picks, WasCourse](double, float) {
			static int32 Step = -2;
			static const TCHAR* Views[] = { TEXT("large"), TEXT("compact"), TEXT("list") };
			if (Step >= 5 && Step - 6 < Picks.Num() * 2)
			{
				++Step;
				const int32 P = (Step - 6) / 2;
				if (P >= Picks.Num()) { SetCourseView(Was); Setup.CourseId = WasCourse; GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop; }
				if (Step % 2 == 0) { Setup.CourseId = Picks[P]; Rebuild(); }
				else GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot courses_pick_%d"), P));
				return EActiveTimerReturnType::Continue;
			}
			if (!GEngine) return EActiveTimerReturnType::Continue;
			++Step;
			if (Step < 0) return EActiveTimerReturnType::Continue;
			const int32 I = Step / 2;
			if (I >= 3) { SetCourseView(Was); GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop; }
			if (Step % 2 == 0) { SetCourseView(Views[I]); Rebuild(); }
			else GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot courses_%s"), Views[I]));
			return EActiveTimerReturnType::Continue;
		}));
	}
	// (-menucaddie: opens on the caddie's setup)
	if (FParse::Param(FCommandLine::Get(), TEXT("menucaddie"))) Page = EPage::Caddie;
	// (testing, -caddiepagetest: that page photographed once the helper has answered - Saved/Screenshots/caddie_setup.png - then the game closed)
	if (FParse::Param(FCommandLine::Get(), TEXT("caddiepagetest")))
	{
		Page = EPage::Caddie;
		RegisterActiveTimer(1.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
			static int32 Step = 0, Waited = 0;
			if (!GEngine) return EActiveTimerReturnType::Continue;
			if (Step == 0 && (CaddieState.IsValid() || !CaddieProblem.IsEmpty() || ++Waited > 40)) Step = 1;
			else if (Step >= 1 && ++Step == 4) GEngine->Exec(nullptr, TEXT("OTG.Shot caddie_setup"));
			else if (Step == 8) GEngine->Exec(nullptr, TEXT("quit"));
			return EActiveTimerReturnType::Continue;
		}));
	}
	// (-menushots: opens on Saved shots)
	if (FParse::Param(FCommandLine::Get(), TEXT("menushots"))) Page = EPage::Shots;
	// (-menupractice: opens on Practice)
	if (FParse::Param(FCommandLine::Get(), TEXT("menupractice"))) Page = EPage::Practice;
	// (-menuhistory: opens on History; -historytest: made-up rounds there, each view photographed)
	if (FParse::Param(FCommandLine::Get(), TEXT("menuhistory"))) Page = EPage::History;
	if (FParse::Param(FCommandLine::Get(), TEXT("historytest"))) HistoryTest();
	// (-watchtest=<course id>: History with its list scrolled to the end and the last round there picked -
	// watchtest_list, logging that the list stayed - then a round on that course with the most holes watched
	// from its second shot: FOTGRoundReplay::Tick goes on with it)
	if (FString On; FParse::Value(FCommandLine::Get(), TEXT("watchtest="), On))
	{
		Page = EPage::History;
		RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this, On](double, float) {
			static int32 Step = 0;
			static float Was = 0;
			const TArray<otg::history::FSaved> L = otg::history::List();
			switch (Step++)
			{
			case 1: if (HistoryListScroll) HistoryListScroll->ScrollToEnd(); break;
			case 2: Was = HistoryListScroll ? HistoryListScroll->GetScrollOffset() : -1; if (L.Num()) HistoryPath = L.Last().Path; Rebuild(); if (HistoryScroll) HistoryScroll->SetScrollOffset(900); break;
			case 3:
				UE_LOG(LogTemp, Display, TEXT("watchtest: the list at %.0f, after picking a round %.0f"), Was, HistoryListScroll ? HistoryListScroll->GetScrollOffset() : -1.f);
				if (GEngine) GEngine->Exec(nullptr, TEXT("OTG.Shot watchtest_list"));
				break;
			case 4:
			{
				const otg::history::FSaved* Best = nullptr;
				for (const otg::history::FSaved& S : L) if (S.Rec->CourseId == On && S.Rec->Shots.Num() > 2 && (!Best || S.Rec->Holes.Num() > Best->Rec->Holes.Num())) Best = &S;
				if (Best) WatchRoundShot(*Best->Rec, Best->Path, 1);
				else UE_LOG(LogTemp, Warning, TEXT("watchtest: no round on %s"), *On);
				return EActiveTimerReturnType::Stop;
			}
			}
			return EActiveTimerReturnType::Continue;
		}));
	}
	// (-coursefilestest=<id>: the course's Share, Delete and Load shared photographed - SOTGMainMenuCourseFiles.cpp)
	{
		FString FilesTest;
		if (FParse::Value(FCommandLine::Get(), TEXT("coursefilestest="), FilesTest)) CourseFilesTest(FilesTest);
	}
	// (-watchshot: the newest saved shot watched on its course at once - for testing)
	if (FParse::Param(FCommandLine::Get(), TEXT("watchshot")))
		if (UGameInstance* GI = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr)
		{
			TWeakPtr<SOTGMainMenu> Weak = SharedThis(this);
			GI->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak]() {
				const TArray<otg::shots::FSaved> L = otg::shots::List();
				if (TSharedPtr<SOTGMainMenu> M = Weak.Pin(); M && L.Num()) M->WatchShot(L[0].Path);
			}));
		}
	// (-menuplayers: opens on the Players page)
	if (FParse::Param(FCommandLine::Get(), TEXT("menuplayers")))
	{
		Page = EPage::Players;
		Draft = Profiles;
		// (none saved: two to show, not saved)
		if (!Draft.Num()) { Draft.Add(FOTGPlayers::NewProfile(TEXT("Player 1"), 0)); Draft.Add(FOTGPlayers::NewProfile(TEXT("Player 2"), 1)); Draft[1].bLeftHanded = true; Draft[1].Tee = TEXT("Blue"); }
	}
	// (testing: -menusearch=<words> types them in the course search, -menusort=name|recent|added)
	FParse::Value(FCommandLine::Get(), TEXT("menusearch="), Search);
	FString SortArg;
	if (FParse::Value(FCommandLine::Get(), TEXT("menusort="), SortArg)) Sort = SortArg == TEXT("recent") ? ESort::Recent : SortArg == TEXT("added") ? ESort::Added : ESort::Name;
	// the Practice tab's ways in (SetPracticeMode gives one its start)
	PracticeModes = {
		{ TEXT("Driving range"), TEXT("Hit any club as often as you like, with the ball's flight and every number from the launch monitor."), nullptr },
		{ TEXT("Target practice"), TEXT("Rings round the range's greens: 10 points for the bullseye, then 5, 3 and 1. Pick how many shots, and beat your best."), nullptr },
		{ TEXT("Closest to the pin"), TEXT("Everyone picked on the Play page takes turns at one of the range's pins. Every ball is marked where it stops, and the closest wins."), nullptr },
		{ TEXT("Long drive"), TEXT("Everyone picked on the Play page takes turns with the driver down a grid on the range. Only balls that finish in the grid count, and the longest wins."), nullptr },
		{ TEXT("Knock-down"), TEXT("A structure of blocks stands on a target green: knock it down. 10 points for each block that falls, double if the ball hits it before it lands."), nullptr },
		{ TEXT("Balloon pop"), TEXT("Balloons bob in the air down the range: fly the ball through them. Further and higher ones score more, gold ones double."), nullptr },
		{ TEXT("Hoops"), TEXT("Hoops stand in the air down the range: fly the ball through them. The smaller and further the hoop, the more it's worth."), nullptr },
		{ TEXT("Sink the boats"), TEXT("Boats sail to and fro across a pond on the range: hit them to sink them. The small, quick ones score most."), nullptr },
		{ TEXT("Exactly 21"), TEXT("Everyone picked on the Play page takes turns at the rings round every green: 10, 5, 3 and 1. Make exactly 21 to win - go over and it's back to 11."), nullptr },
		{ TEXT("Golf bocce"), TEXT("A par 3 played in ends: everyone hits their balls in turn, and the closest on the green scores a point for each of theirs closer than everyone else's. First to 11 wins."), nullptr },
		{ TEXT("Putt-putt"), TEXT("Nine fun putting holes, for a few minutes or a whole evening: three courses - the garden, lakeside's water and bridges, and the gauntlet's posts and humps."), nullptr },
		{ TEXT("On a course"), TEXT("Any hole of any course, nothing scored. Drop the ball anywhere - fly there or click the minimap - and hit from that spot as often as you like."), nullptr },
	};
	// (their starts: the range on your own; the putt-putt with the players picked on the Play tab)
	SetPracticeMode(TEXT("Driving range"), [this]() { if (UOTGCourseSubsystem* C = Courses()) C->PlayRange(); });
	// (target practice: as picked on its card, kept for next time)
	if (GConfig)
	{
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("TargetShots"), TargetGame.Shots, GGameUserSettingsIni);
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("TargetPick"), TargetGame.Targets, GGameUserSettingsIni);
		GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("TargetStops"), TargetGame.bWhereStops, GGameUserSettingsIni);
		TargetGame.Shots = FMath::Clamp(TargetGame.Shots, 1, 50);
	}
	SetPracticeMode(TEXT("Target practice"), [this]() {
		if (GConfig)
		{
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("TargetShots"), TargetGame.Shots, GGameUserSettingsIni);
			GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("TargetPick"), *TargetGame.Targets, GGameUserSettingsIni);
			GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("TargetStops"), TargetGame.bWhereStops, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		if (UOTGCourseSubsystem* C = Courses()) C->PlayRange(&TargetGame);
	});
	// (balloon pop, hoops, sink the boats: just how many shots; exactly 21: shots each, and the players
	// picked on the Play page)
	{
		struct FGameCard { FOTGTargetGame* G; const TCHAR* Kind; const TCHAR* Name; const TCHAR* Key; int32 Shots; };
		const FGameCard Cards[] = {
			{ &BalloonGame, TEXT("balloons"), TEXT("Balloon pop"), TEXT("BalloonShots"), 10 },
			{ &HoopGame, TEXT("hoops"), TEXT("Hoops"), TEXT("HoopShots"), 10 },
			{ &BoatGame, TEXT("boats"), TEXT("Sink the boats"), TEXT("BoatShots"), 10 },
			{ &TwentyOneGame, TEXT("twentyone"), TEXT("Exactly 21"), TEXT("TwentyOneShots"), 10 },
		};
		for (const FGameCard& C : Cards)
		{
			C.G->Kind = C.Kind;
			C.G->Shots = C.Shots;
			if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf"), C.Key, C.G->Shots, GGameUserSettingsIni);
			C.G->Shots = FMath::Clamp(C.G->Shots, 1, 50);
			FOTGTargetGame* G = C.G;
			const FString Key = C.Key;
			SetPracticeMode(C.Name, [this, G, Key]() {
				if (GConfig)
				{
					GConfig->SetInt(TEXT("OpenTeeGolf"), *Key, G->Shots, GGameUserSettingsIni);
					GConfig->Flush(false, GGameUserSettingsIni);
				}
				FOTGTargetGame Play = *G;
				Play.Players.Reset();
				if (Play.TakesTurns())
					for (const FString& Id : Setup.Picked)
						if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; }))
							Play.Players.Add({ P->Name, P->Colour });
				if (UOTGCourseSubsystem* Cs = Courses()) Cs->PlayRange(&Play);
			});
		}
	}
	// (knock-down: the same way)
	KnockGame.Kind = TEXT("knock");
	if (GConfig)
	{
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("KnockShots"), KnockGame.Shots, GGameUserSettingsIni);
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("KnockPick"), KnockGame.Targets, GGameUserSettingsIni);
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("KnockStructure"), KnockGame.Structure, GGameUserSettingsIni);
		KnockGame.Shots = FMath::Clamp(KnockGame.Shots, 1, 50);
	}
	SetPracticeMode(TEXT("Knock-down"), [this]() {
		if (GConfig)
		{
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("KnockShots"), KnockGame.Shots, GGameUserSettingsIni);
			GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("KnockPick"), *KnockGame.Targets, GGameUserSettingsIni);
			GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("KnockStructure"), *KnockGame.Structure, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		if (UOTGCourseSubsystem* C = Courses()) C->PlayRange(&KnockGame);
	});
	ClosestGame.Kind = TEXT("closest");
	ClosestGame.Shots = 3;
	ClosestGame.Targets = TEXT("150");
	if (GConfig)
	{
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("ClosestBalls"), ClosestGame.Shots, GGameUserSettingsIni);
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("ClosestPin"), ClosestGame.Targets, GGameUserSettingsIni);
		GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("ClosestGreenOnly"), ClosestGame.bGreenOnly, GGameUserSettingsIni);
		ClosestGame.Shots = FMath::Clamp(ClosestGame.Shots, 1, 20);
	}
	// (closest to the pin: the players picked on the Play page, in their colours)
	SetPracticeMode(TEXT("Closest to the pin"), [this]() {
		if (GConfig)
		{
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("ClosestBalls"), ClosestGame.Shots, GGameUserSettingsIni);
			GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("ClosestPin"), *ClosestGame.Targets, GGameUserSettingsIni);
			GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("ClosestGreenOnly"), ClosestGame.bGreenOnly, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		FOTGTargetGame G = ClosestGame;
		G.Players.Reset();
		for (const FString& Id : Setup.Picked)
			if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; }))
				G.Players.Add({ P->Name, P->Colour });
		if (UOTGCourseSubsystem* C = Courses()) C->PlayRange(&G);
	});
	BocceGame.Kind = TEXT("bocce");
	BocceGame.Shots = 3;
	if (GConfig)
	{
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("BocceBalls"), BocceGame.Shots, GGameUserSettingsIni);
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("BoccePlayTo"), BocceGame.PlayTo, GGameUserSettingsIni);
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("BocceWhere"), BocceWhere, GGameUserSettingsIni);
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("BocceHole"), BocceHole, GGameUserSettingsIni);
		BocceGame.Shots = FMath::Clamp(BocceGame.Shots, 1, 6);
	}
	// (golf bocce: the players picked on the Play page, on the range's 150 or a course's par 3)
	SetPracticeMode(TEXT("Golf bocce"), [this]() {
		if (GConfig)
		{
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("BocceBalls"), BocceGame.Shots, GGameUserSettingsIni);
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("BoccePlayTo"), BocceGame.PlayTo, GGameUserSettingsIni);
			GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("BocceWhere"), *BocceWhere, GGameUserSettingsIni);
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("BocceHole"), BocceHole, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		FOTGTargetGame G = BocceGame;
		G.Players.Reset();
		for (const FString& Id : Setup.Picked)
			if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; }))
				G.Players.Add({ P->Name, P->Colour });
		UOTGCourseSubsystem* C = Courses();
		if (!C) return;
		const TArray<int32>& Holes = BocceWhere == TEXT("range") ? TArray<int32>() : Par3sOf(BocceWhere);
		if (BocceWhere == TEXT("range") || !Holes.Num()) { C->PlayRange(&G); return; }
		Remember();
		C->PlayGameOn(BocceWhere, Holes.Contains(BocceHole) ? BocceHole : Holes[0], G, Setup);
	});
	LongGame.Kind = TEXT("long");
	LongGame.Shots = 3;
	if (GConfig)
	{
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("LongBalls"), LongGame.Shots, GGameUserSettingsIni);
		GConfig->GetDouble(TEXT("OpenTeeGolf"), TEXT("LongGrid"), LongGame.GridYd, GGameUserSettingsIni);
		GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("LongLessOffline"), LongGame.bLessOffline, GGameUserSettingsIni);
		LongGame.Shots = FMath::Clamp(LongGame.Shots, 1, 20);
	}
	// (long drive: the players picked on the Play page, as closest to the pin)
	SetPracticeMode(TEXT("Long drive"), [this]() {
		if (GConfig)
		{
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("LongBalls"), LongGame.Shots, GGameUserSettingsIni);
			GConfig->SetDouble(TEXT("OpenTeeGolf"), TEXT("LongGrid"), LongGame.GridYd, GGameUserSettingsIni);
			GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("LongLessOffline"), LongGame.bLessOffline, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		FOTGTargetGame G = LongGame;
		G.Players.Reset();
		for (const FString& Id : Setup.Picked)
			if (const FOTGPlayerProfile* P = Profiles.FindByPredicate([&Id](const FOTGPlayerProfile& X) { return X.Id == Id; }))
				G.Players.Add({ P->Name, P->Colour });
		if (UOTGCourseSubsystem* C = Courses()) C->PlayRange(&G);
	});
	if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("PuttCourse"), PuttCourse, GGameUserSettingsIni);
	PuttCourse = FMath::Clamp(PuttCourse, 0, AOTGMiniGolf::LayoutNames().Num() - 1);
	SetPracticeMode(TEXT("Putt-putt"), [this]() {
		UOTGCourseSubsystem* C = Courses();
		if (!C) return;
		Remember();
		if (GConfig)
		{
			GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("PuttCourse"), PuttCourse, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		const FString Id = AOTGMiniGolf::IdOf(PuttCourse);
		C->PendingSetup = Setup;
		C->PendingSetup.CourseId = Id;
		C->bHasPendingSetup = true;
		C->PlayCourse(Id);
	});
	// (practice on a course: the one picked on its card - or the Play page's - one player, nothing scored)
	SetPracticeMode(TEXT("On a course"), [this]() {
		UOTGCourseSubsystem* C = Courses();
		const FString Id = PracticeCourse.IsEmpty() ? Setup.CourseId : PracticeCourse;
		if (!C || Id.IsEmpty()) return;
		Remember();
		C->PendingSetup = Setup;
		C->PendingSetup.CourseId = Id;
		C->PendingSetup.StartHole = 1;
		C->PendingSetup.bPractice = true;
		C->bHasPendingSetup = true;
		C->PlayCourse(Id);
	});
	ChildSlot
	[
		SNew(SOverlay)
		// the chosen course from the air, behind everything, darkened
		// (not over the studio's preview plot: it's drawn in the level behind)
		+ SOverlay::Slot()
		[
			SNew(SBorder).Visibility_Lambda([this]() { return bModern || Page == EPage::Studio ? EVisibility::Collapsed : EVisibility::Visible; })
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.02f, 0.04f, 0.03f, 1.f)).Padding(0)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SAssignNew(Backdrop, SImage).ColorAndOpacity(FLinearColor(0.30f, 0.34f, 0.31f, 1.f))]
			]
		]
		+ SOverlay::Slot()[SNew(SBorder).Visibility_Lambda([this]() { return bModern || Page == EPage::Studio ? EVisibility::Collapsed : EVisibility::Visible; })
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.01f, 0.02f, 0.015f, 0.62f))]
		+ SOverlay::Slot()[SAssignNew(ModernScene, SBox).Visibility(EVisibility::HitTestInvisible)]
		+ SOverlay::Slot().Padding(FMargin(40, 22, 40, 16))
		[
			SNew(SVerticalBox)
			// the top bar: the name, the pages, Quit
			+ SVerticalBox::Slot().AutoHeight()[SAssignNew(ModernBar, SBox)]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox).Visibility_Lambda([this]() { return bModern ? EVisibility::Collapsed : EVisibility::Visible; })
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 40, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(TEXT("Big Splash "))).Font(Font(30, "Bold")).ColorAndOpacity(Ink).ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.5f))]
						+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(TEXT("Golf"))).Font(Font(30, "Bold")).ColorAndOpacity(Accent).ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.5f))]
					]
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Real courses. Your launch monitor."), 10, Gold)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[SAssignNew(TabBar, SBox)]
				+ SHorizontalBox::Slot().FillWidth(1)[SNullWidget::NullWidget]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SBox).Visibility_Lambda([this]() { return Page == EPage::Play ? EVisibility::Visible : EVisibility::Collapsed; })
					.Padding(FMargin(0,0,10,0))
					[Button(TEXT("Modern menus"), [this]() { SetModern(true); }, 14, true)]]
				// the Discord: questions, problems, what's coming (in the browser)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[DiscordButton()]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Quit"), []() {
					if (UGameInstance* GI = GameInstance()) UKismetSystemLibrary::QuitGame(GI->GetWorld(), nullptr, EQuitPreference::Quit, false);
				}, 14)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)
			[
				SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.10f))]
			]
			+ SVerticalBox::Slot().AutoHeight()[SAssignNew(SubBar, SBox)]
			+ SVerticalBox::Slot().FillHeight(1)[SAssignNew(Body, SBox)]
			// an update: there is one (Update now / Later), how the download's going, ready to restart
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[UpdateBar()]
			// the scenery missing: courses load bare until it's downloaded
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[SceneryBar()]
			// the version, and where the course data comes from
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
			[
				SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FLinearColor(1, 1, 1, 0.45f)).AutoWrapText(true)
				.Text(FText::FromString(FString::Printf(TEXT("Big Splash Golf %s  \u00B7  Courses: \u00A9 OpenStreetMap contributors (ODbL); elevation and aerial photos from USGS/USDA (US) or as credited in NOTICE.md; tree heights: Meta & WRI (CC BY 4.0); live weather: Open-Meteo (CC BY 4.0)  \u00B7  Made with Unreal Engine"),
					*GetDefault<UGeneralProjectSettings>()->ProjectVersion)))
			]
		]
		// joining an online game with a different version of its course: overwrite yours, or keep it
		+ SOverlay::Slot()[CourseChoiceWindow()]
		+ SOverlay::Slot()[BoostChoiceWindow()]
		// starting a round on a course whose traced or generated shapes haven't been looked over
		+ SOverlay::Slot()[ReviewFirstWindow()]
		// starting a round with the scenery missing: download it, or play the course bare
		+ SOverlay::Slot()[NoSceneryWindow()]
		// starting a round with another one unfinished: carry on with that, or play the new one in its place
		+ SOverlay::Slot()[UnfinishedWindow()]
		// a new player's walk through the add-ons, or anyone's through the ones just added
		+ SOverlay::Slot()[TourWindow()]
		// on start, over everything: checking for an update, then (one found) Update now or Not now, and
		// its download - before the game starts
		+ SOverlay::Slot()[StartupWindow()]
		// and over that (the scenery's first download goes on beneath): an out-of-date graphics driver
		+ SOverlay::Slot()[DriverWindow()]
	];
	OnlineTest();
	GuideTest();
	Rebuild();
	TourOnStart();
}

TSharedRef<SWidget> SOTGMainMenu::StartupWindow()
{
	using S = EOTGUpdateState;
	auto St = [this]() { UOTGUpdateSubsystem* U = Updater(); return U ? U->GetState() : S::Off; };
	auto When = [St](std::initializer_list<S> Any) {
		TArray<S> L(Any);
		return TAttribute<EVisibility>::CreateLambda([St, L]() { return L.Contains(St()) ? EVisibility::Visible : EVisibility::Collapsed; });
	};
	auto Title = [this, St]() {
		UOTGUpdateSubsystem* U = Updater();
		if (!U) return FString();
		switch (St())
		{
		case S::Available: return U->IsInstalling() ? FString(TEXT("The scenery still needs downloading")) : FString::Printf(TEXT("Big Splash Golf %s is out"), *U->NewVersion());
		case S::Downloading: return U->IsInstalling() ? FString(TEXT("Downloading the scenery")) : FString::Printf(TEXT("Downloading Big Splash Golf %s"), *U->NewVersion());
		case S::Ready: return FString(TEXT("Installing the update"));
		case S::Failed: return FString(TEXT("The update didn't download"));
		default: return FString(TEXT("Checking for updates"));
		}
	};
	auto Line = [this, St]() {
		UOTGUpdateSubsystem* U = Updater();
		if (!U) return FString();
		const double Mb = U->BytesToGet() / (1024.0 * 1024.0);
		const FString Size = Mb >= 1024 ? FString::Printf(TEXT("%.1f GB"), Mb / 1024) : FString::Printf(TEXT("%.0f MB"), FMath::Max(1.0, Mb));
		switch (St())
		{
		case S::Available: return FString::Printf(TEXT("You have %s. Update now to download it (%s) and start the new version, or play this one and update another time."), *U->InstalledVersion(), *Size);
		case S::Downloading: return U->StatusLine();
		case S::Ready: return FString(TEXT("The game closes and starts again in a moment, updated."));
		case S::Failed: return U->GetMessage() + TEXT(". Try again carries on where it stopped.");
		default: return FString(TEXT("A moment while the game asks GitHub for the newest version."));
		}
	};
	auto Do = [this](TFunction<void(UOTGUpdateSubsystem&)> F) { if (UOTGUpdateSubsystem* U = Updater()) F(*U); };
	// (testing, -updatewindow=update|skip: photographed - Saved/Screenshots/update_*.png - and answered)
	FString Test;
	if (FParse::Value(FCommandLine::Get(), TEXT("updatewindow="), Test))
		RegisterActiveTimer(1.f, FWidgetActiveTimerDelegate::CreateLambda([this, Test](double, float) {
			static int32 Step = 0;
			UOTGUpdateSubsystem* U = Updater();
			if (!U || !GEngine) return EActiveTimerReturnType::Continue;
			auto Shot = [](const TCHAR* N) { GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
			const EOTGUpdateState X = U->GetState();
			if (Step == 0 && X == EOTGUpdateState::Available) { Shot(TEXT("update_offer")); Step = 1; }
			else if (Step == 1) { if (Test == TEXT("update")) U->Download(true); else U->Decline(); Step = 2; }
			else if (Step == 2 && X == EOTGUpdateState::Downloading && U->BytesDone() > U->BytesToGet() / 3) { Shot(TEXT("update_progress")); Step = 3; }
			else if (Step == 2 && Test != TEXT("update")) { Shot(TEXT("update_skipped")); Step = 3; }
			return EActiveTimerReturnType::Continue;
		}));
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([this]() { UOTGUpdateSubsystem* U = Updater(); return U && U->StartupWindowOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(560)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Update"), 11, Accent)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([Title]() { return FText::FromString(Title()); })]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([Line]() { return FText::FromString(Line()); })]
					// (how the download's going; checking and installing: the bar moving to and fro)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)
					[
						SNew(SBox).HeightOverride(10).Visibility(When({ S::Idle, S::Checking, S::Downloading, S::Ready }))
						[
							SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))
							.Percent_Lambda([this, St]() {
								UOTGUpdateSubsystem* U = Updater();
								if (St() != S::Downloading || !U || U->BytesToGet() <= 0) return TOptional<float>();
								return TOptional<float>(float(double(U->BytesDone()) / U->BytesToGet()));
							})
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
						[SNew(SBox).Visibility(When({ S::Available }))[Button(TEXT("Not now"), [Do]() { Do([](UOTGUpdateSubsystem& U) { U.Decline(); }); }, 14)]]
						+ SHorizontalBox::Slot().AutoWidth()
						[SNew(SBox).Visibility(When({ S::Available }))[Button(TEXT("Update now"), [Do]() { Do([](UOTGUpdateSubsystem& U) { U.Download(true); }); }, 14, true)]]
						+ SHorizontalBox::Slot().AutoWidth()
						[SNew(SBox).Visibility(When({ S::Downloading }))[Button(TEXT("Cancel and play"), [Do]() { Do([](UOTGUpdateSubsystem& U) { U.Cancel(); U.Decline(); }); }, 14)]]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
						[SNew(SBox).Visibility(When({ S::Failed }))[Button(TEXT("Play without it"), [Do]() { Do([](UOTGUpdateSubsystem& U) { U.Decline(); }); }, 14)]]
						+ SHorizontalBox::Slot().AutoWidth()
						[SNew(SBox).Visibility(When({ S::Failed }))[Button(TEXT("Try again"), [Do]() { Do([](UOTGUpdateSubsystem& U) { U.Download(true); }); }, 14, true)]]
						+ SHorizontalBox::Slot().AutoWidth()
						[SNew(SBox).Visibility(When({ S::Idle, S::Checking }))[Button(TEXT("Skip"), [Do]() { Do([](UOTGUpdateSubsystem& U) { U.CloseStartupWindow(); }); }, 14)]]
					]
					, FMargin(28, 24))
			]
		];
}

TSharedRef<SWidget> SOTGMainMenu::DriverWindow()
{
	const otg::driver::FNotice& N = otg::driver::Get();
	if (!N.bOld) return SNullWidget::NullWidget;
	// (testing, -drivertest=<version>: photographed - Saved/Screenshots/driver_notice.png)
	FString Test;
	if (FParse::Value(FCommandLine::Get(), TEXT("drivertest="), Test))
		RegisterActiveTimer(3.f, FWidgetActiveTimerDelegate::CreateLambda([](double, float) {
			if (GEngine) GEngine->Exec(nullptr, TEXT("OTG.Shot driver_notice"));
			return EActiveTimerReturnType::Stop;
		}));
	const FString Line = FString::Printf(TEXT("Your %s is using driver %s%s. Unreal Engine, which draws the game, recommends %s or newer. An older driver can close the game without warning, most often while it loads. Updating it is free and takes a few minutes."),
		*N.Card, *N.Installed, N.Date.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (from %s)"), *N.Date), *N.Suggested);
	const FString Url = N.Url;
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([]() { return otg::driver::Get().bOld ? EVisibility::Visible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(620)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Graphics driver"), 11, Gold)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text(FText::FromString(TEXT("Your graphics driver is out of date")))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text(FText::FromString(Line))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Carry on"), []() { otg::driver::Dismiss(); }, 14)]
						// (the page opens in the browser; the window stays until it's answered)
						+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Get the new driver"), [Url]() { FPlatformProcess::LaunchURL(*Url, nullptr, nullptr); }, 14, true)]
					]
					, FMargin(28, 24))
			]
		];
}

UOTGUpdateSubsystem* SOTGMainMenu::Updater() const
{
	UGameInstance* GI = GameInstance();
	return GI ? GI->GetSubsystem<UOTGUpdateSubsystem>() : nullptr;
}

TSharedRef<SWidget> SOTGMainMenu::UpdateBar()
{
	using S = EOTGUpdateState;
	auto St = [this]() { UOTGUpdateSubsystem* U = Updater(); return U ? U->GetState() : S::Off; };
	auto Shown = [this, St]() {
		UOTGUpdateSubsystem* U = Updater();
		const S X = St();
		if (U && U->StartupWindowOpen()) return EVisibility::Collapsed;   // (the start-up window says it all)
		if (X == S::Downloading || X == S::Ready) return EVisibility::Visible;
		if (U && U->SceneryMissing()) return EVisibility::Collapsed;   // (SceneryBar says it)
		if (X == S::Available) return bUpdateLater || (U && U->WasDeclined()) ? EVisibility::Collapsed : EVisibility::Visible;
		if (X == S::Failed) return U && (U->WasAsked() || U->BytesDone() > 0) ? EVisibility::Visible : EVisibility::Collapsed;
		return EVisibility::Collapsed;
	};
	auto When = [St](std::initializer_list<S> Any) {
		TArray<S> L(Any);
		return TAttribute<EVisibility>::CreateLambda([St, L]() { return L.Contains(St()) ? EVisibility::Visible : EVisibility::Collapsed; });
	};
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.02f, 0.06f, 0.04f, 0.85f)).Padding(FMargin(16, 10))
		.Visibility_Lambda(Shown)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(Font(15, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)
					.Text_Lambda([this]() { UOTGUpdateSubsystem* U = Updater(); return FText::FromString(U ? U->StatusLine() : FString()); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(SBox).HeightOverride(8).Visibility(When({ S::Downloading }))
					[
						SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))
						.Percent_Lambda([this]() { UOTGUpdateSubsystem* U = Updater(); return TOptional<float>(U && U->BytesToGet() > 0 ? float(double(U->BytesDone()) / U->BytesToGet()) : 0.f); })
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
			[
				SNew(SBox).Visibility(When({ S::Available, S::Failed }))[Button(TEXT("Update now"), [this]() { if (UOTGUpdateSubsystem* U = Updater()) U->Download(); }, 14, true)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).Visibility(When({ S::Available }))[Button(TEXT("Later"), [this]() { bUpdateLater = true; }, 14)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
			[
				SNew(SBox).Visibility(When({ S::Ready }))[Button(TEXT("Restart now"), [this]() { if (UOTGUpdateSubsystem* U = Updater()) U->ApplyAndRestart(); }, 14, true)]
			]
		];
}

TSharedRef<SWidget> SOTGMainMenu::SceneryBar()
{
	using S = EOTGUpdateState;
	auto Shown = [this]() {
		UOTGUpdateSubsystem* U = Updater();
		if (!U || !U->SceneryMissing() || U->StartupWindowOpen()) return EVisibility::Collapsed;
		// (downloading or ready to restart: the update bar shows how it's going)
		const S X = U->GetState();
		return X == S::Downloading || X == S::Ready ? EVisibility::Collapsed : EVisibility::Visible;
	};
	auto Line = [this]() {
		UOTGUpdateSubsystem* U = Updater();
		if (!U) return FString();
		const double Gb = U->SceneryBytesMissing() / (1024.0 * 1024.0 * 1024.0);
		FString L = FString::Printf(TEXT("%d of the game's scenery files (%.1f GB) aren't downloaded, so courses load without their trees, turf and water. Download them now: the game starts again by itself when they're in."),
			U->SceneryFilesMissing(), Gb);
		if (U->GetState() == S::Checking) L += TEXT("  Asking GitHub for them...");
		else if (U->GetState() == S::Failed && !U->GetMessage().IsEmpty()) L += FString::Printf(TEXT("  Last try: %s."), *U->GetMessage());
		return L;
	};
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.16f, 0.06f, 0.02f, 0.9f)).Padding(FMargin(16, 10))
		.Visibility_Lambda(Shown)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Font(Font(15, "Bold")).ColorAndOpacity(Gold).AutoWrapText(true).Text(FText::FromString(TEXT("The scenery isn't installed")))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([Line]() { return FText::FromString(Line()); })]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
			[Button(TEXT("Download the scenery"), [this]() { if (UOTGUpdateSubsystem* U = Updater()) U->GetScenery(); }, 14, true)]
		];
}

TSharedRef<SWidget> SOTGMainMenu::NoSceneryWindow()
{
	auto Close = [this]() { bNoSceneryAsking = false; Rebuild(); };
	// (testing, -scenerytest: the scenery taken as missing - the menu photographed,
	// Saved/Screenshots/noscenery_menu.png, then Start on the Play page's course and the window,
	// noscenery_start.png - and the game closed)
	if (FParse::Param(FCommandLine::Get(), TEXT("scenerytest")))
		RegisterActiveTimer(1.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
			static int32 Step = 0, Wait = 0;
			if (!GEngine || ++Wait < 4) return EActiveTimerReturnType::Continue;
			UOTGUpdateSubsystem* U = Updater();
			if (U && U->StartupWindowOpen()) { U->CloseStartupWindow(); return EActiveTimerReturnType::Continue; }
			auto Shot = [](const TCHAR* N) { GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
			if (Step == 0) { Shot(TEXT("noscenery_menu")); Step = 1; Wait = 0; }
			else if (Step == 1) { Start(); UE_LOG(LogTemp, Display, TEXT("scenerytest: asking %d"), bNoSceneryAsking ? 1 : 0); Step = 2; Wait = 0; }
			else if (Step == 2) { Shot(TEXT("noscenery_start")); Step = 3; Wait = 0; }
			else if (Step == 3) { FPlatformMisc::RequestExit(false, TEXT("scenerytest")); return EActiveTimerReturnType::Stop; }
			return EActiveTimerReturnType::Continue;
		}));
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([this]() { return bNoSceneryAsking ? EVisibility::Visible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(680)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Scenery"), 11, Gold)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text(FText::FromString(TEXT("The scenery isn't installed")))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[
						SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this]() {
							UOTGUpdateSubsystem* U = Updater();
							const double Gb = U ? U->SceneryBytesMissing() / (1024.0 * 1024.0 * 1024.0) : 0;
							return FText::FromString(FString::Printf(TEXT("The game's scenery (%.1f GB) hasn't downloaded, so this course will be plain: simple shapes for trees, and no real turf or water. Download it now and the game starts again by itself when it's in, or play the course bare."), Gb));
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Play it bare"), [this]() {
							bNoSceneryAsking = false;
							bNoSceneryOk = true;
							Start();
						}, 14)]
						+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Download the scenery"), [this, Close]() {
							if (UOTGUpdateSubsystem* U = Updater()) U->GetScenery();
							Close();
						}, 14, true)]
					]
					, FMargin(28, 24))
			]
		];
}

void SOTGMainMenu::GoToPage(EPage P)
{
	if (P == EPage::Play) PlayView = EPlayView::Home;
	if (P == EPage::History) bHistoryOverview = bModern;
	if (P == EPage::Practice) { PracticeFocus.Reset(); bPracticeAll = false; PracticeScroll.Reset(); }
	Page = P;
	AddOnWanted.Reset();
	KeyAction.Reset();
	if (P == EPage::Players) { Draft = Profiles; ConfirmRemove = -1; }
	if (P == EPage::Caddie || P == EPage::Commentary) bCaddieAsked = false;   // (looked at afresh each visit)
	Rebuild();
}

void SOTGMainMenu::Rebuild()
{
	// (a page whose add-on is off, from a link or the console: the Add-ons page, saying so)
	if (!PageOn(Page)) { AddOnWanted = PageAddOn(Page); Page = EPage::AddOns; }
	// the tabs: each a group of pages, the one shown lit
	struct FGroup { const TCHAR* Name; TArray<TPair<const TCHAR*, EPage>> Pages; };
	FGroup Groups[] = {
		{ TEXT("Play"), { { TEXT("On this computer"), EPage::Play }, { TEXT("Online"), EPage::Online } } },
		{ TEXT("Practice"), { { otg::addons::On(TEXT("games")) ? TEXT("Range, games and courses") : TEXT("Range and courses"), EPage::Practice }, { TEXT("Saved shots"), EPage::Shots } } },
		{ TEXT("History"), { { TEXT("History"), EPage::History } } },
		{ TEXT("Course builder"), { { TEXT("Course builder"), EPage::Build } } },
		{ TEXT("Players"), { { TEXT("Players"), EPage::Players }, { TEXT("Clubs"), EPage::Clubs } } },
		{ TEXT("Settings"), { { TEXT("Game"), EPage::Settings }, { TEXT("Launch monitor"), EPage::LaunchMonitor }, { TEXT("Key bindings"), EPage::Keys }, { TEXT("Caddie"), EPage::Caddie }, { TEXT("Commentary"), EPage::Commentary } } },
		{ TEXT("Add-ons"), { { TEXT("Add-ons"), EPage::AddOns }, { TEXT("Mods"), EPage::Mods } } },
		{ TEXT("Help"), { { TEXT("How to"), EPage::Guide }, { TEXT("What's new"), EPage::WhatsNew } } },
	};
	for (FGroup& G : Groups) G.Pages.RemoveAll([this](const TPair<const TCHAR*, EPage>& X) { return !PageOn(X.Value); });
	// (the course's studio and editor count as the page they were opened from)
	const EPage Shown = Page == EPage::Studio ? EPage::Build : Page == EPage::Edit ? EditBack : Page;
	int32 OnGroup = INDEX_NONE;
	for (int32 G = 0; G < UE_ARRAY_COUNT(Groups); ++G)
		if (Groups[G].Pages.ContainsByPredicate([&](const TPair<const TCHAR*, EPage>& X) { return X.Value == Shown; })) OnGroup = G;
	if (OnGroup != INDEX_NONE) GroupLast.Add(OnGroup, Shown);
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	for (int32 G = 0; G < UE_ARRAY_COUNT(Groups); ++G)
	{
		if (Groups[G].Pages.IsEmpty()) continue;
		const bool bOn = G == OnGroup;
		const EPage To = GroupLast.Contains(G) && PageOn(GroupLast[G]) ? GroupLast[G] : Groups[G].Pages[0].Value;
		Tabs->AddSlot().AutoWidth().Padding(0, 0, 6, 0)
		[
			SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(FMargin(16, 8, 16, 0))
			.OnClicked_Lambda([this, To]() { GoToPage(To); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Text(FText::FromString(Groups[G].Name)).Font(Font(16, "Bold")).ColorAndOpacity(bOn ? Ink : Dim)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
				[
					SNew(SBox).HeightOverride(3)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(bOn ? Accent : FLinearColor::Transparent).Padding(0)]
				]
			]
		];
	}
	// the group's pages, as chips under the bar (not in the studio: it has the whole screen)
	if (SubBar)
	{
		if (OnGroup != INDEX_NONE && Groups[OnGroup].Pages.Num() > 1 && Page != EPage::Studio &&
			!(bModern && (Page == EPage::Play || (Page == EPage::Practice && !bPracticeAll && PracticeFocus.IsEmpty()))))
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (const auto& X : Groups[OnGroup].Pages)
			{
				const EPage P = X.Value;
				Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Chip(X.Key, [this, P]() { GoToPage(P); }, P == Shown, FLinearColor::Transparent, 14)];
			}
			SubBar->SetContent(SNew(SBox).Padding(FMargin(0, 0, 0, 14))[Row]);
		}
		else SubBar->SetContent(SNullWidget::NullWidget);
	}
	if (TabBar) TabBar->SetContent(Tabs);
	// (the studio's preview plot goes when it's left)
	if (Page != EPage::Studio && Studio.IsValid()) { Body->SetContent(SNullWidget::NullWidget); Studio.Reset(); }
	if (Backdrop) Backdrop->SetImage(bModern || Setup.CourseId.IsEmpty() ? nullptr : PhotoOf(Setup.CourseId, EPhoto::Backdrop));
	ModernBar->SetContent(bModern ? Navigation() : SNullWidget::NullWidget);
	ModernScene->SetContent(bModern && Page != EPage::Studio ? Scene(nullptr, false) : SNullWidget::NullWidget);
	if (Page == EPage::Play)
	{
		// (the lists stay where they were scrolled to)
		const float CourseAt = CourseScroll ? CourseScroll->GetScrollOffset() : 0.f, OptionsAt = OptionsScroll ? OptionsScroll->GetScrollOffset() : 0.f;
		Body->SetContent(PlayPage());
		if (CourseScroll) CourseScroll->SetScrollOffset(CourseAt);
		if (OptionsScroll) OptionsScroll->SetScrollOffset(OptionsAt);
	}
	else if (Page == EPage::Practice)
	{
		// (a game's dropdowns rebuild the page: it stays where it was scrolled to)
		const float At = PracticeScroll ? PracticeScroll->GetScrollOffset() : 0.f;
		Body->SetContent(bModern && !bPracticeAll && PracticeFocus.IsEmpty() ? PracticeHome() : PracticePage());
		if (PracticeScroll && At > 0.f) PracticeScroll->SetScrollOffset(At);
	}
	else if (Page == EPage::Shots)
	{
		const float At = ShotsScroll ? ShotsScroll->GetScrollOffset() : 0.f;
		Body->SetContent(ShotsPage());
		if (ShotsScroll && At > 0.f) ShotsScroll->SetScrollOffset(At);
	}
	else if (Page == EPage::History)
	{
		// (the list, and the round or the trends, stay where they were scrolled to)
		const float At = HistoryScroll ? HistoryScroll->GetScrollOffset() : 0.f, ListAt = HistoryListScroll ? HistoryListScroll->GetScrollOffset() : 0.f;
		Body->SetContent(HistoryPage());
		if (HistoryListScroll) HistoryListScroll->SetScrollOffset(ListAt);
		if (HistoryScroll) HistoryScroll->SetScrollOffset(At);
	}
	else if (Page == EPage::Players) Body->SetContent(PlayersPage());
	else if (Page == EPage::Clubs) Body->SetContent(ClubsPage());
	else if (Page == EPage::Settings) Body->SetContent(SettingsPage());
	else if (Page == EPage::Keys)
	{
		const float At = KeysScroll ? KeysScroll->GetScrollOffset() : 0.f;
		Body->SetContent(KeysPage());
		if (KeysScroll && At > 0.f) KeysScroll->SetScrollOffset(At);
	}
	else if (Page == EPage::Caddie)
	{
		// (a choice rebuilds the page: it stays where it was scrolled to)
		const float At = CaddieScroll ? CaddieScroll->GetScrollOffset() : 0.f;
		Body->SetContent(CaddiePage());
		if (CaddieScroll && At > 0.f) CaddieScroll->SetScrollOffset(At);
	}
	else if (Page == EPage::Commentary)
	{
		const float At = CommentaryScroll ? CommentaryScroll->GetScrollOffset() : 0.f;
		Body->SetContent(CommentaryPage());
		if (CommentaryScroll && At > 0.f) CommentaryScroll->SetScrollOffset(At);
	}
	else if (Page == EPage::AddOns) Body->SetContent(AddOnsPage());
	else if (Page == EPage::Mods) Body->SetContent(ModsPage());
	else if (Page == EPage::WhatsNew) Body->SetContent(WhatsNewPage());
	else if (Page == EPage::Online) Body->SetContent(OnlinePage());
	else if (Page == EPage::Guide) Body->SetContent(GuidePage());
	// (in an online game nobody changes a course: everyone's has to stay the same as the host's)
	else if ((Page == EPage::Build || Page == EPage::Edit || Page == EPage::Studio) && Net() && Net()->InSession()) Body->SetContent(EditorsOff());
	else if (Page == EPage::Build)
	{
		if (!Builder.IsValid())
		{
			SAssignNew(Builder, SOTGCourseBuilder);
			// (built and ready: on to Play with it picked)
			Builder->OnReady = [this](const FString& Id) {
				if (UOTGCourseSubsystem* S = Courses()) CourseList = S->ListCourses();
				if (CourseList.ContainsByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Id; })) { Setup.CourseId = Id; Remember(); }
				Page = EPage::Play;
				PlayView = EPlayView::Home;
				Rebuild();
			};
			Builder->OnEdit = [this](const FString& Id) { OpenEditor(Id); };
			Builder->OnStudio = [this](bool bForests) { OpenStudio(bForests); };
			Builder->OnHowTo = [this]() { OpenGuide(0, 0); };
		}
		Body->SetContent(Builder.ToSharedRef());
	}
	else if (Page == EPage::Edit && Editor.IsValid()) Body->SetContent(Editor.ToSharedRef());
	else if (Page == EPage::Studio)
	{
		if (!Studio.IsValid())
		{
			SAssignNew(Studio, SOTGStudio, bStudioForests);
			Studio->OnClose = [this]() { Page = EPage::Build; Rebuild(); };
		}
		Body->SetContent(Studio.ToSharedRef());
	}
	else Body->SetContent(SNew(SScrollBox) + SScrollBox::Slot().HAlign(HAlign_Left).Padding(FMargin(0, 0, 16, 16))[SNew(SOTGLaunchMonitorPanel).Wide(true)]);
}

// The picked course's way into the editor: there when the helper has what it was built from
TSharedRef<SWidget> SOTGMainMenu::EditLink(const FOTGCourseInfo* Info)
{
	if (!Info || Info->ExportDir.IsEmpty()) return SNullWidget::NullWidget;
	const bool bEditor = otg::addons::On(TEXT("editor"));
	if (Net() && Net()->InSession()) return !bEditor ? SNullWidget::NullWidget : Para(TEXT("Editing is off while you're in an online game"), 12, Dim);
	UGameInstance* G = GameInstance();
	UOTGHelperSubsystem* H = G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
	if (H && H->HasSource(Info->Id))
	{
		const FString Id = Info->Id;
		// (and fetching its map data afresh: the helper's queue, shown on the Course builder page;
		// its trees, grass and looks are kept)
		const bool bQueued = H->ActiveFor(Id) != nullptr;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[bEditor ? StaticCastSharedRef<SWidget>(Ghost(TEXT("Edit this course"), [this, Id]() { OpenEditor(Id); }, 13)) : SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().Padding(bEditor ? 8 : 0, 0, 0, 0).VAlign(VAlign_Center)
			[
				bQueued ? StaticCastSharedRef<SWidget>(Para(TEXT("Updating (see the Course builder)"), 12, Dim))
					: StaticCastSharedRef<SWidget>(SNew(SBox).ToolTipText(FText::FromString(TEXT("Fetch its OpenStreetMap data, heights and photos again, then put it in the game again. Your trees, grass and looks are kept.")))
						[Ghost(TEXT("Update its map data"), [this, Id]() { if (UGameInstance* G2 = GameInstance()) if (UOTGHelperSubsystem* H2 = G2->GetSubsystem<UOTGHelperSubsystem>()) H2->Update(Id); Rebuild(); }, 13)])
			];
	}
	if (!bEditor) return SNullWidget::NullWidget;
	return SNew(SBox).ToolTipText(FText::FromString(TEXT("The editor works from what a course was built from (its OpenStreetMap data and photos), kept in Documents\\OpenTeeGolf\\CourseSources. Courses built in the game are there; this one was made elsewhere (the web version).")))
		[Para(TEXT("Made with the web version: edit it there"), 12, Dim)];
}

void SOTGMainMenu::OpenEditor(const FString& Id, bool bReviewFirst)
{
	if (Net() && Net()->InSession()) return;   // (online: no changing courses)
	SAssignNew(Editor, SOTGCourseEditor, Id).ReviewFirst(bReviewFirst);
	Editor->OnClose = [this](bool bExported) {
		if (bExported) if (UOTGCourseSubsystem* S = Courses()) CourseList = S->ListCourses();
		if (Builder.IsValid()) Builder->Refresh();
		Page = EditBack;
		Editor.Reset();
		Rebuild();
	};
	if (Page != EPage::Edit) EditBack = Page;
	Page = EPage::Edit;
	Rebuild();
}

void SOTGMainMenu::OpenStudio(bool bForests)
{
	bStudioForests = bForests;
	Page = EPage::Studio;
	Rebuild();
}

void SOTGMainMenu::ShowPage(const FString& Name)
{
	if (Name == TEXT("biomes") || Name == TEXT("forests")) { OpenStudio(Name == TEXT("forests")); return; }
	if (Name == TEXT("howto")) { OpenGuide(GuideLesson, GuideStep); return; }
	// (settings<N>: Settings at its Nth part - settings3 the camera)
	if (Name.StartsWith(TEXT("settings")) && Name.Len() > 8 && FChar::IsDigit(Name[8])) { SettingsCat = FCString::Atoi(*Name.Mid(8)); ShowPage(TEXT("settings")); return; }
	Page = Name == TEXT("clubs") ? EPage::Clubs : Name == TEXT("addons") ? EPage::AddOns : Name == TEXT("mods") ? EPage::Mods : Name == TEXT("online") ? EPage::Online : Name == TEXT("players") ? EPage::Players : Name == TEXT("lm") ? EPage::LaunchMonitor : Name == TEXT("settings") ? EPage::Settings : Name == TEXT("keys") ? EPage::Keys : Name == TEXT("caddie") ? EPage::Caddie : Name == TEXT("commentary") ? EPage::Commentary : Name == TEXT("build") ? EPage::Build : Name == TEXT("practice") ? EPage::Practice : Name == TEXT("news") ? EPage::WhatsNew : Name == TEXT("shots") ? EPage::Shots : Name == TEXT("history") ? EPage::History : EPage::Play;
	if (Page == EPage::Players) { Draft = Profiles; ConfirmRemove = -1; }
	Rebuild();
}

void SOTGMainMenu::Start()
{
	UOTGCourseSubsystem* C = Courses();
	if (!C || Setup.CourseId.IsEmpty()) return;
	// (shapes the builder traced or generated, not looked over yet: reviewed first)
	if (const int32 N = ShapesToReview(Setup.CourseId))
	{
		ReviewFirstId = Setup.CourseId;
		ReviewFirstCount = N;
		Rebuild();
		return;
	}
	// (the scenery missing: the course would load with no trees, turf or water - asked first)
	if (UOTGUpdateSubsystem* U = Updater(); U && U->SceneryMissing() && !bNoSceneryOk)
	{
		bNoSceneryAsking = true;
		Rebuild();
		return;
	}
	// (another round left unfinished: the new one takes its place - asked first)
	if (!bUnfinishedOk && otg::unfinished::Get())
	{
		bUnfinishedAsking = true;
		Rebuild();
		return;
	}
	Setup.LastPlayed.Add(Setup.CourseId, FDateTime::UtcNow());
	Remember();
	C->PendingSetup = Setup;
	C->bHasPendingSetup = true;
	C->PlayCourse(Setup.CourseId);
}

// ------------------------------------------------------------------ review the traced shapes first

int32 SOTGMainMenu::ShapesToReview(const FString& Id) const
{
	UGameInstance* G = GameInstance();
	UOTGHelperSubsystem* H = G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
	if (Id.IsEmpty() || !H || !H->HasSource(Id)) return 0;   // (a course made elsewhere: nothing to review it with here)
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(H->SourcesDir(), Id, Id + TEXT(".real.json")))) return 0;
	TSharedPtr<FJsonObject> Real;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Real) || !Real.IsValid()) return 0;
	const TSharedPtr<FJsonObject>* Features = nullptr;
	if (!Real->TryGetObjectField(TEXT("features"), Features)) return 0;
	// (as the editor's Shapes to review: FOTGSourceShape::ToReview - a shape the player changed is
	// saved as theirs, "user")
	int32 N = 0;
	for (const TCHAR* K : { TEXT("green"), TEXT("fairway"), TEXT("tee"), TEXT("bunker") })
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!(*Features)->TryGetArrayField(K, List)) continue;
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> F = V.IsValid() ? V->AsObject() : nullptr;
			if (!F.IsValid()) continue;
			FString From;
			bool bOk = false, bHole = false;
			F->TryGetStringField(TEXT("src"), From);
			F->TryGetBoolField(TEXT("ok"), bOk);
			F->TryGetBoolField(TEXT("hole"), bHole);
			if ((From == TEXT("photo") || From == TEXT("gen")) && !bOk && !bHole) N++;
		}
	}
	return N;
}

TSharedRef<SWidget> SOTGMainMenu::ReviewFirstWindow()
{
	auto Close = [this]() { ReviewFirstId.Reset(); ReviewFirstCount = 0; Rebuild(); };
	// (testing, -reviewfirsttest=<id>: that course picked and started - the window photographed,
	// Saved/Screenshots/reviewfirst.png - then Review now, the editor photographed, and the game closed)
	FString Test;
	if (FParse::Value(FCommandLine::Get(), TEXT("reviewfirsttest="), Test))
		RegisterActiveTimer(1.f, FWidgetActiveTimerDelegate::CreateLambda([this, Test](double, float) {
			static int32 Step = 0, Wait = 0;
			if (!GEngine || ++Wait < 3) return EActiveTimerReturnType::Continue;
			auto Shot = [](const TCHAR* N) { GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
			if (Step == 0) { Setup.CourseId = Test; Start(); UE_LOG(LogTemp, Display, TEXT("reviewfirsttest: %d shapes to review on %s"), ReviewFirstCount, *Test); Step = 1; Wait = 0; }
			else if (Step == 1) { Shot(TEXT("reviewfirst")); Step = 2; Wait = 0; }
			else if (Step == 2) { const FString Id = ReviewFirstId; ReviewFirstId.Reset(); ReviewFirstCount = 0; if (!Id.IsEmpty()) OpenEditor(Id, true); Step = 3; Wait = -8; }
			else if (Step == 3) { Shot(TEXT("reviewfirst_editor")); Step = 4; Wait = 0; }
			else if (Step == 4) { FPlatformMisc::RequestExit(false, TEXT("reviewfirsttest")); return EActiveTimerReturnType::Stop; }
			return EActiveTimerReturnType::Continue;
		}));
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([this]() { return ReviewFirstId.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(760)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Review the course first"), 11, Gold)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[
						SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this]() {
							return FText::FromString(FString::Printf(TEXT("%d shape%s on this course %s to be looked over"), ReviewFirstCount, ReviewFirstCount == 1 ? TEXT("") : TEXT("s"), ReviewFirstCount == 1 ? TEXT("needs") : TEXT("need")));
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[
						SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true)
						.Text(FText::FromString(TEXT("OpenStreetMap doesn't have some of this course's greens, fairways, tees or bunkers, so the builder traced them from the aerial photo or made simple ones. Before you play, check each one in the course editor: keep it if it's right, reshape it if it's close, or delete it if it isn't there. Then save, and the round is yours.")))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Not now"), [Close]() { Close(); }, 14)]
						+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Review now"), [this]() {
							const FString Id = ReviewFirstId;
							ReviewFirstId.Reset(); ReviewFirstCount = 0;
							OpenEditor(Id, true);
						}, 14, true)]
					]
					, FMargin(28, 24))
			]
		];
}
