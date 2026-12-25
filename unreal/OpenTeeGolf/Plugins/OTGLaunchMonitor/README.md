# OTGLaunchMonitor

Shots from a launch monitor, inside the game (what the web version's `server.js` does).

Each launch monitor is a file of its own in `Private/Devices`: its name, how to set it up, what it can
do, its settings and its connection. The subsystem and the game's settings page work from that, whichever is chosen.

| File | Launch monitor | How its shots arrive |
|---|---|---|
| `FSGolf.cpp` | FS Golf, or any OpenConnect program | OpenConnect |
| `MevoPlus.cpp` | Mevo+ directly | The PC joins the Mevo+'s Wi-Fi and talks to the radar itself (`OTGMevoClient`, `OTGMevoWire`), with the camera's picture (`OTGMevoVideo`) |
| `GarminR10.cpp`, `SquareGolf.cpp` | Garmin R10, Square Golf | A bridge program the game runs (`bridges/`), over FRP |
| `Rela.cpp` | rēlā (docs.rela.golf), its simulator connection pointed at this PC | OpenConnect |
| `RapsodoMLM2PRO.cpp` | Rapsodo MLM2PRO, through the community MLM2PRO Connector | OpenConnect |
| `ProTeeVX.cpp` | ProTee VX (experimental, not yet tried with a real one), through the community VX Connector | OpenConnect |
| `GarminR50.cpp` | Garmin R50 (experimental, not yet tried with a real one), through the community KG2L Universal R50 Connector | OpenConnect |
| `Uneekor.cpp` | Uneekor (experimental, not yet tried with a real one), through the community Uneekor Connector | OpenConnect |
| `FlightRelay.cpp` | Any other Flight Relay Protocol device | FRP, at an address the player types |

The ways in:

- **OpenConnect:** a program sends shots to TCP port 921. The game always listens, whichever launch
  monitor is chosen. Split packets (ball data, then club data alone) are fine: a message without ball
  data is answered as a heartbeat.
- **FRP** (Flight Relay Protocol, `OTGFrp`): JSON over a WebSocket.

Worth knowing about the connectors:

- The MLM2PRO Connector talks Bluetooth to the MLM2PRO and needs its authorisation in the Rapsodo app;
  putts don't come from it.
- VX Connector (github.com/zonkey-acoustic/vx-connector) runs on this PC, set to "OpenAPI Compatible",
  and relays ProTee Labs' shots (only to port 921, only on this PC). ProTee Labs dropped its own OpenAPI
  connection in v1.11.11, so an update of it can stop this working. The connector tells ProTee Labs the
  game is ready for the next shot when the game sends the player's information, which the round does on
  every turn.
- The R50 Connector (github.com/chrisk8635/R50-Universal-Downloads) runs on this PC in its "muni" mode
  (only to port 921, only on this PC). It is unsigned, its source isn't published, it needs another
  simulator's connector program installed, and an update of that or of the R50 can stop it working.

## Adding a launch monitor

Add a `.cpp` to `Private/Devices`. Nothing else changes: the page, `-lm=` and `OTG.LM.Connect` find it.

1. Make a class from the kind that fits in `OTGLMDeviceKinds.h`: `FOTGOpenConnectDevice`, `FOTGFrpDevice`
   or `FOTGBridgeDevice` (or straight from `FOTGLMDevice`, as the Mevo+ does).
2. Fill in `Info()`: its id (saved, so don't change it later), its name, the steps to set it up (one thing each), a link to
   its connector, and whether it measures the club, reads putts and has a camera the game can see
   (`Unknown` when it depends). `bExperimental` until someone has tried it with a real one.
3. If it has settings of its own, list them in `Info().Settings` (`bMore` puts one behind More settings) and answer `Get`, `Set`, `Load` and `Save`.
4. End the file with `OTG_LAUNCH_MONITOR(YourClass, <place in the list>)`.

`RapsodoMLM2PRO.cpp` is a short one to copy; `MevoPlus.cpp` uses everything.

## What it measures

`Measures(ClubSpeed | FaceAndPath | AttackAngle | Putts)` says Yes, No or Unknown for the chosen launch
monitor: what its `Info()` says, else what its shots have had in them. After five full shots without
something, it's No; one shot with it makes it Yes. Test shots don't count. It's kept in the settings
(`Seen_<id>`), but not in a run started with `-lm=`. The settings page shows it, the swing coach says up
front what it has to work out for itself and which drills it can't grade, and the Play page and the first
putt of a round say how to putt when it can't see putts.

## Main classes

| Class | What it does |
|---|---|
| `UOTGLaunchMonitorSubsystem` | A game instance subsystem that runs the chosen launch monitor (`LaunchMonitors`, `GetInfo`, `Measures`, `SetConnection`, `SetSettings`). `OnShot` fires for each shot (`FOTGShot`: mph, degrees, rpm) and `OnStatus` for the connection's state. `SetPlayer` passes the club, the distance and the hand (the Mevo+'s detection mode follows them). `SetTurn` passes whose turn it is (the Mevo+ is armed only then). `InjectShot` plays a test shot. |
| `FOTGLMDevice` | What every launch monitor is to the subsystem (`Private/Devices/OTGLMDevice.h`). |
| `FOTGLaunchMonitorInfo`, `FOTGShot`, `FOTGLaunchMonitorStatus`, `FOTGMevoSetup` | The types it hands out (`LaunchMonitor/OTGLaunchMonitorTypes.h`). |
| `FOTGOpenConnectServer`, `FOTGMevoClient`, `FOTGFrpController` | One per kind of connection (private). |

Settings are saved in `GameUserSettings.ini` under `[OpenTeeGolf.LaunchMonitor]`. The command
line and the `OTG.LM.*` console commands are listed at the top of `OTGLaunchMonitorSubsystem.h`.

## How the game uses it

`AOTGRound` binds `OnShot` and plays each shot. The menu and the pause menu show
`SOTGLaunchMonitorPanel`, which reads `OnStatus` and changes the connection.

## Checking it

`node unreal/tests/launchmonitor/lm_check.mjs` runs the game against stand-ins
for the devices and checks what it logs (name runs to do only those: `mevo`, `rapsodo`, `protee`, `r50`,
`rela`, `drop`, `frp`, `bridge`, `learn`). `OTG.LM.List` prints the launch monitors, what each can do, and what the chosen one is known to measure;
`OTG.LM.Set` changes the chosen one's settings.

## Taking it into another project

Copy this folder into your project's `Plugins/` folder (it needs the engine's Sockets, Networking, Json and WebSockets modules). It's enabled by default. Add
`"OTGLaunchMonitor"` to your module's dependencies in its `.Build.cs`.
