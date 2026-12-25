# Big Splash Golf

*Formerly OpenTeeGolf. Same game: your courses, rounds and settings carry over.*

> **⚠️ ALPHA:** Big Splash Golf is new and still changing fast. Expect bugs and rough edges, and
> please report problems on the [Discord](https://discord.gg/YNsyWkCayd) or as a
> [GitHub issue](https://github.com/socman1984-hub/BigSplashGolf/issues).

A free, open-source golf simulator built in **Unreal Engine 5**. It turns **any golf course mapped
in OpenStreetMap** into a playable 3D course, with real terrain, woods, water and live weather, for
the **FlightScope Mevo+** and other launch monitors. Ball flight, bounce and roll come from
[OpenFairway](https://github.com/digitalhand/uopengolf/tree/main/Plugins/OpenFairwayPhysics),
calibrated to launch monitor data.

Big Splash Golf is open source: you can use, study, change and share it. It has two licenses:

* **The Unreal game** (`unreal/`) is under the **Mozilla Public License 2.0** (see
  [unreal/LICENSING.md](unreal/LICENSING.md), which also lists what it doesn't cover). If you share a
  version, these files and your changes to them must stay open. Your own separate files don't have to.
* **The course helper and web version** (everything else) are under the **GNU GPL v3** (see
  [LICENSE](LICENSE)). Any version you share must stay open source under the same license.

**Website:** https://socman1984-hub.github.io/BigSplashGolf/ · **Discord:** https://discord.gg/YNsyWkCayd

## Download and play (Windows)

1. Download the **installer** (the file with `Setup` in its name) from the latest release on the
   [Releases page](https://github.com/socman1984-hub/BigSplashGolf/releases) (about 1 GB), or use
   the download button on the [website](https://socman1984-hub.github.io/BigSplashGolf/).
2. Run it. No account and no admin rights are needed. The first time, Windows may say
   **"Windows protected your PC"**: choose *More info → Run anyway*.
3. Start Big Splash Golf from the Start menu or desktop shortcut. On its first start it downloads
   its scenery (about 3 GB) and restarts once.

The game checks for a new version when it starts and updates itself, downloading only what changed.

> Some older releases (`OpenTeeGolf-<version>-win-x64.zip`) are an earlier browser-based version
> that is no longer developed. Don't download those: get the installer above.

### What you need

* Windows 10 or 11, 64-bit
* A graphics card from the last few years (DirectX 12). Slower PCs and laptops can use the
  **Simple (cartoon)** graphics quality, which also runs on DirectX 11.
* A few GB of free disk space
* An internet connection to build courses (playing a built course works offline)
* A launch monitor to hit real shots (optional): see below. You can also play with the built-in
  test shots (**Space** or **T**).

On Linux there is an older, untested
[0.29.1 test build](https://github.com/socman1984-hub/BigSplashGolf/releases/tag/unreal-v0.29.1-linux)
that doesn't update itself.

## Getting started

1. **Build a course.** Open the **Course builder**, find a course on the world map (all ~40,000
   courses mapped in OpenStreetMap are on it) or search by name, and build it. You can keep
   playing while it builds. The game's **How to** tab and the
   [course guide](https://socman1984-hub.github.io/BigSplashGolf/course-guide.html) walk you through
   building a course and changing it afterwards.
2. **Connect your launch monitor** (below).
3. **Tee off.** Pick your course, players, tees and weather, and press **Start**.

Your courses are kept in `Documents\OpenTeeGolf\Courses\`.

## Launch monitors

Pick yours in the game's **Launch monitor** panel.

* **FlightScope Mevo+ / Mevo Gen2, direct (no FS Golf):** close FS Golf, join the PC to the
  Mevo+ Wi-Fi network (**FS M2-xxxxxx**; the password is the device's 9-digit serial number), and
  choose *Mevo+ direct*. The panel shows the Mevo+ camera live to line up your ball.
* **Mevo+ through FS Golf:** in FS Golf choose its OpenConnect simulator connection, address
  `127.0.0.1`, port `921`. Close any other simulator software first; only one program can use
  port 921.
* **Garmin Approach R10:** pair it once in Windows Settings > Bluetooth & devices and close the
  Garmin Golf app. The game connects through the [10over](https://github.com/divotmaker/10over)
  bridge that comes with it.
* **Square Golf Omni / Home:** turn it on (no pairing) and close the Square Golf app and anything
  else using it. The game connects through the [allsquare](https://github.com/divotmaker/allsquare)
  bridge that comes with it.
* **Rapsodo MLM2PRO:** through the free MLM2PRO Connector.
* **Garmin Approach R50 (experimental, not yet tried with a real R50):** through the community
  [KG2L Universal R50 Connector](https://github.com/chrisk8635/R50-Universal-Downloads), an
  unofficial, unsigned program that needs another simulator program installed (its instructions
  say which). Keep that simulator closed, choose Connect on the R50 and pick it there, and run the
  connector in its muni mode (port 921).
* **Uneekor (experimental, not yet tried with a real one):** through the community Uneekor Connector,
  sending to this PC, port 921.
* **Other launch monitors:** any that [rēlā](https://docs.rela.golf) supports (SkyTrak,
  GC2, Nova and more: in rēlā send to this PC, port 921), and any device or bridge that speaks the
  open [Flight Relay Protocol](https://github.com/flightrelay/spec).

If the R10, Square Golf or an FRP device connects but no shots come through, send us
`bridge-log.txt` on the Discord. If rēlā, FS Golf or another connector on port 921 connects but
no shots come, send `port921-log.txt` instead: everything the connector sent the game. Both are in
`%LOCALAPPDATA%\OpenTeeGolf\Saved\Logs\`.

## What's in it

* Every course mapped in OpenStreetMap, built on real terrain: 1 m lidar in the US and in many
  countries, global elevation elsewhere, with real tree heights, buildings, roads and car parks.
  Have better heights of your own? Add them in the course builder as a GeoTIFF and the course is
  built on those.
* Ball flight, bounce and roll from OpenFairway, with surfaces that each play their own way.
* Live weather at the course or any preset, with wind, rain, storms and the real sun position.
* A driving range, nine holes of putt-putt, local and online multiplayer, several game formats,
  round history with stats and replays, and a virtual caddie.
* A course editor and an in-round course designer to change holes, shapes, grass, trees and the
  ground itself. Every save keeps the version before it, a few KB each: compare them on the map, or
  go back to one.
* Your own AI assistant (Claude Code, Claude Desktop, Codex) can look at a course beside photos of
  the real one and fix its trees, grass, buildings and water: see
  [docs/ai-assistant.md](docs/ai-assistant.md).
* A live data feed for floor projectors, dashboards and other programs on the same PC: see
  [docs/live-feed.md](docs/live-feed.md).

The [website](https://socman1984-hub.github.io/BigSplashGolf/) has screenshots and what's new in each
version, and the [release notes](https://github.com/socman1984-hub/BigSplashGolf/releases) have the
full list.

## Data sources

Big Splash Golf contains no map, photo or course data. Each copy downloads what it needs, for its own
player, from free public services (details and terms in [NOTICE.md](NOTICE.md)):

* Course shapes and buildings: © OpenStreetMap contributors (ODbL)
* Elevation: USGS 3DEP (public domain), national lidar from the Netherlands, England, Scotland,
  France, Flanders, North Rhine-Westphalia, Norway, Denmark, Canada, Japan and Australia (see
  NOTICE.md), and AWS Terrain Tiles
* Tree heights: Meta & World Resources Institute canopy height maps (CC BY 4.0)
* Aerial photos: USGS/USDA NAIP (public domain) and Esri World Imagery
* Weather: Open-Meteo (CC BY 4.0)

Please don't commit built courses, downloaded imagery or caches to the repository. They contain
third-party data with their own licences; anyone can rebuild a course in a minute.

## For developers

Bug reports and pull requests are welcome, and the [Discord](https://discord.gg/YNsyWkCayd) is the
place for questions and ideas.

* `unreal/OpenTeeGolf/`: the game (Unreal Engine 5). Start with
  [the game module's README](unreal/OpenTeeGolf/Source/OpenTeeGolf/README.md), which covers the
  code's layout and how to build it.
* `unreal/OpenTeeGolf/Plugins/OTG*`: self-contained pieces you can reuse in your own project, each
  with a README: ball physics, launch monitor client, minimap, wind box, shot tracer, weather
  sound, `.glb` reader and UI kit.
* The Node.js code in the repository root (`server.js`, `lib/`, `public/`) is the **course
  helper** the game runs hidden in the background: it builds courses from OpenStreetMap, elevation
  and imagery. It is not a separate game to play.
* `unreal/`: course building, asset and release scripts.
