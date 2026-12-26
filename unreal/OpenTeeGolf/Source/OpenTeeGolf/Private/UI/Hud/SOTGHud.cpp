// See SOTGHud.h.

#include "UI/Hud/SOTGHud.h"

#include "Engine/Texture2D.h"   // (SOTGMinimap.h's pictures: whole here, built on its own)
#include "Widgets/Images/SImage.h"

#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "UI/Menus/SOTGLaunchMonitorPanel.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "Minimap/SOTGMinimap.h"
#include "UI/Hud/SOTGPanels.h"
#include "UI/Designer/SOTGCourseDesigner.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "RenderCore.h"
#include "RHI.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SCheckBox.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "App/OTGPrefs.h"
#include "App/OTGQuality.h"
#include "App/OTGKeys.h"
#include "UI/Hud/SOTGSecondScreen.h"
#include "UI/Hud/SOTGSecondPanels.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Widgets/Layout/SUniformGridPanel.h"

using namespace otg::ui;

// (the hole box's labelled rows - LIE, CLUB, CADDIE - one width, so their values line up and the club
// picked and the caddie's don't read as one thing said twice)
static TSharedRef<SWidget> RowLabel(const TCHAR* What)
{
	return SNew(SBox).WidthOverride(64).VAlign(VAlign_Center)[Text(What, 12, Soft, "Bold")];
}

// The swing meter's bar (SOTGHud::SetSwingMeter): the strike line near the left, full power near the
// right, the overswing beyond it; the power needed a gold tick, the power set a white one
class SOTGSwingMeter : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGSwingMeter) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) {}
	float Marker = 0, Power = -1, Target = -1;
	int32 Stage = 1;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(560, 30); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		const FVector2D Size = G.GetLocalSize();
		auto X = [&](float V) { return (FMath::Clamp(V, -0.15f, 1.1f) + 0.15f) / 1.25f * float(Size.X); };
		auto Box = [&](float From, float To, float Top, float Bottom, const FLinearColor& C, int32 L) {
			FSlateDrawElement::MakeBox(Out, Layer + L, G.ToPaintGeometry(FVector2D(FMath::Max(1.f, To - From), (Bottom - Top) * Size.Y), FSlateLayoutTransform(FVector2D(From, Top * Size.Y))), White, ESlateDrawEffect::None, C);
		};
		Box(0, Size.X, 0.2f, 0.8f, FLinearColor(1, 1, 1, 0.12f), 0);
		Box(X(1.f), X(1.1f), 0.2f, 0.8f, FLinearColor(0.9f, 0.25f, 0.2f, 0.55f), 1);        // (the overswing)
		Box(X(-0.1f), X(0.1f), 0.2f, 0.8f, FLinearColor(0.35f, 0.8f, 0.4f, 0.25f), 1);      // (near the line)
		Box(X(0.f) - 2, X(0.f) + 2, 0.f, 1.f, FLinearColor(0.35f, 0.9f, 0.45f, 1.f), 3);    // (the strike line)
		if (Stage == 1) Box(X(0.f), X(Marker), 0.3f, 0.7f, FLinearColor(1, 1, 1, 0.55f), 2);
		else if (Power >= 0) Box(X(0.f), X(Power), 0.3f, 0.7f, FLinearColor(1, 1, 1, 0.3f), 2);
		if (Target >= 0) Box(X(Target) - 2, X(Target) + 2, 0.f, 1.f, FLinearColor(1.f, 0.8f, 0.25f, 1.f), 3);
		if (Power >= 0) Box(X(Power) - 1.5f, X(Power) + 1.5f, 0.1f, 0.9f, FLinearColor::White, 4);
		Box(X(Marker) - 3, X(Marker) + 3, 0.f, 1.f, FLinearColor::White, 5);
		return Layer + 5;
	}
};

void SOTGHud::Construct(const FArguments&)
{
	KeysNow = FText::FromString(otg::keys::HudLine());
	PadNow = FText::FromString(otg::keys::PadLine(otg::keys::EPlace::Course));
	// the parts the player places (LayoutHud): the hole, the lie, the club...
	HoleBox = Box(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[SAssignNew(CourseText, STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Gold).Visibility(EVisibility::Collapsed)]
				+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Info1, STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[SAssignNew(Info2, STextBlock).Font(Font(15)).ColorAndOpacity(Soft)]
				// (the lie: what the ball sits on, in its colour)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SAssignNew(LieRow, SBox).Visibility(EVisibility::Collapsed)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RowLabel(TEXT("LIE"))]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
							[
								SNew(SBox).WidthOverride(14).HeightOverride(14)[SAssignNew(LieDot, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(LieText, STextBlock).Font(Font(17, "Bold")).ColorAndOpacity(Ink)]
						]
						// (what the lie does to the shot about to be hit: SetLie's Effect)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[SAssignNew(LieFx, STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(380).Visibility(EVisibility::Collapsed)]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(SHorizontalBox).Visibility_Lambda([this]() { return ClubText.IsValid() && ClubText->GetText().IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RowLabel(TEXT("CLUB"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(ClubText, STextBlock).Font(Font(16, "Bold")).ColorAndOpacity(Gold)]
				]
				// (the caddie: its club for the shot, and why - SetCaddie; here only while its part is on the
				// course screen - "caddie" in ScreenParts)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(SBox).Visibility_Lambda([this]() { return bCaddieMain ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
					[
					SAssignNew(CaddieBox, SVerticalBox).Visibility(EVisibility::Collapsed)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RowLabel(TEXT("CADDIE"))]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Caddie1, STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink)]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(64, 1, 0, 0)[SAssignNew(Caddie2, STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(320)]
					]
				]
				// (the caddie spoken to: the question heard, and its answer - SetCaddieTalk)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(SBox).Visibility_Lambda([this]() { return bCaddieMain ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
					[
					SAssignNew(TalkBox, SVerticalBox).Visibility(EVisibility::Collapsed)
					+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Talk1, STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(380)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[SAssignNew(Talk2, STextBlock).Font(Font(13)).ColorAndOpacity(Ink).WrapTextAt(380)]
					]
				]
				// (its answer gone: a line that shows it again, and hides it - ShowTalk)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[
					SNew(SBox).Visibility_Lambda([this]() { return bCaddieMain && !bTalkLive && !RecallSaid.IsEmpty() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::Transparent).Padding(FMargin(0, 2))
						.Cursor(EMouseCursor::Hand)
						.ToolTipText(FText::FromString(TEXT("What the caddie last said about this shot")))
						.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E) {
							if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
							bRecallOpen = !bRecallOpen;
							ShowTalk(bRecallOpen ? RecallHeard : FString(), bRecallOpen ? RecallSaid : FString());
							return FReply::Handled();
						})
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RowLabel(TEXT("CADDIE"))]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Gold)
								.Text_Lambda([this]() { return FText::FromString(bRecallOpen ? TEXT("Hide what it said") : TEXT("Show what it said")); })
							]
						]
					]
				]
				// (players together: who's playing, whoever is up ringed - SetPlayers)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[SAssignNew(PlayerList, SVerticalBox).Visibility(EVisibility::Collapsed)]);
	// ...the wind and the weather, who's winning (players together), the minimap
	SAssignNew(WindBox, SOTGWind);
	SAssignNew(StandBox, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel).Padding(FMargin(14, 8)).Visibility(EVisibility::Collapsed)
	[
		SAssignNew(StandList, SVerticalBox)
	];
	SAssignNew(MapBox, SBox).WidthOverride(250).HeightOverride(360)[SAssignNew(Map, SOTGMinimap)];
	// the second screen's own copies of the parts (SOTGSecondScreen; a widget shows in one window only):
	// the wind and the minimap set alongside the course screen's (Winds, Minimaps), who's winning and
	// the players filled alongside, the hole's words read from the course screen's own
	SAssignNew(Wind2, SOTGWind);
	SAssignNew(Map2, SOTGMinimap);
	SAssignNew(StandBox2, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Solid).Padding(FMargin(14, 8)).Visibility(EVisibility::Collapsed)
	[
		SAssignNew(StandList2, SVerticalBox)
	];
	SAssignNew(Tiles2, SBox);
	Panels2 = MakeShared<FOTGSecondPanels>();
	{
		auto Same = [](const TSharedPtr<STextBlock>& T, int32 Size, const FLinearColor& C, const char* Weight = "Regular") {
			return SNew(STextBlock).Font(Font(Size, Weight)).ColorAndOpacity(C).WrapTextAt(420)
				.Text_Lambda([T]() { return T->GetText(); })
				.Visibility_Lambda([T]() { return T->GetVisibility() == EVisibility::Collapsed || T->GetText().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; });
		};
		auto Shown = [](const TSharedPtr<SWidget>& W) { return TAttribute<EVisibility>::CreateLambda([W]() { return W->GetVisibility() == EVisibility::Collapsed ? EVisibility::Collapsed : EVisibility::HitTestInvisible; }); };
		const TSharedPtr<SBorder> Dot = LieDot;
		Hole2 = Box(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[Same(CourseText, 13, Gold, "Bold")]
			+ SVerticalBox::Slot().AutoHeight()[Same(Info1, 22, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[Same(Info2, 15, Soft)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SVerticalBox).Visibility(Shown(LieRow))
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RowLabel(TEXT("LIE"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
					[
						SNew(SBox).WidthOverride(14).HeightOverride(14)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor_Lambda([Dot]() { return Dot->GetBorderBackgroundColor(); })]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Same(LieText, 17, Ink, "Bold")]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Same(LieFx, 12, Soft)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox).Visibility_Lambda([C = ClubText]() { return C->GetText().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RowLabel(TEXT("CLUB"))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Same(ClubText, 16, Gold, "Bold")]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[SAssignNew(PlayerList2, SVerticalBox).Visibility(EVisibility::Collapsed)],
			FMargin(14, 8), Solid);
		// (the caddie's own part: its club and why, and what it was asked and said - a dash until it speaks)
		const TSharedPtr<SVerticalBox> CBox = CaddieBox, TBox = TalkBox;
		Caddie2Box = Box(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("CADDIE"), 12, Soft, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
			[
				SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).Text(FText::FromString(TEXT("–")))
				.Visibility_Lambda([CBox, TBox]() { return CBox->GetVisibility() == EVisibility::Collapsed && TBox->GetVisibility() == EVisibility::Collapsed ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
			[
				SNew(SVerticalBox).Visibility(Shown(CaddieBox))
				+ SVerticalBox::Slot().AutoHeight()[Same(Caddie1, 16, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[Same(Caddie2, 13, Soft)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SVerticalBox).Visibility(Shown(TalkBox))
				+ SVerticalBox::Slot().AutoHeight()[Same(Talk1, 13, Soft)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Same(Talk2, 14, Ink)]
			],
			FMargin(14, 8), Solid);
	}
	// (the launch monitor: its name, a dot - green ready, amber connected, grey not - how it is, its battery)
	Lm2 = Box(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("LAUNCH MONITOR"), 12, Soft, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
		[
			SNew(STextBlock).Font(Font(19, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this]() { return FText::FromString(LmDevice.IsEmpty() ? FString(TEXT("None chosen")) : LmDevice); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
			[
				SNew(SBox).WidthOverride(12).HeightOverride(12)
				[
					SNew(SImage).Image_Lambda([this]() {
						static const FSlateRoundedBoxBrush Ready(FLinearColor(0.3f, 0.9f, 0.35f), 6.f), Linked(FLinearColor(0.95f, 0.7f, 0.2f), 6.f), Off(FLinearColor(0.45f, 0.48f, 0.45f), 6.f);
						return bLmReady ? &Ready : bLmConnected ? &Linked : &Off;
					})
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(15)).WrapTextAt(420)
				.ColorAndOpacity_Lambda([this]() { return FSlateColor(bLmReady ? Green : Soft); })
				.Text_Lambda([this]() { return FText::FromString(LmText.IsEmpty() ? FString(TEXT("Not connected")) : LmText); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft)
			.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("Battery %d%%"), LmBattery)); })
			.Visibility_Lambda([this]() { return LmBattery >= 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		],
		FMargin(16, 10), Solid);
	// (the shot data's tiles put on the right: a column under what's there, never behind it - a second
	// column beside the first when they run out of room above the keys)
	SAssignNew(SideSlot, SBox).Visibility(EVisibility::Collapsed);
	for (int32 i = 0; i < 6; i++) SAssignNew(StackTiles[i], SBox).Visibility(EVisibility::Collapsed);
	// the frame rate and timings (P), at the top in the middle
	SAssignNew(PerfBox, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel).Padding(FMargin(12, 5)).Visibility(EVisibility::Collapsed)
	[
		SAssignNew(PerfText, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Mono", 12)).ColorAndOpacity(Ink)
	];
	// (a replay playing: a red-dotted REPLAY tag, also at the top in the middle)
	SAssignNew(ReplayTag, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.02f, 0.8f)).Padding(FMargin(14, 6)).Visibility(EVisibility::Collapsed)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
			[
				SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SImage).Image_Lambda([]() { static const FSlateRoundedBoxBrush B(FLinearColor(0.9f, 0.12f, 0.1f), 6.f); return &B; })]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("REPLAY"), 18, Ink, "Bold")]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)[SAssignNew(ReplayInfo, STextBlock).Font(Font(13)).ColorAndOpacity(Soft)]
	];
	SAssignNew(PracticeBarBox, SBox).Visibility(EVisibility::Collapsed);
	// the round's menu: a button at the top right (three bars and the word), the same as Esc
	{
		auto Bar = []() { return SNew(SBox).WidthOverride(16).HeightOverride(2)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink)]; };
		MenuButton = SNew(SButton)
			.ButtonStyle(&ButtonStyle(false))
			.ContentPadding(FMargin(12, 7))
			.ToolTipText(FText::FromString(TEXT("The round's menu: the hole, settings, the launch monitor (Esc)")))
			.OnClicked_Lambda([this]() { if (OnMenuButton) OnMenuButton(); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)[Bar()]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)[Bar()]
					+ SVerticalBox::Slot().AutoHeight()[Bar()]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("Menu"), 15, Ink, "Bold")]
			];
	}
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
		SAssignNew(PlayLayer, SOverlay)
		// the places the parts go (LayoutHud): a stack in each corner and the top and bottom middle - the
		// bottom ones above the keys
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24)[SAssignNew(Stacks[0], SVerticalBox)]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 24, 0, 0)[SAssignNew(Stacks[1], SVerticalBox)]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill).Padding(24, 24, 24, 40)[SAssignNew(Stacks[2], SVerticalBox)]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(24, 24, 24, 64)[SAssignNew(Stacks[3], SVerticalBox)]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24, 24, 24, 64)[SAssignNew(Stacks[4], SVerticalBox)]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(24, 24, 24, 64)[SAssignNew(Stacks[5], SVerticalBox)]
		// the yardage over each target of the range's games (placed each frame: SetTargetTags)
		+ SOverlay::Slot()[SAssignNew(TargetTagLayer, SOverlay).Visibility(EVisibility::HitTestInvisible)]
		// the pin's yardage and height, over the flag (placed each frame: SetPinTag)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		[
			SAssignNew(PinTag, SBox).Visibility(EVisibility::Collapsed)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.03f, 0.06f, 0.04f, 0.78f)).Padding(FMargin(10, 4))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(PinYards, STextBlock).Font(Font(18, "Bold")).ColorAndOpacity(Ink)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(PinElev, STextBlock).Font(Font(13, "Bold")).Justification(ETextJustify::Center).ColorAndOpacity(Soft)]
				]
			]
		]
		// where the ball is, in long grass that hides it (placed each frame: SetBallTag)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		[
			SAssignNew(BallTag, SBox).Visibility(EVisibility::Collapsed)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.03f, 0.06f, 0.04f, 0.78f)).Padding(FMargin(8, 2))
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("Ball"))).Font(Font(13, "Bold")).ColorAndOpacity(FLinearColor::White)
					]
				]
				// (the line down to it, and a white dot over it)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SBox).WidthOverride(2).HeightOverride(22)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.85f))]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SBox).WidthOverride(6).HeightOverride(6)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::White)]
				]
			]
		]
		// or a ring round it, its own size on the screen (the player's choice: OTGPrefs.h BallMarker) -
		// white, edged dark so it shows on pale grass and dark alike
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		[
			SAssignNew(BallRing, SBox).Visibility(EVisibility::Collapsed)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image_Lambda([]() { static const FSlateRoundedBoxBrush B(FLinearColor::Transparent, FLinearColor(0, 0, 0, 0.55f), 4.f); return &B; })]
				+ SOverlay::Slot().Padding(1)[SNew(SImage).Image_Lambda([]() { static const FSlateRoundedBoxBrush B(FLinearColor::Transparent, FLinearColor(1, 1, 1, 0.95f), 2.f); return &B; })]
			]
		]
		// the shot data's tiles down the left side (elsewhere: at the end of their place's stack - BuildTiles)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(24, 200, 24, 64).Expose(TilePlace)
		[
			SAssignNew(TileSlot, SBox).Visibility(EVisibility::Collapsed)
		]
		// which of them show, and where (D)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SAssignNew(ShotSettingsSlot, SBox).Visibility(EVisibility::Collapsed)
		]
		// the weather panel (L)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SAssignNew(WxPanel, SOTGWeatherPanel).Visibility(EVisibility::Collapsed)
		]
		// the course designer (R: the grass, the trees and rocks), on the left so the course shows beside it
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(24, 60, 24, 24)
		[
			SAssignNew(DesignPanel, SOTGCourseDesigner).Visibility(EVisibility::Collapsed)
		]
		// the test shot panel (T)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(24, 60, 24, 24)
		[
			SAssignNew(Shots, SOTGShotPanel).Visibility(EVisibility::Collapsed)
		]
		// the shot data
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24, 24, 24, 48)
		[
			SAssignNew(ShotBox, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel).Padding(FMargin(18, 8)).Visibility(EVisibility::Collapsed)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(Shot1, STextBlock).Font(Font(17, "Bold")).ColorAndOpacity(Ink)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 0)[SAssignNew(Shot2, STextBlock).Font(Font(15)).ColorAndOpacity(Gold)]
			]
		]
		// the keys and the launch monitor, one row along the bottom: the keys wrap onto a second line
		// rather than run under the launch monitor's status when the window is narrower
		+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Bottom).Padding(24)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Bottom).Padding(0, 0, 16, 0)
			[
				SAssignNew(Keys, STextBlock).Font(Font(12)).ColorAndOpacity(FLinearColor(1, 1, 1, 0.7f)).ShadowOffset(FVector2D(1, 1)).AutoWrapText(true)
				.Text_Lambda([this]() { return otg::keys::PadInUse() ? PadNow : KeysNow; })   // (the player's keys, or their gamepad's buttons: OTGKeys.h)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
			[
				SAssignNew(StatusBox, SBox)[Box(SAssignNew(Status, STextBlock).Font(Font(13)).ColorAndOpacity(Soft), FMargin(10, 5))]
			]
		]
		// banners and toasts
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 140, 0, 0)
		[
			SAssignNew(BannerBox, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel).Padding(FMargin(36, 14)).Visibility(EVisibility::Collapsed)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(BannerTitle, STextBlock).Font(Font(34, "Bold")).ColorAndOpacity(Ink)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[SAssignNew(BannerSmall, STextBlock).Font(Font(16)).ColorAndOpacity(Soft).Justification(ETextJustify::Center)]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 260, 0, 0) // (above the ball, which sits low in the view)
		[
			SAssignNew(ToastBox, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel).Padding(FMargin(16, 7)).Visibility(EVisibility::Collapsed)
			[
				SAssignNew(ToastText, STextBlock).Font(Font(16)).ColorAndOpacity(Ink).WrapTextAt(900).Justification(ETextJustify::Center)
			]
		]
		// the swing meter (X: a swing without a launch monitor)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 320, 0, 0)
		[
			SAssignNew(SwingBox, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel).Padding(FMargin(16, 12)).Visibility(EVisibility::Collapsed)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(560).HeightOverride(30)[SAssignNew(SwingMeter, SOTGSwingMeter)]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 0)[SAssignNew(SwingHint, STextBlock).Font(Font(13)).ColorAndOpacity(Soft)]
			]
		]
		// the scorecard
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SAssignNew(CardSlot, SBox).Visibility(EVisibility::Collapsed)
		]
		// a choice to make (out of bounds, the water): over the bottom of the picture
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 150)
		[
			SAssignNew(ChoiceSlot, SBox).Visibility(EVisibility::Collapsed)
		]
		// a replay's bar, once it's played: watch again, slower, save it
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 150)
		[
			SAssignNew(ReplaySlot, SBox).Visibility(EVisibility::Collapsed)
		]
		// the replays list (H): this round's shots and the course's saved ones
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 60, 0, 60)
		[
			SAssignNew(ListSlot, SBox).Visibility(EVisibility::Collapsed)
		]
		// a question for everyone online (go to another hole?), under the banners
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 108, 0, 0)
		[
			SAssignNew(VoteSlot, SBox).Visibility(EVisibility::Collapsed)
		]
		]
		// the round's menu
		+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
		[
			SAssignNew(PauseSlot, SBox).Visibility(EVisibility::Collapsed)
		]
	];
	LoadShotSettings();
	LayoutHud();
}

// ------------------------------------------------------------------ the course, the lie, the pin

void SOTGHud::SetCourseName(const FString& Name)
{
	CourseText->SetText(FText::FromString(Name.ToUpper()));
	CourseText->SetVisibility(Name.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SOTGHud::SetLie(const FString& Lie, const FLinearColor& Colour, const FString& Effect)
{
	LieRow->SetVisibility(Lie.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	LieText->SetText(FText::FromString(Lie));
	LieDot->SetBorderBackgroundColor(Colour);
	LieFx->SetText(FText::FromString(Effect));
	LieFx->SetVisibility(Effect.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SOTGHud::SetCaddie(const FString& Line1, const FString& Line2)
{
	CaddieBox->SetVisibility(Line1.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	Caddie1->SetText(FText::FromString(Line1));
	Caddie2->SetText(FText::FromString(Line2));
	Caddie2->SetVisibility(Line2.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SOTGHud::SetCaddieTalk(const FString& Heard, const FString& Said)
{
	// (an answer kept to be shown again once it's gone: the question with it, not a note on the voice)
	if (!Said.IsEmpty() && Said != TEXT("..."))
	{
		FString Q = Heard, First, Rest;
		if (Heard.Split(TEXT("\n"), &First, &Rest)) Q = First;
		RecallHeard = Q.StartsWith(TEXT("You: ")) ? Q : FString();
		RecallSaid = Said;
	}
	bTalkLive = !Heard.IsEmpty() || !Said.IsEmpty();
	bRecallOpen = false;
	ShowTalk(Heard, Said);
}

void SOTGHud::ClearCaddieRecall()
{
	RecallHeard.Reset();
	RecallSaid.Reset();
	if (bRecallOpen && !bTalkLive) ShowTalk(FString(), FString());
	bRecallOpen = false;
}

void SOTGHud::ShowTalk(const FString& Heard, const FString& Said)
{
	TalkBox->SetVisibility(Heard.IsEmpty() && Said.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	Talk1->SetText(FText::FromString(Heard));
	Talk1->SetVisibility(Heard.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	Talk2->SetText(FText::FromString(Said));
	Talk2->SetVisibility(Said.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SOTGHud::SetPinTag(bool bShow, const FVector2D& Screen, const FString& Yards, const FString& Elevation, const FLinearColor& ElevColour)
{
	PinTag->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (!bShow) return;
	PinYards->SetText(FText::FromString(Yards));
	PinElev->SetText(FText::FromString(Elevation));
	PinElev->SetColorAndOpacity(ElevColour);
	PinElev->SetVisibility(Elevation.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	// (centred over the point, its bottom just above it - or beside it, clear of the flag, and never off the screen's edge)
	const FVector2D Sz = PinTag->GetDesiredSize();
	const FString Place = otg::prefs::PinTagPlace();
	constexpr double Beside = 70, Edge = 8;
	FVector2D At(Screen.X - Sz.X / 2, Screen.Y - Sz.Y - 6);
	if (Place == TEXT("left")) At = FVector2D(Screen.X - Beside - Sz.X, Screen.Y - Sz.Y / 2);
	else if (Place == TEXT("right")) At = FVector2D(Screen.X + Beside, Screen.Y - Sz.Y / 2);
	if (Place != TEXT("above")) At.X = FMath::Clamp(At.X, Edge, FMath::Max(Edge, GetCachedGeometry().GetLocalSize().X - Sz.X - Edge));
	PinTag->SetRenderTransform(FSlateRenderTransform(FVector2f(At)));
}

void SOTGHud::SetTargetTags(const TArray<FTargetTag>& Tags)
{
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	while (TargetTags.Num() < Tags.Num())
	{
		FTargetTagUi& U = TargetTags.AddDefaulted_GetRef();
		TargetTagLayer->AddSlot(1000 - TargetTags.Num()).   // (the first placed on top: the others' lines pass behind it)
		HAlign(HAlign_Left).VAlign(VAlign_Top)
		[
			SAssignNew(U.Box, SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SAssignNew(U.Back, SBorder).BorderImage(White).Padding(FMargin(8, 2))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(U.Yards, STextBlock)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(U.Note, STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(FLinearColor(0.12f, 0.1f, 0.03f))]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SAssignNew(U.Stem, SBox).WidthOverride(2)[SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.8f))]
			]
		];
	}
	for (int32 i = Tags.Num(); i < TargetTags.Num(); i++) TargetTags[i].Box->SetVisibility(EVisibility::Collapsed);
	// (the one aimed at placed first, then the nearest: each clear of those before it)
	TArray<int32> Order;
	for (int32 i = 0; i < Tags.Num(); i++) if (Tags[i].bAimed) Order.Add(i);
	for (int32 i = 0; i < Tags.Num(); i++) if (!Tags[i].bAimed) Order.Add(i);
	TArray<FBox2D> Placed;
	// (the hole box and the range panel in the top corners: a tag that would cover one goes under it instead)
	TArray<FBox2D> Panels;
	const FGeometry& Geo = GetCachedGeometry();
	for (const int32 s : { 0, 2 })
	{
		const FVector2D At = FVector2D(Geo.AbsoluteToLocal(Stacks[s]->GetCachedGeometry().GetAbsolutePosition()));
		const FVector2D Size(Stacks[s]->GetCachedGeometry().GetLocalSize().X, FMath::Min(Stacks[s]->GetDesiredSize().Y, Stacks[s]->GetCachedGeometry().GetLocalSize().Y));
		if (Size.X > 1 && Size.Y > 1) Panels.Add(FBox2D(At, At + Size));
	}
	for (int32 k = 0; k < Order.Num(); k++)
	{
		const FTargetTag& T = Tags[Order[k]];
		FTargetTagUi& U = TargetTags[k];
		U.Box->SetVisibility(EVisibility::HitTestInvisible);
		U.Back->SetBorderBackgroundColor(T.bAimed ? FLinearColor(1.f, 0.72f, 0.16f, 0.95f) : FLinearColor(0.03f, 0.06f, 0.04f, 0.78f));
		U.Yards->SetFont(Font(T.bAimed ? 20 : 15, "Bold"));
		U.Yards->SetColorAndOpacity(T.bAimed ? FLinearColor(0.02f, 0.02f, 0.01f) : Ink);
		U.Yards->SetText(FText::FromString(T.Yards));
		U.Note->SetText(FText::FromString(T.Note));
		U.Note->SetVisibility(T.Note.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		const FVector2D Sz = U.Back->GetDesiredSize();
		constexpr double Gap = 3, Short = 8;
		double Bottom = T.Screen.Y - Short;
		for (bool bMoved = true; bMoved;)
		{
			bMoved = false;
			for (const FBox2D& P : Placed)
				if (T.Screen.X - Sz.X / 2 < P.Max.X + Gap && T.Screen.X + Sz.X / 2 > P.Min.X - Gap && Bottom > P.Min.Y - Gap + 0.01 && Bottom - Sz.Y < P.Max.Y + Gap)
				{
					Bottom = P.Min.Y - Gap;
					bMoved = true;
				}
		}
		auto Hits = [&](const FBox2D& P) { return T.Screen.X - Sz.X / 2 < P.Max.X + Gap && T.Screen.X + Sz.X / 2 > P.Min.X - Gap && Bottom > P.Min.Y - Gap + 0.01 && Bottom - Sz.Y < P.Max.Y + Gap - 0.01; };
		for (const FBox2D& Corner : Panels)
			if (Hits(Corner))
			{
				Bottom = Corner.Max.Y + Gap + Sz.Y;
				for (bool bMoved = true; bMoved;)
				{
					bMoved = false;
					for (const FBox2D& P : Placed) if (Hits(P)) { Bottom = P.Max.Y + Gap + Sz.Y; bMoved = true; }
				}
				break;
			}
		Placed.Add(FBox2D(FVector2D(T.Screen.X - Sz.X / 2, Bottom - Sz.Y), FVector2D(T.Screen.X + Sz.X / 2, Bottom)));
		U.Stem->SetHeightOverride(float(FMath::Max(0.0, T.Screen.Y - Bottom)));
		U.Box->SetRenderTransform(FSlateRenderTransform(FVector2f(T.Screen.X - Sz.X / 2, Bottom - Sz.Y)));
	}
}

void SOTGHud::SetBallTag(bool bShow, const FVector2D& Screen)
{
	BallTag->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (!bShow) return;
	// (its dot on the point: the bottom of the tag)
	const FVector2D Sz = BallTag->GetDesiredSize();
	BallTag->SetRenderTransform(FSlateRenderTransform(FVector2f(Screen.X - Sz.X / 2, Screen.Y - Sz.Y + 3)));
}

void SOTGHud::SetBallRing(bool bShow, const FVector2D& Screen, double RadiusPx)
{
	BallRing->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (!bShow) return;
	// (a little clear of the ball, and never so small it's lost far off)
	const double D = FMath::Max(22.0, 2 * RadiusPx + 10);
	BallRing->SetWidthOverride(D);
	BallRing->SetHeightOverride(D);
	BallRing->SetRenderTransform(FSlateRenderTransform(FVector2f(Screen.X - D / 2, Screen.Y - D / 2)));
}

// ------------------------------------------------------------------ the shot data

const TArray<SOTGHud::FShotItem>& SOTGHud::ShotItems()
{
	static const TArray<FShotItem> L = {
		{ TEXT("ballspeed"), TEXT("Ball speed"), true },
		{ TEXT("clubspeed"), TEXT("Club speed"), true },
		{ TEXT("smash"), TEXT("Smash"), true },
		{ TEXT("launch"), TEXT("Launch"), true },
		{ TEXT("direction"), TEXT("Direction"), true },
		{ TEXT("spin"), TEXT("Spin"), true },
		{ TEXT("backspin"), TEXT("Back spin"), false },
		{ TEXT("sidespin"), TEXT("Side spin"), false },
		{ TEXT("axis"), TEXT("Spin axis"), true },
		{ TEXT("aoa"), TEXT("Attack angle"), false },
		{ TEXT("path"), TEXT("Club path"), false },
		{ TEXT("face"), TEXT("Face to target"), false },
		{ TEXT("loft"), TEXT("Dynamic loft"), false },
		{ TEXT("carry"), TEXT("Carry"), true },
		{ TEXT("total"), TEXT("Total"), true },
		{ TEXT("offline"), TEXT("Offline"), true },
		{ TEXT("apex"), TEXT("Height"), true },
	};
	return L;
}

const TArray<FString>& SOTGHud::ShotPlaces()
{
	static const TArray<FString> L = { TEXT("bottom"), TEXT("top"), TEXT("left"), TEXT("right"), TEXT("bottomleft"), TEXT("bottomright") };
	return L;
}

namespace
{
	const TCHAR* ShotSection = TEXT("OpenTeeGolf.ShotData");

}

// The items in the player's order (any the saved order hasn't - new ones - after, in their own)
TArray<const SOTGHud::FShotItem*> SOTGHud::OrderedShotItems() const
{
	TArray<const FShotItem*> Out;
	for (const FString& Id : ShotOrder)
		if (const FShotItem* I = ShotItems().FindByPredicate([&](const FShotItem& X) { return X.Id == Id; })) Out.AddUnique(I);
	for (const FShotItem& I : ShotItems()) Out.AddUnique(&I);
	return Out;
}

// One item moved up (By -1) or down (+1) the order
void SOTGHud::MoveShotItem(const FString& Id, int32 By)
{
	TArray<FString> L;
	for (const FShotItem* I : OrderedShotItems()) L.Add(I->Id);
	const int32 At = L.Find(Id), To = At + By;
	if (At == INDEX_NONE || !L.IsValidIndex(To)) return;
	L.Swap(At, To);
	ShotOrder = L;
	SaveShotSettings(); BuildTiles(); BuildShotSettings();
}

void SOTGHud::LoadShotSettings()
{
	ShotShown.Reset();
	ShotOrder.Reset();
	FString Order;
	if (GConfig && GConfig->GetString(ShotSection, TEXT("Order"), Order, GGameUserSettingsIni))
	{
		Order.ParseIntoArray(ShotOrder, TEXT(","));
		for (FString& S : ShotOrder) S.TrimStartAndEndInline();
	}
	FString Shown;
	if (GConfig && GConfig->GetString(ShotSection, TEXT("Shown"), Shown, GGameUserSettingsIni))
	{
		TArray<FString> L;
		Shown.ParseIntoArray(L, TEXT(","));
		for (const FString& S : L) ShotShown.Add(S.TrimStartAndEnd());
		ShotShown.Remove(TEXT("none"));
	}
	else for (const FShotItem& I : ShotItems()) if (I.bDefault) ShotShown.Add(I.Id);
	FString Where;
	if (GConfig && GConfig->GetString(ShotSection, TEXT("Where"), Where, GGameUserSettingsIni) && ShotPlaces().Contains(Where)) ShotWhere = Where;
}

void SOTGHud::SaveShotSettings() const
{
	if (!GConfig) return;
	TArray<FString> L;
	for (const FShotItem& I : ShotItems()) if (ShotShown.Contains(I.Id)) L.Add(I.Id);
	GConfig->SetString(ShotSection, TEXT("Shown"), L.Num() ? *FString::Join(L, TEXT(",")) : TEXT("none"), GGameUserSettingsIni);
	GConfig->SetString(ShotSection, TEXT("Where"), *ShotWhere, GGameUserSettingsIni);
	TArray<FString> O;
	for (const FShotItem* I : OrderedShotItems()) O.Add(I->Id);
	GConfig->SetString(ShotSection, TEXT("Order"), *FString::Join(O, TEXT(",")), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void SOTGHud::SetShotValues(const TMap<FString, FString>& Values)
{
	ShotValues = Values;
	bSample = false;
	BuildTiles();
}

void SOTGHud::BuildTiles()
{
	if (!TilePlace) return;
	BuildSecondTiles();
	// (not on the course's screen: as hidden there)
	const FString W = otg::prefs::OnMainScreen(TEXT("shots")) ? ShotWhere : FString(TEXT("off"));
	// (emptied everywhere, then made where they go: down the left side, a column on the right, or a row
	// at the end of a place's stack - the top or bottom middle, a bottom corner)
	TileSlot->SetContent(SNullWidget::NullWidget);
	TileSlot->SetVisibility(EVisibility::Collapsed);
	SideSlot->SetContent(SNullWidget::NullWidget);
	SideSlot->SetVisibility(EVisibility::Collapsed);
	for (TSharedPtr<SBox>& T : StackTiles) { T->SetContent(SNullWidget::NullWidget); T->SetVisibility(EVisibility::Collapsed); }
	if (W == TEXT("off")) return;
	auto Tile = [](const FString& Label, const FString& Value) {
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.03f, 0.06f, 0.04f, 0.8f)).Padding(FMargin(12, 5))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Label.ToUpper(), 11, Soft, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Value.IsEmpty() ? FString(TEXT("–")) : Value, 19, Value.IsEmpty() ? Soft : Ink, "Bold")]
		];
	};
	// (the player's size for them: scaled as one, and wrapped onto another row or column where they'd run
	// off the screen)
	const float Size = FCString::Atof(*otg::prefs::ShotSize()) / 100.f;
	const bool bColumn = W == TEXT("left") || W == TEXT("right");
	const TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).Orientation(bColumn ? Orient_Vertical : Orient_Horizontal).InnerSlotPadding(FVector2D(4, 4))
		.HAlign(W == TEXT("bottomright") ? HAlign_Right : W == TEXT("bottomleft") || bColumn ? HAlign_Left : HAlign_Center)
		.UseAllottedSize(W == TEXT("right"))   // (what's left under the top right's parts)
		.PreferredSize_Lambda([this, Size, bColumn]() {
			// (the HUD's own size, less the edges the tiles keep clear of: Construct's paddings. The left
			// column's top and bottom ones differ, and Slate centres it lower by the whole difference, 136,
			// so it's twice its top's 200 that keeps it off the keys)
			const FVector2D Hud = GetTickSpaceGeometry().GetLocalSize();
			const float Room = bColumn ? (Hud.Y > 1 ? Hud.Y : 1080) - 400 : (Hud.X > 1 ? Hud.X : 1920) - 48;
			return FMath::Max(Room, 100.f) / Size;
		});
	int32 N = 0;
	for (const FShotItem* P : OrderedShotItems())
		if (const FShotItem& I = *P; ShotShown.Contains(I.Id) && ShotValues.Contains(I.Id)) { Wrap->AddSlot()[SNew(SBox).MinDesiredWidth(bColumn ? 130 : 92)[Tile(I.Label, ShotValues[I.Id])]]; N++; }
	const int32 At = W == TEXT("top") ? 1 : W == TEXT("bottomleft") ? 3 : W == TEXT("bottomright") ? 5 : 4;
	const TSharedPtr<SBox> Slot = W == TEXT("right") ? SideSlot : W == TEXT("left") ? TileSlot : StackTiles[At];
	Slot->SetContent(SNew(SDPIScaler).DPIScale(Size)[Wrap]);
	Slot->SetVisibility(N ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
}

// ------------------------------------------------------------------ where the parts go

const TArray<SOTGHud::FHudPart>& SOTGHud::HudParts()
{
	static const TArray<FHudPart> L = {
		{ TEXT("hole"), TEXT("The hole, the lie and the club"), TEXT("tl"), false },
		{ TEXT("wind"), TEXT("The wind and weather"), TEXT("tc"), false },
		{ TEXT("standings"), TEXT("Who's winning (players together)"), TEXT("tr"), false },
		{ TEXT("map"), TEXT("The minimap"), TEXT("tr"), false },
		{ TEXT("keys"), TEXT("The keys along the bottom"), TEXT("bc"), true },
	};
	return L;
}

const TArray<FString>& SOTGHud::HudPlaces()
{
	static const TArray<FString> L = { TEXT("tl"), TEXT("tc"), TEXT("tr"), TEXT("bl"), TEXT("bc"), TEXT("br"), TEXT("off") };
	return L;
}

FString SOTGHud::HudPlaceLabel(const FString& P)
{
	return P == TEXT("tl") ? TEXT("Top left") : P == TEXT("tc") ? TEXT("Top middle") : P == TEXT("tr") ? TEXT("Top right")
		: P == TEXT("bl") ? TEXT("Bottom left") : P == TEXT("bc") ? TEXT("Bottom middle") : P == TEXT("br") ? TEXT("Bottom right") : TEXT("Hidden");
}

FString SOTGHud::ShotPlace()
{
	FString Where;
	if (GConfig && GConfig->GetString(ShotSection, TEXT("Where"), Where, GGameUserSettingsIni) && ShotPlaces().Contains(Where)) return Where;
	return TEXT("bottom");
}

void SOTGHud::SetShotPlace(const FString& Place)
{
	if (!GConfig || !ShotPlaces().Contains(Place)) return;
	GConfig->SetString(ShotSection, TEXT("Where"), *Place, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

FString SOTGHud::ShotPlaceLabel(const FString& P)
{
	return P == TEXT("top") ? TEXT("Top middle") : P == TEXT("left") ? TEXT("Left side") : P == TEXT("right") ? TEXT("Right side")
		: P == TEXT("bottomleft") ? TEXT("Bottom left") : P == TEXT("bottomright") ? TEXT("Bottom right") : P == TEXT("off") ? TEXT("Hidden") : TEXT("Bottom middle");
}

TSharedRef<SWidget> SOTGHud::PartWidget(const FString& Id) const
{
	if (Id == TEXT("hole")) return HoleBox.ToSharedRef();
	if (Id == TEXT("wind")) return WindBox.ToSharedRef();
	if (Id == TEXT("standings")) return StandBox.ToSharedRef();
	if (Id == TEXT("map")) return MapBox.ToSharedRef();
	return SNullWidget::NullWidget;
}

void SOTGHud::LayoutHud()
{
	for (TSharedPtr<SVerticalBox>& S : Stacks) S->ClearChildren();
	auto Index = [](const FString& P) { return P == TEXT("tl") ? 0 : P == TEXT("tc") ? 1 : P == TEXT("tr") ? 2 : P == TEXT("bl") ? 3 : P == TEXT("bc") ? 4 : P == TEXT("br") ? 5 : -1; };
	const EHorizontalAlignment Align[6] = { HAlign_Left, HAlign_Center, HAlign_Right, HAlign_Left, HAlign_Center, HAlign_Right };
	// (the top middle: the frame rate first, and a replay's tag)
	Stacks[1]->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 8)[PerfBox.ToSharedRef()];
	Stacks[1]->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 8)[ReplayTag.ToSharedRef()];
	// (practice on a course: its bar first at the top in the middle)
	if (PracticeBarBox) Stacks[1]->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 8)[PracticeBarBox.ToSharedRef()];
	// (the top right: the menu's button first, always there)
	if (MenuButton) Stacks[2]->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 8)[MenuButton.ToSharedRef()];
	for (const FHudPart& P : HudParts())
	{
		const FString Place = otg::prefs::HudPlace(P.Id, P.Default);
		if (P.bOnOff)
		{
			if (FString(P.Id) == TEXT("keys") && Keys) Keys->SetVisibility(Place == TEXT("off") ? EVisibility::Hidden : EVisibility::HitTestInvisible);
			continue;
		}
		const int32 I = Index(Place);
		// (hidden: kept, out of every stack - the round still sets it; the same for one shown only on
		// the second screen, or on neither)
		if (I < 0 || !otg::prefs::OnMainScreen(P.Id)) continue;
		// (the range's panel in the minimap's place: given the room that's left, down to the keys, and
		// it scrolls in it - the coach's part can run taller than a 900-line screen)
		if (bPractice && FString(P.Id) == TEXT("map")) Stacks[I]->AddSlot().FillHeight(1).HAlign(Align[I]).Padding(0, 0, 0, 8)[PartWidget(P.Id)];
		else Stacks[I]->AddSlot().AutoHeight().HAlign(Align[I]).Padding(0, 0, 0, 8)[PartWidget(P.Id)];
	}
	for (int32 i = 0; i < 6; i++)
	{
		// (the right side's column of tiles fills what's left of the top right, down to the keys -
		// clear of them, as big tiles take columns that reach out over them)
		if (i == 2) Stacks[i]->AddSlot().FillHeight(1).HAlign(HAlign_Right).Padding(0, 0, 0, 24)[SideSlot.ToSharedRef()];
		Stacks[i]->AddSlot().AutoHeight().HAlign(Align[i])[StackTiles[i].ToSharedRef()];
	}
	bCaddieMain = otg::prefs::OnMainScreen(TEXT("caddie"));
	// (the launch monitor's status, bottom right: the course screen's part "lm")
	if (StatusBox) StatusBox->SetVisibility(otg::prefs::OnMainScreen(TEXT("lm")) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	SyncSecond();
}

// ------------------------------------------------------------------ the second screen

const TArray<SOTGHud::FScreenPart>& SOTGHud::ScreenParts()
{
	static const TArray<FScreenPart> L = {
		{ TEXT("shots"), TEXT("The shot data (ball speed, carry...)"), TEXT("Shot data") },
		{ TEXT("map"), TEXT("The minimap"), TEXT("Minimap") },
		{ TEXT("hole"), TEXT("The hole, the lie and the club"), TEXT("Hole") },
		{ TEXT("caddie"), TEXT("The caddie (its club, and what you asked it)"), TEXT("Caddie") },
		{ TEXT("wind"), TEXT("The wind and weather"), TEXT("Wind") },
		{ TEXT("standings"), TEXT("Who's winning (players together)"), TEXT("Standings") },
		{ TEXT("lm"), TEXT("The launch monitor (connection, ready, battery)"), TEXT("Launch monitor") },
	};
	return L;
}

const TArray<FString>& SOTGHud::Screens()
{
	static const TArray<FString> L = { TEXT("both"), TEXT("main"), TEXT("second"), TEXT("off") };
	return L;
}

FString SOTGHud::ScreenLabel(const FString& S)
{
	return S == TEXT("main") ? TEXT("The course screen only") : S == TEXT("second") ? TEXT("The second screen only") : S == TEXT("off") ? TEXT("Neither (hidden)") : TEXT("Both screens");
}

SOTGHud::~SOTGHud()
{
	// (the second screen's parts read this HUD: gone with it)
	if (bGaveSecond)
		if (TSharedPtr<SOTGSecondScreen> S = SOTGSecondScreen::Get()) { S->SetPieces({}); S->MenuItems = nullptr; }
}

void SOTGHud::SetSecondContext(const FOTGSecondContext& C)
{
	if (Panels2) Panels2->Update(C);
}

void SOTGHud::TestSecondPose(double TracerT, double SwingT)
{
	if (Panels2) Panels2->TestPose(TracerT, SwingT);
}

void SOTGHud::SetLaunchMonitor(const FString& Device, const FString& TextS, bool bConnected, bool bReady, int32 Battery)
{
	LmDevice = Device; LmText = TextS; bLmConnected = bConnected; bLmReady = bReady; LmBattery = Battery;
}

TSharedRef<SWidget> SOTGHud::SecondPart(const FString& Id) const
{
	for (const FOTGSecondPanels::FPart& P : FOTGSecondPanels::Parts()) if (Id == P.Id) return Panels2->Widget(Id);
	if (Id == TEXT("shots")) return Tiles2.ToSharedRef();
	if (Id == TEXT("map")) return SNew(SBox).WidthOverride(250).HeightOverride(360)[Map2.ToSharedRef()];
	if (Id == TEXT("hole")) return Hole2.ToSharedRef();
	if (Id == TEXT("caddie")) return Caddie2Box.ToSharedRef();
	if (Id == TEXT("wind")) return Wind2.ToSharedRef();
	if (Id == TEXT("standings")) return StandBox2.ToSharedRef();
	if (Id == TEXT("lm")) return Lm2.ToSharedRef();
	return SNullWidget::NullWidget;
}

// The second screen's tiles: the ones ticked, in the player's order, bigger than the course screen's -
// in a row, a column or a grid (otg::prefs::SecondTiles); before a shot, each with a dash, so there's
// something to see and put in place
void SOTGHud::BuildSecondTiles()
{
	if (!Tiles2) return;
	TArray<TPair<FString, FString>> Items;
	for (const FShotItem* P : OrderedShotItems())
		if (ShotShown.Contains(P->Id) && (ShotValues.IsEmpty() || ShotValues.Contains(P->Id))) Items.Emplace(P->Label, ShotValues.FindRef(P->Id));
	auto Tile = [](const FString& Label, const FString& Value) {
		return SNew(SBox).MinDesiredWidth(150)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.03f, 0.06f, 0.04f, 0.95f)).Padding(FMargin(14, 7))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Label.ToUpper(), 13, Soft, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Value.IsEmpty() ? FString(TEXT("–")) : Value, 28, Value.IsEmpty() ? Soft : Ink, "Bold")]
			]
		];
	};
	if (!Items.Num()) { Tiles2->SetContent(Box(Text(TEXT("No shot data ticked (D in a round)"), 14, Soft), FMargin(14, 8), Solid)); return; }
	const FString How = otg::prefs::SecondTiles();
	if (How == TEXT("row"))
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		for (const auto& I : Items) H->AddSlot().AutoWidth().Padding(0, 0, 5, 0)[Tile(I.Key, I.Value)];
		Tiles2->SetContent(H);
		return;
	}
	const int32 Cols = How == TEXT("column") ? 1 : FMath::Clamp(FCString::Atoi(*How), 1, 6);
	TSharedRef<SUniformGridPanel> G = SNew(SUniformGridPanel).SlotPadding(FMargin(2.5f));
	for (int32 i = 0; i < Items.Num(); i++) G->AddSlot(i % Cols, i / Cols)[Tile(Items[i].Key, Items[i].Value)];
	Tiles2->SetContent(G);
}

void SOTGHud::SyncSecond()
{
	// (the window opened, moved or closed as the settings have it; then this round's parts given it)
	SOTGSecondScreen::Sync();
	const TSharedPtr<SOTGSecondScreen> S = SOTGSecondScreen::Get();
	if (!S) return;
	TArray<SOTGSecondScreen::FPiece> Pieces;
	if (otg::prefs::SecondScreen())
	{
		for (const FScreenPart& P : ScreenParts())
		{
			if (!otg::prefs::OnSecondScreen(P.Id)) continue;
			// (no minimap at the range or the putt-putt; no standings playing alone - SetStandings shows them)
			if (FString(P.Id) == TEXT("map") && (bPractice || Map->GetVisibility() == EVisibility::Collapsed)) continue;
			Pieces.Add({ P.Id, P.Short, SecondPart(P.Id) });
		}
		// (its own parts: from the round as it's kept - none at the range)
		FString Why;
		const bool bSwing = FOTGSecondPanels::SwingAvailable(Why);
		for (const FOTGSecondPanels::FPart& P : FOTGSecondPanels::Parts())
		{
			if (!otg::prefs::SecondExtra(P.Id, P.bDefault)) continue;
			if (FString(P.Id) == TEXT("swing") ? !bSwing && !FParse::Param(FCommandLine::Get(), TEXT("secondscreenall")) : bPractice) continue;
			Pieces.Add({ P.Id, P.Short, SecondPart(P.Id) });
		}
	}
	BuildSecondTiles();
	S->SetPieces(Pieces);
	// the menu's parts: the round's HUD parts sent here or not, then its own
	TWeakPtr<SOTGHud> Self = SharedThis(this);
	S->MenuItems = [Self]() {
		TArray<SOTGSecondScreen::FMenuItem> Items;
		const TSharedPtr<SOTGHud> H = Self.Pin();
		if (!H) return Items;
		for (const FScreenPart& P : ScreenParts())
		{
			const FString Id = P.Id;
			SOTGSecondScreen::FMenuItem I;
			I.Id = Id; I.Label = P.Short; I.Group = TEXT("The round");
			I.bOn = otg::prefs::OnSecondScreen(Id);
			if (Id == TEXT("map") && H->bPractice) { I.bAvailable = false; I.Note = TEXT("Not at the range."); }
			if (Id == TEXT("standings")) I.Note = TEXT("Shows with players together.");
			I.Set = [Self, Id](bool b) {
				// (on the course's screen too as it was: "both" or "main" kept as they were)
				const FString Was = otg::prefs::HudScreen(Id);
				const bool bMain = Was == TEXT("main") || Was == TEXT("both");
				otg::prefs::SetHudScreen(Id, b ? (bMain ? TEXT("both") : TEXT("second")) : (bMain ? TEXT("main") : TEXT("off")));
				if (TSharedPtr<SOTGHud> X = Self.Pin()) { X->LayoutHud(); X->BuildTiles(); }
			};
			Items.Add(I);
		}
		FString Why;
		const bool bSwing = FOTGSecondPanels::SwingAvailable(Why);
		for (const FOTGSecondPanels::FPart& P : FOTGSecondPanels::Parts())
		{
			const FString Id = P.Id;
			SOTGSecondScreen::FMenuItem I;
			I.Id = Id; I.Label = P.Label; I.Group = TEXT("History and replay");
			I.bOn = otg::prefs::SecondExtra(Id, P.bDefault);
			if (Id == TEXT("swing"))
			{
				I.bAvailable = bSwing;
				I.Note = bSwing ? FString(TEXT("Keeps the camera on through the round (the Mevo+'s takes 10-30 s to start).")) : Why;
				// (which camera: a dropdown of the Mevo+'s and each webcam plugged in)
				UGameInstance* GI = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr;
				if (UOTGLaunchMonitorSubsystem* L = GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr)
				{
					L->RefreshSwingCameras();
					TArray<FString> Labels;
					const TArray<FString> Ids = L->SwingCameras(Labels);
					TWeakObjectPtr<UOTGLaunchMonitorSubsystem> WL(L);
					I.Extra = SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[otg::ui::Text(TEXT("Camera"), 12, otg::ui::Soft)]
						+ SHorizontalBox::Slot().AutoWidth()[otg::ui::Dropdown(Ids, L->GetSwingSource(), [Ids, Labels](const FString& V) { const int32 k = Ids.Find(V); return Labels.IsValidIndex(k) ? Labels[k] : V; },
							[WL](const FString& V) { if (UOTGLaunchMonitorSubsystem* X = WL.Get()) X->SetSwingSource(V); }, 12)];
				}
			}
			else if (H->bPractice) { I.bAvailable = false; I.Note = TEXT("Comes with a round on a course."); }
			I.Set = [Self, Id](bool b) {
				otg::prefs::SetSecondExtra(Id, b);
				if (Id == TEXT("swing"))
					if (UGameInstance* GI = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr)
						if (UOTGLaunchMonitorSubsystem* L = GI->GetSubsystem<UOTGLaunchMonitorSubsystem>()) L->SetSwingCamera(b);
				if (TSharedPtr<SOTGHud> X = Self.Pin()) X->SyncSecond();
			};
			Items.Add(I);
		}
		return Items;
	};
	bGaveSecond = true;
}

void SOTGHud::ReloadLayout()
{
	LoadShotSettings();
	LayoutHud();
	BuildTiles();
	if (IsShotSettingsShown()) BuildShotSettings();
}

void SOTGHud::SetReplayTag(bool bShow, const FString& Info)
{
	ReplayTag->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	ReplayInfo->SetText(FText::FromString(Info));
	ReplayInfo->SetVisibility(Info.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SOTGHud::ShowReplayBar(const FString& Title, const FString& Small, const TArray<FReplayButton>& Buttons)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FReplayButton& B : Buttons)
	{
		TFunction<void()> Click = B.OnClick;
		Row->AddSlot().AutoWidth().Padding(4, 0).VAlign(VAlign_Center)[B.bTick ? otg::ui::Check(B.Label, B.bOn, [Click](bool) { if (Click) Click(); }, 15)
			: StaticCastSharedRef<SWidget>(Button(B.Label, [Click]() { if (Click) Click(); }, 15, B.bOn))];
	}
	ReplaySlot->SetContent(Box(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 2)[Text(Title, 18, Ink, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 10)[Text(Small, 13, Soft)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Row],
		FMargin(20, 12), Solid));
	ReplaySlot->SetVisibility(EVisibility::Visible);
}

void SOTGHud::HideReplayBar()
{
	ReplaySlot->SetVisibility(EVisibility::Collapsed);
	ReplaySlot->SetContent(SNullWidget::NullWidget);
}

bool SOTGHud::IsReplayBarShown() const
{
	return ReplaySlot->GetVisibility() == EVisibility::Visible;
}

void SOTGHud::ShowReplayList(const FString& Title, const FString& Small, const TArray<FReplayRow>& Rows, TFunction<void()> OnClose, TSharedPtr<SWidget> Filters)
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (const FReplayRow& R : Rows)
	{
		if (R.bHeading)
		{
			// (a heading's buttons on its right: Watch all in order)
			TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(R.Title.ToUpper(), 12, Gold, "Bold")];
			for (const FReplayButton& B : R.Buttons)
			{
				TFunction<void()> Click = B.OnClick;
				Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[Button(B.Label, [Click]() { if (Click) Click(); }, 13, B.bOn)];
			}
			List->AddSlot().AutoHeight().Padding(0, List->NumSlots() ? 14 : 0, 0, 6)[Head];
			if (!R.Small.IsEmpty()) List->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(R.Small, 13, Soft)];
			continue;
		}
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		for (const FReplayButton& B : R.Buttons)
		{
			TFunction<void()> Click = B.OnClick;
			Buttons->AddSlot().AutoWidth().Padding(6, 0, 0, 0)[Button(B.Label, [Click]() { if (Click) Click(); }, 13, B.bOn)];
		}
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			Box(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 12, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(R.Title, 15, Ink, "Bold")]
					+ SVerticalBox::Slot().AutoHeight()[Text(R.Small, 12, Soft)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Buttons],
				FMargin(12, 7), FLinearColor(1, 1, 1, 0.05f))
		];
	}
	ListSlot->SetContent(SNew(SBox).WidthOverride(900).MaxDesiredHeight(660)
		[
			Box(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Title, 20, Ink, "Bold")]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Close"), [OnClose]() { if (OnClose) OnClose(); }, 13)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 12)[Text(Small, 13, Soft)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, Filters ? 12 : 0)[Filters ? Filters.ToSharedRef() : SNullWidget::NullWidget]
				+ SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox) + SScrollBox::Slot()[List]],
				FMargin(20, 16), Solid)
		]);
	ListSlot->SetVisibility(EVisibility::Visible);
}

void SOTGHud::HideReplayList()
{
	ListSlot->SetVisibility(EVisibility::Collapsed);
	ListSlot->SetContent(SNullWidget::NullWidget);
}

bool SOTGHud::IsReplayListShown() const
{
	return ListSlot->GetVisibility() == EVisibility::Visible;
}

void SOTGHud::SetKeysLine(const FString& Line)
{
	KeysNow = FText::FromString(Line);
	PadNow = FText::FromString(otg::keys::PadLine(otg::keys::EPlace::Watching));
}

// Where each part shows, in the shot data settings: a dropdown each (the main menu's Settings has the same)
TSharedRef<SWidget> SOTGHud::LayoutSettings()
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	auto Row = [&](const FString& Label, const TSharedRef<SWidget>& Pick) {
		V->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(280)[Text(Label, 14, Ink)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(170)[Pick]]
		];
	};
	for (const FHudPart& P : HudParts())
	{
		const FString Id = P.Id;
		const bool bOnOff = P.bOnOff;
		const TArray<FString> Places = bOnOff ? TArray<FString>{ FString(P.Default), FString(TEXT("off")) } : HudPlaces();
		Row(P.Label, otg::ui::Dropdown(Places, otg::prefs::HudPlace(Id, P.Default),
			[bOnOff](const FString& Pl) { return bOnOff ? FString(Pl == TEXT("off") ? TEXT("Hidden") : TEXT("Shown")) : HudPlaceLabel(Pl); },
			[this, Id](const FString& Pl) { otg::prefs::SetHudPlace(Id, Pl); LayoutHud(); BuildShotSettings(); }, 13));
	}
	Row(TEXT("The yardage at the flag"), otg::ui::Dropdown(otg::prefs::PinTagPlaces(), otg::prefs::PinTagPlace(), [](const FString& Pl) { return otg::prefs::PinTagLabel(Pl); },
		[this](const FString& Pl) { otg::prefs::SetHudPlace(TEXT("pintag"), Pl); BuildShotSettings(); }, 13));
	Row(TEXT("The shot data"), otg::ui::Dropdown(ShotPlaces(), ShotWhere, [](const FString& Pl) { return ShotPlaceLabel(Pl); },
		[this](const FString& Pl) { ShotWhere = Pl; SaveShotSettings(); BuildTiles(); BuildShotSettings(); }, 13));
	Row(TEXT("The shot data's size"), otg::ui::Dropdown(otg::prefs::ShotSizes(), otg::prefs::ShotSize(), [](const FString& V) { return V + TEXT("%"); },
		[this](const FString& V) { otg::prefs::SetShotSize(V); BuildTiles(); BuildShotSettings(); }, 13));
	// the second screen: on or off, and which screen each part shows on (Settings > Screen layout has
	// the monitor too)
	if (!otg::addons::On(TEXT("secondscreen"))) return V;
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("The second screen (a window on another monitor; drag its parts there)"), 13, Gold, "Bold")];
	Row(TEXT("Second screen"), otg::ui::Dropdown(otg::prefs::SecondScreen(), TEXT("Off"), TEXT("On"),
		[this](bool b) { otg::prefs::SetSecondScreen(b); LayoutHud(); BuildTiles(); BuildShotSettings(); }, 13));
	for (const FScreenPart& P : ScreenParts())
	{
		const FString Id = P.Id;
		Row(FString(P.Label) + TEXT(" on"), otg::ui::Dropdown(Screens(), otg::prefs::HudScreen(Id), [](const FString& Sc) { return ScreenLabel(Sc); },
			[this, Id](const FString& Sc) { otg::prefs::SetHudScreen(Id, Sc); LayoutHud(); BuildTiles(); BuildShotSettings(); }, 13));
	}
	return V;
}

void SOTGHud::BuildShotSettings()
{
	TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
	// (two columns of switches)
	TSharedRef<SHorizontalBox> Cols = SNew(SHorizontalBox);
	TSharedRef<SVerticalBox> C1 = SNew(SVerticalBox), C2 = SNew(SVerticalBox);
	// (in the order they show - down the first column, then the second - each moved up or down it)
	const TArray<const FShotItem*> Ordered = OrderedShotItems();
	const int32 Half = (Ordered.Num() + 1) / 2;
	for (int32 k = 0; k < Ordered.Num(); k++)
	{
		const FShotItem& I = *Ordered[k];
		const FString Id = I.Id;
		const bool bOn = ShotShown.Contains(Id);
		(k < Half ? C1 : C2)->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(28)[Text(FString::Printf(TEXT("%d"), k + 1), 12, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(170)[Check(I.Label, bOn, [this, Id](bool b) {
				if (b) ShotShown.Add(Id); else ShotShown.Remove(Id);
				SaveShotSettings(); BuildTiles(); BuildShotSettings();
			}, 14)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 2, 0)[Button(TEXT("Up"), [this, Id]() { MoveShotItem(Id, -1); }, 11, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Down"), [this, Id]() { MoveShotItem(Id, 1); }, 11, false)]
		];
	}
	Cols->AddSlot().AutoWidth().Padding(0, 0, 24, 0)[C1];
	Cols->AddSlot().AutoWidth()[C2];
	ShotSettingsSlot->SetContent(
		Box(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[Text(TEXT("Shot data"), 22, Ink, "Bold")]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(FString::Printf(TEXT("Close (%s)"), *otg::keys::Names(TEXT("shot_data"))), [this]() { ShowShotSettings(false); }, 13)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 10)[Text(TEXT("The numbers shown after each shot, in this order (Up, Down). Ticked ones show; club numbers need a launch monitor that measures the club."), 13, Soft)]
			+ SVerticalBox::Slot().AutoHeight()[Cols]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 4)[Text(TEXT("Where things show on the screen"), 15, Gold, "Bold")]
			+ SVerticalBox::Slot().AutoHeight()[LayoutSettings()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Show all"), [this]() { for (const FShotItem& I : ShotItems()) ShotShown.Add(I.Id); SaveShotSettings(); BuildTiles(); BuildShotSettings(); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Hide all"), [this]() { ShotShown.Reset(); SaveShotSettings(); BuildTiles(); BuildShotSettings(); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("As it was"), [this]() { ShotShown.Reset(); ShotOrder.Reset(); for (const FShotItem& I : ShotItems()) if (I.bDefault) ShotShown.Add(I.Id); ShotWhere = TEXT("bottom"); otg::prefs::ResetHudPlaces(); SaveShotSettings(); LayoutHud(); BuildTiles(); BuildShotSettings(); }, 13)]],
			FMargin(24, 18), Solid));
}

void SOTGHud::ShowShotSettings(bool bShow)
{
	if (bShow)
	{
		// (a sample until there's a shot, so the choice can be seen)
		if (!ShotValues.Num())
		{
			ShotValues = { { TEXT("ballspeed"), otg::units::Speed(148.2, 1) }, { TEXT("clubspeed"), otg::units::Speed(101.4, 1) }, { TEXT("smash"), TEXT("1.46") }, { TEXT("launch"), TEXT("12.1°") },
				{ TEXT("direction"), TEXT("R1.2°") }, { TEXT("spin"), TEXT("2,650 rpm") }, { TEXT("backspin"), TEXT("2,610 rpm") }, { TEXT("sidespin"), TEXT("460 rpm R") },
				{ TEXT("axis"), TEXT("R4.1°") }, { TEXT("aoa"), TEXT("2.0° up") }, { TEXT("path"), TEXT("R1.5°") }, { TEXT("face"), TEXT("R0.4°") }, { TEXT("loft"), TEXT("14.2°") },
				{ TEXT("carry"), otg::units::Distance(225) }, { TEXT("total"), otg::units::Distance(248) }, { TEXT("offline"), otg::units::Distance(8) + TEXT(" R") }, { TEXT("apex"), otg::units::Height(28.6) } };
			bSample = true;
			BuildTiles();
		}
		BuildShotSettings();
	}
	else if (bSample) { ShotValues.Reset(); bSample = false; BuildTiles(); }
	ShotSettingsSlot->SetVisibility(bShow ? EVisibility::Visible : EVisibility::Collapsed);
}

bool SOTGHud::IsShotSettingsShown() const
{
	return ShotSettingsSlot->GetVisibility() == EVisibility::Visible;
}

void SOTGHud::Tick(const FGeometry& Geometry, const double Time, const float Dt)
{
	SCompoundWidget::Tick(Geometry, Time, Dt);
	if (Panels2) Panels2->Tick(Dt);
	auto Fade = [Dt](float& Left, const TSharedPtr<SBorder>& B) {
		if (Left <= 0) return;
		Left -= Dt;
		B->SetRenderOpacity(FMath::Clamp(Left / 0.4f, 0.f, 1.f));
		if (Left <= 0) B->SetVisibility(EVisibility::Collapsed);
	};
	Fade(BannerLeft, BannerBox);
	Fade(ToastLeft, ToastBox);
	// the frame rate and where the time goes (twice a second)
	if (PerfBox->GetVisibility() != EVisibility::Collapsed && Time - PerfShown > 0.5)
	{
		PerfShown = Time;
		extern ENGINE_API float GAverageFPS;
		extern ENGINE_API float GAverageMS;
		const double GameMs = FPlatformTime::ToMilliseconds(GGameThreadTime), RenderMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
		const double GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
		FString Quality = TEXT("?");
		FIntPoint Res(0, 0);
		if (UGameUserSettings* GS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		{
			const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };
			const int32 Q = otg::quality::Level(*GS);
			Quality = Q >= 0 && Q < 5 ? Names[Q] : TEXT("Custom");
			Res = GS->GetScreenResolution();
		}
		// (and where the camera is and which way it looks - centimetres, then pitch and yaw - so a
		// screenshot with this on says exactly where to look again: -shotpos=X,Y,Z -shotrot=P,Y)
		FString At;
		if (UWorld* W = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr)
			if (APlayerController* PC = W->GetFirstPlayerController())
				if (PC->PlayerCameraManager)
				{
					const FVector L = PC->PlayerCameraManager->GetCameraLocation();
					const FRotator R = PC->PlayerCameraManager->GetCameraRotation();
					At = FString::Printf(TEXT("   at %d,%d,%d  %d,%d"), FMath::RoundToInt(L.X), FMath::RoundToInt(L.Y), FMath::RoundToInt(L.Z), FMath::RoundToInt(R.Pitch), FMath::RoundToInt(R.Yaw));
				}
		PerfText->SetText(FText::FromString(FString::Printf(TEXT("%3.0f fps  %5.1f ms   game %4.1f  draw %4.1f  GPU %4.1f ms   %dx%d  %s%s"),
			GAverageFPS, GAverageMS, GameMs, RenderMs, GpuMs, Res.X, Res.Y, *Quality, *At)));
		const FLinearColor C = GAverageFPS >= 55 ? FLinearColor(0.6f, 1.f, 0.6f) : GAverageFPS >= 30 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(1.f, 0.5f, 0.45f);
		PerfText->SetColorAndOpacity(C);
	}
}

void SOTGHud::SetPractice(const TSharedRef<SWidget>& Content, const FString& KeysText)
{
	MapBox->SetWidthOverride(FOptionalSize());
	MapBox->SetHeightOverride(FOptionalSize());
	MapBox->SetContent(Content);
	KeysNow = FText::FromString(KeysText);
	PadNow = FText::FromString(otg::keys::PadLine(otg::keys::EPlace::Range));
	bPractice = true;   // (the range's panel is the course screen's alone: no minimap on the second)
	LayoutHud();   // (its slot fills the column: LayoutHud; SyncSecond with it)
}

void SOTGHud::SetInfo(const FString& Line1, const FString& Line2, const FString& ClubLine)
{
	Info1->SetText(FText::FromString(Line1));
	Info2->SetText(FText::FromString(Line2));
	ClubText->SetText(FText::FromString(ClubLine));
}

void SOTGHud::SetShotData(const FString& Line1, const FString& Line2)
{
	if (Line1.IsEmpty() && !bSample) { ShotValues.Reset(); BuildTiles(); }
	ShotBox->SetVisibility(Line1.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	Shot1->SetText(FText::FromString(Line1));
	Shot2->SetText(FText::FromString(Line2));
	Shot2->SetVisibility(Line2.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SOTGHud::SetStatus(const FString& Text, bool bReady)
{
	Status->SetText(FText::FromString(Text));
	Status->SetColorAndOpacity(bReady ? Green : Soft);
}

void SOTGHud::SetStandings(const FString& Title, const TArray<FOTGStanding>& Rows, const FString& Summary)
{
	// (rebuilt only when something changed)
	FString Key = Title + Summary;
	for (const FOTGStanding& R : Rows) Key += R.Name + R.Value + R.Sub;
	if (Key == StandKey) return;
	StandKey = Key;
	// (the course screen's and the second screen's alike)
	for (const TSharedPtr<SVerticalBox>& L : { StandList, StandList2 })
	{
	L->ClearChildren();
	L->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(Title, 13, Soft, "Bold")];
	for (const FOTGStanding& R : Rows)
	{
		L->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(R.Colour)]]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 14, 0)[Text(R.Name, 15, Ink, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Text(R.Value, 15, Gold, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth()[Text(R.Sub, 13, Soft)]
		];
	}
	if (!Summary.IsEmpty()) L->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Text(Summary, 13, Soft)];
	}
	StandBox->SetVisibility(Rows.Num() ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	StandBox2->SetVisibility(Rows.Num() ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
}

void SOTGHud::SetPlayers(const TArray<FPlayerRow>& Rows, TFunction<void(int32)> OnPick, const FString& UpNext)
{
	FString Key = OnPick ? TEXT("pick:") : TEXT("");
	for (const FPlayerRow& R : Rows) Key += R.Name + TEXT("|") + R.Note + (R.bUp ? TEXT("*") : TEXT(""));
	Key += TEXT("next:") + UpNext;
	if (Key == PlayersKey || !PlayerList.IsValid()) return;
	PlayersKey = Key;
	for (const TSharedPtr<SVerticalBox>& L : { PlayerList, PlayerList2 })
	{
	L->ClearChildren();
	// (the course screen's list: a click on a name makes it their turn)
	const bool bPick = OnPick && L == PlayerList;
	for (int32 RowIdx = 0; RowIdx < Rows.Num(); RowIdx++)
	{
		const FPlayerRow& R = Rows[RowIdx];
		// (whoever is up: a gold ring round their row, their name in gold, UP beside it)
		const TSharedRef<SWidget> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(R.Colour)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(R.Name, 15, R.bUp ? Gold : Ink, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, R.bUp ? 8 : 0, 0)[Text(R.Note, 13, Soft)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(R.bUp ? TEXT("UP") : TEXT(""), 12, Gold, "Bold")];
		L->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(R.bUp ? Gold : FLinearColor::Transparent).Padding(2)
			.Cursor(bPick && !R.bUp ? EMouseCursor::Hand : EMouseCursor::Default)
			.ToolTipText(bPick && !R.bUp ? FText::FromString(FString::Printf(TEXT("Make it %s's turn"), *R.Name)) : FText::GetEmpty())
			.OnMouseButtonDown_Lambda([bPick, OnPick, RowIdx](const FGeometry&, const FPointerEvent& E) {
				if (!bPick || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
				OnPick(RowIdx);
				return FReply::Handled();
			})
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(R.bUp ? FLinearColor(0.05f, 0.09f, 0.06f, 0.95f) : FLinearColor::Transparent).Padding(FMargin(6, 3))
				[
					Row
				]
			]
		];
	}
	if (Rows.Num() && !UpNext.IsEmpty())
		L->AddSlot().AutoHeight().Padding(8, 5, 0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(TEXT("Up next"), 13, Gold, "Bold")]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(UpNext, 15, Ink, "Bold")]
		];
	if (bPick && Rows.Num()) L->AddSlot().AutoHeight().Padding(2, 3, 0, 0)[Text(TEXT("Click a name to make it their turn"), 11, Soft)];
	L->SetVisibility(!Rows.Num() ? EVisibility::Collapsed : bPick ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible);
	}
}

void SOTGHud::Banner(const FString& Title, const FString& Small, float Seconds)
{
	BannerTitle->SetText(FText::FromString(Title));
	BannerSmall->SetText(FText::FromString(Small));
	BannerSmall->SetVisibility(Small.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	BannerBox->SetVisibility(EVisibility::HitTestInvisible);
	BannerBox->SetRenderOpacity(1);
	BannerLeft = Seconds;
}

void SOTGHud::SetSwingMeter(bool bShow, float Marker, float Power, float Target, int32 Stage, const FString& Hint)
{
	if (!SwingBox.IsValid() || !SwingMeter.IsValid()) return;
	SwingBox->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (!bShow) return;
	SwingMeter->Marker = Marker; SwingMeter->Power = Power; SwingMeter->Target = Target; SwingMeter->Stage = Stage;
	if (SwingHint->GetText().ToString() != Hint) SwingHint->SetText(FText::FromString(Hint));
}

void SOTGHud::Toast(const FString& TextS, float Seconds)
{
	ToastText->SetText(FText::FromString(TextS));
	ToastBox->SetVisibility(EVisibility::HitTestInvisible);
	ToastBox->SetRenderOpacity(1);
	ToastLeft = Seconds;
}

// The scorecard: a printed club card - the course's name on a green band, a ruled paper grid of hole,
// yardage, par and score (a birdie ringed, a bogey boxed, as players mark them), Out / In / Total, and
// a green foot with the totals, the countdown to the next hole and the choice to skip the card
void SOTGHud::ShowScorecard(const FOTGCard& Card)
{
	const FLinearColor Paper(0.97f, 0.96f, 0.91f, 1.f), PaperShade(0.89f, 0.91f, 0.84f, 1.f), Rule(0.62f, 0.66f, 0.58f, 1.f);
	const FLinearColor Band(0.07f, 0.27f, 0.14f, 0.97f), BandText(0.97f, 0.96f, 0.88f, 1.f), CardInk(0.10f, 0.14f, 0.10f, 1.f), CardSoft(0.36f, 0.42f, 0.35f, 1.f);
	const FLinearColor Under(0.75f, 0.12f, 0.12f, 1.f), Over(0.12f, 0.24f, 0.55f, 1.f);
	// (the outline takes its own colour, not the image's tint: a brush each)
	static const FSlateRoundedBoxBrush Circle(FLinearColor::Transparent, 13.f, FLinearColor(0.75f, 0.12f, 0.12f, 1.f), 2.f);
	static const FSlateRoundedBoxBrush Square(FLinearColor::Transparent, 1.f, FLinearColor(0.12f, 0.24f, 0.55f, 1.f), 2.f);
	static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 5.f);
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	// (each cell paper on the rule colour, a pixel apart: the card's lines)
	auto Cell = [&](int32 Col, int32 Row, const TSharedRef<SWidget>& W, const FLinearColor& Bg, float Width) {
		Grid->AddSlot(Col, Row).Padding(FMargin(0, 0, 1, 1))
		[
			SNew(SBorder).BorderImage(White).BorderBackgroundColor(Bg).Padding(0)
			[
				SNew(SBox).WidthOverride(Width).HeightOverride(32).HAlign(HAlign_Center).VAlign(VAlign_Center)[W]
			]
		];
	};
	auto T = [&](const FString& S, const FLinearColor& C, bool bBold = false, int32 Size = 15) { return StaticCastSharedRef<SWidget>(Text(S, Size, C, bBold ? "Bold" : "Regular")); };
	// a score as it's marked: eagle two rings, birdie a ring, par plain, bogey a box, double bogey or worse two boxes
	auto Mark = [&](int32 V, int32 Par) -> TSharedRef<SWidget> {
		if (V < 0) return T(FString(), CardInk);
		const int32 D = V - Par;
		const FLinearColor C = D < 0 ? Under : D > 0 ? Over : CardInk;
		TSharedRef<SOverlay> O = SNew(SOverlay);
		const FSlateBrush* Shape = D < 0 ? &Circle : D > 0 ? &Square : nullptr;
		if (Shape)
		{
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(30).HeightOverride(30)[SNew(SImage).Image(Shape)]];
			if (D <= -2 || D >= 2) O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(24).HeightOverride(24)[SNew(SImage).Image(Shape)]];
		}
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(FString::FromInt(V), 15, C, "Bold")];
		return O;
	};

	// (a hole with a mulligan: an M on a small tag beside the score, M2 for two - never over it, so the
	// columns are wider on a card with any)
	const FLinearColor Mull(0.36f, 0.08f, 0.01f, 1.f);
	int32 AllMulls = 0;
	for (const FOTGCard::FSide& S : Card.Sides) for (int32 M : S.Mulligans) AllMulls += M;
	auto WithMulls = [&](const TSharedRef<SWidget>& Score, int32 Count) -> TSharedRef<SWidget> {
		if (Count <= 0) return Score;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Score]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(2, 1, 0, 0)
			[SNew(SBorder).BorderImage(White).BorderBackgroundColor(Mull).Padding(FMargin(2, 0))[Text(Count > 1 ? FString::Printf(TEXT("M%d"), Count) : FString(TEXT("M")), 8, Paper, "Bold")]];
	};

	const int32 N = Card.Holes.Num();
	const bool bNines = N > 9;
	const int32 PerRow = bNines ? 9 : N;
	const bool bYards = N > 0 && Card.Holes[0].Yards > 0;
	const float LabelW = 112, HoleW = AllMulls ? 54 : 40, SubW = 52;
	TArray<int32> Totals, PlayedPar;
	Totals.Init(0, Card.Sides.Num());
	PlayedPar.Init(0, Card.Sides.Num());
	int32 AllPar = 0, AllYards = 0;
	int32 Row = 0;
	for (int32 Start = 0; Start < N; Start += PerRow)
	{
		const int32 End = FMath::Min(N, Start + PerRow);
		const bool bLast = End >= N;
		const int32 SubCol = 1 + PerRow, TotCol = SubCol + 1;
		const FString SubName = bNines ? (Start == 0 ? TEXT("OUT") : TEXT("IN")) : TEXT("TOT");
		// hole numbers: on the green band
		Cell(0, Row, T(TEXT("HOLE"), BandText, true, 13), Band, LabelW);
		for (int32 i = Start; i < End; i++) Cell(1 + i - Start, Row, T(FString::FromInt(Card.Holes[i].Number), BandText, true), Band, HoleW);
		for (int32 i = End; i < Start + PerRow; i++) Cell(1 + i - Start, Row, T(FString(), BandText), Band, HoleW);
		Cell(SubCol, Row, T(SubName, BandText, true, 13), Band, SubW);
		if (bNines) Cell(TotCol, Row, T(bLast ? TEXT("TOT") : FString(), BandText, true, 13), Band, SubW);
		Row++;
		int32 SubPar = 0, SubYards = 0;
		for (int32 i = Start; i < End; i++) { SubPar += Card.Holes[i].Par; SubYards += Card.Holes[i].Yards; }
		AllPar += SubPar; AllYards += SubYards;
		auto Filler = [&](int32 R) { for (int32 i = End; i < Start + PerRow; i++) Cell(1 + i - Start, R, T(FString(), CardInk), Paper, HoleW); };
		if (bYards)
		{
			Cell(0, Row, T(Card.Tee.IsEmpty() ? FString(otg::units::DistanceWord()).ToUpper() : Card.Tee.ToUpper(), CardSoft, true, 12), Paper, LabelW);
			for (int32 i = Start; i < End; i++) Cell(1 + i - Start, Row, T(FString::FromInt(Card.Holes[i].Yards), CardSoft, false, 12), Paper, HoleW);
			Filler(Row);
			Cell(SubCol, Row, T(FString::FromInt(SubYards), CardSoft, true, 12), PaperShade, SubW);
			if (bNines) Cell(TotCol, Row, T(bLast ? FString::FromInt(AllYards) : FString(), CardSoft, true, 12), PaperShade, SubW);
			Row++;
		}
		Cell(0, Row, T(TEXT("PAR"), CardInk, true, 13), PaperShade, LabelW);
		for (int32 i = Start; i < End; i++) Cell(1 + i - Start, Row, T(FString::FromInt(Card.Holes[i].Par), CardInk), PaperShade, HoleW);
		for (int32 i = End; i < Start + PerRow; i++) Cell(1 + i - Start, Row, T(FString(), CardInk), PaperShade, HoleW);
		Cell(SubCol, Row, T(FString::FromInt(SubPar), CardInk, true), PaperShade, SubW);
		if (bNines) Cell(TotCol, Row, T(bLast ? FString::FromInt(AllPar) : FString(), CardInk, true), PaperShade, SubW);
		Row++;
		for (int32 k = 0; k < Card.Sides.Num(); k++)
		{
			const FOTGCard::FSide& S = Card.Sides[k];
			const bool bMany = Card.Sides.Num() > 1;
			TSharedRef<SHorizontalBox> Who = SNew(SHorizontalBox);
			if (bMany) Who->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(&Dot).ColorAndOpacity(S.Colour)]];
			Who->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(bMany ? S.Name : FString(TEXT("SCORE")), bMany ? 14 : 13, CardInk, "Bold")];
			Cell(0, Row, Who, Paper, LabelW);
			int32 Sub = 0;
			for (int32 i = Start; i < End; i++)
			{
				const int32 V = S.Scores.IsValidIndex(i) ? S.Scores[i] : -1;
				Cell(1 + i - Start, Row, WithMulls(Mark(V, Card.Holes[i].Par), S.Mulligans.IsValidIndex(i) ? S.Mulligans[i] : 0), Paper, HoleW);
				if (V >= 0) { Sub += V; Totals[k] += V; PlayedPar[k] += Card.Holes[i].Par; }
			}
			Filler(Row);
			Cell(SubCol, Row, T(Sub > 0 ? FString::FromInt(Sub) : FString(), CardInk, true), PaperShade, SubW);
			if (bNines) Cell(TotCol, Row, T(bLast && Totals[k] > 0 ? FString::FromInt(Totals[k]) : FString(), CardInk, true), PaperShade, SubW);
			Row++;
		}
		// (a gap between the nines)
		if (!bLast) { Grid->AddSlot(0, Row)[SNew(SBox).HeightOverride(10)]; Row++; }
	}
	const TSharedRef<SVerticalBox> Ruled = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White).BorderBackgroundColor(Rule).Padding(FMargin(1, 1, 0, 0))[Grid]];
	if (AllMulls) Ruled->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Text(FString::Printf(TEXT("M  mulligan taken (%d in the round)"), AllMulls), 12, Mull, "Bold")];

	// the foot: the totals, the countdown, the choice to skip
	TSharedRef<SVerticalBox> Foot = SNew(SVerticalBox);
	if (Card.Sides.Num() == 1)
	{
		const int32 ToPar = Totals[0] - PlayedPar[0];
		const FString Rel = ToPar == 0 ? FString(TEXT("Even par")) : FString::Printf(TEXT("%+d"), ToPar);
		Foot->AddSlot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("%d strokes  ·  %s"), Totals[0], *Rel), 20, Gold, "Bold")];
	}
	else
	{
		// (each side's colour as a dot by its name, the words in the band's light ink: the players' blue and
		// red as text on the green band couldn't be read)
		for (const FOTGStanding& R : Card.Standings)
			Foot->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
				[SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SImage).Image(&Dot).ColorAndOpacity(R.Colour)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[Text(FString::Printf(TEXT("%s  %s  %s"), *R.Name, *R.Value, *R.Sub), 17, BandText, "Bold")]
			];
		if (!Card.Summary.IsEmpty()) Foot->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(Card.Summary, 15, Gold, "Bold")];
	}
	if (Card.Actions.Num())
	{
		auto Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6)).HAlign(HAlign_Center);
		for (const auto& Action : Card.Actions) Actions->AddSlot()[Button(Action.Key, Action.Value, 13)];
		Foot->AddSlot().AutoHeight().Padding(0, 6)[Actions];
	}
	if (Card.SecondsLeft && !Card.bFinal)
	{
		const TFunction<float()> Left = Card.SecondsLeft;
		Foot->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 0)
		[
			SNew(STextBlock).Font(Font(15, "Bold")).ColorAndOpacity(BandText)
			.Text_Lambda([Left]() { return FText::FromString(FString::Printf(TEXT("Next hole in %d"), FMath::Max(0, FMath::CeilToInt(Left())))); })
		];
		Foot->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([]() { return otg::prefs::SkipScorecard() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([](ECheckBoxState St) { otg::prefs::SetSkipScorecard(St == ECheckBoxState::Checked); })
			[Text(TEXT("Go straight to the next hole from now on (no scorecard)"), 13, Soft)]
		];
	}
	Foot->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Text(Card.bFinal ? TEXT("Enter: back to the menu") : Card.SecondsLeft ? TEXT("Enter: next hole now") : TEXT("Tab: close"), 12, Soft)];

	const FString Heading = Card.bFinal ? Card.Course + TEXT("  ·  Round complete") : Card.Course;
	CardSlot->SetContent(
		SNew(SVerticalBox)
		// the green band, the club's name on it
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder).BorderImage(White).BorderBackgroundColor(Band).Padding(FMargin(24, 12))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Heading.ToUpper(), 22, BandText, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Card.Format.IsEmpty() ? FString(TEXT("Official scorecard")) : Card.Format, 12, Gold)]
			]
		]
		// the paper
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder).BorderImage(White).BorderBackgroundColor(Paper).Padding(FMargin(18, 16))[Ruled]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder).BorderImage(White).BorderBackgroundColor(Band).Padding(FMargin(24, 10))[Foot]
		]);
	// (the checkbox takes the mouse; the rest of the card lets clicks through)
	CardSlot->SetVisibility(EVisibility::SelfHitTestInvisible);
}

void SOTGHud::HideScorecard()
{
	CardSlot->SetVisibility(EVisibility::Collapsed);
}

void SOTGHud::ShowMenu(const TSharedRef<SWidget>& Content)
{
	if (otg::menu::Modern())
	{
		PlayLayer->SetVisibility(EVisibility::Collapsed);
		PauseSlot->SetContent(Content);
		PauseSlot->SetVisibility(EVisibility::Visible);
		return;
	}
	PauseSlot->SetContent(
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.45f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		.Padding(FMargin(24, 24))
		[
			// (taller than the window - the launch monitor's tab, a small screen - it scrolls, its
			// bottom never cut off)
			Box(SNew(SScrollBox) + SScrollBox::Slot()[Content], FMargin(28, 22), Solid)
		]);
	PauseSlot->SetVisibility(EVisibility::Visible);
}

bool SOTGHud::IsMenuShown() const
{
	return PauseSlot->GetVisibility() == EVisibility::Visible;
}

void SOTGHud::ShowVote(const FString& Title, const FString& Small, const TArray<FChoice>& Buttons)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FChoice& O : Buttons)
	{
		TFunction<void()> Pick = O.OnPick;
		Row->AddSlot().AutoWidth().Padding(4, 0)[Button(O.Label, [Pick]() { if (Pick) Pick(); }, 15, O.bOn)];
	}
	VoteSlot->SetContent(Box(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 4)[Text(Title, 19, Ink, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, Buttons.Num() ? 10 : 0)[Text(Small, 13, Soft)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Row],
		FMargin(22, 12), Solid));
	VoteSlot->SetVisibility(EVisibility::SelfHitTestInvisible);
}

void SOTGHud::SetPracticeBar(TSharedPtr<SWidget> Content)
{
	if (!PracticeBarBox) return;
	PracticeBarBox->SetContent(Content.IsValid() ? Content.ToSharedRef() : SNullWidget::NullWidget);
	PracticeBarBox->SetVisibility(Content.IsValid() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
}

void SOTGHud::HideVote()
{
	VoteSlot->SetVisibility(EVisibility::Collapsed);
	VoteSlot->SetContent(SNullWidget::NullWidget);
}

void SOTGHud::ShowChoice(const FString& Title, const FString& Small, const TArray<FChoice>& Options)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FChoice& O : Options)
	{
		TFunction<void()> Pick = O.OnPick;
		Row->AddSlot().AutoWidth().Padding(4, 0)[Button(O.Label, [Pick]() { if (Pick) Pick(); }, 16, O.bOn)];
	}
	ChoiceSlot->SetContent(Box(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 4)[Text(Title, 20, Ink, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 10)[Text(Small, 13, Soft)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Row],
		FMargin(22, 14), Solid));
	ChoiceSlot->SetVisibility(EVisibility::Visible);
}

void SOTGHud::HideChoice()
{
	ChoiceSlot->SetVisibility(EVisibility::Collapsed);
	ChoiceSlot->SetContent(SNullWidget::NullWidget);
}

void SOTGHud::ShowWeatherPanel(bool bShow)
{
	WxPanel->SetVisibility(bShow ? EVisibility::Visible : EVisibility::Collapsed);
}

bool SOTGHud::IsWeatherPanelShown() const
{
	return WxPanel->GetVisibility() == EVisibility::Visible;
}

void SOTGHud::ShowDesigner(bool bShow)
{
	DesignPanel->SetVisibility(bShow ? EVisibility::Visible : EVisibility::Collapsed);
	if (!bShow) DesignPanel->Closed();
}

bool SOTGHud::IsDesignerShown() const
{
	return DesignPanel->GetVisibility() == EVisibility::Visible;
}

void SOTGHud::ShowPerf(bool bShow)
{
	PerfBox->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	PerfShown = -1;
}

bool SOTGHud::IsPerfShown() const
{
	return PerfBox->GetVisibility() != EVisibility::Collapsed;
}

void SOTGHud::ShowShotPanel(bool bShow)
{
	Shots->SetVisibility(bShow ? EVisibility::Visible : EVisibility::Collapsed);
}

bool SOTGHud::IsShotPanelShown() const
{
	return Shots->GetVisibility() == EVisibility::Visible;
}

void SOTGHud::HidePause()
{
	PlayLayer->SetVisibility(EVisibility::SelfHitTestInvisible);
	PauseSlot->SetVisibility(EVisibility::Collapsed);
	PauseSlot->SetContent(SNullWidget::NullWidget);
}
