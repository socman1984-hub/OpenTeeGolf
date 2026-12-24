Big Splash Golf (Unreal Engine edition)
===================================

Golf on real courses with your launch monitor, in Unreal Engine 5.

Starting
--------
Run BigSplashGolf-Setup-<version>.exe (no admin needed; if Windows says it protected your PC, choose
More info, Run anyway), or unzip the game anywhere and double-click OpenTeeGolf.exe. On its first
start the game downloads its scenery (about 3 GB) and restarts once. After that it keeps itself up
to date: when it starts it checks for a new version and downloads only what changed (Settings >
Updates to check now). (If Windows says a DLL such as VCRUNTIME140 or MSVCP140 is missing,
install Microsoft's "Visual C++ Redistributable" for x64 from https://aka.ms/vs/17/release/vc_redist.x64.exe
and start it again. The first start takes longer while the graphics card prepares its shaders.)

You need a graphics card that runs DirectX 12 (a recent NVIDIA, AMD or Intel card) and about 4 GB
of free disk space.

The menu
--------
Play            Pick the course from the list on the left: type in the search box to find one by
                name or place (Enter picks the first match), and sort by A-Z, Recently played or
                Newest. The course picked shows on the right with its holes, par and length. Then
                set up the round: the tees and pins, 18 or 9 holes and where to start (hole 1, 10
                or any); the conditions (live weather at the course, a preset, or a custom wind);
                who's playing (click players to add them - the order you pick them is the order
                they tee off - and A/B for teams); the game (stroke play, Stableford, match play,
                skins, best ball, scramble, alternate shot) and whether handicaps count. The bar
                at the bottom sums it up: "Start the round".
Practice        A driving range and a putt-putt course.
Course builder Find a real course on the world map and build it (see Courses, below).
Players         Each player's name, colour, handicap, hand and own tees. Their finished rounds are
                kept with them.
Launch monitor  How your shots arrive, its status, and the Mevo+ setup (below).
Settings        Full screen or a window, the resolution, the graphics quality (lower it if the game
                runs slowly), vertical sync.

Your launch monitor
-------------------
FS Golf (OpenConnect)  In FS Golf, connect to this PC (OpenConnect, port 921). Close anything else
                       that uses that port (another simulator, the web version of Big Splash Golf).
Mevo+ directly         Close FS Golf, join this PC to the Mevo+'s own Wi-Fi (FS M2-...), and enter
                       your setup: the distance from the Mevo+ to the ball, the mat height, the tee
                       height. "Arm only on my turn" keeps it quiet between shots. Start live
                       view shows the Mevo+ camera's picture (armed or not) with a box to put
                       the ball in; it can take 10-30 s to start. Full swings use the Mevo+'s
                       mode for nets and screens, where it reads RCT spin and finishes a shot
                       in about half a second. When the spin read fails it takes about 2 s;
                       "Fast shots" doesn't wait for that: after "wait up to" (0.6-3 s, 0.7 is
                       about right) the ball takes off with the Mevo+'s first reading and the
                       spin is corrected in flight. The spin shows both readings: the Mevo+'s
                       first estimate above, the final spin below.
Garmin R10             Pair the R10 in Windows Bluetooth settings first. The game runs its bridge
                       program (bridges\tenover-frp...) itself.
Square Golf            Turn it on; the game runs its bridge program (bridges\allsquare-frp...).
                       Close any other program using it first: it talks to one at a time.
                       If the R10 or Square connects but no shots come, send us
                       %LOCALAPPDATA%\OpenTeeGolf\Saved\Logs\bridge-log.txt (everything the
                       bridge and the device said, started afresh each time it connects).
rela                   rela (docs.rela.golf) connects many launch monitors (SkyTrak, GC2, FlightScope,
                       Nova, Mevo+, R10, Square ...). In rela's Settings > Simulator Connection,
                       send to this PC (127.0.0.1) and port 921.
                       If rela (or FS Golf, the MLM2PRO Connector, VX Connector, the R50
                       Connector) connects but no shots come, send us %LOCALAPPDATA%\OpenTeeGolf\Saved\Logs\port921-log.txt
                       (everything it sent the game, started afresh each time the game starts).
Rapsodo MLM2PRO        Through the free MLM2PRO Connector. Set it up as its own instructions say
                       (including the authorisation in the Rapsodo app, which expires: redo it
                       when the Connector says so), send to this PC (127.0.0.1) and port 921,
                       then connect the MLM2PRO (steady red light). Putts don't come from the
                       MLM2PRO.
ProTee VX              Experimental. Through VX Connector (github.com/zonkey-acoustic/vx-connector),
                       an unofficial program, not supported by ProTee, that a ProTee Labs update
                       can stop working. Run it on this PC, right-click its tray icon and choose
                       Switch to OpenAPI Compatible. Then in ProTee Labs, under Game Options, set
                       Game to the one VX Connector's instructions name and click Connect (dismiss
                       its warning that OpenAPI is no longer supported). The tray icon turns green
                       when both are connected.
Garmin R50             Experimental, not yet tried with a real R50. Through the KG2L Universal R50
                       Connector (github.com/chrisk8635/R50-Universal-Downloads), an unofficial,
                       unsigned program, not supported by Garmin, that an update of the R50 or of
                       the simulator it relies on can stop working. Its instructions say which
                       simulator program to install on this PC: keep that closed. On the R50 choose
                       Connect and pick that simulator, with this PC on the same network as the R50
                       or on the R50's Wi-Fi hotspot. Run the connector on this PC, choose its muni
                       mode (port 921), point it at the program its instructions name and press
                       Start connector.
Other (FRP)            Any launch monitor that speaks the Flight Relay Protocol: enter its address.

The status turns green when the launch monitor is ready. No launch monitor? Press T on the course
for the test shot panel.

On the course
-------------
Click the ground or the map    aim there (drag on the map too)
Left / Right (or A / D)        fine aim (Shift: faster)
Up / Down (or W / S)           a longer / shorter club (the game picks one for the distance)
T                              test shot panel: presets and the numbers, then Hit
Space                          a quick test shot with the club in hand
Enter                          skip the ball's flight; the next hole
Tab                            the scorecard
Backspace                      mulligan
R                              the course designer, changed as you watch. Grass: what the rough and
                               the tall grass are made of (which grasses, how many, how tall, how
                               far out, in what patches, their colour - golder or bluer, stronger
                               or softer, lighter or darker, within what grass can look like (the
                               Megascans plants: stronger or softer, lighter or darker); add
                               any Megascans plant to the tall grass, or heather, bracken and
                               wildflowers - these keep their own colours), "Show me" flies to
                               where it grows. Trees and rocks: each species' model (Scots pine
                               and hill oak among them), size and how many (more
                               grows others round them; the ball meets the trees as you see them),
                               "Show me" flies to one. And one at a time: click a tree on the course
                               to change its species, model, height or leaf colour (autumn to
                               blue-green; broadleaf trees - the conifers keep theirs), a rock its
                               size and look (mossy, grey, river stone, volcanic ... or all the
                               course's rocks at once), or take either out; or pick Add a tree
                               (any species and height) or Add a rock and click the ground. "Save
                               for this course" keeps it (grass.json, trees_design.json in the
                               course's folder)
Esc                            pause: resume, scorecard, launch monitor, quit to the menu

Driving range
-------------
Driving range on the Practice tab opens the range: target greens with flags
at 50, 100, 150, 200 and 250 yards, distance boards every 50 yards, mountains beyond. Hit from the
mat with your launch monitor, or T / Space for test shots. After each shot the panel on the right
shows carry, total, offline, apex, ball speed, launch, direction, spin and spin axis, with your
recent shots and averages for the club in hand (gold marks on the range show where they stopped).
Up / Down change club (the aim moves to its carry), Left / Right or a click aim. A new ball comes
a few seconds after the last one stops; Enter or Backspace for one at once. Tab hides the
numbers; L the weather and time of day. The game makes the range itself the first time (in
%LOCALAPPDATA%\OpenTeeGolf\Saved\Range). Start the game with -range to go straight there.

The map at the top right shows the hole, your aim and the yardages; the box above it the wind
against your aim (the arrow points the way it blows: up is helping).

Your players, last setup and settings are saved in %LOCALAPPDATA%\OpenTeeGolf\Saved (type that
in Explorer's address bar to open it); a new version of the game keeps them.

Courses
-------
The game comes with no courses: you make your own on the Course builder page. Search for a course
by name or town, or drag and zoom the map (the map or the aerial photos) and click its dot - every
golf course mapped in OpenStreetMap is one; gold ones you've built. The game shows what's mapped
there (and, at a club with more than one course, asks which holes), then Build downloads the map
data, the ground's heights and aerial photos, builds the course and gets it ready to play (about 5
to 20 minutes; you need to be online, and Microsoft Edge or Google Chrome installed - Windows has
Edge). Then Play it. You can pick more courses while one builds: each goes in a queue, built
in the background (two at a time) while you play, and the round tells you when one is ready; if
you close the game, the rest carry on next time. Edit opens the course editor: the holes (tees, aim points, pins, par), the
shapes (greens, fairways, bunkers, tees, water, penalty areas, the boundary, tree areas), trees,
tall grass, buildings and the course's looks, on its aerial photo; "Save and update the game"
puts most changes in the game in seconds (the holes, greens, fairways, tees, bunkers, trees and
tall grass); "Put in the game (full)" gets it all ready again, water and the rest (5-20 minutes,
in the queue). Hover over a button for what it does.

Grass biomes and forests: Course builder > Grass biomes (or Forests) is a studio where you put grasses
together into a "biome" - which tall grasses and wildflowers, how many, how tall, in what patches,
what colour - or trees into a forest - which species and how many of each, drawn as which model,
how tall, how close, and the grass under them. A plot beside it shows it as you change it (drag to
look round, the wheel to come closer). Save keeps it for every course (Documents\OpenTeeGolf\
Library). Then in the course editor: Tall grass > Grass biomes gives all a course's tall grass one,
or areas you draw their own (the rough stays as it is); Trees > Forests - Mark a forest (click inside
a group of trees) or Draw one, then make it thicker or thinner (up to three times as many), its
trees bigger or smaller, or give it a forest from the studio (its species, planted out to its
spacing). They're in the game the next time the course is played: no export needed. "Courses you've built" exports one again, brings it up to date from
OpenStreetMap, or deletes it. Built courses go in Documents\OpenTeeGolf\Courses, their
sources in Documents\OpenTeeGolf\CourseSources. The first time a course is opened the game builds
it (a loading screen shows how far along it is: under a minute for most courses). Courses exported
from the web version of Big Splash Golf (Export to Unreal) still work too.

Putt-putt
---------
Nine holes of mini golf that come with the game: Putt-putt on the Practice tab (with the players
and game picked on the Play tab), or start the game with -minigolf. Felt lanes edged with boards the ball
bounces off, posts, a ramp, a windmill whose sails block its tunnel as they turn, a tunnel and a
volcano, a zig-zag, camel humps, a pond with a narrow bridge and a banked U-turn; par 2 or 3 a
hole. Every shot is a putt: putt with your launch monitor, or T for the test shot panel's Putt
(Space for a quick one). On a hole that turns, the first putt is aimed at the board to bank off;
Left / Right change it. Off the felt or in the pond costs a stroke and you play again from where
you were; a hole ends at 6 strokes. Tab shows the scorecard.

Settings > Courses folder shows where the game looks, opens it, and can point it somewhere else.
To share a course, copy its folder into someone else's Courses folder.

Big Splash Golf is free software. The game is under the Mozilla Public License 2.0
(LICENSE-OpenTeeGolf.txt) and the course helper under the GNU GPL v3 (Helper/LICENSE). Their source
code is at https://github.com/socman1984-hub/BigSplashGolf
Third-party software, assets and the course data are listed in NOTICE.md.
