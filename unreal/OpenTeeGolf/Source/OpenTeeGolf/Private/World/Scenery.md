# Automatic course scenery

The Unreal runtime builds these details when it loads a folder export. Both
loading paths capture the original aerial photo in `LoadPictures` and place
the objects after the ground, trees, buildings, paths, pools and bridges.
Use `-noscenery` to skip the new forest-edge instances, tee furniture,
wildlife and water response. The independent lighting, yard and bridge
changes remain active. The driving range and Simple mode skip the survey.

## Site selection

* `OTGScenery.cpp` keeps a scalar vegetation score per roughly 4 m cell,
  capped at 1024 square. It lives in CPU memory so the tree designer can
  refresh the forest edge. The ground shader still uses the same mask packs.
* Regional choices are estimates. A high proportion of tan ground and
  low tree density favors a dry course. Elevation or strong relief at
  higher latitudes favors alpine vegetation. Low latitudes at low elevation
  favor the warm profile. Open lowland sites near water or at high latitudes
  favor links. Other sites use the temperate profile. Without imagery the
  survey can use the local trees, surface masks and course metadata.
* `OTGForestEdge.cpp` searches for openings beside groups of existing trees.
  Saplings reuse the local tree model and material overrides. Only open,
  unmown sites can receive clumps of scrub on sparse courses. Missing
  optional plant packs leave out those models.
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

## Weather and movement

The existing sky and sun controls drive cloud shadows and the low-angle
light balance. The flag, foliage and grass share gusts. Tidewright adjusts
ripple strength and wave height relative to the original settings. Easy
Waterscape ponds share their first simulation. Wave updates are limited to
meaningful shifts in wind or rain. Circling birds and feeding hares are
cosmetic. Scenery does not write the export, modify lies or add ball colliders.
Reload the course after editing tee locations, surface masks or structures to
recompute furniture placement.

## Visual checks

Use the same `-shotpos`, `-shotrot`, `-shotfov` and `-fixedclouds` for repeat
views. Try `-weather=calm` and `-weather=windy` and use `OTG.Round.Time 7` or
`OTG.Round.Time 18` during play. Inspect the log for `Scenery:`, `Amenities:`,
`Forest edges:`, `Wildlife:` and `Scenery wind:`. The normal full export logs
seven packed masks (fairway, green, tee, bunker, fringe, path and road).
No extra ground texture or shader sampler is required.
