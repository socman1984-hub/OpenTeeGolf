// See OTGRound.h: setting the round up, the course and the hole (tees, pins, the aim, the club), every
// frame, and the pause menu. The rest of the round is in files by purpose: OTGRoundInput.cpp (the
// keys), OTGRoundShot.cpp (shots, relief, holing out), OTGRoundTurns.cpp (players taking turns),
// OTGRoundView.cpp (the ball, the aim, the tracer, the cameras), OTGRoundHud.cpp (the HUD),
// OTGRoundLook.cpp (the look and the weather on the scene), OTGRoundSlopeGrid.cpp, OTGRoundRange.cpp,
// OTGRoundExtras.cpp, OTGSky.cpp, and the console commands: OTGRoundCommands.cpp.

#include "Round/OTGRound.h"
#include "Round/OTGRoundTee.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "Round/OTGRoundCamera.h"
#include "Round/OTGKnockdown.h"
#include "Round/OTGRangeTargets.h"
#include "Tracer/OTGShotTracerComponent.h"
#include "World/OTGRuntimeCourse.h"
#include "World/OTGScenery.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Components/DecalComponent.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGKeys.h"
#include "App/OTGMods.h"
#include "Round/OTGMiniGolf.h"
#include "App/OTGNetSubsystem.h"

#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture2D.h"
#include "Minimap/SOTGMinimap.h"
#include "App/OTGPrefs.h"
#include "UI/Hud/SOTGPanels.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "TimerManager.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/Hud/SOTGRange.h"
#include "UI/Hud/SOTGSecondScreen.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"
#include "UI/OTGUnits.h"
#include "HAL/IConsoleManager.h"

// (the flight camera: how soon after the ball's top it goes after the ball, and how far to the side)
static TAutoConsoleVariable<float> CVarChaseAfterApex(TEXT("OTG.Camera.ChaseAfterApex"), 0.4f, TEXT("Seconds after the ball's top that the flight camera starts after it"));
static TAutoConsoleVariable<int32> CVarCameraLog(TEXT("OTG.Camera.Log"), 0, TEXT("(testing) 1: log where the ball sits in the picture every frame of a flight"));
static TAutoConsoleVariable<float> CVarChaseSide(TEXT("OTG.Camera.ChaseSide"), 400.f, TEXT("How far to the side (cm) the chasing camera sits, toward the way the ball curves"));

AOTGRound::AOTGRound()
{
	Turns.Round = Camera.Round = HudView.Round = Scene.Round = Changing.Round = RainFx.Round = WaterFx.Round = Sounds.Round = Flag.Round = SlopeGrid.Round = RangeMode.Round = Online.Round = Replay.Round = History.Round = Keep.Round = Caddie.Round = CaddieTalk.Round = Commentary.Round = Coach.Round = Flyover.Round = HoleVote.Round = this;
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto MakeMesh = [&](const TCHAR* Name, UStaticMesh* Mesh, bool bShadow) {
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(bShadow);
		C->SetMobility(EComponentMobility::Movable);
		return C;
	};
	BallMesh = MakeMesh(TEXT("Ball"), Sphere.Object, true);
	BallMesh->SetRelativeScale3D(FVector(0.0427)); // (the engine's sphere is a metre across; a ball 4.27 cm)
	AimMesh = MakeMesh(TEXT("Aim"), Cylinder.Object, false);
	PinMesh = MakeMesh(TEXT("Flagstick"), Cylinder.Object, true);
	FlagMesh = MakeMesh(TEXT("Flag"), Cube.Object, true);
	// a golf tee: a thin peg out of the ground, a cup on top for the ball
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	TeeMesh = MakeMesh(TEXT("TeePeg"), Cylinder.Object, false);
	TeeHeadMesh = MakeMesh(TEXT("TeeHead"), Cone.Object, false);
	// (the aim: where the shot's aimed - this just holds the spot; a yardage stick stands there)
	AimMesh->SetHiddenInGame(true);
	AimStick = MakeMesh(TEXT("AimStick"), Cylinder.Object, true);
	AimStickTop = MakeMesh(TEXT("AimStickTop"), Cylinder.Object, false);
	CupMesh = MakeMesh(TEXT("Cup"), Cylinder.Object, false);
	PuttingCup = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PuttingCup"));
	PuttingCup->SetupAttachment(RootComponent);
	PuttingCup->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PuttingCup->SetCanEverAffectNavigation(false);
	PuttingCup->SetVisibility(false);
	PuttCircle = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PuttCircle"));
	PuttCircle->SetupAttachment(RootComponent);
	PuttCircle->SetStaticMesh(Cube.Object);
	PuttCircle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PuttCircle->SetCastShadow(false);
	PuttCircle->bVisibleInRayTracing = false;
	PuttCircle->SetMobility(EComponentMobility::Movable);
	PuttAimLine = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PuttAimLine"));
	PuttAimLine->SetupAttachment(RootComponent);
	PuttAimLine->SetStaticMesh(Cube.Object);
	PuttAimLine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PuttAimLine->SetCastShadow(false);
	PuttAimLine->bVisibleInRayTracing = false;
	PuttAimLine->SetMobility(EComponentMobility::Movable);
	PuttAimLine->SetVisibility(false);
	SlopeGrid.GridMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SlopeGrid"));
	SlopeGrid.GridMesh->SetupAttachment(RootComponent);
	SlopeGrid.GridMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SlopeGrid.GridMesh->SetCastShadow(false);
	SlopeGrid.GridMesh->bVisibleInRayTracing = false;
	SlopeGrid.HeatMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SlopeHeat"));
	SlopeGrid.HeatMesh->SetupAttachment(RootComponent);
	SlopeGrid.HeatMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SlopeGrid.HeatMesh->SetCastShadow(false);
	SlopeGrid.HeatMesh->bVisibleInRayTracing = false;
	SlopeGrid.GridDots = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SlopeDots"));
	SlopeGrid.GridDots->SetupAttachment(RootComponent);
	SlopeGrid.GridDots->SetStaticMesh(Sphere.Object);
	SlopeGrid.GridDots->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SlopeGrid.GridDots->SetCastShadow(false);
	SlopeGrid.GridDots->bVisibleInRayTracing = false;
	SlopeGrid.GridDots->SetMobility(EComponentMobility::Movable);
	TracerMesh = CreateDefaultSubobject<UOTGShotTracerComponent>(TEXT("Tracer"));
	TracerMesh->SetupAttachment(RootComponent);
	TracerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TracerMesh->SetCastShadow(false);
	TracerMesh->bUseAsyncCooking = true;
	Flag.FlagCloth = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FlagCloth"));
	Flag.FlagCloth->SetupAttachment(RootComponent);
	Flag.FlagCloth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flag.OtherCloth = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("OtherFlags"));
	Flag.OtherCloth->SetupAttachment(RootComponent);
	Flag.OtherCloth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainFx.RainMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Rain"));
	RainFx.RainMesh->SetupAttachment(RootComponent);
	RainFx.RainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainFx.RainMesh->SetCastShadow(false);
}

void AOTGRound::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	Super::AddReferencedObjects(InThis, Collector);
	AOTGRound* R = CastChecked<AOTGRound>(InThis);
	R->Turns.AddReferencedObjects(Collector);
	R->Commentary.AddReferencedObjects(Collector);
	R->Camera.AddReferencedObjects(Collector);
	R->Scene.AddReferencedObjects(Collector);
	R->RainFx.AddReferencedObjects(Collector);
	R->WaterFx.AddReferencedObjects(Collector);
	R->Sounds.AddReferencedObjects(Collector);
	R->Flag.AddReferencedObjects(Collector);
	R->SlopeGrid.AddReferencedObjects(Collector);
	R->RangeMode.AddReferencedObjects(Collector);
	R->Online.AddReferencedObjects(Collector);
	R->CaddieTalk.AddReferencedObjects(Collector);
	R->Coach.AddReferencedObjects(Collector);
}

void FOTGRoundTurns::AddReferencedObjects(FReferenceCollector& Collector) { Collector.AddReferencedObjects(OtherBalls); }
void FOTGRoundCamera::AddReferencedObjects(FReferenceCollector& Collector) { Collector.AddReferencedObject(Cam); }
void FOTGRoundRain::AddReferencedObjects(FReferenceCollector& Collector) { Collector.AddReferencedObject(RainMesh); Collector.AddReferencedObject(RainMat); }
void FOTGRoundWaterFx::AddReferencedObjects(FReferenceCollector& Collector) { Collector.AddReferencedObject(RippleMesh); Collector.AddReferencedObject(RippleMat); Collector.AddReferencedObject(SplashFx); }
void FOTGRoundFlag::AddReferencedObjects(FReferenceCollector& Collector) { Collector.AddReferencedObject(FlagCloth); Collector.AddReferencedObject(OtherCloth); }
void FOTGRoundSlopeGrid::AddReferencedObjects(FReferenceCollector& Collector) { Collector.AddReferencedObject(GridMesh); Collector.AddReferencedObject(GridDots); Collector.AddReferencedObjects(GridMats); Collector.AddReferencedObject(HeatMesh); Collector.AddReferencedObject(HeatMat); for (FHeatPicture& P : HeatPictures) Collector.AddReferencedObject(P.Tex); }
void FOTGRoundRangeMode::AddReferencedObjects(FReferenceCollector& Collector) { Collector.AddReferencedObject(RangeProps); Collector.AddReferencedObject(Knock); Collector.AddReferencedObject(Targets); Collector.AddReferencedObject(RangeDots); Collector.AddReferencedObject(RangeDotMat); }

// ------------------------------------------------------------------ setting up

void AOTGRound::Setup(UOTGCourseData* InData, const FOTGRoundSetup& InSetup)
{
	Data = InData;
	Setup_ = InSetup;
	if (FParse::Param(FCommandLine::Get(), TEXT("autoputt"))) Setup_.bAutoPutt = true;   // (testing: auto-putt whatever the menu has)
	if (FParse::Param(FCommandLine::Get(), TEXT("gimmes"))) { Setup_.bGimmes = true; Setup_.bAutoPutt = false; }   // (testing: gimmes)
	// (the driving range: on your own, a 7 iron to start - or the club you carry nearest it)
	bRange = otg::range::IsRange(Data);
	if (bRange)
	{
		RangePlayer = Setup_.Picked.Num() ? Setup_.Picked[0] : FString();
		Setup_.Picked.Reset();
		Setup_.Format = TEXT("stroke");
		Club = ClubFor(150);
		// (target practice, if the range was opened for it)
		if (UOTGCourseSubsystem* CS = GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>()) RangeMode.Game = CS->RangeGame;
	}
	bMini = Data->Generated == AOTGMiniGolf::CourseId;
	// (practice on the course: one player - the first picked, or you - in a round of every hole, from the first)
	bPractice = Setup_.bPractice && !bRange && !bMini;
	if (bPractice)
	{
		if (Setup_.Picked.Num() > 1) Setup_.Picked.SetNum(1);
		Setup_.Format = TEXT("stroke");
		Setup_.Holes = 18;
		Setup_.bAutoPutt = false;
		Setup_.bGimmes = false;
		// (golf bocce on this course's par 3, if it was opened for that: played as the range's games are)
		if (UOTGCourseSubsystem* CS = GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>(); CS && CS->RangeGame && CS->RangeGame->IsBocce()) RangeMode.Game = CS->RangeGame;
	}
	SlopeGrid.Show = SlopeGrid.Away = TEXT("off");   // (nothing till a putt, or the G key)
	SlopeGrid.Putting.Reset();
	if (bMini)
	{
		// (calm, no slope grid, a short flag)
		Setup_.Weather = TEXT("calm");
		SlopeGrid.Putting = TEXT("off");
		FlagTopCm = 105;
	}
	Data->FillPlayCourse(Course);
	FillBallTrees();
	BuildCollider();
	SetActorLocation(FVector::ZeroVector);
	TeeName = Setup_.Tee.IsEmpty() ? FString(TEXT("White")) : Setup_.Tee;
	PinName = Setup_.Pin.IsEmpty() ? FString(TEXT("Saturday")) : Setup_.Pin;

	// The players and the game (nobody picked: a round on your own; an online game: its players)
	TArray<FOTGGamePlayer> Players;
	const bool bResuming = !bRange && !bMini && !bPractice && Keep.Open(Setup_, Data->Holes.Num());
	const bool bOnline = !bResuming && !bRange && !bMini && !bPractice && Online.Begin(Setup_, Players);
	const TArray<FOTGPlayerProfile> Profiles = bOnline ? TArray<FOTGPlayerProfile>() : FOTGPlayers::Load();
	for (const FString& Id : Setup_.Picked)
		for (const FOTGPlayerProfile& P : Profiles)
			if (P.Id == Id)
			{
				FOTGGamePlayer G;
				G.Id = P.Id; G.Name = P.Name; G.Colour = P.Colour; G.Handicap = P.Handicap; G.bLeftHanded = P.bLeftHanded; G.Tee = P.Tee;
				G.Team = Setup_.Teams.Contains(Id) ? Setup_.Teams[Id] : TEXT("A");
				Players.Add(G);
			}
	if (bResuming && Keep.Players(Players)) {}   // (as they were when it was left)
	else if (!bOnline && (!Players.Num() || !FOTGGame::Problem(Setup_.Format, Setup_.Picked, Setup_.Teams).IsEmpty()))
	{
		if (Players.Num()) UE_LOG(LogOTGRound, Warning, TEXT("%s: playing on your own"), *FOTGGame::Problem(Setup_.Format, Setup_.Picked, Setup_.Teams));
		Players.Reset();
		FOTGGamePlayer You;
		You.Name = TEXT("You");
		You.Colour = FLinearColor(0.85f, 0.85f, 0.85f);
		Players.Add(You);
		Setup_.Format = TEXT("stroke");
	}
	if (bPractice && Setup_.DrillRound && Setup_.DrillShots.Num())
	{
		const auto& Rec = *Setup_.DrillRound;
		const int32 Id = Setup_.DrillShots[0];
		if (Rec.Shots.IsValidIndex(Id) && Rec.Players.IsValidIndex(Rec.Shots[Id].Player))
		{
			const auto& P = Rec.Players[Rec.Shots[Id].Player];
			Players[0].Id = P.Id; Players[0].Name = P.Name; Players[0].bLeftHanded = P.bLeftHanded;
		}
	}
	TArray<FOTGHoleInfo> HoleInfo;
	for (const FOTGHole& H : Data->Holes) HoleInfo.Add(FOTGHoleInfo{ H.Par, H.Index });
	Turns.Game = MakeUnique<FOTGGame>(Players, Setup_.Format, Setup_.bHandicaps, HoleInfo);
	const int32 First = FMath::Clamp(Setup_.StartHole - 1, 0, FMath::Max(0, Data->Holes.Num() - 1));
	LastHole = Setup_.Holes == 9 ? FMath::Min(First + 9, Data->Holes.Num()) : Data->Holes.Num();
	FirstHole = First;
	if (bPractice) { FirstHole = 0; LastHole = Data->Holes.Num(); }   // (practice: any hole)

	// (the level's own markers: every tee and every pin day; the round shows its own)
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(TEXT("OTG_TeeMarker")) || It->ActorHasTag(TEXT("OTG_PinMarker"))) It->SetActorHiddenInGame(true);

	// Materials: the engine's basic shape material, coloured
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto Mat = [&](UStaticMeshComponent* C, const FLinearColor& Color) {
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), Color);
		if (C) C->SetMaterial(0, M);
		return M;
	};
	const bool Detailed=!bMini && !otg::prefs::Cartoon();
	if (Detailed && !bRange && !FParse::Param(FCommandLine::Get(),TEXT("noscenery")))
	{
		const TCHAR* ContactPath=TEXT("/Game/OpenTeeGolf/Game/MPC_Wind");
		if (FPackageName::DoesPackageExist(ContactPath))
			TurfContact=LoadObject<UMaterialParameterCollection>(nullptr,TEXT("/Game/OpenTeeGolf/Game/MPC_Wind.MPC_Wind"));
		if (TurfContact && !TurfContact->GetVectorParameterByName(TEXT("Footprint"))) TurfContact=nullptr;
		if (TurfContact)
			UKismetMaterialLibrary::SetVectorParameterValue(this,TurfContact,TEXT("TornTurf"),FLinearColor(0,0,-1000000));
	}
	auto* Cover=Detailed ? LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenTeeGolf/Game/Runtime/M_GolfBall.M_GolfBall")) : nullptr;
	// (a mod's picture on it: OTGMods.h - on the plain ball of the Simple quality and mini golf too)
	UTexture2D* BallSkin=otg::mods::Picture(TEXT("ball"));
	auto* Shell=Cover;
	if (BallSkin && !Shell) Shell=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenTeeGolf/Game/Runtime/M_GolfBall.M_GolfBall"));
	auto DressBall=[&](UStaticMeshComponent* C,const FLinearColor& Colour)
	{
		if (!Shell) return Mat(C,Colour);
		auto* M=UMaterialInstanceDynamic::Create(Shell,this);
		M->SetVectorParameterValue(TEXT("Color"),Colour);
		if (BallSkin)
		{
			M->SetTextureParameterValue(TEXT("Picture"),BallSkin);
			M->SetScalarParameterValue(TEXT("SkinOn"),1.f);
		}
		C->SetMaterial(0,M);
		C->SetReceivesDecals(false);
		return M;
	};
	BallMat = DressBall(BallMesh, FLinearColor(0.85f, 0.85f, 0.85f));
	if (Detailed && !BallContact)
		if (auto* Shade=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenTeeGolf/Game/Runtime/M_TeeWear.M_TeeWear")))
		{
			BallContact=NewObject<UDecalComponent>(this);
			BallContact->SetupAttachment(RootComponent);
			BallContact->DecalSize=FVector(1.3,5.5,5.5);
			BallContact->SetRelativeRotation(FRotator(-90,0,0));
			BallContact->SetDecalMaterial(Shade);
			BallContact->SetSortOrder(4);
			BallContact->SetFadeScreenSize(.001f);
			BallContact->SetVisibility(false);
			BallContact->RegisterComponent();
		}
	// (the other sides' balls, in their colours)
	UStaticMesh* SphereMesh = BallMesh->GetStaticMesh();
	if (!Turns.Game->Single())
		for (int32 i = 0; i < Turns.Game->Sides.Num(); i++)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(SphereMesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(RootComponent);
			C->RegisterComponent();
			DressBall(C, Turns.Game->Sides[i].Colour);
			C->SetVisibility(false);
			Turns.OtherBalls.Add(C);
		}
	AimMat = Mat(AimMesh, FLinearColor(1.f, 0.78f, 0.15f));
	PinMat = Mat(PinMesh, FLinearColor(0.9f, 0.9f, 0.85f));
	FlagMat = Mat(FlagMesh, FLinearColor(0.85f, 0.05f, 0.04f));
	if (UTexture2D* FlagSkin = otg::mods::Picture(TEXT("flag")))
		if (UMaterialInterface* Cloth = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/Runtime/M_ModFlag.M_ModFlag")))
		{
			FlagMat = UMaterialInstanceDynamic::Create(Cloth, this);
			FlagMat->SetTextureParameterValue(TEXT("Picture"), FlagSkin);
		}
	Mat(TeeMesh, FLinearColor(0.9f, 0.9f, 0.9f));
	Mat(TeeHeadMesh, FLinearColor(0.9f, 0.9f, 0.9f));
	Mat(CupMesh, FLinearColor(0.01f, 0.012f, 0.01f));
	TracerMat = Mat(nullptr, FLinearColor(1.f, 0.72f, 0.2f));
	Mat(AimStick, FLinearColor(0.92f, 0.92f, 0.9f));
	Mat(AimStickTop, FLinearColor(1.f, 0.78f, 0.1f));
	PuttAimLine->SetMaterial(0, Mat(nullptr, FLinearColor(0.15f, 0.85f, 1.f)));   // (cyan: apart from the slope grid's white to red)
	// (the slope grid's colours: flat white, then yellow, orange and red at 4% and over - the web
	// version's colours, with wider bands: OTGRoundSlopeGrid.cpp; and its dots white)
	for (const FLinearColor& C : { FLinearColor(0.95f, 0.95f, 0.92f), FLinearColor(1.f, 0.9f, 0.2f), FLinearColor(1.f, 0.55f, 0.12f), FLinearColor(0.95f, 0.18f, 0.1f) })
		SlopeGrid.GridMats.Add(Mat(nullptr, C));
	SlopeGrid.GridDots->SetMaterial(0, Mat(nullptr, FLinearColor(1.f, 1.f, 1.f)));
	if (UMaterialInterface* Heat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/M_GreenHeat.M_GreenHeat")))
		SlopeGrid.HeatMat = UMaterialInstanceDynamic::Create(Heat, this);
	TracerMesh->SetMaterial(0, TracerMat);
	TracerMesh->RibbonMaterial = TracerMat;

	// The camera
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	Camera.Cam = GetWorld()->SpawnActor<AOTGRoundCamera>();
	Camera.Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
	Camera.Cam->GetCameraComponent()->SetFieldOfView(60);
	if (PC) PC->SetViewTarget(Camera.Cam);

	// The HUD
	if (GEngine && GEngine->GameViewport)
	{
		Hud = SNew(SOTGHud);
		GEngine->GameViewport->AddViewportWidgetContent(Hud.ToSharedRef(), 10);
		{
			TWeakObjectPtr<AOTGRound> Me(this);
			Hud->OnMenuButton = [Me]() { if (Me.IsValid() && !Me->IsHeld()) Me->TogglePause(); };
		}
		// the minimap: the course photo, over the landscape's area
		const FString PhotoPath = FString::Printf(TEXT("/Game/Courses/%s/Build/Textures/T_CoursePhoto.T_CoursePhoto"), *Data->CourseId);
		UTexture2D* Photo = nullptr;
		// (an exported course: the photo its builder loaded from the folder; a pack: the pack's)
		if (!Data->ExportDir.IsEmpty())
			for (TActorIterator<AOTGRuntimeCourse> It(GetWorld()); It; ++It) { Photo = It->Pictures().FindRef(TEXT("Photo")); break; }
		if (!Photo) Photo = LoadObject<UTexture2D>(nullptr, *PhotoPath);
		if (!Photo) UE_LOG(LogOTGRound, Warning, TEXT("No course photo for the minimap (%s)"), *PhotoPath);
		TWeakObjectPtr<AOTGRound> Self(this);
		// (the course screen's, and the second screen's: aimed from either)
		for (const TSharedPtr<SOTGMinimap>& M : Hud->Minimaps())
		{
			M->SetCourse(Photo, Data->HeightX0, Data->HeightZ1, (Data->HeightSamples - 1) * Data->MetresPerSample, [Self](double X, double Z) {
				return Self.IsValid() ? SurfaceDisplay(Self->Course.SurfaceAt(X, Z)) : FString();
			});
			M->OnAim = [Self](double X, double Z) { if (Self.IsValid()) Self->AimAt(X, Z); };
			if (bMini) M->SetVisibility(EVisibility::Collapsed);   // (no photo of the putt-putt)
		}
		if (bMini) Hud->LayoutHud();
		// the test shot panel (T): hit as if the launch monitor had sent it
		Hud->ShotPanel()->PuttMph = [Self]() {
			return Self.IsValid() ? Self->PuttMps(0.4) / 0.44704 : 5.0;
		};
		Hud->WeatherPanel()->OnKey = [Self](const FString& K) { if (Self.IsValid()) Self->SetWeatherKey(K); };
		Hud->WeatherPanel()->OnWind = [Self](double V) { if (Self.IsValid()) Self->SetWindMph(V); };
		Hud->WeatherPanel()->OnFrom = [Self](double V) { if (Self.IsValid()) Self->SetWindFrom(V); };
		Hud->WeatherPanel()->OnCloud = [Self](double V) { if (Self.IsValid()) Self->SetCloud(V); };
		Hud->WeatherPanel()->OnRain = [Self](double V) { if (Self.IsValid()) Self->SetRain(V); };
		Hud->WeatherPanel()->OnFog = [Self](double V) { if (Self.IsValid()) Self->SetFog(V); };
		Hud->WeatherPanel()->OnTemp = [Self](double V) { if (Self.IsValid()) Self->SetTemp(V); };
		Hud->WeatherPanel()->OnHour = [Self](double V) { if (Self.IsValid()) Self->SetSunHour(V); };
		Hud->WeatherPanel()->Current = [Self](FOTGWeatherView& Out) {
			if (!Self.IsValid()) return;
			const FOTGWeather& W = Self->GetWeather();
			Out.Key = W.bLive ? FString(TEXT("live")) : W.Key; Out.Label = W.Label; Out.WindMph = W.WindMph; Out.From = Self->WindFromRelative();
			Out.Cloud = W.Cloud; Out.RainMm = W.RainMm; Out.Fog = W.Fog; Out.TempC = W.TempC; Out.Hour = Self->GetSunHour();
		};
		Hud->ShotPanel()->OnHit = [Self](double Mph, double Vla, double Hla, double Spin, double Axis) {
			if (!Self.IsValid()) return;
			if (UOTGLaunchMonitorSubsystem* LM = Self->GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>()) LM->InjectShot(Mph, Vla, Hla, Spin, Axis);
		};
		// (the driving range, or a game on a course: its panel where the minimap is, and its keys)
		if (bRange || RangeMode.Game)
		{
			RangeMode.RangePanel = SNew(SOTGRangePanel);
			Hud->SetPractice(RangeMode.RangePanel.ToSharedRef(), otg::keys::RangeLine());
		}
		// (the course's name over the hole's)
		else Hud->SetCourseName(bMini ? (AOTGMiniGolf::Layout > 0 ? TEXT("Putt-putt: ") + AOTGMiniGolf::LayoutNames()[AOTGMiniGolf::Layout] : FString(TEXT("Putt-putt"))) : !Data->CourseName.IsEmpty() ? Data->CourseName : Data->CourseId.Replace(TEXT("_"), TEXT(" ")));
	}
	// (testing, -secondscreentest: the second screen on - the hole on the course screen only, the wind,
	// the shot data and the launch monitor on the second only, the minimap and who's winning on both - a
	// test shot, then both screens photographed: the course's by OTG.Shot, the second drawn for itself
	// (SOTGSecondScreen::Shot, never the real screen). Three shots first, and a made-up swing clip, so the
	// second screen's own parts have something (-secondscreenall: every part, at 100%; the round kept in
	// Saved/HistoryTest). Then three parts dragged on the second screen by the mouse, photographed again,
	// one locked and dragged (it mustn't move), the layout read back from the settings, photographed a
	// third time, tidied up with the menu open, photographed, and the game closed. Overlaps are logged
	// each time. Saved/Screenshots: second_main, second_screen, _dragged, _reloaded, _tidy_menu)
	if (Hud && FParse::Param(FCommandLine::Get(), TEXT("secondscreentest")))
	{
		otg::prefs::SetHudScreen(TEXT("hole"), TEXT("both"));
		otg::prefs::SetHudScreen(TEXT("wind"), TEXT("second"));
		otg::prefs::SetHudScreen(TEXT("shots"), TEXT("second"));
		otg::prefs::SetHudScreen(TEXT("lm"), TEXT("second"));
		otg::prefs::SetHudScreen(TEXT("map"), TEXT("both"));
		otg::prefs::SetHudScreen(TEXT("standings"), TEXT("both"));
		if (!FParse::Param(FCommandLine::Get(), TEXT("secondscreenkeep"))) otg::prefs::ResetSecondPlaces();   // (keep: the last run's layout, read back)
		// (-secondscreenall: every part, at 100% so they fit on 1920 x 1080 - the size put back after)
		static int32 SizeWas = otg::prefs::SecondSize();
		if (FParse::Param(FCommandLine::Get(), TEXT("secondscreenall"))) otg::prefs::SetSecondSize(100);
		Hud->ReloadLayout();
		TWeakObjectPtr<AOTGRound> Weak(this);
		TSharedRef<int32> Step = MakeShared<int32>(0);
		TSharedRef<double> At = MakeShared<double>(FPlatformTime::Seconds() + 10);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Step, At](float) {
			AOTGRound* R = Weak.Get();
			if (!R || !R->Hud) return false;
			if (FPlatformTime::Seconds() < *At) return true;
			auto Wait = [At](double S) { *At = FPlatformTime::Seconds() + S; };
			auto Shot = [R](const TCHAR* Name) {
				if (GEngine) GEngine->Exec(R->GetWorld(), *FString::Printf(TEXT("OTG.Shot %s"), Name));
			};
			auto Places = []() {
				FString L;
				for (const SOTGHud::FScreenPart& P : SOTGHud::ScreenParts()) { FVector2D V; if (otg::prefs::SecondPlace(P.Id, V)) L += FString::Printf(TEXT(" %s=%.3f,%.3f"), P.Id, V.X, V.Y); }
				return L.IsEmpty() ? FString(TEXT(" (none saved)")) : L;
			};
			static int32 Shots = 0;
			switch (*Step)
			{
			case 0:
				// (three shots, once the round is ready for each - so the round's own parts have something)
				if (R->Phase == AOTGRound::EPhase::Ready) { R->TestShot(); Shots++; *Step = 1; Wait(2); }
				else if (R->Phase != AOTGRound::EPhase::Flying) { R->Continue(); Wait(1); }
				return true;
			case 1:
				if (R->Phase == AOTGRound::EPhase::Flying) { Wait(1); return true; }
				if (Shots < 3) { *Step = 0; Wait(2); return true; }
				UE_LOG(LogTemp, Display, TEXT("secondscreentest: saved places before:%s"), *Places());
				if (GEngine) GEngine->Exec(R->GetWorld(), TEXT("OTG.LM.TestSwingClip"));
				*Step = 2; Wait(4); return true;
			case 2:
				R->Hud->TestSecondPose(1e6, 3.05);
				Shot(TEXT("second_main"));
				SOTGSecondScreen::Shot(TEXT("second_screen"));
				SOTGSecondScreen::TestOverlaps();
				*Step = 3; Wait(2); return true;
			case 3:
				SOTGSecondScreen::TestDrag(TEXT("shots"), FVector2D(520, -180));
				SOTGSecondScreen::TestDrag(TEXT("lm"), FVector2D(900, -40));
				SOTGSecondScreen::TestDrag(TEXT("map"), FVector2D(-420, 220));
				*Step = 4; Wait(1.5); return true;
			case 4:
				R->Hud->TestSecondPose(1.2, 2.6);
				SOTGSecondScreen::Shot(TEXT("second_screen_dragged"));
				SOTGSecondScreen::TestOverlaps();
				UE_LOG(LogTemp, Display, TEXT("secondscreentest: saved places after dragging:%s"), *Places());
				// (a part locked: the mouse can't take hold of it)
				otg::prefs::SetSecondLocked(TEXT("shots"), true);
				UE_LOG(LogTemp, Display, TEXT("secondscreentest: locked shots, dragged: %s"), SOTGSecondScreen::TestDrag(TEXT("shots"), FVector2D(-300, 100)) ? TEXT("MOVED (wrong)") : TEXT("stayed (right)"));
				// (read back: the parts given again, their places from the settings)
				R->Hud->ReloadLayout();
				*Step = 5; Wait(1.5); return true;
			case 5:
				SOTGSecondScreen::Shot(TEXT("second_screen_reloaded"));
				Shot(TEXT("second_main_after"));
				// (tidied up, the menu open)
				if (const TSharedPtr<SOTGSecondScreen> S = SOTGSecondScreen::Get()) { S->TidyUp(); S->ShowMenu(true); }
				*Step = 6; Wait(1.5); return true;
			case 6:
				R->Hud->TestSecondPose(1e6, 3.05);
				SOTGSecondScreen::Shot(TEXT("second_screen_tidy_menu"));
				SOTGSecondScreen::TestOverlaps();
				if (const TSharedPtr<SOTGSecondScreen> S = SOTGSecondScreen::Get()) S->ShowMenu(false);
				otg::prefs::SetSecondLocked(TEXT("shots"), false);
				// (parts let overlap, snapping on: the shots let go well on top of the map stay on it)
				{
					static bool bApartWas = true, bSnapWas = true;
					bApartWas = otg::prefs::SecondApart(); bSnapWas = otg::prefs::SecondSnap();
					otg::prefs::SetSecondApart(false); otg::prefs::SetSecondSnap(true);
					SOTGSecondScreen::TestDragOnto(TEXT("shots"), TEXT("map"), FVector2D(60, 50));
					R->Hud->TestSecondPose(1e6, 3.05);
					*Step = 7; Wait(3.5);
					FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) {
						UE_LOG(LogTemp, Display, TEXT("secondscreentest: overlap allowed, shots dropped on the map: %s"), SOTGSecondScreen::TestOn(TEXT("shots"), TEXT("map")) ? TEXT("on top of it (right)") : TEXT("moved off it (wrong)"));
						SOTGSecondScreen::Shot(TEXT("second_screen_overlap"));
						return false;
					}), 0.8f);
					// (the settings put back once the picture's taken)
					FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) {
						otg::prefs::SetSecondApart(bApartWas); otg::prefs::SetSecondSnap(bSnapWas);
						return false;
					}), 2.5f);
				}
				return true;
			default:
				otg::prefs::SetSecondSize(SizeWas);
				UE_LOG(LogTemp, Display, TEXT("secondscreentest: done"));
				FPlatformMisc::RequestExit(false, TEXT("secondscreentest"));
				return false;
			}
		}));
	}
	// (testing, -roundmenutest: once the round is ready, the HUD photographed with its keys along the
	// bottom (roundmenu_hud), the flyover's key pressed (roundmenu_flyover) and again to skip it, then the
	// menu's tabs (roundmenu_round, _settings, _lm, _camera - in a small window the launch monitor's runs
	// taller than it: it scrolls) and the keys hidden from the menu (roundmenu_nokeys, put back after);
	// the game closed)
	if (Hud && FParse::Param(FCommandLine::Get(), TEXT("roundmenutest")))
	{
		TWeakObjectPtr<AOTGRound> Weak(this);
		TSharedRef<int32> Step = MakeShared<int32>(0);
		TSharedRef<double> At = MakeShared<double>(FPlatformTime::Seconds() + 12);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Step, At](float) {
			AOTGRound* R = Weak.Get();
			if (!R || !R->Hud) return false;
			if (FPlatformTime::Seconds() < *At) return true;
			auto Wait = [At](double S) { *At = FPlatformTime::Seconds() + S; };
			auto Shot = [R](const TCHAR* Name) { if (GEngine) GEngine->Exec(R->GetWorld(), *FString::Printf(TEXT("OTG.Shot %s"), Name)); };
			static const FString KeysWas = otg::prefs::HudPlace(TEXT("keys"), TEXT("bc"));
			switch ((*Step)++)
			{
			case 0: if (R->IsHeld() || R->Phase != AOTGRound::EPhase::Ready) { (*Step)--; Wait(1); return true; } if (R->Flyover.bOn) R->Flyover.Stop(true); Wait(3); return true;
			case 1: Shot(TEXT("roundmenu_hud")); Wait(1); return true;
			case 2: R->FlyoverKey(); Wait(3); return true;
			case 3: UE_LOG(LogTemp, Display, TEXT("roundmenutest: flyover %s"), R->Flyover.bOn ? TEXT("flying") : TEXT("not flying")); Shot(TEXT("roundmenu_flyover")); Wait(1); return true;
			case 4: R->FlyoverKey(); UE_LOG(LogTemp, Display, TEXT("roundmenutest: after the key again, flyover %s"), R->Flyover.bOn ? TEXT("flying") : TEXT("stopped")); Wait(3); return true;
			case 5: if (!R->bPaused) R->TogglePause(); R->ShowMenu(0); Wait(1.5); return true;
			case 6:
				// Optional side-by-side check in the temporary Classic launch profile.
				if (FParse::Param(FCommandLine::Get(), TEXT("comparepause")) && otg::menu::ClassicLaunch() && !otg::menu::Modern())
				{
					Shot(TEXT("roundmenu_classic")); *Step = 19; Wait(1); return true;
				}
				Shot(TEXT("roundmenu_round")); Wait(1);
				if (FParse::Param(FCommandLine::Get(), TEXT("pausepreview")) && otg::menu::Modern() && !R->bRange && !R->Replay.bWatch)
					*Step = 20;
				return true;
			case 19: otg::menu::bModernForClassicLaunch = true; R->ShowMenu(0); *Step = 6; Wait(1.5); return true;
			case 20: R->SetMenuDialog(EMenuDialog::Change); Wait(1); return true;
			case 21: Shot(TEXT("roundmenu_holes")); if (R->bPractice) *Step = 24; Wait(1); return true;
			case 22: R->SetMenuDialog(EMenuDialog::Finish); Wait(1); return true;
			case 23: Shot(TEXT("roundmenu_finish")); Wait(1); return true;
			case 24: R->SetMenuDialog(EMenuDialog::Exit); Wait(1); return true;
			case 25: Shot(TEXT("roundmenu_exit")); Wait(1); return true;
			case 26: R->MenuKey(); ensure(R->IsPaused() && R->MenuDialog == EMenuDialog::None); *Step = 7; return true;
			case 7: R->ShowMenu(1); Wait(1.5); return true;
			case 8: Shot(TEXT("roundmenu_settings")); Wait(1); return true;
			case 9: R->ShowMenu(2); Wait(1.5); return true;
			case 10: Shot(TEXT("roundmenu_lm")); Wait(1); return true;
			case 11: R->TogglePause(); R->CameraKey(); Wait(1.5); return true;
			case 12: Shot(TEXT("roundmenu_camera")); Wait(1); return true;
			case 13: otg::prefs::SetHudPlace(TEXT("keys"), TEXT("off")); R->Hud->LayoutHud(); R->TogglePause(); Wait(1.5); return true;
			case 14: Shot(TEXT("roundmenu_nokeys")); Wait(1); return true;
			default:
				if (FParse::Param(FCommandLine::Get(), TEXT("comparepause"))) otg::menu::bModernForClassicLaunch = false;
				otg::prefs::SetHudPlace(TEXT("keys"), KeysWas);
				UE_LOG(LogTemp, Display, TEXT("roundmenutest: done"));
				FPlatformMisc::RequestExit(false, TEXT("roundmenutest"));
				return false;
			}
		}));
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("cameratest"))) Camera.StartTest();
	// the driving range's mats, flags and distance boards, and a mark where each of the club's last
	// shots stopped
	// (a game on a course: the same props actor, built with nothing, for the balls' marks)
	if (!bRange && RangeMode.Game) RangeMode.RangeProps = GetWorld()->SpawnActor<AOTGRangeProps>();
	if (bRange)
	{
		RangeMode.RangeProps = GetWorld()->SpawnActor<AOTGRangeProps>();
		if (RangeMode.RangeProps) RangeMode.RangeProps->Build(Data);
		RangeMode.RangeDots = NewObject<UInstancedStaticMeshComponent>(this);
		RangeMode.RangeDots->SetStaticMesh(CupMesh->GetStaticMesh());
		RangeMode.RangeDots->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RangeMode.RangeDots->SetCastShadow(false);
		RangeMode.RangeDots->SetMobility(EComponentMobility::Movable);
		RangeMode.RangeDots->SetupAttachment(RootComponent);
		RangeMode.RangeDots->RegisterComponent();
		RangeMode.RangeDotMat = Mat(RangeMode.RangeDots, FLinearColor(1.f, 0.7f, 0.1f));
	}
	UMaterialInterface* Rain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/M_Rain.M_Rain"));
	if (Rain)
	{
		RainFx.RainMat = UMaterialInstanceDynamic::Create(Rain, this);
		RainFx.RainMesh->SetMaterial(0, RainFx.RainMat);
	}
	else UE_LOG(LogOTGRound, Warning, TEXT("No rain material (unreal/make_assets.ps1 makes it)"));

	// Shots
	if (UOTGLaunchMonitorSubsystem* LM = GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>())
	{
		ShotHandle = LM->OnShotNative.AddUObject(this, &AOTGRound::OnShot);
		ShotUpdateHandle = LM->OnShotUpdateNative.AddUObject(this, &AOTGRound::OnShotUpdate);
		NoticeHandle = LM->OnNoticeNative.AddWeakLambda(this, [this](const FString& Text) { HudView.Toast(Text, 6.f); });
	}

	// Courses built in the background (the Course builder page's queue): told here when one is ready
	if (UOTGHelperSubsystem* HS = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>())
		HS->OnJobDone.AddWeakLambda(this, [this](const FOTGHelperJob& J) {
			if (J.Name.IsEmpty()) return;
			if (J.State == TEXT("done") && J.Kind == TEXT("export")) HudView.Toast(J.Name + TEXT(" is ready: play it from the menu"), 6.f);
			else if (J.State == TEXT("done") && J.bNeedsReview) HudView.Toast(J.Name + TEXT(" is built: its holes need looking over in the editor"), 6.f);
			else if (J.State == TEXT("failed")) HudView.Toast(J.Name + TEXT(": building it didn't work (see Course builder)"), 6.f);
		});

	// A tip for this round from the menu's How to (starting a round from its lesson): shown once, a
	// few seconds in, after the hole's banner
	if (UOTGCourseSubsystem* CS = GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>(); CS && !CS->RoundTip.IsEmpty())
	{
		const FString Tip = CS->RoundTip;
		CS->RoundTip.Empty();
		FTimerHandle TipTimer;
		GetWorldTimerManager().SetTimer(TipTimer, FTimerDelegate::CreateWeakLambda(this, [this, Tip]() { HudView.Toast(Tip, 12.f); }), 4.f, false);
	}

	// (-roundexec="<s>:<console command>|...": commands at those times after the round starts, for
	// checking it without anyone at the game)
	FString Exec;
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("drillphotos")))
	{
		ExecAt.Emplace(3., TEXT("OTG.Shot drill_ready"));
		ExecAt.Emplace(4., TEXT("OTG.Round.TestShot"));
		ExecAt.Emplace(6.2, TEXT("OTG.Shot drill_flight"));
		ExecAt.Emplace(10., TEXT("OTG.Shot drill_landing"));
		ExecAt.Emplace(16., TEXT("quit"));
	}
#endif
	if (FParse::Value(FCommandLine::Get(), TEXT("roundexec="), Exec, false))
	{
		TArray<FString> Items;
		Exec.ParseIntoArray(Items, TEXT("|"));
		for (const FString& I : Items)
		{
			FString At, Command;
			if (I.Split(TEXT(":"), &At, &Command)) ExecAt.Emplace(FCString::Atod(*At), Command.TrimStartAndEnd());
		}
	}
	Online.AfterSetup();
	Scene.ApplyLook();
	SetupWeather();
	UE_LOG(LogOTGRound, Display, TEXT("Round on %s: %d holes, %d trunks and buildings to hit; %s, %d side(s), %s tees, %s pins"), *Data->CourseName, Data->Holes.Num(), int32(Collider.Count()),
		*Turns.Game->F.Name, Turns.Game->Sides.Num(), *TeeName, *PinName);
#if !UE_BUILD_SHIPPING
	// -practice -drilltest: a synthetic recorded drive, no files or profile changes.
	if (bPractice && FParse::Param(FCommandLine::Get(), TEXT("drilltest")))
	{
		auto Rec = MakeShared<FOTGHistoryRound>();
		const auto T = TeeOf(Data->Holes[First], TeeName);
		auto& H = Rec->Holes.AddDefaulted_GetRef();
		H.Number = Data->Holes[First].Number;
		H.Pin = FVector3f(Data->Holes[First].GreenCenter);
		auto& S = Rec->Shots.AddDefaulted_GetRef();
		S.Start = FVector3f(T.x,T.y,T.z);
		S.Heading = HeadingTo(T,H.Pin.X,H.Pin.Z);
		S.Club = TEXT("DR"); S.Lie = uint8(otg::Surface::Tee); S.Penalty = 1;
		S.FromPin = FVector2D::Distance(FVector2D(T.x,T.z),FVector2D(H.Pin.X,H.Pin.Z));
		S.bConditions = true; S.WindMps = 3.; S.WindFrom = 90.;
		Setup_.DrillRound = Rec;
		Setup_.DrillShots = {0};
	}
#endif
	// (watching replays from the menu: known before the hole starts, so the caddie, the commentary and the
	// history stay out of it)
	if (const UOTGCourseSubsystem* CS = GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>()) Replay.bWatch = !CS->PendingReplay.IsEmpty();
	if (bPractice && Setup_.DrillRound && !RangeMode.Game) LoadDrill(0);
	else if (!Keep.RestorePlay())
	{
		StartHole(First);
		if (Keep.bRefused) HoleBannerSub = TEXT("The course has changed since you left the round, so this is a new one");
	}
	if (bRange && !RangeMode.Game && otg::addons::On(TEXT("coach"))) Coach.Start();   // (the swing coach: the player's progress read)
	UpdatePracticeBar();
	// (a shot to watch, from the menu's Saved shots or History: this round plays only replays)
	if (UOTGCourseSubsystem* CS = GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>(); CS && !CS->PendingReplay.IsEmpty())
	{
		const FString Path = CS->PendingReplay;
		CS->PendingReplay.Empty();
		Replay.BeginWatch(Path, CS->PendingReplayRound, CS->PendingReplayShot, CS->bPendingReplayAll);
	}
}

void AOTGRound::EndPlay(const EEndPlayReason::Type Reason)
{
	if (PuttingCup->IsVisible())
		if (AOTGRuntimeCourse* RC = CourseOf(GetWorld())) RC->SetCupOpening(FVector::ZeroVector, 0);
	History.Save();   // (a round left part way: the holes finished kept)
	Keep.Save();      // (and the round itself, to carry on with)
	CaddieTalk.Stop();
	Commentary.Hush();
	Coach.Stop();
	Scene.ReleaseWeatherSound();
	Sounds.Stop();
	if (UGameInstance* GI = GetGameInstance())
		if (UOTGLaunchMonitorSubsystem* LM = GI->GetSubsystem<UOTGLaunchMonitorSubsystem>())
		{
			LM->OnShotNative.Remove(ShotHandle);
			LM->OnShotUpdateNative.Remove(ShotUpdateHandle);
			LM->OnNoticeNative.Remove(NoticeHandle);
			LM->SetTurn(false);
		}
	if (Hud && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
	Hud.Reset();
	Super::EndPlay(Reason);
}

// ------------------------------------------------------------------ the course

const FOTGHole& AOTGRound::Hole() const { return Data->Holes[HoleIndex]; }

otg::V3 AOTGRound::OnGround(double X, double Z) const
{
	const double Y = Course.HeightAt(X, Z);
	return otg::V3{ X, FMath::IsFinite(Y) ? Y : 0.0, Z };
}

otg::V3 AOTGRound::Pin() const
{
	if (const auto* S = DrillShot())
	{
		const auto& P = Setup_.DrillRound->Holes[S->Hole].Pin;
		return OnGround(P.X, P.Z);
	}
	const FOTGHole& H = Hole();
	const FVector* P = H.Pins.Find(PinName);
	if (!P && H.Pins.Num()) P = &H.Pins.CreateConstIterator()->Value;
	const FVector Q = P ? *P : H.GreenCenter;
	return OnGround(Q.X, Q.Z);
}

otg::V3 AOTGRound::TeeOf(const FOTGHole& H, const FString& TeeWanted) const
{
	const FString TeeName_ = TeeWanted.IsEmpty() ? TeeName : TeeWanted;
	const FVector* T = H.Tees.Find(TeeName_);
	if (!T)
	{
		// the closest tee in the standard order
		int32 I = 2;
		for (int32 k = 0; k < UE_ARRAY_COUNT(TeeTypes); k++) if (TeeName_ == TeeTypes[k]) I = k;
		for (int32 D = 1; D < UE_ARRAY_COUNT(TeeTypes) && !T; D++)
			for (int32 J : { I + D, I - D })
				if (!T && J >= 0 && J < UE_ARRAY_COUNT(TeeTypes)) T = H.Tees.Find(TeeTypes[J]);
	}
	if (!T && H.Tees.Num()) T = &H.Tees.CreateConstIterator()->Value;
	const FVector Q = T ? *T : H.GreenCenter;
	return DryTee(H, TeeName_, OnGround(Q.X, Q.Z));
}

// A tee never in the water: a course built from a map can have its tee in a pond or a creek (the map's
// water over where the tee is). Then the nearest spot within 60 m where a tee box 1.5 m round is all dry,
// playable ground - no water drawn over it either - leaning toward the green. Worked out once a hole and
// tee (TeeOf is asked often)
otg::V3 AOTGRound::DryTee(const FOTGHole& H, const FString& Name, const otg::V3& At) const
{
	const FString Key = FString::Printf(TEXT("%d %s"), H.Number, *Name);
	if (const otg::V3* Done = DryTees.Find(Key)) return *Done;
	const AOTGRuntimeCourse* RC = CourseOf(GetWorld());
	auto Dry = [&](double X, double Z) {
		for (int32 k = -1; k < 8; k++)
		{
			const double A = k * UE_DOUBLE_TWO_PI / 8, R = k < 0 ? 0.0 : 1.5;
			const double x = X + FMath::Cos(A) * R, z = Z + FMath::Sin(A) * R;
			if (!Playable(Course.SurfaceAt(x, z))) return false;
			if (RC && RC->OpenWaterAt(World(OnGround(x, z))) > -1e9) return false;
		}
		return true;
	};
	otg::V3 Out = At;
	if (!bMini && !bRange && !Dry(At.x, At.z))
	{
		const FVector G = H.GreenCenter;
		const double GL = FMath::Max(1e-3, FMath::Sqrt((G.X - At.x) * (G.X - At.x) + (G.Z - At.z) * (G.Z - At.z)));
		bool bFound = false;
		for (double R = 2; R <= 60 && !bFound; R += 2)
		{
			double Best = 1e18;
			for (int32 k = 0; k < 36; k++)
			{
				const double A = k * UE_DOUBLE_TWO_PI / 36, X = At.x + FMath::Cos(A) * R, Z = At.z + FMath::Sin(A) * R;
				if (!Dry(X, Z)) continue;
				// (toward the green first: a tee moved back would lengthen the hole over the water)
				const double Toward = ((X - At.x) * (G.X - At.x) + (Z - At.z) * (G.Z - At.z)) / (R * GL);
				const double Score = -Toward;
				if (Score < Best) { Best = Score; Out = OnGround(X, Z); bFound = true; }
			}
		}
		UE_LOG(LogOTGRound, Display, TEXT("Hole %d's %s tee is in the water: %s"), H.Number, *Name,
			bFound ? *FString::Printf(TEXT("moved %.0f m to dry ground"), Dist(At, Out)) : TEXT("no dry ground within 60 m - left where it is"));
	}
	if (RC) DryTees.Add(Key, Out);   // (kept once the course - its water - is there)
	return Out;
}

double AOTGRound::DistToPin() const { return Dist(Ball, Pin()); }
double AOTGRound::PinDist(const otg::V3& B) const { return Dist(B, Pin()); }
int32 AOTGRound::MaxStrokes() const { return bMini ? 6 : Hole().Par + 5; }   // (putt-putt: 6, as on most mini courses)

double AOTGRound::PuttMps(double Extra) const
{
	double D = DistToPin();
	if (!bMini) return otg::PuttLaunchSpeed(D + Extra, Stimp());
	// (the putt-putt: round the turn on the first putt, and enough more to climb a ramp or a volcano)
	const otg::V3 P = Pin();
	const FOTGHole& H = Hole();
	if (H.Aims.IsValidIndex(AimTurn))
	{
		// (by the turns from that one on)
		otg::V3 From = Ball;
		D = 0;
		for (int32 i = AimTurn; i < H.Aims.Num(); i++)
		{
			const otg::V3 A{ H.Aims[i].X, 0, H.Aims[i].Z };
			D += Dist(From, A);
			From = A;
		}
		D += Dist(From, P);
	}
	// (the pace off the face, more than the pace it rolls with: the climb's share grown by as much)
	const double V = otg::PuttLaunchSpeed(D + Extra, Stimp()), Rolling = otg::of::PuttSpeed(D + Extra, Stimp());
	const double Skid = Rolling > 1e-6 ? V / Rolling : 1.0;
	return FMath::Sqrt(V * V + Skid * Skid * 2 * 9.81 * FMath::Max(0.0, P.y - Ball.y) * 1.15);
}
otg::V3 AOTGRound::AimPoint() const { return OnGround(Ball.x + FMath::Sin(Heading) * AimDist, Ball.z + FMath::Cos(Heading) * AimDist); }

FString AOTGRound::Len(double M) const { return otg::units::Distance(M); }
FString AOTGRound::Putt(double M) const { return otg::units::Short(M); }

// ------------------------------------------------------------------ the hole

// The other holes as they stand on the course, seen from this one: each one's flagstick, cup and flag
// (Flag.OtherCloth, blowing its own way downwind) at the round's pin, and every hole's tee markers - a
// pair either side of each tee, in its colour, a little in front of it, square to the hole. Not on the
// putt-putt or the range.
void AOTGRound::PlaceCourseMarks()
{
	static const TCHAR* const ShapeCyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	static const TCHAR* const ShapeSphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto Make = [&](const TCHAR* Shape, const FLinearColor& Colour, bool bShadow) {
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCastShadow(bShadow);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), Colour);
		C->SetMaterial(0, M);
		return C;
	};
	// (the colours the menus give the tees)
	using otg::tees::TeeColour;
	if (!MarkSticks) MarkSticks = Make(ShapeCyl, FLinearColor(0.9f, 0.9f, 0.85f), true);
	if (!MarkCups) MarkCups = Make(ShapeCyl, FLinearColor(0.01f, 0.012f, 0.01f), false);
	MarkSticks->ClearInstances();
	MarkCups->ClearInstances();
	for (auto& T : TeeMarks) if (T.Value) T.Value->ClearInstances();
	Flag.Others.Reset();
	if (!Data || bMini || bRange) return;
	TArray<FTransform> Sticks, Cups;
	TMap<FString, TArray<FTransform>> Tees;
	for (int32 i = 0; i < Data->Holes.Num(); i++)
	{
		const FOTGHole& H = Data->Holes[i];
		const FVector* PP = H.Pins.Find(PinName);
		if (!PP && H.Pins.Num()) PP = &H.Pins.CreateConstIterator()->Value;
		const FVector Q = PP ? *PP : H.GreenCenter;
		const otg::V3 P = OnGround(Q.X, Q.Z);
		const otg::V3 T0 = TeeOf(H, TeeName);
		const double HoleHd = HeadingTo(T0, H.GreenCenter.X, H.GreenCenter.Z);
		if (i != HoleIndex)
		{
			// (as this hole's: StartHole)
			Sticks.Add(FTransform(FQuat::Identity, World(P) + FVector(0, 0, 115), FVector(0.02, 0.02, 2.3)));
			Cups.Add(FTransform(FQuat::Identity, World(P) + FVector(0, 0, 0.3), FVector(0.108, 0.108, 0.002)));
			// (the wind there, as HoleWind has it for that hole)
			double FromDeg = Weather.WindFromMet;
			if (Weather.bRelative) FromDeg = FMath::RadiansToDegrees(HoleHd) + (WindRel.IsValidIndex(i) ? WindRel[i] : 0);
			const FVector Top = World(P) + FVector(0, 0, FlagTopCm);
			Flag.Others.Add(FVector4(Top.X, Top.Y, Top.Z, FromDeg));
		}
		// The tee markers sit 2.5 m either side and half a metre ahead.
		for (const auto& TT : H.Tees)
		{
			const otg::V3 At = OnGround(TT.Value.X, TT.Value.Z);
			// (square to the line of play: to the first aim point that's well out in front - a dogleg's
			// corner - else the green)
			double TX = H.GreenCenter.X, TZ = H.GreenCenter.Z;
			for (const FVector& A : H.Aims)
				if (FMath::Square(A.X - At.x) + FMath::Square(A.Z - At.z) > 40.0 * 40.0) { TX = A.X; TZ = A.Z; break; }
			const double Hd = HeadingTo(At, TX, TZ);
			const double FX = FMath::Sin(Hd), FZ = FMath::Cos(Hd);   // (towards the green, course x / z)
			for (const double Sd : { -2.5, 2.5 })
			{
				const otg::V3 M = OnGround(At.x + FX * 0.5 - FZ * Sd, At.z + FZ * 0.5 + FX * Sd);
				Tees.FindOrAdd(TT.Key).Emplace(FRotator(0,FMath::RadiansToDegrees(Hd)-90.,0),World(M));
			}
		}
	}
	MarkSticks->AddInstances(Sticks, false, true);
	MarkCups->AddInstances(Cups, false, true);
	for (auto& T : Tees)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& C = TeeMarks.FindOrAdd(T.Key);
		if (!C)
		{
			C = Make(ShapeSphere, TeeColour(T.Key), true);
			if (auto* Mesh=FOTGScenery::TeeMarker(CourseOf(GetWorld()),TeeColour(T.Key)))
			{
				C->SetStaticMesh(Mesh);
				C->SetMaterial(0,Mesh->GetMaterial(0));
				C->SetReceivesDecals(false);
			}
		}
		if (C->GetStaticMesh()==BallMesh->GetStaticMesh())
			for (auto& At : T.Value)
			{
				At.AddToTranslation(FVector(0,0,5));
				At.SetScale3D(FVector(.12));
			}
		C->AddInstances(T.Value, false, true);
	}
}

void AOTGRound::PlaceHoleMarks()
{
	const FOTGHole& H = Hole();
	// the flag, and a marker on the tee
	const otg::V3 P = Pin();
	PlaceCup(World(P));
	FlagMesh->SetVisibility(false);   // (the cloth flag instead: UpdateFlag)
	PlaceCourseMarks();   // (and every other hole's, and the tee markers)
	// (the engine's cylinder and cone are a metre across and tall, centred: a peg 6 mm thick showing
	// 3 cm, a cup 1.5 cm across turned wide side up, the ball resting in it TeeLiftCm up)
	const FVector TeeAt = World(TeeOf(H, TeeName));
	TeeMesh->SetWorldLocation(TeeAt + FVector(0, 0, 1.5));
	TeeMesh->SetWorldScale3D(FVector(0.006, 0.006, 0.03));
	TeeHeadMesh->SetWorldLocation(TeeAt + FVector(0, 0, 3.0));
	TeeHeadMesh->SetWorldRotation(FRotator(180, 0, 0));
	TeeHeadMesh->SetWorldScale3D(FVector(0.015, 0.015, 0.012));
	TeeMesh->SetVisibility(!bMini);   // (putt-putt: off a mat on the felt)
	TeeHeadMesh->SetVisibility(!bMini);
}

void AOTGRound::StartHole(int32 Index)
{
	if (!bQuietStart) DrillIndex = -1;
	if (AOTGRuntimeCourse* RC = CourseOf(GetWorld())) RC->SetSandStrike(FVector::ZeroVector, FVector::ZeroVector);
	if (Replay.Share != FOTGRoundReplay::EShare::None) Replay.EndShare(FString());
	Replay.Stop();
	if (Penalty.bOn) { Penalty.bOn = false; if (Hud) Hud->HideChoice(); }
	HoleIndex = Index;
	HolesStarted.Add(Index);
	Flyover.Stop(false);
	bPracticeReset = false;
	if (!bQuietStart) { PracticeSpot.Reset(); bPickingSpot = false; }
	if (Hud) Hud->HideVote();
	const FOTGHole& H = Hole();
	// every side on its tee (a player's own tees, or the round's), the honour first
	Turns.Game->StartHole(Index, [&](const FOTGSide& S) {
		const FString Own = S.Members.Num() == 1 ? Turns.Game->Players[S.Members[0]].Tee : FString();
		return TeeOf(H, Own);
	});
	// (everyone at once online: this computer's player, always)
	Turns.LoadSide(Online.bTogether ? Online.LocalSide : Turns.Game->Next([this](const otg::V3& B) { return PinDist(B); }));
	Online.OnStartHole();
	History.OnHoleStart();
	PendingShot.Reset();
	bHasRes = false;
	Phase = EPhase::Ready;
	ClearTracer();
	HudView.ShowScorecard(false);
	if (Hud) Hud->SetShotData(FString(), FString());
	if (Hud && !Replay.bWatch) Hud->HideReplayBar();
	PlaceHoleMarks();
	const otg::V3 P = Pin();
	bAutoPuttDue = false;
	ShowPuttCircle();
	ResetAim(false);
	PlaceBall(Ball);
	if (!bQuietStart) HoleIntro();
	double LenM = Dist(Ball, P);
	if (bMini && H.Path.Num() > 1)
	{
		LenM = 0;
		for (int32 i = 1; i < H.Path.Num(); i++) LenM += FVector2D::Distance(FVector2D(H.Path[i - 1].X, H.Path[i - 1].Z), FVector2D(H.Path[i].X, H.Path[i].Z));
	}
	if (RangeMode.Game) RangeMode.StartGame();
	else if (bRange)
	{
		HudView.Banner(TEXT("Driving range"), otg::units::Metric() ? TEXT("Targets at 46, 91, 137, 183 and 229 metres (50 to 250 yards)") : TEXT("Targets at 50, 100, 150, 200 and 250 yards"), 3.f);
		RangeMode.UpdateRange();
	}
	else
	{
		HoleBannerTitle = H.Name.IsEmpty() ? FString::Printf(TEXT("Hole %d"), H.Number) : FString::Printf(TEXT("Hole %d  ·  %s"), H.Number, *H.Name);
		HoleBannerSub = FString::Printf(TEXT("Par %d  ·  %s%s"), H.Par, *HoleLen(LenM),
			Turns.Game->Single() ? TEXT("") : Online.bTogether ? TEXT("  ·  everyone plays at once") : *FString::Printf(TEXT("  ·  %s to play"), *Turns.Game->SideLabel(Turns.SideIdx)));
		if (bPractice) HoleBannerSub = FString::Printf(TEXT("Practice  ·  Par %d  ·  %s"), H.Par, *HoleLen(LenM));
		const bool TV = !bPractice && !bMini && otg::prefs::CameraGet(TEXT("Coverage")) == TEXT("full");
		if (TV)
		{
			HoleBannerTitle = FString::Printf(TEXT("%s   /   HOLE %02d"), *Data->CourseName, H.Number);
			HoleBannerSub += FString::Printf(TEXT("   /   HCP %d   /   %s"), H.Index, *WindText());
		}
		if (!bQuietStart) HudView.Banner(HoleBannerTitle, HoleBannerSub, TV ? 6.f : 3.f);
	}
	HudView.UpdateHudInfo();
	if (bPractice) UpdatePracticeBar();
	TellLaunchMonitor(true);
	Commentary.HoleStart(LenM);   // (the hole introduced - before the caddie's thoughts, which wait for it)
	if (!DrillShot()) CaddieTalk.ShotReady();   // wait for the recorded position in a drill
	UE_LOG(LogOTGRound, Display, TEXT("Hole %d, par %d, %s"), H.Number, H.Par, *HoleLen(LenM));
}

FVector AOTGRound::BallWorld() const { return BallMesh ? BallMesh->GetComponentLocation() : FVector::ZeroVector; }

void AOTGRound::Reveal()
{
	if (!bHeld) return;
	bHeld = false;
	// (the top view from its start, and the hole's banner, now that they can be seen)
	if (DrillShot())
	{
		Camera.AddressView(true);
		UpdatePracticeBar();
		return;
	}
	if (Keep.bMidHole) Camera.AddressView(true);
	else if (Phase == EPhase::Ready && !Camera.bFreeView) HoleIntro();
	if (!HoleBannerTitle.IsEmpty()) HudView.Banner(HoleBannerTitle, HoleBannerSub, 3.f);
	UE_LOG(LogOTGRound, Display, TEXT("Round shown"));
}

void AOTGRound::ResetAim(bool bToPin)
{
	// (the range: the aim stays where the player turned it, at the club's carry)
	if (bRange)
	{
		if (RangeMode.Game && RangeMode.TargetIdx >= 0) { SetClub(Club); RangeMode.AimAtTarget(); return; }   // (target practice: at the target)
		AimDist = RangeMode.ClubCarryM();
		SetClub(Club);
		ShowAim();
		return;
	}
	const FOTGHole& H = Hole();
	const otg::V3 P = Pin();
	double TX = P.x, TZ = P.z;
	// From the tee on long holes aim down the fairway (the first aim point)
	if (!bToPin && Strokes == 0 && H.Par >= 4 && H.Aims.Num()) { TX = H.Aims[0].X; TZ = H.Aims[0].Z; }
	// (the putt-putt: at the turn - the board to bank off, the bridge - from the tee, or while the boards
	// stand between the ball and the cup and not between it and the turn)
	AimTurn = -1;
	if (bMini && H.Aims.Num())
	{
		auto Blocked = [this](const otg::V3& From, const otg::V3& To) {
			otg::Hit Hit;
			Collider.SetPin(nullptr);
			return Collider.Cast(otg::V3{ From.x, From.y + 0.02, From.z }, otg::V3{ To.x, To.y + 0.02, To.z }, true, Hit);
		};
		// (from the tee the first; later, the furthest turn the ball can see, if it can't see the cup)
		if (Strokes == 0) AimTurn = 0;
		else if (Blocked(Ball, P))
			for (int32 i = H.Aims.Num() - 1; i >= 0 && AimTurn < 0; i--)
			{
				const otg::V3 A = OnGround(H.Aims[i].X, H.Aims[i].Z);
				if (Dist(Ball, A) > 0.5 && !Blocked(Ball, A)) AimTurn = i;
			}
		if (AimTurn >= 0) { TX = H.Aims[AimTurn].X; TZ = H.Aims[AimTurn].Z; }
	}
	Heading = HeadingTo(Ball, TX, TZ);
	AimDist = FMath::Max(1.0, FMath::Sqrt((TX - Ball.x) * (TX - Ball.x) + (TZ - Ball.z) * (TZ - Ball.z)));
	// (on the green, Settings > Putt auto-aim: turned off the hole for its break, out at the hole's distance)
	if (OnGreen() && !bMini && otg::prefs::PuttAutoAim())
	{
		AimDist = FMath::Max(0.3, Dist(Ball, P));
		double Read;
		if (PuttAutoAim(Read)) Heading = Read;
	}
	bClubPicked = false;
	Caddie.AimOff();   // (the last shot's)
	AutoClub();
	bAimPicked = false;
	CaddieAim();
	ShowAim();
}

void AOTGRound::CaddieAim()
{
	if (Phase != EPhase::Ready || bRange || bMini || Replay.bWatch || DrillShot()) { Caddie.AimOff(); return; }
	if (!Caddie.Aim()) return;
	Heading = Caddie.Aimed.Heading;
	AimDist = Caddie.Aimed.DistM;
}

void AOTGRound::AutoClub()
{
	if (bRange) return SetClub(Club);   // (the range: the club as picked)
	if (bMini) return SetClub(TEXT("PT"));
	FString C = TEXT("PT");
	// (the caddie's pick, from the player's own distances; without it, the club whose typical carry reaches)
	if (const FOTGCaddieAdvice& A = Caddie.Advise(); A.bOn) return SetClub(A.Club);
	if (!OnGreen())
	{
		const double D = DistToPin() * M_TO_YD;
		const TArray<FString> Have = Bag();   // (longest first)
		C = Have[0];
		if (Strokes > 0 || Hole().Par < 4)
			for (const FString& Code : Have) if (const FClub& K = Clubs[ClubIndex(Code)]; K.CarryYd > 0 && K.CarryYd >= D * 0.95) C = Code;
	}
	SetClub(C);
}

void AOTGRound::SetClub(const FString& Code)
{
	Club = Code;
	HudView.UpdateHudInfo();
	TellLaunchMonitor(Phase == EPhase::Ready);
}

void AOTGRound::TellLaunchMonitor(bool bTurn)
{
	if (!Data) return;
	if (UOTGLaunchMonitorSubsystem* LM = GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>())
	{
		LM->SetPlayer(Club, (bRange ? AimDist : DistToPin()) * M_TO_YD, HitterLeftHanded());
		// (one that can't see putts: how to putt, the first time the putter's out; a moment later, or what
		// the last shot did would take its place on the screen)
		static TWeakObjectPtr<AOTGRound> Told;
		if (bTurn && Club == TEXT("PT") && Told != this && !AutoPutting() && LM->Measures(EOTGLMMeasure::Putts) == EOTGLMAbility::No)
		{
			Told = this;
			FTimerHandle Later;
			GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, Name = LM->GetInfo().Called()]() {
				if (Phase == EPhase::Ready && Club == TEXT("PT")) HudView.Toast(FString::Printf(TEXT("Your %s doesn't measure putts: putt with the swing meter (%s)"), *Name, *otg::keys::Names(TEXT("swing"))), 7.f);
				else Told = nullptr;   // (next time, then)
			}), 2.5f, false);
		}
		LM->SetTurn(bTurn && Online.MayHit());   // (online, taking turns: only on this computer's player's)
	}
}

// ------------------------------------------------------------------ every frame

void AOTGRound::Tick(float Dt)
{
	CaddieTalk.Tick(Dt);
	Commentary.Tick(Dt);
	Coach.Tick(Dt);
	TickSwing(Dt);
	SlopeGrid.UpdateSlopeGrid(Dt);
	// (the units changed - Settings, mid-round: the hole box and wind box drawn again in them at once)
	if (HudView.UnitsShown >= 0 && HudView.UnitsShown != (otg::units::Metric() ? 1 : 0)) HudView.UpdateHudInfo();
	// (the slope under the ball as the aim turns, or Sloped lies turned on or off: the line under the lie again)
	if (Phase == EPhase::Ready)
		if (const otg::StanceSlope S = StanceNow(); FMath::Abs(S.uphillDeg - StanceShown.uphillDeg) > 0.5 || FMath::Abs(S.aboveDeg - StanceShown.aboveDeg) > 0.5)
		{
			StanceShown = S;
			HudView.UpdateHudInfo();
		}
	// the aim: a yardage stick standing on the spot - white, its top yellow - sized by how far it is
	// from the camera so it reads the same on screen near or far (true size it'd vanish at 250 m)
	{
		const bool bShow = AimMesh && AimMesh->GetVisibleFlag();
		AimStick->SetVisibility(bShow);
		AimStickTop->SetVisibility(bShow);
		PuttAimLine->SetVisibility(bShow && OnGreen() && PuttAimLine->GetInstanceCount() > 0);
		if (bShow)
		{
			const FVector At = AimMesh->GetComponentLocation() - FVector(0, 0, 3);
			// (putting: a short stick - the camera's close - growing with distance so it still shows)
			const double Far = FVector::Dist(Camera.CamPos, At) * 0.03;
			const double H = OnGreen() ? FMath::Clamp(Far, 30.0, 120.0) : FMath::Max(120.0, Far);   // cm
			const double Wd = H * 0.02;
			AimStick->SetWorldLocation(At + FVector(0, 0, H * 0.4));
			AimStick->SetWorldScale3D(FVector(Wd / 100, Wd / 100, H * 0.8 / 100));
			AimStickTop->SetWorldLocation(At + FVector(0, 0, H * 0.9));
			AimStickTop->SetWorldScale3D(FVector(Wd * 1.15 / 100, Wd * 1.15 / 100, H * 0.2 / 100));
		}
	}
	Super::Tick(Dt);
	if (!Data) return;
	Keep.Tick();
	if (!bHeld) RoundTime += Dt;   // (the test commands' clock: from when the round is shown)
	HudView.UpdatePinTag();
	HudView.UpdateTargetTags();
	HudView.UpdateBallTag();
	HudView.FollowViewForWind();
	for (int32 i = 0; i < ExecAt.Num();)
	{
		if (RoundTime < ExecAt[i].Key) { i++; continue; }
		const FString Command = ExecAt[i].Value;
		ExecAt.RemoveAt(i);
		UE_LOG(LogOTGRound, Display, TEXT("(roundexec) %s"), *Command);
		if (GEngine) GEngine->Exec(GetWorld(), *Command);
	}
	// (lining up a shot among trees: those between the camera and the ball hidden from view, so you can
	// see the ball and where you're aiming - only from view: the ball still meets them; back as the ball's hit)
	if (AOTGRuntimeCourse* SeeRC = CourseOf(GetWorld()))
	{
		if (Phase == EPhase::Ready && !Camera.bFreeView && !Flyover.bOn && !OnGreen() && !bMini && otg::prefs::SeeThrough())
		{
			const FVector Bw = World(Ball);
			const FVector Dir(FMath::Sin(Heading), -FMath::Cos(Heading), 0);
			// (the hole's overview, from high behind the tee: everything in the view's spread from the
			// camera to 20 m past the ball - the trees round and behind the tee that hide the hole)
			// (no further than 3 m past the ball: a tree ahead of it is in the shot's way and stays drawn.
			// To 40 m along the aim, the trees a shot was about to hit were the very ones hidden - a clear
			// view down the line, and the ball knocked down by a tree that wasn't on the screen)
			if (Camera.OverviewLeft > 0) SeeRC->SeeThrough(Camera.CamPos, Bw + Dir * 300, 600, 2800);
			else SeeRC->SeeThrough(Camera.CamPos, Bw + Dir * 300, 400);
		}
		else SeeRC->SeeThrough(FVector::ZeroVector, FVector::ZeroVector, 0);
	}
	// (the tracer fading out once the ball is down: UpdateTracer)
	if (TracerLandedAt >= 0)
	{
		const double F = 1.0 - (RoundTime - TracerLandedAt) / TracerFadeS;
		TracerMesh->SetFade(float(FMath::Max(F, 0.0)), Camera.CamPos);
		if (F <= 0) TracerLandedAt = -1;
	}
	if (bPaused) {} // (everything waits)
	else if (Phase == EPhase::Flying)
	{
		const bool SlowSand = Camera.bBroadcast && !Online.bOn && !Replay.bOn && Undo && Undo->Lie == otg::Surface::Sand && AnimT >= 0 && AnimT < .32;
		AnimT += Replay.Dt(Dt) * (SlowSand ? .42 : 1.);   // (a replay: at the speed picked)
		const std::vector<otg::PathPoint>& Pts = Res.points;
		int32 N = 0;
		while (N < int32(Pts.size()) && Pts[N].t <= AnimT) N++;
		otg::V3 P = Res.rest;
		if (N == 0 && !Pts.empty()) P = otg::V3{ Pts[0].x, Pts[0].y, Pts[0].z };   // (not off yet: where it starts)
		else if (N < int32(Pts.size()) && N > 0)
		{
			const otg::PathPoint& A = Pts[N - 1];
			const otg::PathPoint& B = Pts[N];
			const double F = (AnimT - A.t) / FMath::Max(1e-6, B.t - A.t);
			P = otg::V3{ A.x + (B.x - A.x) * F, A.y + (B.y - A.y) * F, A.z + (B.z - A.z) * F };
		}
		else if (N > 0) P = otg::V3{ Pts.back().x, Pts.back().y, Pts.back().z };
		// (a fast shot corrected in flight: the ball eases from where it was onto the corrected path)
		if (BlendT0 >= 0)
		{
			const double K = 1 - (AnimT - BlendT0) / 0.6;
			if (K > 0) P = otg::V3{ P.x + BlendOffset.x * K, P.y + BlendOffset.y * K, P.z + BlendOffset.z * K };
			else BlendT0 = -1;
		}
		PlaceBall(P);
		if (!Replay.bOn && !bMini && !bRange && RainFx.Dew>.02f)
			FOTGScenery::Roll(CourseOf(GetWorld()),*this,P);
		// (knock-down: the ball going into the structure's blocks knocks them)
		if ((RangeMode.Knock || RangeMode.Targets) && !Replay.bOn) RangeMode.FlyBy(P);   // (and balloons, hoops, boats)
		// (auto-putt or gimmes: the circle green the moment the ball rolls inside it, white again if it rolls
		// out - on the ground only, not a ball flying over it)
		if (PuttCircleOn() && !Replay.bOn && PuttCircle && PuttCircle->IsVisible())
		{
			const bool bIn = Dist(P, Pin()) <= PuttCircleRadiusM() && P.y - OnGround(P.x, P.z).y < 0.1;
			if (bIn != bPuttCircleIn) { bPuttCircleIn = bIn; SetPuttCircleIn(bIn); }
		}
		if (!RangeMode.Targets) WaterFx.Follow(Res, AnimT);   // (the range's boats splash their own pond: FlyBy)
		Sounds.Follow(Res, AnimT);
		UpdateTracer(N, World(P));
		if (Res.hasCarryPoint && AnimT >= Res.carryPoint.t && !bCarryShown)
		{
			bCarryShown = true;
			if (!Replay.bOn && !bLandedMark && !bMini && !bRange)
			{
				bLandedMark=true;
				FOTGScenery::Shot(CourseOf(GetWorld()),*this,true);
			}
			HudView.ShowShotData(false);
		}
		// the camera: behind the ball as it sets off, then following it
		const FVector B = BallMesh->GetComponentLocation();
		const FVector Flat(B.X - Camera.ShotFrom.X, B.Y - Camera.ShotFrom.Y, 0);
		const bool bPutt = Replay.bOn ? Replay.Playing.bPutt : LastShot.VLA < 6 && Undo && Undo->Lie == otg::Surface::Green;
		if (Camera.Broadcast(B, bPutt)) bFlightLookDue = false;
		else if (bMini)
		{
			// (the putt-putt: up behind the ball, looking down the hole, following it round)
			const FVector Pw = World(Pin());
			const FVector Dh = FVector(Pw.X - Camera.ShotFrom.X, Pw.Y - Camera.ShotFrom.Y, 0).GetSafeNormal();
			Camera.CamGoal = B - Dh * 330 + FVector(0, 0, 300);
			Camera.CamSpeed = 2.f;
			Camera.CamLook = Camera.CamLookNow = Camera.EaseLook(B);
		}
		else if (bPutt)
		{
			if (Flat.Size() > 300)
			{
				const FVector U = Flat.GetSafeNormal();
				Camera.CamGoal = B - U * 450 + FVector(0, 0, FMath::Max(B.Z, Camera.ShotFrom.Z) - B.Z + 160);
				Camera.CamSpeed = 3.f;
			}
			Camera.CamLook = Camera.CamLookNow = Camera.EaseLook(B);
		}
		else
		{
			// A full shot: the camera stays where it was, turned to watch the ball climb; just after the ball's
			// top (OTG.Camera.ChaseAfterApex - or once it's landed, or is getting far off) it goes after it - 14 m
			// behind it along its path, 4.5 m over it (or over where it was hit from) and 4 m to the side it
			// curves to (OTG.Camera.ChaseSide), so the tracer runs off to the side of the picture, not straight
			// at the lens over the ball - and on its way down it moves to where the pin shows with the ball,
			// where it lands and where it stops (SolveFrame), looking between the two. When it sets off, how far
			// back, how high, which side and how fast: the player's (otg::prefs::CameraChoices)
			const FString CamStart = otg::prefs::CameraGet(TEXT("Start")), CamDistance = otg::prefs::CameraGet(TEXT("Distance")),
				CamHeight = otg::prefs::CameraGet(TEXT("Height")), CamSide = otg::prefs::CameraGet(TEXT("Side")), CamPace = otg::prefs::CameraGet(TEXT("Speed"));
			const bool bShowPin = otg::prefs::CameraPin();
			const double BackWant = CamDistance == TEXT("close") ? 900.0 : CamDistance == TEXT("far") ? 2200.0 : CamDistance == TEXT("veryfar") ? 3200.0 : 1400.0;
			const double UpWant = CamHeight == TEXT("low") ? 250.0 : CamHeight == TEXT("high") ? 800.0 : CamHeight == TEXT("veryhigh") ? 1400.0 : 450.0;
			const float PaceFrom = CamPace == TEXT("gentle") ? 1.f : CamPace == TEXT("quick") ? 2.6f : 1.6f;
			const float PaceTo = CamPace == TEXT("gentle") ? 1.8f : CamPace == TEXT("quick") ? 6.f : 3.f;
			const float PaceUp = CamPace == TEXT("gentle") ? 0.5f : CamPace == TEXT("quick") ? 2.f : 0.8f;
			Camera.FlightTopZ = FMath::Max(Camera.FlightTopZ, B.Z);
			if (Camera.ApexAt < 0 && B.Z < Camera.FlightTopZ - 30) Camera.ApexAt = AnimT;
			const bool bLanded = Res.hasCarryPoint && AnimT >= Res.carryPoint.t;
			const FVector Land = Res.hasCarryPoint ? World(otg::V3{ Res.carryPoint.x, Res.carryPoint.y, Res.carryPoint.z }) : World(Res.rest);
			// (how far past the apex: 0 at the top, 1 at the landing - and on the ground)
			const double Top = Camera.FlightTopZ, Down = FMath::Max(1.0, Top - Land.Z);
			const double Descent = bLanded ? 1.0 : B.Z < Top - 50 ? FMath::Clamp((Top - B.Z) / Down, 0.0, 1.0) : 0.0;
			// (the way it's going along its path, level, eased - so the camera swings round a curving shot)
			if (N > 0)
			{
				const FVector Prev = World(otg::V3{ Pts[N - 1].x, Pts[N - 1].y, Pts[N - 1].z });
				const FVector V(B.X - Prev.X, B.Y - Prev.Y, 0);
				if (V.SizeSquared() > 1.0)
				{
					const FVector Vd = V.GetSafeNormal();
					Camera.ChaseDir = Camera.ChaseDir.IsNearlyZero() ? Vd : (Camera.ChaseDir + (Vd - Camera.ChaseDir) * (1.0 - FMath::Exp(-Dt * 2.0))).GetSafeNormal();
				}
			}
			if (Camera.ChaseDir.IsNearlyZero() && Flat.Size() > 1) Camera.ChaseDir = Flat.GetSafeNormal();
			const bool bPastTop = Camera.ApexAt >= 0 && AnimT - Camera.ApexAt >= CVarChaseAfterApex.GetValueOnGameThread();
			const bool bGo = CamStart == TEXT("stay") ? false : CamStart == TEXT("down") ? Descent > 0.4 || bLanded
				: CamStart == TEXT("top") ? bPastTop || Descent > 0.2 || bLanded || FVector::Dist(Camera.CamPos, B) > 18000.0
				: bLanded || (N > 0 && AnimT >= FMath::Max(0.05, FCString::Atod(*CamStart)));   // ("hit": 0; or the seconds)
			if (Camera.bChasing && CamStart == TEXT("stay")) Camera.bChasing = false;   // (changed mid-flight: it stops there)
			if (!Camera.bChasing && bGo)
			{
				Camera.bChasing = true;
				Camera.CamSpeed = PaceFrom;   // (catching up: a swoop over a second or two)
			}
			if (!Camera.bChasing) Camera.CamGoal = Camera.CamPos;   // (staying put, watching it go)
			else if (!Camera.ChaseDir.IsNearlyZero())
			{
				// (the side: the way the whole flight curves - where it lands against the line it set off on - the
				// right for a straight one. Chosen once a shot: worked out each frame from the ball's heading, a
				// nearly straight shot flipped it from side to side, the camera swinging 8 m back and forth)
				if (Camera.ChaseSideSign == 0)
				{
					const FVector P0 = World(otg::V3{ Pts[0].x, Pts[0].y, Pts[0].z });
					const otg::PathPoint& Early = Pts[FMath::Min(int32(Pts.size()) - 1, 10)];
					const FVector Off = FVector(World(otg::V3{ Early.x, Early.y, Early.z }) - P0) * FVector(1, 1, 0);
					const FVector End = FVector(Land - P0) * FVector(1, 1, 0);
					const double Curve = Off.IsNearlyZero() || End.IsNearlyZero() ? 0.0
						: FVector::DotProduct(End.GetSafeNormal(), FVector::CrossProduct(FVector::UpVector, Off.GetSafeNormal()));
					Camera.ChaseSideSign = Curve < -0.01 ? -1 : 1;
				}
				const double SideWant = (CamSide == TEXT("behind") ? 0 : CamSide == TEXT("left") ? -1 : CamSide == TEXT("right") ? 1 : Camera.ChaseSideSign) * CVarChaseSide.GetValueOnGameThread();
				Camera.ChaseSide += (SideWant - Camera.ChaseSide) * (1.0 - FMath::Exp(-Dt * 1.5));
				// (after it from the start: the gap opens as the ball goes, the camera never backing up first)
				double Back = BackWant, Up = UpWant;
				if (Camera.ApexAt < 0 && !bLanded && Flat.Size() + 350 < BackWant)
				{
					Back = Flat.Size() + 350;
					Up = FMath::Lerp(135.0, UpWant, Back / BackWant);
				}
				Up += FMath::Max(B.Z, Camera.ShotFrom.Z) - B.Z;
				FVector Dir = Camera.ChaseDir;
				if (bShowPin && !bRange && !RangeMode.Knock)
				{
					// (on its way down, round to where the pin shows with it. Where it's landing is known already)
					const FVector Stop = World(Res.rest), Ask(BackWant, UpWant, SideWant);
					int32 C = 0;
					while (Res.hasCarryPoint && C < int32(Pts.size()) && Pts[C].t <= Res.carryPoint.t) C++;
					const FVector Before = C > 1 ? World(otg::V3{ Pts[FMath::Max(0, C - 8)].x, Pts[FMath::Max(0, C - 8)].y, Pts[FMath::Max(0, C - 8)].z }) : Camera.ShotFrom;
					FVector LandDir = FVector(Land.X - Before.X, Land.Y - Before.Y, 0).GetSafeNormal();
					if (LandDir.IsNearlyZero()) LandDir = Camera.ChaseDir;
					if (!Camera.bFrameSolved || !Camera.FrameLand.Equals(Land, 1.0) || !Camera.FrameRest.Equals(Stop, 1.0) || !Camera.FrameAsk.Equals(Ask, 0.1))
					{
						Camera.SolveFrame(Land, Stop, LandDir, BackWant, UpWant, SideWant);
						Camera.FrameLand = Land; Camera.FrameRest = Stop; Camera.FrameAsk = Ask;
						Camera.bFrameSolved = true;
						if (Camera.FrameK < 0.01) { Camera.FrameTurnNow = Camera.FrameTurn; Camera.FrameBackNow = Camera.FrameBack; Camera.FrameHeightNow = Camera.FrameHeight; }
					}
					// (a long way round: begun sooner and turned quicker, to be there by the landing)
					const bool bFarRound = FMath::Abs(Camera.FrameTurn) > FMath::DegreesToRadians(50.0);
					const double E = 1.0 - FMath::Exp(-Dt * (bFarRound ? 3.5 : 2.5));
					Camera.FrameTurnNow += (Camera.FrameTurn - Camera.FrameTurnNow) * E;
					Camera.FrameBackNow += (Camera.FrameBack - Camera.FrameBackNow) * E;
					Camera.FrameHeightNow += (Camera.FrameHeight - Camera.FrameHeightNow) * E;
					Camera.FrameK += (FMath::SmoothStep(0.0, bFarRound ? 0.15 : 0.35, Descent) - Camera.FrameK) * E;
					// (round the ball, not across it; wherever the ball bounces or spins back to, it ends up the way worked out)
					const double Yaw = FMath::Atan2(Camera.ChaseDir.Y, Camera.ChaseDir.X);
					const double Turned = Yaw + Camera.FrameK * (FMath::FindDeltaAngleRadians(Yaw, FMath::Atan2(LandDir.Y, LandDir.X)) + Camera.FrameTurnNow);
					Dir = FVector(FMath::Cos(Turned), FMath::Sin(Turned), 0);
					Back = FMath::Lerp(Back, Camera.FrameBackNow, Camera.FrameK);
					Up = FMath::Lerp(Up, Camera.FrameHeightNow, Camera.FrameK);
				}
				else Camera.FrameK = 0;
				const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir);
				Camera.CamGoal = B - Dir * Back + Right * Camera.ChaseSide + FVector(0, 0, Up);
				// (closing in, then keeping up - and in time for the landing, however gently it set off)
				const float PaceMax = FMath::Lerp(PaceTo, FMath::Max(PaceTo, 3.f), float(Camera.FrameK));
				Camera.CamSpeed = FMath::Min(PaceMax, Camera.CamSpeed + float(Dt) * (Camera.FrameK > 0.3 ? FMath::Max(PaceUp, 1.2f) : PaceUp));
				// (knock-down: in front of the structure, off to the side, not chasing the ball into it)
				if (RangeMode.Knock && RangeMode.Knock->Num()) Camera.CamGoal = RangeMode.Knock->ViewFrom;
			}
			// (the turn toward the pin eased in over about a second: the camera itself stays locked on the ball)
			const double Want = (bShowPin ? 0.5 : 0.0) * FMath::SmoothStep(0.0, 1.0, FMath::Min(1.0, Descent * 2.5));
			Camera.PinLean += (Want - Camera.PinLean) * (1.0 - FMath::Exp(-Dt * 3.0));
			// (where it looks: worked out once the camera has moved this frame - after UpdateCamera, below.
			// From where it was a frame ago, the turn toward the pin came out a little different each frame
			// as the camera swooped after the ball, and the ball shook in the picture)
			FlightLookBall = B;
			bFlightLookDue = true;
		}
		// (online: another computer's shot - where it finished comes from there)
		if (N >= int32(Pts.size()))
		{
			// (a replay: back to what was going on; else where it finished counts)
			if (Replay.bOn) Replay.Finished();
			else if (!Online.HoldFinish()) FinishShot();
		}
	}
	else if (Phase == EPhase::Resting)
	{
		PhaseTimer -= Dt;
		if (PhaseTimer <= 0) { if (bAutoPuttDue) AutoPutt(); else if (bRange || RangeMode.Game) RangeMode.NewBall(); else if (!Turns.RoundAfterShot()) NextShot(); }
	}
	else if (Phase == EPhase::Between)
	{
		PhaseTimer -= Dt;
		// (everyone at once online: holed out, waiting for the others - then the hole's done)
		if (Online.bWaiting)
		{
			if (Online.AllDone())
			{
				Online.bWaiting = false;
				EveryoneIn(TEXT("Everyone's in"), FString::Printf(TEXT("Hole %d"), Hole().Number));
			}
		}
		else if (PhaseTimer <= 0 && bPracticeReset) {
			bPracticeReset = false;
			if (DrillShot() && DrillTries >= 5) LoadDrill(DrillIndex + 1);
			else PracticeAgain();
		}   // (practice: holed - another go)
		else if (PhaseTimer <= 0) Turns.BeginTurn(Turns.NextSide, false);
	}
	else if (Phase == EPhase::Holed)
	{
		PhaseTimer -= Dt;
		if (bScorecardAuto && PhaseTimer <= 0)
		{
			bScorecardAuto = false;
			// (the player chose to go straight on: no card - the last hole's still shows, the round's done)
			if (otg::prefs::SkipScorecard()) NextHole();
			else
			{
				PhaseTimer = 10.0; // (then the next hole, or Enter sooner)
				HudView.ShowScorecard(true);
			}
		}
		else if (!bScorecardAuto && PhaseTimer <= 0) NextHole();
	}
	Replay.Tick(Dt);   // (watching a saved shot: it starts once the course is shown)
	if (Camera.OverviewLeft > 0 && !bHeld)
	{
		Camera.OverviewLeft -= Dt;
		if (Camera.OverviewLeft <= 0 && Phase == EPhase::Ready) Camera.AddressView(false);
	}
	// (a look setting changed: again)
	{
		if (Scene.LookStampNow() != Scene.LookStamp) { Scene.ApplyLook(); Scene.ApplyWeatherToScene(); }
	}
	// (the hole's flyover places the camera itself while it flies - standing at its start behind the
	// loading screen; the free view moves it itself: FreeFly)
	const bool bFlyover = Flyover.bOn && Flyover.Tick(bHeld || bPaused ? 0.f : Dt);
	if (!Camera.bFreeView && !bFlyover) Camera.UpdateCamera(Dt);
	HoleVote.Tick(Dt);
	if (bFlightLookDue && !Camera.bFreeView)
	{
		// (a full shot in flight: the look, from where the camera is now - see the flight above)
		bFlightLookDue = false;
		const FVector B = FlightLookBall;
		FVector Look = B;
		if (Camera.PinLean > 1e-3)
		{
			const FVector Eye = Camera.CamPos;
			const FRotator ToBall = (B - Eye).Rotation(), ToPin = (World(Pin()) + FVector(0, 0, 100) - Eye).Rotation();
			const double Across = FRotator::NormalizeAxis(ToPin.Yaw - ToBall.Yaw), UpDown = ToPin.Pitch - ToBall.Pitch;
			// (half way between them; less where they're too far apart for that, so the ball never leaves the
			// picture - and not at all with the pin behind the camera, eased in as it comes round)
			const double A = Camera.PinLean * (1.0 - FMath::SmoothStep(90.0, 150.0, FMath::Abs(Across)));
			const double MaxUp = FMath::RadiansToDegrees(Camera.HalfViewV()) - 4.0;
			const FRotator To(ToBall.Pitch + FMath::Clamp(UpDown * A, -MaxUp, MaxUp), ToBall.Yaw + FMath::Clamp(Across * A, -21.0, 21.0), 0);
			Look = Eye + To.Vector() * FVector::Dist(Eye, B);
		}
		// (a chip or pitch - from within 100 yards of the pin: the camera tilts up after the ball no further
		// than keeps the foot of the pin in the picture, a little above its bottom edge - never just sky)
		const FVector PinW = World(Pin());
		if (FVector::Dist2D(Camera.ShotFrom, PinW) < 100.0 / M_TO_YD * 100.0)
		{
			const FVector Eye = Camera.CamPos, D = Look - Eye, Tp = PinW - Eye;
			const double H = FVector(D.X, D.Y, 0).Size(), Hp = FVector(Tp.X, Tp.Y, 0).Size();
			const double HalfV = Camera.HalfViewV();
			const double Yaw = FMath::Acos(FMath::Clamp(FVector::DotProduct(FVector(D.X, D.Y, 0).GetSafeNormal(), FVector(Tp.X, Tp.Y, 0).GetSafeNormal()), -1.0, 1.0));
			if (H > 1 && Hp > 1 && Yaw < FMath::DegreesToRadians(35.0))
			{
				const double MaxPitch = FMath::Atan2(Tp.Z, Hp) + HalfV - FMath::DegreesToRadians(3.0);
				if (FMath::Atan2(D.Z, H) > MaxPitch)
					Look = Eye + FVector(D.X, D.Y, H * FMath::Tan(MaxPitch)).GetSafeNormal() * D.Size();
			}
		}
		Look = Camera.EaseLook(Look);
		Camera.CamLook = Look;
		Camera.CamLookNow = Look;
		if (Camera.Cam) Camera.Cam->SetActorRotation((Camera.CamLookNow - Camera.CamPos).Rotation());
	}
	Camera.UpdateShift(Dt);
	LineUpTick();
	// (testing, OTG.Camera.Log 1: each frame of a flight, where the ball sits in the picture - degrees
	// right of and above its middle - and where the camera is: a shake shows as a zigzag)
	if (CVarCameraLog.GetValueOnGameThread() && Phase == EPhase::Flying && BallMesh && !Camera.bFreeView)
	{
		const FVector B = BallMesh->GetComponentLocation();
		const FRotator View = (Camera.CamLookNow - Camera.CamPos).Rotation();
		const FVector L = View.UnrotateVector(B - Camera.CamPos);
		// (and where the ball and the pin are in the picture: -1 to 1 across and up it, both in view inside that)
		const FVector Lp = View.UnrotateVector(World(Pin()) + FVector(0, 0, 100) - Camera.CamPos);
		const double Tx = FMath::Tan(FMath::DegreesToRadians(30.0)), Ty = FMath::Tan(Camera.HalfViewV());
		auto In = [&](const FVector& V) { return V.X > 0 ? FVector2D(V.Y / V.X / Tx, V.Z / V.X / Ty) : FVector2D(9, 9); };
		const FVector2D Bi = In(L), Pi2 = In(Lp);
		const bool bDown = Res.hasCarryPoint && AnimT >= Res.carryPoint.t;
		UE_LOG(LogOTGRound, Display, TEXT("CamView t=%.2f %s ball %.2f %.2f pin %.2f %.2f frame %.2f dist %.0f"), AnimT, bDown ? TEXT("down") : TEXT("air"), Bi.X, Bi.Y, Pi2.X, Pi2.Y, Camera.FrameK, L.Size() / 100);
		UE_LOG(LogOTGRound, Display, TEXT("CamLog t=%.3f dt=%.4f ball %.3f %.3f deg cam %.0f %.0f %.0f side %.0f chasing %d"), AnimT, Dt,
			FMath::RadiansToDegrees(FMath::Atan2(L.Y, L.X)), FMath::RadiansToDegrees(FMath::Atan2(L.Z, L.X)), Camera.CamPos.X, Camera.CamPos.Y, Camera.CamPos.Z, Camera.ChaseSide, Camera.bChasing ? 1 : 0);
	}
	Flag.UpdateFlag(Dt);
	if (RangeMode.RangeProps)
	{
		double Mps, FromDeg;
		HoleWind(Mps, FromDeg);
		const double F = FMath::DegreesToRadians(FromDeg);
		RangeMode.RangeProps->SetWind(Mps > 0.05 ? FVector(-FMath::Sin(F), FMath::Cos(F), 0) : FVector(1, 0, 0), Mps / 0.44704 / 16.0);
	}
	HudView.UpdateMap();
	if (!DrillShot() && !Online.FollowsWeather()) Changing.UpdateChanging(Dt);   // (online: the host's weather, as it changes)
	Online.Tick(Dt);
	RainFx.UpdateRain(Dt);
	RainFx.UpdateWet(Dt);
	Scene.UpdateStorm(Dt);
	Sounds.Tick(Dt);
	// the ball a little bigger the further off it is while it flies, so it can be followed against the
	// sky; on the ground, its true size (blown up four times at 30 m it looked like a beach ball by the pin)
	const float CamDist = FVector::Dist(Camera.CamPos, BallMesh->GetComponentLocation());
	const float K = Phase == EPhase::Flying ? FMath::Clamp(CamDist / 2500.f, 1.f, 6.f) : 1.f;
	BallMesh->SetWorldScale3D(FVector(0.0427 * K));
	BallMesh->SetWorldLocation(BallWorld(BallShown)); // (sitting on the ground at its new size)
	if (TurfContact)
	{
		const FVector P=World(BallShown);
		const bool OnTee=TeeMesh && TeeMesh->IsVisible() && FVector::DistSquared2D(P,TeeMesh->GetComponentLocation())<9.;
		const bool Touching=BallMesh->IsVisible() && !OnTee && (Phase!=EPhase::Flying ||
			(Res.hasCarryPoint && AnimT>=Res.carryPoint.t && BallShown.y-Course.HeightAt(BallShown.x,BallShown.z)<.045));
		UKismetMaterialLibrary::SetVectorParameterValue(this,TurfContact,TEXT("Footprint"),
			Touching ? FLinearColor(P.X,P.Y,P.Z) : FLinearColor(0,0,-1000000));
	}
	if (BallContact)
	{
		const FVector Foot=World(BallShown);
		const double Lift=BallMesh->GetComponentLocation().Z-Foot.Z;
		const bool Grounded=BallMesh->IsVisible() && Phase!=EPhase::Flying && Lift>1.9 && !bMini;
		BallContact->SetVisibility(Grounded);
		if (Grounded)
		{
			BallContact->SetWorldLocation(Foot);
			const FLinearColor Shade(1.f,Lift>3. ? .48f:.87f,0.f);
			if (BallContact->DecalColor!=Shade) BallContact->SetDecalColor(Shade);
		}
	}
	// the launch monitor
	if (Hud)
		if (UOTGLaunchMonitorSubsystem* LM = GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>())
		{
			const FOTGLaunchMonitorStatus S = LM->GetStatus();
			FString T = S.Device.IsEmpty() ? FString(TEXT("Launch monitor")) : S.Device;
			T += TEXT(": ") + S.Text;
			if (S.Battery >= 0) T += FString::Printf(TEXT("  ·  %d%%"), S.Battery);
			Hud->SetStatus(T, S.bReady);
			Hud->SetLaunchMonitor(S.Device.IsEmpty() ? FString(TEXT("Launch monitor")) : S.Device, S.Text, S.bConnected, S.bReady, S.Battery);
		}
}

// ------------------------------------------------------------------ the pause menu

void AOTGRound::TogglePause()
{
	// (the round's menu: OTGRoundMenu.cpp - play waits while it's open)
	bPaused = !bPaused;
	MenuDialog = EMenuDialog::None;
	MenuScroll.Reset();
	if (Hud)
	{
		if (bPaused) ShowMenu();
		else Hud->HidePause();
	}
	TellLaunchMonitor(!bPaused && Phase == EPhase::Ready);
}

void AOTGRound::QuitToMenu()
{
	TellLaunchMonitor(false);
	Keep.OnQuit();
	// (online: the round finished, back to the game's lobby; left before the end, out of the game)
	if (Online.bOn)
		if (UOTGNetSubsystem* N = UOTGNetSubsystem::Get(this))
		{
			if (Phase == EPhase::Done) N->RoundOver();
			else N->Leave(TEXT("You left the round"));
		}
	UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"));
}

// The ball's trees, and the bushes the course drew (each a dome of thick leaves on the ground, no trunk:
// otg::Tree::bush)
void AOTGRound::FillBallTrees()
{
	if (!Data) return;
	Data->FillTrees(Trees);
	if (const AOTGRuntimeCourse* RC = CourseOf(GetWorld()))
	{
		RC->FitBallTrees(Trees);   // (as the trees are drawn, not as the export measured the web version's)
		TArray<FOTGBallThing> Bushes, Rocks;
		RC->BallBushesAndRocks(Bushes, Rocks);
		for (const FOTGBallThing& B : Bushes)
		{
			const double G = Course.GroundAt(B.X, B.Z);
			if (std::isnan(G) || B.R <= 0 || B.H <= 0) continue;
			otg::Tree T;
			T.x = B.X; T.z = B.Z;
			T.trunkTop = G - 1; T.trunkR = 0;
			T.cy = G; T.rh = B.R; T.rv = B.H;
			T.kind = "bush";
			T.bush = true;
			Trees.all.push_back(T);
		}
		Trees.Build();
		UE_LOG(LogOTGRound, Display, TEXT("The ball's trees: %d, and %d bushes"), int32(Trees.all.size()) - Bushes.Num(), Bushes.Num());
	}
}

// What the ball can hit: the ground (with the bridges' decks), the trees' trunks, the rocks, the
// buildings and cars, and the bridges' rails
void AOTGRound::BuildCollider()
{
	if (!Data) return;
	std::vector<otg::Solid> Solids;
	// (the rocks as the course drew them)
	if (const AOTGRuntimeCourse* RC = CourseOf(GetWorld()))
	{
		TArray<FOTGBallThing> Bushes, Rocks;
		RC->BallBushesAndRocks(Bushes, Rocks);
		for (const FOTGBallThing& R : Rocks)
		{
			otg::Solid O;
			O.round = true;
			O.kind = "rock";
			O.x = R.X; O.z = R.Z; O.r = R.R; O.h = R.H;
			Solids.push_back(O);
		}
	}
	for (const FOTGSolid& S : Data->Solids)
	{
		if (Data->SolidGone(S)) continue;
		otg::Solid O;
		O.h = S.Height;
		O.kind = TCHAR_TO_UTF8(*S.Kind);
		for (const FVector2D& Q : S.Footprint) O.pts.emplace_back(Q.X, Q.Y);
		Solids.push_back(O);
	}
	for (const FOTGBridge& B : Data->Bridges.Bridges)
	{
		TArray<FOTGBridge::FRail> Rails;
		B.Rails(Rails);
		for (const FOTGBridge::FRail& R : Rails)
		{
			// (the collider stands a solid half a metre into the ground under it - here the deck)
			otg::Solid O;
			O.h = R.Top - R.Bottom + 0.5;
			O.kind = "rail";
			for (const FVector2D& Q : R.Pts) O.pts.emplace_back(Q.X, Q.Y);
			Solids.push_back(O);
		}
	}
	// the buildings, fences and rails the player put up (OTGStructures.h)
	{
		TArray<FOTGPlacedSolid> Mine;
		Data->Structures.Solids(Mine, [this](double X, double Z) { return Data->GroundAt(X, Z); });
		for (const FOTGPlacedSolid& S : Mine)
		{
			otg::Solid O;
			O.h = S.H + 0.5;   // (the collider stands it from half a metre under the lowest ground beneath it)
			O.kind = S.bBuilding ? "building" : "rail";
			for (const FVector2D& Q : S.Pts) O.pts.emplace_back(Q.X, Q.Y);
			Solids.push_back(O);
		}
	}
	// the walls at the water's edge (PlanWaterWalls), a piece a metre or so long each: from their face
	// half a metre out in the water to 10 cm short of the turf behind, from under the water to a few cm
	// under the turf's top - a ball rolling across the turf goes over and in, one coming from the water
	// or flying in low hits the wall and bounces off
	if (Data->Bridges.Walls != TEXT("none"))
		for (const UOTGCourseData::FWaterWall& W : Data->WaterWalls)
			for (int32 k = 0; k + 1 < W.Pts.Num(); k += 3)
			{
				const int32 e = FMath::Min(k + 3, W.Pts.Num() - 1);
				const FVector2D Quad[4] = { W.Pts[k] - W.In[k] * 0.5, W.Pts[e] - W.In[e] * 0.5, W.Pts[e] - W.In[e] * 0.1, W.Pts[k] - W.In[k] * 0.1 };
				double Low = 1e300;
				for (const FVector2D& Q : Quad) Low = FMath::Min(Low, Course.GroundAt(Q.X, Q.Y));
				const double Top = FMath::Min(W.Top[k], W.Top[e]) - 0.08;
				if (Low > 1e299 || Top <= Low) continue;
				otg::Solid O;
				O.h = Top - Low + 0.5;   // (the collider stands it from half a metre under the lowest ground beneath it)
				O.kind = "rail";
				for (const FVector2D& Q : Quad) O.pts.emplace_back(Q.X, Q.Y);
				Solids.push_back(O);
			}
	// (knock-down: the structure's blocks as they stand now)
	if (RangeMode.Knock) RangeMode.Knock->Solids(Solids);
	Collider.Build(Course, Trees.all, Solids);
}

void AOTGRound::RefreshBridges()
{
	if (!Data) return;
	Data->FillPlayCourse(Course);   // (the decks, and the ground: walls at the water's edge reshape it)
	BuildCollider();
	UE_LOG(LogOTGRound, Display, TEXT("The ball's bridges: %d (%d things to hit)"), Data->Bridges.Bridges.Num(), int32(Collider.Count()));
	for (const FOTGBridge& B : Data->Bridges.Bridges)
	{
		// (what the ball finds halfway across: the deck, a path - not the water under it)
		const double X = (B.AX + B.BX) / 2, Z = (B.AZ + B.BZ) / 2;
		UE_LOG(LogOTGRound, Display, TEXT("  bridge middle %.1f %.1f: ball's ground %.2f m (the land %.2f), %s"), X, Z, Course.HeightAt(X, Z), Course.GroundAt(X, Z), UTF8_TO_TCHAR(otg::SurfaceName(Course.SurfaceAt(X, Z))));
	}
}
