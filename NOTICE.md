# Third-party software and data

Big Splash Golf is free software. The Unreal game (`unreal/`) is under the Mozilla Public License 2.0 (see
`unreal/LICENSING.md`, which also lists what it doesn't cover); the course helper and web version
(everything else) are under the GNU General Public License v3 or later (see `LICENSE`).

## Software

| Component | License |
| --- | --- |
| [three.js](https://threejs.org) 0.186 (WebGPU rendering) | MIT |
| [Jolt Physics](https://github.com/jrouwe/JoltPhysics) via [JoltPhysics.js](https://github.com/jrouwe/JoltPhysics.js) 1.1 (collisions) | MIT |
| [EZ-Tree](https://github.com/dgreenheck/ez-tree) 1.1 (procedural trees, with its bark and leaf textures) | MIT |
| [geotiff.js](https://github.com/geotiffjs/geotiff.js) 3.0 (reading tree-height maps) | MIT |
| [hyparquet](https://github.com/hyparam/hyparquet) 1.35 and [fzstd](https://github.com/101arrowz/fzstd) 0.1 (reading Overture's building outlines, `lib/overture.js`) | MIT |
| [jpeg-js](https://github.com/jpeg-js/jpeg-js) 0.4 (reading the aerial photo to find swimming pools, `lib/pools.js`) | BSD-3-Clause |
| [OpenFairwayPhysics](https://github.com/digitalhand/uopengolf/tree/main/Plugins/OpenFairwayPhysics), part of uopengolf (Copyright (c) 2026 uopengolf contributors; its equations and calibration come from [ogolf-physics](https://github.com/digitalhand/ogolf-physics)' OpenFairway, MIT): the golf ball physics (flight, wind, bounce, roll and green speed), ported to JavaScript in `public/js/openfairway.js` from revision `51d5fffd`; the Unreal game has revision `170f6df9` (`unreal/OpenTeeGolf/Plugins/OTGBallPhysics`) | MIT |
| [uopengolf](https://github.com/digitalhand/uopengolf) (Copyright (c) 2026 uopengolf contributors): the splash a ball throws up going into the water, from its OpenGolfCourse plugin at revision `1df43d3b`: the Unreal game's `make_splash.py`, `OTGNiagaraTools` and `OTGSplash` | MIT |
| [ironsight](https://github.com/divotmaker/ironsight) (Copyright 2026 Eric Thill): the Mevo+ protocol, ported to JavaScript in `lib/mevo.js` | MIT OR Apache-2.0 (used under MIT) |
| [Creek Water Studio](https://github.com/bjlin-meshy/creek-water-studio) (bjlin-meshy): the ideas behind the clear creek water, its stony bed, the foam and leaves drifting on it and the creek sounds (`public/js/flotsam.js`, `public/js/creek-sound.js`, stream water in `public/js/scene.js`) | MIT |
| [Koi Pond Garden](https://github.com/souranyp-stack/koi-pond-garden) (Copyright 2026 Sourany Phomhome): the ideas behind the ponds you see into, their lily pads, fish and ripples (`public/js/pond.js`, pond water in `public/js/scene.js`) | MIT |
| [10over](https://github.com/divotmaker/10over) 0.2 (Copyright 2026 Eric Thill): `tenover-frp`, the Garmin R10 bridge, run by `lib/bridges.js` and bundled in `bridges/` in the Windows release zip | MIT OR Apache-2.0 (used under MIT, see `bridges/10over-LICENSE-MIT.txt`) |
| [allsquare](https://github.com/divotmaker/allsquare) 0.2 (Copyright 2026 Eric Thill): `allsquare-frp`, the Square Golf bridge, run by `lib/bridges.js` and bundled in `bridges/` in the Windows release zip | MIT OR Apache-2.0 (used under MIT, see `bridges/allsquare-LICENSE-MIT.txt`) |
| [Flight Relay Protocol](https://github.com/flightrelay/spec) 0.1 (the shot format `lib/frp.js` reads) | CC0 1.0 |
| [Anthropic TypeScript SDK](https://github.com/anthropics/anthropic-sdk-typescript) 1.20 (the caddie's Claude answers, `lib/caddie.js`), with @opentelemetry/api, json-schema-to-ts, @babel/runtime, ts-algebra, standardwebhooks, @stablelib/base64 and fast-sha256 | Apache-2.0 (the SDK, @opentelemetry/api), MIT, Unlicense (fast-sha256) |
| [Transformers.js](https://github.com/huggingface/transformers.js) 3.8 (the caddie hearing you: Whisper on this computer, `lib/caddie.js`), with [ONNX Runtime](https://github.com/microsoft/onnxruntime) 1.21 (MIT), [sharp](https://github.com/lovell/sharp) 0.34 (Apache-2.0) and their dependencies | Apache-2.0, and MIT, ISC, BSD-3-Clause, BlueOak-1.0.0 for the dependencies |
| [libvips](https://github.com/libvips/libvips), bundled in sharp's Windows build (`@img/sharp-win32-x64`) | LGPL-3.0-or-later |
| [Kokoro.js](https://github.com/hexgrad/kokoro) 1.2 (the natural voices, `lib/voice.js`), with [phonemizer](https://github.com/xenova/phonemizer) 1.2 | Apache-2.0 |
| The speech models, downloaded on first use: [Whisper base.en](https://huggingface.co/onnx-community/whisper-base.en) (OpenAI) and [Kokoro-82M](https://huggingface.co/onnx-community/Kokoro-82M-v1.0-ONNX) (hexgrad) | MIT, Apache-2.0 |
| The fast voices' model, downloaded the first time one is picked: [Supertonic](https://huggingface.co/onnx-community/Supertonic-TTS-ONNX) (Supertone), run by Transformers.js | OpenRAIL-M, with the use restrictions in its licence |
| [Node.js](https://nodejs.org) (bundled in the Windows release zip) | MIT and others, see `node/LICENSE` in the zip |
| Tidewright Water 0.6.0, an Unreal Engine plugin (`unreal/OpenTeeGolf/Plugins/Tidewright`): the ponds, lakes, rivers and sea in the Unreal game (`OTGWater.cpp`) | Part of Big Splash Golf (MPL-2.0) |
| Hearthline Homes 0.1.0, an Unreal Engine plugin (`unreal/OpenTeeGolf/Plugins/HearthlineHomes`): the houses round the course in the Unreal game (`OTGHouses.cpp`); its textures generated for the plugin | Part of Big Splash Golf (MPL-2.0) |

## Unreal Engine packs in the released game (not in this repository)

The released Unreal game also carries packs from [Fab](https://www.fab.com) under the Fab Standard
License, cooked into the game only. Their files aren't in this repository (`unreal/OpenTeeGolf/Content`
is ignored) and may not be redistributed on their own; to build the game with them, get them from Fab
yourself. The game's own notices list them (`unreal/release/NOTICE.md`). Two of them are optional for
building from source:

| Pack | Without it |
| --- | --- |
| Ultra Dynamic Sky (Everett Gunther, paid): the sky, sun, clouds, fog, rain, lightning and the weather's sounds (`OTGSkyUds.cpp`) | The game uses the Meridian Sky plugin (`unreal/OpenTeeGolf/Plugins/MeridianSky_Package`) and its own rain, haze and weather sounds |
| Easy Waterscape (William Faucher, paid): the sea and the biggest ponds (`OTGWaterEws.cpp`) | The game uses the Tidewright Water plugin (`unreal/OpenTeeGolf/Plugins/Tidewright`) for them, as for the creeks and the other ponds |

## Sounds (in `public/sounds/`)

| File | Source | Licence |
|---|---|---|
| `crowd/applause-1.wav`, `crowd/applause-2.wav` | [Golf Crowd Applauds](https://freesound.org/people/craigsmith/sounds/479967/) by craigsmith (Freesound) | CC0 1.0 |
| `crowd/roar.wav` | [Large Crowd Quiet, Then Big Reaction](https://freesound.org/people/craigsmith/sounds/486199/) by craigsmith (Freesound) | CC0 1.0 |
| `crowd/shout.wav` | [Golf Fan Cheer Shout](https://freesound.org/people/LoganACountry/sounds/621287/) by LoganACountry (Freesound) | CC0 1.0 |
| `crowd/aww.wav` | [aww](https://freesound.org/people/phmiller42/sounds/124996/) by phmiller42 (Freesound) | CC0 1.0 |
| `crowd/groan.wav` | [crowd oh, disappointed](https://freesound.org/people/mrrap4food/sounds/619007/) by mrrap4food (Freesound) | CC0 1.0 |
| `crowd/ooh-aww.wav` | [Excitement Build Up, Let Down](https://freesound.org/people/ShangusBurger/sounds/764001/) by ShangusBurger (Freesound) | CC0 1.0 |
| `crowd/gasp.wav` | [small crowd gasp shock surprise](https://freesound.org/people/HowardV/sounds/264376/) by HowardV (Freesound) | CC0 1.0 |

Cut from Freesound's previews, faded, levelled and made mono WAVs; CC0 needs no attribution, but credit is given here anyway.

## The ball's sounds in the Unreal game (`unreal/OpenTeeGolf/BallSounds/`)

| File | Source (Freesound) | Licence |
|---|---|---|
| `driver_1-6` | [Golf-driving-rage](https://freesound.org/people/xserra/sounds/78413/) by xserra | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `driver_7` | [Driver hitting golf ball](https://freesound.org/people/Scottrex05/sounds/593483/) by Scottrex05 | CC0 1.0 |
| `iron_1-4` | [Golf](https://freesound.org/people/CGEffex/sounds/98334/) by CGEffex | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `iron_5` | [HSN golf iron five](https://freesound.org/people/Bluesy1905/sounds/349320/) by Bluesy1905 | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| `iron_6` | [golf-ball-hit-3](https://freesound.org/people/CosmicEmbers/sounds/160761/) by CosmicEmbers | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| `wedge_1` | [HSN golf pitch](https://freesound.org/people/Bluesy1905/sounds/349325/) by Bluesy1905 | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| `wedge_2`, `bunker_1` | [HSN golf chip](https://freesound.org/people/Bluesy1905/sounds/349322/) by Bluesy1905 | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| `wedge_3`, `bunker_2` | [Placing wedge hitting golf ball](https://freesound.org/people/bigal13/sounds/654498/) by bigal13 | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `wedge_4`, `bunker_3` | [golf ball hits](https://freesound.org/people/fluctuating_frequency/sounds/622414/) by fluctuating_frequency | CC0 1.0 |
| `wedge_5`, `bunker_4` | [golf_hitting_ball](https://freesound.org/people/inbeeld/sounds/21877/) by inbeeld | CC0 1.0 |
| `putter_1-6` | [putt](https://freesound.org/people/170129/sounds/408260/) by 170129 | CC0 1.0 |
| `grass_1-5`, `rough_1-5` | Stone, Paver and Brick Drop on Grass ([570971](https://freesound.org/people/dichardson/sounds/570971/), [570972](https://freesound.org/people/dichardson/sounds/570972/), [570974](https://freesound.org/people/dichardson/sounds/570974/), [570976](https://freesound.org/people/dichardson/sounds/570976/), [570966](https://freesound.org/people/dichardson/sounds/570966/)) by dichardson | CC0 1.0 |
| rough_1-5 (the grass brushed aside) | [Hiking Boot Footsteps on Grass](https://freesound.org/people/Fission9/sounds/521587/) by Fission9 | CC0 1.0 |
| `sand_1-4`, `bunker_1-4` | [Heavy sand impacts](https://freesound.org/people/200221-WeanBekker/sounds/543699/) by 200221-WeanBekker | CC0 1.0 |
| `hard_1-3` | Golf ball, single bounce, double bounce, bounce and roll ([655635](https://freesound.org/people/221098HariPotter/sounds/655635/), [655636](https://freesound.org/people/221098HariPotter/sounds/655636/), [655637](https://freesound.org/people/221098HariPotter/sounds/655637/)) by 221098HariPotter | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `hard_4` | [Golf Ball](https://freesound.org/people/mkoenig/sounds/81172/) by mkoenig | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| `cup_1-2` | [Golf ball in hole](https://freesound.org/people/Scottrex05/sounds/593482/) by Scottrex05 | CC0 1.0 |
| `cup_3` | [Drop ball in cup-1](https://freesound.org/people/AGFX/sounds/20428/) by AGFX | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |

Cut from Freesound's previews by `unreal/make_ball_sounds.py`: trimmed, filtered, levelled, faded and made mono WAVs, some sped up or layered.

## Textures (in `public/textures/`)

| File | Source | License |
| --- | --- | --- |
| `lawn_*.jpg` | [ambientCG Grass005](https://ambientcg.com/view?id=Grass005) | CC0 1.0 |
| `rough_*.jpg` | [ambientCG Grass004](https://ambientcg.com/view?id=Grass004) | CC0 1.0 |
| `sand_*.jpg` | [ambientCG Ground080](https://ambientcg.com/view?id=Ground080) | CC0 1.0 |
| `asphalt_*.jpg` | [ambientCG Asphalt031](https://ambientcg.com/view?id=Asphalt031) | CC0 1.0 |
| `mud_color.jpg` | [ambientCG Ground094B](https://ambientcg.com/view?id=Ground094B) | CC0 1.0 |
| `rock_color.jpg` | [ambientCG Rock058](https://ambientcg.com/view?id=Rock058) | CC0 1.0 |
| `unreal/textures/thatch_*.jpg` (the ground under the rough, close by) | [ambientCG Ground037](https://ambientcg.com/view?id=Ground037) | CC0 1.0 |
| `trees/maple_leaves.png`, `trees/willow_leaves.png`, `trees/birch_leaves.png` | Twigs made with `scripts/leaf-twigs.py` from [ambientCG LeafSet010](https://ambientcg.com/view?id=LeafSet010), [LeafSet013](https://ambientcg.com/view?id=LeafSet013) and [LeafSet014](https://ambientcg.com/view?id=LeafSet014) | CC0 1.0 |
| `trees/ash_bark_*.jpg`, `trees/spruce_bark_*.jpg` | [ambientCG Bark001](https://ambientcg.com/view?id=Bark001), [Bark006](https://ambientcg.com/view?id=Bark006) | CC0 1.0 |
| `trees/maple_bark_*.jpg`, `trees/poplar_bark_*.jpg`, `trees/pine_bark_*.jpg` | [Poly Haven Trident Maple Bark](https://polyhaven.com/a/trident_maple_bark), [Bark Willow 02](https://polyhaven.com/a/bark_willow_02), [Pine Bark](https://polyhaven.com/a/pine_bark) | CC0 1.0 |
| `trees/palm_leaves.png`, `trees/palm_bark_*.jpg` | Drawn by `scripts/palm-textures.py` (no source images) | Part of Big Splash Golf (GPL-3.0-or-later) |
| `trees/{liveoak,magnolia,sycamore,cypress,baldcypress}_leaves.png` (foliage) | Twigs made with `scripts/scan-leaves.py` from [ambientCG LeafSet001](https://ambientcg.com/view?id=LeafSet001), [LeafSet022](https://ambientcg.com/view?id=LeafSet022), [LeafSet025](https://ambientcg.com/view?id=LeafSet025) and [LeafSet019](https://ambientcg.com/view?id=LeafSet019); the moss and flowers drawn by `scripts/tree-textures.py` | CC0 1.0 (scans) |
| `trees/sycamore_bark_*.jpg`, `trees/liveoak_bark_*.jpg`, `trees/baldcypress_bark_*.jpg`, `trees/cypress_bark_*.jpg`, `trees/magnolia_bark_*.jpg`, `trees/mesquite_bark_*.jpg` | [Poly Haven Bark Platanus](https://polyhaven.com/a/bark_platanus), [Jolcham Oak Bark 01](https://polyhaven.com/a/jolcham_oak_bark_01), [Metasequoia Bark](https://polyhaven.com/a/metasequoia_bark), [Japanese Cedar Bark](https://polyhaven.com/a/japanese_cedar_bark), [Chinese Hackberry Bark](https://polyhaven.com/a/chinese_hackberry_bark), [Bark Willow](https://polyhaven.com/a/bark_willow) | CC0 1.0 |
| `trees/{mesquite,paloverde,saguaro}_leaves.png`, `trees/{paloverde,saguaro}_bark_*.jpg` | Drawn by `scripts/tree-textures.py` (no source images) | Part of Big Splash Golf (GPL-3.0-or-later) |
| `trees/{redmaple,tuliptree,loblolly}_{leaves.png,bark_*.jpg}` | Drawn by `scripts/tree-textures.py` (no source images) | Part of Big Splash Golf (GPL-3.0-or-later) |
| `trees/{redcedar,douglasfir,ponderosa,beech}_{leaves.png,bark_*.jpg}` | Drawn by `scripts/tree-textures.py` (no source images) | Part of Big Splash Golf (GPL-3.0-or-later) |
| `trees/{dogwood,crapemyrtle,elm,hemlock,juniper,olive,holly}_{leaves.png,bark_*.jpg}` | Drawn by `scripts/tree-textures.py` (no source images) | Part of Big Splash Golf (GPL-3.0-or-later) |
| `plants/plants.png` (shrubs, ferns, ornamental grasses, flowers, desert plants) | Drawn by `scripts/plant-textures.py` (no source images) | Part of Big Splash Golf (GPL-3.0-or-later) |
| `water_normal.jpg` | [three.js](https://github.com/mrdoob/three.js/blob/r186/examples/textures/waternormals.jpg) example textures | MIT |

The ambientCG and Poly Haven textures were resized to 1K and recompressed; CC0 needs no attribution, but credit is given here anyway.

## Textures for the Unreal game (in `unreal/textures/`)

| File | Source | License |
| --- | --- | --- |
| `turf_color.jpg`, `turf_normal.jpg`, `turf_roughness.jpg` (the mown turf) | [ambientCG Grass005](https://ambientcg.com/view?id=Grass005), at its full 2K, recompressed | CC0 1.0 |
| `creekbed_*.png`, `creekmud_*.png` | Made by `unreal/make_bed_texture.py` | Part of Big Splash Golf (MPL-2.0) |

## Sounds (in `public/audio/`)

| File | Source | License |
|---|---|---|
| `trickle.mp3` | Trimmed from [Water Trickle](https://freesound.org/people/TheWoodlandNomad/sounds/363120/) by TheWoodlandNomad | CC0 1.0 |
| `creek.mp3` | Trimmed from [small river in the forest very close sound effect](https://freesound.org/people/Garuda1982/sounds/577837/) by Garuda1982 | CC0 1.0 |
| `rapids.mp3` | Trimmed from [Mountain River 001.wav](https://freesound.org/people/Auxide_Audio/sounds/588179/) by Auxide_Audio | CC0 1.0 |

The loops were trimmed by [Creek Water Studio](https://github.com/bjlin-meshy/creek-water-studio) and taken from there; CC0 needs no attribution, but credit is given here anyway.

## Data downloaded at run time

Big Splash Golf ships no maps, photos or course data. Each copy downloads data from these services for
its own player and caches it on that computer. If you share built courses or cached files, you
are responsible for following these terms.

| Data | Source | Terms |
| --- | --- | --- |
| Course features, cart paths, roads, car parks, buildings, search | [OpenStreetMap](https://www.openstreetmap.org/copyright) via Overpass, Nominatim, Photon and the OSM API | © OpenStreetMap contributors, [ODbL 1.0](https://opendatacommons.org/licenses/odbl/). Follow each service's usage policy. |
| Building outlines and heights where OpenStreetMap has none | [Overture Maps Foundation](https://overturemaps.org) buildings (GeoParquet on AWS / Azure), which include OpenStreetMap, Microsoft ML Buildings, Google Open Buildings and Esri Community Maps | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/): © OpenStreetMap contributors, Overture Maps Foundation ([attribution](https://docs.overturemaps.org/attribution/)) |
| Elevation (US) | [USGS 3D Elevation Program](https://www.usgs.gov/3d-elevation-program) | Public domain |
| Elevation (Netherlands) | [AHN](https://www.ahn.nl) via [PDOK](https://www.pdok.nl) | CC0 |
| Elevation (Flanders, Belgium) | [Digitaal Hoogtemodel Vlaanderen II](https://www.vlaanderen.be/digitaal-vlaanderen), Digitaal Vlaanderen | Modellicentie Gratis Hergebruik (free reuse with attribution) |
| Elevation (North Rhine-Westphalia, Germany) | [DGM1](https://www.opengeodata.nrw.de), Geobasis NRW | [dl-de/zero-2-0](https://www.govdata.de/dl-de/zero-2-0) |
| Elevation (England) | [Environment Agency LiDAR Composite DTM](https://environment.data.gov.uk/survey) | © Environment Agency, [Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/) |
| Elevation (Scotland) | [Scottish Remote Sensing Portal](https://remotesensingdata.gov.scot) public sector lidar | [Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/) |
| Elevation (France) | [IGN RGE ALTI®](https://geoservices.ign.fr/rgealti) via the Géoplateforme | [Licence Ouverte Etalab 2.0](https://www.etalab.gouv.fr/licence-ouverte-open-licence/) |
| Elevation (Norway) | [Kartverket Høydedata](https://hoydedata.no) (NHM DTM) | CC BY 4.0 |
| Elevation (Denmark) | [Danmarks Højdemodel (DHM/Terræn)](https://dataforsyningen.dk), SDFI, via Dataforsyningen | Free data, © SDFI (Styrelsen for Dataforsyning og Infrastruktur) |
| Elevation (Canada) | [Natural Resources Canada HRDEM](https://datacube.services.geo.ca) | [Open Government Licence – Canada](https://open.canada.ca/en/open-government-licence-canada) |
| Elevation (Japan) | [GSI Digital Elevation Model 5 m](https://maps.gsi.go.jp/development/ichiran.html), Geospatial Information Authority of Japan | GSI terms of use; source credited in-game |
| Elevation (Australia) | [Digital Elevation Model of Australia derived from LiDAR 5 m](https://ecat.ga.gov.au/geonetwork/srv/api/records/22be4b55-2466-4320-e053-10a3070a5236), © Commonwealth of Australia (Geoscience Australia) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| Elevation (New Zealand) | [New Zealand LiDAR 1 m DEM](https://registry.opendata.aws/nz-elevation/), Toitū Te Whenua Land Information New Zealand (LINZ) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| Elevation (everywhere else) | [AWS Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) (Mapzen Terrarium) | Various open sources, see the registry page for attribution |
| Aerial photos (US) | USGS/USDA [NAIP](https://naip-usdaonline.hub.arcgis.com/) | Public domain |
| Aerial photos (elsewhere) | [Esri World Imagery](https://www.arcgis.com/home/item.html?id=10df2279f9684e4a9f6a7f08febac2a9) | Esri, Maxar, Earthstar Geographics and the GIS User Community. Personal, non-commercial use; attribution shown in-game. |
| Distant land's colours (beyond the course) | [Sentinel-2 cloudless 2020](https://s2maps.eu) by EOX IT Services GmbH (contains modified Copernicus Sentinel data 2020) | CC BY-NC-SA 4.0. Non-commercial; attribution shown in-game. |
| Tree heights | [Meta & World Resources Institute, High Resolution Canopy Height Maps](https://registry.opendata.aws/dataforgood-fb-forests/) | CC BY 4.0; credited in-game |
| Weather | [Open-Meteo](https://open-meteo.com) | Data CC BY 4.0; the free API is for non-commercial use |
| Course pictures | Wikimedia Commons, Wikidata, Wikipedia, or the course's own website | Wikimedia files carry their own licences (credited on each card). Website pictures belong to the course and are only shown locally to the player. |

Built courses (`courses/`) contain OpenStreetMap-derived data. If you publish them, they must be
shared under the ODbL with attribution to OpenStreetMap contributors.
