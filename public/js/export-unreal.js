// Export the loaded course for Unreal Engine 5 (a prototype: see unreal/README.md). Everything comes
// from the course as the game built it (terrain with its water carved in, the painted aerial photo,
// the trees it planted), written by the server into exports/<course id>/:
//
//   heightmap.png      16-bit greyscale, a size Unreal's Landscape takes as it is (505 .. 8129
//                      samples a side), 1 m (or 2 m for big courses) between samples; row 0 north
//                      (pond beds carved deeper than the game's, and a low bank where the land
//                      outside the water is lower than it)
//   photo.jpg          the course picture over exactly the heightmap's area (for the landscape's
//                      material: its UVs run 0..1 over the whole landscape)
//   photo_colour.png   the photo's colour correction over the same area (512 px, RGB): Sentinel-2's
//                      broad colour over the photo's, per channel, value / 160 (see photoColour)
//   layer_*.png        fairway, green, tee, bunker, water and rough as distance fields (0.5 on each
//                      outline, more inside, less outside, 0..1 over 3 m either side), over the same
//                      square, a power of two pixels a side (about twice the heightmap's samples)
//   trees.json         [{ x, y, z, h, r, kind, variant, yaw, sx, sy, sz }] in Unreal centimetres
//                      (variant: which tree_N.glb; yaw degrees; sx, sy, sz its scale as the game
//                      draws it: sx, sy across, sz up)
//   tree_N.glb         the game's tree models (bark and leaves, their pictures in the files below), metres
//                      (these four and tree_models.json only with models: the Unreal game doesn't use them)
//   tree_N_leaves.png  its leaf picture in the colours the game draws it (the game tints leaves as it
//                      draws them: summer green, the species' own shade)
//   tree_N_bark.jpg, tree_N_bark_n.jpg   its bark picture and relief (tiling already in the uvs)
//   tree_models.json   [{ variant, kind, file, height, crown, leaves, bark, barkNormal }] (metres; trees
//                      with the same picture name the same file - the first variant's)
//   grass_tuft.glb     a tuft of grass blades for Unreal's landscape grass, metres
//   water.glb          every pond, lake and stream surface as one mesh, in the same frame as the
//                      landscape (glTF x = east, y = up, z = south, metres from the north-west
//                      corner, up from heightBaseMetres); water.json: its bounds, to line it up
//   sea.glb            the sea beside a seaside course (none inland), in the same frame, on its own:
//                      the game draws it as open sea, not a pond. Vertex colours: red, metres to the
//                      shore; green, the sea bed's depth (metres, negative). sea.json: its bounds,
//                      levelMetres (up from heightBaseMetres) and swell (the way the swells travel,
//                      Unreal X east, Y south)
//   water_bodies.json  the water as Unreal's Water system wants it: lakes (an outline at a level) and
//                      rivers (a centre line with a width and a falling level), Unreal centimetres:
//                      [{ type: 'lake', points: [{ x, y, z }] } | { type: 'river', points: [{ x, y, z, w }] }]
//   props_*.glb        the course's built things, one model per kind - paths (paved, gravel),
//                      bridges, buildings, cars - in the water's frame (x east, y up, z south,
//                      metres from the north-west corner), coloured per vertex; props.json: each
//                      file's kind and bounds in Unreal centimetres, to line it up
//   holes.json         tees, pins and aim points per hole, in Unreal centimetres
//   parking.json       the paved car parks' bay lines (see bayLines), metres from the north-west corner
//   layer_native.png, layer_path.png, layer_fringe.png, layer_mow.png, layer_stream.png, boulders.json
//                      what the old unreal/derive_layers.py added (see derive-layers.js), so the folder
//                      is complete as it is: the game loads it straight from Documents\OpenTeeGolf\Courses
//   course.json        sizes and scales for the landscape import, and how coordinates map
//
// Coordinates: Unreal X = east, Y = south (Unreal is left-handed: X forward, Y right, Z up), in
// centimetres, with the landscape's north-west corner at 0, 0. Course x is east, z north.

import * as THREE from 'three/webgpu';
import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js';
import { hash } from './treeplace.js';
import { tuftGeometry } from './grass.js';
import { pointInPoly } from './course.js';
import { deriveLayers } from './derive-layers.js';
import { MIN_HW } from './streams.js';
import { bayCorners } from './parking.js';

const SIZES = [505, 1009, 2017, 4033, 8129];

// models: false leaves out the tree models (tree_N.glb and their pictures, tree_models.json) - the
// Unreal game draws Unreal's own trees from trees.json and never reads them; only build_course.py does
export async function exportForUnreal({ course, scene, id, solids = [], status = () => {}, models: withModels = true, loadSeconds = null }) {
  // (the 3D view held still while it runs: every frame drawn took the page's time from the export,
  // and the browser only encodes a picture when the page is idle - see blobOf)
  const held = scene.hold;
  scene.hold = true;
  try {
    return await exportCourse({ course, scene, id, solids, status, withModels, loadSeconds });
  } finally {
    scene.hold = held;
  }
}

async function exportCourse({ course, scene, id, solids, status, withModels, loadSeconds }) {
  // (how long each step took, in the console at the end)
  const times = [];
  let lapAt = performance.now(), lapName = 'start';
  const report = status;
  status = (m) => {
    const name = String(m).replace(/….*$/, '');
    if (name !== lapName) { times.push([lapName, performance.now() - lapAt]); lapAt = performance.now(); lapName = name; }
    report(m);
  };
  const { minX, maxX, minZ, maxZ } = course.bounds;
  const W = maxX - minX, H = maxZ - minZ;
  // Samples a side: the smallest size that covers the course at 1 m, else 2 m between samples
  let step = 1, N = SIZES.find((s) => s - 1 >= Math.max(W, H) / step);
  if (!N || N > 4033) { step = 2; N = SIZES.find((s) => s - 1 >= Math.max(W, H) / step) || 8129; }
  const span = (N - 1) * step;                       // metres across the landscape
  const x0 = (minX + maxX) / 2 - span / 2, z1 = (minZ + maxZ) / 2 + span / 2; // its north-west corner
  const at = (i, j) => [x0 + i * step, z1 - j * step];
  // Files go to the server a few at a time while the export carries on (each was waited for in
  // turn); put returns once its file is on its way, flush once all have arrived. A failed one
  // fails the export at the next put or flush.
  const sending = new Set();
  let sendError = null;
  const put = async (file, body, type) => {
    if (sendError) throw sendError;
    while (sending.size >= PUTS_AT_ONCE) await Promise.race(sending);
    if (sendError) throw sendError;
    const p = fetch(`/api/export/${id}/${file}`, { method: 'PUT', headers: { 'Content-Type': type }, body })
      .then((r) => { if (!r.ok) throw new Error(`${file}: HTTP ${r.status}`); })
      .catch((err) => { sendError ||= err; })
      .finally(() => sending.delete(p));
    sending.add(p);
  };
  const flush = async () => {
    while (sending.size) await Promise.all(sending);
    if (sendError) throw sendError;
  };

  // ---- heights (beyond the course: the land around it as the game draws it, easing into the
  // real distant land, or the course's edge carried outward without it)
  status('Exporting heights…');
  await tick();
  const clampX = (x) => Math.min(maxX - 0.01, Math.max(minX, x)), clampZ = (z) => Math.min(maxZ - 0.01, Math.max(minZ, z));
  const hts = new Float32Array(N * N);
  let lo = Infinity, hi = -Infinity;
  for (let j = 0; j < N; j++) {
    for (let i = 0; i < N; i++) {
      const [x, z] = at(i, j);
      const inside = x >= minX && x <= maxX && z >= minZ && z <= maxZ;
      let y = inside || !scene.groundBeyond ? course.heightAt(clampX(x), clampZ(z)) : scene.groundBeyond(x, z);
      if (y === null || !Number.isFinite(y)) y = NaN;
      hts[j * N + i] = y;
      if (y < lo) lo = y;
      if (y > hi) hi = y;
    }
    if ((j & 255) === 0) await tick();
  }
  for (let k = 0; k < hts.length; k++) if (!Number.isFinite(hts[k])) hts[k] = lo;
  // Ponds and streams deeper than the game carves them (it only needs a flat surface over them;
  // Unreal's water takes its colour from how deep it is): the bed falls away from the bank, a
  // quarter of a metre deeper for every metre out, down to 2.5 m more in the middle
  {
    const D = new Float32Array(N * N);
    for (let j = 0; j < N; j++) for (let i = 0; i < N; i++) {
      const [x, z] = at(i, j), inside = x >= minX && x <= maxX && z >= minZ && z <= maxZ;
      D[j * N + i] = inside && course.surfaceAt(x, z) === 'water' ? 1e6 : 0;
    }
    for (let j = 1; j < N; j++) for (let i = 1; i < N - 1; i++) {
      const k = j * N + i;
      if (D[k]) D[k] = Math.min(D[k], D[k - 1] + step, D[k - N] + step, D[k - N - 1] + step * 1.414, D[k - N + 1] + step * 1.414);
    }
    for (let j = N - 2; j >= 0; j--) for (let i = N - 2; i >= 1; i--) {
      const k = j * N + i;
      if (D[k]) D[k] = Math.min(D[k], D[k + 1] + step, D[k + N] + step, D[k + N + 1] + step * 1.414, D[k + N - 1] + step * 1.414);
    }
    // (kept above the export's lowest point less 4 m: inside the same height range, so the landscape's
    // import settings stay the same and a re-import of the heightmap is enough)
    for (let k = 0; k < hts.length; k++) if (D[k] && D[k] < 1e5) hts[k] = Math.max(lo - 4, hts[k] - Math.min(2.5, 0.25 * D[k]));
  }
  // The shores, re-cut along the water's smoothed outlines (smoothOutline: the map's outlines are
  // straight runs between corners, or steps traced from the photo): each grid point's nearest pond
  // or stream, its level there and how far inside or outside it (wg, also for waterMesh). Across
  // the outline the ground is an even slope (SHORE_SLOPE: at the water's level exactly on the
  // outline), SHORE_M either side - so the shoreline Unreal draws, where the water meets the
  // ground, follows the smooth outline: with a steep bank on one side the crossing would sit
  // almost on the grid's points and follow its steps. Beyond, it eases back to the game's ground
  // over 2 m - and where the land beside the water is lower than the water (a pond held up by a
  // dam, a stream's end), a low bank keeps it in: level on top past the reach of the water's
  // squares, then down at 1 in 2 to the land's own height. Inside, the bed only ever deepens.
  const crest = Math.max(SHORE_M + 2, WATER_REACH_M + 1.5 * step), bankM = crest + 4;
  const wg = waterGrid(course, N, step, x0, z1, bankM + step);
  // Bunkers' hollows and ponds' banks come from the lidar or the game's 2 m grid, with stepped rims
  // that Unreal's lighting draws as a jagged outline: the ground blurred (SMOOTH_GROUND_M) within
  // 3 m of every bunker and water outline, easing back to its own shape by 6 m
  {
    const near = new Float32Array(N * N).fill(Infinity);
    const sandPolys = (course.features || []).filter((f) => f.surface === 'sand' && !f.inner && f.poly?.length > 2).map((f) => smoothOutline(f.poly, EDGE_SMOOTH_M));
    outlineDistance(sandPolys, near, N, step, x0, z1, 6);
    for (let k = 0; k < near.length; k++) if (Number.isFinite(wg.sd[k])) near[k] = Math.min(near[k], Math.abs(wg.sd[k]));
    const soft = blurGrid(hts, N, SMOOTH_GROUND_M / step);
    for (let k = 0; k < hts.length; k++) {
      const d = near[k];
      if (!(d < 6)) continue;
      const t = d <= 3 ? 1 : 1 - (d - 3) / 3, w = t * t * (3 - 2 * t);
      hts[k] += (soft[k] - hts[k]) * w;
    }
  }
  for (let k = 0; k < hts.length; k++) {
    const s = wg.sd[k], L = wg.lvl[k];
    if (!Number.isFinite(s) || !Number.isFinite(L)) continue;
    const even = L + SHORE_SLOPE * s;
    // (inside, past the even slope: the bed no steeper than 1 in 2 - the clear water shows steps in it)
    if (s <= 0) { hts[k] = s >= -SHORE_M ? even : Math.max(Math.min(hts[k], even), L - SHORE_SLOPE * SHORE_M - 0.5 * (-s - SHORE_M)); continue; }
    if (s > bankM) continue;
    const bank = Math.max(hts[k], L + (s <= crest ? SHORE_SLOPE * SHORE_M : SHORE_SLOPE * SHORE_M - 0.5 * (s - crest)));
    const t = Math.min(1, Math.max(0, (s - SHORE_M) / 2));
    hts[k] = even + (bank - even) * t * t * (3 - 2 * t);
  }
  // Unreal: a 16-bit value v sits at (v - 32768) / 128 * (Z scale / 100) metres. Z scale chosen so
  // the course's whole height range (plus a margin) fits in the 16 bits.
  const range = Math.max(10, hi - lo + 10);
  const zScale = (range / 512) * 100;
  const base = lo - 5;                                 // metres at value 0
  const v16 = new Uint16Array(N * N);
  for (let k = 0; k < hts.length; k++) v16[k] = Math.max(0, Math.min(65535, Math.round(((hts[k] - base) / range) * 65535)));
  await put('heightmap.png', await png16(v16, N, N), 'image/png');

  // ---- the course picture over the landscape's area
  status('Exporting the aerial photo…');
  await tick();
  // (the photo as taken - shadows and parked carts cleaned out - when the game has it: the course
  // canvas has the game's own fairway tint painted on, whose edges follow the 1 m grid the game
  // found the fairways on, and Unreal shades the turf by the photo's light and dark)
  const clean = scene.imagery?.clean, cw = scene.courseCanvas?.width, ch = scene.courseCanvas?.height;
  const src = clean?.naturalWidth && clean.naturalWidth === cw && clean.naturalHeight === ch ? clean : scene.courseCanvas;
  let photoCanvas = null;   // (put once the surfaces are known: see evenMownPhoto)
  if (src) {
    // (about 0.5 m a pixel, up to 8192; a power of two, so Unreal gives it mips - the ground reads
    // the photo's light and shade from a blurred one, not its pixels)
    const P = Math.min(8192, 2 ** Math.ceil(Math.log2(span * 2)));
    const c = document.createElement('canvas');
    c.width = c.height = P;
    const g = c.getContext('2d');
    g.fillStyle = '#4b6b35'; g.fillRect(0, 0, P, P);
    // (under everything, the distant land's sharpest satellite photo, when the game has it: the
    // landscape's square reaches past the wider photo round the course, and was flat green there -
    // a dark band between the course and the far land)
    const near = scene.farField && scene.farLayers?.[0];
    if (near?.tex.image?.width) {
      const F = scene.farField, h = near.half, kk = P / span;
      g.drawImage(near.tex.image, (F.cx - h - x0) * kk, (z1 - (F.cz + h)) * kk, 2 * h * kk, 2 * h * kk);
    }
    // (the land around first, from the wider, coarser photo the game puts round the course; then
    // the course canvas, which covers [minX, maxX] x [minZ, maxZ], row 0 at maxZ)
    // (both moved by the course's photo shift: the photo onto the map - the course editor's Auto-align)
    const k = P / span, [psx, psz] = course.photoShift || [0, 0];
    if (scene.surroundCanvas && scene.surroundRect) {
      const [sx0, sz0, sx1, sz1] = scene.surroundRect;
      g.drawImage(scene.surroundCanvas, (sx0 + psx - x0) * k, (z1 - sz1 - psz) * k, (sx1 - sx0) * k, (sz1 - sz0) * k);
    }
    g.drawImage(src, (minX + psx - x0) * k, (z1 - maxZ - psz) * k, W * k, H * k);
    photoCanvas = c;
  }

  // ---- the land to the horizon, as the game draws it: real heights and satellite photos over a
  // square 80 km across (lib/farland.js), so Unreal's distant hills stand where they are and look
  // like the land round the course instead of plain green
  if (scene.farField && scene.farLayers?.length) {
    status('Exporting the distant land…');
    await tick();
    const F = scene.farField, G = 448;
    // (points closest together near the course, as the game's mesh has them: row j, column i at
    // z = cz - s(j / G) * half, x = cx + s(i / G) * half, s(f) = sign(2f-1) (2f-1)^2; row 0 north)
    const s = (f) => { const u = f * 2 - 1; return Math.sign(u) * u * u; };
    const hf = new Float32Array((G + 1) * (G + 1));
    for (let j = 0; j <= G; j++) {
      for (let i = 0; i <= G; i++) {
        const x = F.cx + s(i / G) * F.half, z = F.cz - s(j / G) * F.half;
        // (the spacing here, for groundBeyond's smoothing; under the course's own ground, 4 m down)
        const span = (4 * Math.max(Math.abs(i / G * 2 - 1), Math.abs(j / G * 2 - 1)) * F.half) / G + 1;
        const covered = x > x0 + 20 && x < x0 + (N - 1) * step - 20 && z < z1 - 20 && z > z1 - (N - 1) * step + 20;
        hf[j * (G + 1) + i] = scene.groundBeyond(x, z, span) - base - (covered ? 4 : 0);
      }
      if (j % 64 === 0) await tick();
    }
    await put('farland_heights.bin', new Blob([hf.buffer]), 'application/octet-stream');
    // the photo layers, sharpest (nearest) first: each a square centred where the land is, half its
    // side given; row 0 north, column 0 west
    const layers = [];
    for (let k = 0; k < scene.farLayers.length; k++) {
      const L = scene.farLayers[k], img = L.tex.image;
      if (!img?.width) continue;
      const file = `far_${k}.jpg`;
      await put(file, await blobOf(img, 'image/jpeg', 0.88), 'image/jpeg');
      layers.push({ file, halfMetres: L.half });
    }
    // (in the export's frame: metres east and south of the landscape's north-west corner, heights
    // up from heightBaseMetres)
    await put('farland.json', JSON.stringify({
      centre: { x: F.cx - x0, z: z1 - F.cz }, halfMetres: F.half, grid: G, heights: 'farland_heights.bin', layers,
    }, null, 1), 'application/json');
  }

  // ---- surfaces, as distance fields: each pixel how far it is from the edge of the course's
  // fairways (with a fringe round every green), greens, tees, bunkers and water - 0.5 on the
  // outline, more inside, less outside, reaching 0 and 1 SDF_M metres out and in. Blending between
  // pixels then follows the true outline, so edges come out as smooth curves at any distance
  // rather than in pixel steps. The rough is everything else (1 - the most of the others).
  status('Exporting surface outlines…');
  await tick();
  const SDF_M = 3, FRINGE_M = 1.5;
  // (a power of two, about twice the heightmap's samples: Unreal mipmaps and filters those as it
  // should - other sizes get no mips and can come out in steps; each pixel's centre at
  // x0 + (i + 0.5) * ms, so the texture's 0..1 runs over exactly the landscape)
  const M = Math.min(8192, 2 ** Math.ceil(Math.log2((N - 1) * 2))), ms = span / M;
  const feats = course.features || [];
  // (each outline smoothed, see smoothOutline; the outlines filled - holes cut out, overlapping
  // outlines one shape - and blurred by FIELD_BLUR_M; for a straight edge a Gaussian blur gives
  // Phi(distance / sigma), so the distance from the edge is sigma * probit(value). Distances taken
  // to every edge of every outline instead came out in notches wherever outlines overlap.)
  // grow: the shape itself grown outward by that many metres (its outline stroked that wide, round
  // at the corners) before the blur. Shifting the blurred field instead left it a floor where the
  // blur ran out: 0.5 + (sigma * -2.7 + grow) / 6, 0.31 for the greens' 1.5 m collar ring, then 0 a
  // pixel further - and the rough starts at 0.31 (OTGGrass.cpp MownEdge), so round every green it
  // followed that cliff in half-metre pixel steps.
  const field = (surfaces, grow = 0) => {
    const c = document.createElement('canvas');
    c.width = c.height = M;
    const g = c.getContext('2d');
    const px = (x) => (x - x0) / ms, py = (z) => (z1 - z) / ms;
    const polys = feats.filter((f) => surfaces.includes(f.surface) && f.poly?.length > 2)
      .map((f) => ({ inner: f.inner, poly: smoothOutline(f.poly, f.surface === 'water' ? WATER_SMOOTH_M : EDGE_SMOOTH_M) }));
    g.fillStyle = '#000'; g.fillRect(0, 0, M, M);
    const path = (f) => {
      g.beginPath();
      f.poly.forEach(([x, z], k) => (k ? g.lineTo(px(x), py(z)) : g.moveTo(px(x), py(z))));
      g.closePath();
    };
    for (const inner of [false, true]) {
      g.fillStyle = inner ? '#000' : '#fff';
      for (const f of polys) if (!!f.inner === inner) { path(f); g.fill(); }
    }
    if (grow > 0) {
      // (every outline - the holes' too, which shrink by as much - stroked grow wide either side)
      g.strokeStyle = '#fff'; g.lineWidth = (2 * grow) / ms; g.lineJoin = g.lineCap = 'round';
      for (const f of polys) { path(f); g.stroke(); }
    }
    return blurredField(c, FIELD_BLUR_M, true);
  };
  // A filled shape (white on black, M x M) as a distance field: blurred by sigma metres, the
  // distance read back from the blur (see field)
  function blurredField(src, sigma, keepShape = false) {
    const c = document.createElement('canvas');
    c.width = c.height = M;
    const g = c.getContext('2d', { willReadFrequently: true });
    g.fillStyle = '#000'; g.fillRect(0, 0, M, M);
    g.filter = `blur(${sigma / ms}px)`;
    g.drawImage(src, 0, 0);
    const d = g.getImageData(0, 0, M, M).data, out = new Float32Array(M * M);
    // (the shape itself, unblurred: where the blur reads a pixel clearly the wrong side of the outline -
    // a bunker's horn or a neck under ~1.4 m wide, which the blur thins below 0.5 - the shape's side
    // kept, just over or under the edge. Its tip came out cut off, a pale sliver of sand on its own
    // a metre from the bunker. 2026-12-12)
    // (not the photo's fairways: their shape is a 1 m grid, its steps what the blur is for)
    const s = keepShape ? src.getContext('2d', { willReadFrequently: true }).getImageData(0, 0, M, M).data : null;
    const PIX = ms / (2 * SDF_M), KEEP = 0.25 / (2 * SDF_M);   // (a pixel in the field's units; 25 cm)
    for (let q = 0; q < out.length; q++) {
      // (nothing of the shape within the blur's reach: 0 - and all of it: 1. Read through the probit
      // they'd come out at a floor of 0.5 + sigma * -3.29 / 6, under 0.06 at a 1 m blur: below any
      // edge the game cuts at)
      const v = d[q * 4];
      let f;
      if (v === 0) f = 0;
      else if (v === 255) f = 1;
      else {
        const b = Math.min(0.9995, Math.max(0.0005, v / 255));
        f = Math.max(0, Math.min(1, 0.5 + (sigma * probit(b)) / (2 * SDF_M)));
      }
      if (s) {
        const inside = s[q * 4] >= 128;
        if (inside && f < 0.5 - PIX) f = 0.5 + KEEP;
        else if (!inside && f > 0.5 + PIX) f = 0.5 - KEEP;
      }
      out[q] = f;
    }
    return out;
  }
  const F = {
    green: field(['green']), tee: field(['tee']), bunker: field(['sand']), water: field(['water']),
  };
  // (tee grass on the tee's flat top only: a mapped tee outline is often a little bigger than the
  // raised pad the ground scan has, and its edge ran down the bank - tee turf on a 15-40% slope,
  // dark on the side away from the sun. Where it's steep the bank gets the grass round it, the
  // rough, as a real tee's banks are mown; the play data's lie the same - teeFlat)
  for (let q = 0; q < M * M; q++) {
    if (F.tee[q] <= 0) continue;
    const i = q % M, j = (q - i) / M;
    F.tee[q] = Math.min(F.tee[q], teeFlat(course, x0 + (i + 0.5) * ms, z1 - (j + 0.5) * ms));
  }
  // Fairways the map is missing, found by the game in the aerial photo (scene.imagery.overlay,
  // code 1, on a 1 m grid): that grid blurred (FAIRWAY_PHOTO_BLUR_M), and how far each pixel is
  // from the edge read back from the blur - for a straight edge a Gaussian blur gives
  // Phi(distance / sigma), so distance = sigma * probit(value). The grid's steps come out as a
  // smooth outline.
  const photoFair = (() => {
    const o = scene.imagery?.overlay;
    if (!o?.codes) return null;
    const oc = document.createElement('canvas');
    oc.width = o.w; oc.height = o.h;
    const id = oc.getContext('2d').createImageData(o.w, o.h);
    let any = false;
    for (let i = 0; i < o.codes.length; i++) {
      const v = o.codes[i] === 1 ? 255 : 0;
      if (v) any = true;
      id.data[i * 4] = id.data[i * 4 + 1] = id.data[i * 4 + 2] = v; id.data[i * 4 + 3] = 255;
    }
    if (!any) return null;
    oc.getContext('2d').putImageData(id, 0, 0);
    const c = document.createElement('canvas');
    c.width = c.height = M;
    const g = c.getContext('2d');
    g.fillStyle = '#000'; g.fillRect(0, 0, M, M);
    g.imageSmoothingEnabled = true;
    const [psx, psz] = course.photoShift || [0, 0];   // (found in the photo: moved with it)
    g.drawImage(oc, (o.minX + psx - x0) / ms, (z1 - o.maxZ - psz) / ms, (o.w * o.res) / ms, (o.h * o.res) / ms);
    return blurredField(c, FAIRWAY_PHOTO_BLUR_M);
  })();
  // fairways, and a fringe of fairway-cut grass round every green (where it isn't green itself)
  const fair = field(['fairway']), fringe = field(['green'], FRINGE_M);
  F.fairway = fair.map((v, q) => Math.max(v,
    photoFair ? Math.min(photoFair[q], 1 - F.green[q], 1 - F.bunker[q], 1 - F.water[q], 1 - F.tee[q]) : 0,
    Math.min(fringe[q], 1 - F.green[q])));
  // (the green on top of everything mown: a fairway or tee drawn over a green's edge - their outlines
  // overlap on the map - was both at once there, and the ground material, adding the mown surfaces,
  // drew it as a pale crescent on the green. The collar comes next, then the fairway: OTGQuickUpdate too)
  for (let q = 0; q < M * M; q++) {
    const ng = 1 - F.green[q];
    if (F.fairway[q] > ng) F.fairway[q] = ng;
    if (F.tee[q] > ng) F.tee[q] = ng;
  }
  // The collar round each green: the green's outline grown FRINGE_M, less the green, any sand, water or
  // tee - smooth outlines both sides, as the fairway's. (Cut from the play surfaces' metre grid it
  // stepped and wobbled along the fairway, a metre wide here and two there: derive-layers.js)
  const collar = new Float32Array(M * M);
  for (let q = 0; q < M * M; q++) collar[q] = Math.min(fringe[q], 1 - F.green[q], 1 - F.bunker[q], 1 - F.water[q], 1 - F.tee[q]);
  await tick();
  // the rough: everything the others aren't
  F.rough = new Float32Array(M * M);
  for (let q = 0; q < M * M; q++) F.rough[q] = 1 - Math.max(F.fairway[q], F.green[q], F.tee[q], F.bunker[q], F.water[q]);
  // the photo, its mown grass evened out where the course has game colours (see evenMownPhoto)
  if (photoCanvas) {
    evenMownPhoto(photoCanvas, F, M, course.surface);
    await put('photo.jpg', await blobOf(photoCanvas, 'image/jpeg', 0.9), 'image/jpeg');
    const [psx, psz] = course.photoShift || [0, 0];   // (what this photo.jpg has: the quick update moves it from there)
    await put('photo_shift.json', new Blob([JSON.stringify({ x: psx, z: psz })]), 'application/json');
    // (not for a lost course's old photo: today's Sentinel-2 sees the fields that replaced it)
    if (scene.imagery?.provider !== 'lost') try {
      const pc = await photoColour(photoCanvas, scene, x0, z1, span);
      if (pc) await put('photo_colour.png', await pngRGB(pc, PHOTO_COLOUR_SIDE, PHOTO_COLOUR_SIDE), 'image/png');
    } catch (err) { console.warn('photo colour skipped', err); }
  }
  await tick();
  let waterLayer = null;
  for (const [k, v] of Object.entries(F)) {
    const b = new Uint8Array(M * M);
    for (let q = 0; q < b.length; q++) b[q] = Math.round(v[q] * 255);
    if (k === 'water') waterLayer = b;
    await put(`layer_${k}.png`, await png8(b, M, M), 'image/png');
  }

  // ---- trees, holes, and the numbers the import needs
  const ue = (x, y, z) => ({ x: Math.round((x - x0) * 100), y: Math.round((z1 - z) * 100), z: Math.round((y - base) * 100) });
  const yAt = (x, z) => course.heightAt(x, z) ?? lo;
  // (each tree as the game draws it: its model, turn and size; see Forest.build in trees.js)
  const forest = scene.forest, models = forest?.models || [];
  const planted = forest?.trees || scene.trees?.all || [];
  const trees = planted.map((t) => {
    const out = { ...ue(t.x, yAt(t.x, t.z), t.z), h: Math.round(t.h * 100), r: Math.round(t.r * 100), kind: t.kind || null };
    const md = models[t.variant]?.near;
    if (md) {
      const sy = t.h / md.height;
      const sxz = Math.min(sy * 1.5, Math.max(sy * 0.7, t.r / Math.max(0.1, md.crown))) * (0.92 + 0.16 * hash(t.x, t.z, 5.3));
      Object.assign(out, {
        variant: t.variant, yaw: +(((t.rot || 0) * 180) / Math.PI).toFixed(1),
        sx: +(sxz * (0.9 + 0.2 * hash(t.x, t.z, 7.7))).toFixed(3), sy: +(sxz * (0.9 + 0.2 * hash(t.x, t.z, 9.1))).toFixed(3), sz: +sy.toFixed(3),
      });
    }
    return out;
  });
  await put('trees.json', JSON.stringify(trees), 'application/json');
  // (on the server before any tree model: the server tells an earlier export's models from this
  // one's by tree_models.json being newer than trees.json - server.js staleTreeFiles)
  await flush();

  // ---- models: the trees the course uses, a grass tuft, and the water
  const exporter = new GLTFExporter();
  const glb = (object) => exporter.parseAsync(object, { binary: true }).then((b) => new Blob([b], { type: 'model/gltf-binary' }));
  if (withModels) {
    status('Exporting tree models…');
    await tick();
    const used = [...new Set(trees.map((t) => t.variant).filter((v) => v != null))];
    const list = [];
    // (each picture written once: variants share their bark, and often their leaves in the same
    // colours; the others point at the first one's file)
    const files = new Map();
    const once = async (key, file, make) => {
      if (!key) return null;
      if (!files.has(key)) files.set(key, make().then(async (b) => { if (!b) return null; await put(file, b, b.type); return file; }));
      return files.get(key);
    };
    for (const vi of used) {
      const { v, near } = models[vi];
      const mesh = treeMesh(near);
      if (!mesh) continue;
      await put(`tree_${vi}.glb`, await glb(mesh), 'model/gltf-binary');
      const entry = { variant: vi, kind: v.kind, file: `tree_${vi}.glb`, height: +near.height.toFixed(3), crown: +near.crown.toFixed(3) };
      const lm = near.leafMat?.map, bm = near.barkMat?.map, bn = near.barkMat?.normalMap;
      const leaves = await once(lm?.image && `${imageKey(lm.image)}|${JSON.stringify([v.tint || null, !!v.raw, !!v.green])}`,
        `tree_${vi}_leaves.png`, () => picture(lm, 'image/png', (d) => leafColours(d, v)));
      if (leaves) entry.leaves = leaves;
      const bark = await once(bm?.image && imageKey(bm.image), `tree_${vi}_bark.jpg`, () => picture(bm, 'image/jpeg'));
      if (bark) entry.bark = bark;
      const barkN = await once(bn?.image && imageKey(bn.image), `tree_${vi}_bark_n.jpg`, () => picture(bn, 'image/jpeg'));
      if (barkN) entry.barkNormal = barkN;
      list.push(entry);
      status(`Exporting tree models… ${list.length}/${used.length}`);
    }
    await put('tree_models.json', JSON.stringify(list, null, 1), 'application/json');
  }
  {
    const g = tuftGeometry({ blades: 12, spread: 0.04, lean: [0.01, 0.05], height: [0.08, 0.16], width: [0.006, 0.01] });
    const keep = new THREE.BufferGeometry();
    for (const k of ['position', 'normal', 'uv']) if (g.attributes[k]) keep.setAttribute(k, g.attributes[k]);
    if (g.index) keep.setIndex(g.index);
    keep.computeVertexNormals();
    const m = new THREE.Mesh(keep, new THREE.MeshStandardMaterial({ color: 0x4f7a2e, roughness: 0.9, side: THREE.DoubleSide }));
    m.name = 'GrassTuft';
    await put('grass_tuft.glb', await glb(m), 'model/gltf-binary');
  }
  status('Exporting water…');
  await tick();
  const water = waterMesh(scene, wg, { hts, N, step, base });
  if (water) {
    await put('water.glb', await glb(water.mesh), 'model/gltf-binary');
    await put('water.json', JSON.stringify(water.info, null, 1), 'application/json');
  }
  const sea = seaMesh(scene, wg, base);
  if (sea) {
    await put('sea.glb', await glb(sea.mesh), 'model/gltf-binary');
    await put('sea.json', JSON.stringify(sea.info, null, 1), 'application/json');
  }
  await put('water_bodies.json', JSON.stringify(waterBodies(course, ue)), 'application/json');
  status('Exporting buildings, paths, bridges and cars…');
  await tick();
  const props = [];
  for (const p of propMeshes(scene, x0, z1, base)) {
    await put(p.file, await glb(p.mesh), 'model/gltf-binary');
    props.push(p.info);
  }
  await put('props.json', JSON.stringify(props, null, 1), 'application/json');
  const P3 = (p) => (p ? ue(p.x, yAt(p.x, p.z), p.z) : null);
  const holes = course.holes.map((h) => ({
    number: h.number, par: h.par, index: h.index,
    tees: Object.fromEntries(Object.entries(h.tees).map(([k, p]) => [k, P3(p)])),
    pins: Object.fromEntries(Object.entries(h.pins).map(([k, p]) => [k, P3(p)])),
    aims: h.aims.map(P3), green: P3(h.greenCenter),
  }));
  await put('holes.json', JSON.stringify(holes, null, 1), 'application/json');

  // ---- what playing the course needs (the Unreal game, unreal/OpenTeeGolf): the course's surfaces
  // as the game's own surfaceAt has them (map outlines, fairways and paths found in the photo, out
  // of bounds, water) every PLAY_RES metres; and in play.json, in the game's course metres (x east,
  // z north, y up), the holes, drop zones, the trees' and buildings' shapes for the ball to hit,
  // and how that frame sits on the export's heightmap. (The game plays on the heightmap's ground.)
  status('Exporting play data…');
  await tick();
  const sw = Math.ceil(W / PLAY_RES), sh = Math.ceil(H / PLAY_RES);
  const codes = new Uint8Array(sw * sh);
  for (let j = 0; j < sh; j++) {
    const z = maxZ - (j + 0.5) * PLAY_RES;
    for (let i = 0; i < sw; i++) {
      const x = minX + (i + 0.5) * PLAY_RES;
      let s = course.surfaceAt(x, z);
      if (s === 'tee' && teeFlat(course, x, z) < 0.5) s = 'rough';   // (a tee's bank: as painted, teeFlat)
      codes[j * sw + i] = s == null ? 0 : SURFACE_CODES.indexOf(s) > 0 ? SURFACE_CODES.indexOf(s) : SURFACE_CODES.indexOf('rough');
    }
    if ((j & 127) === 0) { status(`Exporting play data… ${Math.round((100 * j) / sh)}%`); await tick(); }
  }
  await put('surfaces.png', await png8(codes, sw, sh), 'image/png');
  const r3 = (v) => Math.round(v * 1000) / 1000;
  const PT = (p) => (p ? { x: r3(p.x), y: r3(course.heightAt(p.x, p.z) ?? p.y), z: r3(p.z) } : null);
  const map = (o) => Object.fromEntries(Object.entries(o || {}).map(([k, p]) => [k, PT(p)]));
  const bboxOf = (poly) => { const xs = poly.map((q) => q[0]), zs = poly.map((q) => q[1]); return [Math.min(...xs), Math.min(...zs), Math.max(...xs), Math.max(...zs)].map(r3); };
  const play = {
    version: 1, name: course.name, id, location: course.location || '', lat: course.lat ?? null, lon: course.lon ?? null,
    altitudeM: course.altitudeM || 0, defaultStimp: course.defaultStimp || 10,
    // (the course editor's mowing: the Unreal game's stripes off where it's "none")
    mowing: course.mowing || null,
    // (each surface's colours: "photo", the aerial photo's own; "game", the game's palette - the Unreal ground material's PhotoColour_<k>)
    colours: { fairway: course.surface?.fairway === 'photo' ? 'photo' : 'game', green: course.surface?.green === 'photo' ? 'photo' : 'game', rough: course.surface?.rough === 'photo' ? 'photo' : 'game' },
    bounds: { minX, maxX, minZ, maxZ },
    // (the heightmap: sample i, j at x0 + i * metresPerSample, z1 - j * metresPerSample; value v at
    // heightBaseMetres + v / 65535 * heightRangeMetres)
    heightmap: { file: 'heightmap.png', x0, z1, metresPerSample: step, samples: N, heightBaseMetres: base, heightRangeMetres: range },
    surfaces: { file: 'surfaces.png', minX, maxZ, res: PLAY_RES, w: sw, h: sh, codes: SURFACE_CODES },
    holes: course.holes.map((h) => ({
      number: h.number, par: h.par, index: h.index ?? null, greenR: r3(h.greenR || 0),
      tees: map(h.tees), pins: map(h.pins), greenCenter: PT(h.greenCenter), aims: (h.aims || []).map(PT), path: (h.path || []).map(PT),
    })),
    dropZones: (course.hazards || []).filter((z) => z.dropZone).map((z) => ({ ...PT(z.dropZone), bbox: z.poly?.length ? bboxOf(z.poly) : null })),
    // trees: [x, z, trunkTop, trunkR, kind, cone ? 1 : 0, coneBase | cy, coneH | rh, coneR | rv]
    trees: (scene.trees?.all || []).filter((t) => t.trunkTop != null).map((t) => t.coneBase != null
      ? [r3(t.x), r3(t.z), r3(t.trunkTop), r3(t.trunkR), t.kind || '', 1, r3(t.coneBase), r3(t.coneH), r3(t.coneR)]
      : [r3(t.x), r3(t.z), r3(t.trunkTop), r3(t.trunkR), t.kind || '', 0, r3(t.cy), r3(t.rh), r3(t.rv)]),
    solids: solids.filter((b) => b.pts?.length >= 3).map((b) => ({ h: r3(b.h), kind: b.kind || 'building', pts: b.pts.map(([x, z]) => [r3(x), r3(z)]) })),
    // (swimming pools, lib/pools.js: the game digs each a tiled basin with water in it, OTGPools.cpp)
    pools: (course.pools || []).filter((p) => p.pts?.length >= 3).map((p) => ({ src: p.src, pts: p.pts.map(([x, z]) => [r3(x), r3(z)]) })),
  };
  await put('play.json', JSON.stringify(play), 'application/json');
  // ---- the masks the Unreal game grows its grass, stripes, pebbles and boulders from
  {
    const wgeo = water?.mesh.geometry;
    const { layers, boulders } = await deriveLayers({
      surfaces: play.surfaces, codes8: codes, trees: play.trees, holes, x0, z1, size: span,
      water: wgeo ? { pos: wgeo.attributes.position.array, index: wgeo.index.array } : null,
      waterLayer, waterM: M, greenField: F.green, collarField: collar, heights: v16, hn: N, heightRange: range, tick, status,
    });
    for (const l of layers) await put(l.file, await (l.channels === 3 ? pngRGB(l.data, l.w, l.h) : png8(l.data, l.w, l.h)), 'image/png');
    if (boulders) await put('boulders.json', JSON.stringify(boulders), 'application/json');
    const road = roadLayer(course, scene, x0, z1, span);
    if (road) await put(road.file, await png8(road.data, road.w, road.h), 'image/png');
    const bays = bayLines(course, scene, x0, z1);
    if (bays) await put('parking.json', JSON.stringify(bays), 'application/json');
  }
  const meta = {
    name: course.name, id, lat: course.lat ?? null, lon: course.lon ?? null,
    samples: N, metresPerSample: step, sizeMetres: span,
    // (Landscape import: Location 0,0,Z, Scale X = Y = metresPerSample * 100, Scale Z = zScale)
    landscape: { scaleXY: step * 100, scaleZ: +zScale.toFixed(4), locationZ: +((range / 2) * 100).toFixed(1) },
    heightBaseMetres: base, heightRangeMetres: range,
    courseOrigin: { x: x0, z: z1 },
    coords: 'Unreal X = east, Y = south, Z up, centimetres; 0,0 = the landscape\'s north-west corner; Z = 0 at heightBaseMetres',
    trees: trees.length, holes: holes.length,
    // (where photo.jpg came from: the source picked in the course builder, automatically or by the player)
    photo: scene.imagery ? { provider: scene.imagery.provider || null, source: scene.imagery.source, attribution: scene.imagery.attribution || null, pick: scene.imagery.pick } : null,
    exported: new Date().toISOString(),
  };
  // (course.json last: once it's there, the export is complete)
  await flush();
  times.push([lapName, performance.now() - lapAt]);
  console.log(`[export] ${id}: ${times.map(([k, ms]) => `${k} ${(ms / 1000).toFixed(1)} s`).join(' · ')}`);
  // (how long it took, step by step: loading the course, then each part of the export)
  if (loadSeconds) meta.loadSeconds = loadSeconds;
  meta.exportSeconds = Object.fromEntries(times.map(([k, ms]) => [k, +(ms / 1000).toFixed(1)]));
  await put('course.json', JSON.stringify(meta, null, 1), 'application/json');
  await flush();
  status(`Exported ${N}×${N} landscape, ${trees.length.toLocaleString()} trees, ${holes.length} holes`);
  return meta;
}

const tick = () => new Promise((r) => setTimeout(r, 0));
const PUTS_AT_ONCE = 6;

// A canvas (or image) as a file. Not canvas.toBlob: Chrome encodes for that only when the page is
// idle, and waits up to a second for it - with the course drawing every frame there never was a
// moment, and every picture took a second however small. An OffscreenCanvas encodes at once.
async function blobOf(src, type, quality) {
  let oc = src;
  if (!(typeof OffscreenCanvas !== 'undefined' && src instanceof OffscreenCanvas)) {
    oc = new OffscreenCanvas(src.width, src.height);
    oc.getContext('2d').drawImage(src, 0, 0);
  }
  return oc.convertToBlob({ type, quality });
}
// (the same picture, the same key: for writing each tree picture once)
const imageKeys = new WeakMap();
let nextImageKey = 1;
function imageKey(img) {
  if (!imageKeys.has(img)) imageKeys.set(img, `img${nextImageKey++}`);
  return imageKeys.get(img);
}

// layer_road.png: the public roads (OpenStreetMap, each as wide as lib/roads.js made it), the paved
// car parks and their aisles, on the landscape's square (ROAD_SIZE pixels a side, row 0 north), crisp
// edged as layer_path.png is (0.5 on the edge). The Unreal game paints asphalt there and grows no
// grass on it; the cart paths stay in layer_path.png. Null when the course has none.
const ROAD_SIZE = 4096;
const AISLE_W = 6;
// The aerial photo's colours brought to Sentinel-2's. Aerial photos (Esri's above all) are processed
// bright, pale and minty - Majestic Springs' 2.6 times Sentinel-2's brightness, and redder - and are
// a patchwork of photos taken at different times. Sentinel-2 cloudless is one even mosaic with truer
// colour, but 10 m a pixel. Both blurred to PHOTO_COLOUR_BLUR_M; the ratio, per channel, is what the
// game multiplies the photo by as a course loads (OTGTextures.cpp ColourPhoto). Over photo.jpg's area,
// rows north to south; 1 (160) where there's no Sentinel-2. null without any.
const PHOTO_COLOUR_SIDE = 512, PHOTO_COLOUR_BLUR_M = 30;
async function photoColour(photoCanvas, scene, x0, z1, span) {
  const S = PHOTO_COLOUR_SIDE, res = span / S;
  const s2 = await scene.sentinelCanvas?.(S, S, x0, z1, res, 14);
  if (!s2) return null;
  const blurred = (src) => {
    const c = document.createElement('canvas');
    c.width = c.height = S;
    const g = c.getContext('2d', { willReadFrequently: true });
    g.filter = `blur(${Math.max(1, PHOTO_COLOUR_BLUR_M / res)}px)`;
    g.drawImage(src, 0, 0, S, S);
    return g.getImageData(0, 0, S, S).data;
  };
  const P = blurred(photoCanvas), Q = blurred(s2), out = new Uint8Array(S * S * 3);
  for (let q = 0; q < S * S; q++) {
    for (let c = 0; c < 3; c++) {
      const r = Q[q * 4 + 3] < 16 || P[q * 4 + 3] < 16 ? 1 : (Q[q * 4 + c] + 1) / (P[q * 4 + c] + 1);
      out[q * 3 + c] = Math.round(Math.min(1.59, Math.max(0.1, r)) * 160);
    }
  }
  return out;
}

function roadLayer(course, scene, x0, z1, size) {
  const roads = course.roads?.roads || [];
  // (the map's surface, not the photo's: a car park under trees reads green from above)
  const lots = (course.parking?.lots || []).filter((l) => l.pts?.length > 2 && /asphalt|paved|concrete/.test(l.surface || 'asphalt'));
  const aisles = course.parking?.aisles || [];
  if (!roads.length && !lots.length && !aisles.length) return null;
  const k = ROAD_SIZE / size;
  const c = document.createElement('canvas');
  c.width = c.height = ROAD_SIZE;
  const g = c.getContext('2d', { willReadFrequently: true });
  g.fillStyle = '#000'; g.fillRect(0, 0, ROAD_SIZE, ROAD_SIZE);
  const P = ([x, z]) => [(x - x0) * k, (z1 - z) * k];
  const line = (pts) => { g.beginPath(); pts.forEach((p, i) => (i ? g.lineTo(...P(p)) : g.moveTo(...P(p)))); };
  g.fillStyle = g.strokeStyle = '#fff';
  g.lineCap = 'round'; g.lineJoin = 'round';
  for (const lot of lots) { line(lot.pts); g.closePath(); g.fill(); }
  for (const a of aisles) if (a.pts?.length > 1) { g.lineWidth = AISLE_W * k; line(a.pts); g.stroke(); }
  for (const r of roads) if (r.pts?.length > 1) { g.lineWidth = Math.max(2.5, r.width || 6) * k; line(r.pts); g.stroke(); }
  // (a pixel's blur: the edge a smooth ramp through 0.5, as the path's)
  const soft = document.createElement('canvas');
  soft.width = soft.height = ROAD_SIZE;
  const sg = soft.getContext('2d', { willReadFrequently: true });
  sg.filter = 'blur(1px)';
  sg.drawImage(c, 0, 0);
  const rgba = sg.getImageData(0, 0, ROAD_SIZE, ROAD_SIZE).data;
  const data = new Uint8Array(ROAD_SIZE * ROAD_SIZE);
  for (let q = 0; q < data.length; q++) data[q] = rgba[q * 4];
  return { file: 'layer_road.png', w: ROAD_SIZE, h: ROAD_SIZE, data };
}

// parking.json: the white lines of the paved car parks' bays - the bays the cars were parked in
// (scene.js findCars: laid out from the map, slid to fit the cars in the photo) - each bay's two sides and,
// for a row along an aisle, its back (where two rows meet back to back, the line between them).
// { lines: [[ax, ay, bx, by], ...] } in metres, x east and y south of the landscape's north-west corner.
// Null when the course has no paved car park with bays.
function bayLines(course, scene, x0, z1) {
  const lots = scene?.parking?.lots || [];
  const lines = [], seen = new Set();
  const key = (x, y) => `${Math.round(x * 10)},${Math.round(y * 10)}`;
  const add = ([ax, az], [bx, bz]) => {
    const a = [ax - x0, z1 - az], b = [bx - x0, z1 - bz];
    const k1 = key(...a) + ':' + key(...b), k2 = key(...b) + ':' + key(...a);
    if (seen.has(k1) || seen.has(k2)) return;
    seen.add(k1);
    lines.push([...a, ...b].map((v) => +v.toFixed(3)));
  };
  lots.forEach((lot, li) => {
    // (the map's surface, as the road layer's: the asphalt is drawn from it)
    const mapped = course.parking?.lots?.[li];
    if (!lot.bays?.length || !/asphalt|paved|concrete/.test(mapped?.surface || lot.surface || 'asphalt')) return;
    for (const b of lot.bays) {
      const [c0, c1, c2, c3] = bayCorners(b);
      add(c0, c3); add(c1, c2);
      if (b.aisle !== false) add(c2, c3);
    }
  });
  return lines.length ? { lines } : null;
}

// How flat the ground is for tee grass at x, z: 1 on a tee's top, 0 down its bank - 0.5 at a 12%
// slope, read over 3 m (the ground scan's metre steps evened out), as a distance field's edge so
// the outline it cuts comes out smooth
const TEE_STEEP = 0.12, TEE_STEEP_BAND = 0.08;
function teeFlat(course, x, z) {
  const h = (a, b) => course.heightAt(a, b);
  const e = h(x + 1.5, z), w = h(x - 1.5, z), n = h(x, z + 1.5), so = h(x, z - 1.5);
  if (e == null || w == null || n == null || so == null) return 1;
  const slope = Math.hypot(e - w, n - so) / 3;
  return Math.max(0, Math.min(1, 0.5 + (TEE_STEEP - slope) / TEE_STEEP_BAND));
}

// The play data's surfaces, every PLAY_RES metres, as codes into this list (0: off the course);
// the same order as the game's C++ (OTGBallPhysics.h, otg::Surface)
const PLAY_RES = 0.5;
const SURFACE_CODES = ['', 'water', 'green', 'fringe', 'fairway', 'tee', 'firstcut', 'rough', 'deeprough', 'native', 'path', 'sand', 'oob'];

// A texture's picture as a file (up to 2048 px), optionally with its pixels changed (d: RGBA)
async function picture(tex, type, change = null) {
  const img = tex?.image;
  if (!img || !(img.width > 0)) return null;
  const k = Math.min(1, 2048 / Math.max(img.width, img.height));
  const c = new OffscreenCanvas(Math.round(img.width * k), Math.round(img.height * k));
  const g = c.getContext('2d', { willReadFrequently: true });
  g.drawImage(img, 0, 0, c.width, c.height);
  if (change) { const d = g.getImageData(0, 0, c.width, c.height); change(d.data); g.putImageData(d, 0, 0); }
  return blobOf(c, type, 0.9);
}
// The game's leaf colouring (trees.js leafColour), in linear light: aspen-type pictures turned
// summer green, then a richer green (not for raw pictures: moss, flowers stay their colours) and
// the species' own shade
function leafColours(d, v) {
  const lin = new Float32Array(256);
  for (let i = 0; i < 256; i++) { const c = i / 255; lin[i] = c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; }
  const srgb = (x) => { x = Math.min(1, Math.max(0, x)); return Math.round((x <= 0.0031308 ? x * 12.92 : 1.055 * x ** (1 / 2.4) - 0.055) * 255); };
  const tint = v.tint || [1, 1, 1], rich = v.raw ? [1, 1, 1] : [0.6, 0.68, 0.5];
  const k = [rich[0] * tint[0], rich[1] * tint[1], rich[2] * tint[2]];
  for (let o = 0; o < d.length; o += 4) {
    let r = lin[d[o]], g = lin[d[o + 1]], b = lin[d[o + 2]];
    if (v.green) { const l = (0.3 * r + 0.6 * g + 0.1 * b) * 1.15; r = l * 0.55; g = l * 0.85; b = l * 0.32; }
    d[o] = srgb(r * k[0]); d[o + 1] = srgb(g * k[1]); d[o + 2] = srgb(b * k[2]);
  }
}

// A tree model as one mesh for glTF: bark (its picture's tiling put into the uvs) and leaves (both
// sides), with plain standard materials the exporter knows and no pictures: build_course.py dresses
// them in tree_N_*.png / .jpg (dress_tree, by the materials' names), and packing the pictures into
// every model too was most of the time the export took over the trees
function treeMesh(near) {
  const strip = (g) => {
    const out = new THREE.BufferGeometry();
    for (const k of ['position', 'normal', 'uv']) if (g.attributes[k]) out.setAttribute(k, g.attributes[k].clone());
    if (g.index) out.setIndex(g.index.clone());
    if (!out.attributes.normal) out.computeVertexNormals();
    return out;
  };
  const bark = strip(near.bark), leaves = strip(near.leaves);
  if (!bark.attributes.uv || !leaves.attributes.uv) return null;
  // (the bark's tiling put into its uvs: a texture's repeat doesn't survive every importer)
  const bm = near.barkMat?.map;
  if (bm) {
    const uv = bark.attributes.uv;
    for (let i = 0; i < uv.count; i++) uv.setXY(i, uv.getX(i) * bm.repeat.x + bm.offset.x, uv.getY(i) * bm.repeat.y + bm.offset.y);
  }
  const barkMat = new THREE.MeshStandardMaterial({ name: 'Bark', roughness: 0.9 });
  const leafMat = new THREE.MeshStandardMaterial({ name: 'Leaves', alphaTest: 0.5, side: THREE.DoubleSide, roughness: 0.75 });
  const b = new THREE.Mesh(bark, barkMat), l = new THREE.Mesh(leaves, leafMat);
  b.name = 'Bark'; l.name = 'Leaves';
  const group = new THREE.Group();
  group.name = 'Tree';
  group.add(b, l);
  return group;
}

// Ponds and lakes as outlines at their level (points about 5 m apart), streams and rivers as centre
// lines with their width and level (every 10 m); sloping water mapped as an outline (creeks on desert
// courses) as a lake at its average level. ue(x, y, z): course metres to Unreal centimetres.
function waterBodies(course, ue) {
  const out = [], chains = new Set();
  for (const wb of course.waterBodies || []) {
    if (wb.sea || !wb.poly?.length) continue;
    if (wb.ribbon?.chain) { chains.add(wb.ribbon.chain); continue; }
    const pts = [];
    let last = null;
    for (const [x, z] of wb.poly) {
      if (last && Math.hypot(x - last[0], z - last[1]) < 5) continue;
      pts.push(ue(x, wb.level, z)); last = [x, z];
    }
    if (pts.length >= 3) out.push({ type: 'lake', points: pts });
  }
  for (const c of chains) {
    const pts = [];
    for (let i = 0; i < c.pts.length; i += 5) {
      const [x, z] = c.pts[i], lvl = c.level ? c.level[i] : null;
      if (lvl == null) continue;
      pts.push({ ...ue(x, lvl, z), w: Math.round(Math.max(MIN_HW, c.hw[i]) * 200) });
    }
    const n = c.pts.length - 1;
    if (n % 5 && c.level) { const [x, z] = c.pts[n]; pts.push({ ...ue(x, c.level[n], z), w: Math.round(Math.max(MIN_HW, c.hw[n]) * 200) }); }
    if (pts.length >= 2) out.push({ type: 'river', points: pts });
  }
  return out;
}

// The built things the scene noted (scene.exportProps: { kind, mesh }), one mesh per kind, in the
// landscape's frame like the water: scene (x, y, z) -> (-x - x0, y - base, z1 - z) metres, a half
// turn about the vertical (the scene's x is the course's mirrored), so the triangles keep facing
// the way they did. Instanced meshes (cars) are written out one copy per instance, each in its
// instance's colour. Colours per vertex (white where there were none).
function propMeshes(scene, x0, z1, base) {
  const byKind = new Map();
  const m4 = new THREE.Matrix4(), col = new THREE.Color();
  const add = (kind, g, tint) => {
    const p = g.attributes.position, n = g.attributes.normal;
    const pos = new Float32Array(p.count * 3), nor = new Float32Array(p.count * 3), c = new Float32Array(p.count * 3);
    const src = g.attributes.color;
    for (let i = 0; i < p.count; i++) {
      pos[i * 3] = -p.getX(i) - x0; pos[i * 3 + 1] = p.getY(i) - base; pos[i * 3 + 2] = z1 - p.getZ(i);
      if (n) { nor[i * 3] = -n.getX(i); nor[i * 3 + 1] = n.getY(i); nor[i * 3 + 2] = -n.getZ(i); }
      const r = src ? src.getX(i) : 1, gg = src ? src.getY(i) : 1, b = src ? src.getZ(i) : 1;
      c[i * 3] = r * tint.r; c[i * 3 + 1] = gg * tint.g; c[i * 3 + 2] = b * tint.b;
    }
    const q = new THREE.BufferGeometry();
    q.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    q.setAttribute('normal', new THREE.BufferAttribute(nor, 3));
    q.setAttribute('color', new THREE.BufferAttribute(c, 3));
    if (g.index) q.setIndex(new THREE.BufferAttribute(Uint32Array.from(g.index.array), 1));
    else q.setIndex(new THREE.BufferAttribute(Uint32Array.from({ length: p.count }, (_, i) => i), 1));
    if (!n) q.computeVertexNormals();
    if (!byKind.has(kind)) byKind.set(kind, []);
    byKind.get(kind).push(q);
  };
  for (const { kind, mesh } of scene.exportProps || []) {
    if (!mesh?.geometry?.attributes?.position) continue;
    mesh.updateWorldMatrix(true, false);
    if (mesh.isInstancedMesh) {
      for (let i = 0; i < mesh.count; i++) {
        mesh.getMatrixAt(i, m4);
        m4.premultiply(mesh.matrixWorld);
        if (mesh.instanceColor) mesh.getColorAt(i, col); else col.setRGB(1, 1, 1);
        add(kind, mesh.geometry.clone().applyMatrix4(m4), col.clone());
      }
    } else {
      add(kind, mesh.geometry.clone().applyMatrix4(mesh.matrixWorld), new THREE.Color(1, 1, 1));
    }
  }
  const out = [];
  for (const [kind, parts] of byKind) {
    let nv = 0, ni = 0;
    for (const q of parts) { nv += q.attributes.position.count; ni += q.index.count; }
    const pos = new Float32Array(nv * 3), nor = new Float32Array(nv * 3), c = new Float32Array(nv * 3), idx = new Uint32Array(ni);
    let ov = 0, oi = 0;
    for (const q of parts) {
      pos.set(q.attributes.position.array, ov * 3); nor.set(q.attributes.normal.array, ov * 3); c.set(q.attributes.color.array, ov * 3);
      for (let i = 0; i < q.index.count; i++) idx[oi++] = q.index.array[i] + ov;
      ov += q.attributes.position.count;
    }
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    g.setAttribute('normal', new THREE.BufferAttribute(nor, 3));
    g.setAttribute('color', new THREE.BufferAttribute(c, 3));
    g.setIndex(new THREE.BufferAttribute(idx, 1));
    g.computeBoundingBox();
    const b = g.boundingBox;
    const mesh = new THREE.Mesh(g, new THREE.MeshStandardMaterial({ name: kind, vertexColors: true, roughness: 0.85, side: THREE.DoubleSide }));
    mesh.name = kind;
    const file = `props_${kind}.glb`;
    out.push({ file, mesh, info: { kind, file, triangles: idx.length / 3, min: { x: b.min.x * 100, y: b.min.z * 100, z: b.min.y * 100 }, max: { x: b.max.x * 100, y: b.max.z * 100, z: b.max.y * 100 } } });
  }
  return out;
}

// Every water surface as one mesh in the landscape's frame: x east and z south of the north-west
// corner, y up from the export's base height, metres.
//
// Ponds and streams are laid on the landscape's own grid rather than taken from the game's meshes
// (each pond's bare outline, each piece of a stream its own ribbon): those leave gaps in Unreal
// wherever the bank dips below the water just outside the outline (the landscape's samples don't
// fall on the outline, and the export carves the beds deeper), and seams where two pieces of a
// stream meet. Here every grid point within WATER_REACH_M of some water takes that water's level
// (the nearest: inside it first), and a square is water if any corner is inside the outline or
// already lies below its level. The surface so reaches past the outline until the bank rises above
// it, its edge tucked under the ground, and neighbouring pieces share their points. The sea isn't
// here: it's sea.glb (seaMesh). (wg: waterGrid's levels and distances)
const WATER_REACH_M = 2; // (within the top of the bank the export gives low shores: see exportForUnreal)
function waterMesh(scene, wg, { hts, N, step, base }) {
  const parts = [];
  // ---- ponds, lakes and streams on the landscape's grid
  const { lvl, dist } = wg;
  const wet = (k) => dist[k] === 0 || (dist[k] <= WATER_REACH_M && hts[k] < lvl[k] + 0.03);
  const vid = new Int32Array(N * N).fill(-1), gpos = [], gidx = [];
  const vert = (i, j) => {
    const k = j * N + i;
    if (vid[k] < 0) { vid[k] = gpos.length / 3; gpos.push(i * step, lvl[k] - base, j * step); }
    return vid[k];
  };
  for (let j = 0; j < N - 1; j++) for (let i = 0; i < N - 1; i++) {
    const a = j * N + i, b = a + 1, c = a + N, e = c + 1;
    if (Number.isNaN(lvl[a]) || Number.isNaN(lvl[b]) || Number.isNaN(lvl[c]) || Number.isNaN(lvl[e])) continue;
    if (!wet(a) && !wet(b) && !wet(c) && !wet(e)) continue;
    const va = vert(i, j), vb = vert(i + 1, j), vc = vert(i, j + 1), ve = vert(i + 1, j + 1);
    gidx.push(va, vc, vb, vb, vc, ve); // (facing up: x east, z south)
  }
  if (gidx.length) parts.push({ pos: new Float32Array(gpos), index: gidx, n: gpos.length / 3 });
  if (!parts.length) return null;
  let nv = 0, ni = 0;
  for (const q of parts) { nv += q.n; ni += q.index ? q.index.length : q.n; }
  const pos = new Float32Array(nv * 3), idx = new Uint32Array(ni);
  let ov = 0, oi = 0;
  for (const q of parts) {
    pos.set(q.pos, ov * 3);
    if (q.index) for (let i = 0; i < q.index.length; i++) idx[oi++] = q.index[i] + ov;
    else for (let i = 0; i < q.n; i++) idx[oi++] = ov + i;
    ov += q.n;
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  g.setIndex(new THREE.BufferAttribute(idx, 1));
  // (facing up: the mirroring turns the triangles over, so the winding is put right if it did)
  g.computeVertexNormals();
  let up = 0;
  for (let i = 1; i < g.attributes.normal.array.length; i += 3) up += g.attributes.normal.array[i];
  if (up < 0) {
    for (let i = 0; i < idx.length; i += 3) { const t = idx[i + 1]; idx[i + 1] = idx[i + 2]; idx[i + 2] = t; }
    g.index.needsUpdate = true;
    g.computeVertexNormals();
  }
  g.computeBoundingBox();
  const b = g.boundingBox;
  const mesh = new THREE.Mesh(g, new THREE.MeshStandardMaterial({ name: 'Water', color: 0x0d2a2e, roughness: 0.05 }));
  mesh.name = 'Water';
  // (its bounds in Unreal terms - X east, Y south, Z up, centimetres - to line the import up with)
  const info = { min: { x: b.min.x * 100, y: b.min.z * 100, z: b.min.y * 100 }, max: { x: b.max.x * 100, y: b.max.z * 100, z: b.max.y * 100 }, triangles: idx.length / 3 };
  return { mesh, info };
}

// The sea, as the game draws it (scene.addOcean: a 3 m grid grown a little under the beach), in the
// water's frame, on its own: the Unreal game draws it as open sea - swells, surf rolling in, foam
// along the beach - not as a pond. Its colours carry what the sea's shader needs per point: red,
// metres to the shore (up to 400); green, how far down the sea bed is (metres, negative).
// info: its bounds (Unreal cm), its level (metres, up from the export's base) and the way the
// swells travel (Unreal X east, Y south).
function seaMesh(scene, wg, base) {
  const parts = [];
  let level = null;
  for (const m of scene.waterMeshes || []) {
    const g0 = m.geometry;
    if (!g0?.attributes?.position || !g0.attributes.shore) continue;
    m.updateWorldMatrix(true, false);
    const g = g0.clone().applyMatrix4(m.matrixWorld);
    const p = g.attributes.position, sh = g0.attributes.shore, bed = g0.attributes.seabed;
    const pos = new Float32Array(p.count * 3), col = new Float32Array(p.count * 3);
    for (let i = 0; i < p.count; i++) {
      // (scene x is the course's mirrored)
      pos[i * 3] = -p.getX(i) - wg.x0; pos[i * 3 + 1] = p.getY(i) - base; pos[i * 3 + 2] = wg.z1 - p.getZ(i);
      col[i * 3] = sh.getX(i); col[i * 3 + 1] = bed ? bed.getX(i) : -50;
    }
    level ??= p.count ? p.getY(0) - base : null;
    parts.push({ pos, col, index: g.index ? g.index.array : null, n: p.count });
  }
  if (!parts.length) return null;
  let nv = 0, ni = 0;
  for (const q of parts) { nv += q.n; ni += q.index ? q.index.length : q.n; }
  const pos = new Float32Array(nv * 3), col = new Float32Array(nv * 3), idx = new Uint32Array(ni);
  let ov = 0, oi = 0;
  for (const q of parts) {
    pos.set(q.pos, ov * 3); col.set(q.col, ov * 3);
    if (q.index) for (let i = 0; i < q.index.length; i++) idx[oi++] = q.index[i] + ov;
    else for (let i = 0; i < q.n; i++) idx[oi++] = ov + i;
    ov += q.n;
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  g.setAttribute('color', new THREE.BufferAttribute(col, 3));
  g.setIndex(new THREE.BufferAttribute(idx, 1));
  // (facing up: the mirroring turns the triangles over)
  g.computeVertexNormals();
  let up = 0;
  for (let i = 1; i < g.attributes.normal.array.length; i += 3) up += g.attributes.normal.array[i];
  if (up < 0) {
    for (let i = 0; i < idx.length; i += 3) { const t = idx[i + 1]; idx[i + 1] = idx[i + 2]; idx[i + 2] = t; }
    g.index.needsUpdate = true;
  }
  // (flat: straight up everywhere)
  const nrm = g.attributes.normal.array;
  for (let i = 0; i < nrm.length; i += 3) { nrm[i] = 0; nrm[i + 1] = 1; nrm[i + 2] = 0; }
  g.computeBoundingBox();
  const b = g.boundingBox;
  const mesh = new THREE.Mesh(g, new THREE.MeshStandardMaterial({ name: 'Sea', vertexColors: true, roughness: 0.05 }));
  mesh.name = 'Sea';
  // (the scene's swell direction: x mirrored, z north -> Unreal X east, Y south)
  const sw = scene.swellDir || [0, 1];
  const info = {
    min: { x: b.min.x * 100, y: b.min.z * 100, z: b.min.y * 100 }, max: { x: b.max.x * 100, y: b.max.z * 100, z: b.max.y * 100 },
    triangles: idx.length / 3, levelMetres: level, swell: { x: -sw[0], y: -sw[1] },
  };
  return { mesh, info };
}

// For every point of the landscape's grid, the nearest pond, lake or stream (not the sea) within R
// metres of its smoothed outline: lvl, its level there (NaN: none), sd, how far outside the outline
// the point is (negative inside; Infinity: none), and dist, the same but 0 anywhere inside. A point
// inside some water takes the one it is deepest inside; otherwise the nearest.
function waterGrid(course, N, step, x0, z1, R) {
  const lvl = new Float32Array(N * N).fill(NaN), sd = new Float32Array(N * N).fill(Infinity);
  for (const wb of course.waterBodies || []) {
    if (wb.sea || !(wb.poly?.length > 2)) continue;
    const poly = smoothOutline(wb.poly, WATER_SMOOTH_M);
    const xs = poly.map((q) => q[0]), zs = poly.map((q) => q[1]);
    const i0 = Math.max(0, Math.floor((Math.min(...xs) - R - x0) / step)), i1 = Math.min(N - 1, Math.ceil((Math.max(...xs) + R - x0) / step));
    const j0 = Math.max(0, Math.floor((z1 - Math.max(...zs) - R) / step)), j1 = Math.min(N - 1, Math.ceil((z1 - Math.min(...zs) + R) / step));
    if (i1 < i0 || j1 < j0) continue;
    const w = i1 - i0 + 1, h = j1 - j0 + 1;
    // inside: the outline filled on a canvas whose pixel centres are the grid's points
    const c = document.createElement('canvas');
    c.width = w; c.height = h;
    const g = c.getContext('2d', { willReadFrequently: true });
    g.fillStyle = '#fff'; g.beginPath();
    poly.forEach(([x, z], k) => { const px = (x - x0) / step - i0 + 0.5, py = (z1 - z) / step - j0 + 0.5; if (k) g.lineTo(px, py); else g.moveTo(px, py); });
    g.closePath(); g.fill();
    const inside = g.getImageData(0, 0, w, h).data;
    // exact distance to the outline, worked out only within R of each of its edges
    const d = new Float32Array(w * h).fill(Infinity);
    for (let k = 0; k < poly.length; k++) {
      const [ax, az] = poly[k], [bx, bz] = poly[(k + 1) % poly.length];
      const a0 = Math.max(0, Math.floor((Math.min(ax, bx) - R - x0) / step) - i0), a1 = Math.min(w - 1, Math.ceil((Math.max(ax, bx) + R - x0) / step) - i0);
      const b0 = Math.max(0, Math.floor((z1 - Math.max(az, bz) - R) / step) - j0), b1 = Math.min(h - 1, Math.ceil((z1 - Math.min(az, bz) + R) / step) - j0);
      const dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz || 1e-9;
      for (let j = b0; j <= b1; j++) {
        const z = z1 - (j0 + j) * step;
        for (let i = a0; i <= a1; i++) {
          const x = x0 + (i0 + i) * step;
          const t = Math.max(0, Math.min(1, ((x - ax) * dx + (z - az) * dz) / l2));
          const e = Math.hypot(x - ax - dx * t, z - az - dz * t), q = j * w + i;
          if (e < d[q]) d[q] = e;
        }
      }
    }
    for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
      const q = j * w + i, isIn = inside[q * 4] > 127;
      if (!isIn && d[q] > R) continue;
      // (inside, further than R from the outline: -R)
      const s = isIn ? -Math.min(d[q], R) : d[q], k = (j0 + j) * N + i0 + i;
      if (s >= sd[k]) continue;
      const x = x0 + (i0 + i) * step, z = z1 - (j0 + j) * step;
      const L = wb.levelAt ? wb.levelAt(x, z) : wb.level;
      if (!Number.isFinite(L)) continue;
      lvl[k] = L; sd[k] = s;
    }
  }
  const dist = sd.map((s) => Math.max(0, s));
  return { lvl, sd, dist, x0, z1 };
}

// An outline with its corners rounded and its steps smoothed out: walked at 0.5 m, each point the
// average of those within about win metres either side (two box passes), kept about 1 m apart.
// (The map's ponds are straight runs between a few corners; outlines traced from the photo have
// steps a metre high.) The same outline always comes out the same (the water's mesh, banks and
// mask all use it).
const EDGE_SMOOTH_M = 1.5, WATER_SMOOTH_M = 2.5, FAIRWAY_PHOTO_BLUR_M = 1.6, FIELD_BLUR_M = 1.0;
const SHORE_M = 1.5, SHORE_SLOPE = 0.2; // (the even slope across every shoreline: metres either side, rise per metre)
const SMOOTH_GROUND_M = 1.5;            // (how much the ground round bunkers and water is blurred: the Gaussian's sigma)

// For every grid point within R metres of one of the outlines, that distance (into out, where smaller)
function outlineDistance(polys, out, N, step, x0, z1, R) {
  for (const poly of polys) {
    for (let k = 0; k < poly.length; k++) {
      const [ax, az] = poly[k], [bx, bz] = poly[(k + 1) % poly.length];
      const i0 = Math.max(0, Math.floor((Math.min(ax, bx) - R - x0) / step)), i1 = Math.min(N - 1, Math.ceil((Math.max(ax, bx) + R - x0) / step));
      const j0 = Math.max(0, Math.floor((z1 - Math.max(az, bz) - R) / step)), j1 = Math.min(N - 1, Math.ceil((z1 - Math.min(az, bz) + R) / step));
      const dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz || 1e-9;
      for (let j = j0; j <= j1; j++) {
        const z = z1 - j * step;
        for (let i = i0; i <= i1; i++) {
          const x = x0 + i * step;
          const t = Math.max(0, Math.min(1, ((x - ax) * dx + (z - az) * dz) / l2));
          const e = Math.hypot(x - ax - dx * t, z - az - dz * t), q = j * N + i;
          if (e < out[q]) out[q] = e;
        }
      }
    }
  }
}

// A Gaussian blur of an N x N grid (sigma in samples), separable, edges clamped
function blurGrid(src, N, sigma) {
  const r = Math.max(1, Math.ceil(sigma * 3)), w = [];
  let sum = 0;
  for (let k = -r; k <= r; k++) { const v = Math.exp(-(k * k) / (2 * sigma * sigma)); w.push(v); sum += v; }
  for (let k = 0; k < w.length; k++) w[k] /= sum;
  const tmp = new Float32Array(N * N), out = new Float32Array(N * N);
  for (let j = 0; j < N; j++) for (let i = 0; i < N; i++) {
    let s = 0;
    for (let k = -r; k <= r; k++) s += src[j * N + Math.min(N - 1, Math.max(0, i + k))] * w[k + r];
    tmp[j * N + i] = s;
  }
  for (let j = 0; j < N; j++) for (let i = 0; i < N; i++) {
    let s = 0;
    for (let k = -r; k <= r; k++) s += tmp[Math.min(N - 1, Math.max(0, j + k)) * N + i] * w[k + r];
    out[j * N + i] = s;
  }
  return out;
}
const smoothed = new WeakMap();
function smoothOutline(poly, win) {
  const key = `${win}`, have = smoothed.get(poly);
  if (have?.[key]) return have[key];
  const pts = [];
  for (let k = 0; k < poly.length; k++) {
    const [ax, az] = poly[k], [bx, bz] = poly[(k + 1) % poly.length];
    const n = Math.max(1, Math.ceil(Math.hypot(bx - ax, bz - az) / 0.5));
    for (let t = 0; t < n; t++) pts.push([ax + ((bx - ax) * t) / n, az + ((bz - az) * t) / n]);
  }
  const n = pts.length, r = Math.max(1, Math.round(win / 0.5 / 2));
  let out = poly;
  if (n >= 4 * r + 4) {
    let cur = pts;
    for (let pass = 0; pass < 2; pass++) {
      const nxt = new Array(n);
      let sx = 0, sz = 0;
      for (let k = -r; k <= r; k++) { const p = cur[(k + n) % n]; sx += p[0]; sz += p[1]; }
      for (let i = 0; i < n; i++) {
        nxt[i] = [sx / (2 * r + 1), sz / (2 * r + 1)];
        const a = cur[(i - r + n) % n], b = cur[(i + r + 1) % n];
        sx += b[0] - a[0]; sz += b[1] - a[1];
      }
      cur = nxt;
    }
    out = cur.filter((_, i) => i % 2 === 0);
  }
  smoothed.set(poly, { ...have, [key]: out });
  return out;
}

// The inverse of the standard normal distribution (Acklam's approximation, to about 1e-9)
function probit(p) {
  const a = [-39.69683028665376, 220.9460984245205, -275.9285104469687, 138.357751867269, -30.66479806614716, 2.506628277459239];
  const b = [-54.47609879822406, 161.5858368580409, -155.6989798598866, 66.80131188771972, -13.28068155211839];
  const c = [-0.007784894002430293, -0.3223964580411365, -2.400758277161838, -2.549732539343734, 4.374664141464968, 2.938163982698783];
  const d = [0.007784695709041462, 0.3224671290700398, 2.445134137142996, 3.754408661907416];
  const lo = 0.02425;
  if (p < lo) { const q = Math.sqrt(-2 * Math.log(p)); return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
  if (p > 1 - lo) { const q = Math.sqrt(-2 * Math.log(1 - p)); return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
  const q = p - 0.5, r = q * q;
  return ((((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q) / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1);
}

// ---- PNG writing (greyscale, 8 or 16 bits), deflated by the browser
async function png16(v, w, h) {
  const row = 1 + w * 2, raw = new Uint8Array(row * h);
  for (let j = 0; j < h; j++) {
    raw[j * row] = 0;
    for (let i = 0; i < w; i++) { const x = v[j * w + i], o = j * row + 1 + i * 2; raw[o] = x >> 8; raw[o + 1] = x & 255; }
  }
  return pngFile(w, h, 16, raw);
}
async function png8(v, w, h) {
  const row = 1 + w, raw = new Uint8Array(row * h);
  for (let j = 0; j < h; j++) { raw[j * row] = 0; raw.set(v.subarray(j * w, (j + 1) * w), j * row + 1); }
  return pngFile(w, h, 8, raw);
}
async function pngRGB(v, w, h) {
  const row = 1 + w * 3, raw = new Uint8Array(row * h);
  for (let j = 0; j < h; j++) { raw[j * row] = 0; raw.set(v.subarray(j * w * 3, (j + 1) * w * 3), j * row + 1); }
  return pngFile(w, h, 8, raw, 2);
}
async function pngFile(w, h, depth, raw, colour = 0) {
  const idat = new Uint8Array(await new Response(new Blob([raw]).stream().pipeThrough(new CompressionStream('deflate'))).arrayBuffer());
  const ihdr = new Uint8Array(13), dv = new DataView(ihdr.buffer);
  dv.setUint32(0, w); dv.setUint32(4, h); ihdr[8] = depth; ihdr[9] = colour; // (0 greyscale, 2 RGB)
  return new Blob([new Uint8Array([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', idat), chunk('IEND', new Uint8Array(0))], { type: 'image/png' });
}
let CRC;
function crc32(bytes) {
  if (!CRC) { CRC = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; CRC[n] = c >>> 0; } }
  let c = 0xffffffff;
  for (let i = 0; i < bytes.length; i++) c = CRC[(c ^ bytes[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}
function chunk(type, data) {
  const out = new Uint8Array(12 + data.length), dv = new DataView(out.buffer);
  dv.setUint32(0, data.length);
  for (let i = 0; i < 4; i++) out[4 + i] = type.charCodeAt(i);
  out.set(data, 8);
  dv.setUint32(8 + data.length, crc32(out.subarray(4, 8 + data.length)));
  return out;
}

// Unreal lights the turf by the photo's light and shade (and keeps a little of its colour), so on
// fairways, tees and greens with the game's own colours anything in the photo showed through - parked
// carts on a tee as dark blotches, the pale straw of the rough along a fairway's edge as a washed-out
// strip. There the photo is made one even colour (each surface's own average), so the game's colours,
// mowing stripes and lighting are all that show. Surfaces set to the photo's own colours keep it as taken.
function evenMownPhoto(c, F, M, surface) {
  const game = (k) => surface?.[k] !== 'photo';
  const groups = [];
  if (game('fairway')) groups.push([F.fairway, F.tee]);
  if (game('green')) groups.push([F.green]);
  const P = c.width, g = c.getContext('2d');
  // (the photo small, to average from)
  const S = 512, sc = document.createElement('canvas');
  sc.width = sc.height = S;
  const sg = sc.getContext('2d', { willReadFrequently: true });
  sg.drawImage(c, 0, 0, S, S);
  const small = sg.getImageData(0, 0, S, S).data;
  for (const parts of groups) {
    // the mask (M x M, the layers' square = the photo's), as alpha: whole on the outline and fading out
    // just under a metre past it. (It ended a metre and a half inside, and the photo kept in that band
    // showed: the trees' shadows along hole 6's tees at Majestic Springs as a dark rim on the turf.)
    const mc = document.createElement('canvas');
    mc.width = mc.height = M;
    const mg = mc.getContext('2d');
    const id = mg.createImageData(M, M);
    let any = false;
    for (let q = 0; q < M * M; q++) {
      let v = 0;
      for (const f of parts) v = Math.max(v, f[q]);
      const a = Math.max(0, Math.min(1, (v - 0.35) / 0.15));
      if (a > 0) any = true;
      id.data[q * 4 + 3] = Math.round(a * 255);
    }
    if (!any) continue;
    mg.putImageData(id, 0, 0);
    // its average colour, from well inside it
    let r = 0, gr = 0, b = 0, n = 0;
    for (let j = 0; j < S; j++) for (let i = 0; i < S; i++) {
      const mi = Math.floor((i + 0.5) * M / S), mj = Math.floor((j + 0.5) * M / S);
      if (id.data[(mj * M + mi) * 4 + 3] < 250) continue;
      const o = (j * S + i) * 4;
      r += small[o]; gr += small[o + 1]; b += small[o + 2]; n++;
    }
    if (!n) continue;
    const t = document.createElement('canvas');
    t.width = t.height = P;
    const tg = t.getContext('2d');
    tg.fillStyle = `rgb(${Math.round(r / n)},${Math.round(gr / n)},${Math.round(b / n)})`;
    tg.fillRect(0, 0, P, P);
    tg.globalCompositeOperation = 'destination-in';
    tg.imageSmoothingEnabled = true;
    tg.drawImage(mc, 0, 0, P, P);
    g.drawImage(t, 0, 0);
  }
}
