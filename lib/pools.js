// Swimming pools round a course, in course coordinates, cached per course next to its imagery
// (pools.json): [{ pts: [[x, z]...] (not closed), src: 'osm' | 'photo', area (m²), conf (0-1) }].
// The game draws each as a tiled basin with water in it, a paved deck round it.
//
// Two sources:
//   - OpenStreetMap: leisure=swimming_pool (not indoor or covered ones). Exact, but few are mapped
//     (4 at Beckett Ridge, round about 900 houses).
//   - The course's aerial photo (the chunks in use, already on disk): pool water is a bright
//     turquoise nothing else round houses is. Patches of it are kept when they're
//       pool-sized       12 to 200 m² (a community pool the map nearly always has)
//       pool-shaped      filling most of the rectangle round them (a rectangle, an L, a kidney),
//                        no longer than 3.5 times their width
//       where pools are  within 60 m of a building but not on one (blue roofs, solar panels), not
//                        on a sports pitch (blue tennis courts), not in the course's own water, and
//                        not in a cluster of three or more (a court's boxes between its white lines)
//     A rectangular patch is drawn as its rectangle; any other as its outline, smoothed.
// The map's pools win: a photo patch on one is the same pool.
import fs from 'node:fs';
import path from 'node:path';
import jpeg from 'jpeg-js';
import { overpass, rings, closeRings, boxOf } from './realdata.js';
import { ensureBuildings } from './buildings.js';

const VERSION = 1;
const MIN_AREA = 12, MAX_AREA = 200;   // m²
const MIN_FILL = 0.55, MAX_ASPECT = 3.5;
const NEAR_BUILDING = 60;              // m
const CLUSTER_R = 18, CLUSTER_N = 3;   // (three or more within this of each other: a court)
const RECT_FILL = 0.82;                // (filling its rectangle this well: drawn as the rectangle)

// ------------------------------------------------------------------ geometry

export function pointInPoly(pts, x, z) {
  let inside = false;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [xi, zi] = pts[i], [xj, zj] = pts[j];
    if ((zi > z) !== (zj > z) && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
}
export function polyArea(pts) {
  let a = 0;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) a += pts[j][0] * pts[i][1] - pts[i][0] * pts[j][1];
  return Math.abs(a / 2);
}
const centroid = (pts) => {
  let a = 0, cx = 0, cz = 0;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const c = pts[j][0] * pts[i][1] - pts[i][0] * pts[j][1];
    a += c; cx += (pts[j][0] + pts[i][0]) * c; cz += (pts[j][1] + pts[i][1]) * c;
  }
  if (Math.abs(a) < 1e-9) return [pts.reduce((s, p) => s + p[0], 0) / pts.length, pts.reduce((s, p) => s + p[1], 0) / pts.length];
  return [cx / (3 * a), cz / (3 * a)];
};
function convexHull(points) {
  const p = points.slice().sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const cross = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const lo = [], hi = [];
  for (const q of p) { while (lo.length >= 2 && cross(lo[lo.length - 2], lo[lo.length - 1], q) <= 0) lo.pop(); lo.push(q); }
  for (let i = p.length - 1; i >= 0; i--) { const q = p[i]; while (hi.length >= 2 && cross(hi[hi.length - 2], hi[hi.length - 1], q) <= 0) hi.pop(); hi.push(q); }
  lo.pop(); hi.pop();
  return lo.concat(hi);
}
// The smallest rectangle round a convex hull: { corners, w, l, area }
function minRect(hull) {
  let best = null;
  for (let i = 0; i < hull.length; i++) {
    const a = hull[i], b = hull[(i + 1) % hull.length];
    const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
    if (len < 1e-6) continue;
    const ux = (b[0] - a[0]) / len, uz = (b[1] - a[1]) / len;
    let u0 = Infinity, u1 = -Infinity, v0 = Infinity, v1 = -Infinity;
    for (const q of hull) {
      const u = q[0] * ux + q[1] * uz, v = -q[0] * uz + q[1] * ux;
      u0 = Math.min(u0, u); u1 = Math.max(u1, u); v0 = Math.min(v0, v); v1 = Math.max(v1, v);
    }
    const area = (u1 - u0) * (v1 - v0);
    if (!best || area < best.area) {
      const at = (u, v) => [u * ux - v * uz, u * uz + v * ux];
      best = { area, w: Math.min(u1 - u0, v1 - v0), l: Math.max(u1 - u0, v1 - v0), corners: [at(u0, v0), at(u1, v0), at(u1, v1), at(u0, v1)] };
    }
  }
  return best;
}
// Chaikin smoothing of a closed ring, n passes
function smooth(pts, n = 2) {
  let p = pts;
  for (let k = 0; k < n; k++) {
    const out = [];
    for (let i = 0; i < p.length; i++) {
      const a = p[i], b = p[(i + 1) % p.length];
      out.push([0.75 * a[0] + 0.25 * b[0], 0.75 * a[1] + 0.25 * b[1]], [0.25 * a[0] + 0.75 * b[0], 0.25 * a[1] + 0.75 * b[1]]);
    }
    p = out;
  }
  return p;
}
const r2 = (v) => Math.round(v * 100) / 100;

// Polygons in 25 m buckets, for "is this point in any of them"
function polyIndex(polys) {
  const CELL = 25, grid = new Map();
  polys.forEach((pts, i) => {
    let x0 = Infinity, z0 = Infinity, x1 = -Infinity, z1 = -Infinity;
    for (const [x, z] of pts) { x0 = Math.min(x0, x); z0 = Math.min(z0, z); x1 = Math.max(x1, x); z1 = Math.max(z1, z); }
    for (let gx = Math.floor(x0 / CELL); gx <= Math.floor(x1 / CELL); gx++)
      for (let gz = Math.floor(z0 / CELL); gz <= Math.floor(z1 / CELL); gz++) {
        const k = `${gx},${gz}`;
        if (!grid.has(k)) grid.set(k, []);
        grid.get(k).push(i);
      }
  });
  const near = (x, z, r) => {
    const out = new Set();
    for (let gx = Math.floor((x - r) / CELL); gx <= Math.floor((x + r) / CELL); gx++)
      for (let gz = Math.floor((z - r) / CELL); gz <= Math.floor((z + r) / CELL); gz++) for (const i of grid.get(`${gx},${gz}`) || []) out.add(i);
    return out;
  };
  return {
    inside: (x, z) => { for (const i of near(x, z, 0)) if (pointInPoly(polys[i], x, z)) return true; return false; },
    // (distance to the nearest polygon's nearest corner or edge, up to r; Infinity beyond)
    distance: (x, z, r) => {
      let best = Infinity;
      for (const i of near(x, z, r)) {
        const p = polys[i];
        if (pointInPoly(p, x, z)) return 0;
        for (let k = 0, j = p.length - 1; k < p.length; j = k++) {
          const [ax, az] = p[j], [bx, bz] = p[k], dx = bx - ax, dz = bz - az, L = dx * dx + dz * dz;
          const t = L ? Math.max(0, Math.min(1, ((x - ax) * dx + (z - az) * dz) / L)) : 0;
          best = Math.min(best, Math.hypot(x - ax - t * dx, z - az - t * dz));
        }
      }
      return best;
    },
  };
}

// ------------------------------------------------------------------ the photo

// Pool water: bright, clearly blue and green over red (turquoise); not navy (solar panels, dark
// roofs), not grey-blue (shadowed concrete), not white with a blue cast (pale roofs, tents)
const isPoolColour = (r, g, b) => b > 95 && b - r > 22 && b - r > 0.22 * b && g - r > 8 && b >= g - 15 && r + g + b > 260;

// Each chunk of the photo in use: [{ pts (course space), area, fill, aspect, rect }]
export function photoPatches(satDir, manifest, toCourse) {
  const out = [];
  for (const ch of manifest.chunks || []) {
    const file = path.join(satDir, ch.file);
    if (!fs.existsSync(file)) continue;
    let img;
    try { img = jpeg.decode(fs.readFileSync(file), { useTArray: true, formatAsRGBA: false, maxMemoryUsageInMB: 1024 }); } catch { continue; }
    const { width: W, height: H, data } = img;
    const e = ch.extent;
    const lonAt = (px) => e.minLon + ((px + 0.5) / W) * (e.maxLon - e.minLon);
    const latAt = (py) => e.maxLat - ((py + 0.5) / H) * (e.maxLat - e.minLat);
    const at = (px, py) => toCourse(latAt(py), lonAt(px));
    // (a pixel's size in course metres, from the frame)
    const o = at(0, 0), dx = at(1, 0), dy = at(0, 1);
    const pxArea = Math.abs((dx[0] - o[0]) * (dy[1] - o[1]) - (dx[1] - o[1]) * (dy[0] - o[0]));
    const minPx = MIN_AREA / pxArea, maxPx = MAX_AREA / pxArea;
    const mask = new Uint8Array(W * H);
    for (let i = 0, n = W * H; i < n; i++) if (isPoolColour(data[i * 3], data[i * 3 + 1], data[i * 3 + 2])) mask[i] = 1;
    const stack = new Int32Array(W * H);
    for (let start = 0; start < W * H; start++) {
      if (mask[start] !== 1) continue;
      // (flood fill; 2 = seen)
      let top = 0, count = 0, x0 = W, x1 = 0, y0 = H, y1 = 0;
      const edge = [];
      stack[top++] = start; mask[start] = 2;
      while (top) {
        const i = stack[--top], x = i % W, y = (i - x) / W;
        count++;
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
        let border = false;
        for (const [nx, ny] of [[x + 1, y], [x - 1, y], [x, y + 1], [x, y - 1]]) {
          if (nx < 0 || ny < 0 || nx >= W || ny >= H) { border = true; continue; }
          const j = ny * W + nx;
          if (mask[j] === 1) { mask[j] = 2; stack[top++] = j; } else if (!mask[j]) border = true;
        }
        if (border) edge.push(x, y);
      }
      if (count < minPx || count > maxPx) continue;
      if (x0 === 0 || y0 === 0 || x1 === W - 1 || y1 === H - 1) continue;   // (cut by the chunk's edge)
      // Its outline's corners in course space (each edge pixel's corners, for the hull)
      const pts = [];
      for (let k = 0; k < edge.length; k += 2) {
        const x = edge[k], y = edge[k + 1];
        pts.push(at(x - 0.5, y - 0.5), at(x + 0.5, y - 0.5), at(x + 0.5, y + 0.5), at(x - 0.5, y + 0.5));
      }
      const hull = convexHull(pts), rect = minRect(hull);
      if (!rect) continue;
      const area = count * pxArea, fill = area / rect.area, aspect = rect.l / Math.max(rect.w, 0.1);
      if (fill < MIN_FILL || aspect > MAX_ASPECT || rect.w < 2) continue;
      out.push({ hull, rect, area, fill, aspect });
    }
  }
  return out;
}

// ------------------------------------------------------------------ the map

async function osmPools(bb, toCourse, log) {
  const q = `[out:json][timeout:90];(nwr["leisure"="swimming_pool"](${bb});nwr["leisure"="pitch"](${bb});nwr["leisure"="sports_centre"]["building"](${bb}););out geom;`;
  const osm = await overpass(q, log, 3, {
    box: boxOf(bb),
    match: (x) => x.tags.leisure === 'swimming_pool' || x.tags.leisure === 'pitch' || (x.tags.leisure === 'sports_centre' && x.tags.building != null),
  });
  const pools = [], pitches = [];
  for (const el of osm.elements) {
    const t = el.tags || {};
    const polys = closeRings(rings(el)).filter((r) => r.role !== 'inner' && r.pts.length >= 4).map((r) => r.pts.map((p) => toCourse(p.lat, p.lon)));
    if (t.leisure === 'swimming_pool') {
      if (t.indoor === 'yes' || t.covered === 'yes' || t.location === 'indoor' || t.location === 'roof' || t.building) continue;
      for (const pts of polys) {
        if (pts.length > 1 && pts[0][0] === pts[pts.length - 1][0] && pts[0][1] === pts[pts.length - 1][1]) pts.pop();
        const area = polyArea(pts);
        if (area >= 6 && area <= 5000) pools.push({ pts: pts.map((p) => p.map(r2)), src: 'osm', area: Math.round(area), conf: 1 });
      }
    } else {
      pitches.push(...polys);
    }
  }
  return { pools, pitches };
}

// ------------------------------------------------------------------ both

// patches: photoPatches'; buildings: [{ pts }]; avoid: other polygons a pool isn't in (pitches, the
// course's water); mapped: the map's pools. Returns the photo's pools to add.
export function choosePhotoPools(patches, buildings, avoid, mapped) {
  const bIdx = polyIndex(buildings.map((b) => b.pts)), aIdx = polyIndex(avoid), mIdx = polyIndex(mapped.map((p) => p.pts));
  const kept = [];
  for (const p of patches) {
    const [cx, cz] = centroid(p.hull);
    if (mIdx.inside(cx, cz) || aIdx.inside(cx, cz)) continue;
    // (on a building: any of its rectangle's corners pulled a third of the way in, or its centre)
    const inB = [[cx, cz], ...p.rect.corners.map(([x, z]) => [x + (cx - x) / 3, z + (cz - z) / 3])].filter(([x, z]) => bIdx.inside(x, z)).length;
    if (inB >= 2) continue;
    const d = bIdx.distance(cx, cz, NEAR_BUILDING);
    if (d > NEAR_BUILDING) continue;
    kept.push({ ...p, cx, cz });
  }
  // Courts: three or more close together
  const out = [];
  for (const p of kept) {
    const n = kept.filter((q) => Math.hypot(q.cx - p.cx, q.cz - p.cz) < CLUSTER_R).length;
    if (n >= CLUSTER_N) continue;
    const rect = p.fill >= RECT_FILL;
    const pts = rect ? p.rect.corners : smooth(p.hull, 2);
    // (how sure: how well it fills its shape, how pool-sized it is)
    const conf = Math.min(1, 0.4 + 0.6 * Math.min(1, (p.fill - MIN_FILL) / (0.85 - MIN_FILL))) * (p.area < 18 ? 0.8 : 1);
    out.push({ pts: pts.map((q) => q.map(r2)), src: 'photo', area: Math.round(p.area), conf: Math.round(conf * 100) / 100, shape: rect ? 'rect' : 'free' });
  }
  return out;
}

const pending = new Map();
// features: the course's (real.json features: water is left out of)
export function ensurePools(satDir, geo, grid, features = {}, log = () => {}) {
  const file = path.join(satDir, 'pools.json');
  if (fs.existsSync(file)) {
    try {
      const c = JSON.parse(fs.readFileSync(file, 'utf8'));
      // (found again when the course's photo has changed: another source picked in the builder)
      const m = JSON.parse(fs.readFileSync(path.join(satDir, 'manifest.json'), 'utf8'));
      if (c.version === VERSION && c.photo === m.provider && c.photoAt === m.created) return Promise.resolve(c.pools);
    } catch {}
  }
  if (pending.has(file)) return pending.get(file);
  const job = (async () => {
    const [a0, a1, a2] = geo.lat, [b0, b1, b2] = geo.lon;
    const det = a1 * b2 - a2 * b1;
    const toCourse = (lat, lon) => { const dl = lat - a0, dn = lon - b0; return [(b2 * dl - a2 * dn) / det, (a1 * dn - b1 * dl) / det]; };
    const maxX = grid.minX + (grid.nx - 1) * grid.cell, maxZ = grid.minZ + (grid.nz - 1) * grid.cell;
    const c = [[grid.minX, grid.minZ], [maxX, grid.minZ], [grid.minX, maxZ], [maxX, maxZ]].map(([x, z]) => [a0 + a1 * x + a2 * z, b0 + b1 * x + b2 * z]);
    const bb = `${Math.min(...c.map((p) => p[0]))},${Math.min(...c.map((p) => p[1]))},${Math.max(...c.map((p) => p[0]))},${Math.max(...c.map((p) => p[1]))}`;
    log('Finding swimming pools…');
    const buildings = await ensureBuildings(satDir, geo, grid, log);
    let mapped = [], pitches = [], online = true;
    try { ({ pools: mapped, pitches } = await osmPools(bb, toCourse, log)); } catch (err) { online = false; log(`Mapped pools skipped (${err.message})`); }
    let manifest = null;
    try { manifest = JSON.parse(fs.readFileSync(path.join(satDir, 'manifest.json'), 'utf8')); } catch {}
    const patches = manifest ? photoPatches(satDir, manifest, toCourse) : [];
    const water = (features.water || []).filter((w) => !w.hole && w.pts?.length >= 3).map((w) => w.pts);
    const fromPhoto = choosePhotoPools(patches, buildings, [...pitches, ...water], mapped);
    const pools = [...mapped, ...fromPhoto];
    // (cached only with the map's answer and the photo: without either, tried again next time)
    if (online && manifest) fs.writeFileSync(file, JSON.stringify({ version: VERSION, at: Date.now(), photo: manifest.provider, photoAt: manifest.created, pools }));
    log(`${pools.length} swimming pools (${mapped.length} mapped, ${fromPhoto.length} from the photo).`);
    return pools;
  })().finally(() => pending.delete(file));
  pending.set(file, job);
  return job;
}
