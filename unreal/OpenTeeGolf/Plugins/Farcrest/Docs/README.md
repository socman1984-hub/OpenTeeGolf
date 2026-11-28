# Farcrest Distant Mountains

Eroded background mountains for Unreal Engine 5.8: a library of mountain meshes in six biomes, one actor that
surrounds a level with them from a seed, and an in-editor generator for making new mountains.

Farcrest is for the horizon. The mountains are meant to be seen from a few kilometres away around a playable
area (a golf course, a town, a race track, an island). They have no collision and are not a replacement for a
walkable landscape.

Publisher name in the copyright lines is the placeholder `__PUBLISHER__`.

## Contents

| Folder | What is in it |
| --- | --- |
| `Content/Meshes/<Biome>` | 30 mountain meshes `SM_FC_<Biome>_NN` (Nanite, with a fallback and three more LODs) |
| `Content/Textures/<Biome>` | Per mountain: `T_FC_<name>_N` baked normal map (2048), `T_FC_<name>_M` mask map (1024: R water flow, G deposited sediment, B sky occlusion) |
| `Content/Textures` | `T_FC_Detail` shared tiling detail texture, `T_FC_Neutral_M` neutral mask |
| `Content/Materials` | `M_FC_Mountain` master material, `MI_FC_<Biome>` look per biome, `MI_FC_<Biome>_Ground` matching ground, `MPC_Farcrest` weather parameters |
| `Content/Materials/Mountains` | One instance per mountain (parent = biome instance, only the two baked maps differ) |
| `Content/Sets` | `DA_FC_<Biome>` mountain sets used by the backdrop actor |
| `Content/Maps` | `FarcrestDemo` and one small map per biome in `Maps/Biomes` |
| `Source/Farcrest` | Runtime module: terrain generator, `AFarcrestBackdrop`, weather functions |
| `Source/FarcrestEditor` | Editor module: bake library and the `Farcrest Mountain Baker` actor |

Biomes: **Alpine** (snow peaks over forested valleys), **Desert** (mesas and buttes with cliffs, ledges and talus
aprons), **Hills** (green rolling country with woods), **Forest** (wooded ranges), **Volcanic** (stratovolcano cones
with craters and radial gullies), **Arctic** (rock peaks standing out of an ice cap).

## Quick start

1. Enable the plugin and open your level. Nanite and Shader Model 6 should be on (the fallback meshes are used
   automatically where Nanite is not available).
2. Place a **Farcrest Backdrop** actor (Place Actors panel, search "Farcrest") at the centre of the playable area,
   with its Z at ground level.
3. Set **Mountain Set** to one of `DA_FC_Alpine`, `DA_FC_Desert`, `DA_FC_Hills`, `DA_FC_Forest`, `DA_FC_Volcanic`,
   `DA_FC_Arctic`. The ring appears immediately.
4. Change **Seed** (or press **Randomize Seed**) until you like the skyline.
5. To open the ring towards a sea or a view, add an entry to **Gaps** and set its **Direction** and **Width**.

To place one mountain by hand, drag any `SM_FC_*` mesh into the level and turn its collision off. Scale single
meshes uniformly (see "Non-uniform scale" below).

## The backdrop actor

| Property | Meaning |
| --- | --- |
| Mountain Set | Mountains to pick from. |
| Far Row Set | Optional second set for all rows behind the first (for example `DA_FC_Alpine` behind `DA_FC_Forest`). |
| Seed | Same seed, same skyline. |
| Radius | Distance from the actor to the first row. Keep it larger than the playable area plus about half a mountain (4 to 6 km). |
| Arc Direction / Arc Angle | 360 = closed ring. A smaller angle gives an arc centred on Arc Direction; a small angle with a large radius gives a straight range. |
| Rows / Row Spacing | Rows behind each other. Two or three rows give the layered look with haze between them. |
| Density | 1 = neighbours just overlap. Lower leaves valleys between mountains, higher packs them into a wall. |
| Radius Jitter | Random in / out shift so the row is not a perfect circle. |
| Gaps | Open stretches: direction, fully open width, and a falloff angle over which the mountains shrink towards the gap. |
| Scale Range / Height Scale Range | Random overall size and extra vertical exaggeration per mountain. |
| Max Stretch | Random stretch along the ring, which turns round massifs into range segments. |
| Far Row Scale | Size multiplier per row outwards so the far rows stand above the near ones. |
| Sink Depth | How far each mountain is pushed into the ground to hide its skirt on uneven terrain. |
| Snow Line Variation / Tint Variation | Small per-mountain differences so repeated meshes do not look identical. |
| Cast Shadows | Mountains shadow each other and the ground. Turn off to save shadow cost. |
| Max Draw Distance | 0 = never culled. |

The actor draws one instanced static mesh component per distinct mountain, so a ring costs at most as many
draw batches as there are mountains in the set, however many instances are placed. The instances are rebuilt
from the properties when the level loads; nothing but the properties is saved in the map.

Blueprint: `Regenerate`, `Randomize Seed`, `Get Mountain Count`, `Get Unique Mesh Count`. Every property is
Blueprint read / write, so a ring can be changed at runtime and rebuilt with `Regenerate`.

### Making a mixed set

Create a Data Asset of class **Farcrest Mountain Set** and add entries (mesh, size in metres, summit height,
weight). Copy the size and height values from the shipped sets. The backdrop only uses the size to space the
mountains.

## Making new mountains

1. Place a **Farcrest Mountain Baker** actor in any level (it is editor-only and never cooked).
2. Choose **Biome** and **Seed**. Leave Size, Relief and Ruggedness at 0 to get typical values, or set them.
3. Set **Output Folder** (default `/Game/Farcrest`) and **Mountain Name**.
4. Optionally pick a mountain set in **Add To Set**.
5. Press **Bake Mountain**. The mesh, two textures and a material instance are saved and the mesh appears on
   the actor. **Random Seed And Bake** tries another one under the same name.

Generation takes about 3 seconds at resolution 1024 and about 30 seconds at 2048 on a laptop CPU; the bake adds a few
seconds for the Nanite build and texture compression.

The same function is available to editor scripts as `UFarcrestBakeLibrary::BakeMountain` (Blueprint and Python:
`unreal.FarcrestBakeLibrary.bake_mountain`). `Tools/build_library.py` in the demo project regenerates the whole
shipped library with it.

Both buttons are also callable from editor scripts (`bake_mountain()`, `random_seed_and_bake()` on the actor).
`Tools/test_baker.py` in the demo project runs them in the full editor and checks the result: a first bake at 1024
took 20 seconds in total (8 seconds generation), baking again over the same name while the mesh is on screen works,
and the set keeps a single entry for that name.

### How the generator works

The heightfield is simulated, not painted:

1. A handful of overlapping massifs along a wandering spine define where the ground is pushed up.
2. Stream power erosion (rivers cut down in proportion to the water they collect and the slope) runs to near
   equilibrium on three grid levels, which produces branching valleys and sharp divides. The steepest slope the
   rock can hold varies with a rock strength pattern and with height, giving cliffs bands, benches, steep summits
   and gentler foothills.
3. Rock buttresses are added to steep faces, then several hundred thousand water droplets carve gullies and
   lay down sediment fans.
4. Talus slides until it rests at its angle of repose.
5. Biome steps: mesas get a cap rock cliff and apron profile whose outline follows the eroded contours;
   volcanoes start as cones with craters and lava ribs and are only eroded; arctic peaks are buried to the
   shoulders in a smooth ice dome.
6. Flow, deposit and sky occlusion are measured from the final surface and baked into the mask map.

## The material

All mountains share `M_FC_Mountain`. Biome looks are instances; each mountain adds its two baked maps.
Everything below is an instance parameter.

| Group | Parameters |
| --- | --- |
| General | `BaseAltitude` (world Z of "sea level" in cm; all lines below are metres above it), `NormalStrength`, `AOStrength`, `NoiseHeight` (how much the snow and tree lines wander), `DetailStrength`, `DetailSizeNear`, `DetailSizeFar`, `DetailSizeMicro` and `MicroStrength` (fine detail for surfaces seen up close; 0 on mountains, 1 on the ground instances), `GroundBlendHeight`, `Specular` |
| Snow | `SnowLine`, `SnowFade`, `SnowMinFlatness` (snow slides off faces steeper than this), `SnowGullyBias` (snow reaches lower in gullies), `SnowSlopeBias`, `SnowCoverRange`, `SnowRoughness`, `SnowColor` |
| Vegetation | `TreeLine`, `GrassLine`, `VegetationFade`, `ForestMinFlatness`, `GrassMinFlatness`, `ForestAmount`, `GrassAmount`, `CanopyBump`, `VegRoughness`, `ForestColor`, `ForestColorB` (second, lighter forest tone mixed in patches), `GrassColor` |
| Rock | `RockColorA`, `RockColorB`, `StrataColor`, `StrataAmount`, `StrataScale` (bands per kilometre of height), `ScreeColor`, `ScreeAmount`, `GullyDarkening`, `RockRoughness` |
| Lava | `LavaAmount`, `LavaColor` (emissive in the main flow channels; 0 by default) |

Snow, tree and grass lines are world altitudes, so a taller or more exaggerated mountain automatically carries
more snow and the lines agree across a whole ring.

The foot of every mountain fades to what flat ground would look like in the same material. Put
`MI_FC_<Biome>_Ground` on a large plane or on your far terrain and the mountains merge into it without a
visible seam.

### Non-uniform scale

The baked normal map is in the mesh's own space. The backdrop actor passes each instance's stretch to the
material through per-instance custom data, so stretched and height-exaggerated instances are lit correctly.
A mesh placed by hand has no such data: scale it uniformly, or accept slightly soft lighting.

Per-instance custom data layout (4 floats): snow line offset in metres, brightness offset, `ScaleZ/ScaleX - 1`,
`ScaleZ/ScaleY - 1`.

## Lighting and weather

The material is a plain opaque lit surface, so it follows a moving directional light, Sky Atmosphere aerial
perspective and Exponential Height Fog like any other mesh. For the layered look keep a little height fog and
let the sky colour it (`r.SupportSkyAtmosphereAffectsHeightFog=True`).

Two optional hooks live in the material parameter collection `MPC_Farcrest`:

| Parameter | Effect |
| --- | --- |
| `SnowCover` (0..1) | Lowers every snow line by `SnowCover x SnowCoverRange` metres and lets snow hold on steeper ground. 1 = white to the valley floor. |
| `Wetness` (0..1) | Darkens and glosses everything that is not under snow. |

Set them with `Set Farcrest Snow Cover` / `Set Farcrest Wetness` (Blueprint, C++: `UFarcrestWeatherLibrary`) or
with a plain Set Scalar Parameter Value on the collection. Farcrest does not depend on any weather plugin. If your
weather system publishes its own values (for example a `SnowCover` and `Wetness` scalar in its own collection),
copy them across once per tick or on change.

## Budget

Per mountain (shipped library, baked with the default settings):

| Item | Value |
| --- | --- |
| Nanite source mesh | about 100,000 triangles |
| LOD 0 (Nanite fallback / non-Nanite) | about 16,000 triangles |
| LOD 1 / 2 / 3 | about 4,000 / 1,000 / 250 triangles |
| Materials | 1 section, 1 material instance |
| Textures | 2048 normal (BC5, 5.6 MB with mips) + 1024 mask (BC7, 1.4 MB) = 7.0 MB at full resolution; streamed |
| Collision | none |
| Distance field | built by the engine when the project generates mesh distance fields; instances do not affect distance field lighting |

Shared by everything: one master material, one 512 detail texture (0.35 MB).

Measured costs are in the "Measured cost" section at the end.

## Measured cost

Hardware: laptop with an Intel Core Ultra 7 255U and its integrated Intel Graphics (no discrete GPU), 32 GB RAM.
This is close to the slowest hardware Unreal Engine 5 runs on, so read the numbers as pessimistic.
Packaged Development build, 1280 x 720 window, Lumen, virtual shadow maps and Nanite at project defaults.
Scene: the `FarcrestDemo` map (28 mountains in 3 rows from 10 distinct meshes, shadows on), camera at the centre
looking along the ring. "Without" is the same view with the backdrop actor hidden. Averages over 10 to 12 seconds.

| Mode | Frame time without ring | Frame time with ring | Cost of the ring | Extra draw calls |
| --- | --- | --- | --- | --- |
| Nanite (default) | 38.5 ms (GPU 35.4) | 42.6 ms (GPU 39.5) | about 4.1 ms | 0 (Nanite does not issue per-mesh draw calls) |
| Nanite off (`r.Nanite 0`, fallback LODs) | 38.8 ms (GPU 36.0) | 41.4 ms (GPU 38.6) | about 2.6 ms | +39 (13 each in depth prepass, base pass and shadow depth) |

Game thread time was 2.6 to 2.7 ms in every case; the actor does not tick.

Memory for this ring (10 distinct meshes): about 70 MB of textures if every mip is streamed in
(10 x 7.0 MB), in practice less because distant mountains keep lower mips; about 7.5 MB of mesh data on disk
(0.57 to 1.06 MB per mesh).

Whole library on disk: 156 MB (132 MB textures, 23 MB meshes).

Re-measured after the later polish pass (more detailed demo ground, one extra detail texture sample in the
material) on the same hardware with the machine idle. Method: 14 alternating 4 second captures with the ring
hidden and shown (`Tools/scripts/bench_ab.txt`, `bench_ab_fallback.txt`), median frame time of each capture,
first pair discarded. These are the current figures:

| Mode | Without ring | With ring | Cost of the ring | Spread over the pairs |
| --- | --- | --- | --- | --- |
| Nanite | 39.8 ms | 42.9 ms | about 3.0 ms | 2.2 to 5.5 ms |
| Nanite off (fallback LODs) | 34.8 ms | 38.0 ms | about 3.0 ms, +39 draw calls | 2.2 to 6.4 ms |

A 75 second capture with the ring visible had no frame over 150 ms. An earlier attempt while another program
was compiling on the same machine showed stalls of up to 2.9 seconds with and without the ring; they went away
with the machine idle and are not caused by the backdrop.

Not measured: any discrete GPU, consoles, resolutions above 720p, and the cost with hardware ray tracing.
The engine's primitive counter did not change between the two views, so no drawn-triangle figure is given.

## Screenshots

All images are from the packaged Windows build on the hardware above.

| | |
| --- | --- |
| ![Demo, morning](Images/demo_east.png) | ![Demo, looking north](Images/demo_north.png) |
| ![Demo, evening](Images/demo_evening.png) | ![Demo, sea gap](Images/demo_sea.png) |
| ![Snow cover hook at 0.55](Images/demo_snow.png) | ![Alpine](Images/biome_Alpine.png) |
| ![Desert](Images/biome_Desert.png) | ![Volcanic](Images/biome_Volcanic.png) |
| ![Arctic](Images/biome_Arctic.png) | ![Forest](Images/biome_Forest.png) |
| ![Hills](Images/biome_Hills.png) | ![Wetness hook at 1.0](Images/demo_wet.png) |

## Tips

- Dark forest turns blue with distance under the default Sky Atmosphere. The demo maps set the Sky Atmosphere's
  `Aerial Perspective View Distance Scale` to 0.55 so forested rows stay green at 10 to 15 km.
- On a very large ground mesh turn off `Cast Shadow` and `Affect Distance Field Lighting`: its coarse mesh distance
  field otherwise shows as blocky dark patches near the horizon.
- Distance sells it. Radius 10 to 15 km with two or three rows looks far better than one row at 4 km.
- Vertical exaggeration of 1.2 to 1.5 is normal for backdrops; real mountains look flatter than people expect.
- For a golf course or other gently rolling playable area, `DA_FC_Hills` or `DA_FC_Forest` as the first row with
  `DA_FC_Alpine` as Far Row Set gives green surroundings with snow peaks behind.
- Desert mesas are small (5 km, 600 m tall). Use a smaller radius (6 to 9 km) or a larger Scale Range.
- Textures stream. If mountains look soft right after loading, they are still streaming in.

## Limitations

- Background use only: no collision, and from closer than about 2 km the 6 m texel size and missing ground
  detail show.
- Heightfield meshes cannot have overhangs or caves.
- Trees are colour and shading only; there is no foliage.
- The Mountain Baker is editor-only. The generator itself (`Generate Mountain Heights`) also runs in a game,
  but building a mesh from the result at runtime is left to the user.
- Windows (Win64) is the only platform the plugin has been built and run on.
