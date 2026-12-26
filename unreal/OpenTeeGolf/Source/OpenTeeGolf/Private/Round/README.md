# Round

A round of golf on a course: the golf the web version's `main.js` plays, on the ball physics
(Plugins/OTGBallPhysics), with shots from the launch monitor (Plugins/OTGLaunchMonitor).

`AOTGRound` (`Public/Round/OTGRound.h`) keeps the golf: the hole, the aim and club, the shot and
where it finished, penalties, relief and holing out. `AOTGPlayerController` sends it the keys. The
rest is in parts, each a class of its own (`Public/Round/OTGRoundParts.h`):

| Part | Files | What it does |
|---|---|---|
| `FOTGRoundTurns` | `OTGRoundTurns.cpp` | Players taking turns and the game's scoring (`FOTGGame`, `OTGPlayers.h`). |
| `FOTGRoundCamera` | `OTGRoundView.cpp`, `OTGRoundExtras.cpp` | The cameras: the hole from above, behind the ball, the flight (the player's choices: `otg::prefs::CameraChoices`; ball and pin both in view at the landing: `SolveFrame`; `-cameratest` checks it), and the free view. |
| `FOTGRoundHud` | `OTGRoundHud.cpp` | What the HUD shows: the hole, the shot's numbers, the minimap, the wind, banners, the scorecard. |
| `FOTGRoundScene` | `OTGRoundLook.cpp`, `OTGSky.cpp`, `OTGRoundExtras.cpp` | The course's look, the weather on the sky, sun and fog, the Meridian sky, storms and the weather's sound. |
| `FOTGRoundChanging` | `OTGRoundExtras.cpp` | Changing weather, blended from one state to the next. |
| `FOTGRoundRain` | `OTGRoundRain.cpp`, `OTGRoundExtras.cpp` | The rain near and far, splashes, and the ground getting wet. |
| `FOTGRoundWaterFx` | `OTGRoundExtras.cpp`, `OTGSplash.cpp` | A ball going into the water: its splash (`NS_WaterSplash`, made by `unreal/make_splash.py`) and the waves that spread from it (`M_WaterRing` bends the picture of the water), both by its speed and angle. And the rain's rings. |
| `FOTGRoundSounds` | `OTGRoundSounds.cpp`, `OTGBallRecordings.cpp`, `OTGBallSounds.cpp` | The club, the ball landing and the cup from recordings (`BallSounds/`, cut by `unreal/make_ball_sounds.py`), trees and the splash made in code, all from the ball's path; and birdsong (Ultra Dynamic Sky's recordings, when the pack is there). `OTG.Sound.Test` plays each, `OTG.Sound.Recorded 0` goes back to the made ones, `OTG.Sound.Record` keeps a WAV. |
| `FOTGRoundFlag` | `OTGRoundExtras.cpp` | The flag's cloth in the wind. |
| `FOTGRoundSlopeGrid` | `OTGRoundSlopeGrid.cpp` | The slopes (off till a putt, which has the grid, or the G key): the grid of lines on the green, or the heatmap over the green or the fairway too (`M_GreenHeat`, make_game_assets.py), with dots sliding downhill. |
| `FOTGRoundRangeMode` | `OTGRoundRange.cpp` | The driving range, and its games: target practice, closest to the pin, long drive, golf bocce (on a course's par 3 too), knock-down, balloon pop, hoops, sink the boats and exactly 21. |
| `FOTGRoundCoach` | `OTGRoundCoach.cpp`, `OTGCoach.cpp` | The swing coach on the driving range (not in its games): each shot read by the ball-flight laws (face, path, strike; `OTGCoach.h`), the faults ranked by the yards they cost, drills graded ball by ball at three levels, a 12-ball skills test scored out of 100, progress kept in `Saved/Coach`, tempo and key pictures from the swing clip, and questions to Claude through the caddie's talk (`role: "coach"`, `lib/caddie.js`). Its panel is `UI/Hud/SOTGCoach.cpp`. `-range -coachtest` photographs it. |
| `FOTGRoundCommentary` | `OTGRoundCommentary.cpp` | The commentators: a hole starting, a shot struck (where it will finish is known at once) and a ball holed told to the helper (`lib/commentary.js`), whose stock lines are made into speech while the ball flies (`lib/voice.js`) and said on time. One voice or two, serious, funny or mean, every shot or the highlights, each shot and score judged by the player's level ("Judge me as", or their handicap); with a model there, most of it written as it's played (`/api/helper/commentary/talk`): the whole exchange by Claude, the reply to the stock call by a model on this computer, the stock lines kept by for when it's late. Several players: each named as the turn changes. The range's games get a word on each ball. They and the caddie take turns. `-commentarytest` plays a hole's worth of made-up calls a few seconds into a round, to hear it without hitting a ball. |
| `FOTGRoundNet` | `OTGRoundNet.cpp` | An online game's other players: their shots flown here (taking turns: on the round's own ball; everyone at once: their own balls and tracers), where they finished, the hole gate, the host's weather. |
| `FOTGRoundReplay` | `OTGRoundReplay.cpp` | Shots watched again: the last (V) or any of this round's or the course's saved ones (the H list), paused, slowed, saved (K); online, shown to everyone - asked first, played only if all say yes, the asker controlling it and the others kept in step (`rp_*` messages); and shots watched from the menu (`bWatch`): one of the course's saved shots, or of a round's in History, with Back and Next through the rest, the H list and saving; each on its own hole, pin and weather (`SetScene`). |
| `FOTGRoundHistory` | `OTGHistoryRecord.cpp` | The round kept to look back at: every shot, each player's hole (putts, penalties, fairway, green), written to `Saved/History` (`.otground`, about 12 KB a round; `OTGHistory.h`) after every hole and when the round is left. The menu's History tab reads them. |
| `FOTGRoundKeep` | `OTGRoundKeep.cpp` | The unfinished round: written to `unfinished.json` in the History folder after every shot and as it's left, and carried on with from the Play page (`OTG.Menu.Resume`) - scores, balls, whose turn, weather and History's record. One at a time; not online, the range, practice or the putt-putt. |
| `FOTGRoundFlyover` | `OTGRoundFlyover.cpp` | The flyover at the start of each hole: an automatic path from tee to green over the ground, or the course's own (views placed in the designer's Flyover tab, saved to the course's `flyover.json`; a course pack's in `Saved/Flyovers/<id>.json`). Enter skips it. |
| `FOTGRoundHoleVote` | `OTGRoundMenu.cpp` | Online: skipping or going to another hole asked of everyone (`hv_*` messages), done only once all say yes. |

The round's own code is spread by purpose: `OTGRound.cpp` (setup, the hole, every frame),
`OTGRoundShot.cpp` (shots), `OTGRoundInput.cpp` (the keys), `OTGRoundStick.cpp` (the gamepad's
stick swing: the `gamepad` add-on; `-range -sticktest` plays made-up swings through it and logs each), `OTGRoundCommands.cpp` (the `OTG.Round.*`
console commands), the designer hooks in `OTGRoundExtras.cpp`, the in-round menu (top right, or Esc: this round, settings,
the launch monitor - skip, go to, finish a hole, whose turn) in `OTGRoundMenu.cpp`, and practice on a course (any
hole, the ball dropped anywhere, every shot from that spot or on from where it finished) in `OTGRoundPractice.cpp`. The tracer is its own plugin
(Plugins/OTGShotTracer). Each part reaches the round through its `Round` pointer.

## Also here

| File | What it is |
|---|---|
| `OTGPlayers.h` | Players' profiles, the round's setup, and `FOTGGame` (formats and scoring). |
| `OTGWeather.h` | `FOTGWeather`: presets, custom weather and live weather (Open-Meteo); the physics plays in it. |
| `OTGShotRecord.h` | `FOTGShotRecord`: a shot kept to watch again - its path thinned to the points the ball needs (within 1.5 cm), delta-coded and zlib-packed, about 1 KB a drive - and the Saved/Shots files. |
| `OTGRange.h` | The driving range's level and props, and target practice's rings and scoring. |
| `OTGGameHistory.h` | The range games' results (games.json in the History folder) for History's Range games view. |
| `OTGRangeTargets.h` | Balloon pop's balloons, the hoops and the boats on their pond: targets met in the ball's flight (they don't change it), checked each frame of it. |
| `OTGKnockdown.h` | Knock-down's structures (a city block among them): physics blocks asleep till the ball hits one, handed to the ball's collider as prisms before each shot. |
| `OTGMiniGolf.h` and `OTGMiniGolf*.cpp` | The putt-putt: nine holes it makes itself (the layout in `OTGMiniGolfLayout.h`). |

## Practice from History

The final offline scorecard and a player's History page offer up to three
misses, ranked by strokes lost on completed, individually scored holes.
Select a shot in History to practice just that shot. Five tries per shot
start with the recorded club, aim, lie and pin. A lower expected number of
strokes remaining beats the original. Keeping a penalty shot in play or
matching a hole-out also counts. Attempts never enter scored history.

History version 3 saves the wind at impact, air, rain, cloud, fog, surface
wetness and green speed for each shot. Earlier histories use the recorded
round summary and preset. Drills use the current course geometry. A missing
hole or an invalid starting position can cause a drill to be skipped.

## Hitting from beside the middle of the screen

Settings > Camera > Ball on the screen (`otg::prefs::BallOffset`, percent of the
picture's width, + right) slides the picture so the ball at address is in front
of the real one. It is a lens shift (`AOTGRoundCamera`), so the view isn't turned
and the target line stays straight ahead. `FOTGRoundCamera::UpdateShift` applies
it at address and until the camera goes after the ball; flyovers, replays, the
free view and broadcast cameras stay centered. The round menu's Camera tab has
"Line it up by eye". `OTG.Round.LineUp [percent] [ahead|middle]` does the same from the console.

Where you aim (`otg::prefs::AimMiddle`, off by default) is for a launch monitor pointed
at the middle of the screen. There's no lens shift then: `FOTGRoundCamera::AddressView`
stands the camera to the other side of the ball and turns it to the aim, so the aim is
in the middle and the ball where it was lined up. `EaseLook` turns it to the ball over
the shot's first second. Replays stay centered.

Ball when putting (`otg::prefs::PuttOffsetKey`, "same" by default) gives putts a place of
their own, for a putting mat beside the hitting mat. It counts on the green and whenever
the putter is in hand (`AOTGRound::Putting`). Line it up by eye changes it on a putt once
it's set. `OTG.Round.PuttPlace <percent|same>` does the same from the console.

## The yardage at the flag, and who's up next

Settings > Screen layout > The yardage at the flag (`otg::prefs::PinTagPlace`) puts
the pin's box above the flag, to its left or right, or hides it. It is kept with the
other HUD places, so "Put them all back" resets it. `OTG.Hud.Place pintag
<above|left|right|off>` does the same from the console.

With players taking turns, the list shows each ball's distance to the pin and
`FOTGRoundTurns::UpNext` names who plays after this shot: the likely player (furthest
of the others) until the ball stops, then whoever's turn it really is.

## The shot data's size

Settings > Screen layout > The shot data's size, or the round's shot data panel
(`otg::prefs::ShotSize`, 75% to 300%): `SOTGHud::BuildTiles` scales the tiles as one and
wraps them onto another row or column when they'd run off the screen. It is kept with
the HUD's places, so "Put them all back" resets it too. `OTG.Hud.Place shotsize 200`
sets it from the console. The second screen has a size of its own (`SecondSize`).

## Camera and club suggestions

Camera settings offer broadcast coverage on replays, live and replays,
or full coverage with offline instant replays and end-of-round highlights.
Full coverage follows the existing commentary preference and includes a
short music cue. Standard remains the default.

Club suggestions use up to 30 full swings per club. With five measured
landing points the minimap shows a teal ellipse centered on the predicted
carry point, orange when samples touch water, sand or out of bounds.
Five shots from this lie replace the overall sample. The radii use 2.2
times the median absolute deviation with minimums of 1.5 m across and
2 m downrange. The outline is an estimate. Synthetic shots do not
contribute to the ellipse.

Shot auto-aim (`FOTGRoundCaddie::Aim`, off by default, `-caddieaim` for testing)
flies the club in hand as the player hits it, picks the line it should finish on
(`otg::caddie::Lines`: fairway middle or pin, clear of trouble for their spread),
passes over lines through trees, then turns the aim until the flight finishes there.
The aim is as far out as the club carries. It is worked out again when the club or
weather changes; an aim the player moved is kept until they change club or play.

Run the Unreal automation group OpenTeeGolf.Round for file compatibility
and landing pattern checks. Use -game -course=<id> -practice -drilltest
to try five drives from a synthetic record with broadcast cameras and
a fixed 3 m/s east wind. No launch monitor is required.

## The clubs in the bag

`otg::clubs` (`OTGClubs.h`) is the one list of every club, with a typical strike for each, and which of
them each player carries (GameUserSettings.ini, `[OpenTeeGolf.Bags]`; the menu's Players > Clubs page).
Anything that picks a club asks the round: `AOTGRound::Bag`, or `ClubFor` for the one nearest a distance.
A club in hand need not be in the bag (a drill from an old round keeps its own). To add a club, add a
line to `All()`, and one to the coach's table in OTGCoach.cpp; the automation test OpenTeeGolf.Round.Clubs
checks that every club flies shorter than the one before it.
