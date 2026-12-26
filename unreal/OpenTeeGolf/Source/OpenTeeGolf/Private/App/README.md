# App

The game's frame: what runs before and around a round.

| Class | What it does |
|---|---|
| `AOTGGameMode` (`OTGGameMode.h`) | In the start level, shows the main menu (`UI/Menus`). In a course's level, starts the round (`Round/OTGRound.h`), the course built first if it comes from an export. |
| `otg::addons` (`OTGAddOns.h`) | The optional parts of the game, each on or off on the menu's Add-ons page: `On(id)` is asked wherever one shows. How to make a feature an add-on is at the top of the header. A new one is asked about by itself at each player's next start: the walkthrough, `UI/Menus/SOTGMainMenuAddOnTour.cpp`. |
| `otg::mods` (`OTGMods.h`) | Players' own pictures in place of the game's: folders in Documents/OpenTeeGolf/Mods, listed on the Mods page (Add-ons > Mods). `Picture(key)` where the game sets that thing's texture. `Things` are a mod's 3D models for a course (its `buildings`, `objects`, `trees`, `grass` and `turf` folders), drawn by `World/OTGModModels.cpp`. How to let mods replace something else is at the top of the header; players' guide: `docs/modding.md`. |
| `otg::monitor` (`OTGMonitor.h`) | Which monitor the course shows on (Settings > Display): the one it was last on, or one picked, gone back to at every start. |
| `UOTGHelperSubsystem` (`OTGHelperSubsystem.h`) | The course helper: the web version's Node server run hidden, on this computer only. The course builder and editor find, build, export and save courses through it. |
| `UOTGNetSubsystem` (`OTGNetSubsystem.h`) | Online games over direct IP: hosting (TCP port 7787 unless changed) and joining, the lobby, the host's course checked file by file and downloaded to the players who need it (only the files they don't have), and the round's messages passed between the games. |
| `otg::sync` (`OTGCourseSync.h`, private) | A course folder's files compared with the host's: sizes and SHA-1s, what to keep, copy from another course here or download, and the marker (`.otg_shared.json`) that names a saved copy of another player's version. |
| `UOTGLiveFeed` (`OTGLiveFeed.h`, private) | The live feed for other programs on this PC (floor projectors, dashboards): the round as JSON over a WebSocket on 127.0.0.1:9211, one way. `FOTGFeedServer` is the server, `Round/OTGRoundFeed.cpp` reads the round. What it sends is in `docs/live-feed.md`; check it with `unreal/tests/livefeed/feed_check.mjs`. |
| `UOTGUpdateSubsystem` (`OTGUpdateSubsystem.h`) | Keeps the game up to date from its GitHub releases, downloading only the files that changed. |
| `otg::driver` (`OTGDriverCheck.h`, private) | An NVIDIA graphics driver older than the one the engine suggests for the card: the menu says so on start, once per driver version, with where to get the new one. |

The module itself is `OpenTeeGolfModule.cpp`, one line.
