// See SOTGLaunchMonitorPanel.h. (The web version's Mevo+ setup page: mevo-page.js.)

#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "UI/Menus/SOTGMainMenu.h"
#include "Round/OTGMiniGolf.h"
#include "UI/Builder/SOTGCourseBuilder.h"
#include "UI/Editor/SOTGCourseEditor.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "GeneralProjectSettings.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "App/OTGUpdateSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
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

// ------------------------------------------------------------------ the launch monitor

UOTGLaunchMonitorSubsystem* SOTGLaunchMonitorPanel::LM() const
{
	UGameInstance* GI = GameInstance();
	return GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
}

void SOTGLaunchMonitorPanel::ReadSettings()
{
	UOTGLaunchMonitorSubsystem* L = LM();
	if (!L) return;
	Address = L->GetAddress();
	bSteps = !L->GetStatus().bConnected;   // (set up already: the steps fold away)
	bAddress = bMore = false;
	Draft.Reset();
	for (const FOTGLMSetting& S : L->GetInfo().Settings) Draft.Add(S.Key, L->GetSetting(S.Key));
}

void SOTGLaunchMonitorPanel::Construct(const FArguments& Args)
{
	bWide = Args._Wide;
	if (UOTGLaunchMonitorSubsystem* L = LM())
	{
		ReadSettings();
		Shown = L->GetConnection();
		bShownOff = L->IsDeviceOff();
	}
	LiveBrush = MakeShared<FSlateBrush>();
	LiveBrush->DrawAs = ESlateBrushDrawType::Image;
	LiveBrush->ImageSize = FVector2D(1024, 768);
	ChildSlot[SAssignNew(Body, SBox).WidthOverride(bWide ? FOptionalSize() : FOptionalSize(560.f)).MaxDesiredWidth(bWide ? FOptionalSize(1100.f) : FOptionalSize())];
	Rebuild();
}

SOTGLaunchMonitorPanel::~SOTGLaunchMonitorPanel()
{
	// (the camera only streams while someone's looking)
	if (UOTGLaunchMonitorSubsystem* L = LM(); L && L->IsLiveViewOn()) L->SetLiveView(false);
}

// What the launch monitor measures, in a line or two
static FString MeasuresLine(const UOTGLaunchMonitorSubsystem& L)
{
	TArray<FString> Yes, No;
	bool bAsk = false;
	auto Add = [&](EOTGLMMeasure M, const TCHAR* What) {
		const EOTGLMAbility A = L.Measures(M);
		if (A == EOTGLMAbility::Yes) Yes.Add(What);
		else if (A == EOTGLMAbility::No) No.Add(What);
		else bAsk = true;
	};
	Add(EOTGLMMeasure::ClubSpeed, TEXT("club speed"));
	Add(EOTGLMMeasure::FaceAndPath, TEXT("face and path"));
	Add(EOTGLMMeasure::AttackAngle, TEXT("attack angle"));
	Add(EOTGLMMeasure::Putts, TEXT("putts"));
	Yes.Insert(TEXT("the ball"), 0);
	auto Listed = [](TArray<FString> L, const TCHAR* Last) {
		if (L.Num() < 2) return L.Num() ? L[0] : FString();
		const FString End = L.Pop();
		return FString::Join(L, TEXT(", ")) + Last + End;
	};
	FString S = TEXT("Measures ") + Listed(Yes, TEXT(" and ")) + TEXT(".");
	if (No.Num()) S += TEXT(" Doesn't measure ") + Listed(No, TEXT(" or ")) + TEXT(".");
	if (bAsk) S += TEXT(" The rest shows here once you've hit a few shots.");
	return S;
}

void SOTGLaunchMonitorPanel::Rebuild()
{
	UOTGLaunchMonitorSubsystem* L = LM();
	if (!L) { Body->SetContent(Text(TEXT("No launch monitor connection"), 15, Soft)); return; }
	const FOTGLaunchMonitorInfo& Info = L->GetInfo();
	// (each card's controls column: narrower in the pause menu)
	const float CW = bWide ? SetControlW : 220.f;
	TArray<TSharedRef<SWidget>> Cards;

	// ---- which one, and how it's doing (Tick keeps that current)
	{
		FSetCard K;
		K.ControlW = CW;
		TArray<FString> Ids;
		TMap<FString, FString> Names;
		for (const FOTGLaunchMonitorInfo& I : L->LaunchMonitors()) { Ids.Add(I.Id); Names.Add(I.Id, I.bExperimental ? I.Name + TEXT(" (experimental)") : I.Name); }
		K.Add(TEXT("Launch monitor"), FString(),
			SNew(SBox).WidthOverride(CW)[Dropdown(Ids, Info.Id, [Names](const FString& Id) { const FString* N = Names.Find(Id); return N ? *N : Id; },
				[this](const FString& Id) {
					if (UOTGLaunchMonitorSubsystem* M = LM()) M->SetConnection(Id);
					ReadSettings();
					Rebuild();
				}, 14)]);
		TSharedRef<SHorizontalBox> Btns = SNew(SHorizontalBox);
		Btns->AddSlot().AutoWidth()[Button(TEXT("Test shot"), [this]() { if (UOTGLaunchMonitorSubsystem* X = LM()) X->InjectShot(150, 12, 0, 2700, 0); }, 14)];
		if (Info.bCanDisconnect)
			Btns->AddSlot().AutoWidth().Padding(8, 0, 0, 0)[Button(L->IsDeviceOff() ? TEXT("Connect") : TEXT("Disconnect"), [this]() {
				if (UOTGLaunchMonitorSubsystem* X = LM()) { if (X->IsDeviceOff()) X->ConnectDevice(); else X->DisconnectDevice(); }
				Rebuild();
			}, 14)];
		K.Wide(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SAssignNew(StatusText, STextBlock).Font(Font(16, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SAssignNew(DetailText, STextBlock).Font(Font(13)).ColorAndOpacity(Soft).AutoWrapText(true)]);
		K.Wide(SAssignNew(MeasuresText, STextBlock).Font(Font(13)).ColorAndOpacity(Soft).AutoWrapText(true));
		Cards.Add(K.Make(TEXT("Your launch monitor"), FString(), Btns));
	}

	// ---- setting it up: folded away once it's connected
	{
		FSetCard K;
		if (bSteps)
		{
			if (!Info.Note.IsEmpty()) K.Wide(Para(Info.Note, 13, Info.bExperimental ? Gold : Soft));
			TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
			for (int32 i = 0; i < Info.Steps.Num(); i++)
				List->AddSlot().AutoHeight().Padding(0, i ? 8 : 0, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(16)[Text(FString::FromInt(i + 1), 14, Accent, "Bold")]]
					+ SHorizontalBox::Slot().FillWidth(1)[Para(Info.Steps[i], 14, Ink)]
				];
			if (Info.Steps.Num()) K.Wide(List);
			const bool bBox = Info.bAddress && (bAddress || !Info.bAddressRarely);
			if (!Info.Link.IsEmpty() || (Info.bAddress && !bBox))
			{
				TSharedRef<SHorizontalBox> More = SNew(SHorizontalBox);
				if (!Info.Link.IsEmpty()) More->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(Info.LinkText, [Url = Info.Link]() { FPlatformProcess::LaunchURL(*Url, nullptr, nullptr); }, 13)];
				if (Info.bAddress && !bBox) More->AddSlot().AutoWidth()[Button(TEXT("Use another address"), [this]() { bAddress = true; Rebuild(); }, 13)];
				K.Wide(More);
			}
			if (bBox)
				K.Wide(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
					[
						SNew(SEditableTextBox).Style(&SearchStyle()).Text(FText::FromString(Address)).Font(Font(14))
						.OnTextChanged_Lambda([this](const FText& T) { Address = T.ToString(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Connect"), [this, Id = Info.Id]() { if (UOTGLaunchMonitorSubsystem* X = LM()) X->SetConnection(Id, Address.TrimStartAndEnd()); Rebuild(); }, 14)]);
		}
		Cards.Add(K.Make(TEXT("Setting it up"), FString(), Button(bSteps ? TEXT("Hide") : TEXT("Show the steps"), [this]() { bSteps = !bSteps; Rebuild(); }, 13)));
	}

	// ---- its camera, if the game can see it: live view for lining up the ball (armed or not)
	bShownLive = L->IsLiveViewOn();
	LiveText.Reset();
	if (Info.Camera == EOTGLMAbility::Yes && !L->IsDeviceOff())
	{
		FSetCard K;
		if (bShownLive)
		{
			// The picture is drawn 520 x 390 (the camera's 1024 x 768); the guide is mevo.html's: the
			// centre line and the "ball here" box at (432, 470), 160 square, in the camera's pixels
			static const FSlateRoundedBoxBrush GuideBox(FLinearColor::Transparent, 5.f, FLinearColor(1.f, 0.82f, 0.35f, 0.9f), 2.f);
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			const float Sx = 520.f / 1024.f, Sy = 390.f / 768.f;
			// (centred, the picture and its guide scaled together: in the card's full width it was
			// stretched wide, the box left behind at the left)
			K.Wide(SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Center)
				[
				SNew(SBox).WidthOverride(520).HeightOverride(390)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.6f))]
					+ SOverlay::Slot()[SNew(SImage).Image(LiveBrush.Get()).Visibility_Lambda([this]() { return LiveTex.IsValid() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })]
					+ SOverlay::Slot().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(2)[SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(1.f, 0.82f, 0.35f, 0.6f))]]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(432 * Sx, 470 * Sy, 0, 0)
					[
						SNew(SBox).WidthOverride(160 * Sx).HeightOverride(160 * Sy)[SNew(SBorder).BorderImage(&GuideBox)]
					]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(432 * Sx, 470 * Sy + 160 * Sy + 2, 0, 0)
					[
						SNew(SBox).WidthOverride(160 * Sx)[SNew(STextBlock).Text(FText::FromString(TEXT("ball here"))).Font(Font(11)).ColorAndOpacity(Gold).Justification(ETextJustify::Center)]
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(16)
					[
						SAssignNew(LiveText, STextBlock).Font(Font(14)).ColorAndOpacity(Ink).AutoWrapText(true).Justification(ETextJustify::Center)
					]
				]
				]);
		}
		Cards.Add(K.Make(TEXT("Camera"), Info.CameraHelp,
			Button(bShownLive ? TEXT("Stop live view") : TEXT("Start live view"), [this]() {
				if (UOTGLaunchMonitorSubsystem* X = LM()) X->SetLiveView(!X->IsLiveViewOn());
				Rebuild();
			}, 13, bShownLive)));
	}

	// ---- its own settings
	if (Info.Settings.Num())
	{
		FSetCard K;
		K.ControlW = bWide ? 160.f : 120.f;
		bool bSave = false;
		for (const FOTGLMSetting& S : Info.Settings)
		{
			if (S.bMore && !bMore) continue;
			// (most wait for the Save button; the rest are saved as they're changed)
			const FString Key = S.Key;
			auto Get = [this, Key]() { return Draft.FindRef(Key); };
			auto Set = [this, Key, bAtOnce = S.bAtOnce](double X) {
				Draft.Add(Key, X);
				if (UOTGLaunchMonitorSubsystem* L2 = bAtOnce ? LM() : nullptr) L2->SetSettings({ { Key, X } });
			};
			bSave |= !S.bAtOnce;
			switch (S.Kind)
			{
			case FOTGLMSetting::EKind::Tick:
				K.Add(S.Label, S.Help, SetTick([Get]() { return Get() != 0; }, [Set](bool b) { Set(b ? 1 : 0); }));
				break;
			case FOTGLMSetting::EKind::Choice:
			{
				const int32 Now = FMath::Clamp(FMath::RoundToInt32(Get()), 0, FMath::Max(0, S.Choices.Num() - 1));
				K.Add(S.Label, S.Help, SNew(SBox).WidthOverride(K.ControlW)[Dropdown(S.Choices, S.Choices.IsValidIndex(Now) ? S.Choices[Now] : FString(), nullptr,
					[this, Set, Choices = S.Choices](const FString& V) { Set(FMath::Max(0, Choices.Find(V))); Rebuild(); }, 14)]);
				break;
			}
			default:
				K.Add(S.Label, S.Help, Number(S.Min, S.Max, S.Step, [Get, Min = S.Min]() { return FMath::Max(Min, Get()); }, Set));
				break;
			}
		}
		if (!bMore && Info.Settings.ContainsByPredicate([](const FOTGLMSetting& X) { return X.bMore; }))
			K.Wide(SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("More settings"), [this]() { bMore = true; Rebuild(); }, 13)]);
		TSharedRef<SWidget> Save = SNullWidget::NullWidget;
		if (bSave) Save = Button(TEXT("Save the setup"), [this]() { if (UOTGLaunchMonitorSubsystem* X = LM()) X->SetSettings(Draft); }, 14, true);
		Cards.Add(K.Make(Info.SettingsTitle, bSave ? TEXT("Changes here apply when you save them.") : TEXT(""), Save));
	}

	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, bWide ? 16 : 10)
	[
		bWide ? SetHeader(TEXT("Launch monitor"), TEXT("How your launch monitor sends its shots to the game, and how it's doing."))
			: StaticCastSharedRef<SWidget>(Text(TEXT("Launch monitor"), 22, Ink, "Bold"))
	];
	for (const TSharedRef<SWidget>& Cd : Cards) V->AddSlot().AutoHeight().Padding(0, 0, 0, bWide ? 14 : 10)[Cd];
	Shown = Info.Id;
	bShownOff = L->IsDeviceOff();
	Body->SetContent(V);
}

void SOTGLaunchMonitorPanel::UpdateLiveView()
{
	UOTGLaunchMonitorSubsystem* L = LM();
	if (!L || !L->IsLiveViewOn())
	{
		if (LiveTex.IsValid())
		{
			LiveBrush->SetResourceObject(nullptr);
			LiveTex.Reset();
		}
		LiveSerial = 0;
		return;
	}
	if (LiveText) LiveText->SetText(FText::FromString(L->GetLiveViewText()));
	int32 W = 0, H = 0;
	if (!L->TakeLiveViewFrame(LiveSerial, LivePixels, W, H) || W <= 0 || H <= 0 || LivePixels.Num() < int64(W) * H * 4) return;
	if (!LiveTex.IsValid() || LiveTex->GetSizeX() != W || LiveTex->GetSizeY() != H)
	{
		UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!T) return;
		LiveTex.Reset(T);
		LiveBrush->SetResourceObject(T);
		LiveBrush->ImageSize = FVector2D(W, H);
	}
	UTexture2D* T = LiveTex.Get();
	void* Data = T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, LivePixels.GetData(), int64(W) * H * 4);
	T->GetPlatformData()->Mips[0].BulkData.Unlock();
	T->UpdateResource();
}

void SOTGLaunchMonitorPanel::Tick(const FGeometry& Geometry, const double Time, const float Dt)
{
	SCompoundWidget::Tick(Geometry, Time, Dt);
	UOTGLaunchMonitorSubsystem* L = LM();
	if (!L || !StatusText) return;
	if (L->GetConnection() != Shown) ReadSettings();   // (changed from outside the page)
	if (L->GetConnection() != Shown || L->IsDeviceOff() != bShownOff || L->IsLiveViewOn() != bShownLive) Rebuild();
	UpdateLiveView();
	const FOTGLaunchMonitorStatus S = L->GetStatus();
	FString Line = (S.Device.IsEmpty() ? FString(TEXT("Launch monitor")) : S.Device) + TEXT(": ") + S.Text;
	if (S.Battery >= 0) Line += FString::Printf(TEXT("  ·  %d%%"), S.Battery);
	StatusText->SetText(FText::FromString(Line));
	StatusText->SetColorAndOpacity(S.bReady ? Green : S.bConnected ? Gold : Ink);
	TArray<FString> D;
	if (!S.Error.IsEmpty()) D.Add(S.Error);
	if (!S.PortError.IsEmpty()) D.Add(S.PortError);
	if (!S.Mode.IsEmpty()) D.Add(FString::Printf(TEXT("Mode: %s"), *S.Mode));
	if (FMath::IsFinite(S.Tilt)) D.Add(FString::Printf(TEXT("Level: tilt %.1f°, roll %.1f° (aim for %.0f° tilt, 0° roll)"), S.Tilt, S.Roll, S.TiltTarget));
	if (!S.DeviceText.IsEmpty()) D.Add(FString::Printf(TEXT("It says: %s"), *S.DeviceText));
	if (S.LastShotAt.GetTicks()) D.Add(FString::Printf(TEXT("Last shot: %s"), *(S.LastShotAt + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%H:%M:%S"))));
	if (MeasuresText) MeasuresText->SetText(FText::FromString(MeasuresLine(*L)));
	DetailText->SetVisibility(D.Num() ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	DetailText->SetText(FText::FromString(FString::Join(D, TEXT("\n"))));
}
