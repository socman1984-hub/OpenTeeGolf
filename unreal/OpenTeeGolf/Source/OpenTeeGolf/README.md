# Big Splash Golf: the game module

The game: rounds of golf on courses built at run time from the web version's exports. The code is
in folders by area. Each area has a README, under `Private/<area>/README.md`:

| Folder | What's in it |
|---|---|
| `App/` | The game mode, and the game instance's services: the course helper (the web version's server, run hidden) and updates. |
| `Course/` | Courses as data: finding them, loading play data and pictures, the course editor's source files, quick updates. |
| `World/` | The course built in the level at run time: ground, water, trees, far land, props, grass. |
| `Round/` | A round of golf: the hole, shots, turns, the camera, the HUD's wiring, the weather on the scene; the range and the putt-putt. |
| `UI/` | The Slate widgets: menus, the course builder, the designers, the course editor, the HUD. |

`Public/<area>/` holds the headers other areas (or modules) use; `Private/<area>/` holds the rest.
Every header is included by its folder (`#include "Round/OTGRound.h"`), public or private.

## Plugins

Self-contained pieces are project plugins in `unreal/OpenTeeGolf/Plugins/`, each with a README. The
game depends on them; they never depend on the game.

| Plugin | What it is |
|---|---|
| `OTGBallPhysics` | The ball's flight, bounce and roll (plain C++, the same as the web version's). |
| `OTGLaunchMonitor` | Shots from OpenConnect, the Mevo+ directly, and FRP devices. |
| `OTGUiKit` | The game's Slate look: fonts, colours, panels, buttons. |
| `OTGMinimap` | The hole's minimap, with yardages and click to aim. |
| `OTGWindIndicator` | The wind box: an arrow and two lines. |
| `OTGShotTracer` | The ball's flight as a ribbon. |
| `OTGWeatherSound` | Rain, wind and thunder made as they play. |
| `OTGGlb` | Reading `.glb` files at run time. |

The other plugins there are Big Splash Golf's own too, under the same licence, made to work in any project:

| Plugin | What it is |
|---|---|
| `Tidewright` | The ponds, lakes, rivers and sea. |
| `HearthlineHomes` | The houses round the course. |
| `Greensward` | Grass and lawns. |
| `MeridianSky_Package` | The sky, in a game built without Ultra Dynamic Sky. |
| `Farcrest` | Background mountains. |
| `Mistwright` | Fog and mist. |

Their `Content` folders aren't in git yet. The third-party packs, from Fab, aren't either: they go in the
project's `Content` folder, and `unreal/release/NOTICE.md` lists them.

## Building

Close the editor first, then:

```
Engine\Build\BatchFiles\Build.bat OpenTeeGolfEditor Win64 Development -Project=<path>\OpenTeeGolf.uproject
```

`unreal/make_release.ps1` packages a release; enabled plugins are built into it.
