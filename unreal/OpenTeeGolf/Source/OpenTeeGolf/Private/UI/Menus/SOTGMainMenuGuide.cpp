// The main menu's How to page (see SOTGMainMenu.h): lessons that walk a player through making a course
// and changing it - the Course builder, the course editor, and the course designer in a round (R).
// Each lesson is a list of steps; the step picked shows what to do, a sketch of the screen it's on
// with the part to look at lit, and (where it helps) a button that opens that screen for real.
// The same guide, with screenshots, is on the website: docs/course-guide.html.
// The last lesson connects the player's own AI assistant to the courses (lib/coursemcp.js, mcp-stdio.js;
// docs/ai-assistant.md): its Copy buttons put the command, the settings and a request on the clipboard,
// written with this computer's own paths.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "Course/OTGCourseSubsystem.h"
#include "App/OTGNetSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "UI/OTGUi.h"
#include "HAL/PlatformApplicationMisc.h"

using namespace otg::ui;

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	const TCHAR* HowToUrl = TEXT("https://socman1984-hub.github.io/BigSplashGolf/course-guide.html");
	const TCHAR* HowToTip = TEXT("How to: press R to open the course designer, and R again to close it");

	// the screens a step can be on, drawn as sketches; a part of one, in 0..1 of its width and height
	enum class EHowToScreen : uint8 { Play, Builder, Editor, Round, Assistant };
	struct FHowToArea { float X0, Y0, X1, Y1; const TCHAR* Label; };
	const TArray<FHowToArea>& HowToAreas(EHowToScreen S)
	{
		static const TArray<FHowToArea> Play = {
			{ 0.02f, 0.03f, 0.98f, 0.11f, TEXT("The tabs") },
			{ 0.02f, 0.15f, 0.33f, 0.97f, TEXT("Courses") },
			{ 0.35f, 0.15f, 0.98f, 0.40f, TEXT("The course picked: Edit this course") },
			{ 0.35f, 0.43f, 0.98f, 0.84f, TEXT("Round, players, game") },
			{ 0.35f, 0.87f, 0.98f, 0.97f, TEXT("Start the round") } };
		static const TArray<FHowToArea> Builder = {
			{ 0.02f, 0.03f, 0.98f, 0.11f, TEXT("The tabs: Course builder") },
			{ 0.02f, 0.15f, 0.69f, 0.97f, TEXT("The map: drag, zoom, click a dot") },
			{ 0.71f, 0.15f, 0.98f, 0.24f, TEXT("Grass and trees") },
			{ 0.71f, 0.27f, 0.98f, 0.39f, TEXT("Find a course") },
			{ 0.71f, 0.42f, 0.98f, 0.70f, TEXT("The course picked") },
			{ 0.71f, 0.73f, 0.98f, 0.97f, TEXT("Being built") } };
		static const TArray<FHowToArea> Editor = {
			{ 0.02f, 0.03f, 0.98f, 0.13f, TEXT("Undo, Hole, Course, Save ...") },
			{ 0.02f, 0.17f, 0.69f, 0.97f, TEXT("The map of the course") },
			{ 0.71f, 0.17f, 0.98f, 0.29f, TEXT("The tabs") },
			{ 0.71f, 0.32f, 0.98f, 0.97f, TEXT("The tab's tools") } };
		static const TArray<FHowToArea> Round = {
			{ 0.03f, 0.10f, 0.36f, 0.20f, TEXT("Grass  Trees  Rocks  Bushes  Bridges  Structures  Ground") },
			{ 0.03f, 0.23f, 0.36f, 0.79f, TEXT("The tab: what a click does, and the settings") },
			{ 0.03f, 0.82f, 0.36f, 0.92f, TEXT("Save for this course") },
			{ 0.40f, 0.10f, 0.97f, 0.92f, TEXT("The course: click on it") } };
		static const TArray<FHowToArea> Assistant = {
			{ 0.04f, 0.06f, 0.96f, 0.30f, TEXT("A terminal, or the app's settings: paste") },
			{ 0.04f, 0.36f, 0.96f, 0.80f, TEXT("Your assistant: ask in your own words") },
			{ 0.04f, 0.84f, 0.96f, 0.95f, TEXT("It asks before it changes anything") } };
		return S == EHowToScreen::Play ? Play : S == EHowToScreen::Builder ? Builder : S == EHowToScreen::Editor ? Editor : S == EHowToScreen::Round ? Round : Assistant;
	}
	const TCHAR* HowToScreenName(EHowToScreen S)
	{
		return S == EHowToScreen::Play ? TEXT("The Play page") : S == EHowToScreen::Builder ? TEXT("The Course builder") : S == EHowToScreen::Editor ? TEXT("The course editor") : S == EHowToScreen::Round ? TEXT("A round, R pressed") : TEXT("Your AI assistant's app");
	}

	// what a step's button does
	enum class EHowToDo : uint8 { None, Builder, Play, Editor, Round, CopyCommand, CopySettings, CopyAsk };
	struct FHowToStep { const TCHAR* Title; const TCHAR* Body; EHowToScreen Screen; int32 Lit; EHowToDo Do = EHowToDo::None; };
	struct FHowToLesson { const TCHAR* Title; const TCHAR* About; TArray<FHowToStep> Steps; };

	const TArray<FHowToLesson>& HowToLessons()
	{
		static const TArray<FHowToLesson> L = {
			{ TEXT("Build a course"), TEXT("Find a real course on the map and put it in the game."), {
				{ TEXT("Open the Course builder"), TEXT("Click Course builder in the tabs at the top of the menu. You need to be online: the course's map comes from OpenStreetMap, and the game downloads the shape of the ground and aerial photos for it."), EHowToScreen::Builder, 0, EHowToDo::Builder },
				{ TEXT("Find the course"), TEXT("Type the course's name or its town under Find a course and press Search. Or drag the map, zoom with the mouse wheel and click a dot: every dot is a golf course someone has mapped. Green with a gold ring: already built. Blue: not built yet. Orange: your search results. A circle with a number is several courses close together: click it to zoom in."), EHowToScreen::Builder, 3 },
				{ TEXT("See what's mapped there"), TEXT("With a course picked, press See what's mapped there. It counts the holes, greens, fairways, tees, bunkers, water and trees, and tells you how complete the map is. If the club has more than one course, it asks which holes to build."), EHowToScreen::Builder, 4 },
				{ TEXT("Name it and build it"), TEXT("The name it will have in the game is filled in for you: change it if you like, then press Build this course. (If another course is already building, the button says Add it to the queue.) Build without looking skips the check."), EHowToScreen::Builder, 4 },
				{ TEXT("Wait, or go and play"), TEXT("The Being built card shows each step and how long it's taking: the download, the building, then getting it ready for the game, about 5 to 20 minutes in all. Two courses can build at once, and they keep going while you play: a message tells you when one is ready. Close the game and the queue carries on next time."), EHowToScreen::Builder, 5 },
				{ TEXT("Play it"), TEXT("When it's ready, press Play it: you're taken to the Play page with the course picked. If parts of the map had to be guessed, the button says Look over its holes instead and opens the course editor, which is the next lesson."), EHowToScreen::Builder, 5 },
			} },
			{ TEXT("Look it over in the editor"), TEXT("Check the holes and fix the shapes on a map of the course."), {
				{ TEXT("Open the course editor"), TEXT("On the Play page, pick the course and press Edit this course under its name. (The Course builder's Look over its holes opens it too.) You can edit any course you built in the game. Or pick one here and open it now: closing the editor brings you back here."), EHowToScreen::Play, 2, EHowToDo::Editor },
				{ TEXT("Find your way around the map"), TEXT("Roll the mouse wheel to zoom and drag to move the map. Hole and Course at the top zoom to fit the hole you're on, or the whole course. The Photo dropdown shows the aerial photo, or Shading to see the ground's hills."), EHowToScreen::Editor, 1 },
				{ TEXT("Check each hole"), TEXT("On the Hole tab, click a hole's number, then set its par and handicap. Each tee color, the aim points of a dogleg, the centre of the green and the pin for each of the four days has a Place button: press it, then click the map where it goes. Spread pins across green places the pins for you. + Add hole and Delete hole are here too."), EHowToScreen::Editor, 3 },
				{ TEXT("Fix the shapes"), TEXT("On the Shapes tab, pick what to draw (green, fairway, bunker, water and more) and click around it on the map. Double-click or press Enter to finish, Backspace to remove the last point, Esc to stop. Click a shape to pick it, then drag its corners, drag the middle of an edge to add a corner, or drag inside it to move it."), EHowToScreen::Editor, 1 },
				{ TEXT("Made a mistake?"), TEXT("Undo at the top takes back the last change, as many times as you like. The line beside the buttons always tells you what clicking the map will do."), EHowToScreen::Editor, 0 },
				{ TEXT("Save it and put it in the game"), TEXT("Save keeps your changes and puts them in the playable course: shapes, holes, trees, tall grass, the ground and mowing in a few seconds. Water, the boundary, penalty areas and a few others need the whole course rebuilt; Save starts that by itself in the background (5 to 15 minutes) and says so, with how long, before it saves. Close asks before you lose anything unsaved."), EHowToScreen::Editor, 0 },
			} },
			{ TEXT("Trees, tall grass and looks"), TEXT("The editor's other tabs: what grows where, and how the course looks."), {
				{ TEXT("Trees"), TEXT("On the Trees tab, Add trees puts a tree where you click, Remove trees removes the ones you click or drag over, and Draw tree area fills an area with woods. Click a tree the game found to remove it or replace it with your own; shift-drag a box to pick several. Review trees in the line of play shows you the trees in the way, one at a time."), EHowToScreen::Editor, 3, EHowToDo::Editor },
				{ TEXT("Forests"), TEXT("Also on the Trees tab: Mark a forest (click inside a group of trees) or Draw a forest, then choose what grows in it and how thick it is. Your changes show up the next time you play the course, with no rebuild needed."), EHowToScreen::Editor, 3 },
				{ TEXT("Tall grass"), TEXT("On the Tall grass tab, Paint tall grass and Rub out work like a brush: hold the mouse button and drag. Grass biomes set what kind of tall grass grows where: Mark a patch (click inside the amber tall grass) or Draw an area, then pick its biome. Make your own biomes with Grass biomes on the Course builder page."), EHowToScreen::Editor, 3 },
				{ TEXT("The course's look"), TEXT("The Course tab has the course's name and location, the green speed, whether the fairways, greens and rough use the game's own even colors or the aerial photo's, the heights of the rough and tall grass, and the mowing patterns."), EHowToScreen::Editor, 2 },
				{ TEXT("Buildings, fences, roads and train tracks"), TEXT("On the Buildings, roads tab, click a building on the map to say what it is (a clubhouse, a house, a shed ...), and the game draws it to match. To add your own, pick what under Add a, then Place it (one click) or Draw it (click each point, double-click to finish). Drag it to move it, and drag a building's round handle to turn it."), EHowToScreen::Editor, 1 },
				{ TEXT("Update the game"), TEXT("Press Save, then play the course: your trees, grass and shapes will be there."), EHowToScreen::Editor, 0 },
			} },
			{ TEXT("Change it in a round"), TEXT("Press R on the course itself and see every change at once."), {
				{ TEXT("Start a round"), TEXT("Pick the course on the Play page and press Start the round. Or pick it here and start now: a message reminds you about R when the round begins."), EHowToScreen::Play, 4, EHowToDo::Round },
				{ TEXT("Press R"), TEXT("The course designer opens on the left, over the course, and every change shows at once. Its tabs are Grass, Trees, Rocks, Bushes, Bridges, Structures, Ground, Deep rough, Water and Flyover. Press R again to close it. (It's turned off in online games, so everyone plays the same course.)"), EHowToScreen::Round, 0 },
				{ TEXT("Grass"), TEXT("The Grass tab sets the texture of each cut of grass, and the plants the rough and tall grass are made of: add a plant, remove one, or change its size, how much of it grows and its color. Show me flies the view to where it grows."), EHowToScreen::Round, 1 },
				{ TEXT("Trees, rocks and bushes"), TEXT("Under Click on the course to, choose Pick one, Add a tree (or rock, or bush) or Take out, then click on the course. For a tree you pick, you can change its species, model, height and leaf color, Move it (then click where it goes), Take it out, or put it back As it was. The sliders below change them all at once."), EHowToScreen::Round, 3 },
				{ TEXT("Bridges and walls"), TEXT("On the Bridges tab, choose Add a bridge, or Add a wall at the water's edge, and click where it goes, then pick what it's made of. Or pick one to change it or take it out."), EHowToScreen::Round, 3 },
				{ TEXT("Buildings, fences, roads and train tracks"), TEXT("On the Structures tab, pick what to put up and click on the course. A building goes up at once: pick its size, turn it, and press Randomize look until you like it (Previous look goes back). For a fence, road or track, click each point it goes through, then Finish. Pick one also works on the buildings the course came with: take one out, or press Make it mine to change it like your own. They're on the course editor's map too."), EHowToScreen::Round, 3 },
				{ TEXT("Shape the ground"), TEXT("On the Ground tab, pick a tool and hold the left mouse button on the course: Raise, Lower, Smooth, Flatten (to where you start), Set height, Roll (gentle swells) and Put back. Mound and Hollow work with one click, and Ramp with two: where it starts and where it ends. A ring shows the brush; the mouse wheel sizes it, Ctrl + wheel sets its strength, and Shift does the opposite. Only on keeps it to one surface. Ctrl+Z undoes a stroke, and the ball plays the new ground at once."), EHowToScreen::Round, 3 },
				{ TEXT("Save for this course"), TEXT("Changes show at once, but they're only kept when you press Save for this course. As saved goes back to your last save; As mapped (or The game's own) goes back to how the course started. The ball hits the trees, rocks, bushes and bridges you add and rolls on the ground you shape, and the course editor shows the trees you changed."), EHowToScreen::Round, 2 },
			} },
			{ TEXT("Let your AI assistant do it"), TEXT("Connect Claude or another AI assistant you already have, and ask it to make a course look like the real one."), {
				{ TEXT("What this is"), TEXT("If you have an AI assistant that takes MCP servers (Claude Code, Claude Desktop, Codex and others), it can work on your courses for you. It looks at a course beside photos of the real one and fixes the trees, tall grass, buildings and water. It runs in its own app, on your own subscription: the game never sees your login, and it costs nothing more than you already pay for the assistant."), EHowToScreen::Assistant, 1 },
				{ TEXT("Connect Claude Code"), TEXT("Press Copy the command, open a terminal (PowerShell or Command Prompt), paste it and press Enter. That's once: Claude Code remembers it. The command is written for this computer, with where the game keeps its courses."), EHowToScreen::Assistant, 0, EHowToDo::CopyCommand },
				{ TEXT("Or Claude Desktop, or another app"), TEXT("Press Copy the settings. In Claude Desktop open Settings, Developer, Edit Config, and paste it into that file (if the file already has an mcpServers part, put the openteegolf entry inside it). Save the file and restart the app. Other apps that start a program for an MCP server take the same three things: the command, its argument and the OTG_COURSES_DIR setting."), EHowToScreen::Assistant, 0, EHowToDo::CopySettings },
				{ TEXT("Approve each change, if you like"), TEXT("Left to itself the assistant changes the course, and you can take any of it back afterwards. To decide each change yourself, open the course in the course editor, go to its AI assistant tab and tick Ask me before each change. The assistant's changes then wait in that tab, each with Apply and Skip, and nothing changes until you say."), EHowToScreen::Editor, 0 },
				{ TEXT("If the course editor is open"), TEXT("It's simplest to close the course editor while the assistant works. If you leave it open it notices what the assistant did: it won't save over that, and its AI assistant tab has Load it again."), EHowToScreen::Editor, 0 },
				{ TEXT("Ask it"), TEXT("Pick a course and press Copy a request, then paste it to your assistant, or ask in your own words: one hole, only the trees, a photo you found. It goes hole by hole and asks before it uses each tool. A whole course is a lot of pictures, so on a smaller plan it may stop partway: what it has done is kept, and you can ask it to carry on from the next hole."), EHowToScreen::Assistant, 1, EHowToDo::CopyAsk },
				{ TEXT("See it in the game"), TEXT("Open the course in the course editor and go to its AI assistant tab. Every change is listed there with why it was made, and ringed on the map: pink for what the assistant added or changed, red where it took something out, so you can tell it from what was there before. Show takes you to one. Press Save to put the changes in the playable course. Or pick the course here and open it now."), EHowToScreen::Play, 2, EHowToDo::Editor },
				{ TEXT("Take it back, or pass it on"), TEXT("Everything the assistant changes is kept as a change set, one for each time it worked on the course. Take back on the editor's AI assistant tab puts the course back as it was before one (or ask the assistant to undo it). When a photo shows something the game can't build yet, it writes that down: ask it for the wish list and paste it in the Big Splash Golf Discord, so the developers know what to add."), EHowToScreen::Assistant, 1 },
			} },
		};
		return L;
	}

	// a sketch of a screen, its part Lit in the accent
	TSharedRef<SWidget> HowToSketch(EHowToScreen S, int32 Lit, float W, float H)
	{
		static const FSlateRoundedBoxBrush Frame(FLinearColor(0.01f, 0.02f, 0.015f, 0.85f), 10.f, FLinearColor(1, 1, 1, 0.16f), 1.f);
		static const FSlateRoundedBoxBrush Course(FLinearColor(0.10f, 0.22f, 0.12f, 1.f), 10.f);
		static const FSlateRoundedBoxBrush Off(FLinearColor(1, 1, 1, 0.06f), 6.f, FLinearColor(1, 1, 1, 0.14f), 1.f);
		static const FSlateRoundedBoxBrush On(FLinearColor(0.40f, 0.86f, 0.48f, 0.30f), 6.f, FLinearColor(0.45f, 0.95f, 0.52f, 1.f), 2.f);
		const TArray<FHowToArea>& A = HowToAreas(S);
		TSharedRef<SOverlay> O = SNew(SOverlay);
		O->AddSlot()[SNew(SBorder).BorderImage(S == EHowToScreen::Round ? &Course : &Frame)];
		auto Add = [&](int32 i) {
			const FHowToArea& R = A[i];
			const bool bOn = i == Lit;
			O->AddSlot().Padding(FMargin(R.X0 * W, R.Y0 * H, (1 - R.X1) * W, (1 - R.Y1) * H))
			[
				SNew(SBorder).BorderImage(bOn ? &On : &Off).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(4)
				[SNew(STextBlock).Font(Font(bOn ? 11 : 10, bOn ? "Bold" : "Regular")).ColorAndOpacity(bOn ? Ink : FLinearColor(1, 1, 1, 0.5f)).WrapTextAt(FMath::Max(20.f, (R.X1 - R.X0) * W - 12)).Justification(ETextJustify::Center).Text(FText::FromString(R.Label))]
			];
		};
		for (int32 i = 0; i < A.Num(); i++) if (i != Lit) Add(i);
		if (A.IsValidIndex(Lit)) Add(Lit);   // (last: on top)
		return SNew(SBox).WidthOverride(W).HeightOverride(H)[O];
	}

	// a paragraph wrapped at a set width (AutoWrapText, inside these buttons and scroll boxes, lays out
	// a frame or more late: lines cut off until something else moves)
	TSharedRef<STextBlock> HowToPara(const FString& S, float W, int32 Size = 14, const FLinearColor& Colour = Soft)
	{
		return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size)).ColorAndOpacity(Colour).WrapTextAt(W);
	}

	// a step's or a lesson's number, in a disc
	TSharedRef<SWidget> HowToDisc(int32 N, bool bOn, int32 Size = 26)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
			[
				SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(bOn ? Accent : FLinearColor(1, 1, 1, 0.12f)).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0)
				[SNew(STextBlock).Font(Font(Size / 2, "Bold")).ColorAndOpacity(bOn ? FLinearColor(0.02f, 0.06f, 0.03f, 1.f) : Ink).Text(FText::AsNumber(N))]
			];
	}
	// What the last lesson's Copy buttons put on the clipboard (empty: no assistant tools in this copy)
	FString AssistantText(UOTGHelperSubsystem* H, EHowToDo What, const FString& CourseName)
	{
		if (What == EHowToDo::CopyAsk) return H ? H->AssistantSetupText(2, CourseName) : FString();
		return H ? H->AssistantSetupText(What == EHowToDo::CopyCommand ? 0 : 1) : FString();
	}
}

void SOTGMainMenu::OpenGuide(int32 Lesson, int32 Step)
{
	GuideNote.Reset();
	GuideLesson = FMath::Clamp(Lesson, 0, HowToLessons().Num() - 1);
	GuideStep = FMath::Clamp(Step, 0, HowToLessons()[GuideLesson].Steps.Num() - 1);
	Page = EPage::Guide;
	Rebuild();
}

void SOTGMainMenu::GuideDo(int32 What)
{
	// (the editor and the designer are an add-on: off, the page that turns it on)
	if ((EHowToDo(What) == EHowToDo::Editor || EHowToDo(What) == EHowToDo::Round) && !otg::addons::On(TEXT("editor"))) { AskForAddOn(TEXT("editor")); return; }
	switch (EHowToDo(What))
	{
	case EHowToDo::Builder: Page = EPage::Build; Rebuild(); break;
	case EHowToDo::Play: Page = EPage::Play; Rebuild(); break;
	case EHowToDo::Editor: if (!GuideCourse.IsEmpty()) OpenEditor(GuideCourse); break;
	case EHowToDo::Round:
		if (GuideCourse.IsEmpty()) break;
		Setup.CourseId = GuideCourse;
		if (UOTGCourseSubsystem* C = Courses()) C->RoundTip = HowToTip;
		Start();
		break;
	case EHowToDo::CopyCommand: case EHowToDo::CopySettings: case EHowToDo::CopyAsk:
	{
		UGameInstance* G = GameInstance();
		const FOTGCourseInfo* I = CourseList.FindByPredicate([&](const FOTGCourseInfo& X) { return X.Id == GuideCourse; });
		const FString T = AssistantText(G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr, EHowToDo(What), I ? I->Name : FString());
		if (T.IsEmpty()) GuideNote = TEXT("This copy of the game has no assistant tools: update the game.");
		else
		{
			FPlatformApplicationMisc::ClipboardCopy(*T);
			GuideNote = EHowToDo(What) == EHowToDo::CopyCommand ? TEXT("Copied. Paste it in a terminal and press Enter.") : EHowToDo(What) == EHowToDo::CopySettings ? TEXT("Copied. Paste it into the app's config file.") : TEXT("Copied. Paste it to your assistant.");
		}
		Rebuild();
		break;
	}
	default: break;
	}
}

TSharedRef<SWidget> SOTGMainMenu::GuidePage()
{
	const TArray<FHowToLesson>& All = HowToLessons();
	GuideLesson = FMath::Clamp(GuideLesson, 0, All.Num() - 1);
	const FHowToLesson& L = All[GuideLesson];
	GuideStep = FMath::Clamp(GuideStep, 0, L.Steps.Num() - 1);
	const FHowToStep& Now = L.Steps[GuideStep];

	// the lessons
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("How to"), 22, Ink, "Bold")];
	List->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[HowToPara(TEXT("Make a real course to play, then change it: in the course editor, in a round with R, or with your own AI assistant."), 318, 13)];
	for (int32 i = 0; i < All.Num(); i++)
	{
		const bool bOn = i == GuideLesson;
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SButton).ButtonStyle(&RowStyle(bOn)).ContentPadding(FMargin(12, 10))
			.OnClicked_Lambda([this, i]() { OpenGuide(i, 0); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[HowToDisc(i + 1, bOn, 30)]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(All[i].Title, 15, Ink, "Bold")]
					+ SVerticalBox::Slot().AutoHeight()[HowToPara(All[i].About, 250, 12)]
				]
			]
		];
	}
	List->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[HowToPara(TEXT("The same guide, with pictures of each step, is on the website."), 318, 12, Dim)];
	List->AddSlot().AutoHeight().HAlign(HAlign_Left)[Ghost(TEXT("Open the course guide"), []() { OpenUrl(HowToUrl); })];

	// the steps: each a row, the one picked open, its words wrapped to the column's width as last laid out
	TSharedRef<SVerticalBox> Steps = SNew(SVerticalBox);
	TSharedRef<SScrollBox> StepScroll = SNew(SScrollBox);
	const TWeakPtr<SScrollBox> WeakScroll = StepScroll;
	for (int32 s = 0; s < L.Steps.Num(); s++)
	{
		const bool bOn = s == GuideStep;
		TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
		Words->AddSlot().AutoHeight()[Text(L.Steps[s].Title, bOn ? 16 : 14, bOn ? Ink : Soft, "Bold")];
		if (bOn) Words->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(STextBlock).Text(FText::FromString(L.Steps[s].Body)).Font(Font(14)).ColorAndOpacity(Ink)
			.WrapTextAt_Lambda([this, WeakScroll]() {
				if (TSharedPtr<SScrollBox> Sc = WeakScroll.Pin())
					if (const float W = Sc->GetCachedGeometry().GetLocalSize().X; W > 200) GuideWrap = W - 84;   // (the disc, the paddings, the scroll bar)
				return GuideWrap > 0 ? GuideWrap : 560.f;
			})
		];
		Steps->AddSlot().AutoHeight().Padding(0, 0, 0, 5)
		[
			SNew(SButton).ButtonStyle(&RowStyle(bOn)).ContentPadding(FMargin(12, bOn ? 12 : 8))
			.OnClicked_Lambda([this, s]() { GuideStep = s; GuideNote.Reset(); Rebuild(); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 12, 0)[HowToDisc(s + 1, bOn)]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Words]
			]
		];
	}

	// the step's button: a screen opened, or a course picked and opened in the editor or played
	TSharedRef<SVerticalBox> Try = SNew(SVerticalBox);
	if (Now.Do == EHowToDo::Builder) Try->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Open the Course builder"), [this]() { GuideDo(int32(EHowToDo::Builder)); }, 14, true)];
	else if (Now.Do == EHowToDo::Play) Try->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Go to the Play page"), [this]() { GuideDo(int32(EHowToDo::Play)); }, 14, true)];
	else if (Now.Do == EHowToDo::CopyCommand) Try->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Copy the command"), [this]() { GuideDo(int32(EHowToDo::CopyCommand)); }, 14, true)];
	else if (Now.Do == EHowToDo::CopySettings) Try->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Copy the settings"), [this]() { GuideDo(int32(EHowToDo::CopySettings)); }, 14, true)];
	else if (Now.Do == EHowToDo::Editor || Now.Do == EHowToDo::Round || Now.Do == EHowToDo::CopyAsk)
	{
		// (the editor: the courses built in the game, which the helper has the sources of)
		TArray<FString> Ids;
		UGameInstance* G = GameInstance();
		UOTGHelperSubsystem* H = G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
		for (const FOTGCourseInfo& I : CourseList)
			if (Now.Do == EHowToDo::Round || (!I.ExportDir.IsEmpty() && H && H->HasSource(I.Id))) Ids.Add(I.Id);
		const bool bOnline = Net() && Net()->InSession();
		if (bOnline && Now.Do != EHowToDo::CopyAsk) Try->AddSlot().AutoHeight()[HowToPara(TEXT("Not while you're in an online game."), 430, 13, Warn)];
		else if (!Ids.Num())
		{
			Try->AddSlot().AutoHeight()[HowToPara(TEXT("No course to edit yet: build one first (lesson 1)."), 430, 13, Gold)];
			Try->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)[Button(TEXT("Open the Course builder"), [this]() { GuideDo(int32(EHowToDo::Builder)); }, 13)];
		}
		else
		{
			if (!Ids.Contains(GuideCourse)) GuideCourse = Ids.Contains(Setup.CourseId) ? Setup.CourseId : Ids[0];
			auto NameOf = [this](const FString& Id) {
				const FOTGCourseInfo* I = CourseList.FindByPredicate([&](const FOTGCourseInfo& X) { return X.Id == Id; });
				return I ? I->Name : Id;
			};
			Try->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Caps(Now.Do == EHowToDo::CopyAsk ? TEXT("The course") : TEXT("Try it on"))];
			Try->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Dropdown(Ids, GuideCourse, NameOf, [this](const FString& Id) { GuideCourse = Id; Rebuild(); }, 13)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[Button(Now.Do == EHowToDo::CopyAsk ? TEXT("Copy a request") : Now.Do == EHowToDo::Editor ? TEXT("Open it in the editor") : TEXT("Start a round on it"), [this, D = Now.Do]() { GuideDo(int32(D)); }, 14, true)]
			];
		}
	}

	if (!GuideNote.IsEmpty()) Try->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[HowToPara(GuideNote, 430, 13, GuideNote.StartsWith(TEXT("Copied")) ? Accent : Warn)];
	StepScroll->AddSlot()[Steps];
	const bool bLastStep = GuideStep == L.Steps.Num() - 1, bLastLesson = GuideLesson == All.Num() - 1;
	const float SW = 440, SH = 250;
	TSharedRef<SWidget> Right = SNew(SBox).WidthOverride(SW)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Caps(FString(TEXT("Where to look: ")) + HowToScreenName(Now.Screen))]
			+ SVerticalBox::Slot().AutoHeight()[HowToSketch(Now.Screen, Now.Lit, SW, SH)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[HowToPara(HowToAreas(Now.Screen).IsValidIndex(Now.Lit) ? FString(TEXT("Lit up: ")) + HowToAreas(Now.Screen)[Now.Lit].Label : FString(), SW, 12, Dim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Try]
			+ SVerticalBox::Slot().FillHeight(1)[SNullWidget::NullWidget]
			// on to the next step (and lesson), or back
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("Step %d of %d"), GuideStep + 1, L.Steps.Num()), 13, Dim)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
				[
					(GuideStep > 0 || GuideLesson > 0) ? StaticCastSharedRef<SWidget>(Button(TEXT("Back"), [this]() {
						if (GuideStep > 0) OpenGuide(GuideLesson, GuideStep - 1);
						else OpenGuide(GuideLesson - 1, HowToLessons()[GuideLesson - 1].Steps.Num() - 1);
					}, 14)) : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					(bLastStep && bLastLesson) ? StaticCastSharedRef<SWidget>(Button(TEXT("Start again"), [this]() { OpenGuide(0, 0); }, 14))
						: StaticCastSharedRef<SWidget>(Button(bLastStep ? TEXT("Next lesson") : TEXT("Next step"), [this, bLastStep]() {
							if (bLastStep) OpenGuide(GuideLesson + 1, 0); else OpenGuide(GuideLesson, GuideStep + 1);
						}, 14, true))
				]
			]
		];

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 18, 0)[SNew(SBox).WidthOverride(360)[Card(List)]]
		+ SHorizontalBox::Slot().FillWidth(1)
		[
			Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Caps(FString::Printf(TEXT("Lesson %d of %d"), GuideLesson + 1, All.Num()), 11, Accent)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)[Text(L.Title, 26, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Para(L.About, 14)]
				+ SVerticalBox::Slot().FillHeight(1)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 22, 0)[StepScroll]
					+ SHorizontalBox::Slot().AutoWidth()[Right]
				])
		];
}

// (testing, -howtotest: every lesson's every step photographed - Saved/Screenshots/howto_<lesson>_<step>.png -
// then quits; -howtotestround: then a round started from lesson 4's button instead, its R tip shown)
void SOTGMainMenu::GuideTest()
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("howtotest"))) return;
	RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		// (each step: opened one tick, photographed the next - a shot is taken at the end of its frame,
		// so the page mustn't change in the same one)
		static int32 Tick = -1;
		const TArray<FHowToLesson>& All = HowToLessons();
		TArray<TPair<int32, int32>> Steps;
		for (int32 l = 0; l < All.Num(); l++) for (int32 k = 0; k < All[l].Steps.Num(); k++) Steps.Emplace(l, k);
		Tick++;
		const int32 N = Tick / 2;
		if (N < Steps.Num())
		{
			if (Tick % 2 == 0) OpenGuide(Steps[N].Key, Steps[N].Value);
			else if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot howto_%d_%d"), GuideLesson + 1, GuideStep + 1));
			return EActiveTimerReturnType::Continue;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("howtotestround"))) { OpenGuide(3, 0); GuideDo(int32(EHowToDo::Round)); }   // (lesson 4: Change it in a round)
		else FPlatformMisc::RequestExit(false, TEXT("howtotest"));
		return EActiveTimerReturnType::Stop;
	}));
}
