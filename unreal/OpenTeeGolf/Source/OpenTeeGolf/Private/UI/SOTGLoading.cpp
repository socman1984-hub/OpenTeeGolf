// See SOTGLoading.h.

#include "UI/SOTGLoading.h"

#include "UI/OTGUi.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SLeafWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "MoviePlayer.h"

using namespace otg::ui;

namespace
{
	// A ring with a bright arc going round it, once a second: by the clock, not by frames, so it turns
	// wherever it's drawn - the game's frames or the loading thread's
	class SOTGSpinner : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGSpinner) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(18, 18); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out,
			int32 LayerId, const FWidgetStyle&, bool) const override
		{
			const FVector2f C = FVector2f(Geometry.GetLocalSize()) * 0.5f;
			const float R = FMath::Min(C.X, C.Y) - 2.f;
			auto Arc = [&](float From, float Span, int32 N) {
				TArray<FVector2f> P;
				for (int32 I = 0; I <= N; ++I)
				{
					const float A = From + Span * I / N;
					P.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R);
				}
				return P;
			};
			const float Turn = float(FMath::Fmod(FPlatformTime::Seconds(), 1.0)) * UE_TWO_PI;
			FSlateDrawElement::MakeLines(Out, LayerId, Geometry.ToPaintGeometry(), Arc(0, UE_TWO_PI, 48), ESlateDrawEffect::None, FLinearColor(1, 1, 1, 0.12f), true, 2.5f);
			FSlateDrawElement::MakeLines(Out, LayerId + 1, Geometry.ToPaintGeometry(), Arc(Turn, UE_PI * 0.6f, 16), ESlateDrawEffect::None, FLinearColor(0.3f, 0.75f, 0.4f, 1.f), true, 2.5f);
			return LayerId + 1;
		}
	};
}

namespace
{
	// (golf facts for the wait: one every FactSeconds, from a random start - each checked as fact; the
	// stories behind words told as stories)
	constexpr double FactSeconds = 9.0;
	const TCHAR* const Facts[] = {
		TEXT("St Andrews set the 18-hole round: in 1764 its Old Course went from 22 holes to 18, and the rest of the golfing world followed."),
		TEXT("The Open is the oldest of golf's majors. It was first played in 1860, at Prestwick in Scotland, with eight players."),
		TEXT("Alan Shepard hit golf balls on the Moon in 1971, during Apollo 14, with a 6-iron head fixed to a sample-collecting tool."),
		TEXT("The rules allow at most 14 clubs in the bag. Carry a fifteenth and it costs you strokes."),
		TEXT("The hole is 4.25 inches (108 mm) across - a size fixed by the R&A in 1891, said to come from a drainpipe used to cut the holes at Musselburgh."),
		TEXT("A golf ball must be at least 1.68 inches (42.67 mm) across and weigh no more than 1.62 ounces (45.93 g)."),
		TEXT("Most golf balls have between 300 and 500 dimples. They make the air hug the ball, cutting drag and letting it fly much farther than a smooth one."),
		TEXT("An albatross - three under par on one hole - is far rarer than a hole-in-one."),
		TEXT("A hole-in-one on a par 4 is called a condor: four under par on a single hole."),
		TEXT("The Masters has given its winner a green jacket since 1949. Sam Snead was the first champion to get one."),
		TEXT("Augusta National's 11th, 12th and 13th holes are called Amen Corner, a name the writer Herbert Warren Wind gave them in 1958."),
		TEXT("Edward Stimpson invented the Stimpmeter in 1935 to measure how fast greens are. A ball rolled down its ramp: the feet it rolls is the green's speed."),
		TEXT("The earliest golf balls were leather pouches stuffed with boiled goose feathers. Around 1848 the cheaper, tougher gutta-percha ball took over."),
		TEXT("Tiger Woods won the 2000 U.S. Open at Pebble Beach by 15 strokes, the biggest winning margin in a major championship."),
		TEXT("Jack Nicklaus won 18 professional major championships, still the record."),
		TEXT("The 17th at TPC Sawgrass has an island green, and tens of thousands of balls are fished out of its water every year."),
		TEXT("A well-struck wedge can leave the clubface spinning at around 10,000 rpm. That backspin is what stops it on the green."),
		TEXT("Bobby Jones won all four of the era's big events in 1930 - the U.S. Open, the U.S. Amateur, the Open and the Amateur - then retired at 28."),
		TEXT("Pebble Beach Golf Links opened in 1919. Its 7th hole, barely 100 yards, is one of the most photographed holes in golf."),
		TEXT("A driver's head can be no bigger than 460 cubic centimetres under the rules."),
		TEXT("Golf was played at the 1900 and 1904 Olympics, then left the Games until Rio in 2016."),
		TEXT("The word caddie is thought to come from the French cadet, a younger son - via Scotland, where it meant an errand boy."),
		TEXT("Fore, the warning shout, probably comes from forecaddie: a caddie sent ahead to see where balls landed."),
		TEXT("Annika Sörenstam shot 59 in 2001, the first round under 60 in an LPGA tournament."),
		TEXT("Jim Furyk shot 58 at the 2016 Travelers Championship, the lowest round in PGA Tour history."),
		TEXT("Greens are often cut to around 3 mm, about an eighth of an inch. Lower is faster."),
		TEXT("A ball flies roughly 10% farther in Denver than at sea level: the thinner air drags on it less."),
		TEXT("Old Tom Morris and his son Young Tom both won the Open four times. Young Tom won four in a row from 1868, missing 1871 when it wasn't played."),
		TEXT("Mowing stripes are only light: grass blades pressed one way look lighter from one side and darker from the other."),
		TEXT("George Franklin Grant, a Boston dentist, patented a wooden golf tee in 1899."),
		TEXT("Before tees, golfers built a little mound of wet sand for each drive. Tee boxes once held the sand."),
		TEXT("The Ryder Cup was first played in 1927, the United States against Great Britain. Since 1979 it has been the U.S. against Europe."),
		TEXT("The word birdie is said to come from American slang around 1900, when anything excellent was a bird."),
		TEXT("Gary Player won nine major championships, including the career Grand Slam of all four."),
		TEXT("Bunkers are said to have begun as hollows on the Scottish links where sheep sheltered from the wind and wore away the turf."),
		TEXT("Links courses are built on sandy coastal land - the links - between the sea and the farmland."),
		TEXT("A golf ball's dimple pattern is designed so that it flies the same however it's placed on the tee."),
		TEXT("Launch monitors read a shot by radar or by high-speed cameras: ball speed, launch angle, spin and direction, in a fraction of a second."),
		TEXT("Hale Irwin won the 1990 U.S. Open at 45, the oldest winner in the championship's history."),
		TEXT("On Apollo 14, while Alan Shepard hit golf balls, Edgar Mitchell threw a scoop handle like a javelin."),
	};
	constexpr int32 NumFacts = UE_ARRAY_COUNT(Facts);
	// (now and then, a Chuck Norris "fact" among the real ones: every fourth one shown - jokes, not facts)
	const TCHAR* const ChuckFacts[] = {
		TEXT("Chuck Norris doesn't play through. The group ahead leaves."),
		TEXT("Chuck Norris once hit a hole-in-one on a par 5. The ball was afraid to stop anywhere else."),
		TEXT("Chuck Norris doesn't read greens. Greens read Chuck Norris, and they break the way he wants."),
		TEXT("Chuck Norris's divots are listed as water hazards."),
		TEXT("Chuck Norris never yells fore. Everyone already knows."),
		TEXT("Chuck Norris doesn't need a launch monitor. The ball reports its own numbers to him."),
		TEXT("The dimples on a golf ball are where Chuck Norris tested it."),
		TEXT("Chuck Norris carries 15 clubs. The rules official counted 14 and decided that was close enough."),
		TEXT("Chuck Norris's mulligans count as eagles."),
		TEXT("When Chuck Norris tees off, the fairway moves to where the ball is going."),
		TEXT("Chuck Norris once three-putted. The green was replaced the next morning."),
		TEXT("Chuck Norris doesn't take a drop. The ball comes back out of the water on its own."),
		TEXT("Chuck Norris's backswing is the reason the clocks change twice a year."),
		TEXT("Chuck Norris has never been in a bunker. The bunker has been near Chuck Norris."),
		TEXT("Chuck Norris's handicap is everybody else."),
		TEXT("Chuck Norris shot a 59 once. With one hand. While wearing a cowboy hat."),
		TEXT("Gimmes don't apply to Chuck Norris. He gives them to the hole."),
		TEXT("Chuck Norris's slice is just the ball taking the scenic route back to him."),
	};
	constexpr int32 NumChuckFacts = UE_ARRAY_COUNT(ChuckFacts);
}

void SOTGLoading::Construct(const FArguments& Args)
{
	Title = Args._Title;
	FactStart = FMath::RandRange(0, NumFacts - 1);
	StartedAt = FPlatformTime::Seconds();
	ChildSlot
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.03f, 0.05f, 0.035f, 1.f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(560)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Building the course"), 14, Gold)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 16)
				[
					// (a long course name wraps onto a second line rather than running off the box)
					SNew(STextBlock).Text(FText::FromString(Args._Title)).Font(Font(28, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(12)[SNew(SProgressBar).Percent_Lambda([this]() { return TOptional<float>(Frac); }).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SOTGSpinner)]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft)
						.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%s  ·  %d%%"), *Step, FMath::RoundToInt(Frac * 100))); })
					]
				]
				// a golf fact while it builds, a new one every few seconds
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 40, 0, 4)[Text(TEXT("Did you know?"), 13, Gold, "Bold")]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).MinDesiredHeight(70)
					[
						SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Ink).AutoWrapText(true)
						.Text_Lambda([this]() { return FText::FromString(Fact()); })
					]
				]
			]
		]
	];
}

FString SOTGLoading::Fact() const
{
	const int32 Step_ = int32((FPlatformTime::Seconds() - StartedAt) / FactSeconds);
	if (Step_ % 4 == 3) return ChuckFacts[(FactStart * 7 + Step_ / 4) % NumChuckFacts];
	return Facts[(FactStart + Step_ - Step_ / 4) % NumFacts];
}

void SOTGLoading::Set(float Fraction, const FString& What)
{
	Frac = FMath::Clamp(Fraction, 0.f, 1.f);
	Step = What;
}

int32 SOTGLoading::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out,
	int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	if (DrawnFrame == MAX_uint64) DrawnFrame = GFrameCounter;
	++Paints;
	return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Out, LayerId, Style, bParentEnabled);
}

TSharedRef<SOTGLoading> SOTGLoading::Twin() const
{
	TSharedRef<SOTGLoading> T = SNew(SOTGLoading).Title(Title);
	T->Frac = Frac; T->Step = Step; T->FactStart = FactStart; T->StartedAt = StartedAt;
	return T;
}

void SOTGLoading::WhileBusy(const TFunctionRef<void()>& Work)
{
	IGameMoviePlayer* Player = IsMoviePlayerEnabled() ? GetMoviePlayer() : nullptr;
	if (!Player || !Player->IsInitialized() || Player->IsMovieCurrentlyPlaying() || !FSlateApplication::IsInitialized()) { Work(); return; }
	// (a copy of this screen - a widget is drawn in one window, and this one stays in the game's -
	// gone as soon as the work is done: a click on it doesn't skip anything, there's nothing to skip)
	FLoadingScreenAttributes A;
	const TSharedRef<SOTGLoading> Shown = Twin();
	A.WidgetLoadingScreen = Shown;
	A.bAutoCompleteWhenLoadingCompletes = true;
	A.bMoviesAreSkippable = false;
	A.MinimumLoadingScreenDisplayTime = -1.f;
	// (at the size the game draws it: the movie player knows nothing of the game's UI scale - 1.33 at
	// 1440p, 2 at 4K - so the text shrank and grew each time a step went to it and came back. The scale
	// this one was last drawn at, less Slate's own, which the movie player puts on itself)
	if (DrawnFrame != MAX_uint64)
	{
		const float AppScale = FSlateApplication::Get().GetApplicationScale();
		const float Scale = GetCachedGeometry().Scale / (AppScale > 0.f ? AppScale : 1.f);
		if (Scale > 0.f) Player->SetViewportDPIScale(Scale);
	}
	Player->SetupLoadingScreen(A);
	if (!Player->PlayMovie()) { Work(); return; }
	const double T0 = FPlatformTime::Seconds();
	Work();
	const double Took = FPlatformTime::Seconds() - T0;
	Player->WaitForMovieToFinish();
	if (Took > 1.0) UE_LOG(LogTemp, Display, TEXT("Loading screen: '%s' took %.1f s, the screen drawn %d times meanwhile, at scale %.3f (the game's %.3f)"), *Step, Took, Shown->Paints.Load(), Shown->GetCachedGeometry().Scale, GetCachedGeometry().Scale);
	// (the keys back to the game's view: the loading screen had the focus)
	FSlateApplication::Get().SetAllUserFocusToGameViewport();
}
