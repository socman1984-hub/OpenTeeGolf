// Building footprints around a course, in course coordinates, cached per course (buildings.json,
// with buildings.src.json saying where they came from). Each: { h (m, to the top), pts, kind (the
// building tag), levels, roof (shape), roofColour, wallColour, material, name, src } - whatever
// the map says, for drawing it as a real house, shed or clubhouse.
//
// Two sources, merged:
//   - OpenStreetMap (src 'osm'): its outlines and tags win wherever it has the building.
//   - Overture Maps (src 'overture', lib/overture.js): Microsoft's, Google's and Esri's traced
//     outlines fill in the buildings OpenStreetMap hasn't got (in many places most of the houses
//     round a course), with their heights where known. One of them on an OpenStreetMap building
//     (either's centre inside the other) is the same building: it only lends its height when the
//     map gives none.
// (Older caches - no buildings.src.json - are refreshed once when online.)
import fs from 'node:fs';
import path from 'node:path';
import { overpass, osmApiMap, boxOf } from './realdata.js';
import { fetchOvertureBuildings } from './overture.js';

const LEVEL_M = 3;
const DEFAULT_HEIGHT = { house: 7, detached: 7, residential: 9, apartments: 12, garage: 3.5, garages: 3.5, shed: 3, roof: 4, commercial: 8, retail: 6, industrial: 9, school: 9, church: 12, yes: 6.5 };
const RETRY_OVERTURE_DAYS = 7;   // (when Overture couldn't be read: tried again after this long)

const r1 = (v) => Math.round(v * 10) / 10;
const heightFor = (h, levels, kind) => r1(h || (levels ? levels * LEVEL_M + 1 : 0) || DEFAULT_HEIGHT[kind] || DEFAULT_HEIGHT.yes);

function pointInPoly(pts, x, z) {
  let inside = false;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [xi, zi] = pts[i], [xj, zj] = pts[j];
    if ((zi > z) !== (zj > z) && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
}
function shape(pts) {
  let a = 0, cx = 0, cz = 0, x0 = Infinity, z0 = Infinity, x1 = -Infinity, z1 = -Infinity;
  for (let i = 0, n = pts.length; i < n; i++) {
    const [xa, za] = pts[i], [xb, zb] = pts[(i + 1) % n], c = xa * zb - xb * za;
    a += c; cx += (xa + xb) * c; cz += (za + zb) * c;
    x0 = Math.min(x0, xa); z0 = Math.min(z0, za); x1 = Math.max(x1, xa); z1 = Math.max(z1, za);
  }
  const box = [x0, z0, x1, z1];
  if (Math.abs(a) < 1e-9) return { area: 0, cx: (x0 + x1) / 2, cz: (z0 + z1) / 2, box };
  return { area: Math.abs(a) / 2, cx: cx / (3 * a), cz: cz / (3 * a), box };
}

// OpenStreetMap's buildings in the box (lat/lon string "s,w,n,e"); null when it can't be reached
async function osmBuildings(box, toCourse, log) {
  let osm;
  try {
    osm = await overpass(`[out:json][timeout:90];way["building"](${box});out geom;`, log, 3,
      { box: boxOf(box), match: (e) => e.type === 'way' && e.tags.building != null });
  } catch {
    try {
      const [s, w, n, e] = box.split(',').map(Number);
      osm = await osmApiMap({ minlat: s, minlon: w, maxlat: n, maxlon: e });
    } catch (err) {
      log(`OpenStreetMap buildings skipped (${err.message})`);
      return null;
    }
  }
  const out = [];
  for (const e of osm.elements) {
    if (!e.tags?.building || !e.geometry || e.geometry.length < 4) continue;
    const t = e.tags || {};
    const levels = parseFloat(t['building:levels']);
    const tagged = parseFloat(t.height) || (levels > 0 ? levels * LEVEL_M + 1 : 0);
    const b = { h: heightFor(tagged, 0, t.building), pts: e.geometry.map((p) => toCourse(p.lat, p.lon).map(r1)), kind: t.building, src: 'osm' };
    if (levels > 0) b.levels = levels;
    if (t['roof:shape']) b.roof = t['roof:shape'];
    if (t['roof:colour']) b.roofColour = t['roof:colour'];
    if (t['building:colour']) b.wallColour = t['building:colour'];
    if (t['building:material']) b.material = t['building:material'];
    if (t.name) b.name = t.name;
    if (t.amenity || t.leisure || t.club) b.use = t.amenity || t.leisure || (t.club && 'club');
    if (!tagged) Object.defineProperty(b, 'guessedHeight', { value: true });   // (not saved)
    out.push(b);
  }
  return out;
}

// Overture's buildings in the box ([w, s, e, n]); null when it can't be reached
async function overtureBuildings(wsen, toCourse, log) {
  try {
    const { release, buildings } = await fetchOvertureBuildings(wsen, log);
    const out = [];
    for (const o of buildings) {
      for (const ring of o.rings) {
        const b = { h: heightFor(o.height, o.floors, o.kind), pts: ring.map(([lon, lat]) => toCourse(lat, lon).map(r1)), kind: o.kind, src: 'overture', from: o.from };
        if (o.floors) b.levels = o.floors;
        if (o.roof) b.roof = o.roof;
        if (o.roofColour) b.roofColour = o.roofColour;
        if (o.wallColour) b.wallColour = o.wallColour;
        if (o.material) b.material = o.material;
        if (o.name) b.name = o.name;
        if (o.height || o.floors) Object.defineProperty(b, 'knownHeight', { value: true });   // (not saved)
        out.push(b);
      }
    }
    return { release, buildings: out };
  } catch (err) {
    log(`Overture buildings skipped (${err.message})`);
    return null;
  }
}

// OpenStreetMap's buildings, then Overture's where OpenStreetMap has none
export function mergeBuildings(osm, overture) {
  const out = osm.slice();
  const info = osm.map((b) => shape(b.pts));
  // (OpenStreetMap's in 50 m buckets, for finding the ones near each of Overture's)
  const CELL = 50, grid = new Map();
  info.forEach((s, i) => {
    for (let gx = Math.floor(s.box[0] / CELL); gx <= Math.floor(s.box[2] / CELL); gx++)
      for (let gz = Math.floor(s.box[1] / CELL); gz <= Math.floor(s.box[3] / CELL); gz++) {
        const k = `${gx},${gz}`;
        if (!grid.has(k)) grid.set(k, []);
        grid.get(k).push(i);
      }
  });
  let added = 0, heights = 0;
  for (const o of overture) {
    const s = shape(o.pts);
    if (s.area < 4) continue;
    const near = new Set();
    for (let gx = Math.floor(s.box[0] / CELL); gx <= Math.floor(s.box[2] / CELL); gx++)
      for (let gz = Math.floor(s.box[1] / CELL); gz <= Math.floor(s.box[3] / CELL); gz++) for (const i of grid.get(`${gx},${gz}`) || []) near.add(i);
    let same = -1;
    for (const i of near) {
      if (pointInPoly(osm[i].pts, s.cx, s.cz) || pointInPoly(o.pts, info[i].cx, info[i].cz)) { same = i; break; }
    }
    if (same < 0) { out.push(o); added++; continue; }
    // The same building: its height, when the map guessed and the outlines are about the same size
    const m = osm[same], ratio = s.area / (info[same].area || 1);
    if (m.guessedHeight && o.knownHeight && ratio > 0.5 && ratio < 2) { m.h = o.h; m.hFrom = 'overture'; heights++; }
  }
  return { buildings: out, added, heights };
}

const pending = new Map();
export function ensureBuildings(satDir, geo, grid, log = () => {}) {
  const file = path.join(satDir, 'buildings.json'), srcFile = path.join(satDir, 'buildings.src.json');
  let old = null;
  if (fs.existsSync(file)) {
    const cached = JSON.parse(fs.readFileSync(file, 'utf8'));
    let src = null;
    try { src = JSON.parse(fs.readFileSync(srcFile, 'utf8')); } catch {}
    const stale = !src || (!src.overture && Date.now() - (src.at || 0) > RETRY_OVERTURE_DAYS * 864e5);
    if (!stale) return Promise.resolve(cached);
    old = cached;
  }
  if (pending.has(file)) return pending.get(file);
  const job = (async () => {
    // Course <-> lat/lon (affine both ways)
    const [a0, a1, a2] = geo.lat, [b0, b1, b2] = geo.lon;
    const det = a1 * b2 - a2 * b1;
    const toCourse = (lat, lon) => {
      const dl = lat - a0, dn = lon - b0;
      return [(b2 * dl - a2 * dn) / det, (a1 * dn - b1 * dl) / det];
    };
    const maxX = grid.minX + (grid.nx - 1) * grid.cell, maxZ = grid.minZ + (grid.nz - 1) * grid.cell;
    const c = [[grid.minX, grid.minZ], [maxX, grid.minZ], [grid.minX, maxZ], [maxX, maxZ]]
      .map(([x, z]) => [a0 + a1 * x + a2 * z, b0 + b1 * x + b2 * z]);
    const s = Math.min(...c.map((p) => p[0])), w = Math.min(...c.map((p) => p[1])), n = Math.max(...c.map((p) => p[0])), e = Math.max(...c.map((p) => p[1]));
    log('Downloading building outlines…');
    const [osm, ov] = await Promise.all([osmBuildings(`${s},${w},${n},${e}`, toCourse, log), overtureBuildings([w, s, e, n], toCourse, log)]);
    if (!osm && !ov) return old || [];   // (not cached: tried again next time)
    const { buildings, added, heights } = mergeBuildings(osm || [], ov?.buildings || []);
    // Cached only with OpenStreetMap's (without it, tried again next time; Overture alone meanwhile)
    if (osm) {
      fs.mkdirSync(satDir, { recursive: true });
      fs.writeFileSync(file, JSON.stringify(buildings));
      fs.writeFileSync(srcFile, JSON.stringify({ at: Date.now(), osm: osm.length, overture: ov ? ov.release : null, overtureAdded: added, overtureHeights: heights }));
    }
    log(`${buildings.length} buildings ready${ov ? ` (${added} from Overture Maps)` : ''}.`);
    return buildings;
  })().finally(() => pending.delete(file));
  pending.set(file, job);
  return job;
}
