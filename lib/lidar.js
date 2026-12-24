// National lidar terrain models outside the US, so a course there gets real ground heights
// (0.5-1 m lidar, bare earth) instead of the coarse global tiles (SRTM / EU-DEM, ~25-30 m and
// noisy: on flat ground the noise is bigger than the real slopes).
//
// Each provider covers a rough box; fetchLidar tries the ones whose box holds the course, and
// keeps the first with enough of the course covered. All are free and allow reuse with attribution
// (see NOTICE.md); all but Denmark's need no key (see danishToken). Heights come back as rasters
// sampled by lat/lon; gaps (water, missing survey) are NaN and are filled by the caller.

import fs from 'node:fs';
import { fromUrl, fromArrayBuffer } from 'geotiff';
import path from 'node:path';
import { UA, ROOT, cachePath, decodePng, fetchTerrarium } from './realdata.js';

const D = Math.PI / 180;
const M_LAT = 111132.92;
const mLon = (lat) => 111412.84 * Math.cos(lat * D);
const RES = 1; // metres: the course grid is 2 m, so 1 m data is plenty
const llProj = (lat, lon) => [lon, lat];

// ------------------------------------------------------------------ projections

// Transverse Mercator on an ellipsoid (Ordnance Survey's formulae: millimetre-exact within a
// few degrees of the central meridian)
export function transverseMercator({ a, b, F0, lat0, lon0, E0, N0 }) {
  const e2 = 1 - (b * b) / (a * a), n = (a - b) / (a + b), n2 = n * n, n3 = n2 * n;
  const p0 = lat0 * D, l0 = lon0 * D;
  return (lat, lon) => {
    const p = lat * D, dl = lon * D - l0;
    const s = Math.sin(p), c = Math.cos(p), t = Math.tan(p), t2 = t * t;
    const nu = (a * F0) / Math.sqrt(1 - e2 * s * s), rho = (a * F0 * (1 - e2)) / (1 - e2 * s * s) ** 1.5, eta2 = nu / rho - 1;
    const dp = p - p0, sp = p + p0;
    const M = b * F0 * ((1 + n + 1.25 * n2 + 1.25 * n3) * dp - (3 * n + 3 * n2 + 2.625 * n3) * Math.sin(dp) * Math.cos(sp)
      + (1.875 * n2 + 1.875 * n3) * Math.sin(2 * dp) * Math.cos(2 * sp) - (35 / 24) * n3 * Math.sin(3 * dp) * Math.cos(3 * sp));
    const I = M + N0, II = (nu / 2) * s * c, III = (nu / 24) * s * c ** 3 * (5 - t2 + 9 * eta2), IIIA = (nu / 720) * s * c ** 5 * (61 - 58 * t2 + t2 * t2);
    const IV = nu * c, V = (nu / 6) * c ** 3 * (nu / rho - t2), VI = (nu / 120) * c ** 5 * (5 - 18 * t2 + t2 * t2 + 14 * eta2 - 58 * t2 * eta2);
    return [E0 + IV * dl + V * dl ** 3 + VI * dl ** 5, I + II * dl ** 2 + III * dl ** 4 + IIIA * dl ** 6];
  };
}

// British National Grid (EPSG:27700): WGS84 -> OSGB36 by the published Helmert shift (good to
// 2-3 m, about the accuracy of the mapped course features themselves), then the national grid
const bngTM = transverseMercator({ a: 6377563.396, b: 6356256.909, F0: 0.9996012717, lat0: 49, lon0: -2, E0: 400000, N0: -100000 });
function wgs84ToOsgb36(lat, lon) {
  const a1 = 6378137, b1 = 6356752.3142, e1 = 1 - (b1 * b1) / (a1 * a1);
  const p = lat * D, l = lon * D, nu = a1 / Math.sqrt(1 - e1 * Math.sin(p) ** 2);
  const x = nu * Math.cos(p) * Math.cos(l), y = nu * Math.cos(p) * Math.sin(l), z = (1 - e1) * nu * Math.sin(p);
  const s = -20.4894e-6, rx = (-0.1502 / 3600) * D, ry = (-0.2470 / 3600) * D, rz = (-0.8421 / 3600) * D;
  const x2 = -446.448 + (1 + s) * x - rz * y + ry * z, y2 = 125.157 + rz * x + (1 + s) * y - rx * z, z2 = -542.060 - ry * x + rx * y + (1 + s) * z;
  const a2 = 6377563.396, b2 = 6356256.909, e2 = 1 - (b2 * b2) / (a2 * a2), q = Math.hypot(x2, y2);
  let p2 = Math.atan2(z2, q * (1 - e2));
  for (let i = 0; i < 6; i++) { const nu2 = a2 / Math.sqrt(1 - e2 * Math.sin(p2) ** 2); p2 = Math.atan2(z2 + e2 * nu2 * Math.sin(p2), q); }
  return [p2 / D, Math.atan2(y2, x2) / D];
}
export const bng = (lat, lon) => bngTM(...wgs84ToOsgb36(lat, lon));

// Canada Atlas Lambert (EPSG:3979): Lambert conformal conic on GRS80
function lambertConic({ lat1, lat2, lat0, lon0 }) {
  const a = 6378137, f = 1 / 298.257222101, e = Math.sqrt(2 * f - f * f);
  const m = (p) => Math.cos(p) / Math.sqrt(1 - e * e * Math.sin(p) ** 2);
  const t = (p) => Math.tan(Math.PI / 4 - p / 2) / ((1 - e * Math.sin(p)) / (1 + e * Math.sin(p))) ** (e / 2);
  const p1 = lat1 * D, p2 = lat2 * D, l0 = lon0 * D;
  const n = (Math.log(m(p1)) - Math.log(m(p2))) / (Math.log(t(p1)) - Math.log(t(p2)));
  const F = m(p1) / (n * t(p1) ** n), r0 = a * F * t(lat0 * D) ** n;
  return (lat, lon) => { const r = a * F * t(lat * D) ** n, th = n * (lon * D - l0); return [r * Math.sin(th), r0 - r * Math.cos(th)]; };
}
// UTM zone 32N on ETRS89 (EPSG:25832, Denmark's grid). ETRS89 is taken as WGS84 (under a metre apart).
export const utm32 = transverseMercator({ a: 6378137, b: 6356752.314140, F0: 0.9996, lat0: 0, lon0: 9, E0: 500000, N0: 0 });

export const canadaLambert = lambertConic({ lat1: 49, lat2: 77, lat0: 49, lon0: -95 });

// New Zealand Transverse Mercator 2000 (EPSG:2193) on GRS80. NZGD2000 is taken as WGS84 (about a
// metre apart today, like the other national grids here).
export const nztm = transverseMercator({ a: 6378137, b: 6356752.314140, F0: 0.9996, lat0: 0, lon0: 173, E0: 1600000, N0: 10000000 });

// The box a lat/lon area covers in a projection (corners and edge midpoints), padded
export function projBox(want, proj, pad = 20) {
  const xs = [], ys = [];
  for (const fy of [0, 0.5, 1]) for (const fx of [0, 0.5, 1]) {
    const [x, y] = proj(want.minLat + fy * (want.maxLat - want.minLat), want.minLon + fx * (want.maxLon - want.minLon));
    xs.push(x); ys.push(y);
  }
  return [Math.min(...xs) - pad, Math.min(...ys) - pad, Math.max(...xs) + pad, Math.max(...ys) + pad];
}

// ------------------------------------------------------------------ rasters and sampling

// A raster: heights in rows from the top (north) edge, in some projection.
// { proj(lat, lon) -> [x, y], x0 (left edge), y0 (top edge), dx, dy (pixel size, both > 0), w, h, data }
const ok = (v) => Number.isFinite(v) && v > -1000 && v < 9000;

export function makeSampler(rasters) {
  return (lat, lon) => {
    for (const r of rasters) {
      const [x, y] = r.proj(lat, lon);
      const fx = (x - r.x0) / r.dx - 0.5, fy = (r.y0 - y) / r.dy - 0.5;
      if (fx < -0.5 || fy < -0.5 || fx > r.w - 0.5 || fy > r.h - 0.5) continue;
      const i = Math.max(0, Math.min(r.w - 2, Math.floor(fx))), j = Math.max(0, Math.min(r.h - 2, Math.floor(fy)));
      const u = Math.max(0, Math.min(1, fx - i)), v = Math.max(0, Math.min(1, fy - j));
      const k = j * r.w + i, d = r.data;
      let s = 0, ws = 0;
      const add = (val, wt) => { if (wt > 0 && ok(val)) { s += val * wt; ws += wt; } };
      add(d[k], (1 - u) * (1 - v)); add(d[k + 1], u * (1 - v)); add(d[k + r.w], (1 - u) * v); add(d[k + r.w + 1], u * v);
      if (ws > 0.05) return s / ws;
    }
    return NaN;
  };
}

// Share of a lat/lon area the sampler has heights for (on a ~25 m lattice)
export function coverage(sample, want) {
  const ny = Math.max(4, Math.round(((want.maxLat - want.minLat) * M_LAT) / 25));
  const nx = Math.max(4, Math.round(((want.maxLon - want.minLon) * mLon(want.minLat)) / 25));
  let good = 0;
  for (let j = 0; j <= ny; j++) for (let i = 0; i <= nx; i++) {
    if (Number.isFinite(sample(want.minLat + (j / ny) * (want.maxLat - want.minLat), want.minLon + (i / nx) * (want.maxLon - want.minLon)))) good++;
  }
  return good / ((nx + 1) * (ny + 1));
}

async function fetchRetry(url, what, tries = 3) {
  for (let attempt = 1; ; attempt++) {
    try {
      const res = await fetch(url, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(180000) });
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      return Buffer.from(await res.arrayBuffer());
    } catch (err) {
      if (attempt >= tries || /HTTP 4\d\d/.test(err.message)) throw new Error(`${what}: ${err.message}`);
      await new Promise((r) => setTimeout(r, 1500 * attempt));
    }
  }
}

// A GeoTIFF in memory (a WCS answer: bare, or wrapped in a multipart reply) as a raster
async function tiffRaster(buf, proj, zeroIsEmpty = false) {
  let at = buf.indexOf(Buffer.from('II*\0'));
  if (at < 0) at = buf.indexOf(Buffer.from('MM\0*'));
  if (at < 0) throw new Error(`not a GeoTIFF (${buf.subarray(0, 160).toString('utf8').replace(/\s+/g, ' ')})`);
  const b = buf.subarray(at);
  const im = await (await fromArrayBuffer(b.buffer.slice(b.byteOffset, b.byteOffset + b.length))).getImage();
  const [x0, y0, x1, y1] = im.getBoundingBox(), w = im.getWidth(), h = im.getHeight();
  const [data] = await im.readRasters();
  if (zeroIsEmpty) for (let i = 0; i < data.length; i++) if (data[i] === 0) data[i] = NaN;
  return { proj, x0, y0: y1, dx: (x1 - x0) / w, dy: (y1 - y0) / h, w, h, data };
}

// Split a lat/lon area into pieces of about `size` metres a side (overlapping a little)
function pieces(want, size) {
  const lat = (want.minLat + want.maxLat) / 2;
  const ny = Math.ceil(((want.maxLat - want.minLat) * M_LAT) / size), nx = Math.ceil(((want.maxLon - want.minLon) * mLon(lat)) / size);
  const oy = 15 / M_LAT, ox = 15 / mLon(lat), out = [];
  for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++) {
    out.push({
      minLat: want.minLat + (j / ny) * (want.maxLat - want.minLat) - oy, maxLat: want.minLat + ((j + 1) / ny) * (want.maxLat - want.minLat) + oy,
      minLon: want.minLon + (i / nx) * (want.maxLon - want.minLon) - ox, maxLon: want.minLon + ((i + 1) / nx) * (want.maxLon - want.minLon) + ox,
    });
  }
  return out;
}
const fmt = (v) => v.toFixed(7);

// A WCS 2.0 service that cuts and answers in WGS84 lat/lon. `scale`: ask the server to resample
// to ~1 m (for 0.5 m data, which it won't send at full size). `zeroIsEmpty`: the service fills
// outside its survey with exactly 0 instead of "no data"
function wcsLatLon({ url, coverage: cov, axes = ['Lat', 'Long'], crs = true, scale = false, zeroIsEmpty = false }) {
  return async (want, log, label) => {
    const E = 'http://www.opengis.net/def/crs/EPSG/0';
    const parts = pieces(want, 2000), rasters = [];
    for (const [n, p] of parts.entries()) {
      log('', { step: 'elevation', at: n, total: parts.length, unit: 'pieces' });
      const lat = (p.minLat + p.maxLat) / 2;
      const W = Math.round(((p.maxLon - p.minLon) * mLon(lat)) / RES), H = Math.round(((p.maxLat - p.minLat) * M_LAT) / RES);
      const q = `${url}${url.includes('?') ? '&' : '?'}SERVICE=WCS&VERSION=2.0.1&REQUEST=GetCoverage&COVERAGEID=${cov}&FORMAT=image/tiff` +
        (crs ? `&SUBSETTINGCRS=${E}/4326&OUTPUTCRS=${E}/4326` : '') +
        `&SUBSET=${axes[0]}(${fmt(p.minLat)},${fmt(p.maxLat)})&SUBSET=${axes[1]}(${fmt(p.minLon)},${fmt(p.maxLon)})` +
        (scale ? `&SCALESIZE=${axes[1]}(${W}),${axes[0]}(${H})` : '');
      rasters.push(await tiffRaster(await fetchRetry(q, label), llProj, zeroIsEmpty));
    }
    return rasters;
  };
}

// A WCS 1.0 service asked for a lat/lon box at a given size (the server reprojects)
function wcs10({ url, coverage: cov }) {
  return async (want, log, label) => {
    const parts = pieces(want, 2000), rasters = [];
    for (const [n, p] of parts.entries()) {
      log('', { step: 'elevation', at: n, total: parts.length, unit: 'pieces' });
      const lat = (p.minLat + p.maxLat) / 2;
      const w = Math.round(((p.maxLon - p.minLon) * mLon(lat)) / RES), h = Math.round(((p.maxLat - p.minLat) * M_LAT) / RES);
      const q = `${url}?SERVICE=WCS&VERSION=1.0.0&REQUEST=GetCoverage&COVERAGE=${cov}&CRS=EPSG:4326&FORMAT=GeoTIFF` +
        `&BBOX=${fmt(p.minLon)},${fmt(p.minLat)},${fmt(p.maxLon)},${fmt(p.maxLat)}&WIDTH=${w}&HEIGHT=${h}`;
      rasters.push(await tiffRaster(await fetchRetry(q, label), llProj));
    }
    return rasters;
  };
}

// France: IGN's WMS-R hands out raw 32-bit heights (image/x-bil) in lat/lon
function wmsBil({ url, layer }) {
  return async (want, log, label) => {
    const parts = pieces(want, 2000), rasters = [];
    for (const [n, p] of parts.entries()) {
      log('', { step: 'elevation', at: n, total: parts.length, unit: 'pieces' });
      const lat = (p.minLat + p.maxLat) / 2;
      const w = Math.round(((p.maxLon - p.minLon) * mLon(lat)) / RES), h = Math.round(((p.maxLat - p.minLat) * M_LAT) / RES);
      const q = `${url}?SERVICE=WMS&VERSION=1.3.0&REQUEST=GetMap&LAYERS=${layer}&STYLES=&CRS=EPSG:4326` +
        `&BBOX=${fmt(p.minLat)},${fmt(p.minLon)},${fmt(p.maxLat)},${fmt(p.maxLon)}&WIDTH=${w}&HEIGHT=${h}&FORMAT=image/x-bil;bits=32`;
      const buf = await fetchRetry(q, label);
      if (buf.length !== w * h * 4) throw new Error(`${label}: unexpected answer (${buf.subarray(0, 160).toString('utf8').replace(/\s+/g, ' ')})`);
      const data = new Float32Array(w * h);
      for (let i = 0; i < data.length; i++) data[i] = buf.readFloatLE(i * 4);
      rasters.push({ proj: llProj, x0: p.minLon, y0: p.maxLat, dx: (p.maxLon - p.minLon) / w, dy: (p.maxLat - p.minLat) / h, w, h, data });
    }
    return rasters;
  };
}

// The part of a cloud-optimised GeoTIFF over an area, from the overview nearest ~1 m.
// `box` is in the file's projection; `proj` maps lat/lon into it.
async function cogWindow(url, box, proj) {
  // (one dropped connection here would put the whole course on the coarse global tiles)
  for (let attempt = 1; ; attempt++) {
    try { return await readCogWindow(url, box, proj); }
    catch (err) {
      if (attempt >= 3 || /404|403/.test(err.message)) throw err;
      await new Promise((r) => setTimeout(r, 1500 * attempt));
    }
  }
}
async function readCogWindow(url, box, proj) {
  const tif = await fromUrl(url, { headers: { 'User-Agent': UA } });
  const base = await tif.getImage();
  const [bx0, by0, bx1, by1] = base.getBoundingBox();
  let im = base;
  const count = await tif.getImageCount();
  for (let k = 1; k < count; k++) {
    const ov = await tif.getImage(k);
    if ((bx1 - bx0) / ov.getWidth() <= RES * 1.01) im = ov; else break;
  }
  const w = im.getWidth(), h = im.getHeight(), px = (bx1 - bx0) / w, py = (by1 - by0) / h;
  const i0 = Math.max(0, Math.floor((box[0] - bx0) / px)), i1 = Math.min(w, Math.ceil((box[2] - bx0) / px));
  const j0 = Math.max(0, Math.floor((by1 - box[3]) / py)), j1 = Math.min(h, Math.ceil((by1 - box[1]) / py));
  if (i1 - i0 < 2 || j1 - j0 < 2) return null;
  const [data] = await im.readRasters({ window: [i0, j0, i1, j1] });
  return { proj, x0: bx0 + i0 * px, y0: by1 - j0 * py, dx: px, dy: py, w: i1 - i0, h: j1 - j0, data };
}

// ------------------------------------------------------------------ Scotland

// Scottish Remote Sensing Portal: public lidar surveys as GeoTIFFs on the national grid, newest
// first. The national programme in 1 km tiles; phases 3-6 in 5 km quarters (NE/NW/SE/SW);
// phases 1-2 in 10 km squares.
const SRSP = 'https://srsp-open-data.s3.eu-west-2.amazonaws.com';
const SCOT_SOURCES = [
  { dir: 'national-lidar-programme', name: (sq, e, n) => `${sq}${pad2(e / 1000)}${pad2(n / 1000)}_50cm_DTM_ScotlandNationalLiDAR.tif`, tile: 1000 },
  ...[6, 5, 4, 3].map((p) => ({ dir: `phase-${p}`, name: (sq, e, n) => `${sq}${Math.floor(e / 10000)}${Math.floor(n / 10000)}${n % 10000 >= 5000 ? 'N' : 'S'}${e % 10000 >= 5000 ? 'E' : 'W'}_50CM_DTM_PHASE${p}.tif`, tile: 5000 })),
  ...[2, 1].map((p) => ({ dir: `phase-${p}`, name: (sq, e, n) => `${sq}${Math.floor(e / 10000)}${Math.floor(n / 10000)}_1M_DTM_PHASE${p}.tif`, tile: 10000 })),
];
const pad2 = (v) => String(Math.floor(v) % 100).padStart(2, '0');
// The two letters of the 100 km square holding national grid point (E, N)
function gridSquare(E, N) {
  const e100 = Math.floor(E / 100000), n100 = Math.floor(N / 100000);
  let l1 = 19 - n100 - ((19 - n100) % 5) + Math.floor((e100 + 10) / 5);
  let l2 = (((19 - n100) * 5) % 25) + (e100 % 5);
  if (l1 > 7) l1++; if (l2 > 7) l2++; // the grid skips the letter I
  return String.fromCharCode(65 + l1) + String.fromCharCode(65 + l2);
}

async function listKeys(prefix) {
  const keys = [];
  let token = '';
  for (let page = 0; page < 20; page++) {
    const xml = (await fetchRetry(`${SRSP}/?list-type=2&prefix=${encodeURIComponent(prefix)}${token ? `&continuation-token=${encodeURIComponent(token)}` : ''}`, 'Scottish lidar list')).toString('utf8');
    for (const m of xml.matchAll(/<Key>([^<]+)<\/Key>/g)) keys.push(m[1]);
    const next = xml.match(/<NextContinuationToken>([^<]+)</);
    if (!next) break;
    token = next[1];
  }
  return keys;
}

async function scotland(want, log, label) {
  const box = projBox(want, bng, 30);
  const rasters = [];
  for (const src of SCOT_SOURCES) {
    // The tiles of this survey the course touches, if the survey has them
    const names = new Set();
    for (let n = Math.floor(box[1] / src.tile) * src.tile; n < box[3]; n += src.tile) {
      for (let e = Math.floor(box[0] / src.tile) * src.tile; e < box[2]; e += src.tile) {
        const sq = gridSquare(e, n);
        names.add(src.name(sq, e % 100000, n % 100000));
      }
    }
    const prefixes = new Set([...names].map((nm) => nm.slice(0, 4)));
    const have = new Set();
    for (const pf of prefixes) for (const k of await listKeys(`lidar/${src.dir}/dtm/27700/gridded/${pf}`)) have.add(k.split('/').pop());
    const files = [...names].filter((nm) => have.has(nm));
    if (!files.length) continue;
    log(`Downloading Scottish lidar (${src.dir.replace(/-/g, ' ')}, ${files.length} tile${files.length > 1 ? 's' : ''})…`);
    for (const f of files) {
      try {
        const r = await cogWindow(`${SRSP}/lidar/${src.dir}/dtm/27700/gridded/${f}`, box, bng);
        if (r) rasters.push(r);
      } catch (err) { log(`${label}: ${f} skipped (${err.message.slice(0, 80)})`); }
    }
    // Stop once the newer surveys cover the course
    if (rasters.length && coverage(makeSampler(rasters), want) > 0.99) break;
  }
  return rasters;
}

// ------------------------------------------------------------------ Canada

// Canada's outline, [lon, lat]: the land border within a few km, generous out at sea.
const CANADA = [
  [-134, 50], [-126, 48.45], [-124.7, 48.5], [-123.5, 48.22], [-123.15, 48.4], [-123.25, 48.7], [-123.0, 48.8], [-123.3, 49.0],
  [-95.15, 49.0], [-95.15, 49.38], [-94.82, 49.32], [-94.64, 48.74], [-93.8, 48.53], [-93.4, 48.61], [-92.95, 48.62], [-92.3, 48.3],
  [-91.4, 48.07], [-90.8, 48.2], [-89.6, 48.0], [-88.4, 48.3], [-84.9, 46.9], [-84.55, 46.45], [-84.35, 46.5], [-84.1, 46.25],
  [-83.6, 46.1], [-82.5, 45.3], [-82.42, 43.0], [-82.5, 42.6], [-82.95, 42.34], [-83.12, 42.25], [-83.15, 42.0], [-82.7, 41.65],
  [-81.3, 42.2], [-79.1, 42.75], [-78.91, 42.9], [-79.02, 43.07], [-79.05, 43.27], [-79.2, 43.45], [-78.7, 43.63], [-76.8, 43.63],
  [-76.3, 44.2], [-75.3, 44.84], [-74.7, 45.0], [-71.5, 45.01], [-71.3, 45.3], [-70.85, 45.24], [-70.3, 45.9], [-70.0, 46.7],
  [-69.22, 47.46], [-68.3, 47.36], [-67.8, 47.07], [-67.8, 45.7], [-67.45, 45.6], [-67.45, 45.28], [-67.0, 44.9], [-66.9, 44.0],
  [-65.5, 42.5], [-52, 42], [-52, 84], [-141, 84], [-141, 60.3], [-139, 60.1], [-137.5, 58.9], [-136.5, 59.4], [-135.0, 59.6],
  [-133.5, 58.4], [-131.8, 56.6], [-130.0, 55.9], [-130.2, 55.0], [-130.6, 54.7], [-134, 54.3],
];
// Where a point lies: 'in' Canada, 'near' its border (within 25 km either side, more than the
// outline is ever out by), or 'out'
export function canadaSide(lat, lon) {
  let inside = false, near = Infinity;
  for (let i = 0, j = CANADA.length - 1; i < CANADA.length; j = i++) {
    const [x0, y0] = CANADA[j], [x1, y1] = CANADA[i];
    if ((y0 > lat) !== (y1 > lat) && lon < x0 + ((lat - y0) / (y1 - y0)) * (x1 - x0)) inside = !inside;
    const kx = mLon(lat), ax = (x0 - lon) * kx, ay = (y0 - lat) * M_LAT, dx = (x1 - x0) * kx, dy = (y1 - y0) * M_LAT;
    const t = Math.max(0, Math.min(1, -(ax * dx + ay * dy) / (dx * dx + dy * dy)));
    near = Math.min(near, Math.hypot(ax + t * dx, ay + t * dy));
  }
  return near < 25000 ? 'near' : inside ? 'in' : 'out';
}

// NRCan HRDEM mosaic: 1 m (then 2 m) lidar terrain as cloud GeoTIFFs, found through its STAC catalogue
async function canada(want, log, label) {
  const box = projBox(want, canadaLambert, 30), rasters = [];
  for (const col of ['hrdem-mosaic-1m', 'hrdem-mosaic-2m']) {
    const q = `https://datacube.services.geo.ca/stac/api/collections/${col}/items?bbox=${want.minLon},${want.minLat},${want.maxLon},${want.maxLat}&limit=20`;
    const items = JSON.parse((await fetchRetry(q, label)).toString('utf8')).features || [];
    for (const it of items) {
      const href = it.assets?.dtm?.href;
      if (!href) continue;
      log(`Downloading Canadian lidar (${col.replace('hrdem-mosaic-', '')})…`);
      const r = await cogWindow(href, box, canadaLambert);
      if (r) rasters.push(r);
    }
    if (rasters.length && coverage(makeSampler(rasters), want) > 0.99) break;
  }
  return rasters;
}

// ------------------------------------------------------------------ New Zealand

// LINZ's national 1 m lidar terrain model on AWS Open Data: one cloud GeoTIFF per Topo50 map
// sheet (24 km east-west by 36 km north-south on NZTM). Sheet columns count from E 988000; rows
// from N 6810000 down, lettered in pairs from an alphabet without I and O (AS is the 17th row).
const NZ_DEM = 'https://nz-elevation.s3.ap-southeast-2.amazonaws.com/new-zealand/new-zealand/dem_1m/2193';
const NZ_LETTERS = 'ABCDEFGHJKLMNPQRSTUVWXYZ';
export function topo50Sheet(E, N) {
  const col = Math.floor((E - 988000) / 24000), row = Math.floor((6810000 - N) / 36000);
  if (col < 1 || col > 99 || row < 0 || row >= 24 * 24) return null;
  return NZ_LETTERS[Math.floor(row / 24)] + NZ_LETTERS[row % 24] + String(col).padStart(2, '0');
}

async function newZealand(want, log, label) {
  const box = projBox(want, nztm, 30), sheets = new Set(), rasters = [];
  for (let N = box[1]; ; N = Math.min(N + 36000, box[3])) {
    for (let E = box[0]; ; E = Math.min(E + 24000, box[2])) {
      const s = topo50Sheet(E, N);
      if (s) sheets.add(s);
      if (E >= box[2]) break;
    }
    if (N >= box[3]) break;
  }
  for (const s of sheets) {
    log(`Downloading New Zealand lidar (sheet ${s})…`);
    try {
      const r = await cogWindow(`${NZ_DEM}/${s}.tiff`, box, nztm);
      if (r) rasters.push(r);
    } catch (err) {
      if (!/404|403/.test(err.message)) throw err; // no sheet there (sea, or not surveyed)
    }
  }
  return rasters;
}

// ------------------------------------------------------------------ Australia

// Geoscience Australia's national 5 m bare-earth DEM, merged from 236 lidar surveys of the
// coast and the cities. Its WCS only answers in GDA94 lat/lon (EPSG:4283), which the continent
// has drifted ~1.8 m north-east of since 1994: the ICSM GDA94 -> GDA2020 Helmert gives the shift
// at the course, and GDA2020 is taken as WGS84 (a few decimetres apart).
function gda94Shift(lat, lon) {
  const a = 6378137, f = 1 / 298.257222101, e2 = 2 * f - f * f, p = lat * D, l = lon * D;
  const nu = a / Math.sqrt(1 - e2 * Math.sin(p) ** 2);
  const x = nu * Math.cos(p) * Math.cos(l), y = nu * Math.cos(p) * Math.sin(l), z = (1 - e2) * nu * Math.sin(p);
  const mas = (v) => (v / 3600000) * D, s = -9.994e-9, rx = mas(-39.4924), ry = mas(-32.7221), rz = mas(-32.8979);
  const x2 = 0.06155 + (1 + s) * (x + rz * y - ry * z), y2 = -0.01087 + (1 + s) * (-rz * x + y + rx * z), z2 = -0.04019 + (1 + s) * (ry * x - rx * y + z);
  const q = Math.hypot(x2, y2);
  let p2 = Math.atan2(z2, q * (1 - e2));
  for (let i = 0; i < 6; i++) { const n2 = a / Math.sqrt(1 - e2 * Math.sin(p2) ** 2); p2 = Math.atan2(z2 + e2 * n2 * Math.sin(p2), q); }
  return [p2 / D - lat, Math.atan2(y2, x2) / D - lon]; // GDA2020 minus GDA94, degrees
}
export { gda94Shift };

async function australia(want, log, label) {
  const [dLat, dLon] = gda94Shift((want.minLat + want.maxLat) / 2, (want.minLon + want.maxLon) / 2);
  const proj = (lat, lon) => [lon - dLon, lat - dLat];
  const url = 'https://services.ga.gov.au/gis/services/DEM_LiDAR_5m_2025/MapServer/WCSServer';
  const parts = pieces(want, 4000), rasters = [];
  for (const [n, p] of parts.entries()) {
    log('', { step: 'elevation', at: n, total: parts.length, unit: 'pieces' });
    const lat = (p.minLat + p.maxLat) / 2;
    // At the survey's own 5 m: asked finer, the server repeats pixels into steps
    const w = Math.round(((p.maxLon - p.minLon) * mLon(lat)) / 5), h = Math.round(((p.maxLat - p.minLat) * M_LAT) / 5);
    const q = `${url}?SERVICE=WCS&VERSION=1.0.0&REQUEST=GetCoverage&COVERAGE=1&CRS=EPSG:4283&FORMAT=GeoTIFF` +
      `&BBOX=${fmt(p.minLon - dLon)},${fmt(p.minLat - dLat)},${fmt(p.maxLon - dLon)},${fmt(p.maxLat - dLat)}&WIDTH=${w}&HEIGHT=${h}`;
    const r = await tiffRaster(await fetchRetry(q, label), proj);
    for (let i = 0; i < r.data.length; i++) if (r.data[i] < -1000) r.data[i] = NaN; // outside the surveys
    rasters.push(r);
  }
  return rasters;
}

// ------------------------------------------------------------------ Japan

// GSI's 5 m lidar terrain (DEM5A) as map tiles, falling back to the photogrammetric 5 m (DEM5B)
// where a tile has gaps. Height = 24-bit RGB × 0.01 m; 2^23 is "no data".
async function japan(want, log, label) {
  const Z = 15, n = 2 ** Z;
  const tx = (lon) => ((lon + 180) / 360) * n;
  const ty = (lat) => { const r = lat * D; return ((1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2) * n; };
  // Tile pixels count downwards; y is negated so "top edge" means north as in the other rasters
  const proj = (lat, lon) => [tx(lon) * 256, -ty(lat) * 256];
  const x0 = Math.floor(tx(want.minLon)), x1 = Math.floor(tx(want.maxLon)), y0 = Math.floor(ty(want.maxLat)), y1 = Math.floor(ty(want.minLat));
  const count = (x1 - x0 + 1) * (y1 - y0 + 1);
  if (count > 400) throw new Error('area too large');
  const tile = async (kind, x, y) => {
    const file = cachePath(`gsi-${kind}-${Z}-${x}-${y}.png`);
    let buf;
    if (fs.existsSync(file)) buf = fs.readFileSync(file);
    else {
      try { buf = await fetchRetry(`https://cyberjapandata.gsi.go.jp/xyz/${kind}_png/${Z}/${x}/${y}.png`, label); }
      catch (err) { if (/HTTP 404/.test(err.message)) return null; throw err; }
      fs.writeFileSync(file, buf);
    }
    const png = decodePng(buf), out = new Float32Array(png.width * png.height);
    for (let i = 0; i < out.length; i++) {
      const o = i * png.channels, v = png.data[o] * 65536 + png.data[o + 1] * 256 + png.data[o + 2];
      out[i] = v === 8388608 ? NaN : (v < 8388608 ? v : v - 16777216) * 0.01;
    }
    return out;
  };
  log(`Downloading Japanese lidar elevation (${count} tiles, 5 m)…`);
  const rasters = [];
  let k = 0;
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
    log('', { step: 'elevation', at: k++, total: count, unit: 'tiles' });
    let data = await tile('dem5a', x, y);
    if (!data || data.some((v) => Number.isNaN(v))) {
      const b = await tile('dem5b', x, y);
      if (b) data = data ? data.map((v, i) => (Number.isNaN(v) ? b[i] : v)) : b;
    }
    if (data) rasters.push({ proj, x0: x * 256, y0: -y * 256, dx: 1, dy: 1, w: 256, h: 256, data });
  }
  return rasters;
}

// ------------------------------------------------------------------ Denmark

// SDFI's Danmarks Højdemodel (DHM/Terræn, 0.4 m lidar) through Dataforsyningen's WCS, asked for on
// its own grid (EPSG:25832) at ~1 m. Dataforsyningen needs a free token (an account at
// dataforsyningen.dk, then "Opret token"): OTG_DATAFORSYNINGEN_TOKEN, or "dataforsyningenToken" in
// data/settings.json. Without one, Denmark is skipped and the global tiles are used.
export function danishToken() {
  if (process.env.OTG_DATAFORSYNINGEN_TOKEN) return process.env.OTG_DATAFORSYNINGEN_TOKEN.trim();
  const file = process.env.SETTINGS_FILE || path.join(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'), 'settings.json');
  try { return String(JSON.parse(fs.readFileSync(file, 'utf8')).dataforsyningenToken || '').trim(); } catch { return ''; }
}

async function denmark(want, log, label) {
  const token = danishToken();
  if (!token) throw new Error('needs a free Dataforsyningen token (set dataforsyningenToken in data/settings.json)');
  const parts = pieces(want, 2000), rasters = [];
  for (const [n, p] of parts.entries()) {
    log('', { step: 'elevation', at: n, total: parts.length, unit: 'pieces' });
    const [x0, y0, x1, y1] = projBox(p, utm32, 10).map((v) => Math.round(v));
    const q = 'https://api.dataforsyningen.dk/dhm_wcs_DAF?SERVICE=WCS&VERSION=1.0.0&REQUEST=GetCoverage&COVERAGE=dhm_terraen' +
      `&CRS=EPSG:25832&RESPONSE_CRS=EPSG:25832&BBOX=${x0},${y0},${x1},${y1}&WIDTH=${Math.round((x1 - x0) / RES)}&HEIGHT=${Math.round((y1 - y0) / RES)}` +
      `&FORMAT=GTiff&token=${encodeURIComponent(token)}`;
    rasters.push(await tiffRaster(await fetchRetry(q, label), utm32));
  }
  return rasters;
}

// ------------------------------------------------------------------ Norway

// Kartverket's service answers exactly 0 outside Norway as well as on the sea, never "no data". Its
// box takes in most of Sweden and Finland, whose courses were built dead flat at sea level, the sea
// washing over them. An answer that's all 0 is turned down in fetchLidar; one with some 0 in it (the
// coast, or the border) is checked against the global heights: 0 where they have land is no data.
const norwayWcs = wcs10({ url: 'https://wcs.geonorge.no/skwms1/wcs.hoyde-dtm-nhm-25833', coverage: 'nhm_dtm_topo_25833' });
async function norway(want, log, label) {
  const rasters = await norwayWcs(want, log, label);
  if (allZero(rasters) || !rasters.some((r) => r.data.includes(0))) return rasters;
  const { sample } = await fetchTerrarium(want, log);
  return dropFalseZeros(rasters, sample);
}
// Heights of exactly 0 made "no data" where `sample` has the ground more than a metre up (rasters in lat/lon)
export function dropFalseZeros(rasters, sample) {
  for (const { x0, y0, dx, dy, w, data } of rasters) {
    for (let k = 0; k < data.length; k++) {
      if (data[k] === 0 && sample(y0 - (Math.floor(k / w) + 0.5) * dy, x0 + ((k % w) + 0.5) * dx) > 1) data[k] = NaN;
    }
  }
  return rasters;
}
// Nothing but 0 (and "no data"): how some services answer outside their survey
export const allZero = (rasters) => rasters.every((r) => r.data.every((v) => v === 0 || !ok(v)));

// ------------------------------------------------------------------ the providers

export const PROVIDERS = [
  {
    id: 'ahn', label: 'Dutch AHN lidar', box: [50.7, 3.2, 53.7, 7.3], resolution: 1,
    source: 'AHN (Actueel Hoogtebestand Nederland) 0.5 m lidar terrain model, via PDOK, CC0',
    fetch: wcsLatLon({ url: 'https://service.pdok.nl/rws/ahn/wcs/v1_0', coverage: 'dtm_05m', scale: true }),
  },
  {
    id: 'vlaanderen', label: 'Flemish lidar', box: [50.6, 2.4, 51.6, 6.0], resolution: 1,
    source: 'Digitaal Hoogtemodel Vlaanderen II 1 m lidar terrain model, Digitaal Vlaanderen, Modellicentie Gratis Hergebruik',
    fetch: wcsLatLon({ url: 'https://geo.api.vlaanderen.be/el-dtm/wcs', coverage: 'EL.GridCoverage.DTM', axes: ['y', 'x'], crs: false }),
  },
  {
    id: 'nrw', label: 'North Rhine-Westphalia lidar', box: [50.3, 5.8, 52.6, 9.5], resolution: 1,
    source: 'Geobasis NRW DGM1 1 m lidar terrain model, dl-de/zero-2-0',
    fetch: wcsLatLon({ url: 'https://www.wcs.nrw.de/geobasis/wcs_nw_dgm', coverage: 'nw_dgm' }),
  },
  {
    id: 'england', label: 'Environment Agency lidar', box: [49.8, -6.5, 55.9, 1.9], resolution: 1,
    source: 'Environment Agency LiDAR Composite DTM 1 m, © Environment Agency, Open Government Licence v3.0',
    fetch: wcsLatLon({ url: 'https://environment.data.gov.uk/spatialdata/lidar-composite-digital-terrain-model-dtm-1m/wcs', coverage: '13787b9a-26a4-4775-8523-806d13af58fc__Lidar_Composite_Elevation_DTM_1m', zeroIsEmpty: true }),
  },
  {
    id: 'scotland', label: 'Scottish lidar', box: [54.6, -8.8, 61.0, -0.6], resolution: 1,
    source: 'Scottish Public Sector LiDAR (Scottish Remote Sensing Portal), Open Government Licence v3.0',
    fetch: scotland,
  },
  {
    id: 'france', label: 'IGN RGE ALTI', box: [41.3, -5.3, 51.2, 9.7], resolution: 1,
    source: 'IGN RGE ALTI® 1 m terrain model, Licence Ouverte Etalab 2.0',
    fetch: wmsBil({ url: 'https://data.geopf.fr/wms-r/wms', layer: 'ELEVATION.ELEVATIONGRIDCOVERAGE.HIGHRES' }),
  },
  {
    id: 'norway', label: 'Kartverket lidar', box: [57.9, 4.4, 71.3, 31.2], resolution: 1,
    source: 'Kartverket NHM DTM 1 m (Høydedata), CC BY 4.0',
    fetch: norway,
  },
  {
    id: 'denmark', label: 'Danish DHM lidar', box: [54.5, 7.9, 57.9, 15.3], resolution: 1,
    source: 'Danmarks Højdemodel DHM/Terræn 0.4 m lidar terrain model, SDFI (Styrelsen for Dataforsyning og Infrastruktur), via Dataforsyningen, free data',
    fetch: denmark,
  },
  {
    id: 'canada', label: 'Canadian HRDEM lidar', box: [41.6, -141.1, 83.2, -52.5], resolution: 1,
    source: 'Natural Resources Canada HRDEM 1 m lidar terrain model, Open Government Licence – Canada',
    fetch: canada,
  },
  {
    id: 'australia', label: 'Geoscience Australia 5 m lidar', box: [-43.7, 112.9, -9.1, 153.7], resolution: 5,
    source: 'Digital Elevation Model of Australia derived from LiDAR 5 m, © Commonwealth of Australia (Geoscience Australia), CC BY 4.0',
    fetch: australia,
  },
  {
    id: 'newzealand', label: 'LINZ New Zealand lidar', box: [-47.6, 165.8, -34.0, 179.0], resolution: 1,
    source: 'New Zealand LiDAR 1 m DEM, Toitū Te Whenua Land Information New Zealand (LINZ), CC BY 4.0',
    fetch: newZealand,
  },
  {
    id: 'japan', label: 'GSI 5 m elevation', box: [24, 122.9, 45.6, 146], resolution: 5,
    source: 'GSI Digital Elevation Model 5 m (Geospatial Information Authority of Japan)',
    fetch: japan,
  },
];

const inBox = (want, [s, w, n, e]) => want.minLat >= s && want.maxLat <= n && want.minLon >= w && want.maxLon <= e;

// The first national lidar provider covering enough of the area, or null.
// Returns { sample(lat, lon) -> m | NaN, source, resolution, coverage }
export async function fetchLidar(want, log = () => {}) {
  for (const p of PROVIDERS) {
    if (!inBox(want, p.box)) continue;
    try {
      log(`Downloading ${p.label} elevation…`);
      const rasters = await p.fetch(want, log, p.label);
      const sample = makeSampler(rasters);
      const cov = allZero(rasters) ? 0 : coverage(sample, want);
      if (cov < 0.25) { log(`${p.label}: only ${Math.round(cov * 100)}% of the course covered, trying the next source`); continue; }
      return { sample, source: p.source, resolution: p.resolution, coverage: cov, id: p.id };
    } catch (err) {
      log(`${p.label} unavailable (${err.message.slice(0, 100)})`);
    }
  }
  return null;
}
