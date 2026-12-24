// The player's own terrain: GeoTIFF height files (a lidar survey they have, an older survey of a
// course that's gone, ...) kept in data/terrain. A build uses them where they cover the course,
// ahead of the downloaded elevation, which fills in whatever they leave out.
//
// A file needs heights in one band and a position: WGS84-like latitude/longitude, UTM (WGS84,
// NAD83, ETRS89, GDA), or one of the national grids lib/lidar.js knows, north up.

import fs from 'node:fs';
import path from 'node:path';
import { fromFile } from 'geotiff';
import { ROOT } from './realdata.js';
import { transverseMercator, projBox, makeSampler, coverage, bng, canadaLambert, nztm } from './lidar.js';

const D = Math.PI / 180;
const M_LAT = 111132.92;
const mLon = (lat) => 111412.84 * Math.cos(lat * D);
const RES = 1;          // metres: finer files are thinned to this (the course grid is 2 m)
const MAX_PIXELS = 64e6; // of one file over one course
export const MAX_BYTES = 2 ** 31; // a file's size

// (worked out when asked, not as this loads: realdata.js and this file load each other)
export const terrainDir = () => path.join(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'), 'terrain');

// ------------------------------------------------------------------ the file's projection

const GRS80 = { a: 6378137, b: 6356752.314140 };
const WGS84 = { a: 6378137, b: 6356752.314245 };
const utm = (zone, south = false, ell = GRS80) => transverseMercator({ ...ell, F0: 0.9996, lat0: 0, lon0: zone * 6 - 183, E0: 500000, N0: south ? 10000000 : 0 });
const webMercator = (lat, lon) => [6378137 * lon * D, 6378137 * Math.log(Math.tan(Math.PI / 4 + (lat * D) / 2))];
const CSRS_UTM = { 2955: 11, 2956: 12, 2957: 13, 2958: 17, 2959: 18, 2960: 19, 2961: 20, 2962: 21, 3154: 7, 3155: 8, 3156: 9, 3157: 10, 3158: 14, 3159: 15, 3160: 16, 3761: 22 };

// A projected EPSG code this reads: { proj(lat, lon) -> [x, y] in metres, name } or null.
// The datums (NAD83 and its later realisations, ETRS89, GDA, NZGD2000) are taken as WGS84: a metre
// or two apart at most, like the national grids in lidar.js.
function epsgProjection(c) {
  const z = c % 100;
  if (c >= 32601 && c <= 32660) return { proj: utm(z, false, WGS84), name: `WGS 84 / UTM zone ${z}N` };
  if (c >= 32701 && c <= 32760) return { proj: utm(z, true, WGS84), name: `WGS 84 / UTM zone ${z}S` };
  if (c >= 26901 && c <= 26923) return { proj: utm(z), name: `NAD83 / UTM zone ${z}N` };
  if (c >= 6330 && c <= 6348) return { proj: utm(c - 6329), name: `NAD83(2011) / UTM zone ${c - 6329}N` };
  if (CSRS_UTM[c]) return { proj: utm(CSRS_UTM[c]), name: `NAD83(CSRS) / UTM zone ${CSRS_UTM[c]}N` };
  // (NAD83(CSRS) v2-v8: 222xx, 223xx, 224xx, 226xx, 227xx, 228xx, zones 7-22)
  if (c >= 22207 && c <= 22822 && [2, 3, 4, 6, 7, 8].includes(Math.floor(c / 100) % 10) && z >= 7 && z <= 22) return { proj: utm(z), name: `NAD83(CSRS) / UTM zone ${z}N` };
  if (c >= 25828 && c <= 25838) return { proj: utm(z), name: `ETRS89 / UTM zone ${z}N` };
  if (c >= 28348 && c <= 28358) return { proj: utm(z, true), name: `GDA94 / MGA zone ${z}` };
  if (c >= 7846 && c <= 7859) return { proj: utm(z, true), name: `GDA2020 / MGA zone ${z}` };
  if (c === 3857 || c === 900913) return { proj: webMercator, name: 'Web Mercator' };
  if (c === 27700) return { proj: bng, name: 'British National Grid' };
  if (c === 3979) return { proj: canadaLambert, name: 'Canada Atlas Lambert' };
  if (c === 2193) return { proj: nztm, name: 'New Zealand Transverse Mercator 2000' };
  return null;
}

// How a GeoTIFF's coordinates come from latitude and longitude, from its "geo keys":
// { proj(lat, lon) -> [x, y] in the file's units, name, geographic, unit (metres a unit; 0 for degrees) }
export function tiffProjection(k) {
  if (!k || !Object.keys(k).length) throw new Error('it has no position in it (not a GeoTIFF: export it as one)');
  const cite = String(k.GTCitationGeoKey || k.PCSCitationGeoKey || k.GeogCitationGeoKey || '').replace(/\0/g, '').split('|')[0].trim();
  if (k.GTModelTypeGeoKey === 2 || (!k.GTModelTypeGeoKey && !k.ProjectedCSTypeGeoKey && k.GeographicTypeGeoKey)) {
    return { proj: (lat, lon) => [lon, lat], name: cite || 'latitude/longitude', geographic: true, unit: 0 };
  }
  const u = k.ProjLinearUnitsGeoKey;
  const unit = !u || u === 9001 ? 1 : u === 9002 ? 0.3048 : u === 9003 ? 1200 / 3937 : 0;
  const code = k.ProjectedCSTypeGeoKey;
  let p = code && code !== 32767 ? epsgProjection(code) : null;
  // (no code this knows: the name says it, or the file spells out its own transverse Mercator)
  if (!p) {
    const m = cite.match(/(WGS[ _]?84|NAD[ _]?83|ETRS[ _]?89|GDA[ _]?94|GDA[ _]?2020|NZGD[ _]?2000).*?(?:UTM|MGA)[ _]zone[ _](\d{1,2})\s*([NS])?/i);
    if (m && +m[2] >= 1 && +m[2] <= 60) {
      const south = /S/i.test(m[3] || '') || (/GDA/i.test(m[1]) && !m[3]);
      p = { proj: utm(+m[2], south, /WGS/i.test(m[1]) ? WGS84 : GRS80), name: cite };
    }
  }
  if (!p && k.ProjCoordTransGeoKey === 1 && unit && Number.isFinite(k.ProjNatOriginLongGeoKey ?? k.ProjCenterLongGeoKey)) {
    const a = k.GeogSemiMajorAxisGeoKey || GRS80.a;
    const b = k.GeogSemiMinorAxisGeoKey || (k.GeogInvFlatteningGeoKey ? a * (1 - 1 / k.GeogInvFlatteningGeoKey) : a === GRS80.a ? GRS80.b : 0);
    if (b) p = {
      proj: transverseMercator({ a, b, F0: k.ProjScaleAtNatOriginGeoKey || 1, lat0: k.ProjNatOriginLatGeoKey || 0, lon0: k.ProjNatOriginLongGeoKey ?? k.ProjCenterLongGeoKey, E0: (k.ProjFalseEastingGeoKey || 0) * unit, N0: (k.ProjFalseNorthingGeoKey || 0) * unit }),
      name: cite || 'transverse Mercator',
    };
  }
  if (!p || !unit) {
    const what = [cite, code && code !== 32767 ? `EPSG:${code}` : '', unit ? '' : 'unknown units'].filter(Boolean).join(', ') || 'unknown';
    throw new Error(`its map projection (${what}) isn't one Big Splash Golf reads: save it as UTM or as WGS84 latitude/longitude`);
  }
  const { proj } = p;
  return { proj: unit === 1 ? proj : (lat, lon) => { const [x, y] = proj(lat, lon); return [x / unit, y / unit]; }, name: p.name, geographic: false, unit };
}

// ------------------------------------------------------------------ the files

const okName = (name) => {
  const n = path.basename(String(name || '')).replace(/[^\w .()+-]/g, '_').trim();
  return /^[\w(][\w .()+-]*\.tiff?$/i.test(n) && n.length <= 120 ? n : '';
};

// A file opened: where it is and what's in it (its heights are read by raster())
async function open(file) {
  const tif = await fromFile(file);
  try {
    const im = await tif.getImage();
    const bits = [].concat(im.getBitsPerSample() ?? [])[0], bands = im.getSamplesPerPixel();
    if (bands >= 3 && bits === 8) throw new Error("it's a picture, not heights: it needs one band of elevations");
    const p = tiffProjection(im.getGeoKeys());
    let box, res;
    try { box = im.getBoundingBox(); res = im.getResolution(); } catch { throw new Error('it has no position in it (not a GeoTIFF: export it as one)'); }
    if (!(res[0] > 0) || !(res[1] < 0) || !box.every(Number.isFinite)) throw new Error('it needs to be north up, not turned');
    const w = im.getWidth(), h = im.getHeight();
    const midLat = p.geographic ? (box[1] + box[3]) / 2 : 0;
    // metres to a coordinate unit, east-west and north-south
    const mx = p.geographic ? mLon(midLat) : p.unit, my = p.geographic ? M_LAT : p.unit;
    const k = im.getGeoKeys(), vu = k.VerticalUnitsGeoKey;
    const nodata = im.getGDALNoData();
    return {
      ...p, crs: p.name, file, name: path.basename(file), tif, im, box, w, h, mx, my,
      px: ((box[2] - box[0]) / w) * mx, // metres a pixel
      nodata: Number.isFinite(nodata) ? nodata : null,
      vscale: vu === 9002 ? 0.3048 : vu === 9003 ? 1200 / 3937 : 1,
    };
  } catch (err) { await tif.close?.(); throw err; }
}

// Metres from a spot to the nearest edge of a file's area (negative outside it)
function inside(t, lat, lon) {
  const [x, y] = t.proj(lat, lon);
  return Math.min((x - t.box[0]) * t.mx, (t.box[2] - x) * t.mx, (y - t.box[1]) * t.my, (t.box[3] - y) * t.my);
}

// The part of a file over an area, as a raster for lidar.js's sampler (null when it's elsewhere)
async function raster(t, want) {
  const b = projBox(want, t.proj, 20 / t.mx);
  const [bx0, by0, bx1, by1] = t.box, px = (bx1 - bx0) / t.w, py = (by1 - by0) / t.h;
  const i0 = Math.max(0, Math.floor((b[0] - bx0) / px)), i1 = Math.min(t.w, Math.ceil((b[2] - bx0) / px));
  const j0 = Math.max(0, Math.floor((by1 - b[3]) / py)), j1 = Math.min(t.h, Math.ceil((by1 - b[1]) / py));
  if (i1 - i0 < 2 || j1 - j0 < 2) return null;
  // (a survey finer than 1 m: every second, third... pixel)
  const thin = Math.min(1, t.px / RES);
  const w = Math.max(2, Math.round((i1 - i0) * thin)), h = Math.max(2, Math.round((j1 - j0) * thin));
  if (w * h > MAX_PIXELS) throw new Error('too much of it to read at once');
  const [raw] = await t.im.readRasters({ window: [i0, j0, i1, j1], samples: [0], ...(thin < 1 ? { width: w, height: h } : {}) });
  const data = new Float32Array(raw.length);
  for (let i = 0; i < raw.length; i++) data[i] = raw[i] === t.nodata ? NaN : raw[i] * t.vscale;
  return { proj: t.proj, x0: bx0 + i0 * px, y0: by1 - j0 * py, dx: ((i1 - i0) * px) / w, dy: ((j1 - j0) * py) / h, w, h, data };
}

const filesIn = (dir) => { try { return fs.readdirSync(dir).filter((n) => /\.tiff?$/i.test(n)).sort(); } catch { return []; } };

// The player's files, for the builder's pages: [{ name, mb, crs, resolution, widthM, heightM, covers } or
// { name, mb, error }]. `covers`: whether a spot (a course's position) is inside it; null without one.
export async function listTerrainFiles(at = null) {
  const dir = terrainDir(), out = [];
  for (const name of filesIn(dir)) {
    const file = path.join(dir, name), mb = Math.round(fs.statSync(file).size / 1e5) / 10;
    try {
      const t = await open(file);
      await t.tif.close?.();
      out.push({
        name, mb, crs: t.crs, resolution: Math.round(t.px * 100) / 100,
        widthM: Math.round((t.box[2] - t.box[0]) * t.mx), heightM: Math.round((t.box[3] - t.box[1]) * t.my),
        covers: at && Number.isFinite(at.lat) && Number.isFinite(at.lon) ? inside(t, at.lat, at.lon) > 0 : null,
      });
    } catch (err) { out.push({ name, mb, error: err.message }); }
  }
  return out;
}

// A file sent from the builder's page (a stream of its bytes): checked, then kept. Returns its name.
export async function saveTerrainFile(name, stream) {
  const n = okName(name);
  if (!n) throw new Error('Choose a GeoTIFF file (.tif or .tiff)');
  const dir = terrainDir();
  fs.mkdirSync(dir, { recursive: true });
  const part = path.join(dir, `${n}.part`);
  try {
    await new Promise((resolve, reject) => {
      const out = fs.createWriteStream(part);
      let got = 0;
      stream.on('data', (c) => { got += c.length; if (got > MAX_BYTES) { stream.destroy(); out.destroy(); reject(new Error('That file is too big (2 GB at most): cut it down to the course')); } });
      stream.on('error', reject); stream.on('aborted', () => reject(new Error('The upload stopped')));
      out.on('error', reject); out.on('finish', resolve);
      stream.pipe(out);
    });
    try { await (await open(part)).tif.close?.(); } catch (err) { throw new Error(`${n} can't be used: ${err.message}`); }
    fs.renameSync(part, path.join(dir, n));
  } finally { fs.rmSync(part, { force: true }); }
  return n;
}

// A file on this computer (picked in the game's own file window): checked and copied like one sent
export async function addTerrainFile(file) {
  const from = String(file || '');
  if (!path.isAbsolute(from) || !okName(from)) throw new Error('Choose a GeoTIFF file (.tif or .tiff)');
  let st = null;
  try { st = fs.statSync(from); } catch { /* said below */ }
  if (!st?.isFile()) throw new Error("That file can't be opened");
  if (st.size > MAX_BYTES) throw new Error('That file is too big (2 GB at most): cut it down to the course');
  // (one already in the terrain folder: nothing to copy)
  if (path.relative(terrainDir(), from) === path.basename(from) && okName(from) === path.basename(from)) {
    try { await (await open(from)).tif.close?.(); } catch (err) { throw new Error(`${path.basename(from)} can't be used: ${err.message}`); }
    return path.basename(from);
  }
  return saveTerrainFile(from, fs.createReadStream(from));
}

export function deleteTerrainFile(name) {
  const n = okName(name), file = n && path.join(terrainDir(), n);
  if (!file || !fs.existsSync(file)) throw new Error('No such terrain file');
  fs.rmSync(file);
}

// The player's terrain over an area, or null when none of their files reaches it.
// { sample(lat, lon) -> m | NaN, inside(lat, lon) -> metres in from the files' edge, source, resolution, coverage }
export async function ownTerrain(want, log = () => {}) {
  const dir = terrainDir(), rasters = [], used = [];
  for (const name of filesIn(dir)) {
    let t = null;
    try {
      t = await open(path.join(dir, name));
      const r = await raster(t, want);
      if (r) { rasters.push(r); used.push(t); }
    } catch (err) { log(`Your terrain file ${name} skipped: ${err.message.slice(0, 140)}`); }
    finally { await t?.tif.close?.(); }
  }
  if (!rasters.length) return null;
  const sample = makeSampler(rasters), cov = coverage(sample, want);
  if (cov < 0.02) return null;
  const names = used.map((t) => t.name).join(', ');
  log(`Using your own terrain (${names}): ${Math.round(cov * 100)}% of the course's area`);
  return {
    sample, coverage: cov, id: 'own',
    inside: (lat, lon) => Math.max(...used.map((t) => inside(t, lat, lon))),
    source: `Your own terrain file${used.length > 1 ? 's' : ''} (${names})`,
    resolution: Math.max(RES, Math.round(Math.min(...used.map((t) => t.px)) * 10) / 10),
  };
}
