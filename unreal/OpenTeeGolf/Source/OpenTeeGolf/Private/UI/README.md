# UI

The game's Slate widgets. Their look comes from `OTGUi.h` (Plugins/OTGUiKit).

| Folder | Widgets |
|---|---|
| `Menus/` | `SOTGMainMenu` (Play, Practice, How to, Players, Settings, What's new; one file per page) and `SOTGLaunchMonitorPanel`. Their shared look is in `SOTGMenuStyle.h`. |
| `Builder/` | `SOTGCourseBuilder` (the Course builder page), `SOTGWorldMap` (the map you find a course on) and `SOTGStudio` (grass biomes and forests, with their live preview). |
| `Designer/` | `SOTGCourseDesigner` (R in a round), with `SOTGGrassDesigner`, `SOTGTreeDesigner`, `SOTGBridgeDesigner`, `SOTGStructureDesigner` (buildings, fences, roads and train tracks) and `SOTGGroundDesigner` (the ground's shape) on its tabs. |
| `Editor/` | `SOTGCourseEditor` (the course editor), `SOTGEditCanvas` (its map), `SOTGMowSwatch`. |
| `Hud/` | `SOTGHud` (the round's HUD), `SOTGPanels` (the weather and test-shot panels), `SOTGRange` (the range panel). |
| (here) | `SOTGLoading` (the loading screen). |

The minimap and the wind box are plugins (Plugins/OTGMinimap, Plugins/OTGWindIndicator). Each
folder's `*Shared.h` or `*Style.h` holds helpers private to that folder.

## The add-ons' walkthrough

`Menus/SOTGMainMenuAddOnTour.cpp`: a window over the menu, in either menu style, that takes a new
player through every add-on and anyone else through the ones added since they last played. Its words are
in `App/OTGAddOns.cpp` and its pictures in `MenuArt/AddOns/<id>.jpg` (960 x 540). To photograph every
step, launch with `-addontourtest -GameUserSettingsINI=<a file of its own>`; an empty file is a new
player. Other test runs don't show it.

## Menu styles and course previews

The default is Modern. On Play, choose **Classic menus** or **Modern menus** to
switch layouts. Either layout offers **Settings → Game → Display → Menu style**.
The **Play test build - Classic.bat** shortcut starts with `-ClassicMenus`. It opens
in Classic and keeps style changes temporary for that session.

The same preference selects the in-round menu. Modern places its controls over
the live camera view and hides the shot HUD until play resumes. Open it with
**Esc** or the **Menu** button. **Esc** cancels a confirmation before it resumes
play. Classic keeps the centered menu. Both use the same round actions, settings,
camera controls and launch monitor panel in `Round/OTGRoundMenu.cpp`. The full
screen layout and confirmation dialogs are in `Round/OTGRoundPause.cpp`.

The arrows beside **Your courses** and **Practice games** page through five cards
at a time. Play lists all installed courses with the most recently played first.
Browsing leaves the current course selected until you choose a card.

**Course map** and **Course view** swap the preview without changing the course or
round setup. The game remembers this choice separately from the menu style.
`Menus/SOTGMenuScenery.cpp` draws the map from the loaded course. For the scenic
view, a `cover.jpg` in the course export folder takes priority over artwork in
`MenuArt`, a cached flyover in `Saved/CourseViews`, and existing course photos.

For a development preview, launch with `-menupreview=Majestic_Springs_Golf_Club`.
The game saves screenshots to `Saved/Screenshots` and exits. Add `-ClassicMenus`
to capture the original Play screen.

For a round preview, use `-course=Majestic_Springs_Golf_Club -roundmenutest -pausepreview`
with a separate test profile. This captures the round tabs and Modern dialogs
without confirming a score, leaving the hole or quitting through the exit dialog.
Add `-ClassicMenus -comparepause` to capture the Classic menu first, then run
the Modern checks on that same hole. The script closes the test process after
returning to play.
