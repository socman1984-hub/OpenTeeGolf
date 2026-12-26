# World

The course built in the level at run time from an exported folder, without the Unreal Editor.

`AOTGRuntimeCourse` (`Public/World/OTGRuntimeCourse.h`) holds what the parts share: the course data,
its pictures and the ground material. It builds the parts in order, all at once (`Build`) or a step
a frame (`BuildInSteps`, for the loading screen), and gives the rest of the game one place to ask.
Each part is a class of its own (`Public/World/OTGCourseParts.h`):

| Part | Files | What it builds |
|---|---|---|
| `FOTGCourseGround` | `OTGCourseGround.cpp`, `OTGCourseSculpt.cpp` | The heightmap as tiles of mesh (four levels of detail), the ponds' banks lifted clear of the water, the ground's height anywhere; the ground shaped in a round (the designer's Ground tab), only the tiles it touched drawn again. |
| `FOTGCourseWater` | `OTGCourseWater.cpp`, `OTGWater.cpp`, `OTGRiverRocks.cpp` | Ponds, creeks and the sea, as Tidewright water or the game's own; the water's height over a point. |
| `FOTGCourseTrees` | `OTGCourseTrees.cpp` | Trees and rocks as the tree design has them, and picking them in the tree designer. |
| `FOTGCourseFarLand` | `OTGCourseFarLand.cpp` | The land beyond the course: the real land round it, or hills made up. |
| `FOTGCourseProps` | `OTGCourseProps.cpp`, `OTGHouses.cpp`, `OTGArchitecture.h`, `OTGPaving.h`, `OTGCars.cpp` | Cart paths, bridges, mapped buildings, Hearthline houses, roads and parking. The player's own (below): `BuildPlaced` makes each building. |
| `FOTGCourseTurf` | `OTGCourseGrass.cpp` | The grass and the turf's colours, as the grass designer has them, and the `OTG.Grass.*` commands. |

Each part reaches the course through its `Course` pointer. The parts are plain structs; the course
reports their objects to the garbage collector (`AddReferencedObjects`).

## Distant hills and woods

Courses with `farland.json` use their existing elevations and up to three satellite photos.
`M_FarLand` projects the photos in world metres. The mesh's first UV channel carries valley
shelter and a shoreline mask. `LandCover` measures green dominance, brightness and local
contrast in the original sRGB pixels. Each layer gets a linear RGB map up to 1024²
with weights for woodland, open vegetation and bare ground. Water, possible snow and
deep shadow reduce confidence. These are estimates, especially in overexposed imagery.
`M_FarLand` crossfades the maps with their photos, using slope to separate exposed rock
from flatter bare areas. Farcrest's tiled detail map adds grain and normal variation at
three scales. Tilted seams and sheltered soil patches break up the exposed faces.

The shader reads a coarse mip of each photo for local exposure, using the same
crossfade as the sharp samples. A soft brightness curve lifts baked shadows and
compresses bright, yellowish patches on dry ground. Water and rock receive less
correction. Snow and land cover are determined from the original pixels.

### Where the course meets the surrounding terrain

`FTerrainMargin` measures distance on both sides of the exposed edges of
the drawn ground tiles, including gaps inside the course. It ignores seams
between adjacent drawn tiles. On detailed courses the ground and far land
materials share a 1024² world-space map with padding around the course.
Banff uses 2048² for the same map when building plots are available.
The original photo supplies 2 m samples of vegetation, canopy, neutral
paving and pale aggregate. Mapped roads take precedence. Yard colours
are applied on the exposed survey mesh and fade out towards the join.
RGB holds satellite-derived ground colour at four times linear intensity.
Alpha blends that colour and shared surface detail across a varying width
of 52–112 m. The lie map protects playable ground and mapped water.
Where the photo shows forest, tree clusters can cross the join.
Their roots follow the drawn mesh.
Only the scenery mesh eases toward the course elevations at the join.
This adjustment fades out when the surveys disagree by more than 1 m
after accounting for the export offset, reaching zero at 4 m.
The course heightfield and collisions are unchanged.

Rebuild `M_CourseGround_Runtime` and `M_FarLand` together using
`OTG_RUNTIME=1` and `OTG_ONLY=forest`. If either material lacks the
`MarginUV` parameter, the original terrain placement is used.

### Valley floor and settlement detail

On detailed courses `FSiteMap` reads the innermost original photo, at up to
2048². Its `LandUse` texture holds blue-green water, narrow bright corridors,
clusters of contrasting roof-sized patches and contact shade in RGBA order.
The map is skipped above 14 m per texel. Streams and lakes combine photo
colour with grade, elevation, shore colour and a view-dependent sky tint.
The wider photos still contribute water colour. These visual effects leave
the course's actual water bodies and ball physics unchanged.

Roads need continuity in both directions with darker neighbours across
the line. Pale blocks can also pick up town coverage when strong evidence
surrounds them on opposite sides within roughly 120 m. The search only
uses the original detections. A patch of town needs repeated light/dark transitions, other
possible roofs nearby, gentle slopes and room clear of the banks, roads,
drawn course tiles and mapped building footprints. `BuildSettlement` adds
up to 1,800 estimated roof and wall blocks between 800 m and 5.4 km from
the centre. They share one scenery mesh, without collision. Bright fields,
pale rock, shadows and low-resolution imagery can mislead these estimates.
No external map data is required.

The rock material separates tilted bedding from vertical fractures and
debris in sheltered folds. The mountain light calculation adds warmer
sunlit ribs and valley haze toward a low sun. The directional light applies
shaft occlusion on mountain courses. Ultra Dynamic Sky also enables its
volumetric cloud rays when the main cloud layer is raised.

`BakeHorizons` samples the elevation grid along eight compass bearings on course
load, storing maximum uphill slopes in two linear RGBA textures. `M_FarLand`
and `M_FarWoods` share them. The sky light direction selects the two nearest
bearings for soft ridge shadows. Opposing slopes estimate how much sky reaches
a hollow. This approximates distant terrain shadows and misses small occluders.
It leaves the playable terrain's own shadows alone. Overcast skies and rain
reduce directional shading through `MPC_Weather.Overcast`.

The extra haze increases with distance, is strongest low in valleys and warms
at low sun angles. `OTG.Uds.ClearFog` scales Ultra Dynamic Sky's base fog in
fair weather (default 0.72, 1 for the original density). It returns to the
sky's normal fog density in rain or full cloud. This setting affects the whole
scene, independently of the distant terrain material.

For distant summits, the alpha channel of each cover map records how white and
neutral the satellite pixels are. `SummitSnow` checks the original height samples
at least 500 m above the course. It restores the course altitude, height offset
and curvature correction, excluding the raised horizon and added rock relief.
The first 100 m elevation band with at least 16 samples and a mean snow score of
15% sets the transition. With no qualifying band there is no added snow.
UV1.x carries the gradual elevation transition. The material checks the local
photo again, favours sheltered ledges and leaves steep rock and vegetation exposed.
This estimates snow from the imagery, independent of live weather.

Beyond the course square the base relief varies by up to 9 m, with up to 19 m of
additional relief on steep, bare slopes. The variation fades out near sea level.
On detailed courses, `FPeakDetail` carves exposed mountain terrain: the survey's
points are 100 to 170 m apart there, which leaves smooth domes. Cells are cut five
to a side and their heights follow a curve through the survey. `Carve` then adds
ribs and gullies 560, 250 and 115 m apart that run down the slope, each size
branching off the one before, and teeth and notches along the tops. Slope and the
original rock, snow and forest estimates control the strength; a steep face with no
trees counts as rock. It starts 180 m from the course's own ground tiles and fades
from 9 to 16.5 km. Shared points along the edges keep neighbouring cells closed.
The scenery tiles add the same carving (`Relief`), so the two meshes agree where
they meet. The original grid still locates trees, then `FitRoot` follows the
refined triangles.
The survey still drives the broad horizon shadows and snow line. Set
`OTG.FarLand.Peaks 0` before loading to see the previous mesh.

The highest drawn terrain within 12 km (limited to the inner 80% of the
export radius) sets a suggested cloud base 225 m higher, capped at 5 km in
level space. This only applies when the terrain rises over 400 m above the
course reference. Both Ultra Dynamic Sky and Meridian keep their existing
base if higher. Ultra Dynamic Sky uses lighter cloud edges and softer native
cloud shadows driven by the existing wind and sun. Meridian reduces the
surface shadow strength. Set `OTG.FarLand.Clouds 0` before load to compare,
or launch with `-fixedclouds` to start Ultra Dynamic Sky with the same formation.
The wind still moves clouds during captures.

Beyond the drawn ground tiles, `BuildWoodland` takes the finest available
satellite layer at each site, out to 9.6 km from the course centre. The central
sample must show woodland. A 3×3 neighbourhood then identifies continuous
stands, including forest on flat valley floors. Where the evidence is mixed,
slope and `StandCover` still shape clearings. The steep-slope and alpine limits
apply to stands. Each root is checked against the vegetation and land-use
maps, building plots and the actual terrain triangles.

Sampling density falls with distance. A fixed seed and reservoir sampling
limit placement to 96,000 stands with up to five trees each. The three
shared meshes in `OTGForestCrowns.h` have four screen-size levels. Nearby
trees have individual boughs and trunks. Distant ones use a simplified
envelope. A 1024² `Canopy` mask shades the inner
12 km square. The terrain material gradually takes over the shade of distant
forest using the same satellite cover maps.

Marginal stands get shorter trees, grass and exposed soil.
On the near hills field grass occupies the lightly shaded edges of the
forest floor. Dark green patches can carry trees into flat off-course
areas under the same clearance rules. A view-angle blend into the textured
canopy helps elevated flight cameras.
The same terrain triangle lookup anchors distant trees and buildings.

On closer hills, `PlanHills` samples the course photo before turf recolouring. It
excludes every 12 m cell containing a playable surface, path or water, plus two cells
around each. `BuildHillWoods` fits individual trees to drawn ground tiles, skipping
existing dense woods. It uses up to 18,000 instances of the course's tree models
with the same materials and culling distances. These scenery trees stay out of the
tree editor and ball simulation.

`FOTGForestMix` reads the course's modelled trees at load time and samples
up to three sizes each of pine, spruce and broadleaf forms. These are visual
groups based on the course species, not a botanical survey. Position-based
variation groups similar crowns and ages together. The scenery instances use
the leaf tint channels where supported. The same stand pattern drives the
distant tree profiles. UV1.x identifies spruce, pine, broadleaf or bark
(0, 1, 2 or -1), UV1.y controls edge breakup, and UV0.y is relative height.
The background material carries the colour variation past the final trees
using its existing texture samples.

Above 500 m of rise, `SummitSnow` also checks the forest cover in each
100 m elevation band. Two well-sampled bands above the last wooded band
indicate a possible treeline. Where snow was detected, its starting band
minus 90 m provides an upper bound or fallback. Trees thin and shorten
over a roughly 360 m transition with local variation. With neither signal,
there is no altitude cutoff. Set `OTG.FarLand.TreeVariation 0` before load
to compare the previous model selection and colours. To rebuild just the
three materials (`M_FarLand`, `M_FarWoods` and `M_FarBuildings`), use
`OTG_RUNTIME=1` and `OTG_ONLY=woodland`.

`BuildHillRock` uses the same exclusion area and the drawn heights. Steep, open
slopes expose tilted ledges with broken edges that sink into the grass. Pockets of
loose earth can extend up to five metres downslope from the stone samples.
`M_HillRock` uses UV0 for cavity light and the soil blend. It combines the rock
photo with ridged normals and partly faceted lighting. Older asset builds fall
back to `M_Boulder` without the earth patches. The mesh has no collision. The driving range
skips the extra trees and ledges. Simple quality skips the additional relief,
woodland and surface effects.

`UpdateForestFloor` rebuilds the ground cover when loading or editing trees.
It combines `BuildHillWoods` and `MakeWoods` with the positions, crown sizes
and species of the rendered trees. The linear `ForestFloor` texture stores
litter, conifer cover and exposed soil in RGB at roughly 85 cm per texel
(up to 3072 square). The grass placer uses the red channel as `TreeShade`
to thin tall grass under crowns. Playable rough keeps a lighter treatment
around the trunks. The lie map and material masks protect mown surfaces,
paths, water and bunkers.

The ground reuses its thatch, gravel and soil textures. Close up it adds
scattered leaves and needles, fading them as they become smaller than a
pixel. The far land carries only broad soil and moss patches under crowns.
The runtime `OTG_ONLY=turf` pass in `build_course.py` regenerates the ground,
grass and tree parent materials together so they share the same wind field.

Low shrub and stone clusters are scenery around the buffered hillside roots.
They have no collision and never enter the ball or designer lists. Stones
cull at 95 m and shrubs at 230 m. Use `OTG.FarLand.Undergrowth 0` before
loading to compare without the floor or clusters. `OTG_RUNTIME=1` with
`OTG_ONLY=forest` rebuilds the runtime ground and far land materials from
existing textures.

Rock in a mountain's own shade is blue in the satellite photo, the colour of
water. `M_FarLand` only takes level ground for water, and removes the blue
cast from slopes (`unshaded` in `far_land_material`). On steep ground its
detail is projected from the sides rather than from above, which stretched it
down the cliffs. `T_rock_color` adds stone at 263 m and 59 m, with tilted beds
and downhill gullies over it. The photo sets how pale the rock is and where
plants grow. It is not drawn directly on slopes.

`OTG.FarLand.TreeDetail` (0.6) is how far off the distant woods keep their finer models: 1 looks a
little finer and costs about 0.4 ms more on a wooded course.
`OTG.FarLand.RealTrees` is how far from a hole, in metres, those woods are the course's own tree models
(`TakeNearWoods`): -1 goes by the foliage quality (Epic 1500, High 800, Medium 400, Low none).
`OTG.FarLand.RealTreesMax` (60000) caps them. Without Nanite they are all simple crowns.
They cast no shadows: `OTG.FarLand.RealTreesShadow 1` gives them more depth from the air, but costs 1 ms on
Majestic Springs' first tee, where it can't be seen, and 5 to 7 ms from the air.
Set `OTG.FarLand.Detail 0` before opening the course to compare the photos alone. Set it to
`1` and reload for the default look. `unreal/make_assets.ps1` generates all three materials.
For a focused rebuild, run `build_course.py` in Unreal's Python commandlet with
`OTG_RUNTIME=1` and `OTG_ONLY=farland`. Use `OTG_ONLY=hillrock` for the ledges alone.

## Daylight and morning conditions

The photographic preset is on by default outside Simple mode. It reduces
highlight saturation and contrast, lifts cool shadows and adds a soft green
tint to the indirect sky light in shade. Use `OTG.Look.Photographic 0` to
compare the previous grade and sky fill. The player's brightness still
applies. Directional lights use a 36 cm contact trace for small shadows
under foliage and objects.

In broken cloud, `M_PassingCloud` projects a moving pattern through the
directional light for both Ultra Dynamic Sky and Meridian. This approximates
lower clouds and follows the wind bearing. It can drift even on a calm hole.
The pattern is procedural and independent of individual clouds in the sky.
The sky's own light function returns in clear weather, overcast and rain.
Set `OTG.Weather.PassingShade 0` to use the native shadows alone.
The extra drift leaves ball flight and the wind meter alone.

At a morning tee time, `ApplyMist` samples the current hole and compares
the terrain with a ring roughly 25 m away. Mist reaches higher above dips
and open water, tapering toward ridges. Rain and fog can still cover the
whole hole. The Weather panel's ground mist choice controls its density,
including None. Automatic sun placement uses afternoon conditions.

`OTG.Look.Dew` scales the morning sheen independently of mist. The weather
collection passes dew to both the mown blades and the ground below them.
Humidity and still air favour it. Wind, freezing temperatures and high sun
reduce it. Rain replaces the dew as the turf soaks through. Dew has no
effect on ball physics. Rebuild the runtime turf and cloud materials with
`OTG_ONLY=turf` and `OTG_RUNTIME=1` in `build_course.py` when updating a
local asset library. Older materials ignore the extra collection parameter.

## Mown grass

On detailed quality, the ground and optional mown blades use the same
world coordinates for growth, wear and mower passes. The final pass
follows the inside of a fairway or green using the exported distance
fields. Stripes respond to the camera, sun and cloud cover. Turning
off stripes in the course editor also stops the alternating blade lean.
Old divots and repaired pitch marks are fixed visual details. They
fade with distance and never change the lie, elevation or ball roll.

Set these before loading a course. Both default to 1 and accept 0 to 2.

* `OTG.Grass.MownVary` adjusts the variation in growth and dryness.
* `OTG.Grass.MownWear` adjusts the strength of wear marks.

The Grass tab offers creeping bentgrass, Bermudagrass, perennial ryegrass
and fine fescue as additional textures. They use the existing texture and
mix slots. Existing courses keep their selections. The texture changes
surface detail, while the optional 3D blades retain the cut's height.

For a material-only rebuild, run `unreal/build_course.py` with Unreal's
Python commandlet, `OTG_RUNTIME=1` and `OTG_ONLY=turf`. If running a
temporary copy, set `OTG_SCRIPT_DIR` to the directory containing
`make_turf.py`. This reuses imported maps and imports missing pairs.
Use `OTG_ONLY=species` to reimport just the four species after rebaking
them. Run the full asset build after changing the default source maps.

## Bunkers

`RoundBunkers` smooths the mapped outline while preserving its area.
The bank starts level with the surrounding slope to keep the lip smooth
where the edge crosses the height grid.
The resulting mask sets sand lies. A plane fitted to the surrounding turf
estimates how much of the bowl is already in the heightmap. Shallow bunkers
get the missing depth in memory, up to 93 cm at the centre of a wide bunker.
The ball and ground tiles read the same heights. The closest tiles subdivide
twisted quads around sand to follow the ball's bilinear height more closely.
The export and saved ground edits stay on disk as authored. Launch with
`-sharpbunkers` to use the exported shapes and elevations.

The ground material uses the sand selected in the Grass tab. Lip shading
follows the sun and cloud cover. The rough grows taller at the cut. Rake definition
falls off on steep banks, at the turf edge and under scattered footprints.
The footprints are fixed in course space. The most recent shot from sand
leaves a visual scuff along the launch direction until the next bunker shot
or the start of a new hole. Set `OTG.Bunker.Style` before
loading a course to choose a finish. The default, `0`, uses the course name,
selected sand, sea mesh and scenery survey. The overrides are `1` parkland,
`2` coastal, `3` links and `4` desert. The sand palette controls still apply.
Rebuild the runtime material with `unreal/make_assets.ps1`. For an existing
asset installation, `OTG_RUNTIME=1` and `OTG_ONLY=turf` in the
`build_course.py` commandlet rebuild the ground and grass materials.

## Ground texture resolution

The detailed ground uses 4K colour and normal maps for raked sand and the Big Splash Golf tee,
fairway, fringe, putting green, rough and deep rough. If either map is missing, the course loads the 2K
pair. To use less video memory, run `OTG.Turf.4K 0` before loading a course. Set it to
`1` to prefer 4K again. This setting also applies to Fab surfaces with both sizes.
Course texture choices keep the same names at either resolution.

To regenerate the source maps, run `python unreal/make_grass_textures.py` and
`python unreal/make_bunker_texture.py` from the repository root for the 2K files in
`unreal/textures`. Run both again with `--size 4096` for `unreal/textures/4k`.
Add `--cut green` to the grass command to bake just the putting surface.
The generators need NumPy and Pillow, plus Numba for grass. Run `unreal/make_assets.ps1`
to import the maps and rebuild the runtime material.

## Pond and creek shorelines

At course load, `PlanShoreline` uses the scenery survey, elevation, location,
sea export and course name to choose a style. Set `OTG.Water.Region` before
loading the course to override the estimate. The default is 0 for automatic.

| Value | Setting | Shoreline |
| --- | --- | --- |
| 1 | Parkland | Mud, silt, reeds, cattails and fallen branches |
| 2 | Wetland | Darker water, sandy margins, lily pads and dense shallows |
| 3 | Mountain | Clearer water over gravel, cobbles and larger boulders |
| 4 | Coastal | Sand, pale grasses, stones and driftwood |
| 5 | Resort | Short grass, gravel and stretches of fitted stone |

Tidewright and Easy Waterscape ponds use the same regional colour and
absorption settings. The ocean keeps its own settings. A saved
`water_design.json` takes precedence for the bank and bed. Automatic
planting skips ponds with an edge or bottom of their own and leaves space
for placed plants and retaining walls.

The course designer's Water tab sets each pond's type, or every pond's
(`type` in `water_design.json`, and the fifth value of each pond there):

| Type | Pond |
| --- | --- |
| `natural` | The regional planting above (the default) |
| `clean` | Nothing scattered round it |
| `swamp` | `FOTGShoreline::Swamp` adds tall reed beds, cattails, low water grass, lily pads, duckweed and dead trees over a mud bottom |

`ApplyPondTypes` colours the water and `BuildShorelines(.., true)` plants the
ponds again when a type changes, without a reload. Streams keep the regional
style. Simple graphics has its own flat water and no planting, so a swamp
looks like any other pond there. `OTG.Ews.Param` sets any Easy Waterscape
material parameter live.

Swamp reeds grow in stands up to 88 cm deep. Shorter fans of grass extend
past them into water up to 1.48 m deep. The grass tips follow the water
level as the bed slopes away. Duckweed and surface litter gather in the
same patches, leaving open water between them to reflect the sky. The
designer's planting brushes still use their original meshes.

Swamp reeds, water grass, sedges, duckweed and surface litter use three mesh
detail levels per variant. Up close, reeds have round canes and fine seed
sprays. As a clump shrinks on screen, Unreal switches to simpler strips and
groups small floating leaves into patches. The same clumps stay in place
at each level. Only the taller grasses cast shadows on the swamp banks.
Keep random draws independent of detail when changing the reeds so the
stems and seed heads line up across transitions.

Shoreline reeds, cattails, sedges and water grass (including plants placed
with the Water tab) use `M_Prop_marsh`. The vertex shader reads the flag's
downwind direction and gust speed from `MPC_Wind`, bending each clump about
its own pivot. Motion fades from 19 to 34 m. Unreal skips the offset beyond
37 m and caches shadows using the resting silhouette. Pads, floating debris
and dead wood remain still. Simple graphics and
older scenery packs without this material keep the static prop material.
To regenerate only this material, run `build_course.py` in Unreal with
`OTG_RUNTIME=1` and `OTG_ONLY=marsh`. The full asset build includes it.

`BuildShorelines` walks rounded pond outlines and both sides of river
splines, searching for the ground crossing at water level. Separate spatial
fields cluster stones and sedges and leave open stretches. Reeds favour
shallow shelves. The dry part of the water mask varies along the bank.
The instances have no collision and avoid maintained turf and paths.
Ball physics, lie data and exported surface masks stay intact.

Short channels (8 to 75 m) also get banks. They use more closely spaced
samples with a 3 m margin at each end for the water fade. On short or
narrow reaches, smaller clusters follow the local channel width.
Midstream boulders only appear in wide mountain rivers.

On creeks under 12 m wide, `PlanCreeks` smooths a narrow strip of rendered
terrain along the bank. A 5×5 filter softens the steps left where the bed
crosses the height grid diagonally. A minimum slope from the bed keeps
the thin ridge beside the main river above water. The effect fades out
toward the channel floor and surrounding turf. The mesh, normals, stones
and plants all use these heights. The exported terrain and water bodies
stay unchanged.

For flat creeks under 12 m wide, `FitCreek` samples both banks every metre.
Where the water would sit above the lower bank, it lowers the local spline
by up to 25 cm and tapers its ends into the rounded bed.
`ReachBanks` widens every other creek under 12 m to where its banks rise through
the water, measured along the drawn curve. It stops before the far side of a thin
bank, and leaves places with no bank in reach (a pond's mouth) as they were.

Exposed stones deflect the current. The water mesh has extra columns across
wide channels to localize the ripples and foam near those stones. The material
uses its existing rapids input. Other rivers keep the original eleven columns.
Use `-oldriverbanks` to disable regional water and shoreline detail.

## Mapped buildings

`BuildHouses` fits Hearthline residences first. `BuildArchitecture` then
uses the remaining mapped outlines to make wings with level eaves and
stepped bases. Roofs can be hipped, gabled or flat with a parapet.
The footprint seed, use, scale and course region determine the mix of
brick, stone, plaster, lap siding and vertical boards. The clubhouse
estimate from the first and tenth tees and ninth and last greens also
guides window proportions and covered entrances. The Banff Springs landmark has
a separate approximate layout, selected by course and footprint dimensions.
The elevations and architectural details are artistic estimates. The
original footprint and collision height in the ball simulator stay intact.
Only buildings with a replacement mesh are added to the list that removes
the export's blocks. Use `-oldhouses` for the original export.

`OTGClubhouse.h` fits a tiered pavilion at Banff's mapped clubhouse.
The entrance walks share the path mask and respect custom paths.
For the instanced trees, yard detail and window shading, regenerate
`M_FarWoods`, `M_FarLand` and `M_Prop_building` together with
`OTG_RUNTIME=1` and `OTG_ONLY=scenery` in `build_course.py`. This mode
reuses existing textures and leaves the packed ground material alone.

`BuildingGroundAt` samples the rendered ground tiles or the triangle
underneath each point on the surrounding survey. The temporary height
grid is released once the buildings are placed. The distant settlement
samples nine points per building and skips sites with excessive relief.
On generated buildings, the fourth colour component carries the
`EFinish` identifier. `MeshFromGlb` places it in UV1.y, and UV2 holds
height above grade and distance to the eave, or local pane coordinates
on glass. This lets rain streaks, splashback and window reveals follow
the actual geometry. Other props keep their usual two UV channels.
The dimensions and tag values must match `prop_material` in
`build_course.py`.

Rebuild the mapped and distant building materials and the house
exterior and brick parents with `OTG_RUNTIME=1` and `OTG_ONLY=buildings`
in `build_course.py`. This reuses existing textures. Check the
`Architecture` and `Building details` log lines. For a reproducible
clubhouse view on Majestic Springs, use `OTG.Round.Time 15`, then
`OTG.Round.LookAt 92114 140100 1890 3040 450 -116`.

### Roads and parking

`SurveyRoads` reads the loaded aerial photo before mask packing. Neutral
pixels next to mapped pavement can extend its edge by up to half a metre.
The survey leaves the play, path and water masks alone. Without a photo,
the same layout uses the exported road mask and default occupancy odds.
The temporary CPU scores are released after prop placement.

`OTGPaving.h` traces the road contour near play, buildings and lots. The
ground keeps its existing asphalt layer. The outer pavement, gravel,
curbs, repairs and paint use mesh colours with `M_Prop_bridge`. No extra
texture, ground sampler or material rebuild is needed. Entrances use the
generated doors, nearby paths and the local grade. A custom
`paths_edit.json` disables automatic entrance connections.

The car pack reuses mapped spots and fills a fraction of the remaining
off-play bays in `parking.json`. These extra cars are visual only.
Older exports can still infer stripes from mapped cars. Use `-nobaylines`
to omit markings or `-oldpaving` to skip the new paving and extra cars.
The log reports survey, mesh and vehicle counts under `Aerial roads`,
`Paving` and `Parking`.

## House finishes

The 800 homes nearest to play are Hearthline houses (`OTG.Houses.Most`, read as
the course loads). Homes past that are simple buildings: a course inside a big
estate has thousands, and they took minutes to make.

`OTGHouses.cpp` assigns a finish per house when merging the Hearthline meshes.
Pitched roofs use architectural asphalt, standing-seam metal or terracotta. Modern
flat decks use membrane. Some Cape Cod and Craftsman houses use cedar shakes in
place of lap siding, and some stone walls and foundations use cut limestone.
The original plugin materials remain the fallback if the game assets are missing.

The regional survey favours standing seams in the mountains, cedar on
the coast and tile in warm and desert climates. Perimeter samples help
seat porch skirts on uneven grades. Foundation courses darken near
the ground. The game's exterior and brick materials use world-space
weathering over their existing texture maps and follow the same wetting
and drying cycle as the course.

Asphalt roofs use one of eight colours from `ShingleColours` in `OTGHouses.cpp`.
The footprint seed and nearby roofs determine the choice. The generator favours
neutral colours and avoids reusing a colour within 40 m when one is available.
The main roof, garage, porches and dormers share a vertex tint. All colours use
the same asphalt texture set and material at both resolutions. To inspect the
assignments, launch with `-LogCmds="LogOTGHouses Verbose"` and look for
`shingles` in the log. See `unreal/textures/houses/shingle-colours.jpg` for samples.

The same 40 m spacing rule applies independently to 12 siding paints, eight
brick colours and six cedar stains. See `unreal/textures/houses/wall-colours.jpg`.
Lap siding and board-and-batten share a paint, with lighter board-and-batten
gables on painted houses. Brick walls, foundations and chimney stacks on one
house share a finish. The `walls at` lines in the verbose house log list the
colours used on each house.

Each house gets one of 20 coordinated trim, shutter and door schemes from
`Accents` in `OTGHouses.cpp`. The main wall's brightness sets the contrast.
The hues of the main wall, siding and brick can each exclude a scheme, even
when the brick is only on a chimney. The same 40 m preference applies to
the whole scheme. See `unreal/textures/houses/house-accents.png` for example
pairings. The verbose `accents` log lists sRGB hex values in that order,
with 000000 for styles without shutters.

Hearthline's `ApplyStyle` builds the unscaled model, so its active materials
are available before the final `Rebuild`. Set the three paints between these
calls to preserve their separate vertex colours in the shared trim section.
Sashes and gutters that matched the original trim follow the new trim.

Garage doors use the Hearthline `GarageStyle` and `bGarageWindows` settings.
`GarageDesigns` weights six designs by house style. `ApplyGarage` picks one
of seven finishes using the final trim, shutters, entry paint and wall colour.
Modern garage wings can have their own wall finish. Wood tones use the
existing painted material. Designs and colour choices each prefer variety
within 40 m and have separate seeds from the other house features.
The verbose `garage` lines report only doors that fit the final model.
See `unreal/textures/houses/garage-doors.png` for examples of the six designs
using colours assigned on Valley Country Club.

`house_brick_material` in `build_course.py` builds `M_HouseBrick` from the
Hearthline maps. It separates clay from mortar using the red and blue channels
of that specific texture. Check the colour separation if replacing those maps.
Earlier builds without this material keep Hearthline's original brick tints.

Run `python unreal/make_house_textures.py` with NumPy and Pillow to bake both
sizes under `unreal/textures/houses`. Use `--only ArchitecturalShingles` for
one finish. `tiles.json` specifies the square repeat in metres, with V running
down the slope. Each set has sRGB colour, DirectX normals and a linear ORM map
(red occlusion, green roughness, blue metallic).

`unreal/make_assets.ps1` builds the material instances in
`/Game/OpenTeeGolf/Game/Runtime/Houses`. Each streams from its 4K set, using the
2K source if the 4K set is incomplete during import. For a custom mesh, use
one UV unit per metre and white vertex colours for the original finish.

## Also here

| File | What it is |
|---|---|
| `OTGGrass.h`, `OTGGrass.cpp`, `OTGGrassKinds.cpp` | `otg::FGrass`: grass streamed round the camera in cells, placed off the game thread. Its kinds are the game's own blades, Megascans plants and Greensward mats. |
| `OTGGroundEdits.h`, `OTGGroundEdits.cpp` | `FOTGGroundEdits`: the ground as the designer's Ground tab shaped it, saved per course as changes to the export's heights (`ground_edits.json`); and its brushes (raise, lower, smooth, flatten, set height, roll, put back, mound, hollow, ramp). |
| `OTGMapBuildings.cpp` | The course's own (the map's) buildings one by one: `FOTGCourseProps::TrackMesh` notes which triangles of the merged building meshes are whose, and `HideTaken` leaves those in `FOTGStructures::Gone` (`structures.json` `gone`) out of the meshes' sections, with the shrubs along their walls. The ball and the trees skip them by `UOTGCourseData::SolidGone`. |
| `OTGStructures.h`, `OTGStructures.cpp`, `OTGCourseStructures.cpp` | `FOTGStructures`: the buildings, fences, roads and train tracks the player puts on a course, saved per course (`structures.json`). The designer's Structures tab and the course editor share the one list; `SaveMerged` writes only what each changed, so neither undoes the other. `OTGCourseStructures.cpp` draws them, each its own mesh, made again only when it changes. Roads are painted into the road mask; the ball meets the rest through `Solids` and `UOTGCourseData::FillStructures`. Fences an older version kept in `bridges.json` are taken over as they're loaded. |
| `OTGModModels.h`, `OTGModModels.cpp` | `otg::ModPlantMesh`: a mod's tree or tall grass as a mesh with simpler copies for further off (it can't have Nanite), one of the models `FOTGTreeDesign` can draw a species with, or a plant for the grass designer (`FGrassKind::IsMod`). Or a patch of mown blades (a mod's `turf` folder), which `FOTGCourseTurf::Grown` puts in place of the game's own on a cut (`FGrassKind::TurfMod`), drawn in the same `M_Turf_` material: its points carry what `make_turf.py cut_patch` gives ours. `FOTGCourseProps::BuildModded`: a building or object out of a player's mod (type `mod:<mod folder>/<file name>`), its mesh, pictures and materials made at run time from its `.glb`. The course keeps its outline and height, so the ball meets it and something its size stands in for it when the mod is missing. |
| `OTGTreeDesign.h` | `FOTGTreeDesign`: the tree designer's changes, saved per course; forest presets and a course's forests. |
| `OTGBiomes.h`, `OTGBiomes.cpp` | Grass biomes and forest presets, the library they're kept in (Documents\OpenTeeGolf\Library), and a course's biomes (`biomes.json`). |
| `OTGCourseDefaults.h`, `OTGCourseDefaults.cpp` | The course defaults: the grass and turf every new course starts with (Library\Defaults: `grass.json`, `turf.json`), given to a course once, the first time the game lists it. |
| `OTGPreviewStage.h`, `OTGPreviewStage.cpp`, `OTGCoursePreview.cpp` | The studio's live preview: a plot built by the course's own code in the menu's level, with its own sun, sky and camera. |
| `OTGPalette.h` | The turf's palette: one green, each cut set apart by its lightness. |
| `OTGKiteDemo.h` | The KiteDemo pack's pieces the game uses. |
| `OTGTurfBake.cpp` | `AOTGRuntimeCourse::BakeTurf`: the grass photographed into turf textures (a tool). |
| `OTGCourseShared.h` | Helpers shared by these files (private). |
