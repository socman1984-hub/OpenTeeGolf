# Automatic course scenery

The Unreal runtime builds these details when it loads a folder export. Both
loading paths capture the original aerial photo in `LoadPictures` and place
the objects after the ground, trees, buildings, paths, pools and bridges.
Use `-noscenery` to skip the new forest-edge instances, tee furniture,
wildlife, shot wear, blade contact, mowers and water response. The independent lighting, yard and bridge
changes remain active. The driving range and Simple mode skip the survey.

## Site selection

* `OTGScenery.cpp` keeps a scalar vegetation score per roughly 4 m cell,
  capped at 1024 square. It lives in CPU memory so the tree designer can
  refresh the forest edge. The ground shader still uses the same mask packs.
* `OTGRegionalEnvironment.h` estimates the growing environment from location,
  elevation, relief, sea, tree density and aerial colours. Course names can
  supply desert or links evidence. Round weather remains independent.
  The survey logs its choice and evidence under `Scenery:`. To preview
  a different profile, pass `-otgregion=parkland` or use one of the other
  keys below. This does not rewrite the export or change shot physics.
  * `parkland` is the fallback, with ryegrass and broadleaf woodland.
  * `alpine` favours conifers, granite colours and cooler light.
  * `warm` favours Bermuda grass, palmettos and humid air.
  * `desert` exposes dry soil between sparse plants and agave rosettes.
  * `links` has pale fescue, exposed sand and wind-leaning grass.
  * `pacific` uses weathered rock, coastal grass and low spreading
    Scots pines as stand-ins for cypress where the meshes are installed.
* The survey supplies default turf blends and adjusts unmanaged vegetation,
  rocks, haze and dew. Rebuild the regional ground and rock materials with
  `OTG_RUNTIME=1` and `OTG_ONLY=region` in the Unreal Python build.
* `OTGTreeHabitat.h` estimates maturity and stress from tree height, species
  and location. This keeps leaf colour, ground cover and fallen wood related
  across rebuilds. Explicit leaf colours in the designer take priority.
* `OTGForestEdge.cpp` fits low soil mounds, branching roots and patches of
  curled leaves or needles to the ground at mature trees. These are visual
  instances with no effect on the lie or ball physics. `M_RootBark` uses
  the free shrub pack's bark and normal maps along each root. Without the
  pack, roots use their mesh colours. Saplings reuse the
  nearby adult model and its material overrides. Sapling groups and tapering
  shrub patches occupy openings on the wild side of the rough. Sparse
  courses use low scrub on unmown sites. Missing optional plant packs
  leave out those models.
* `OTGCourseFarLand.cpp` samples the photo around ordinary building
  footprints on any course. The landmark hotel and clubhouse models
  keep their own footprint checks.
* `OTGAmenities.cpp` starts at each hole's back tee and prefers sites near
  paths. Tee signs show hole and par. Posts are red at 100 yards, cream at
  150 and blue at 200, measured horizontally to the green centre. Steep
  sites, trees, other objects or maintained turf can suppress a placement.
  Rakes follow bunker contours. Parked carts use the existing Kerbside pack.
  Wooden bridges from the bridge designer have weathered boards and capped
  posts. Their layout, rail settings and collision remain under designer control.

## Tee boxes

The tee detail pass uses the hole's first distant aim point or the green
centre to align marker pairs and groups of divots. Markers keep the tee
colours and positions from the round. The survey selects timber drums,
coastal blocks, turned domes or stone plinths. Signs and benches use the
same regional timber and paint colours. Simple mode and `-noscenery` retain
the original spherical markers.

The tee mask limits divots, sand fills, snapped pegs and clippings to the
cut surface. Nearby tee positions share a single scatter. Par 3s have
more groups of iron strikes. Bench and washer wear follows the actual
fixture placement. Set `OTG.Grass.MownWear` before loading the course to
adjust wear from 0 to 2. Zero also skips the loose debris.

The three runtime materials are built by the full asset pass or by running
`build_course.py` with `OTG_RUNTIME=1` and `OTG_ONLY=tee`.

* `M_TeeWear` projects colour onto the turf through DBuffer decals, keeping
  the grass normals and wetness. Contact shade uses the same material.
* `M_TeeFinish` adds grain, wear and small scuffs to the mesh colours.
* `M_GolfBall` shades the sphere with staggered rings of dimples and a
  short alignment line. Dimple detail fades as the ball gets smaller on
  screen. The active ball's contact shade stays off during flight.

## Weather and movement

The existing sky and sun controls drive cloud shadows and the low-angle
light balance. The flag, foliage and grass share gusts. Tidewright adjusts
ripple strength and wave height relative to the original settings. Easy
Waterscape ponds share their first simulation. Wave updates are limited to
meaningful shifts in wind or rain. Circling birds and feeding hares are
cosmetic. Scenery does not write the export, modify lies or add ball colliders.
Reload the course after editing tee locations, surface masks or structures to
recompute furniture placement.

## Activity during play

* A descending iron or wedge strike tears the turf just ahead of the ball.
  A low driver off a tee and a putt leave it intact. The first landing
  uses incoming vertical speed to size a pitch mark on the green. Bunker
  launches and landings displace sand visually. Shots share a pool of
  30 fragments and up to 512 marks, cleared on course unload. The ground
  material draws the six closest marks within 36 metres of the camera.
  Bunker strikes add shoe prints and rake furrows where the surrounding
  sand allows. Replaying a shot does not stamp another mark.
* On damp mornings the last four short sections of a rolling ball's path
  clear the dew on mown grass. After heavy rain shallow puddles appear on
  flat, poorly draining patches and fade as the turf dries. To rebuild just
  the runtime ground material, run build_course.py with OTG_RUNTIME=1
  and OTG_ONLY=ground in the same environment as make_assets.ps1.
* `MPC_Wind` supplies the ball position and most recent torn patch
  to the near-field procedural blades. Roots stay planted. Distant blades
  and third-party grass keep their own materials. Use `OTG_RUNTIME=1`
  and `OTG_ONLY=living` to rebuild the contact and impact materials.
* Pairs of mallards swim on surveyed lake routes, with periodic departures
  and landings. Outside hot and dry climates the month and hemisphere
  determine broadleaf color and autumn leaf fall. Use -otgmonth=10 for
  October. Designer colors take priority. Groundskeepers supervise mowers
  in open rough on dry mornings. Mowers stop near the camera. Up to four
  pairs of golfers appear on other fairways, 72 to 295 metres away.
  All of these are cosmetic. Sun, heat, wind and humidity adjust how
  rapidly surface sheen dries after rain without changing ball physics.

## Visual checks

In a development build on Majestic Springs hole 1, run `OTG.Round.Drop 54`
and `OTG.Round.TestShot`. After the flight use `OTG.Scenery.Inspect strike`
or `OTG.Scenery.Inspect landing` to look at the latest mark of each kind.
Use `OTG.Scenery.Inspect pond` or `OTG.Scenery.Inspect mower` on a course
with those features. See `Course activity:` and `Shot wear:` in the log.

Use the same `-shotpos`, `-shotrot`, `-shotfov` and `-fixedclouds` for repeat
views. Try `-weather=calm` and `-weather=windy` and use `OTG.Round.Time 7` or
`OTG.Round.Time 18` during play. Inspect the log for `Scenery:`, `Amenities:`,
`Tee wear:`, `Forest edges:`, `Tree habitat:`, `Wildlife:` and `Scenery wind:`. The normal full export logs
seven packed masks (fairway, green, tee, bunker, fringe, path and road).
Check the transition under a tree in native grass and at the edge of a
maintained cut. Look uphill and downhill for gaps beneath roots. The forest
floor reuses a single ground sampler for all three cover channels.

For the elevated shadow regression, start Majestic Springs on hole 1 with
calm weather and automatic sun direction. Run
`OTG.Round.LookAt 101000 123500 1740 17500 4320 -72` with
`r.ContactShadows 1`. Inspect the slopes beside the pond, across the
bunkers and along the cart path. They should have no stepped dark patches.
The sun uses mapped tree shadows and passing cloud shade. Its screen-space
contact trace stays off because it mistakes distant turf for an occluder.
