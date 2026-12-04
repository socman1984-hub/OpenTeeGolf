// See SOTGLoading.h.

#include "UI/SOTGLoading.h"

#include "UI/OTGUi.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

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
}

void SOTGLoading::Construct(const FArguments& Args)
{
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
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 16)[Text(Args._Title, 28, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(12)[SNew(SProgressBar).Percent_Lambda([this]() { return TOptional<float>(Frac); }).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
				[
					SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft)
					.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%s  ·  %d%%"), *Step, FMath::RoundToInt(Frac * 100))); })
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
	return Facts[(FactStart + Step_) % NumFacts];
}

void SOTGLoading::Set(float Fraction, const FString& What)
{
	Frac = FMath::Clamp(Fraction, 0.f, 1.f);
	Step = What;
}
