// Lost courses: courses that are gone (farmland, houses now) rebuilt from an old aerial photo.
//
// The player gives an old photo and where it is, pins a few spots that haven't changed (a road
// corner, a ditch's bend, a house) on the photo and on today's map, and clicks each hole's line
// (tee, any bends, green) on the photo laid over the map. That's a "project", kept in
// <data>/lost/<id>/ (project.json, photo.jpg). The builder treats it as a course source of its own,
// osmType 'lost' and osmId the project's id (lib/builder.js loadLost):
//   holes      the clicked lines, like OpenStreetMap's golf=hole
//   shapes     greens, tees, fairways and bunkers traced from the OLD photo (lib/phototrace.js)
//   today      only water (ponds, ditches) and the land beyond the course are taken from today's
//              map; inside the course outline today's tree heights and the buildings in play go
//   photo      the old photo becomes the course's aerial photo inside the outline, blended into
//              today's photo round it (provider 'lost' in the imagery manifest), so the trees seen
//              in it, the minimap and the ground's colours are the old course's
//
// The photo is aligned by its pins: an affine fit from photo pixels to metres (3 or more pins), or
// a turn, scale and shift (2 pins). Pins and holes are kept as lat/lon and photo pixels, so a
// project can be built again after its pins change.

import fs from 'node:fs';
import path from 'node:path';
import jpeg from 'jpeg-js';
import { ROOT, localFrame } from './realdata.js';

export const LOST_DIR = path.join(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'), 'lost');
export const LOST_PROVIDER = 'lost';

const idOk = (id) => /^[a-z0-9][a-z0-9-]{0,63}$/.test(id || '');
const projectFile = (id) => path.join(LOST_DIR, id, 'project.json');
export const photoFile = (id) => path.join(LOST_DIR, id, 'photo.jpg');

// ------------------------------------------------------------------ projects

export function listProjects() {
  let names = [];
  try { names = fs.readdirSync(LOST_DIR); } catch { return []; }
  return names.filter(idOk).map((id) => readProject(id)).filter(Boolean)
    .map((p) => ({ id: p.id, name: p.name, location: p.location, year: p.year, holes: p.holes.length, pins: p.pins.length, courseId: p.courseId || null, updated: p.updated }))
    .sort((a, b) => String(b.updated).localeCompare(String(a.updated)));
}

export function readProject(id) {
  if (!idOk(id)) return null;
  try { return JSON.parse(fs.readFileSync(projectFile(id), 'utf8')); } catch { return null; }
}

const slugOf = (s) => String(s || '').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, '').slice(0, 40) || 'lost-course';

// A new project from a name, a position and the photo (a JPEG, as the page sends it)
export function createProject({ name, location = '', year = '', lat, lon, photo }) {
  if (!Number.isFinite(+lat) || !Number.isFinite(+lon) || Math.abs(+lat) > 85 || Math.abs(+lon) > 180) throw new Error('Give the course\'s position (latitude and longitude)');
  const buf = Buffer.isBuffer(photo) ? photo : Buffer.from(String(photo || '').replace(/^data:image\/\w+;base64,/, ''), 'base64');
  if (buf.length < 1000 || buf[0] !== 0xff || buf[1] !== 0xd8) throw new Error('The photo must be a JPEG image');
  const img = jpeg.decode(buf, { useTArray: true, maxMemoryUsageInMB: 1024 });
  let id = slugOf(name);
  for (let n = 2; fs.existsSync(path.join(LOST_DIR, id)); n++) id = `${slugOf(name).slice(0, 36)}-${n}`;
  fs.mkdirSync(path.join(LOST_DIR, id), { recursive: true });
  fs.writeFileSync(photoFile(id), buf);
  const p = {
    id, name: String(name || 'Lost course').slice(0, 80), location: String(location).slice(0, 120), year: String(year).slice(0, 20),
    lat: +lat, lon: +lon, photo: { w: img.width, h: img.height },
    pins: [], holes: [], created: new Date().toISOString(), updated: new Date().toISOString(),
  };
  fs.writeFileSync(projectFile(id), JSON.stringify(p, null, 1));
  return p;
}

// The page's changes: name, pins, holes (each checked)
export function saveProject(id, b) {
  const p = readProject(id);
  if (!p) throw new Error('No such lost course');
  const fin = (v, lim) => Number.isFinite(+v) && Math.abs(+v) <= lim;
  const ll = (q) => Array.isArray(q) && fin(q[0], 85) && fin(q[1], 180);
  const px = (q) => Array.isArray(q) && fin(q[0], 1e5) && fin(q[1], 1e5);
  const r7 = (v) => Math.round(+v * 1e7) / 1e7, r2 = (v) => Math.round(+v * 100) / 100;
  if (typeof b.name === 'string' && b.name.trim()) p.name = b.name.trim().slice(0, 80);
  if (typeof b.location === 'string') p.location = b.location.slice(0, 120);
  if (typeof b.year === 'string') p.year = b.year.slice(0, 20);
  if (Array.isArray(b.pins)) p.pins = b.pins.filter((q) => px(q?.px) && ll(q?.ll)).slice(0, 40).map((q) => ({ px: q.px.map(r2), ll: q.ll.map(r7) }));
  if (Array.isArray(b.holes)) {
    p.holes = b.holes.filter((h) => Array.isArray(h?.pts) && h.pts.length >= 2 && h.pts.every(px)).slice(0, 36)
      .map((h) => ({ par: [3, 4, 5, 6].includes(+h.par) ? +h.par : null, pts: h.pts.slice(0, 12).map((q) => q.map(r2)) }));
  }
  if (Array.isArray(b.outline)) p.outline = b.outline.filter(px).length >= 3 ? b.outline.filter(px).slice(0, 400).map((q) => q.map(r2)) : undefined;
  if (typeof b.courseId === 'string') p.courseId = b.courseId;
  p.updated = new Date().toISOString();
  fs.writeFileSync(projectFile(id), JSON.stringify(p, null, 1));
  return p;
}

export function deleteProject(id) {
  if (!idOk(id) || !fs.existsSync(projectFile(id))) throw new Error('No such lost course');
  fs.rmSync(path.join(LOST_DIR, id), { recursive: true, force: true });
}

// ------------------------------------------------------------------ alignment

// Least squares: A (n x k), y (n) -> x (k). Normal equations, Gauss-Jordan (k is 3 or 4)
function lsq(A, y) {
  const k = A[0].length, M = Array.from({ length: k }, () => new Array(k + 1).fill(0));
  A.forEach((row, n) => { for (let i = 0; i < k; i++) { for (let j = 0; j < k; j++) M[i][j] += row[i] * row[j]; M[i][k] += row[i] * y[n]; } });
  for (let c = 0; c < k; c++) {
    let piv = c;
    for (let r = c + 1; r < k; r++) if (Math.abs(M[r][c]) > Math.abs(M[piv][c])) piv = r;
    if (Math.abs(M[piv][c]) < 1e-12) throw new Error('The pins are in a line: spread them out over the photo');
    [M[c], M[piv]] = [M[piv], M[c]];
    for (let r = 0; r < k; r++) if (r !== c) { const f = M[r][c] / M[c][c]; for (let j = c; j <= k; j++) M[r][j] -= f * M[c][j]; }
  }
  return M.map((row, i) => row[k] / row[i]);
}

// The photo's placement from its pins, in a local frame round the project's position:
// { frame, toXZ([u, v]) -> [x, z] metres, toPx([x, z]) -> [u, v], toLL([u, v]) -> [lat, lon],
//   mPerPx, rms (metres: how well the pins agree), worst (index of the pin furthest out) }
export function alignment(p) {
  const pins = p.pins || [];
  if (pins.length < 2) throw new Error('Pin at least 2 spots (3 or more is better) on the photo and on today\'s map');
  const frame = localFrame(p.lat, p.lon);
  const xz = pins.map((q) => frame.toEN(q.ll[0], q.ll[1]));
  let a; // x = a0 + a1 u + a2 v, z = a3 + a4 u + a5 v
  if (pins.length === 2) {
    // (a turn, scale and shift: x = c + s u - t v, z = d - t u - s v  with v down the photo)
    const A = [], y = [];
    pins.forEach((q, i) => { const [u, v] = q.px; A.push([1, 0, u, -v]); y.push(xz[i][0]); A.push([0, 1, -v, -u]); y.push(xz[i][1]); });
    const [c, d, s, t] = lsq(A, y);
    a = [c, s, -t, d, -t, -s];
  } else {
    const A = pins.map((q) => [1, q.px[0], q.px[1]]);
    const [a0, a1, a2] = lsq(A, xz.map((e) => e[0])), [a3, a4, a5] = lsq(A, xz.map((e) => e[1]));
    a = [a0, a1, a2, a3, a4, a5];
  }
  const det = a[1] * a[5] - a[2] * a[4];
  if (Math.abs(det) < 1e-9) throw new Error('The pins don\'t give the photo a shape: spread them out');
  const toXZ = ([u, v]) => [a[0] + a[1] * u + a[2] * v, a[3] + a[4] * u + a[5] * v];
  const toPx = ([x, z]) => { const dx = x - a[0], dz = z - a[3]; return [(a[5] * dx - a[2] * dz) / det, (-a[4] * dx + a[1] * dz) / det]; };
  const errs = pins.map((q, i) => { const g = toXZ(q.px); return Math.hypot(g[0] - xz[i][0], g[1] - xz[i][1]); });
  const rms = Math.sqrt(errs.reduce((s, e) => s + e * e, 0) / errs.length);
  return {
    frame, toXZ, toPx, toLL: (q) => frame.toLL(toXZ(q)), affine: a,
    mPerPx: Math.sqrt(Math.abs(det)), rms: Math.round(rms * 10) / 10, errors: errs.map((e) => Math.round(e * 10) / 10),
    worst: errs.indexOf(Math.max(...errs)),
  };
}

// ------------------------------------------------------------------ the old photo as pixels

const photos = new Map();
export function loadPhoto(id) {
  const f = photoFile(id), t = fs.statSync(f).mtimeMs, have = photos.get(id);
  if (have?.t === t) return have.img;
  const d = jpeg.decode(fs.readFileSync(f), { useTArray: true, formatAsRGBA: false, maxMemoryUsageInMB: 1024 });
  const img = { w: d.width, h: d.height, rgb: d.data };
  photos.clear();
  photos.set(id, { t, img });
  return img;
}
// Bilinear colour at photo pixel (u, v); null off the photo
function sample(img, u, v, out) {
  if (u < 0 || v < 0 || u > img.w - 1 || v > img.h - 1) return null;
  const i = Math.min(img.w - 2, Math.floor(u)), j = Math.min(img.h - 2, Math.floor(v)), fu = u - i, fv = v - j;
  for (let c = 0; c < 3; c++) {
    const p = (jj, ii) => img.rgb[(jj * img.w + ii) * 3 + c];
    out[c] = (p(j, i) * (1 - fu) + p(j, i + 1) * fu) * (1 - fv) + (p(j + 1, i) * (1 - fu) + p(j + 1, i + 1) * fu) * fv;
  }
  return out;
}

// For phototrace (fetchPhoto): the old photo over a lat/lon box, north up, as { w, h, rgb }.
// Beyond the photo: mid grey (nothing to trace there).
export function photoFetcher(p) {
  const al = alignment(p), img = loadPhoto(p.id), c = [0, 0, 0];
  return async (b, w, h) => {
    const rgb = new Uint8Array(w * h * 3);
    for (let j = 0; j < h; j++) {
      const lat = b.maxLat - ((j + 0.5) / h) * (b.maxLat - b.minLat);
      for (let i = 0; i < w; i++) {
        const lon = b.minLon + ((i + 0.5) / w) * (b.maxLon - b.minLon);
        const [u, v] = al.toPx(al.frame.toEN(lat, lon));
        const s = sample(img, u, v, c), k = (j * w + i) * 3;
        rgb[k] = s ? s[0] : 128; rgb[k + 1] = s ? s[1] : 128; rgb[k + 2] = s ? s[2] : 128;
      }
    }
    return { w, h, rgb };
  };
}

// ------------------------------------------------------------------ the course as the builder wants it

export const polyArea = (poly) => {
  let a = 0;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) a += poly[j][0] * poly[i][1] - poly[i][0] * poly[j][1];
  return Math.abs(a / 2);
};
export const inPoly = (poly, x, z) => {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
};
function hull(pts) {
  const p = [...pts].sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  if (p.length < 3) return p;
  const cross = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const lo = [], hi = [];
  for (const q of p) { while (lo.length >= 2 && cross(lo[lo.length - 2], lo[lo.length - 1], q) <= 0) lo.pop(); lo.push(q); }
  for (const q of [...p].reverse()) { while (hi.length >= 2 && cross(hi[hi.length - 2], hi[hi.length - 1], q) <= 0) hi.pop(); hi.push(q); }
  return [...lo.slice(0, -1), ...hi.slice(0, -1)];
}
// The holes' lines, each widened to a corridor (points round every bend and end), then the hull of
// them all: the course's outline when the player didn't draw one
function outlineFromHoles(lines, pad = 35) {
  const pts = [];
  for (const l of lines) for (const q of l) for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2; pts.push([q[0] + Math.cos(a) * pad, q[1] + Math.sin(a) * pad]); }
  return hull(pts);
}

// A distance from a point to a polyline
export const distToLine = (q, line) => {
  let best = Infinity;
  for (let i = 1; i < line.length; i++) {
    const [ax, az] = line[i - 1], [bx, bz] = line[i], dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz || 1;
    const t = Math.max(0, Math.min(1, ((q[0] - ax) * dx + (q[1] - az) * dz) / l2));
    best = Math.min(best, Math.hypot(q[0] - ax - t * dx, q[1] - az - t * dz));
  }
  return best;
};

// What loadOsm gives for an OpenStreetMap course, for a lost one (lib/builder.js). osm: today's
// map round it (fetchCourseFeatures), from which only the water is kept.
export function lostCourseData(p, osm, convertFeatures, log = () => {}) {
  const al = alignment(p);
  if (al.rms > 25) log(`The photo's pins disagree by about ${al.rms} m: check them if the shapes look off`);
  if (!p.holes.length) throw new Error('Click at least one hole on the photo first');
  const { frame } = al;
  const holeLines = p.holes.map((h, i) => ({ ref: String(i + 1), par: h.par || null, handicap: null, group: '', pts: h.pts.map(al.toXZ), name: '' }));
  const boundary = p.outline?.length >= 3 ? p.outline.map(al.toXZ) : outlineFromHoles(holeLines.map((h) => h.pts));
  const { features: today, waterLines } = convertFeatures(osm, frame);
  // (no golf shapes, woods or trees from today's map: they're traced from the old photo; ponds and
  // ditches are kept - they rarely move - and come in as hazards)
  const features = { green: [], fairway: [], bunker: [], tee: [], water: today.water, rough: [], woods: today.woods.filter((f) => !f.hole && !inPoly(boundary, ...centroid(f.pts))) };
  // Its box: the outline and a margin, in lat/lon
  const lls = boundary.map((q) => frame.toLL(q));
  const bounds = { minlat: Math.min(...lls.map((q) => q[0])), maxlat: Math.max(...lls.map((q) => q[0])), minlon: Math.min(...lls.map((q) => q[1])), maxlon: Math.max(...lls.map((q) => q[1])) };
  return {
    el: { type: 'lost', id: p.id, tags: { name: p.name }, bounds },
    bounds, frame, boundary, hasOwnBoundary: true, holeLines, pinPts: [], features, waterLines,
    trees: [], treeRows: [], picked: false, courseNames: [p.name], alignment: al,
  };
}
const centroid = (poly) => [poly.reduce((s, q) => s + q[0], 0) / poly.length, poly.reduce((s, q) => s + q[1], 0) / poly.length];

// ------------------------------------------------------------------ after the build: today's world switched off inside

// The course outline in course space, from the built course (its out of bounds line)
const oobOf = (courseData) => (courseData?.pOOB?.coords || []).map((c) => [c.x, c.z]);

// The trees: the old photo says where they stood, today's tree-height map how tall the ones still
// standing are.
//   1. tree crowns found in the old photo inside the course (treesFromPhoto, trusting the photo:
//      no height map to confirm them), kept off the greens, tees, bunkers and water
//   2. today's heights kept only under those crowns (a few metres round them, for the photo's fit):
//      a tree planted since the course closed goes
//   3. a crown with nothing standing there today (cut down for the fields) goes in as a tree of its
//      own (real.trees: [x, z, height, crown across]), as tall as the surviving trees round it
// The height map as downloaded is kept (canopy.orig.bin), so this can run again whenever it's
// downloaded or the course rebuilt; the crowns are kept in lost_trees.json.
const TREE_REACH = 3;      // m round a crown that today's heights are kept, and a survivor is looked for
const crownCache = (satDir) => path.join(satDir, 'lost_trees.json');

// The old photo over the course outline in the course's frame, 1 m a pixel, as treesFromPhoto wants
// it: { data (RGBA; transparent off the outline or the photo), w, h, res, minX, maxZ }
function oldPhotoRaster(p, al, toLL, outline, res = 1, { mask = true } = {}) {
  const img = loadPhoto(p.id), c = [0, 0, 0];
  const xs = outline.map((q) => q[0]), zs = outline.map((q) => q[1]);
  const minX = Math.floor(Math.min(...xs)) - 5, maxX = Math.ceil(Math.max(...xs)) + 5, minZ = Math.floor(Math.min(...zs)) - 5, maxZ = Math.ceil(Math.max(...zs)) + 5;
  const w = Math.ceil((maxX - minX) / res), h = Math.ceil((maxZ - minZ) / res), data = new Uint8ClampedArray(w * h * 4);
  for (let j = 0; j < h; j++) {
    const z = maxZ - (j + 0.5) * res;
    // (the outline's crossings of this row: inside between pairs)
    const xsIn = [];
    for (let a = 0, b = outline.length - 1; a < outline.length; b = a++) {
      const [xa, za] = outline[a], [xb, zb] = outline[b];
      if ((za > z) !== (zb > z)) xsIn.push(xa + ((z - za) / (zb - za)) * (xb - xa));
    }
    xsIn.sort((u, v) => u - v);
    for (let i = 0; i < w; i++) {
      const x = minX + (i + 0.5) * res;
      let inside = false;
      for (const q of xsIn) { if (q > x) break; inside = !inside; }
      if (!inside) continue;
      const [lat, lon] = toLL(x, z);
      const [u, v] = al.toPx(al.frame.toEN(lat, lon));
      if (!sample(img, u, v, c)) continue;
      const k = (j * w + i) * 4;
      data[k] = c[0]; data[k + 1] = c[1]; data[k + 2] = c[2]; data[k + 3] = 255;
    }
  }
  if (mask) for (const k of waterCells(data, w, h, res, 3)) data[k * 4 + 3] = 0;
  return { data, w, h, res, minX, maxZ };
}

// Ponds the old photo shows (often gone today, so not on the map): dark, smooth and not green, in
// patches of 150 m² or more. waterPatches: each patch's cells (indices into the w x h raster).
function waterPatches(data, w, h, res) {
  const N = w * h, L = new Float32Array(N);
  for (let k = 0; k < N; k++) L[k] = (data[k * 4] + data[k * 4 + 1] + data[k * 4 + 2]) / 3;
  const like = new Uint8Array(N);
  for (let j = 2; j < h - 2; j++) for (let i = 2; i < w - 2; i++) {
    const k = j * w + i;
    if (!data[k * 4 + 3] || L[k] > 75) continue;
    const r = data[k * 4], g = data[k * 4 + 1], b = data[k * 4 + 2];
    if (g > Math.max(r, b) + 10) continue;
    let m = 0, m2 = 0;
    for (let dj = -2; dj <= 2; dj++) for (let di = -2; di <= 2; di++) { const v = L[k + dj * w + di]; m += v; m2 += v * v; }
    m /= 25;
    if (Math.sqrt(Math.max(0, m2 / 25 - m * m)) < 7) like[k] = 1;
  }
  const seen = new Uint8Array(N), minCells = 150 / (res * res), out = [];
  for (let s0 = 0; s0 < N; s0++) {
    if (!like[s0] || seen[s0]) continue;
    const q = [s0];
    seen[s0] = 1;
    for (let n = 0; n < q.length; n++) {
      const k = q[n], i = k % w;
      for (const nb of [i > 0 ? k - 1 : -1, i < w - 1 ? k + 1 : -1, k - w, k + w]) if (nb >= 0 && nb < N && like[nb] && !seen[nb]) { seen[nb] = 1; q.push(nb); }
    }
    if (q.length < minCells) continue;
    // (the patch as a whole: water is dark and even - dark grass is lighter, a tree's shade is
    // patchy. Measured on an old photo: ponds 26-52 bright and 3-5.5 rough (the darkest under 3);
    // grass 55-75; shade 17-25 and 4.5-20 rough)
    let mean = 0, v2 = 0;
    for (const k of q) mean += L[k];
    mean /= q.length;
    for (const k of q) v2 += (L[k] - mean) ** 2;
    // (very dark: deep shade under a clump of trees is as dark as a pond, but never as even)
    const sd = Math.sqrt(v2 / q.length);
    if (mean < 53 && sd < (mean < 35 ? 3.5 : 7.5)) out.push(q);
  }
  return out;
}
// Every water cell and those within grow m of one (the trees keep off them: dark banks read as
// rings of trees)
function waterCells(data, w, h, res, grow) {
  const out = new Set(), R = Math.ceil(grow / res);
  for (const patch of waterPatches(data, w, h, res)) for (const k of patch) {
    const i = k % w, j = (k - i) / w;
    for (let dj = -R; dj <= R; dj++) for (let di = -R; di <= R; di++) {
      const ii = i + di, jj = j + dj;
      if (ii >= 0 && jj >= 0 && ii < w && jj < h && di * di + dj * dj <= R * R) out.add(jj * w + ii);
    }
  }
  return out;
}

// A patch's outline: the boundary of its cells traced round (square tracing on cell corners), then
// thinned (Douglas-Peucker, tol m). Holes in it are ignored.
function patchOutline(patch, w, res, minX, maxZ, tol = 1) {
  const cells = new Set(patch), has = (i, j) => i >= 0 && i < w && cells.has(j * w + i);
  // (start: the top-left cell's top-left corner, going east along its top edge)
  let start = patch[0];
  for (const k of patch) if (k < start) start = k;
  const i0 = start % w, j0 = (start - i0) / w;
  // corners (ci, cj); a step is along an edge with the patch on its right
  const pts = [];
  let ci = i0, cj = j0, dir = 0; // 0 east, 1 south, 2 west, 3 north (j grows south)
  const D = [[1, 0], [0, 1], [-1, 0], [0, -1]];
  // the cell on the right of moving dir from corner (ci, cj), and the one ahead-right
  const rightCell = (d, a, b) => [[a, b], [a - 1, b], [a - 1, b - 1], [a, b - 1]][d];
  for (let guard = 0; guard < patch.length * 8 + 16; guard++) {
    pts.push([ci, cj]);
    ci += D[dir][0]; cj += D[dir][1];
    if (ci === i0 && cj === j0) break;
    // turn: prefer right, then straight, then left
    for (const t of [1, 0, 3, 2]) {
      const nd = (dir + t) % 4, [ri, rj] = rightCell(nd, ci, cj), [li, lj] = rightCell((nd + 3) % 4, ci, cj);
      if (has(ri, rj) && !has(li, lj)) { dir = nd; break; }
    }
  }
  const xz = pts.map(([a, b]) => [minX + a * res, maxZ - b * res]);
  const simplify = (P) => {
    if (P.length < 3) return P;
    let best = 0, at = 0;
    const [a, b] = [P[0], P[P.length - 1]];
    for (let k = 1; k < P.length - 1; k++) { const d = distToLine(P[k], [a, b]); if (d > best) { best = d; at = k; } }
    return best > tol ? [...simplify(P.slice(0, at + 1)).slice(0, -1), ...simplify(P.slice(at))] : [a, b];
  };
  // (split at the far point so the closed ring simplifies well)
  let far = 0;
  for (let k = 1; k < xz.length; k++) if (Math.hypot(xz[k][0] - xz[0][0], xz[k][1] - xz[0][1]) > Math.hypot(xz[far][0] - xz[0][0], xz[far][1] - xz[0][1])) far = k;
  const ring = [...simplify(xz.slice(0, far + 1)).slice(0, -1), ...simplify([...xz.slice(far), xz[0]]).slice(0, -1)];
  return ring.map(([x, z]) => [Math.round(x * 100) / 100, Math.round(z * 100) / 100]);
}

// The old photo's ponds as water shapes for the builder (course space; toLL(x, z) -> [lat, lon]).
// Each one is checked against the ground (heightAt(x, z), today's terrain - lidar where there is
// some): a pond sits in a hollow or on the flat, never higher than its banks, so a dark smooth
// patch standing up out of the ground (a roof, a raised car park) isn't water. Not where today's
// map already has water. Returns [{ pts, conf }].
export function oldPhotoWater(p, toLL, outline, heightAt, mapped = [], log = () => {}) {
  if (outline.length < 3) return [];
  const al = alignment(p), R = oldPhotoRaster(p, al, toLL, outline, 1, { mask: false });
  const out = [];
  let raised = 0;
  for (const patch of waterPatches(R.data, R.w, R.h, R.res)) {
    const pts = patchOutline(patch, R.w, R.res, R.minX, R.maxZ);
    if (pts.length < 3 || polyArea(pts) < 150) continue;
    const c = centroid(pts);
    if (mapped.some((m) => inPoly(m, c[0], c[1]))) continue;
    // the ground under it, and round it (a band 4-12 m out)
    const inside = [], ring = [];
    for (const k of patch) { const i = k % R.w, j = (k - i) / R.w; if ((i + j) % 3 === 0) inside.push(heightAt(R.minX + (i + 0.5) * R.res, R.maxZ - (j + 0.5) * R.res)); }
    for (let n = 0; n < pts.length; n++) {
      const a = pts[n], b = pts[(n + 1) % pts.length], len = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
      for (let s = 0; s < len; s += 3) {
        const x = a[0] + ((b[0] - a[0]) * s) / len, z = a[1] + ((b[1] - a[1]) * s) / len;
        for (const d of [4, 8, 12]) for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
          const xx = x + dx * d, zz = z + dz * d;
          if (!inPoly(pts, xx, zz)) ring.push(heightAt(xx, zz));
        }
      }
    }
    const med = (l) => { const v = l.filter(Number.isFinite).sort((u, q) => u - q); return v.length ? v[Math.floor(v.length / 2)] : NaN; };
    const hIn = med(inside), hRing = med(ring);
    if (Number.isFinite(hIn) && Number.isFinite(hRing) && hIn > hRing + 0.3) { raised++; continue; }
    // (surer the lower it lies)
    const conf = Number.isFinite(hIn) && Number.isFinite(hRing) ? Math.max(0.3, Math.min(1, 0.6 + (hRing - hIn) / 2)) : 0.5;
    out.push({ pts, conf: Math.round(conf * 100) / 100 });
  }
  log(`Water from the old photo: ${out.length} pond${out.length === 1 ? '' : 's'}${raised ? ` (${raised} dark patch${raised === 1 ? '' : 'es'} standing above the ground left out)` : ''}`);
  return out;
}

// A crown smaller than this (radius, m) only stands if today's map has a tree there: small dark
// patches in an old photo are as often scrub, a ditch's bank or a shadow as a tree
const MIN_GONE_R = 3;

export async function placeLostTrees(p, al, geo, outline, satDir, realPath, log = () => {}) {
  if (outline.length < 3 || !fs.existsSync(realPath)) return null;
  const real = JSON.parse(fs.readFileSync(realPath, 'utf8'));
  // 1. the old photo's crowns (worked out once for these pins, this outline and these shapes)
  const key = JSON.stringify([2, p.pins, outline.length, Math.round(polyArea(outline)), fs.statSync(photoFile(p.id)).mtimeMs, ['green', 'tee', 'bunker', 'water'].map((k) => (real.features?.[k] || []).length)]);
  let crowns = null;
  try { const c = JSON.parse(fs.readFileSync(crownCache(satDir), 'utf8')); if (c.key === key) crowns = c.trees; } catch { /* none yet */ }
  if (!crowns) {
    const { treesFromPhoto } = await import('../public/js/treeplace.js');
    const keepOff = ['green', 'tee', 'bunker', 'water'].flatMap((k) => (real.features?.[k] || []).filter((f) => !f.hole && f.pts?.length >= 3))
      .map((f) => { const xs = f.pts.map((q) => q[0]), zs = f.pts.map((q) => q[1]); return { pts: f.pts, x0: Math.min(...xs) - 2, x1: Math.max(...xs) + 2, z0: Math.min(...zs) - 2, z1: Math.max(...zs) + 2 }; });
    const allowed = (x, z) => inPoly(outline, x, z) && !keepOff.some((f) => x > f.x0 && x < f.x1 && z > f.z0 && z < f.z1 && inPoly(f.pts, x, z));
    crowns = treesFromPhoto(oldPhotoRaster(p, al, (x, z) => [geo.lat[0] + geo.lat[1] * x + geo.lat[2] * z, geo.lon[0] + geo.lon[1] * x + geo.lon[2] * z], outline), { allowed }).map((t) => [Math.round(t.x * 10) / 10, Math.round(t.z * 10) / 10, Math.round(t.h * 10) / 10, Math.round(t.r * 10) / 10]);
    fs.mkdirSync(satDir, { recursive: true });
    fs.writeFileSync(crownCache(satDir), JSON.stringify({ key, trees: crowns }));
  }
  // 2. today's heights: only under the old crowns
  const meta = path.join(satDir, 'canopy.json'), bin = path.join(satDir, 'canopy.bin'), orig = path.join(satDir, 'canopy.orig.bin');
  let cm = null;
  try { cm = JSON.parse(fs.readFileSync(meta, 'utf8')); } catch { /* not downloaded yet */ }
  const haveHeights = !!(cm?.available && fs.existsSync(bin));
  let survived = 0;
  const gone = [];
  if (haveHeights) {
    if (!fs.existsSync(orig)) fs.copyFileSync(bin, orig);
    const src = new Uint8Array(fs.readFileSync(orig)), out = new Uint8Array(src.length), under = new Uint8Array(src.length);
    const cellOf = (x, z) => [Math.floor((x - cm.minX) / cm.res), Math.floor((cm.maxZ - z) / cm.res)];
    // (each crown: the cells round it kept, and the tallest there - a survivor if 3 m or more)
    const tallest = crowns.map(([x, z, , r]) => {
      const R = r + TREE_REACH, [ci, cj] = cellOf(x, z), n = Math.ceil(R / cm.res);
      let top = 0;
      for (let j = Math.max(0, cj - n); j <= Math.min(cm.h - 1, cj + n); j++) for (let i = Math.max(0, ci - n); i <= Math.min(cm.w - 1, ci + n); i++) {
        if (Math.hypot(i - ci, j - cj) * cm.res > R) continue;
        under[j * cm.w + i] = 1;
        top = Math.max(top, src[j * cm.w + i]);
      }
      return top;
    });
    for (let j = 0; j < cm.h; j++) {
      const z = cm.maxZ - (j + 0.5) * cm.res;
      for (let i = 0; i < cm.w; i++) {
        const k = j * cm.w + i;
        out[k] = src[k] && (under[k] || !inPoly(outline, cm.minX + (i + 0.5) * cm.res, z)) ? src[k] : 0;
      }
    }
    fs.writeFileSync(bin, out);
    fs.writeFileSync(meta, JSON.stringify({ ...cm, lostTrees: true }));
    // 3. the crowns with nothing standing now: as tall as the survivors near them (else the photo's guess)
    const standing = crowns.map((c, i) => [c, tallest[i]]).filter(([, t]) => t >= 3);
    survived = standing.length;
    for (const [c, top] of crowns.map((c2, i) => [c2, tallest[i]])) {
      if (top >= 3 || c[3] < MIN_GONE_R) continue;
      const near = standing.filter(([s]) => Math.hypot(s[0] - c[0], s[1] - c[1]) < 150).map(([, t]) => t).sort((a, b) => a - b);
      const h = near.length >= 3 ? near[Math.floor(near.length / 2)] : c[2];
      gone.push([c[0], c[1], Math.round(h * 10) / 10, Math.round(c[3] * 20) / 10]);
    }
  } else {
    // (no height map yet: every old crown planted as it is; sorted out when the heights come)
    for (const c of crowns) if (c[3] >= MIN_GONE_R) gone.push([c[0], c[1], c[2], Math.round(c[3] * 20) / 10]);
  }
  real.trees = gone;
  fs.writeFileSync(realPath, JSON.stringify(real));
  // (the trees the game found in the photo before: found again round these)
  fs.rmSync(path.join(satDir, 'phototrees.json'), { force: true });
  log(`Trees from the old photo: ${crowns.length}${haveHeights ? ` (${survived} still standing, at today's heights; ${gone.length} gone since, planted again)` : ''}.`);
  return { crowns: crowns.length, survived, gone: gone.length };
}

// Today's buildings in play go (a house on an old fairway); the rest stay (a clubhouse is often
// still standing, a house beside the course was there then too)
export function clearBuildings(satDir, holeLines, reach = 30) {
  const f = path.join(satDir, 'buildings.json');
  if (!fs.existsSync(f)) return 0;
  const list = JSON.parse(fs.readFileSync(f, 'utf8'));
  if (!Array.isArray(list)) return 0;
  const keep = list.filter((b) => !(Array.isArray(b?.pts) && b.pts.length && holeLines.some((l) => distToLine(centroid(b.pts), l) < reach)));
  if (keep.length !== list.length) fs.writeFileSync(f, JSON.stringify(keep));
  return list.length - keep.length;
}

// The old photo laid into the course's aerial photo inside the outline (feathered over FEATHER m
// into today's), as an imagery source of its own put in use. Its chunks match the source in use.
const FEATHER = 25;
export async function compositePhoto(p, satDir, geo, log = () => {}) {
  const mf = path.join(satDir, 'manifest.json');
  const man = JSON.parse(fs.readFileSync(mf, 'utf8'));
  // (the source it's laid into: the one in use, or, laid in before, the one it was laid into then)
  const base = man.provider === LOST_PROVIDER ? man.candidates?.[LOST_PROVIDER]?.base : man.provider;
  const src = man.candidates?.[base];
  if (!src?.chunks?.length) throw new Error('No aerial photo of today to lay the old one into');
  const al = alignment(p), img = loadPhoto(p.id), c = [0, 0, 0];
  // Course space from lat/lon (the inverse of the course's geo affine)
  const [a0, a1, a2] = geo.lat, [b0, b1, b2] = geo.lon, det = a1 * b2 - a2 * b1;
  const toCourse = (lat, lon) => { const dl = lat - a0, dn = lon - b0; return [(b2 * dl - a2 * dn) / det, (-b1 * dl + a1 * dn) / det]; };
  const outline = p.outline?.length >= 3 ? p.outline.map(al.toXZ) : outlineFromHoles(p.holes.map((h) => h.pts.map(al.toXZ)));
  // (the outline in the course's own frame: the project's frame and the course's can differ)
  const outC = outline.map((q) => toCourse(...al.frame.toLL(q)));
  // Distance in from the outline's edge, on a coarse grid (2 m) for the feathering
  const xs = outC.map((q) => q[0]), zs = outC.map((q) => q[1]);
  const gx0 = Math.min(...xs) - 4, gz0 = Math.min(...zs) - 4, G = 2;
  const gw = Math.ceil((Math.max(...xs) + 4 - gx0) / G), gh = Math.ceil((Math.max(...zs) + 4 - gz0) / G);
  const inside = new Float32Array(gw * gh);
  const edges = outC.map((q, i) => [q, outC[(i + 1) % outC.length]]);
  for (let j = 0; j < gh; j++) for (let i = 0; i < gw; i++) {
    const x = gx0 + i * G, z = gz0 + j * G;
    if (!inPoly(outC, x, z)) continue;
    let d = Infinity;
    for (const [a, b] of edges) d = Math.min(d, distToLine([x, z], [a, b]));
    inside[j * gw + i] = Math.min(1, d / FEATHER);
  }
  const weight = (x, z) => {
    const i = Math.round((x - gx0) / G), j = Math.round((z - gz0) / G);
    return i < 0 || j < 0 || i >= gw || j >= gh ? 0 : inside[j * gw + i];
  };
  const chunks = [];
  let n = 0;
  for (const ch of src.chunks) {
    n++;
    log(`Laying the old photo into the aerial photo ${n}/${src.chunks.length}…`);
    const d = jpeg.decode(fs.readFileSync(path.join(satDir, ch.file)), { useTArray: true, maxMemoryUsageInMB: 2048 });
    const { width: w, height: h, data } = d, e = ch.extent;
    let touched = false;
    for (let j = 0; j < h; j++) {
      const lat = e.maxLat - ((j + 0.5) / h) * (e.maxLat - e.minLat);
      for (let i = 0; i < w; i++) {
        const lon = e.minLon + ((i + 0.5) / w) * (e.maxLon - e.minLon);
        const [x, z] = toCourse(lat, lon), wt = weight(x, z);
        if (wt <= 0) continue;
        const [u, v] = al.toPx(al.frame.toEN(lat, lon));
        if (!sample(img, u, v, c)) continue;
        const k = (j * w + i) * 4;
        for (let q = 0; q < 3; q++) data[k + q] = Math.round(data[k + q] * (1 - wt) + c[q] * wt);
        touched = true;
      }
    }
    const file = ch.file.replace(/^course_\w+?_/, `course_${LOST_PROVIDER}_`);
    if (touched) fs.writeFileSync(path.join(satDir, file), jpeg.encode({ width: w, height: h, data }, 92).data);
    else fs.copyFileSync(path.join(satDir, ch.file), path.join(satDir, file));
    chunks.push({ ...ch, file });
  }
  // (what was worked out from the photo before: found again from this one)
  for (const f of fs.readdirSync(satDir)) if (/^photo_clean_\w+\.jpg$/.test(f) || f === 'phototrees.json' || f === 'heather.json') fs.rmSync(path.join(satDir, f), { force: true });
  const name = `Old photo${p.year ? ` (${p.year})` : ''}`;
  const attribution = `Imagery: an old photo of ${p.name} supplied by the player, laid into ${src.name || base}`;
  man.candidates[LOST_PROVIDER] = { provider: LOST_PROVIDER, name, attribution, base, chunks, surround: src.surround || man.surround || null, scores: null };
  Object.assign(man, { provider: LOST_PROVIDER, pick: 'user', attribution, source: name, chunks, picked: new Date().toISOString() });
  fs.writeFileSync(mf, JSON.stringify(man));
  return man;
}

// Everything after a lost course's build: the old photo in, today's trees and buildings in play out
export async function finishLost(p, dataFile, satDir, geo, readCourseData, log = () => {}) {
  try { await compositePhoto(p, satDir, geo, log); log('The old photo is the course\'s aerial photo now.'); }
  catch (err) { log(`Old photo not laid in (${err.message})`); }
  await tidyLost(p, readCourseData(dataFile), satDir, geo, dataFile.replace(/\.course\.json$/i, '.real.json'), log);
}

// Today's tree heights and buildings in play taken out (each time they're downloaded: they can come
// later, as the course first loads). Both are kept as done, so this is cheap to call again.
export async function tidyLost(p, courseData, satDir, geo, realPath, log = () => {}) {
  const outline = oobOf(courseData);
  // (the holes' lines in the course's own frame)
  const al = alignment(p), [a0, a1, a2] = geo.lat, [b0, b1, b2] = geo.lon, det = a1 * b2 - a2 * b1;
  const toCourse = ([lat, lon]) => { const dl = lat - a0, dn = lon - b0; return [(b2 * dl - a2 * dn) / det, (-b1 * dl + a1 * dn) / det]; };
  const holeLines = p.holes.map((h) => h.pts.map((q) => toCourse(al.toLL(q))));
  await placeLostTrees(p, al, geo, outline, satDir, realPath, log);
  const b = clearBuildings(satDir, holeLines);
  if (b) log(`${b} of today's building${b === 1 ? '' : 's'} in play taken out.`);
}
