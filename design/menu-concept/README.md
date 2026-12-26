# Big Splash Golf menu concept

Open [the updated in-round menu](round.html) for a separate clickable Majestic Springs concept. Use the top tabs, open the scorecard or choose another hole. Escape closes a dialog or toggles the pause view. The background and thumbnail images come from the game. The flyover uses a still frame, the hole pars come from the local course, and the sample scores and settings only illustrate the interface. Nothing connects to the running game.

Open [index.html](index.html) in a desktop browser. The prototype runs locally with no server. Keep the art folder, CSS and JavaScript beside the HTML. [Compare the Play screens](before-after.jpg) or [see all nine mockups](overview.jpg). Full-size images are in [screens](screens/).

## Try the flow

- Use the left and right arrows on Play to preview five courses. Try the heart, then open Course library and filter by Favorites.
- Choose Set up round to add players and change tees, rules or weather. Quick play skips setup. Starting a round jumps to the pause menu to show the in-game design.
- Use the gear for Settings, the initials for Players, and Esc to dismiss a dialog or return. Number keys 1 through 9 follow the order on the overview sheet.

## Scope

This is a visual prototype with temporary selections. No controls connect to Unreal, external services, files or hardware. Some secondary screens and controls are illustrative. The weather, scores, profiles, connection state and course details are examples. The scenic backgrounds are AI-generated concept art except for Majestic Springs.

Select Majestic Springs on Play and toggle Course map to compare the [in-game view](screens/majestic-play.jpg) with the [map fallback](screens/majestic-map.jpg). The image is from `docs/img/ue-morning.jpg`. The map is a static rendering of the local course files, with [OpenStreetMap](https://www.openstreetmap.org/copyright) geometry, USGS 3DEP contours and stylized tree cover derived from the High Resolution Canopy Height Maps by Meta and World Resources Institute ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)). The flag marks the first tee.

The existing Play screenshot comes from `docs/img/ue-menu.jpg`. The Pebble Beach map uses the project's local course geometry derived from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) under ODbL. [Lucide icon license](art/lucide-LICENSE.txt).
