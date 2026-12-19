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

void SOTGLaunchMonitorPanel::Construct(const FArguments& Args)
{
	bWide = Args._Wide;
	if (UOTGLaunchMonitorSubsystem* L = LM())
	{
		Draft = L->GetMevoSetup();
		bArmOnTurn = L->GetArmOnTurn();
		Shown = L->GetConnection();
		bShownOff = L->IsDeviceOff();
		Address = Shown == EOTGConnection::Frp ? L->GetFrpUrl() : L->GetMevoHost();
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
	if (UOTGLaunchMonitorSubsystem* L = LM(); L && L->IsMevoLiveViewOn()) L->SetMevoLiveView(false);
}

void SOTGLaunchMonitorPanel::Rebuild()
{
	UOTGLaunchMonitorSubsystem* L = LM();
	if (!L) { Body->SetContent(Text(TEXT("No launch monitor connection"), 15, Soft)); return; }
	const EOTGConnection C = L->GetConnection();
	// (each card's controls column: narrower in the pause menu)
	const float CW = bWide ? SetControlW : 220.f;
	TArray<TSharedRef<SWidget>> Cards;

	// ---- how shots arrive, and where from
	{
		FSetCard K;
		K.ControlW = CW;
		const TPair<EOTGConnection, FString> Options[] = {
			{ EOTGConnection::FSGolf, TEXT("FS Golf (OpenConnect)") }, { EOTGConnection::Direct, TEXT("Mevo+ directly") },
			{ EOTGConnection::R10, TEXT("Garmin R10") }, { EOTGConnection::Square, TEXT("Square Golf") }, { EOTGConnection::Rela, TEXT("rēlā") }, { EOTGConnection::Rapsodo, TEXT("Rapsodo MLM2PRO") }, { EOTGConnection::ProTee, TEXT("ProTee VX") }, { EOTGConnection::R50, TEXT("Garmin R50") }, { EOTGConnection::Frp, TEXT("Other (FRP)") },
		};
		TArray<FString> Ids;
		TMap<FString, FString> Names;
		for (const auto& O : Options) { const FString Id = FString::FromInt(int32(O.Key)); Ids.Add(Id); Names.Add(Id, O.Value); }
		K.Add(TEXT("Your launch monitor"), FString(),
			SNew(SBox).WidthOverride(CW)[Dropdown(Ids, FString::FromInt(int32(C)), [Names](const FString& Id) { const FString* N = Names.Find(Id); return N ? *N : Id; },
				[this](const FString& Id) {
					const EOTGConnection X = EOTGConnection(FCString::Atoi(*Id));
					if (UOTGLaunchMonitorSubsystem* M = LM())
					{
						M->SetConnection(X);
						Address = X == EOTGConnection::Frp ? M->GetFrpUrl() : M->GetMevoHost();
					}
					Rebuild();
				}, 14)]);
		// where it is
		auto Hint = [&]() -> FString {
			switch (C)
			{
			case EOTGConnection::FSGolf: return FString::Printf(TEXT("In FS Golf, connect to this PC (OpenConnect, port %d)."), L->GetOpenConnectPort());
			case EOTGConnection::Direct: return TEXT("Join this PC to the Mevo+'s Wi-Fi (FS M2-...); FS Golf must be closed.");
			case EOTGConnection::R10: return TEXT("Pair the R10 in Windows Bluetooth settings; the game runs its bridge program.");
			case EOTGConnection::Square: return TEXT("Turn the Square Golf on; the game runs its bridge program.");
			case EOTGConnection::Rela: return FString::Printf(TEXT("In rēlā (docs.rela.golf), connect your launch monitor, and in Settings > Simulator Connection set the host to this PC (127.0.0.1 if rēlā runs here) and the port to %d. Then start it."), L->GetOpenConnectPort());
			case EOTGConnection::Rapsodo: return FString::Printf(TEXT("Run the free MLM2PRO Connector, set up as its own instructions say (including the authorisation in the Rapsodo app, which expires: redo it when the Connector says so). In the Connector's settings send to this PC (127.0.0.1 if it runs here) and the port to %d, then connect the MLM2PRO (steady red light). Putts don't come from the MLM2PRO."), L->GetOpenConnectPort());
			case EOTGConnection::ProTee: return L->GetOpenConnectPort() == 921
				? TEXT("Experimental, through VX Connector (github.com/zonkey-acoustic/vx-connector): an unofficial program, not supported by ProTee, that a ProTee Labs update can stop working. Run it on this PC, right-click its tray icon and choose Switch to OpenAPI Compatible. Then in ProTee Labs, under Game Options, set Game to GSPro and click Connect (dismiss its warning that OpenAPI is no longer supported). The tray icon turns green when both are connected.")
				: FString::Printf(TEXT("VX Connector only sends to port 921, and this game is listening on port %d: start the game without -ocport to use a ProTee VX."), L->GetOpenConnectPort());
			case EOTGConnection::R50: return L->GetOpenConnectPort() == 921
				? TEXT("Experimental and not yet tried with a real R50, through the KG2L Universal R50 Connector (github.com/chrisk8635/R50-Universal-Downloads): an unofficial, unsigned program, not supported by Garmin, that an R50 or GSPro update can stop working. It needs GSPro installed on this PC (it gets the shots through GSPro's GSPconnect.exe). Close GSPro, and on the R50 choose Connect > GSPro, with this PC on the same network as the R50 or on the R50's Wi-Fi hotspot. Run the connector on this PC, choose its muni mode, point it at GSPconnect.exe and press Start connector.")
				: FString::Printf(TEXT("The R50 Connector's muni mode only sends to port 921, and this game is listening on port %d: start the game without -ocport to use a Garmin R50."), L->GetOpenConnectPort());
			default: return TEXT("The device's Flight Relay Protocol address (ws://...).");
			}
		};
		K.Wide(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 1, 10, 0)[Caps(TEXT("How"), 11, Accent)]
			+ SHorizontalBox::Slot().FillWidth(1)[Para(Hint(), 13, Soft)]);
		if (C == EOTGConnection::Direct || C == EOTGConnection::Frp)
			K.Wide(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
				[
					SNew(SEditableTextBox).Style(&SearchStyle()).Text(FText::FromString(Address)).Font(Font(14))
					.OnTextChanged_Lambda([this](const FText& T) { Address = T.ToString(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Connect"), [this, C]() { if (UOTGLaunchMonitorSubsystem* X = LM()) X->SetConnection(C, Address.TrimStartAndEnd()); Rebuild(); }, 14)]);
		Cards.Add(K.Make(TEXT("Connection")));
	}

	// ---- what it's doing (Tick keeps it current)
	{
		FSetCard K;
		TSharedRef<SHorizontalBox> Btns = SNew(SHorizontalBox);
		Btns->AddSlot().AutoWidth()[Button(TEXT("Test shot"), [this]() { if (UOTGLaunchMonitorSubsystem* X = LM()) X->InjectShot(150, 12, 0, 2700, 0); }, 14)];
		if (!(C == EOTGConnection::FSGolf || C == EOTGConnection::Rela || C == EOTGConnection::Rapsodo || C == EOTGConnection::ProTee || C == EOTGConnection::R50))
			Btns->AddSlot().AutoWidth().Padding(8, 0, 0, 0)[Button(L->IsDeviceOff() ? TEXT("Connect") : TEXT("Disconnect"), [this]() {
				if (UOTGLaunchMonitorSubsystem* X = LM()) { if (X->IsDeviceOff()) X->ConnectDevice(); else X->DisconnectDevice(); }
				Rebuild();
			}, 14)];
		K.Wide(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SAssignNew(StatusText, STextBlock).Font(Font(16, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SAssignNew(DetailText, STextBlock).Font(Font(13)).ColorAndOpacity(Soft).AutoWrapText(true)], FMargin(0, 4, 0, 6));
		Cards.Add(K.Make(TEXT("Status"), FString(), Btns));
	}

	// ---- the Mevo+ camera: live view for lining up the ball (armed or not)
	bShownLive = L->IsMevoLiveViewOn();
	LiveText.Reset();
	if (C == EOTGConnection::Direct && !L->IsDeviceOff())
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
		Cards.Add(K.Make(TEXT("Camera"), TEXT("Place the ball inside the box, on the centre line, and aim the Mevo+ straight down your target line. The box is a guide only."),
			Button(bShownLive ? TEXT("Stop live view") : TEXT("Start live view"), [this]() {
				if (UOTGLaunchMonitorSubsystem* X = LM()) X->SetMevoLiveView(!X->IsMevoLiveViewOn());
				Rebuild();
			}, 13, bShownLive)));
	}

	// ---- the Mevo+ setup
	if (C == EOTGConnection::Direct)
	{
		FSetCard K;
		K.ControlW = bWide ? 160.f : 120.f;
		K.Add(TEXT("Mevo+ to ball (m)"), FString(), Number(1.5, 6, 0.01, [this]() { return Draft.DistanceM; }, [this](double X) { Draft.DistanceM = X; }));
		K.Add(TEXT("Mat height (in)"), FString(), Number(0, 10, 0.25, [this]() { return Draft.SurfaceIn; }, [this](double X) { Draft.SurfaceIn = X; }));
		K.Add(TEXT("Driver tee height (in)"), FString(), Number(0, 4, 0.25, [this]() { return Draft.TeeHeightIn; }, [this](double X) { Draft.TeeHeightIn = X; }));
		K.Add(TEXT("Tracking minimum"), FString(), Number(0.6, 1, 0.05, [this]() { return Draft.TrackPct; }, [this](double X) { Draft.TrackPct = X; }));
		K.Add(TEXT("Balls"), FString(), SNew(SBox).WidthOverride(K.ControlW)[Dropdown(Draft.BallType == 1, TEXT("Standard"), TEXT("RCT"), [this](bool bRct) { Draft.BallType = bRct ? 1 : 0; Rebuild(); }, 14)]);
		K.Add(TEXT("Arm only on my turn"), TEXT("Stays quiet between shots."),
			SetTick([this]() { return bArmOnTurn; }, [this](bool b) { bArmOnTurn = b; if (UOTGLaunchMonitorSubsystem* X = LM()) X->SetArmOnTurn(bArmOnTurn); }));
		K.Add(TEXT("Fast shots"), TEXT("Don't wait ~2 s when the spin read fails. When the Mevo+ reads the spin, a full swing is ready about 0.55 s after impact. When the read fails it takes about 2 s; with fast shots the ball takes off with the first reading (speed and angles final, spin estimated) and is corrected in flight. Chips and putts always wait."),
			SetTick([this]() { return Draft.bFast; }, [this](bool b) { Draft.bFast = b; }));
		K.Add(TEXT("Fast shots: wait up to (s)"), TEXT("How long to wait for the full reading before taking off with the first one (0.6-3 s; 0.7 is about right). 2 or more is the same as fast shots off."),
			Number(0.6, 3, 0.1, [this]() { return FMath::Max(0.6, Draft.FastWait); }, [this](double X) { Draft.FastWait = X; }));
		Cards.Add(K.Make(TEXT("Mevo+ setup"), TEXT("Changes here apply when you save them."), Button(TEXT("Save the setup"), [this]() { if (UOTGLaunchMonitorSubsystem* X = LM()) X->SetMevoSetup(Draft); }, 14, true)));
	}

	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, bWide ? 16 : 10)
	[
		bWide ? SetHeader(TEXT("Launch monitor"), TEXT("How your launch monitor sends its shots to the game, and how it's doing."))
			: StaticCastSharedRef<SWidget>(Text(TEXT("Launch monitor"), 22, Ink, "Bold"))
	];
	for (const TSharedRef<SWidget>& Cd : Cards) V->AddSlot().AutoHeight().Padding(0, 0, 0, bWide ? 14 : 10)[Cd];
	Shown = C;
	bShownOff = L->IsDeviceOff();
	Body->SetContent(V);
}

void SOTGLaunchMonitorPanel::UpdateLiveView()
{
	UOTGLaunchMonitorSubsystem* L = LM();
	if (!L || !L->IsMevoLiveViewOn())
	{
		if (LiveTex.IsValid())
		{
			LiveBrush->SetResourceObject(nullptr);
			LiveTex.Reset();
		}
		LiveSerial = 0;
		return;
	}
	if (LiveText) LiveText->SetText(FText::FromString(L->GetMevoLiveViewText()));
	int32 W = 0, H = 0;
	if (!L->TakeMevoLiveViewFrame(LiveSerial, LivePixels, W, H) || W <= 0 || H <= 0 || LivePixels.Num() < int64(W) * H * 4) return;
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
	if (L->GetConnection() != Shown || L->IsDeviceOff() != bShownOff || L->IsMevoLiveViewOn() != bShownLive) Rebuild();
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
	if (FMath::IsFinite(S.Tilt)) D.Add(FString::Printf(TEXT("Level: tilt %.1f°, roll %.1f° (aim for %.0f° tilt, 0° roll)"), S.Tilt, S.Roll, Draft.TiltTarget));
	if (!S.DeviceText.IsEmpty()) D.Add(FString::Printf(TEXT("It says: %s"), *S.DeviceText));
	if (S.LastShotAt.GetTicks()) D.Add(FString::Printf(TEXT("Last shot: %s"), *(S.LastShotAt + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%H:%M:%S"))));
	DetailText->SetText(FText::FromString(FString::Join(D, TEXT("\n"))));
}
