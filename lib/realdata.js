// Shared access to public real-world data:
//   - OpenStreetMap (Nominatim search, Overpass features)
//   - Elevation: USGS 3DEP 1 m lidar (US), national lidar elsewhere where it's open (lidar.js),
//     falling back to global Terrarium tiles (AWS open data)
// plus helpers to turn OSM geometry into course-space polygons and a heightfield grid.

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import crypto from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { fetchLidar, canadaSide } from './lidar.js';
import { ownTerrain } from './terrainfiles.js';
import { setup as setupTiles, fromTiles, changedSince, tidyCache, tileCourses } from './osmtiles.js';

export const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
// Public map services ask apps to identify themselves; the project homepage (package.json) gives them a contact
const PKG = JSON.parse(fs.readFileSync(path.join(ROOT, 'package.json'), 'utf8'));
export const UA = `BigSplashGolf/${PKG.version} (open-source golf simulator${PKG.homepage ? `; ${PKG.homepage}` : ''})`;
const DATA = process.env.OTG_DATA_DIR || path.join(ROOT, 'data');
const CACHE = path.join(DATA, 'cache');
setupTiles(CACHE, UA);
const PUBLIC_OVERPASS = [
  'https://overpass-api.de/api/interpreter',
  'https://overpass.openstreetmap.fr/api/interpreter',
  'https://overpass.private.coffee/api/interpreter',
  'https://maps.mail.ru/osm/tools/overpass/api/interpreter',
];
// Overpass servers the player adds - their own, or a paid one (what a public server says to use
// once it has blocked a computer): overpass-servers.txt in the helper's data folder (a release:
// Documents/OpenTeeGolf/HelperData), one address a line, # for notes; or OTG_OVERPASS (addresses
// separated by spaces or commas). They're always asked first, before the public ones.
export const OVERPASS_FILE = path.join(DATA, 'overpass-servers.txt');
function ownServers() {
  let text = process.env.OTG_OVERPASS || '';
  try { text += '\n' + fs.readFileSync(OVERPASS_FILE, 'utf8'); } catch { /* none */ }
  const out = [];
  for (const line of text.split(/[\n,]/)) {
    const u = line.replace(/#.*/, '').trim().split(/\s+/)[0];
    if (!u) continue;
    try {
      const url = new URL(/^https?:\/\//i.test(u) ? u : `https://${u}`);
      if (!/\/interpreter\/?$/.test(url.pathname)) url.pathname = url.pathname.replace(/\/?$/, '/api/interpreter').replace(/^\/\//, '/');
      if (!out.includes(url.href)) out.push(url.href);
    } catch { console.warn(`[osm] ${OVERPASS_FILE}: "${u}" isn't a web address`); }
  }
  return out;
}
const OWN_OVERPASS = ownServers();
if (OWN_OVERPASS.length) console.log(`[osm] Your OpenStreetMap servers, asked first: ${OWN_OVERPASS.join(', ')}`);
const OVERPASS = [...OWN_OVERPASS, ...PUBLIC_OVERPASS.filter((u) => !OWN_OVERPASS.includes(u))];
const DEM_3DEP = 'https://elevation.nationalmap.gov/arcgis/rest/services/3DEPElevation/ImageServer/exportImage';
const TERRARIUM = 'https://s3.amazonaws.com/elevation-tiles-prod/terrarium';

export const median = (a) => { const s = [...a].sort((x, y) => x - y); return s[Math.floor(s.length / 2)]; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

export function cachePath(name) {
  fs.mkdirSync(CACHE, { recursive: true });
  return path.join(CACHE, name);
}

// ------------------------------------------------------------------ OpenStreetMap

// Inside withFreshOsm(fn), OpenStreetMap is asked again instead of using saved answers (the new
// answers replace the saved ones). Used when updating a course from OpenStreetMap.
let freshDepth = 0;
export async function withFreshOsm(fn) {
  freshDepth++;
  try { return await fn(); } finally { freshDepth--; }
}

// Requests someone is waiting for (a build, a check, a search) going on now: the world's golf
// courses, gathered in the background, wait for them - the public servers take two at a time
let foreground = 0;
// local: { box: { s, w, n, e }, match(element), center?, limit? } - the same question for the game's
// map tiles (osmtiles.js), which answer it when they cover the box: a build (withFreshOsm) uses them
// unless someone has edited the map there since they were made, then asks Overpass; and when
// Overpass can't be had, the tiles' answer stands (a month old at most) instead of none.
export async function overpass(query, log = () => {}, attempts = 6, local = null) {
  foreground++;
  try {
    if (!local) return await overpassNow(query, log, attempts);
    const cacheFile = osmCacheFile(query);
    if (!freshDepth && fs.existsSync(cacheFile)) return JSON.parse(fs.readFileSync(cacheFile, 'utf8'));
    let t = null;
    try { t = await fromTiles(local.box, local.match, local); } catch (err) { console.warn(`[osm] Map tiles: ${err.message}`); }
    const day = t?.date?.slice(0, 10);
    if (t && !(freshDepth && await changedSince(local.box, t.date))) {
      log(`From the game's map tiles (OpenStreetMap as of ${day})`);
      const out = { elements: t.elements, tiles: t.date };
      fs.writeFileSync(cacheFile, JSON.stringify(out));
      return out;
    }
    if (t) log(`The map here has been edited since ${day}: asking OpenStreetMap for the latest…`);
    try { return await overpassNow(query, log, attempts); } catch (err) {
      if (!t) throw err;
      log(`OpenStreetMap's servers couldn't be asked (${err.message.split(' — ')[0]}): using the map tiles of ${day}`);
      return { elements: t.elements, tiles: t.date };
    }
  } finally { foreground--; }
}
// (keyed by a hash of the whole query: a key from just its end missed changes in the middle)
const osmCacheFile = (query) => cachePath(`osm-${crypto.createHash('sha1').update(query).digest('hex')}.json`);
// The box (degrees) for Overpass's "around:radius,lat,lon"
export const aroundBox = (lat, lon, m) => {
  const dl = m / 111132.92, dn = m / (111412.84 * Math.max(0.05, Math.cos((lat * Math.PI) / 180)));
  return { s: lat - dl, w: lon - dn, n: lat + dl, e: lon + dn };
};
// An OpenStreetMap "s,w,n,e" string as a box
export const boxOf = (str) => { const [s, w, n, e] = String(str).split(',').map(Number); return { s, w, n, e }; };
// The whole of a build, an update, a check or a search, start to end (server.js): the world's
// courses wait, not only between its own requests
export async function withForeground(fn) {
  foreground++;
  try { return await fn(); } finally { foreground--; }
}
// ---- Which Overpass server first. The public ones come and go (today one answers in under a
// second while another gives 502s and a third nothing for minutes), so they're timed with a tiny
// question - all at once, 8 s at most - and asked quickest first (the player's own servers before
// any public one). The order is kept on disk (overpass-servers.json), so the next start begins
// with the last quickest; they're tested again after RANK_MS, and one that fails, or keeps us
// waiting, goes to the back of the line at once.
// A server that says it has banned this computer (overpass-api.de does, for good, to a computer
// that asked it too much) isn't asked again for BAN_MS - asking on only makes it worse.
const RANK_MS = 60 * 60 * 1000;
const BAN_MS = 7 * 24 * 3600 * 1000;
const rankFile = () => cachePath('overpass-servers.json');
let ranked = null;    // { order: [url...], at: ms, times: { host: ms | null }, banned: { host: ms } }
let ranking = null;   // (a test going on now)
const host = (u) => new URL(u).host;
// What OpenStreetMap is being asked right now, for the game to show (server.js: /api/builder/osm)
export const osmNow = { text: '', since: 0 };
const say = (text) => { osmNow.text = text; osmNow.since = Date.now(); };
function savedRank() {
  if (ranked) return ranked;
  try {
    const r = JSON.parse(fs.readFileSync(rankFile(), 'utf8'));
    // (servers added or taken away since: the list as it is now, in the saved order - the player's
    // own first)
    const kept = [...r.order.filter((u) => OVERPASS.includes(u)), ...OVERPASS.filter((u) => !r.order.includes(u))];
    const order = [...kept.filter((u) => OWN_OVERPASS.includes(u)), ...kept.filter((u) => !OWN_OVERPASS.includes(u))];
    ranked = { order, at: +r.at || 0, times: r.times || {}, banned: r.banned || {} };
  } catch { ranked = { order: [...OVERPASS], at: 0, times: {}, banned: {} }; }
  return ranked;
}
function keepRank() { try { fs.writeFileSync(rankFile(), JSON.stringify(ranked)); } catch { /* the order stays for this run */ } }
const isBanned = (u) => Date.now() - (savedRank().banned[host(u)] || 0) < BAN_MS;
// (what a server that won't answer us says: a ban - overpass-api.de - or answering only the apps it
// has approved - overpass.openstreetmap.fr)
const refusal = (text) => (/\bbanned\b/i.test(text || '') ? 'has blocked this computer'
  : /white-?listed/i.test(text || '') ? 'only answers apps it has approved' : '');
function ban(u, why = 'has blocked this computer') {
  const r = savedRank();
  if (!isBanned(u)) console.warn(`[osm] ${host(u)} ${why}: not asked again for a week${OWN_OVERPASS.length ? '' : ` (your own OpenStreetMap server can go in ${OVERPASS_FILE})`}`);
  r.banned[host(u)] = Date.now();
  keepRank();
}
// (the servers to ask, in order: not those that banned us)
const usable = () => savedRank().order.filter((u) => !isBanned(u));
export async function rankServers(log = () => {}, force = false) {
  const r = savedRank();
  if (!force && Date.now() - r.at < RANK_MS) return usable();
  if (ranking) return ranking;
  ranking = (async () => {
    const test = OVERPASS.filter((u) => !isBanned(u));
    const line = `Testing the OpenStreetMap servers for the quickest: ${test.map(host).join(', ')}…`;
    say(line);
    log(line);
    const times = {};
    await Promise.all(test.map(async (u) => {
      const t0 = Date.now();
      try {
        const res = await fetch(u, {
          method: 'POST', headers: { 'User-Agent': UA, 'Content-Type': 'application/x-www-form-urlencoded' },
          body: 'data=' + encodeURIComponent('[out:json][timeout:5];node(1);out ids;'), signal: AbortSignal.timeout(8000),
        });
        const text = await res.text();
        const no = refusal(text);
        if (no) { ban(u, no); times[host(u)] = null; return; }
        const j = JSON.parse(text);
        times[host(u)] = res.ok && Array.isArray(j.elements) ? Date.now() - t0 : null;
      } catch { times[host(u)] = null; }
    }));
    const t = (u) => times[host(u)] ?? Infinity;
    // (the player's own that answered first, then the rest quickest first)
    const key = (u) => (OWN_OVERPASS.includes(u) && Number.isFinite(t(u)) ? -1e9 : 0) + t(u);
    ranked = { ...savedRank(), order: [...OVERPASS].sort((a, b) => key(a) - key(b)), at: Date.now(), times };
    keepRank();
    const live = usable();
    const ok = live.filter((u) => Number.isFinite(t(u))), down = live.filter((u) => !Number.isFinite(t(u)));
    const blocked = OVERPASS.filter(isBanned);
    const done = (ok.length
      ? `Quickest OpenStreetMap server: ${host(ok[0])} (${t(ok[0])} ms)${ok.length > 1 ? `, then ${ok.slice(1).map(host).join(', ')}` : ''}${down.length ? `; not answering: ${down.map(host).join(', ')}` : ''}`
      : 'None of the OpenStreetMap servers answered the test: trying them anyway')
      + (blocked.length ? `; refusing this computer: ${blocked.map(host).join(', ')}` : '');
    console.log(`[osm] ${done}`);
    log(done);
    return live;
  })();
  try { return await ranking; } finally { ranking = null; }
}
// (a server that failed or kept us waiting: to the back of the line until the next test)
function demote(u) {
  const r = savedRank();
  r.order = [...r.order.filter((x) => x !== u), u];
  r.times[host(u)] = null;
  keepRank();
}
// One question to OpenStreetMap at a time, from the whole helper: the public servers give each
// computer two slots, and the building, cart path, car park and road downloads all asking at
// once (and asking the next server the moment one was busy) is what gets a computer banned
let overpassLine = Promise.resolve();
function inTurn(fn) {
  const run = overpassLine.then(fn, fn);
  overpassLine = run.then(() => {}, () => {});
  return run;
}

async function overpassNow(query, log, attempts) {
  // Responses are cached so repeated checks/builds don't hit the servers again.
  const cacheFile = osmCacheFile(query);
  const cached = () => (!freshDepth && fs.existsSync(cacheFile) ? JSON.parse(fs.readFileSync(cacheFile, 'utf8')) : null);
  const have = cached();
  if (have) return have;
  if (osmQueued) log('Waiting for the other OpenStreetMap downloads (one at a time)…');
  osmQueued++;
  try {
    return await inTurn(async () => {
      // (the same question may have been answered while it waited)
      const now = cached();
      if (now) return now;
      return await askServers(query, cacheFile, log, attempts);
    });
  } finally { osmQueued--; }
}
let osmQueued = 0;
async function askServers(query, cacheFile, log, attempts) {
  // The public Overpass servers are busy at times: the quickest first, then the next
  await rankServers(log);
  let last;
  try {
  for (let attempt = 1; attempt <= attempts; attempt++) {
    const order = usable();
    if (!order.length) {
      throw new Error(`every OpenStreetMap server refuses this computer — your own server, or a paid one, can go in ${OVERPASS_FILE}`);
    }
    const server = order[0];
    // (what it's waiting on, so the wait can be seen: a busy server can take up to 100 s to answer)
    const asking = `Asking OpenStreetMap server ${host(server)} (try ${attempt} of ${attempts})`;
    say(`${asking}…`);
    log(`${asking}; a busy server can take up to a minute and a half…`);
    const t0 = Date.now();
    try {
      const res = await fetch(server, {
        method: 'POST',
        headers: { 'User-Agent': UA, 'Content-Type': 'application/x-www-form-urlencoded' },
        body: 'data=' + encodeURIComponent(query),
        signal: AbortSignal.timeout(100000),
      });
      const text = await res.text();
      const no = refusal(text);
      if (no) { ban(server, no); throw Object.assign(new Error(`${host(server)} ${no}`), { refused: true }); }
      if (!res.ok) {
        // Servers answer overload with an HTML page; keep the message short and readable
        const busy = [429, 502, 503, 504].includes(res.status);
        throw new Error(busy ? `OpenStreetMap server busy (${res.status})` : `OpenStreetMap request failed (${res.status})`);
      }
      const json = JSON.parse(text);
      if (json.remark && /error/i.test(json.remark)) throw new Error(`Overpass: ${json.remark}`);
      fs.writeFileSync(cacheFile, text);
      // (it answered, but slowly - over half a minute: the others first next time)
      if (Date.now() - t0 > 30000) demote(server);
      return json;
    } catch (err) {
      last = err;
      if (err.refused) { if (!usable().length) break; }
      else demote(server);
      const next = usable();
      if (attempt < attempts && next.length) log(`${host(server)}: ${err.message.split('\n')[0].slice(0, 70)} — trying ${host(next[0])} (attempt ${attempt + 1} of ${attempts})…`);
      // (straight on to the next server; a pause once they've all been tried, longer each round)
      if (attempt < attempts) await sleep(attempt % Math.max(1, next.length) === 0 ? attempt * 5000 : 1000);
    }
  }
  } finally { say(''); }
  if (!usable().length) throw new Error(`Every OpenStreetMap server refuses this computer. Your own Overpass server, or a paid one, can go in ${OVERPASS_FILE}.`);
  throw new Error(`${last.message.split('\n')[0]} — the public OpenStreetMap servers are overloaded. Please try again in a few minutes.`);
}

// Typo-tolerant search over OpenStreetMap golf courses (Photon by Komoot)
async function photonSearch(q) {
  const url = `https://photon.komoot.io/api/?limit=15&osm_tag=leisure:golf_course&q=${encodeURIComponent(q)}`;
  const res = await fetch(url, { headers: { 'User-Agent': UA } });
  if (!res.ok) throw new Error(`Photon search failed (${res.status})`);
  const body = await res.json();
  return (body.features || []).map((f) => {
    const p = f.properties;
    return {
      name: p.name || 'Unnamed golf course',
      location: [p.city || p.district, p.county, p.state, p.country].filter(Boolean).filter((v, i, a) => a.indexOf(v) === i).join(', '),
      lat: f.geometry.coordinates[1],
      lon: f.geometry.coordinates[0],
      osmType: { N: 'node', W: 'way', R: 'relation' }[p.osm_type] || p.osm_type,
      osmId: p.osm_id,
    };
  });
}

let lastNominatim = 0;
// Search OpenStreetMap for golf courses by name: Photon (tolerates typos), then Nominatim
// (exact names), then golf courses near whatever place the name matched.
// Where a spot is, as "town, county, state, country" (Photon), for a course picked on the map
export async function placeName(lat, lon) {
  const res = await fetch(`https://photon.komoot.io/reverse?lat=${lat}&lon=${lon}&limit=1`, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(15000) });
  if (!res.ok) return '';
  const p = (await res.json()).features?.[0]?.properties || {};
  return [p.city || p.town || p.village || p.district, p.county, p.state, p.country].filter(Boolean).filter((v, i, a) => a.indexOf(v) === i).join(', ');
}

// Every golf course mapped in OpenStreetMap, for the builder's map: [lat, lon, type (n/w/r), id,
// name] each. The whole world in one request is too much for the public servers, so it's
// gathered a tile at a time (15 by 30 degrees; a tile the server can't manage is split in four),
// in the background, the most golf-dense latitudes first. Each tile is kept for a month. The map
// asks for what's new since it last asked (from: how many it has), so courses appear tile by tile.
// A snapshot of the whole list ships with the game (lib/world-courses.json.gz, made by
// scripts/world-courses.js before each release): the map shows that. Only the script walks the
// tiles: every player's helper walking the world (over a hundred of the heaviest questions there
// are, on every new install) got players' computers banned from the public servers.
const WORLD_DAYS = 30;
export const WORLD_SNAPSHOT = path.join(ROOT, 'lib', 'world-courses.json.gz');
// A course's name from its OpenStreetMap tags: its name, or failing that the other names mappers
// use (official, local, English, alternative, short), or who runs it ('' when none)
export function courseName(tags = {}) {
  return tags.name || tags['name:en'] || tags.official_name || tags.loc_name || tags.alt_name || tags.short_name || tags.operator || tags.brand || '';
}
const world = { rows: [], ids: new Set(), done: false, tiles: 0, tilesDone: 0, running: null, seeded: 0, snapshot: null };
function seedWorld() {
  if (world.seeded || world.rows.length) return;
  try {
    const snap = JSON.parse(zlib.gunzipSync(fs.readFileSync(WORLD_SNAPSHOT)).toString('utf8'));
    for (const r of snap.rows || []) if (!world.ids.has(r[3])) { world.ids.add(r[3]); world.rows.push(r); }
    world.seeded = world.rows.length;
    world.snapshot = snap.made || null;
  } catch { /* none: gathered from scratch */ }
}
function worldTiles() {
  const out = [];
  for (let s = -60; s < 75; s += 15) for (let w = -180; w < 180; w += 30) out.push([s, w, s + 15, w + 30]);
  // (the latitudes with most courses first: North America, Europe, Japan, then the rest)
  const rank = (s) => (s >= 30 && s < 60 ? 0 : s >= 15 && s < 30 ? 1 : s >= -45 && s < -15 ? 2 : 3);
  return out.sort((a, b) => rank(a[0]) - rank(b[0]));
}
async function worldTile([s, w, n, e], depth = 0) {
  const file = cachePath(`world-${s}_${w}_${n}_${e}.json`);
  try { if (Date.now() - fs.statSync(file).mtimeMs < WORLD_DAYS * 864e5) return JSON.parse(fs.readFileSync(file, 'utf8')); } catch { /* not saved yet */ }
  const query = `[out:json][timeout:180];nwr["leisure"="golf_course"](${s},${w},${n},${e});out center tags;`;
  let last;
  for (let attempt = 0; attempt < 3; attempt++) {
    try {
      const res = await fetch(OVERPASS[attempt % OVERPASS.length], {
        method: 'POST', headers: { 'User-Agent': UA, 'Content-Type': 'application/x-www-form-urlencoded' },
        body: 'data=' + encodeURIComponent(query), signal: AbortSignal.timeout(200000),
      });
      if (!res.ok) throw new Error(`OpenStreetMap request failed (${res.status})`);
      const json = await res.json();
      if (json.remark && /error|timed out|runtime/i.test(json.remark)) throw new Error(json.remark);
      const rows = [];
      for (const el of json.elements || []) {
        const c = el.center || el;
        if (Number.isFinite(c.lat)) rows.push([Math.round(c.lat * 1e4) / 1e4, Math.round(c.lon * 1e4) / 1e4, el.type[0], el.id, courseName(el.tags)]);
      }
      fs.writeFileSync(file, JSON.stringify(rows));
      return rows;
    } catch (err) { last = err; await sleep(4000 * (attempt + 1)); }
  }
  // (too big for the server: the four quarters, one at a time)
  if (depth < 2) {
    const ms = (s + n) / 2, mw = (w + e) / 2, rows = [];
    for (const q of [[s, w, ms, mw], [s, mw, ms, e], [ms, w, n, mw], [ms, mw, n, e]]) rows.push(...await worldTile(q, depth + 1));
    fs.writeFileSync(file, JSON.stringify(rows));
    return rows;
  }
  throw last;
}
let walkWorld = false;
// Where the list of the world's courses has a course: [lat, lon], or null
export function courseSpot(type, id) {
  seedWorld();
  const r = world.rows.find((x) => x[3] === id && x[2] === type[0]);
  return r ? [r[0], r[1]] : null;
}
// (the same from the map tiles' list: courses mapped since the game's list was made)
async function tileSpot(type, id) {
  const r = (await tileCourses()).find((x) => x[3] === id && x[2] === type[0]);
  return r ? [r[0], r[1]] : null;
}
// The map tiles' courses added to the world's (once their index is had): what's been mapped since
// the list that ships with the game was made, without walking the world
let tileCoursesAdded = false;
function addTileCourses() {
  if (tileCoursesAdded) return;
  tileCoursesAdded = true;
  tileCourses().then((rows) => {
    let n = 0;
    for (const r of rows) if (!world.ids.has(r[3])) { world.ids.add(r[3]); world.rows.push(r); n++; }
    if (n) console.log(`[world] ${n} golf courses added from the map tiles (mapped since the game's list was made)`);
    tidyCache();
  }).catch(() => {});
}
export function worldCourses(from = 0) {
  seedWorld();
  if (!walkWorld) addTileCourses();
  if (!walkWorld) world.done = true;
  if (!world.running && !world.done) {
    const tiles = worldTiles();
    world.tiles = tiles.length;
    world.running = (async () => {
      for (const t of tiles) {
        try {
          // (after anything someone is waiting for: a course being built or checked, a search)
        while (foreground > 0) await sleep(2000);
        for (const r of await worldTile(t)) if (!world.ids.has(r[3])) { world.ids.add(r[3]); world.rows.push(r); }
        } catch (err) { console.warn(`[world] tile ${t.join(',')}: ${err.message}`); }
        world.tilesDone++;
      }
      world.done = true;
      world.running = null;
    })();
    world.walk = world.running;
  }
  return { courses: world.rows.slice(from), total: world.rows.length, done: world.done, progress: world.tiles ? world.tilesDone / world.tiles : 0,
    seeded: world.seeded, snapshot: world.snapshot };
}

// The whole walk done (for scripts/world-courses.js): every tile fresh, the rows
export async function worldCoursesAll(log = () => {}) {
  walkWorld = true;
  world.done = false;
  worldCourses(0);
  while (!world.done) { log(`${world.tilesDone}/${world.tiles} tiles, ${world.rows.length} courses`); await sleep(5000); }
  return world.rows;
}

export async function searchCourses(q) {
  const errors = [];
  const attempt = async (fn) => { try { return await fn(); } catch (err) { errors.push(err); return []; } };
  const run = async (text) => {
    const wait = lastNominatim + 1100 - Date.now();
    if (wait > 0) await sleep(wait);
    lastNominatim = Date.now();
    const url = `https://nominatim.openstreetmap.org/search?format=jsonv2&limit=20&q=${encodeURIComponent(text)}`;
    const res = await fetch(url, { headers: { 'User-Agent': UA, 'Accept-Language': 'en' } });
    if (!res.ok) throw new Error(`OpenStreetMap search failed (${res.status})`);
    return res.json();
  };
  const isCourse = (r) => r.type === 'golf_course' || (r.category === 'leisure' && /golf/i.test(r.type));
  const toResult = (r) => ({
    name: r.name || r.display_name.split(',')[0],
    location: r.display_name.split(',').slice(1).map((s) => s.trim()).filter(Boolean).slice(-4).join(', '),
    lat: +r.lat,
    lon: +r.lon,
    osmType: r.osm_type,
    osmId: r.osm_id,
  });
  let out = await attempt(() => photonSearch(q));
  let raw = await attempt(() => run(q));
  let results = raw.filter(isCourse);
  if (!results.length && !out.length && !/golf/i.test(q)) {
    const more = await attempt(() => run(`${q} golf`));
    raw = raw.concat(more);
    results = more.filter(isCourse);
  }
  out = out.concat(results.map(toResult));
  if (!out.length && raw.length) {
    // The name matched something else (a clubhouse, restaurant, town…): look for course areas around it.
    const near = [];
    for (const r of raw.slice(0, 3)) {
      const a = await attempt(() => overpass(`[out:json][timeout:30];nwr["leisure"="golf_course"](around:2500,${r.lat},${r.lon});out tags center;`, () => {}, 2,
        { box: aroundBox(+r.lat, +r.lon, 2500), center: true, match: (x) => x.tags.leisure === 'golf_course' }));
      for (const e of a.elements || []) {
        const c = e.center || { lat: e.lat, lon: e.lon };
        near.push({
          name: courseName(e.tags) || 'Unnamed golf course',
          location: `near ${r.display_name.split(',').slice(0, 3).map((s) => s.trim()).join(', ')}`,
          lat: c.lat, lon: c.lon, osmType: e.type, osmId: e.id,
        });
      }
    }
    // Best name match first
    const words = q.toLowerCase().split(/\s+/).filter((w) => w.length > 2);
    const score = (n) => words.filter((w) => n.toLowerCase().includes(w)).length;
    out = near.sort((a, b) => score(b.name) - score(a.name));
  }
  if (!out.length && errors.length) {
    throw new Error('The OpenStreetMap search services are busy or unreachable right now. Please try again in a minute.');
  }
  const seen = new Set();
  return out.filter((r) => !seen.has(`${r.osmType}${r.osmId}`) && seen.add(`${r.osmType}${r.osmId}`));
}

// ---- Fallback: the main OpenStreetMap API (used when every Overpass server is down)

const OSM_API = 'https://api.openstreetmap.org/api/0.6';
async function osmApi(pathQuery) {
  const cacheFile = cachePath(`osmapi-${Buffer.from(pathQuery).toString('base64url').slice(-60)}.json`);
  if (fs.existsSync(cacheFile)) return JSON.parse(fs.readFileSync(cacheFile, 'utf8'));
  const res = await fetch(`${OSM_API}${pathQuery}`, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(120000) });
  const text = await res.text();
  if (res.status === 400 && /too many nodes|limit/i.test(text)) throw new Error('This area has too much map data to download directly from OpenStreetMap');
  if (!res.ok) throw new Error(`OpenStreetMap API request failed (${res.status})`);
  fs.writeFileSync(cacheFile, text);
  return JSON.parse(text);
}

// Turn raw API data (ways reference node ids) into Overpass "out geom" style elements
function assembleGeometry(elements) {
  const nodes = new Map(), ways = new Map();
  for (const e of elements) {
    if (e.type === 'node') nodes.set(e.id, e);
    else if (e.type === 'way') ways.set(e.id, e);
  }
  const geom = (w) => w.nodes.map((id) => nodes.get(id)).filter(Boolean).map((n) => ({ lat: n.lat, lon: n.lon }));
  const bbox = (pts) => pts.length ? {
    minlat: Math.min(...pts.map((p) => p.lat)), maxlat: Math.max(...pts.map((p) => p.lat)),
    minlon: Math.min(...pts.map((p) => p.lon)), maxlon: Math.max(...pts.map((p) => p.lon)),
  } : null;
  const out = [];
  for (const e of elements) {
    if (e.type === 'node' && e.tags) out.push({ type: 'node', id: e.id, lat: e.lat, lon: e.lon, tags: e.tags });
    else if (e.type === 'way') { const g = geom(e); out.push({ type: 'way', id: e.id, tags: e.tags || {}, geometry: g, bounds: bbox(g) }); }
    else if (e.type === 'relation') {
      const members = e.members.map((m) => (m.type === 'way' && ways.has(m.ref)
        ? { type: 'way', ref: m.ref, role: m.role, geometry: geom(ways.get(m.ref)) }
        : { type: m.type, ref: m.ref, role: m.role }));
      out.push({ type: 'relation', id: e.id, tags: e.tags || {}, members, bounds: bbox(members.flatMap((m) => m.geometry || [])) });
    }
  }
  return out;
}

export const osmApiMap = async (b) => ({ elements: assembleGeometry((await osmApi(`/map.json?bbox=${b.minlon},${b.minlat},${b.maxlon},${b.maxlat}`)).elements) });

// The course element itself (boundary + tags), with geometry
export async function fetchCourseElement(osmType, osmId, log) {
  const t = { way: 'way', relation: 'relation', node: 'node', w: 'way', r: 'relation', n: 'node' }[osmType];
  if (!t) throw new Error(`Unknown OSM type ${osmType}`);
  let r;
  try {
    // (the game's map tiles have it if the list of the world's courses says where it is)
    const spot = courseSpot(t, +osmId) || await tileSpot(t, +osmId);
    r = await overpass(`[out:json][timeout:60];${t}(${+osmId});out geom;`, log, 2,
      spot && { box: aroundBox(spot[0], spot[1], 100), anywhere: true, match: (x) => x.type === t && x.id === +osmId });
  } catch {
    log('Query servers are down — using the main OpenStreetMap API instead…');
    const raw = await osmApi(t === 'node' ? `/node/${+osmId}.json` : `/${t}/${+osmId}/full.json`);
    r = { elements: assembleGeometry(raw.elements).filter((e) => e.type === t && e.id === +osmId) };
  }
  if (!r.elements.length) throw new Error('That course no longer exists in OpenStreetMap');
  let el = r.elements[0];
  if (t === 'node') {
    // A point only: look for a mapped course area around it
    const near = { minlat: el.lat - 0.012, maxlat: el.lat + 0.012, minlon: el.lon - 0.015, maxlon: el.lon + 0.015 };
    const a = await overpass(`[out:json][timeout:60];nwr["leisure"="golf_course"](around:1500,${el.lat},${el.lon});out geom;`, log, 2,
      { box: aroundBox(el.lat, el.lon, 1500), match: (x) => x.tags.leisure === 'golf_course' })
      .catch(() => osmApiMap(near).then((m) => ({ elements: m.elements.filter((e) => e.tags?.leisure === 'golf_course') })));
    const area = a.elements.filter((e) => e.bounds).sort((x, y) => dist2ll(x, el) - dist2ll(y, el))[0];
    if (area) el = { ...area, tags: { ...area.tags, ...el.tags } };
    else el = { ...el, bounds: { minlat: el.lat - 0.008, maxlat: el.lat + 0.008, minlon: el.lon - 0.01, maxlon: el.lon + 0.01 } };
  }
  return el;
}
const dist2ll = (e, p) => {
  const c = e.bounds ? [(e.bounds.minlat + e.bounds.maxlat) / 2, (e.bounds.minlon + e.bounds.maxlon) / 2] : [e.lat, e.lon];
  return (c[0] - p.lat) ** 2 + (c[1] - p.lon) ** 2;
};

// Every golf feature, water body and tree inside the course's bounding box
// (withCourses: the golf course areas in it too - a box the player drew can take in a neighbour)
export const AREA_PAD = 0.004;
export async function fetchCourseFeatures(bounds, log, pad = AREA_PAD, withCourses = false) {
  const b = { minlat: bounds.minlat - pad, minlon: bounds.minlon - pad, maxlat: bounds.maxlat + pad, maxlon: bounds.maxlon + pad };
  const box = `${b.minlat},${b.minlon},${b.maxlat},${b.maxlon}`;
  try {
    return await overpass(`[out:json][timeout:90];(
  nwr["golf"](${box});${withCourses ? `
  nwr["leisure"="golf_course"](${box});` : ''}
  nwr["natural"~"^(water|wood|tree_row)$"](${box});
  nwr["landuse"~"^(forest|reservoir|basin)$"](${box});
  way["waterway"~"^(river|stream|canal|ditch|drain|riverbank)$"](${box});
  nwr["natural"="tree"](${box});
);out geom;`, log, 3, {
      box: { s: b.minlat, w: b.minlon, n: b.maxlat, e: b.maxlon },
      match: (x) => x.tags.golf != null || (withCourses && x.tags.leisure === 'golf_course')
        || /^(water|wood|tree_row|tree)$/.test(x.tags.natural || '') || /^(forest|reservoir|basin)$/.test(x.tags.landuse || '')
        || (x.type === 'way' && /^(river|stream|canal|ditch|drain|riverbank)$/.test(x.tags.waterway || '')),
    });
  } catch {
    log('Query servers are down — downloading the area from the main OpenStreetMap API instead…');
    // (the main site takes only so much at once: a big box drawn in the builder waits for the query servers)
    return osmApiMap(b).catch((err) => {
      throw withCourses && /too much map data/.test(err.message)
        ? new Error('OpenStreetMap\'s query servers are busy and the box is too big for its main site: try again in a minute, or make the box smaller')
        : err;
    });
  }
}

// Local metric frame (x = east, z = north, meters) around a point
export function localFrame(lat0, lon0) {
  const mLat = 111132.92 - 559.82 * Math.cos((2 * lat0 * Math.PI) / 180);
  const mLon = 111412.84 * Math.cos((lat0 * Math.PI) / 180);
  return {
    lat0, lon0, mLat, mLon,
    toEN: (lat, lon) => [(lon - lon0) * mLon, (lat - lat0) * mLat],
    toLL: ([e, n]) => [lat0 + n / mLat, lon0 + e / mLon],
  };
}

export function rings(e) {
  if (e.type === 'way' && e.geometry) return [{ role: 'outer', pts: e.geometry }];
  if (e.type === 'relation') return e.members.filter((m) => m.geometry).map((m) => ({ role: m.role || 'outer', pts: m.geometry }));
  return [];
}

// Join open member ways of multipolygons into closed rings
export function closeRings(parts) {
  const out = [], open = parts.filter((p) => p.pts.length > 1).map((p) => ({ ...p, pts: [...p.pts] }));
  const same = (a, b) => a.lat === b.lat && a.lon === b.lon;
  while (open.length) {
    const cur = open.shift();
    let grew = true;
    while (!same(cur.pts[0], cur.pts[cur.pts.length - 1]) && grew) {
      grew = false;
      for (let i = 0; i < open.length; i++) {
        const o = open[i].pts, end = cur.pts[cur.pts.length - 1];
        if (same(end, o[0])) cur.pts.push(...o.slice(1));
        else if (same(end, o[o.length - 1])) cur.pts.push(...[...o].reverse().slice(1));
        else continue;
        open.splice(i, 1); grew = true; break;
      }
    }
    out.push(cur);
  }
  return out;
}

export function featureKind(t) {
  if (t.golf === 'green') return 'green';
  if (t.golf === 'fairway') return 'fairway';
  if (t.golf === 'bunker') return 'bunker';
  if (t.golf === 'tee') return 'tee';
  if (t.golf === 'water_hazard' || t.golf === 'lateral_water_hazard' || t.natural === 'water') return 'water';
  if (t.waterway === 'riverbank' || t.landuse === 'reservoir' || t.landuse === 'basin') return 'water';
  if (t.golf === 'rough') return 'rough';
  if (t.natural === 'wood' || t.landuse === 'forest') return 'woods';
  return null;
}

// OSM elements -> polygons in course space. toCourse maps [east, north] -> [x, z].
export function convertFeatures(osm, frame, toCourse = (p) => p) {
  const r2 = (v) => Math.round(v * 100) / 100;
  const conv = (pts) => pts.map((p) => toCourse(frame.toEN(p.lat, p.lon)).map(r2));
  const features = { green: [], fairway: [], bunker: [], tee: [], water: [], rough: [], woods: [] };
  const trees = [], treeRows = [], waterLines = [];
  for (const e of osm.elements) {
    const t = e.tags || {};
    // Rivers, streams and ditches mapped as a centre line (in the direction of flow); the builder
    // turns them into water ribbons. Culverts and underground stretches aren't seen.
    if (/^(river|stream|canal|ditch|drain)$/.test(t.waterway || '') && e.geometry?.length >= 2) {
      if (t.tunnel && t.tunnel !== 'no') continue;
      if (t.location === 'underground' || t.covered === 'yes') continue;
      const w = parseFloat(String(t.width || '').replace(',', '.'));
      const width = Number.isFinite(w) && w > 0.5 && w < 200 ? w : { river: 12, canal: 8, stream: t.name ? 3 : 2, ditch: 2, drain: 2 }[t.waterway];   // (a stream with no name: a small feeder)
      waterLines.push({ pts: conv(e.geometry), width, kind: t.waterway });
      continue;
    }
    if (t.natural === 'tree' && e.type === 'node') {
      // [x, z] plus, when mapped, [height m, crown diameter m, 'n' needle-leaved / 'b' broadleaved]
      const p = toCourse(frame.toEN(e.lat, e.lon)).map(r2);
      const num = (v) => { const n = parseFloat(String(v ?? '').replace(',', '.')); return Number.isFinite(n) && n > 0 && n < 120 ? r2(n) : null; };
      const h = num(t.height), c = num(t.diameter_crown), leaf = t.leaf_type === 'needleleaved' ? 'n' : t.leaf_type === 'broadleaved' ? 'b' : null;
      trees.push(h || c || leaf ? [...p, h, c, leaf] : p);
      continue;
    }
    if (t.natural === 'tree_row' && e.geometry) { treeRows.push(conv(e.geometry)); continue; }
    const k = featureKind(t);
    if (!k) continue;
    for (const r of closeRings(rings(e))) {
      if (r.pts.length < 4) continue;
      const f = { hole: r.role !== 'outer', pts: conv(r.pts) };
      // Flowing water (its surface follows the banks downhill rather than lying flat)
      if (k === 'water' && (t.waterway === 'riverbank' || /^(river|stream|canal|stream_pool|rapids|ditch|drain)$/.test(t.water || ''))) f.flow = true;
      features[k].push(f);
    }
  }
  return { features, trees, treeRows, waterLines };
}

// ------------------------------------------------------------------ elevation

// Returns { sample(lat, lon) -> meters | NaN, source }
// The player's own terrain files first (lib/terrainfiles.js), where they cover the area; the rest downloaded.
export async function fetchElevation(want, log = () => {}) {
  const own = await ownTerrain(want, log);
  if (own && own.coverage > 0.98) return own;
  const rest = await fetchPublicElevation(want, log);
  if (!own) return rest;
  // Past the files' edge, the downloaded heights (moved to match the files'), the two mixed over the
  // last 30 m inside the edge so there's no step; small gaps inside (ponds, ditches) are left to be
  // filled from the heights around them
  const shift = matchShift(own, rest, want), FEATHER = 30;
  const ring = ringOf(want, 30);
  const sample = (lat, lon) => {
    const v = own.sample(lat, lon);
    if (Number.isFinite(v)) {
      const e = own.inside(lat, lon);
      if (e >= FEATHER) return v;
      const o = rest.sample(lat, lon) + shift;
      if (!Number.isFinite(o)) return v;
      const t = Math.max(0, e / FEATHER), s = t * t * (3 - 2 * t);
      return o + (v - o) * s;
    }
    if (ring.some(([a, b]) => Number.isFinite(own.sample(lat + a, lon + b)))) return NaN;
    return rest.sample(lat, lon) + shift;
  };
  return { ...own, sample, source: `${own.source}; elsewhere ${rest.source}` };
}

// How far one source's heights sit above another's over an area (the median, on a 31 × 31 lattice)
function matchShift(a, b, want) {
  const diffs = [];
  for (let j = 0; j <= 30; j++) for (let i = 0; i <= 30; i++) {
    const lat = want.minLat + (j / 30) * (want.maxLat - want.minLat), lon = want.minLon + (i / 30) * (want.maxLon - want.minLon);
    const p = a.sample(lat, lon), q = b.sample(lat, lon);
    if (Number.isFinite(p) && Number.isFinite(q)) diffs.push(p - q);
  }
  return diffs.length ? median(diffs) : 0;
}
// Eight spots r metres round a point, as [dLat, dLon]
function ringOf(want, r) {
  const dLat = r / 111132.92, dLon = r / (111412.84 * Math.cos(((want.minLat + want.maxLat) / 2) * Math.PI / 180));
  return Array.from({ length: 8 }, (_, k) => [Math.sin((k * Math.PI) / 4) * dLat, Math.cos((k * Math.PI) / 4) * dLon]);
}

async function fetchPublicElevation(want, log) {
  // The USGS service answers for Canada too, but only with coarse heights (10-30 m) that look like
  // its lidar: so it isn't asked there, and near the border only where Canada's lidar runs out
  const side = canadaSide((want.minLat + want.maxLat) / 2, (want.minLon + want.maxLon) / 2);
  let lidar = side === 'out' ? null : await fetchLidar(want, log);
  if (lidar?.coverage > 0.98) return lidar;
  let usgs = null;
  if (side !== 'in') {
    try { usgs = await fetch3dep(want, log); }
    catch (err) { log(`USGS lidar unavailable (${err.message.slice(0, 80)}); trying other sources`); }
    if (usgs && !lidar) return usgs;
  }
  if (side === 'out') lidar = await fetchLidar(want, log);
  if (!lidar) return fetchTerrarium(want, log);
  if (lidar.coverage > 0.98) return lidar;
  // Survey missing over part of the area: the global tiles (or USGS heights) there (moved to match the lidar),
  // but only away from the survey's edge - small gaps (ponds, ditches) are left to be filled
  // from the lidar around them
  const global = usgs || await fetchTerrarium(want, log);
  const shift = matchShift(lidar, global, want);
  const ring = ringOf(want, 30);
  const sample = (lat, lon) => {
    const v = lidar.sample(lat, lon);
    if (Number.isFinite(v)) return v;
    if (ring.some(([a, b]) => Number.isFinite(lidar.sample(lat + a, lon + b)))) return NaN;
    return global.sample(lat, lon) + shift;
  };
  log(`${Math.round(lidar.coverage * 100)}% of the area has lidar; the rest from ${usgs ? 'USGS' : 'global'} elevation`);
  return { ...lidar, sample, source: `${lidar.source}; elsewhere ${global.source}` };
}

async function fetch3dep(want, log) {
  // Only worth trying inside the US (incl. Alaska/Hawaii/territories roughly)
  const inUS = want.minLon > -180 && want.maxLon < -60 && want.minLat > 15 && want.maxLat < 72;
  if (!inUS) return null;
  const mLat = 111132.92;
  // The image service uses square pixels in degrees and widens the extent to fit, so ask with
  // square pixels (~1 m north-south) and then use the extent it reports back.
  const px = 1 / mLat;
  const W = Math.min(8000, Math.ceil((want.maxLon - want.minLon) / px));
  const H = Math.min(8000, Math.ceil((want.maxLat - want.minLat) / px));
  log(`Downloading USGS lidar elevation (${W}×${H}, ~1 m)…`);
  const url = `${DEM_3DEP}?bbox=${want.minLon},${want.minLat},${want.maxLon},${want.maxLat}&bboxSR=4326&imageSR=4326` +
    `&size=${W},${H}&format=bsq&pixelType=F32&interpolation=RSP_BilinearInterpolation&f=json`;
  // f=json reports the extent; the identical request with f=image returns the pixels.
  const meta = await (await fetch(url, { headers: { 'User-Agent': UA } })).json();
  if (!meta.extent || meta.width !== W || meta.height !== H) throw new Error('unexpected response');
  const dem = { minLat: meta.extent.ymin, maxLat: meta.extent.ymax, minLon: meta.extent.xmin, maxLon: meta.extent.xmax };
  const res = await fetch(url.replace(/f=json$/, 'f=image'), { headers: { 'User-Agent': UA } });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  // (read as it arrives, reporting how much has come: W × H 4-byte heights in all)
  const parts = [];
  let got = 0, shown = 0;
  for await (const chunk of res.body) {
    parts.push(chunk); got += chunk.length;
    if (Date.now() - shown > 400) { shown = Date.now(); log('', { step: 'elevation', at: got, total: W * H * 4, unit: 'bytes' }); }
  }
  const raw = Buffer.concat(parts);
  if (raw.length < W * H * 4) throw new Error('short response');
  const elev = new Float32Array(raw.buffer.slice(raw.byteOffset, raw.byteOffset + W * H * 4));
  let bad = 0;
  for (let i = 0; i < elev.length; i += 97) if (!(Number.isFinite(elev[i]) && elev[i] > -1000)) bad++;
  if (bad / (elev.length / 97) > 0.2) throw new Error('no lidar coverage here');
  const sample = (lat, lon) => {
    // Row 0 is the north edge; pixel centers
    const fx = ((lon - dem.minLon) / (dem.maxLon - dem.minLon)) * W - 0.5;
    const fy = ((dem.maxLat - lat) / (dem.maxLat - dem.minLat)) * H - 0.5;
    const i = Math.max(0, Math.min(W - 2, Math.floor(fx))), j = Math.max(0, Math.min(H - 2, Math.floor(fy)));
    const u = Math.max(0, Math.min(1, fx - i)), v = Math.max(0, Math.min(1, fy - j));
    const k = j * W + i, a = elev[k], b = elev[k + 1], c = elev[k + W], d = elev[k + W + 1];
    if (![a, b, c, d].every((x) => Number.isFinite(x) && x > -1000)) return NaN;
    return a * (1 - u) * (1 - v) + b * u * (1 - v) + c * (1 - u) * v + d * u * v;
  };
  return { sample, source: 'USGS 3D Elevation Program (3DEP) 1 m lidar, public domain', resolution: 1 };
}

// Global fallback: Terrarium-encoded elevation tiles (AWS Open Data, ~4 m at zoom 15).
// Coarser zooms cover wide areas (the distant hills around a course use zoom 10 or 11).
export async function fetchTerrarium(want, log, Z = 15) {
  const tileX = (lon) => ((lon + 180) / 360) * 2 ** Z;
  const tileY = (lat) => {
    const r = (lat * Math.PI) / 180;
    return ((1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2) * 2 ** Z;
  };
  const x0 = Math.floor(tileX(want.minLon)), x1 = Math.floor(tileX(want.maxLon));
  const y0 = Math.floor(tileY(want.maxLat)), y1 = Math.floor(tileY(want.minLat));
  const count = (x1 - x0 + 1) * (y1 - y0 + 1);
  if (count > 400) throw new Error('Area too large for elevation tiles');
  if (Z === 15) log(`Downloading global elevation tiles (${count} tiles, ~4 m)…`);
  const tiles = new Map();
  for (let ty = y0; ty <= y1; ty++) for (let tx = x0; tx <= x1; tx++) {
    log('', { step: 'elevation', at: tiles.size, total: count, unit: 'tiles' });
    const file = cachePath(`terrarium-${Z}-${tx}-${ty}.png`);
    let buf;
    if (fs.existsSync(file)) buf = fs.readFileSync(file);
    else {
      const res = await fetch(`${TERRARIUM}/${Z}/${tx}/${ty}.png`, { headers: { 'User-Agent': UA } });
      if (!res.ok) throw new Error(`Elevation tile ${tx},${ty}: HTTP ${res.status}`);
      buf = Buffer.from(await res.arrayBuffer());
      fs.writeFileSync(file, buf);
    }
    const png = decodePng(buf);
    const h = new Float32Array(png.width * png.height);
    for (let i = 0; i < h.length; i++) {
      const o = i * png.channels;
      h[i] = png.data[o] * 256 + png.data[o + 1] + png.data[o + 2] / 256 - 32768;
    }
    tiles.set(`${tx},${ty}`, { w: png.width, h });
  }
  const at = (gx, gy) => {
    // gx, gy in global pixel coordinates at zoom Z
    const tx = Math.floor(gx / 256), ty = Math.floor(gy / 256);
    const t = tiles.get(`${tx},${ty}`);
    if (!t) return NaN;
    const px = Math.min(255, Math.max(0, Math.floor(gx - tx * 256))), py = Math.min(255, Math.max(0, Math.floor(gy - ty * 256)));
    return t.h[py * t.w + px];
  };
  const sample = (lat, lon) => {
    const gx = tileX(lon) * 256 - 0.5, gy = tileY(lat) * 256 - 0.5;
    const i = Math.floor(gx), j = Math.floor(gy), u = gx - i, v = gy - j;
    const a = at(i, j), b = at(i + 1, j), c = at(i, j + 1), d = at(i + 1, j + 1);
    return a * (1 - u) * (1 - v) + b * u * (1 - v) + c * (1 - u) * v + d * u * v;
  };
  return { sample, source: 'Terrarium elevation tiles (AWS Open Data: SRTM, 3DEP and others)', resolution: 4 };
}

// Minimal PNG decoder for 8-bit RGB/RGBA, non-interlaced images
export function decodePng(buf) {
  let pos = 8, width = 0, height = 0, colorType = 0, bitDepth = 8;
  const idat = [];
  while (pos < buf.length) {
    const len = buf.readUInt32BE(pos), type = buf.toString('ascii', pos + 4, pos + 8);
    const data = buf.subarray(pos + 8, pos + 8 + len);
    if (type === 'IHDR') { width = data.readUInt32BE(0); height = data.readUInt32BE(4); bitDepth = data[8]; colorType = data[9]; }
    else if (type === 'IDAT') idat.push(data);
    else if (type === 'IEND') break;
    pos += 12 + len;
  }
  if (bitDepth !== 8 || (colorType !== 2 && colorType !== 6)) throw new Error('Unsupported PNG format');
  const ch = colorType === 6 ? 4 : 3;
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const stride = width * ch;
  const out = Buffer.alloc(stride * height);
  for (let y = 0; y < height; y++) {
    const f = raw[y * (stride + 1)];
    const src = y * (stride + 1) + 1, dst = y * stride, prev = dst - stride;
    for (let x = 0; x < stride; x++) {
      const r = raw[src + x];
      const a = x >= ch ? out[dst + x - ch] : 0;
      const b = y > 0 ? out[prev + x] : 0;
      const c = x >= ch && y > 0 ? out[prev + x - ch] : 0;
      let v;
      switch (f) {
        case 0: v = r; break;
        case 1: v = r + a; break;
        case 2: v = r + b; break;
        case 3: v = r + ((a + b) >> 1); break;
        case 4: { const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c); v = r + (pa <= pb && pa <= pc ? a : pb <= pc ? b : c); break; }
        default: throw new Error('Bad PNG filter');
      }
      out[dst + x] = v & 255;
    }
  }
  return { width, height, channels: ch, data: out };
}

// Sample a height function onto a regular grid; gaps are filled from neighbours.
export function buildGrid({ minX, minZ, maxX, maxZ, cell }, heightAt) {
  const nx = Math.round((maxX - minX) / cell) + 1, nz = Math.round((maxZ - minZ) / cell) + 1;
  const heights = new Float32Array(nx * nz);
  let missing = 0;
  for (let j = 0; j < nz; j++) for (let i = 0; i < nx; i++) {
    const d = heightAt(minX + i * cell, minZ + j * cell);
    if (Number.isFinite(d)) heights[j * nx + i] = d; else { heights[j * nx + i] = NaN; missing++; }
  }
  for (let pass = 0; pass < 200 && missing; pass++) {
    for (let k = 0; k < heights.length; k++) {
      if (!Number.isNaN(heights[k])) continue;
      const nb = [k - 1, k + 1, k - nx, k + nx].filter((q) => q >= 0 && q < heights.length && !Number.isNaN(heights[q]));
      if (nb.length) { heights[k] = nb.reduce((s, q) => s + heights[q], 0) / nb.length; missing--; }
    }
  }
  if (missing) heights.fill(0); // nothing usable at all
  return { minX, minZ, cell, nx, nz, heights: Buffer.from(heights.buffer).toString('base64') };
}
