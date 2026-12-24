// OpenStreetMap tiles made for the game (scripts/osm-tiles.py, from Geofabrik's extracts) and hosted
// with the releases: what a course build asks OpenStreetMap, answered without the public Overpass
// servers - they ban computers that ask them too much, and are often down.
//
//   index  osm-index.json (INDEX_URL; OTG_OSM_TILES: another address, or a folder for tests): which
//          pack holds each 0.05 degree tile, every pack's and big element's sha1, size and date.
//          Kept in the cache and asked again once a day.
//   pack   one 0.5 degree cell's tiles (gzipped JSON, see scripts/osm-tiles.py), downloaded the first
//          time a build needs it, checked against its sha1, kept in the cache (cache/osm-tiles/);
//          a newer one replaces it when the index names a different sha1.
//
// fromTiles(box, match) gives what an Overpass question about the box would: the elements touching
// it that match, in Overpass's "out geom" shape - or null when a tile isn't made (the box goes past
// the tiles near golf courses, or out of the regions made) and Overpass is asked as before.
// changedSince(box, date): whether anyone has edited the map there since the tiles were made (the
// main OpenStreetMap API's list of changesets, one small question), so a build asks Overpass only
// where the tiles are out of date.

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import crypto from 'node:crypto';

const DAY = 864e5;
// (the game's repository, as in updater.js - not imported from there: updater imports realdata, which imports this)
const REPO = 'socman1984-hub/BigSplashGolf';
const TAG = 'osm-data';
const INDEX_URL = `https://github.com/${REPO}/releases/download/${TAG}/osm-index.json`;
const OSM_API = 'https://api.openstreetmap.org/api/0.6';

let cacheDir = null, ua = 'Big Splash Golf';
// (realdata.js gives its cache folder and User-Agent: it imports this, not the other way)
export function setup(dir, userAgent) { cacheDir = dir; ua = userAgent; }

const source = () => process.env.OTG_OSM_TILES || INDEX_URL;
const isFolder = (s) => !/^https?:\/\//i.test(s);
async function getBytes(where, name, timeout = 120000) {
  const s = source();
  if (isFolder(s)) return fs.readFileSync(path.join(s, name));
  const res = await fetch(where, { headers: { 'User-Agent': ua }, signal: AbortSignal.timeout(timeout), redirect: 'follow' });
  if (!res.ok) throw new Error(`map tiles: HTTP ${res.status}`);
  return Buffer.from(await res.arrayBuffer());
}
const fileUrl = (meta) => meta.url || new URL(`${meta.sha1}.json.gz`, source()).href;

// ---- the index

let index = null, indexAt = 0, indexLoading = null, indexFailedAt = 0;
async function loadIndex() {
  if (index && Date.now() - indexAt < DAY) return index;
  if (indexLoading) return indexLoading;
  indexLoading = (async () => {
    const file = path.join(cacheDir, 'osm-index.json');
    let saved = null, savedAt = 0;
    try { savedAt = fs.statSync(file).mtimeMs; saved = JSON.parse(fs.readFileSync(file, 'utf8')); } catch { /* none yet */ }
    if (saved && Date.now() - savedAt < DAY) { index = saved; indexAt = savedAt; return index; }
    // (not asked again for an hour after it couldn't be had)
    if (Date.now() - indexFailedAt < 3600e3) return saved;
    try {
      const buf = await getBytes(source(), 'osm-index.json', 30000);
      const j = JSON.parse(buf.toString('utf8'));
      if (j.v !== 1 || !j.tiles) throw new Error('map tiles: an index this version can\'t read');
      fs.mkdirSync(cacheDir, { recursive: true });
      fs.writeFileSync(file, buf);
      index = j; indexAt = Date.now();
      console.log(`[osm] Map tiles: ${Object.keys(j.tiles).length} tiles round the world's golf courses (made ${j.made.slice(0, 10)})`);
    } catch (err) {
      indexFailedAt = Date.now();
      console.warn(`[osm] Map tiles' index not to be had (${err.message})${saved ? ': using the one from before' : ''}`);
      index = saved; indexAt = saved ? Date.now() - DAY + 3600e3 : 0;
    }
    return index;
  })();
  try { return await indexLoading; } finally { indexLoading = null; }
}

// ---- packs and big elements

const loaded = new Map();   // sha1 -> parsed JSON (the last few)
const loading = new Map();
async function blob(meta, what) {
  if (loaded.has(meta.sha1)) {
    const v = loaded.get(meta.sha1);
    loaded.delete(meta.sha1); loaded.set(meta.sha1, v);   // (most recently used last)
    return v;
  }
  if (loading.has(meta.sha1)) return loading.get(meta.sha1);
  const p = (async () => {
    const dir = path.join(cacheDir, 'osm-tiles');
    const file = path.join(dir, `${meta.sha1}.json.gz`);
    let buf = null;
    try { buf = fs.readFileSync(file); } catch { /* not here yet */ }
    if (!buf) {
      buf = await getBytes(fileUrl(meta), `${meta.sha1}.json.gz`);
      if (crypto.createHash('sha1').update(buf).digest('hex') !== meta.sha1) throw new Error(`map tiles: ${what} came damaged`);
      fs.mkdirSync(dir, { recursive: true });
      fs.writeFileSync(file, buf);
    }
    const j = JSON.parse(zlib.gunzipSync(buf).toString('utf8'));
    loaded.set(meta.sha1, j);
    while (loaded.size > 12) loaded.delete(loaded.keys().next().value);
    return j;
  })();
  loading.set(meta.sha1, p);
  try { return await p; } finally { loading.delete(meta.sha1); }
}
// (packs of tiles from an older index: gone from the cache once the index no longer names them)
export function tidyCache() {
  if (!index || !cacheDir) return;
  const keep = new Set([...Object.values(index.packs), ...Object.values(index.big)].map((m) => `${m.sha1}.json.gz`));
  const dir = path.join(cacheDir, 'osm-tiles');
  try { for (const f of fs.readdirSync(dir)) if (!keep.has(f)) fs.rmSync(path.join(dir, f), { force: true }); } catch { /* none */ }
}

// ---- elements, as Overpass gives them

const TYPES = { n: 'node', w: 'way', r: 'relation' };
function points(g) {
  const out = new Array(g.length / 2);
  let a = 0, b = 0;
  for (let i = 0; i < g.length; i += 2) { a += g[i]; b += g[i + 1]; out[i / 2] = { lat: a / 1e7, lon: b / 1e7 }; }
  return out;
}
const boundsOf = (pts) => {
  let minlat = Infinity, minlon = Infinity, maxlat = -Infinity, maxlon = -Infinity;
  for (const p of pts) { if (p.lat < minlat) minlat = p.lat; if (p.lat > maxlat) maxlat = p.lat; if (p.lon < minlon) minlon = p.lon; if (p.lon > maxlon) maxlon = p.lon; }
  return { minlat, minlon, maxlat, maxlon };
};
function decode([t, id, tags, g]) {
  if (t === 'n') return { type: 'node', id, lat: g[0] / 1e7, lon: g[1] / 1e7, tags };
  if (t === 'w') { const geometry = points(g); return { type: 'way', id, tags, geometry, bounds: boundsOf(geometry) }; }
  const members = g.map(([mt, ref, role, mg]) => (mg ? { type: TYPES[mt], ref, role, geometry: points(mg) } : { type: TYPES[mt], ref, role }));
  return { type: 'relation', id, tags, members, bounds: boundsOf(members.flatMap((m) => m.geometry || [])) };
}
// (as Overpass decides it: a way touches the box if a point is in it or a line crosses it)
function touches(pts, b) {
  const inB = (p) => p.lat >= b.s && p.lat <= b.n && p.lon >= b.w && p.lon <= b.e;
  for (let i = 0; i < pts.length; i++) {
    const p = pts[i];
    if (inB(p)) return true;
    const q = pts[i + 1];
    if (q && segBox(p, q, b)) return true;
  }
  return false;
}
function segBox(p, q, b) {
  if (Math.max(p.lat, q.lat) < b.s || Math.min(p.lat, q.lat) > b.n || Math.max(p.lon, q.lon) < b.w || Math.min(p.lon, q.lon) > b.e) return false;
  // (the box's corners on both sides of the line: it crosses)
  const side = (lat, lon) => Math.sign((q.lon - p.lon) * (lat - p.lat) - (q.lat - p.lat) * (lon - p.lon));
  const s = [side(b.s, b.w), side(b.s, b.e), side(b.n, b.w), side(b.n, b.e)];
  return s.some((x) => x >= 0) && s.some((x) => x <= 0);
}
function inBox(el, b) {
  if (el.type === 'node') return el.lat >= b.s && el.lat <= b.n && el.lon >= b.w && el.lon <= b.e;
  const x = el.bounds;
  if (!x || x.maxlat < b.s || x.minlat > b.n || x.maxlon < b.w || x.minlon > b.e) return false;
  if (el.type === 'way') return touches(el.geometry, b);
  return el.members.some((m) => (m.geometry ? touches(m.geometry, b) : false));
}

// ---- answering

const tileKeys = (b, deg) => {
  const out = [];
  for (let r = Math.floor(b.s / deg); r <= Math.floor(b.n / deg); r++) for (let c = Math.floor(b.w / deg); c <= Math.floor(b.e / deg); c++) out.push(`${r}_${c}`);
  return out;
};
// box: { s, w, n, e } (degrees); match(element) -> bool; opts.center: a middle for ways and
// relations (Overpass's "out center"); opts.anywhere: every element of the tiles the box touches that
// matches, touching the box or not (one asked for by its id); opts.limit: at most so many.
// { elements, date } or null.
export async function fromTiles(box, match, opts = {}) {
  if (!cacheDir) return null;
  const idx = await loadIndex();
  if (!idx) return null;
  const keys = tileKeys(box, idx.tileDeg);
  if (keys.length > 400 || !keys.every((k) => idx.tiles[k])) return null;
  const seen = new Set(), elements = [];
  let date = null;
  for (const k of keys) {
    const pkKey = idx.tiles[k], meta = idx.packs[pkKey];
    if (!meta) return null;
    const pack = await blob(meta, `the map of ${pkKey}`);
    if (!date || pack.date < date) date = pack.date;
    pack.decoded ||= new Map();
    for (const ref of pack.tiles[k] || []) {
      const id = typeof ref === 'string' ? ref : `${pack.elements[ref][0]}${pack.elements[ref][1]}`;
      if (seen.has(id)) continue;
      seen.add(id);
      let el = pack.decoded.get(id);
      if (!el) {
        if (typeof ref === 'string') {
          const bm = idx.big[ref];
          if (!bm) continue;
          el = decode(await blob(bm, ref));
        } else el = decode(pack.elements[ref]);
        pack.decoded.set(id, el);
      }
      if (!match(el) || (!opts.anywhere && !inBox(el, box))) continue;
      elements.push(opts.center && el.bounds ? { ...el, center: { lat: (el.bounds.minlat + el.bounds.maxlat) / 2, lon: (el.bounds.minlon + el.bounds.maxlon) / 2 } } : el);
      if (opts.limit && elements.length >= opts.limit) break;
    }
  }
  return { elements, date };
}

// The golf courses of the regions the tiles were made for ([lat, lon, n|w|r, id, name], as
// lib/world-courses.json.gz): newer than the list that ships with the game ([] when no index)
export async function tileCourses() {
  if (!cacheDir) return [];
  try { return (await loadIndex())?.courses || []; } catch { return []; }
}

// ---- out of date?

const checks = new Map();   // "box|date" -> { at, changed }
export async function changedSince(box, date) {
  if (!date) return true;
  const k = `${[box.s, box.w, box.n, box.e].map((v) => v.toFixed(3)).join(',')}|${date}`;
  const had = checks.get(k);
  if (had && Date.now() - had.at < 15 * 60e3) return had.changed;
  let changed;
  try {
    const res = await fetch(`${OSM_API}/changesets.json?bbox=${box.w},${box.s},${box.e},${box.n}&time=${encodeURIComponent(date)}`, {
      headers: { 'User-Agent': ua }, signal: AbortSignal.timeout(20000),
    });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const sets = (await res.json()).changesets || [];
    // (a changeset reaching over a whole region is a mass edit somewhere else - a bot, an import -
    // that the box only happens to lie inside: not counted)
    changed = sets.some((c) => c.min_lat == null || (c.max_lat - c.min_lat < 1 && c.max_lon - c.min_lon < 1));
  } catch (err) {
    // (couldn't tell: the tiles are a month old at most - used, and said)
    console.warn(`[osm] Couldn't ask OpenStreetMap what changed since the map tiles were made (${err.message}): using the tiles`);
    changed = false;
  }
  checks.set(k, { at: Date.now(), changed });
  return changed;
}
