# Third-party software, assets and data in the Big Splash Golf Unreal game

Big Splash Golf's own code is by the Big Splash Golf authors. The game's is under the Mozilla Public License
2.0 (`LICENSE-OpenTeeGolf.txt`); the course helper in `Helper`, a separate program, is under the GNU
GPL v3 or later (`Helper/LICENSE`). The source code of both is at https://github.com/socman1984-hub/BigSplashGolf
(each release's under its version tag). This game is built with Unreal Engine and includes the following.

## Engine

| Component | Terms |
| --- | --- |
| [Unreal Engine](https://www.unrealengine.com) 5.8 (Epic Games, Inc.) | Unreal Engine End User License Agreement. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. The engine's own third-party notices are in `Engine/Binaries/ThirdParty` and the engine's licence files. |

## Software (ported into the game's code)

| Component | Licence |
| --- | --- |
| [OpenFairwayPhysics](https://github.com/digitalhand/uopengolf/tree/main/Plugins/OpenFairwayPhysics), part of uopengolf (Copyright (c) 2026 uopengolf contributors; equations and calibration from [ogolf-physics](https://github.com/digitalhand/ogolf-physics)' OpenFairway): the ball physics: the fitted spin-ratio flight, turf landing and roll of revision `e8c318e3`, translated to C++ (`Plugins/OTGBallPhysics`); its flight table fits published tour averages, launch-monitor shots and a trajectory calculator, and the modern ball's measured drag is from Lyu et al. 2020 (CC BY 4.0) | MIT |
| [uopengolf](https://github.com/digitalhand/uopengolf) (Copyright (c) 2026 uopengolf contributors): the splash a ball throws up going into the water, from its OpenGolfCourse plugin at revision `1df43d3b`: the effect's materials and drops, and how they and the rings follow the ball's speed and angle (`OTGSplash`) | MIT |
| [ironsight](https://github.com/divotmaker/ironsight) (Copyright 2026 Eric Thill): the Mevo+ protocol | MIT OR Apache-2.0 (used under MIT) |
| [Flight Relay Protocol](https://github.com/flightrelay/spec) 0.1: the shot format the game reads from FRP launch monitors and bridges | CC0 1.0 |

## Plugins

| Plugin | Licence |
| --- | --- |
| Tidewright Water 0.6.0: the ponds, lakes, rivers and sea, included in compiled form | Part of Big Splash Golf (MPL-2.0) |
| Hearthline Homes 0.1.0: the houses round the course, included in compiled form with its materials and textures | Part of Big Splash Golf (MPL-2.0) |

## Programs included

| Program | Licence |
| --- | --- |
| [10over](https://github.com/divotmaker/10over) 0.2 (Copyright 2026 Eric Thill): `bridges/tenover-frp`, the Garmin R10 bridge | MIT OR Apache-2.0 (used under MIT, see `bridges/10over-LICENSE-MIT.txt`) |
| [allsquare](https://github.com/divotmaker/allsquare) 0.2 (Copyright 2026 Eric Thill): `bridges/allsquare-frp`, the Square Golf bridge | MIT OR Apache-2.0 (used under MIT, see `bridges/allsquare-LICENSE-MIT.txt`) |

## Assets

| Asset | Terms |
| --- | --- |
| Trees and plants from [Fab](https://www.fab.com) (European Beech, European Hornbeam, the Megaplant Library; Quixel Megascans, including its grasses: wild grass, grass clumps, tall grass, wheat grass, rough meadow grass, tundra grass) | Fab Standard License: included in this game in compiled form only. They may not be extracted or redistributed on their own. |
| Open World Demo Collection (its `KiteDemo` content) by Epic Games: heather, wildflowers, ferns and other plants, Scots pine, hill oak and rocks | Epic's content for use in Unreal Engine projects: included in this game in compiled form only. It may not be extracted or redistributed on its own. |
| Free Shrubs Pack by Greenleaf Vision, from [Fab](https://www.fab.com): the shrubs and bushes in the woods | Fab Standard License: included in this game in compiled form only. It may not be extracted or redistributed on its own. |
| [Ultra Dynamic Sky](https://www.fab.com) by Everett Gunther, from Fab: the sky, sun, clouds, fog, rain, lightning and the weather's sounds | Fab Standard License: included in this game in compiled form only. It may not be extracted or redistributed on its own. It isn't in Big Splash Golf's source code; a game built from the source without it uses the Meridian Sky plugin instead. |
| [Easy Waterscape](https://www.fab.com) by William Faucher, from Fab: the sea and the biggest ponds | Fab Standard License: included in this game in compiled form only. It may not be extracted or redistributed on its own. It isn't in Big Splash Golf's source code; a game built from the source without it uses the Tidewright Water plugin instead. |
| GolfTurf: the greens', fairways', tees' and rough's turf, the grass tufts and the bunkers' sand | Made by the Big Splash Golf authors for this game, included in compiled form |
| Engine sky, clouds and basic shapes | Part of Unreal Engine (see above) |
| The mown turf's texture: [ambientCG Grass005](https://ambientcg.com/view?id=Grass005) | CC0 1.0 (public domain; credited anyway) |

## The ball's sounds

The club, the ball landing and the cup are cut from these recordings on Freesound: trimmed, filtered, levelled and
faded, some sped up or layered.

| Sound | Source | Licence |
| --- | --- | --- |
| driver 1-6 | [Golf-driving-rage](https://freesound.org/people/xserra/sounds/78413/) by xserra | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| driver 7 | [Driver hitting golf ball](https://freesound.org/people/Scottrex05/sounds/593483/) by Scottrex05 | CC0 1.0 |
| iron 1-4 | [Golf](https://freesound.org/people/CGEffex/sounds/98334/) by CGEffex | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| iron 5 | [HSN golf iron five](https://freesound.org/people/Bluesy1905/sounds/349320/) by Bluesy1905 | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| iron 6 | [golf-ball-hit-3](https://freesound.org/people/CosmicEmbers/sounds/160761/) by CosmicEmbers | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| wedge 1 | [HSN golf pitch](https://freesound.org/people/Bluesy1905/sounds/349325/) by Bluesy1905 | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| wedge 2, bunker 1 | [HSN golf chip](https://freesound.org/people/Bluesy1905/sounds/349322/) by Bluesy1905 | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| wedge 3, bunker 2 | [Placing wedge hitting golf ball](https://freesound.org/people/bigal13/sounds/654498/) by bigal13 | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| wedge 4, bunker 3 | [golf ball hits](https://freesound.org/people/fluctuating_frequency/sounds/622414/) by fluctuating_frequency | CC0 1.0 |
| wedge 5, bunker 4 | [golf_hitting_ball](https://freesound.org/people/inbeeld/sounds/21877/) by inbeeld | CC0 1.0 |
| putter 1-6 | [putt](https://freesound.org/people/170129/sounds/408260/) by 170129 | CC0 1.0 |
| grass 1-5, rough 1-5 | Stone, Paver and Brick Drop on Grass ([570971](https://freesound.org/people/dichardson/sounds/570971/), [570972](https://freesound.org/people/dichardson/sounds/570972/), [570974](https://freesound.org/people/dichardson/sounds/570974/), [570976](https://freesound.org/people/dichardson/sounds/570976/), [570966](https://freesound.org/people/dichardson/sounds/570966/)) by dichardson | CC0 1.0 |
| rough 1-5 (the grass brushed aside) | [Hiking Boot Footsteps on Grass](https://freesound.org/people/Fission9/sounds/521587/) by Fission9 | CC0 1.0 |
| sand 1-4, bunker 1-4 | [Heavy sand impacts](https://freesound.org/people/200221-WeanBekker/sounds/543699/) by 200221-WeanBekker | CC0 1.0 |
| hard 1-3 | Golf ball, single bounce, double bounce, bounce and roll ([655635](https://freesound.org/people/221098HariPotter/sounds/655635/), [655636](https://freesound.org/people/221098HariPotter/sounds/655636/), [655637](https://freesound.org/people/221098HariPotter/sounds/655637/)) by 221098HariPotter | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| hard 4 | [Golf Ball](https://freesound.org/people/mkoenig/sounds/81172/) by mkoenig | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| cup 1-2 | [Golf ball in hole](https://freesound.org/people/Scottrex05/sounds/593482/) by Scottrex05 | CC0 1.0 |
| cup 3 | [Drop ball in cup-1](https://freesound.org/people/AGFX/sounds/20428/) by AGFX | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |

## Course data

The game comes with no courses. Each one a player builds is made from data the game's course helper downloads for it:

| Data | Source | Terms |
| --- | --- | --- |
| Course features, cart paths, roads, buildings | [OpenStreetMap](https://www.openstreetmap.org/copyright) | © OpenStreetMap contributors, [ODbL 1.0](https://opendatacommons.org/licenses/odbl/). The course packs are derived databases under the ODbL. |
| Building outlines and heights where OpenStreetMap has none | [Overture Maps Foundation](https://overturemaps.org) (including Microsoft ML Buildings, Google Open Buildings and Esri Community Maps) | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/): © OpenStreetMap contributors, Overture Maps Foundation |
| Elevation (US courses) | [USGS 3D Elevation Program](https://www.usgs.gov/3d-elevation-program) | Public domain |
| Elevation (Netherlands) | [AHN](https://www.ahn.nl) via [PDOK](https://www.pdok.nl) | CC0 |
| Elevation (Flanders, Belgium) | [Digitaal Hoogtemodel Vlaanderen II](https://www.vlaanderen.be/digitaal-vlaanderen), Digitaal Vlaanderen | Modellicentie Gratis Hergebruik (free reuse with attribution) |
| Elevation (North Rhine-Westphalia, Germany) | [DGM1](https://www.opengeodata.nrw.de), Geobasis NRW | [dl-de/zero-2-0](https://www.govdata.de/dl-de/zero-2-0) |
| Elevation (England) | [Environment Agency LiDAR Composite DTM](https://environment.data.gov.uk/survey) | © Environment Agency, [Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/) |
| Elevation (Scotland) | [Scottish Remote Sensing Portal](https://remotesensingdata.gov.scot) public sector lidar | [Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/) |
| Elevation (France) | [IGN RGE ALTI®](https://geoservices.ign.fr/rgealti) via the Géoplateforme | [Licence Ouverte Etalab 2.0](https://www.etalab.gouv.fr/licence-ouverte-open-licence/) |
| Elevation (Norway) | [Kartverket Høydedata](https://hoydedata.no) (NHM DTM) | CC BY 4.0 |
| Elevation (Canada) | [Natural Resources Canada HRDEM](https://datacube.services.geo.ca) | [Open Government Licence – Canada](https://open.canada.ca/en/open-government-licence-canada) |
| Elevation (Japan) | [GSI Digital Elevation Model 5 m](https://maps.gsi.go.jp/development/ichiran.html), Geospatial Information Authority of Japan | GSI terms of use; source credited in-game |
| Elevation (Australia) | [Digital Elevation Model of Australia derived from LiDAR 5 m](https://ecat.ga.gov.au/geonetwork/srv/api/records/22be4b55-2466-4320-e053-10a3070a5236), © Commonwealth of Australia (Geoscience Australia) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| Elevation (everywhere else) | [AWS Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) (Mapzen Terrarium) | Various open sources; see the registry page for attribution |
| Aerial photos (US courses) | USGS/USDA [NAIP](https://naip-usdaonline.hub.arcgis.com/) | Public domain |
| Aerial photos (elsewhere) | [Esri World Imagery](https://www.arcgis.com/home/item.html?id=10df2279f9684e4a9f6a7f08febac2a9) | Esri, Maxar, Earthstar Geographics and the GIS User Community. Personal, non-commercial use: a pack of a course outside the US is not for sharing. |
| Tree heights | [Meta & World Resources Institute, High Resolution Canopy Height Maps](https://registry.opendata.aws/dataforgood-fb-forests/) | CC BY 4.0 |
| Live weather (fetched while playing) | [Open-Meteo](https://open-meteo.com) | Data CC BY 4.0; the free API is for non-commercial use |
