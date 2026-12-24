# Mistwright Fog and Mist

Placeable fog for Unreal Engine 5.8: fog volumes you can fly through, soft fog cards, ground-hugging mist, presets and
wind. Everything shares one animated world-space noise, so separate pieces of fog line up and read as one body.

Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

## Contents

1. [What is in the plugin](#what-is-in-the-plugin)
2. [Installing](#installing)
3. [Quick start](#quick-start)
4. [Fog volume](#fog-volume)
5. [Fog card](#fog-card)
6. [Look settings](#look-settings)
7. [Presets](#presets)
8. [Hugging the ground](#hugging-the-ground)
9. [Local lights](#local-lights)
10. [Wind and fog amount](#wind-and-fog-amount)
11. [Following another weather system](#following-another-weather-system)
12. [Blueprint and C++ reference](#blueprint-and-c-reference)
13. [Cost](#cost)
14. [Demo maps](#demo-maps)
15. [Limits and known issues](#limits-and-known-issues)

## What is in the plugin

| Item | Where | What it is |
| --- | --- | --- |
| `MistwrightVolume` | Place Actors panel, search "Mistwright" | A box of fog with three drawing modes. |
| `MistwrightCard` | Place Actors panel | A soft sheet of fog, the cheapest option. |
| `MistwrightWeatherLink` | Place Actors panel | Optional: copies wind and fog amount from any material parameter collection. |
| Presets | `/Mistwright/Presets` | Ground Mist, Valley Fog, Lake Mist, Sea Fog, Swamp Haze, Fog Bank, Drifting Wisps. |
| Materials | `/Mistwright/Materials` | `M_MW_FogMarched`, `M_MW_FogVolumetric`, `M_MW_CardLit`, `M_MW_CardFast`, `MPC_Mistwright`. |
| Noise | `/Mistwright/Textures/VT_MW_Noise` | One 64 x 64 x 64 tiling volume texture (1 MB). The only texture in the plugin. |
| Demo maps | `/Mistwright/Maps` | The same valley at morning, noon, dusk and night. |

The plugin is a C++ code plugin with one runtime module and no dependencies on other plugins.

## Installing

1. Copy the `Mistwright` folder into your project's `Plugins` folder (or install it to the engine from Fab).
2. Open the project and enable **Mistwright Fog and Mist** under Edit > Plugins if it is not already on. Restart.
3. In the Content Browser settings, turn on **Show Plugin Content** to see the presets, materials and demo maps.

A C++ toolchain is needed only if you install from source into a project; the Fab version arrives compiled.

## Quick start

1. Drag a **Mistwright Volume** into the level and move it so the box sits on the ground where the fog should be.
2. Set **Extent** (half size of the box in centimetres).
3. Pick a **Preset** and press **Apply Preset**.
4. Tune **Density** and **Color** under Look. That is usually all that is needed.

The fog is visible in the editor viewport without pressing Play. Turn on **Realtime** in the viewport to see it move.

## Fog volume

A Mistwright Volume is an oriented box. Fog fills it with soft, noise-broken sides and top, so the box shape does not
show. It can be drawn in three ways, chosen with **Mode**:

| Mode | How it draws | Lit by | Needs | Use it for |
| --- | --- | --- | --- | --- |
| **Marched** (default) | One translucent pass that ray-marches the box. | Sun and sky (colour read from the view), up to four listed local lights. Terrain shadows from a ground scan; no other shadows. | Nothing. | Anything outdoors, distant fog, low-end hardware. |
| **Volumetric** | Density is injected into the engine's Volumetric Fog. | Every light, with shadows and light shafts; Lumen. | An Exponential Height Fog in the level with **Volumetric Fog** on. | Fog near the camera, forests, interiors, night scenes with many lights. |
| **Hybrid** | Volumetric near the camera, marched beyond the Volumetric Fog view distance, cross-faded. | Both of the above. | Same as Volumetric. | Large fog you both walk through and see from far away. |

All three are correct from outside, from inside and while crossing the boundary: the marched pass draws the far side of
the box and clips itself against the scene depth, and Volumetric Fog is view-based by nature.

**Quality** (marched and hybrid only) sets the step count: Low 8, Medium 14, High 24. Medium and High also add the
billow warp, wisp detail and self shadowing. Steps are jittered per pixel and per frame, so temporal anti-aliasing
(TSR or TAA) smooths what would otherwise be banding. With anti-aliasing off the jitter shows as fine grain.

Other volume settings:

| Setting | Meaning |
| --- | --- |
| Extent | Half size of the box in centimetres. Actor scale multiplies it. |
| Preset, Apply Preset, Apply Suggested Size | See [Presets](#presets). |
| Hug Ground, Layer Height, Scan Resolution, Scan Channel, Scan On Begin Play | See [Hugging the ground](#hugging-the-ground). |
| Terrain Shadows, Shadow Scan Height, Shadow Scan Margin | See [Terrain shadows](#terrain-shadows). |
| Local Lights, Auto Gather Lights, Light Refresh Rate, Local Light Brightness | See [Local lights](#local-lights). |
| Volumetric Density Scale | Density multiplier for Volumetric mode only, to balance it against the marched look. |
| Hybrid Distance | Where Hybrid hands over, in centimetres. 0 reads the Volumetric Fog View Distance from the level's height fog. |
| Sort Priority | Order against other translucent objects. |

### Matching Volumetric to Marched

Volumetric mode is lit by the engine, which uses single scattering. The marched mode adds a fill term that stands in
for multiple scattering, so it reads brighter when you look away from the sun. To bring them together, set the height
fog's **Scattering Distribution** to about 0.3 and raise **Volumetric Density Scale** if needed. With **Terrain
Shadows** on (the default) and a ground scan, marched fog in a hill's shadow is dark as it is in Volumetric mode.
Shadows of trees, buildings and anything else the scan does not reach exist only in Volumetric mode; lower
**Sun Brightness** on a marched volume that lives in such shade.

## Fog card

A Mistwright Card is a single soft sheet. It faces along the actor's X axis; rotate it like any actor (pitch it 90
degrees to lay a sheet of mist on water).

| Setting | Meaning |
| --- | --- |
| Size | Width and height in centimetres. |
| Shape | **Flat** (2 triangles), **Curved** (36 triangles, bowed so it does not read as a plane from the side), **Cross** (three crossed sheets, 48 triangles, a puff that reads from any direction). |
| Lighting | **Lit**: lit translucency, so the sun with shadows, the sky, local lights and Lumen all affect it. **Fast**: unlit, sun and sky colour only, cheapest. |
| Thickness | How much fog the card stands for. Opacity = 1 - exp(-Density x Thickness). |
| Soft Depth | Distance over which the card dissolves into geometry behind it. No hard intersection lines. |
| Camera Fade | The card fades as the camera comes closer than this, so walking through it never shows a plane. |
| Depth Samples | How many times the fog is sampled through the card's thickness (1 to 6, default 3). 1 is a flat slice. 3 or more gives the pattern depth and parallax, turns the streaks of a slanted view into soft fog, and leaves out fog that would be behind geometry. Cost rises with each sample. |
| Shading Strength | Fake volumetric shading: parts of the pattern that have more fog between them and the sun are darker. |
| Visible In Ray Tracing | Keeps the card in the ray tracing scene (ray traced translucency, path tracer). |

Cards also fade when seen edge-on. Because the pattern comes from world position rather than the card's UVs, several
overlapping cards do not show repeated shapes, and a card placed at the edge of a volume continues the volume's fog.

## Look settings

The **Look** block is the same on volumes, cards and presets.

| Setting | Range | Meaning |
| --- | --- | --- |
| Density | 0 to 1 | Extinction per metre at the thickest point. Visibility is roughly 4 / Density metres: 0.02 is haze (200 m), 0.12 is a fog bank (30 m). |
| Color | | Scattering colour. Near white for water mist; tint it for smoke, dust or swamp gas. |
| Emissive | | Light the fog gives off by itself. Black for natural fog. |
| Height Fade | 0 to 1 | 0 = even from floor to top, 1 = concentrated at the floor. Volumes only. |
| Top Softness | 0 to 1 | Fraction of the layer over which the top dissolves. Volumes only. |
| Edge Softness | 0 to 1 | Fraction of the footprint over which the sides dissolve. |
| Roundness | 0 to 1 | 0 = box footprint, 1 = ellipse. |
| Noise Scale | cm | Size of the large billows. |
| Patchiness | 0 to 1 | 0 = even sheet, 1 = separate drifting patches. The average amount of fog stays about the same. |
| Detail | 0 to 1 | Fine wisps on top of the billows (Medium and High quality, Volumetric, cards). |
| Billow | 0 to 2 | How much the fog rolls and changes shape over time, independent of wind. |
| Wind Influence | 0 to 2 | How strongly the global wind carries this fog. 0 = sheltered. |
| Local Drift | cm/s | Extra constant drift for this piece of fog. |
| Sun Scatter | 0 to 0.95 | Forward scattering: glow when looking towards the sun. |
| Sun Brightness | | Sun multiplier for marched volumes and Fast cards. |
| Sky Brightness | | Sky multiplier for marched volumes and Fast cards. |
| Self Shadow | 0 to 1 | How much the fog darkens its own base and far side (marched Medium and High). |

## Presets

A preset is a `MistwrightPreset` data asset: a Look, a suggested box size and a suggested layer height. Assign one to
**Preset** and press **Apply Preset**; tick **Apply Suggested Size** first if you also want the size. Applying a preset
copies its values, so you can keep tuning afterwards and the asset is not changed.

| Preset | Density | Intended use |
| --- | --- | --- |
| Ground Mist | 0.08 | Thin, low mist over fields and roads at dawn. Use with Hug Ground. |
| Valley Fog | 0.03 | Deep fog pooled in a valley, seen from the hills around it. Level top: leave Hug Ground off. |
| Lake Mist | 0.03 | Wisps of steam fog over still water. Hug Ground on, thin layer. |
| Sea Fog | 0.04 | A broad, even bank over open water. |
| Swamp Haze | 0.03 | Heavy, still, slightly green haze between trees. Best in Volumetric mode. |
| Fog Bank | 0.12 | A dense wall with a defined front. |
| Drifting Wisps | 0.05 | Sparse, quick wisps for cards and small volumes. |

To make your own: right-click in the Content Browser > Miscellaneous > Data Asset > Mistwright Preset.

## Hugging the ground

With **Hug Ground** on, the fog becomes a layer of **Layer Height** centimetres that follows whatever is under it:
terrain, rocks, water. Press **Scan Ground** once the volume is in place. The scan traces a grid of
**Scan Resolution** squared lines down through the box against **Scan Channel** and stores the result with the actor,
so nothing is traced at runtime. Scan again after moving the volume or editing the terrain.

- Make the box tall enough to contain the ground plus the layer. Where the ground rises so far that the layer no
  longer fits under the top of the box, the fog fades out instead of being cut off.
- Water only counts if it blocks the scan channel. Add a blocking plane or change the channel if mist sinks to the
  lake bed.
- **Scan On Begin Play** rescans when the level starts, for worlds that are generated or streamed in.
- **Set Ground Heights** (Blueprint / C++) supplies the heights directly if you already have a height map.

Hugging is meant for thin mist over uneven ground. Fog that pools (a valley, a harbour) has a level top in nature:
leave Hug Ground off for those and let the terrain cut the box.

A hugging volume only marches the heights its layer can occupy, so a thin layer in a tall box still gets every step.

## Terrain shadows

Marched and Hybrid volumes cannot read the engine's shadow maps. With **Terrain Shadows** on, the ground scan is used
instead: the volume works out, for the current sun direction, where the scanned ground hides the sun, and fog there is
lit by the sky only. This is what keeps fog in the shadow of a hill dark at sunrise and sunset, and it removes the
brightness step in Hybrid mode where the hand-over crosses shadowed ground.

- It needs a scan: press **Scan Ground**, also on volumes that do not hug the ground. A volume with Terrain Shadows on
  and no saved scan scans once when play begins.
- The shadow scan is a second, wider grid. **Shadow Scan Margin** is how far it reaches past the sides of the box, as
  a fraction of the box size (1 = one box width on every side, a grid three times as wide). **Shadow Scan Height** is
  how far above the top of the box it starts, so hills taller than the box count.
- Only what blocks the **Scan Channel** inside that area casts these shadows, as a height field: hills and large
  rocks, not tree canopies you can see under, and nothing outside the margin.
- The shadows follow the sun. A world subsystem checks the sun direction four times a second and rebuilds the small
  shadow texture of each marched volume when it has turned by about a quarter of a degree. All volumes rebuild in the
  same frame, on the game thread. Measured on the test machine (Core Ultra 7 255U, editor build run as a game), per
  volume and per rebuild: **0.3 to 0.5 ms** at Scan Resolution 64, about 1 ms at 128, about 2.6 ms at 256. The six
  marched volumes of the demo map together took 2 to 3 ms per rebuild at 64. A sun that does not move costs nothing.
- **Set Shadow Heights** (Blueprint / C++) supplies the shadow grid directly.
- Volumetric mode does not use any of this; the engine shadows it.

## Local lights

Volumetric mode needs nothing: the engine lights the fog with every light whose Volumetric Scattering Intensity is
above zero.

The marched mode has no access to the engine's lights, so each volume carries a list of up to four point or spot
lights. **Auto Gather Lights** fills it with the strongest lights touching the box when play begins; **Gather Lights**
does it in the editor. Each light adds a glow computed analytically along the view ray, so lamps bloom in the fog
without banding. These glows ignore shadows: a lamp behind a wall still lights marched fog in front of the wall.
Set **Light Refresh Rate** above zero if the lights move, flicker or switch during play.

## Wind and fog amount

One wind and one fog amount apply to every Mistwright fog in the world. They live in the `MistwrightSubsystem`:

- **Set Mistwright Wind** (direction the wind blows towards, speed in metres per second). The default is 1.5 m/s
  towards +X. The subsystem integrates the wind into a scroll offset, so changing the speed never makes the fog jump.
- **Set Mistwright Fog Amount** multiplies the density of all fog. 1 = as authored, 0 = none. Use it to fade fog in
  with the weather or time of day.

Per piece of fog, **Wind Influence** scales the wind and **Local Drift** adds a constant drift. **Billow** is
separate: it makes the fog roll in place.

The values are written to the material parameter collection `MPC_Mistwright` (`WindOffset`, `Wind`, `FogAmount`),
which your own materials may read too.

## Following another weather system

Drop a **Mistwright Weather Link** in the level and set:

| Setting | Meaning |
| --- | --- |
| Source | Any material parameter collection. |
| Wind Direction Parameter | Name of a vector parameter holding the direction the wind blows towards. |
| Wind Speed Parameter, Wind Speed Scale | Name of a scalar parameter and the factor that turns it into metres per second. |
| Fog Parameter | Name of a scalar parameter that says how foggy it is. |
| Fog Source Range, Fog Amount Range | Maps the source value onto the Mistwright fog amount. |
| Update Rate | Reads per second. |

The link reads the collection by name ten times a second and calls Set Wind and Set Fog Amount. The source is a soft
reference: Mistwright does not depend on the other product, and a parameter that does not exist is simply skipped. The
default parameter names are `WindDirection`, `WindSpeed` and `Fogginess`.

If your weather system does not publish a collection, call the two Blueprint functions from wherever it updates.

## Blueprint and C++ reference

`AMistwrightVolume`

| Function | Purpose |
| --- | --- |
| `SetMode`, `SetQuality` | Switch drawing mode or marched quality at runtime (for a graphics settings menu). |
| `SetLook`, `SetPreset`, `ApplyPreset` | Change the look. |
| `SetDensityMultiplier` | Fade one volume without touching its Look. |
| `ScanGround`, `SetGroundHeights` | Build or supply the ground height data. |
| `GatherLights` | Refill the local light list. |
| `UpdateFog` | Push property changes made from Blueprint or C++ to the materials. |

`AMistwrightCard`: `SetLook`, `ApplyPreset`, `SetDensityMultiplier`, `UpdateFog`.

`UMistwrightLibrary`: `SetMistwrightWind`, `SetMistwrightFogAmount`, `GetMistwrightFogAmount`.

`UMistwrightSubsystem` (world subsystem): `SetWind`, `SetFogAmount`, `GetWindDirection`, `GetWindSpeed`,
`GetFogAmount`, `GetWindOffset`.

Volumes and cards do not tick. Moving, rotating or scaling an actor updates its fog through the transform callback.
The only per-frame work in the plugin is the subsystem writing three collection values.

## Cost

Measured in a packaged Windows Development build of the demo (`MW_Demo_Noon`), 1280 x 720, TSR, Lumen off, on a
laptop with **Intel integrated graphics (Core Ultra 7 255U, "Intel Graphics")** and no discrete GPU. This is low-end
hardware, so treat the numbers as an upper bound; a discrete GPU will be several times faster. Each figure is GPU
frame time added over the same view with the fog hidden, averaged over 5 seconds. Run-to-run noise was 1 to 2 ms
(the same measurement repeated on another run moved by that much), so read small differences with care.

| What | Fog covers about 60% of the screen (outside a Fog Bank) | Fog covers the whole screen (inside it) |
| --- | --- | --- |
| Marched, Low (8 steps) | +2.1 ms | +2.4 ms |
| Marched, Medium (14 steps) | +3.5 to +4.0 ms (+5.3 on one run) | +4.8 ms |
| Marched, High (24 steps) | +4.8 to +5.8 ms | +7.5 ms |
| Volumetric | +1 to +1.6 ms | +1.2 ms |
| Hybrid, Medium | +3.4 to +4.0 ms | not measured |
| Eight fog cards, Lit, 3 depth samples | +2.5 to +3.0 ms (cards cover about half the screen, overlapping) | |
| Eight fog cards, Lit, 6 depth samples | +3.3 ms | |
| Eight fog cards, Fast, 3 depth samples | +1.9 to +2.3 ms | |

The inside column is the median of three runs taken with the benchmark kit below. An earlier single run read much
higher there (+6.2, +8.3, +13.1 and +5.9 ms), and another read lower, so on this machine the inside figures are the
least certain in the table.

For the cards, 1 depth sample measured the same as 3 within the noise (+3.0 ms Lit, +2.0 ms Fast), so on this
machine their cost is the translucent overdraw, not the sampling.

Volumetric mode is cheap per volume because the engine's Volumetric Fog pass is already paid for. That pass itself
cost **5 to 9 ms** on this machine (two runs: 16.1 against 11.0 ms, and 23.3 against 14.0 ms, with and without
`r.VolumetricFog`). If your project does not already use Volumetric Fog, the marched mode (Medium: +3.6 to +5.6 ms
with the engine pass off) is the cheaper way to get fog on low-end hardware.

These marched figures include the terrain shadow lookup (one extra texture sample per step).

### Measuring on your own hardware

All of the above comes from one integrated-graphics laptop; **nothing has been measured on a discrete GPU.** The
packaged demo carries a benchmark kit so the same measurement can be repeated anywhere: copy the packaged `Windows`
folder to the machine and run `bench_portable.ps1` from it in PowerShell. It runs the demo three times (about a
minute each), and writes `BenchResultssummary.txt` with the CPU, the GPU and the median, lowest and highest GPU time
of every row, plus the cost over the same view without fog. It installs nothing and writes only inside that folder.
The kit is part of the demo project (`Tools/bench_portable.ps1`), not of the plugin.

How the cost scales:

- **Marched** cost is per pixel covered times the step count. It does not depend on the size of the box in the world.
  Dense fog is cheaper per pixel than thin fog, because marching stops once the fog is opaque. Lower Quality, or the
  engine's translucency screen percentage, to reduce it.
- **Volumetric** cost is the engine's froxel grid, almost independent of how many volumes there are.
- **Cards** cost overdraw: screen area times the number of layers. Fast measured about 1 ms less than Lit here;
  Fast avoids the translucency lighting volume lookups and should pull ahead with many local lights.
- CPU: no actor ticks. One world subsystem writes three material collection values per frame. With Terrain Shadows it
  also checks the sun direction four times a second. A ground scan is Scan Resolution squared line traces, plus
  about nine times that many for the default shadow margin; at 64 it took about 50 ms per volume here, once, in the
  editor.
- Memory: one 64 x 64 x 64 RGBA volume texture (about 1.4 MB with mips), plus a 64 x 64 16-bit texture per hugging
  volume.

Not measured: any discrete GPU, consoles, mobile, 1080p or 4K.

### Lumen

The demo was also run with Lumen global illumination and reflections on (software Lumen, UE 5.8, the Noon map).
Marched, Volumetric and Hybrid volumes and both card types render correctly. Marched volumes and Fast cards are
unlit, so Lumen does not change them. Lit cards pick up Lumen's bounced light through the translucency lighting
volume, which tints them slightly towards the colour of the ground they stand over. Volumetric mode follows whatever
the engine's Volumetric Fog does with Lumen.

The cost of the fog with Lumen on could not be measured on the test machine: with Lumen the whole frame took 45 to
115 ms on integrated graphics and varied more from run to run than the fog costs. The fog passes themselves do not
change with Lumen, so the figures above are the best guide. Hardware ray tracing and the path tracer were not tested.

## Demo maps

`/Mistwright/Maps/MW_Demo_Morning`, `_Noon`, `_Dusk` and `_Night` are the same valley, lake and lamp-lit path under
four lights. Each contains every preset; the ones that do not suit the hour are hidden (un-hide them in the Outliner).

| Map | Showing |
| --- | --- |
| Morning | Valley Fog (marched) against a low sun, Lake Mist hugging the water, Ground Mist, Swamp Haze (volumetric), cards. |
| Noon | Fog Bank you can walk into, Ground Mist in Volumetric mode, Swamp Haze, Lake Mist, cards. |
| Dusk | Sea Fog over the lake against the sunset, Valley Fog, lamps coming on. |
| Night | Marched fog lit by four lamp posts (local lights), Ground Mist and Swamp Haze under moonlight. |

The scenery in the demo maps (terrain, cone trees, lamp posts) is deliberately plain and exists only to give the fog
something to sit on. It uses engine basic shapes and materials under `/Mistwright/Demo`.

## Limits and known issues

- **Marched mode only has terrain shadows**, from its own ground scan. Fog under a roof, in a cave or under trees is
  as bright as fog in the open. Lower Sun Brightness / Sky Brightness on those volumes, or use Volumetric mode there.
- **Marched mode reads sun and sky from the view**: the first directional light flagged as Atmosphere Sun Light, and
  the sky light's diffuse colour. A level with neither lights marched fog with local lights and Emissive only.
- **Volumetric mode stops at the Volumetric Fog view distance** (6000 cm by default). Raise it on the height fog, or
  use Hybrid. In Hybrid the near and far halves are lit by different models; Terrain Shadows keeps them together in
  the shadow of scanned ground, but the shadows of trees and buildings end at the hand-over.
- **Volumetric detail is limited by the engine's froxel grid.** Thin layers and fine wisps blur; a layer a couple of
  metres thick is faint beyond a few tens of metres, so use Marched or Hybrid for Ground Mist seen from a distance; raise
  `r.VolumetricFog.GridPixelSize` / `GridSizeZ` quality if you need them.
- **Four local lights per marched volume**, without shadowing.
- **Positions are single precision.** The fog pattern keeps centimetre accuracy within a few kilometres of the world
  origin; very large worlds should rebase the origin.
- **The wind offset wraps every 84 km of travel**, which shows as one frame of changed pattern (once every 4.6 hours at
  5 m/s).
- **Very steep ground under a hugging volume** is sampled at the scan resolution; raise it for small volumes.
- Sun and sky colour for the marched and Fast materials come from engine view data read in a Custom node
  (`View.AtmosphereLightIlluminanceOnGroundPostTransmittance`, `View.SkyIrradianceEnvironmentMap`). These are engine
  internals; the plugin is built and tested on 5.8 only.
- Mobile, VR and ray-traced translucency / path tracer output have not been tested.

## Pictures

| | |
| --- | --- |
| ![Valley Fog, morning](Images/valley_fog_morning.png) Valley Fog from the hillside, marched. | ![Valley Fog towards the sun](Images/valley_fog_sunrise.png) The same fog looking into the sun. |
| ![Lake Mist](Images/lake_mist_morning.png) Lake Mist hugging the water. | ![Sea Fog at dusk](Images/sea_fog_dusk.png) Sea Fog at dusk. |
| ![Fog Bank from outside](Images/fog_bank_outside.png) Fog Bank from outside. | ![Fog Bank boundary](Images/fog_bank_boundary.png) Crossing its boundary. |
| ![Lamps at night](Images/lamps_night.png) Local lights in marched fog. | ![Volumetric shadows](Images/valley_volumetric_shadows.png) Volumetric mode: shadows cast into the fog. |
| ![Cards](Images/cards_noon.png) Fog cards. | ![Card seen at a slant](Images/card_slanted.png) A card seen almost edge-on (3 depth samples). |
| ![Walking through a card](Images/card_walk_through.png) Camera inside a row of cards. | ![Lit cards with Lumen](Images/lumen_cards_lit.png) Lit cards with Lumen on. |
| ![Fog Bank, Hybrid, Lumen](Images/lumen_bank_hybrid.png) Fog Bank in Hybrid mode with Lumen on. | ![Ground Mist at noon](Images/ground_mist_noon.png) Ground Mist at noon, Hybrid. |
| ![Terrain shadows at dusk](Images/terrain_shadows_dusk.png) Marched Valley Fog at dusk: the valley floor is in the hills' shadow, the top of the fog is lit. | ![Low sun, Terrain Shadows on](Images/editor_terrain_shadows_low_sun.png) Editor viewport, sun at 4 degrees, Terrain Shadows on. |
| ![Low sun, Terrain Shadows off](Images/editor_terrain_shadows_off.png) The same view with Terrain Shadows off. | |
