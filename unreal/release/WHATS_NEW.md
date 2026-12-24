# What's new in Big Splash Golf for Unreal Engine

The newest version first. The game shows this on its What's new page. make_release.ps1 copies it next to
OpenTeeGolf.exe, and publish_release.py puts each version's part on its GitHub release.
A version's heading is "## <version> - <date>", and its changes are "- " lines under it.

## 0.46.0 - not out yet
- The game has a new name: Big Splash Golf. It was OpenTeeGolf, a name already used elsewhere. Your courses, players, settings and rounds stay where they are, and it updates itself as before. The website and downloads have moved to https://socman1984-hub.github.io/BigSplashGolf/
- The game itself is now under the Mozilla Public License 2.0, which suits a game made with Unreal Engine. The course helper stays under the GNU GPL v3. It's still free and open source.
- Buildings, fences, roads and train tracks of your own. The course designer (R during a round) has a new Structures tab: pick a house, clubhouse, garage, shed, barn, porch or shelter, or shop and click where it goes, or draw a fence (wooden, white picket, chain-link or stone), a road (main road, side street or driveway) or a train track along the course.
- Randomize look: a building's walls, roof, windows, porch and colors change with each press and its size stays as you set it. Pick a style to keep a house to one kind, and Previous look goes back. Its size comes from a list or from your own width, depth and floors, and it can be turned and moved. Type turns a building into another kind where it stands, such as a house into a barn.
- The course editor's Buildings, roads tab does the same on the map, where a building can also take an outline you draw. What you put up in one shows in the other, and is kept when the course is updated from the map and in its earlier versions.
- The ball hits buildings, fences and rails, and bounces and rolls on the roads. Trees where you put something go, and come back if you take it out.
- The wooden fences the Bridges tab made are on the Structures tab now. The ball used to go through them; it hits them now.
- Pick the monitor the course shows on: Settings > Game > Display > Monitor. Choose your projector and the game opens on it every time, instead of on the PC's main screen. The second screen, if you use it, stays off whichever monitor the course is on.
- Stop a round part way and finish it another day. The round is saved after every shot: pick Save and quit in the round's menu, then Resume round at the top of the Play page. The balls, scores, whose turn it is and the weather come back as you left them, and History keeps it as one round.
- One unfinished round is kept at a time. Starting another asks first, and the old one is only replaced once you hit a shot. If the hole you were on has been changed in the meantime, you play it again from the tee. Online rounds, the range, practice and putt-putt aren't saved this way.
- A heatmap of the slopes, on the course and the minimap: blue where it's flat, then green, yellow, orange and red. Press G during a round for the fairway and green, again for the green only, and again to turn it off. On a putt, dots slide downhill too. Settings and the round's menu can keep it to the greens, and set how strong the colors are while you watch.
- The driving range's games show how far to hit it: the yardage is over every boat, balloon, hoop, knock-down structure, green and pin you play to. The one you're aimed at is gold and changes as you turn your aim, and its yardage is beside your club at the top left too.
- A new Add-ons page turns the extra parts of the game on and off: range games and putt-putt, online play, the swing coach, the talking caddie, the commentators, the gamepad, the second screen and course editing. If you've played before, they're all on, as they were. New players start with them off, for a simpler game. Turning one off only hides it: its settings and scores are kept.
- Play with a gamepad: pull the right stick back and push it through to swing. Your power, tempo and path shape the shot. The other buttons aim, change club and more, and can be changed under Settings > Key bindings. Settings > Game > Playing > Stick swing sets how forgiving it is. The main menu still needs a mouse.
- Use your own pictures for the ball, the flag, the grass and the sand. Add-ons > Mods has a button that starts a mod of your own, with a ball and a flag to paint over. To use someone else's, put its folder in the mods folder.
- Pick the clubs you really carry, on the new Players > Clubs page: from a mini driver to 9 woods, hybrids, irons and wedges. Everyone can share one bag, or each player can have their own. The caddie, the range's games and the club keys only use the clubs in it.
- Practice the shots that cost you most. Practice my misses in History, or on the final scorecard, sets up to three of them again, with the same club, aim, lie, pin and weather. You get five tries at each. Practice shot in History does it for any one shot. These tries never count in your history.
- Your landing spread on the minimap: after five measured full swings with a club, an outline shows where your shots with it tend to come down. It's teal, or orange where it overlaps sand, water or out of bounds. The caddie counts it when it suggests a club.
- The commentators judge you by your own level, so a good shot for an average golfer sounds like one. Judge me as, under Settings > Commentary and in the round's menu, goes from a beginner to a tour pro, or uses your handicap.
- The commentators can say something different every round. If you've set up Claude for the caddie, it can write their talk as you play: hole introductions, exchanges between the two and your scores. A model on this computer can write the second commentator's replies. Written by AI chooses how much, or none.
- Broadcast coverage, a new choice under Settings > Game > Camera: long-lens and low greenside cameras, on replays only or on live shots too. Full broadcast adds instant replays and a highlights reel at the end of the round, except online. It's off until you pick it.
- Putts show how far the hole is above or below the ball, and what the putt plays like on the flat: "2 in uphill, plays like 26 ft". The slope grid's lines and the aiming dashes are thinner too.
- Shots land on greens more like real ones. The first bounce always goes forward, then the spin takes hold: about 8,000 rpm checks near its mark, and a wedge at 10,000 rpm or more spins back. Before, an 8,000 rpm shot could jump backward off its first bounce.
- If you don't hit from the middle of the screen, Settings > Game > Camera > Ball on the screen moves the picture left or right to line up with your real ball. The Camera tab in a round's menu has a bar to set it by eye.
- A simpler launch monitor page, showing only what your own monitor needs. The game also learns from your shots what your monitor measures, so the swing coach only goes by numbers it really sends.
- Add your own terrain files in the game: the Course builder page has an Add terrain file button, and says whether each file covers the course you've picked.
- Fixed: a Square Golf Home could read one shot and then stop, with its red lights off and the game saying it isn't ready. The game now sets it ready again after every shot.
- Fixed: courses in Sweden and Finland could come out completely flat, with sea waves washing over the tees and fairways. They were given Norway's height data, which has nothing there. Build such a course again to get its real ground.
- Watching a shot from History no longer stops at that one: Back and Next go through the rest of the round, and H lists every replay on the course. Watch the whole round plays all of it in order.
- Save your best shots from History: each shot has a Save button beside it, and K saves the replay you're watching. The Saved shots page can play all the ones saved on a course, one after another.
- History's list of rounds stays where you scrolled it when you pick one.
- Changing the keys is easier to find: Settings > Key bindings.
- A little faster on courses with wooded hills round them: distant trees hidden behind something are no longer drawn, and the rest get simpler a little sooner.
- Big courses with many lakes and houses load much faster. PGA National took nearly 13 minutes and now takes about 3. The loading bar moves more evenly too.
- Less video memory: about 5.9 GB instead of 7.3 GB on a test course at 1080p and Epic quality. If your card still runs short, or shares its memory with your launch monitor's program, Settings > Game > Display > Video memory lowers it further.
- Courses follow the seasons: broadleaf trees change color through the year, with falling leaves in autumn, except in hot and dry places. You'll see groundskeepers beside the mowers and other golfers on distant fairways. Balls leave a trail in the morning dew, heavy rain leaves puddles, and bunker shots leave footprints and raked sand.
- Swamp ponds have fuller reeds, water grass and duckweed, and they move in the wind.
- Mountains round a course have sharp ridges and real-looking rock, in place of smooth domes with blurry mint-green patches.
- Fixed: faint rings, almost like spirals, in the grass where the fairway meets the green and along some fairway edges. The mowing stripes now fade out where two mowing directions meet.
- Fixed: ponds seen from far off looked like flat white shapes, and distant tall grass could show as gold blobs.
- Fixed: when the map leaves out a hole's bunkers, the course builder finds them in the aerial photo, but it could take cart paths, stream banks and dry grass for sand. It makes far fewer of those mistakes now. Build a course again to use it.
- Fixed: Settings called the graphics quality Custom (mixed) when only the render resolution was different. It names the quality you picked now.
- Fixed: Test and pick in Settings could raise the render resolution to 100% and slow the game down. It keeps yours now, or lowers it.

## 0.45.1 - 21 December 2026
- Fixed: the X key both started the swing meter and opened the round's Camera tab. The Camera tab is on M now, and X is the swing meter's alone. Either can be changed on the Keys page.
- Left out of 0.45.0's notes, spin that doesn't add up: since 0.45.0, when a launch monitor sends back spin and side spin that don't match the total spin and spin axis it sends with them (rēlā's shots curved too far), the ball now flies by the total and axis.

## 0.45.0 - 21 December 2026
- Sloped lies: a ball on a slope plays as if you stood on it. Uphill launches higher and downhill lower; with the ball above your feet it goes left and hooks, below them it goes right and fades (the other way round left-handed), and more so with a lofted club. The line under your lie says what to expect, and the caddie allows for it in the club and the aim. On by default: turn it off with Sloped lies in Settings or the round's menu (it's always on online).
- Online without setting up your router: when you host, the game asks your router to let the other players in by itself (UPnP), and the Online page shows a game code, seven letters and digits, to give them in place of the address. They type it where the address went. If the router can't do it (UPnP turned off, or an internet provider that shares one address between homes), the page says so and forwarding the port by hand works as before.
- A swing without a launch monitor: press X for the swing meter. The first press starts the bar rising, the second sets the power (a gold tick marks what the shot needs; past full is an overswing), and the third, as the marker comes back, is the strike: on the line it flies straight, early it's pushed and sliced, late it's pulled and hooked. It works for putts too. The key can be changed on the Keys page.
- Your practice plan, at the top of the Practice page: from your last ten rounds it shows where you lose the most strokes (off the tee, approach shots, around the green, putting), the numbers behind it, the distance your approaches cost you most from, and a button that starts the practice for each.
- Handicap from your rounds: the Players page shows the handicap your rounds in History work out to, with a button to play off it.
- Course conditions: the ground can play firm or soft. With live weather, rain in the last couple of days leaves it soft (the ball stops sooner) and a dry week leaves it firm (more bounce and run, quicker greens). Settings > Course conditions, and the round's menu, can set it soft, normal or firm every time. The wind box says when the ground is firm or soft, the caddie knows, and online everyone plays the host's ground.
- Highlights: the round's menu and the replays list (H) have a Highlights button that plays the round's five best shots one after another, chosen by strokes gained, hole-outs, long putts, the longest drive and approaches left close. Past rounds on the course have it too.
- A Your own terrain button on the Course builder page: it opens the page where your own GeoTIFF heights (.tif) are added, which the game had no way to open before.
- Your own AI assistant can work on your courses: Claude Code, Claude Desktop and the like connect to the course helper (on your own subscription) and can look at a course from above, compare it with photos of the real one, and plant or take out trees, paint tall grass, lay rocks (a boulder, a rip-rap bank, a stone wall), say what a building is, and change the look. The course editor's new AI assistant tab shows how to connect it, lists every change it made, marked on the map, with Keep or Remove for each, and can hold its changes for you to approve first. What it saw and the game can't build goes on a wish list for the developers.
- Earlier versions of a course: every save keeps the course as it was, in very little space. The course editor's Versions tab lists them with what each changed, marks the differences on the map, and puts an earlier one back or deletes it.
- Course editor: one Save puts everything in the game, saying first how long it will take. Buildings and public roads can be deleted, a pond's penalty area moves and goes with it, and a pond can be natural, clean, or a swamp with scum, reeds and dead trees.
- Scenery for each course's region (parkland, alpine, warm, desert, links or Pacific coast): its turf, planting, rocks and haze, and ponds and creeks planted to match. Under the trees, a forest floor of leaves or needles, roots and young trees; mist that settles in the dips at a morning tee time, dew on the grass, and cloud shadows drifting across the course.
- Turf: four more grasses in the Grass tab (bentgrass, Bermuda, ryegrass and fine fescue), mowing passes and wear shared by the ground and the blades, and old divots and repaired pitch marks. Bunkers get their proper depth and a finish to suit the course, and buildings walls, roofs and windows to suit their use and region, streaked and darkened in the rain.
- Shots leave their mark: a divot from an iron, a pitch mark on the green, a splash of sand from a bunker. The ball has dimples and a shadow under it, tee markers and benches fit the region, and ducks, drifting leaves and distant mowers liven up the course.
- Flight camera: as the ball comes down the camera moves so the ball and the pin are both in the picture. Settings > Camera and the round's new Camera tab (M) set how far behind and how high it follows, which side, how fast and whether it shows the pin, and can replay the last shot with them.
- Picture brightness in Settings > Display and the round's menu (Darker to Brightest), for projectors and bright rooms, and grass no longer turns near black under a grey sky. The grass designer's colors now work on courses colored from the aerial photo.
- Canadian courses are built on Canada's own 1 m lidar, and courses near the border use it first.
- Streams keep to their channels instead of spreading over the banks and onto greens, each tee box goes to the hole it belongs to, mapped bridges are kept, and no tree grows inside a building.
- Fixed: a hole beside an indented course boundary could go missing; an export without the aerial photo failed; a course exported again while the game was open had paths and water floating over the old ground; rela in OpenGolfSim mode didn't follow the club picked in the game; three of the Fast caddie voices wouldn't download.

## 0.44.1 - 18 December 2026
- Fixed: an update could stop over and over with "The update didn't download" and need Try again pressed many times. A dropped connection on one of the big files now picks up again by itself from where it stopped, and the message only comes up if the connection keeps failing.

## 0.44.0 - 18 December 2026
- Commentators: a round on a course can be called like a broadcast, by one voice or two, in a serious, funny or mean mood, on every shot or the highlights only. The hole introduced, a word on where the ball's heading, what came of it and the score when it drops. Two commentators talk to each other and call each other by name, remember your round (the second ball in the water, a run of pars, a birdie after a bogey), sound livelier for an ace, an eagle, a chip-in or a long putt, and name each player as the turn changes. The caddie's model can write a line about your round as you play. On the driving range's games they call each ball and the result. Off as the game comes: Settings has a new Commentary page, and the round's menu has it too.
- The crowd under the commentators: a roar for a hole in one, an eagle, a chip-in or a long putt dropping, applause for a close approach, a birdie or a big drive, "aww" for a lip-out, a groan for the water and a gasp for out of bounds. It can be turned off on its own.
- Caddie voices: a faster voice engine and 19 voices to pick from (with Hear it), on the Caddie page and in the round's menu. A line said before is reused instead of made again.
- The caddie always says where to aim: at the pin, or so many yards left or right of it, from the wind and your own shot shape. Its answer can be shown again after it fades (CADDIE - Show what it said, under the hole box), and the HUD labels the lie, club and caddie rows.
- Gimmes: a third way to putt beside Putt everything and Auto-putt. Putt until the ball stops inside a 2, 3, 4 or 6 ft circle, then the next putt is given. Kept with the round in History and shown online.
- Every putt shows where it's aimed: a dashed line along the green to a marker at the hole's distance, and the HUD says how far left or right of the hole you're aimed. Putt auto-aim (Settings > Help while you play, off as the game comes) starts the aim already turned for the break.
- Garmin R50 (experimental): a launch monitor choice, through the community KG2L Universal R50 Connector sending to this PC on port 921. Not yet tried with a real R50.
- rela set to OpenGolfSim now shows ready and plays its shots on port 921.
- Square Home: the green light comes on for every club, not only with the ball straight in front of the monitor. The game's Square bridge now tells the Home its real clubs (the Omni is as before).
- Your own terrain: in the Course builder or the lost course page, add GeoTIFF heights of your own (latitude/longitude, UTM, the British, Canadian and New Zealand grids and more, in metres or feet), and a build uses them wherever they cover the course, blended into the downloaded heights at their edge.
- Hole numbers: the builder keeps the map's own hole numbers ("7A", "Hole 7"), and two nines mapped with the same numbers are offered as Nine A, Nine B or all 18. In the editor, typing a number another hole has swaps the two, and Earlier / Later move a hole in the round.
- Scenery fitted to each course: the aerial photo, the ground and the trees decide a dry, alpine, warm, links or temperate look. Young trees and scrub along the forest edges, tee signs with the hole and par, 100, 150 and 200 yard posts, rakes by the bunkers, parked carts, weathered wooden bridges, birds circling and hares feeding, cloud shadows, and flags, grass and trees moving in the same gusts.
- Roads fitted to the ground with kerbs, shoulders and road markings, car parks with parked cars, and drives and paths up to the buildings.
- Distant woods are real instanced forests instead of flat strips of trees, and Banff's clubhouse, terrace and grounds are detailed.
- Riverbanks with stones, reeds and sedges, smoother creek banks with no steps, creeks that sit in their banks, and water that ripples and foams round the stones.
- Coastal courses: smooth rock cliffs and wet sand along the shore, no grass on bare faces, and waves that break and wash back.
- Tall grass no longer glares or glows against a low sun.
- Big buildings no longer get towering, pyramid roofs, and a tee the map is missing gets a tee box, so you play off tee instead of rough.
- If the course helper doesn't start, the message gives Windows' reason, with a hint to check the antivirus when access is denied.

## 0.43.1 - 16 December 2026
- Fixed: in 0.43.0 the course's ground drew as a grey checkerboard. The ground's material used more textures than the graphics card allows; it now packs the fairway, green, tee, bunker, path, fringe and road into two.

## 0.43.0 - 16 December 2026
- Games on the driving range (Practice): Target practice (rings round the target greens, 10 for the bullseye, a set number of shots), Closest to the pin and Long drive (players take turns, every ball marked in its player's colour, the best kept), Golf bocce (a par 3 played in ends, on the range or any course's par 3, first to 11, 15 or 21), Knock-down (towers, walls, pyramids, castles and a city block of physics blocks to knock over), Balloon pop, Hoops, Sink the boats (a pond with boats sailing across the range) and Exactly 21. Each card shows a picture of its game, and every game you finish is kept in History's new Range games view.
- Swing coach on the driving range: each shot read for face, path and strike (from club data when your launch monitor gives it, else from the ball's start and curve), the faults ranked by the yards they cost you, eight drills graded ball by ball at three levels, a 12-ball skills test out of 100, your tempo, and Ask the coach or Look at my swing for Claude's view of it.
- The caddie can give its thoughts before each shot without being asked: turn on Before each shot in the round's menu or Settings > Caddie. The answer is worked out the moment the shot is ready, so it's there as you set up, and waits for the hole's flyover to finish.
- The round's menu (Settings) now chooses who the caddie's answers come from (the best there is, Claude, a model on this computer or the game's own words) and turns its voice on or off, mid-round.
- A caddie model on your own computer is much quicker: it runs on the processor, where it answers in seconds, instead of waiting for the graphics card the game is using. Settings > Caddie picks the model that fits your PC (Gemma 4, the larger one on 12 threads and 16 GB of memory or more), downloads it with one button and uses it straight away.
- The caddie is its own part of the screen layout: its club, why, and what you asked, on the course screen, the second screen, both or neither.
- Putt-putt: two more courses of nine holes, Lakeside (water, narrow bridges, a volcano, a mill race) and The gauntlet (a post slalom, a tunnel, a windmill behind a hump, a moat), picked on the Putt-putt card.
- Recreate a lost course: in the Course builder, rebuild a course that's gone from an old aerial photo. Pin a few spots that haven't changed, click each hole's line, and the greens, tees, fairways, bunkers, ponds and trees come from the old photo.
- Distant land: woodland all the way out to 9.6 km and denser near the course, mixed pine, spruce and broadleaf woods on the hills, a treeline and snow on the summits, a forest floor under the trees, rock ledges and ridges on the mountains, and shading along the ridges. Beyond the course, streams, roads and the roofs of valley towns, and the course blends into the land round it without a seam. Clouds sit above the mountains instead of across them.
- Mapped buildings near the course get their own architecture, sit properly on the ground instead of floating, and have their grounds landscaped from the aerial photo: trees and shrubs round them, and their paved and gravel drives and paths kept.
- Tees, greens and fairways have smooth, rounded edges instead of corners, the trees' shadows in the aerial photo no longer show as a dark rim along their edges, and tee grass stays on the tee's flat top instead of running down its bank. Rebuild a course in the Course builder to get these.
- Where the map gives no hole locations, the pins go where a greenkeeper would cut them: well in from the edge, on flat ground away from tiers and banks, and spread front, back, left and right over the days.
- New Zealand courses are built on the national 1 m lidar.
- Putts skid before they roll, as a struck putt does, so a putt hit for 4 m goes about 4 m instead of running nearly twice as far. The slope grid's colours read like a real green (red from 4%), and its dots move at a calmer pace.
- O watches the hole's flyover again. The round's menu has a tick box for the keys along the bottom, and scrolls on small screens.
- The Ground tab has an overhead view, straight down over the ground (W A S D to slide across, Q and E lower and higher), for shaping a bunker or hollow from above.
- The minimap's Front / Pin / Back line always fits, with the numbers beside their marks on the map.
- The Mevo+ live view keeps its shape, centred with its guide box.
- A log of everything that connects on port 921 (Saved\Logs\port921-log.txt), to send if a connector says it's connected but no shots come through.
- Every fourth "Did you know?" on the loading screen is a Chuck Norris golf fact.

## 0.42.1 - 14 December 2026
- Fixed: on some PCs the scenery and updates wouldn't download, and Download the scenery and Check for updates did nothing ("the release's file list didn't download"). The game now carries its own list of trusted certificates instead of relying on the ones Windows happens to have, and if GitHub can't be asked about updates, missing scenery still downloads.

## 0.42.0 - 13 December 2026
- Hole flyovers: each hole starts with a flyover from tee to green, low over the ground (Enter skips it). Settings picks the flyover, a view from above or straight to the ball, and the course designer's new Flyover tab lets you set up a hole's own flyover from camera views you place.
- A Menu button in the round (or Esc): watch the flyover again, finish the hole (what it would likely take, plus a penalty stroke), skip a hole, go to any hole, see the scorecard, or quit. Online, skipping or changing hole asks everyone first. Click a player's name to make it their turn.
- Practice on a course: any hole, nothing scored, the ball dropped anywhere you click on the course or minimap, then every shot from that spot or played on from where it finishes.
- Houses round the course: where OpenStreetMap has no buildings, the homes come from Overture Maps' outlines, many with their real heights. Big and L-shaped homes are built along their own outline instead of standing as plain blocks, and every house gets its own roof (shingles in eight colours, metal, terracotta, cedar shakes, flat roofs), wall colour, trim, shutters, front door and one of six garage doors, all varied along the street.
- Swimming pools: found in the map and the aerial photo, and dug into the ground with tiled walls and floor, water, a stone coping and a paved deck. A ball in a pool on the course is in the water; in a garden's pool it's out of bounds. Rebuild a course in the Course builder to get its pools.
- The second screen: lock a part in place, parts snap to edges and each other and never pile up, and a menu ticks each part on or off and tidies them up. New parts: the last shot traced from the side and above, this round's shots, the scorecard, round stats and strokes gained, the hole and the course in your past rounds, and your averages with the club in hand.
- Swing replay with any launch monitor: pick a webcam (or the Mevo+'s own camera) and each swing is cut out and kept to watch again, slowed or a frame at a time.
- Course designer: a Water tab to grow lily pads, cattails and reeds and choose each pond's edge (wet mud, grassy bank, sandy beach, stones) and bottom, and a Deep rough tab to paint deep rough onto the rough or rub it back out.
- Course defaults: set up a course's grass as you like it (the turf, sand, rough and tall grass), then Save as course defaults in the grass designer, and every new course starts with it. Clear defaults goes back to the game's own.
- The minimap gives the distance to the front and back of the green as well as the pin.
- The course list shows a photo of each course or its club's logo, fills in at once, and has Large, Compact and List views.
- Collars round the greens are an even, smooth band, and pond banks are a dark wet edge with the bottom fading out as the water deepens.
- New courses' rough comes in the right green instead of dark.
- Course builder: map data comes from the game's own map tiles round the world's golf courses, so building no longer waits on busy public map servers; a failed aerial photo no longer stops a build, and a course whose boundary is in several parts keeps all its holes.
- If the scenery download is missing, the menu says so and one button fetches it, instead of courses loading bare.
- Updates download several files at once, so big updates start much sooner.
- Simple graphics no longer draws the sea over the land.

## 0.41.0 - 11 December 2026
- Virtual caddie: a club suggested for every shot, from your own recorded distances and how you're hitting it today, shown under the club in a round. Ask the caddie questions out loud (hold a key, or say "Hey Caddie") and it answers by voice, using Claude, a free local model through Ollama, or the game's own plain advice. Settings > Caddie sets it up step by step, or turns it off.
- A second screen: send the shot data, minimap, hole, wind, standings and a launch monitor card to a window on another monitor, and drag each where you like on it. Each part can show on the course screen, the second screen, both or neither (Settings > Screen layout).
- Shape the ground during a round: the course designer (R) has a new Ground tab to raise, lower, smooth, flatten, roll and put back the ground with a brush, add mounds, hollows and ramps, and undo or redo. The ball plays the new ground straight away, the grass, trees, flag and tees follow it, and it's saved with the course. Bare ground clears the grass and everything standing on it.
- Share a course: Share this course on the Play page writes a small file (about 320 KB) for a friend, and Load shared builds it on their PC with your changes on top. Delete a course from the Play page too.
- Club boost (Settings, off or +3% to +25% ball speed). History keeps the launch monitor's own numbers, and online everyone sees who has it on and accepts it or leaves.
- Lies matter more with long clubs: a driver, fairway wood or long iron loses more speed from rough, sand and tall grass than a short iron, and a hybrid only half as much as the iron it replaces. The HUD's lie line shows the figure for the club in hand, and the caddie counts it.
- Replays (H) now include every shot of past rounds on the course, with date, round and player filters. Watch a whole round or list in order, step with Back and Next, or let it play on by itself.
- History: export your rounds as every shot (CSV), scorecards (CSV) or everything (JSON).
- ProTee VX (experimental): a new launch monitor choice for shots sent by the community VX Connector. It hasn't been tried with a real VX yet; reports welcome.
- A launch monitor log for the Garmin R10, Square Golf and FRP devices (Saved\Logs\bridge-log.txt), to send if the monitor connects but no shots come through.
- Storms and rain: you can see the course again. The haze is lighter, wet turf no longer turns navy, and the light under heavy cloud shows the grass green.
- The turf and rough: a rough that looks like rough, with thin, still blades in soft patches and no smearing as the camera moves; olive fairways and greens; tall grass a natural straw; tan bunker sand again.
- Mowing stripes run one way across each whole fairway, green and tee, instead of breaking where another hole is nearer.
- Pins go where the map has them, when a course's map marks them.
- The minimap and the photos in the menu and editor have richer, more even summer colours.
- Course builder: choose what to build by dragging a box on the aerial photo, neighbouring courses included, and how far the distant land reaches. Shapes the map leaves out are traced from the photo for you to check, the clearest aerial photo is picked for you (choose another if you like), and Denmark and Australia have detailed lidar ground. If the course helper can't start, it now says why.
- Course editor: trace a shape by dragging a loose loop round it in the photo, or scribble over part of it, and the tracing view (T) makes greens, fairways, sand and water stand out. Right-click a corner to remove it. Other holes' tees show too.
- Settings are tidier: Display, Sound, Playing, Screen layout and Updates and files, each on its own page. Sound picks the speakers and the microphone the caddie listens on.
- A warning on start when your NVIDIA driver is old enough to close the game while it loads, with a link to update it.
- Fixed: a crash going back to the menu; a ball stuck on a tree top or a roof holding up the round.
- Drives run out a yard or two less on the fairway.

## 0.40.0 - 6 December 2026
- Round history: every round you play is kept, shot by shot. The menu's new History tab shows each round's scorecard, stats, strokes gained for each part of your game, and every hole's shots drawn over the aerial photo. Pick a player to see their trends: a handicap-like index, score, putts, greens, fairways and driving over time, club gapping, best and hardest holes, and personal bests. It shows how much space the rounds take, and you can delete any of them.
- With a launch monitor, each shot's ball and club data (ball speed, launch, spin, club speed and the rest) is kept with it and shown in History, and a table gives your averages with every club. Tick Full swings only to leave out chips and pitches.
- Watch a shot again: V replays your last shot at full, half or quarter speed, and K saves it. In a round, H lists the round's shots and the ones saved on that course. Online, you can show a replay to everyone: it plays if they all say yes. The menu's Saved shots page lists your saved shots to watch again on the course.
- Screen layout: in Settings, or the I panel during a round, put the hole info, wind, standings, minimap and shot data in any corner or edge, or hide them. The wind now shows at the top middle and reads headwind, tailwind, left to right or right to left.
- The menu's tabs are grouped into six: Play, Practice, Course builder, Players, Settings and Help.
- Square Golf: the Square now follows the club you pick in the game, instead of staying on the club it connected with.
- Play a round goes straight to the loading page instead of sitting for several seconds first, and a spinner keeps turning while the course is built.
- New asphalt on car parks and cart paths, and every parking bay has its white lines, empty ones too.
- Fuller rough with no bare patches, right up to the first cut, and it still looks like rough far down the hole. The first cut has its own short blades.
- Bunkers have round, natural edges, the collars round the greens a smooth one, and no dark line or pale lip shows where a green meets its collar.
- Ponds have smooth shorelines with no pale blocks under the water by the shore, and calmer water. A creek mapped in pieces is joined up across the gaps, and two ponds side by side no longer have a creek between them.
- Fixed: pressing ; could leave you stuck in a frozen free view with no keys working.
- Course editor: cart paths can be picked, moved and reshaped. Auto-align moves the shapes, and the aerial photo, to line up with what's in the photo, and Restore puts them back. Find car parks outlines paved lots the map is missing. Each surface can take the aerial photo's colours or the game's, and moving a bunker fills in its old hollow.

## 0.39.1 - 4 December 2026
- Fixed: after updating to 0.39.0 the fairways, cart paths and some other ground showed a grey and white checkerboard instead of grass.
- The tee boxes, fairways, greens, collars and bunkers have their own new turf and sand.
- A fairway's mowing stripes run one way along its whole length again, instead of changing direction partway down, and they're a little lighter. A course you changed in the course editor in 0.39.0 gets this the next time you save it there.
- The free camera stops 1.5 m above the ground, so you can't sink it into the grass.

## 0.39.0 - 4 December 2026
- Mix your own turf: in the course editor's new Grass tab, pick the grass for the tee boxes, fairways, greens, rough and tall grass from pictures of every grass the game has, then tick Mix in under up to two more to blend them in, in natural patches about 20 m across. Sliders set how much of each, and a preview above the list shows the ground as you'd see it in a round, with the mix in its patches (drag to move, mouse wheel to look from higher or lower).
- 28 new grasses to choose from, 45 in all.
- The grass on the ground no longer shows a repeating pattern, near or far, and has soft lighter and darker patches like real turf.
- Out of bounds or in the water, you choose: replay from where you hit, or take a drop. Out of bounds, the drop is near where the ball went out; in the water, where it went in. Both cost one stroke. (Not in online games.)
- Settings > Green speed: play each course's own green speed, or set one from 7 to 13 for every course.
- Every pond now has the new water, with calm ripples and a smooth edge where it meets the bank. The sea stays calmer as it reaches the shore.
- A tee that a map puts in a pond or creek moves to the nearest dry ground.
- The loading screen stays up until the first view has fully loaded, so the hole no longer appears with blurry textures or missing grass, and it shows a golf fact while you wait.
- Course editor: Save now puts your changes in the game straight away, only the parts you changed, and choosing no mowing stripes now turns them off.
- Courses keep tees and bunkers that sit just outside the course's mapped boundary when its holes use them (Pebble Beach's holes 1, 7 and 17 had lost their tees), and car parks show up on more courses.
- The flight camera follows the ball more smoothly, and the shot data settings open with I.

## 0.38.0 - 30 November 2026
- Stuck in the bushes? Press U for an unplayable lie: one stroke, and the ball is dropped within two club lengths, no nearer the hole, on clear ground away from the bushes. If there's nowhere clear that close, it goes back along the line from the hole, or failing that to where you played the last shot from. (Not in online games yet.)
- A ball sitting in or against a bush can always be hit out: the bush it's in no longer soaks up the shot.
- Bushes in the way while you line up a shot now fade like the trees do, and both are less see-through than before. In Settings, Plants in the way turns this on or off and sets how see-through they are.
- The flight camera sets off after the ball just after it peaks, instead of waiting until it's well on its way down, and follows a little to one side, the side the ball curves to, so the tracer no longer runs straight down the middle of the picture.
- New water for the sea and the biggest ponds: detailed waves that run out to the horizon, gentle ripples on the ponds following their own shapes, and surf along the coast. Creeks and smaller ponds keep the water they had.
- Online: the Online page shows your address over the internet as well as on your home network, with the port, so players outside your home can join (forward the TCP port to this PC on your router).

## 0.37.0 - 30 November 2026
- How to: a new menu tab that walks you through building a course and changing it later, in four short lessons: build a course on the Course builder page, look it over in the editor (holes, tees, pins and shapes), set its trees, tall grass and looks, and change it during a round with the course designer (R). Each step shows a sketch of the screen with the part to look at lit up, and buttons open the real page, so you can try each step as you read it.
- Try it on a course: pick one of your courses and open it in the editor, or start a round on it. A few seconds into that round a message reminds you to press R for the course designer.
- The Course builder's Find a course box has a How to build one button that opens the first lesson.
- The website has a new course guide with the same lessons in more detail, with pictures of each screen.

## 0.36.0 - 30 November 2026
- Simple (cartoon) graphics, a new graphics quality for slow PCs and laptops: the course in flat, bright colours with a thin dark outline, keeping the mowing stripes, round cartoon trees and pines made of cones, bushes as blobs, grey rocks, still blue water and a clear sky. It needs a quarter or less of the graphics card's work of the usual look and runs in DirectX 11. The trees are exactly the ones the ball hits. Pick it in Settings, or let Pick for this PC choose it on a slow graphics card.
- The ball meets bushes and rocks: thick bushes catch it and slow it hard, a rolling ball stops within a metre or so of one, and rocks are hard and lively, so a ball landing on one kicks off.
- Walls at the water's edge: where a green, collar or tee comes close to a pond, or round an island green, a stone or timber wall holds the edge. A ball from the water bounces off it, and one rolling off the turf goes over and in. On the designer's Bridges tab pick stone, wood or no walls, add a wall along a pond's edge between two clicks, or pick any wall to change it or take it out; the picked wall is marked in gold.
- Every hole's flag and cup stands on the course, and every tee has a pair of markers in its colour. In calm air the flag hangs beside the pole in folds, flying out flatter as the wind rises.
- Course designer: Move a tree, rock or bush by clicking Move, then where it goes.
- Bushes are seen as far off as the trees, so distant woods no longer stand bare between their trunks.
- The sun is in place the moment a new hole comes up, instead of the shadows sweeping round.
- The rough's edge round the greens is a smooth curve instead of small steps. A course you built before gets it when you put it in the game again.
- The wind box's arrow turns with the camera, so it stays right in the free view, and the auto-putt circle turns green as soon as the ball rolls inside it.

## 0.35.0 - 29 November 2026
- Real ground under courses outside the US: courses in the Netherlands, England, Scotland, France, Flanders, North Rhine-Westphalia, Norway and Canada are built on 1 m lidar from each country's own survey, and courses in Japan on a 5 m model, instead of coarse worldwide elevation. Flat courses show their real mounds, bunkers, ditches and dykes instead of made-up bumps. A course you built before gets it when you build it again on the Course builder page.
- A new sky: Ultra Dynamic Sky's sun, clouds, fog and lightning, with its own rain, wet surfaces, haze, and the sound of rain, wind and thunder. The sun stands where the real one does at the course's time of day.
- A ball hidden in the rough or long grass has an outline round it. Settings > Ball in long grass picks the outline, the tag or nothing.
- Keys: a new Settings page to choose your own keys. Each action in a round gets two keys (click one, then press a key), it warns you when a key does two things, and one click puts the game's own keys back. Esc always opens the menu.
- The rough rises out of the first cut, from a third of its height at the edge to full height a metre and a half out, instead of standing along it like a wall.
- No more grass growing up through bridges, and the tall grass no longer spreads over the tee boxes.
- Two ponds close together at different levels are joined by a creek where the ground dips between them, instead of a dry hole with the upper pond's water hanging in the air over it.

## 0.34.0 - 29 November 2026
- Metric or imperial: Settings has a Units choice. Imperial shows yards, feet, mph and °F; Metric shows metres, km/h and °C. Every screen switches together, at once: the hole and the pin, the minimap, the shot data, the wind and weather, the scorecard, the putt circle, the driving range and the menus.

## 0.33.0 - 28 November 2026
- Bushes fill in under the trees wherever they stand together, in forests and copses, so the woods look full. They never grow on the fairways, greens, tees, sand, paths or water.
- Course designer (R in a round): its tabs are now Grass, Trees, Rocks, Bushes and Bridges. On Bushes you can click a bush to make it bigger or smaller, draw it as another shrub or take it out, add bushes where you click, and turn them all on or off, pick their look, size and how many.
- Pick each surface's grass texture: the grass designer's Grass textures has a dropdown for the fairways, tees, greens, collars, first cut, rough and tall grass, from the Fab grass surfaces in the game. You see it at once, and Save for this course keeps it.
- The turf is sharper up close: one crisp grass texture near you, instead of two layered over each other.
- The first cut is smooth mown turf, with no speckled strip of short blades along every fairway.
- The fairways, tees and greens have a new cut-grass texture.
- Ground mist: a thin layer over the hole at dawn, a little at dusk, more in still, damp air, in fog and in rain, torn up by the wind. The weather panel (L) has a Ground mist setting: none, light, as the weather has it, or heavy.
- Mountains on the horizon only where the real land round a course rises into a range, about as high as it really is. Flat country has none. The driving range has its own mountains with clouds round them.
- A tag shows where your ball is when it's hidden in the rough, deep rough or heather.
- The ball stays put in the deep rough and heather on a slope, instead of rolling on down the hill.
- Shot data (D): move each number Up or Down to show them in your own order.
- Chips and pitches: the camera following the ball keeps the bottom of the flag in the picture.
- The fairways and greens no longer glare with the sky when you look along them, and there's no pale ring round the greens.
- Low and Medium shadow quality: no more patches of missing shadows on a wooded course in full sun.

## 0.32.0 - 28 November 2026
- Playing with others: everyone's name is listed at the top left, in order of play, with their strokes on the hole. Whoever is up to hit is outlined in gold and marked UP.
- The camera on a full shot: it stays where you hit from and tilts up to watch the ball climb, then, once the ball is on its way down, goes after it from behind along its flight.
- The shot tracer stops where the ball lands and fades away, and there's none for shots from close to the green, where it only got in the way.
- Minimap: pointing at it no longer covers the hole with distances. They show in the bar under the map (how far, how far on to the pin, and what's there), and the map's own labels are for where you clicked to aim.
- Ponds have a smooth, rounded shoreline, without square teeth along the water's edge, and the grass grows right down to the water instead of stopping short of a bare strip.

## 0.31.0 - 28 November 2026
- The ground under the rough looks like real ground close up: moss, soil and twigs between the blades, instead of a bright, wavy pattern.
- The deep rough is a green a little greyer than the rough, no longer a pale straw-coloured patch beside it.
- No more blocky, checkered shadows across tees and fairways when the sun is low.
- The windows on the houses no longer seem to blink or sparkle from a distance.
- Course editor, Buildings: what a building is (house, clubhouse, barn ...) is a dropdown, and The game's guess says what the game thinks it is.
- Course editor: plants, a forest's Planted out, the tree species and the shot data's items are dropdowns and tick boxes instead of buttons that change when you click them.
- Settings: Graphics quality shows Custom (mixed) when its parts are set to different levels.
- The frame-rate bar (P) shows where the camera is, so a screenshot with it on says exactly where something was.
- Courses put in the game from now on (or again, with Put in the game (full)) get a cleaner fairway map, and the first cut grows all the way along the fairways.

## 0.30.0 - 27 November 2026
- The scorecard looks like a club's own card: each hole's yardage from your tees, par and your score, birdies circled and bogeys boxed, Out, In and Total. After each hole it counts down to the next.
- Go straight to the next hole: tick the box on the scorecard, or turn it on in Settings (Between holes), and the card no longer stops you after each hole. Tab still shows it any time.
- The ball stops sooner on sloping fairways: as it slows it settles into the grass, so a wedge onto a bank no longer creeps back down for ages. Each cut holds it a little more, from the fringe to the deep rough.
- The minimap zooms in as you get closer to the hole, and its + and - buttons (or the mouse wheel) zoom in or out further.
- Auto-putt's circle has thicker dashes, and turns green when your ball stops inside it.
- The rough looks deeper: its blades shade each other and the ground, darker down among the roots, and the same for the rough's tufts and the tall grass.
- No more grass poking up through the sand in the bunkers.
- Tees, fairways and greens with the game's colours no longer show what was in the aerial photo (parked carts, straw-coloured rough along the edges), and their mowing stripes run one way across each one instead of turning partway. To see these on a course you already have, open it in the course editor and use Put in the game (full).
- Ponds and creeks are a dark olive green from above, not black.
- Every choice in the course editor and the grass biome studio is now a dropdown list showing all the options, and on/off settings are tick boxes.
- Trees and rocks designer (R in a round): a tree you pick shows the forest it belongs to, with a button to pick that forest.
- Settings: Graphics quality shows Custom (mixed) when its parts are set to different levels.

## 0.29.1 - 27 November 2026
- Fixed: the rough took no sunlight, so from high up or far off it showed as a dark navy blue, with a bright line where the course met the land round it.

## 0.29.0 - 27 November 2026
- Online games: play a round with friends on other computers from the new Online page. One of you hosts the Play page's course and round; the others join with the host's address (on the same network, or over the internet with TCP port 7787 forwarded on the host's router). You all need the same version of the game.
- Anyone without the course gets it from the host, only the files they don't already have. If yours is a different version of it, you choose: keep yours and save the host's beside it as a copy, or overwrite yours.
- Online, take turns and watch each other's shots, or everyone plays at once with all the balls and tracers on screen; nobody goes on to the next hole until everyone has finished it. The host's weather is everyone's, and nobody can change the course during an online game.
- Rapsodo MLM2PRO: a new choice in the Launch monitor panel, through the free MLM2PRO Connector. Set it up as its own instructions say, and in the Connector send to this PC, port 921. Putts still come from the game.
- Course editor, Tall grass: Mark a patch - click a patch of tall grass (found in the photo or painted) and it becomes an area of the grass biome picked, traced round its edge.
- Course editor, Trees: pick trees yourself for a forest (shift-click them or shift-drag a box), join one forest to another with Join another forest to it, and Go to it to see a forest whole.
- In a round (R), Trees and rocks: Go to it flies the free view to see the forests picked.
- Course editor: Save and Close show a list of exactly what you've changed since it was last saved, to confirm, with Save and close, Close without saving or Keep editing.
- In a round (R), Bridges: click one end, then the other, and pick its shape (flat or arched), rails, look (wood, stone or white) and width. Pick one later to change it or take it out. The ball plays off its deck and bounces off its rails.
- Rain falls round wherever you're looking, the free view too. Heavy rain and storms bring a grey mist, and heavy rain takes a little carry off the ball (about 5 yards off a 240-yard drive in a storm).
- Grass biome studio: each grass has a checkbox to grow it, and folds away under +/- (Fold all closes them). A forest's How many goes up to 10 times as many trees.
- The rough looks smoother from far off, without a faint repeating grid over the deep rough.
- Building a course: the OpenStreetMap servers are timed and the quickest is asked first, so a busy server slows a build less.

## 0.28.0 - 26 November 2026
- Auto-putt: on the Play page, Game > Putting > Auto-putt. Once your ball stops on the green the hole's done: 1 putt from inside the circle round the hole (6, 10, 15 or 20 ft, painted on the green), 2 from further away.
- Updates as the game starts: if there's a new version the game asks first. Update now downloads it with its progress shown, then installs it and starts the new version; Not now plays this one.
- The flight camera follows behind the ball again as it did before 0.27, and on the ball's way down it turns toward the pin so the flag stays in view as it lands and rolls.
- Trees in the way while you line up a shot are see-through now instead of hidden (their shadows stay). The ball still hits them.
- The grass biome studio's preview no longer washes out pale when you show one grass alone or fly up high.
- Mevo+: a swing it saw but couldn't read shows a message in the round, so you know to hit again.

## 0.27.0 - 26 November 2026
- New ball physics from the latest OpenFairway: the flight is fitted to tour averages, launch-monitor shots and a trajectory calculator (carries within about a yard of the calculator), landings on grass read each impact's angle and backspin, and the roll-out is fitted to real launch-monitor roll. A topped shot runs along the ground the way it really does.
- A TV-style camera: it follows the ball up, then holds its height as the ball comes down, so the fairway, the green and the hole stay in view as it lands. Once the ball is rolling the camera glides down behind it, with the hole in view when it's close.
- Lining up a shot among trees: the trees right in front of you, between the camera and about 40 m along your aim, are hidden so you can see where you're aiming. They come back as you swing, and the ball still hits them.
- Grass biomes: every grass is listed with a picture of it beside its name (ticked if the biome uses it). Click a picture to see that grass alone in the 3D preview.
- In a round (R), Trees and rocks: pick one or more of the course's forests, see them outlined on the course, and make them thicker or thinner, bigger or smaller, or plant them with one of your forests.
- In a round (R), Grass: choose which grass biome the course's tall grass grows, and each area you drew in the course editor.

## 0.26.2 - 25 November 2026
- rēlā: a new choice in the Launch monitor panel. rēlā (docs.rela.golf) connects many launch monitors, such as SkyTrak, GC2, FlightScope, Nova, Mevo+, R10 and Square. In rēlā, under Settings > Simulator Connection, send to this PC (127.0.0.1) and port 921.

## 0.26.1 - 25 November 2026
- New course is now called Course builder. A course already in the game is edited from the Play page: pick it, then Edit this course. Update its map data is there too.
- The Course builder no longer looks up what's mapped as soon as you pick a course: press See what's mapped there, and a moving bar shows it's working.
- Grass biomes: each kind has a checkbox and stays in its place in the list when turned on or off. Each is folded to one line until you open it (+), or use Open all and Fold all.
- Grass biomes and forests: fly round the preview with W A S D, Q / E down and up, the right mouse button to look and Shift to go faster. The camera no longer goes under the grass.
- The course editor's choices of grass biome and forest are dropdown lists.
- The sea mist draws properly again instead of with a plain stand-in material.

## 0.26.0 - 25 November 2026
- Mevo+ live view in the game: the Launch monitor panel shows the Mevo+ camera, with the "ball here" guide, to help you line up the ball. It works whether or not the Mevo+ is armed.
- Mevo+ fast shots (Launch monitor setup, off by default): full swings take off sooner. The ball starts from the radar's first reading and waits a moment for the measured spin (0.7 s unless you change it, from 0.6 to 3 s).
- The shot data shows both of the Mevo+'s spin readings, the first estimate and the final one.
- Full swings always use the Mevo+'s net and simulator mode, which reads spin on every shot and finishes sooner. The setup no longer asks you to choose a detection mode.

## 0.25.0 - 25 November 2026
- Grass biomes: in New course > Grass biomes, mix the tall grasses, wildflowers, heather and ferns into your own "biome" (how many of each, how tall, in what patches, what colour) and see it grow on a preview plot as you change it. Five come ready made: heathland, wildflower meadow, links dunes, woodland floor and the game's own tall grass.
- Forests: in New course > Forests, mix tree species into a forest (how many of each, drawn as which model, how tall, how close, and the grass under them), with a live preview. Four come ready made.
- Your biomes and forests are kept for every course, in Documents\OpenTeeGolf\Library.
- In the course editor, give a course's tall grass a biome, or draw areas with their own (the rough stays one even colour).
- In the course editor, click inside a group of trees to mark it as a forest (or draw one), then make it thicker or thinner, its trees bigger or smaller, or give it one of your forests. It's in the game the next time you play the course: no rebuild needed.

## 0.24.0 - 20 November 2026
- Creeks are full of water right to their ends: no more dry dirt where a creek meets a pond, and the creek joins the pond at its level.
- A pond that sits above a creek is held back by a grassy bank instead of its water hanging in the air.
- Creek banks are gentle grassy slopes instead of steep dirt cliffs, and a wide river's bed is full of water instead of bare dirt.
- Rain makes small rings on ponds and creeks, more of them the harder it rains.
- Parked cars in the car parks, in a car park's usual mix of colours.
- Greens are smooth turf, without dark specks.
- The rough looks like grass much further out, all the way round a long hole's green, and the game runs a little faster.
- Grass at the edge between two cuts no longer shows pale slivers.

## 0.23.0 - 20 November 2026
- More natural grass colour: a true living-lawn green instead of lime, a touch darker on every cut.
- Fairways and tees are a smooth mown carpet, without separate blades sticking up.
- Ponds have smooth, rounded edges, with the water and grass meeting all the way round: no jagged shoreline, no ledge and no gap between the water and the bank.
- The plain box cars are gone from the car parks (cars from a car pack can stand there instead).

## 0.22.0 - 20 November 2026
- Brighter, more natural grass: fresher lime greens on every cut, and a longer, lusher rough that glows when the sun is behind it.
- The rough looks like real grass all the way out: its ground is now made from the game's own grass, not a flat green.
- Water flows around rocks in creeks instead of running straight through them.
- A splash and spreading ripples when your ball goes in the water.
- A sandy beach along the sea, and the water's edge follows the shore smoothly.
- Ponds fill right up to their banks, and are darker and greener the deeper they are.
- Cart paths have smooth, straight edges.
- Rain: no more wall of rain in the distance, splashes only on hard ground, and a natural rain sound.
- Wildflowers no longer show as yellow blotches from afar.

## 0.21.0 - 19 November 2026
- Real houses round the course: the homes along the fairways are now proper houses, with roofs, windows, porches and garages, instead of plain blocks.
- Calmer shores: no more white surf washing up over dry land at the sea.
- Ponds fill right up to their banks, and creeks run without a white edge of foam.
- Darker, greener rivers and streams, getting darker the deeper they are.
- Rocks in a creek now sit on its bed instead of floating.
- The deep rough blends into the rough instead of meeting it at a hard line.
- The camera stays above the water.

## 0.20.0 - 19 November 2026
- New water everywhere (Tidewright): ponds and lakes ripple in the breeze and mirror the trees, rivers and streams flow downhill between their banks, and the sea rolls in with real waves, whitecaps and surf breaking along the shore.
- Water hazards play just as before.
- Runs as fast as before.

## 0.19.1 - 18 November 2026
- Smooth grass lines: the rough meets the tees, fairways, collars and bunkers in a clean curve again, not a jagged one.
- Matching colours: every cut is now the same fresh green, lighter the shorter it's mown - the greens lightest, then the fairways and tees, then the rough - so the course reads as one lawn.
- A deep rough: thick, knee-high grass under the tall grass, so you can see where the rough ends.
- Runs as fast as before.

## 0.19.0 - 17 November 2026
- A new sky (Meridian Sky): the sun sits where it really is over each course at the time of day you pick, so every course gets its own light, and evening rounds end in a golden sunset.
- New clouds, from a few fair-weather puffs to a grey overcast deck and dark storm clouds, drifting with the wind and casting their shadows across the course.
- Storms: you can now see the lightning bolts, and the thunder follows.
- New rough (Greensward): denser, even-coloured grass that meets the first cut, the collars and the bunkers with a natural ragged edge.
- Runs as fast as before, and on some courses a little faster.

## 0.18.0 - 17 November 2026
- A new sky: real clouds that drift with the wind - a few fair-weather clouds, big heaped cumulus, a grey overcast layer, dark storm clouds - and their shadows move across the course.
- Rain looks like rain: a grey sky, thinner drops, splashes on the ground, rings on the ponds, and grey curtains of rain over the far end of the hole.
- The course gets wet in the rain: the grass, paths and roofs darken and shine, and dry slowly once it stops.
- Storms: lightning lights up the clouds and the course, and the thunder follows.
- Sound: rain, wind that rises and falls with the gusts, and thunder.
- "Changing" weather: showers come and go during the round (now and then a storm). Live weather is fetched again every 15 minutes.
- New grass: fine, dense turf cut to its height - greens, collars, fairways and tees, a first cut, then the rough - with crisp mowing lines between them and the stripes in the blades themselves.
- Every surface plays differently: the ball stops quickly in the rough, plugs in sand, and bounces and runs on cart paths.
- Roads and car parks are drawn from the map (export the course again to get them). The heather is off unless you turn it on.
- Water: no more lines across streams or brown patches in ponds.
- The shot data tiles placed on the right sit under the minimap, not behind it.
- Overcast and rain skies are grey, not blue with sunshine.

## 0.17.3 - 16 November 2026
- Shot data: ball speed, club speed, smash, launch, direction, spin and more as tiles after each shot. Press D to pick which show and where on the screen.
- The course's name, and the ball's lie (fairway, rough, bunker...) on its own line in the corner.
- Over the flag: how far to the pin, and how far uphill or downhill it is.
- The course editor shows the trees you took out or added in a round (R), and can put them back.
- Saving in the course editor now also sends the game changes it hadn't received yet, such as removed bunkers.
- A "Join the Discord" button and a What's new page on the menu.

## 0.17.2 - 16 November 2026
- Players page: pick each player's colour from swatches, and the chosen hand and tees are highlighted.
- New course: every course you've built is listed, including ones made with the web version, and each can be edited.
- Play page: "Edit this course" opens the picked course in the editor.
- World map: tick boxes show or hide built courses, unbuilt ones and search results.
- Course designer: the tree or rock you click is marked with a gold arrow and a ring.
- Course designer: "Drawn as" and "Looks like" are drop-down lists.
- Course designer: the lists keep their place when you change something.
- Course designer: recolour the fairways (and tees) and the greens, saved for each course.

## 0.17.1 - 16 November 2026
- The installer is about half the size (760 MB).
- Fixed a crash when a queued course finished building after the New course page was closed.

## 0.17.0 - 16 November 2026
- A new main page: search and sort your courses, the picked course up top, and the round's options in cards.
- Practice: a driving range with target greens, every shot's numbers and averages per club.
- Practice: nine holes of putt-putt, with a windmill, tunnel, ramps and a pond.
- Course designer: colour the rough and tall grass, and fly to where a grass grows.
- Course designer: change, add or remove trees and rocks one by one.
- Heather, wildflowers, Scots pine, hill oak and rocks to plant.

## 0.16.3 - 15 November 2026
- Build courses in the background: queue several and keep playing.
- The course editor's side panel is on tabs, one section at a time.
- Fixed a crash drawing a course's rough.
- Changing the time of day under cloud no longer turns the sky black.

## 0.16.2 - 15 November 2026
- New course: the world's courses grouped on the map, and how a build is going.

## 0.16.1 - 15 November 2026
- Building courses works in the installed game.

## 0.16.0 - 15 November 2026
- New course: find a real course on a world map and build it in the game.
- The course editor: holes, greens, fairways, bunkers, water, trees, tall grass and buildings, with most changes in the game in seconds.
- The course designer (R in a round): the rough and tall grass, and each tree species' model, size and number.
- The sea beside seaside courses.
