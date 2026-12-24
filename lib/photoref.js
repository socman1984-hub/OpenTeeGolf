// Photos of the real course, used to make the built one look like it.
//
// A course's reference photos are kept beside its aerial imagery, in <course>.sat/refs/ (refs.json
// and the pictures). They come from three places:
//   upload    a picture the player took or has. Where it was taken comes from the picture's own GPS
//             data when it has any (and which way the camera faced), else from a click on the
//             editor's map, else Claude works it out from the picture and the aerial photo.
//   commons   Wikimedia Commons pictures with coordinates inside the course: freely licensed,
//             credited, and already placed.
//   website   the course's own website (lib/coursephoto.js finds it): its hole and gallery pictures.
// The website's pictures stay on this computer, as something for Claude to look at: they aren't
// put in the course or sent on with it.
//
// Asking Claude (the Anthropic API, as lib/caddie.js does: `ant auth login` or ANTHROPIC_API_KEY;
// OTG_PHOTO_MODEL picks another model): each picture is sent with the aerial photo of the same
// ground, north up at a stated scale, with the holes' tees and greens named by pixel. It answers
// with what the picture shows that the game can build, each thing placed as a pixel on the aerial:
//   tree, tree_area, remove_trees, tall_grass, clear_tall_grass, building_type
// which become suggestions in course space for the course editor to show, apply or skip (they are
// the editor's own things: userTrees, treeAreas, removedTrees, tallGrass, buildingTypes), and with
// what it shows that the game has no way to build. Those go on the course's wish list, which the
// editor can copy as text for the developers (wishlistText: written for a Discord message).
//
// Course space: x east, z north, metres (lib/builder.js).

import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import jpeg from 'jpeg-js';
import { UA } from './realdata.js';
import { fetchPhotoRGB, decodePng } from './imagery.js';
import { courseWebPages, fetchPage, htmlAttr, NOT_THEIRS, stripHtml } from './coursephoto.js';
import { TREE_SPECIES, TREE_MIXES, treesFromCanopy, addMappedTrees, addTreeAreas, removeTrees } from '../public/js/treeplace.js';
import { BUILDING_TYPES, buildingTest, classifyBuildings, footprintInfo, keptBuildings } from '../public/js/buildingtypes.js';

const MODEL = process.env.OTG_PHOTO_MODEL || 'claude-opus-5-5';
const MAX_PHOTOS = 40;          // a course's reference photos
const MAX_BYTES = 12e6;         // one picture
const SEND_EDGE = 1568;         // the longest side a picture is sent at
const AERIAL_PX = 1064;         // the aerial's longest side (38 x 28: no resize on any model)
const SPECIES = [...TREE_MIXES.filter((m) => m.id !== 'auto'), ...TREE_SPECIES].map((s) => s.id);
const TYPES = ['tree', 'tree_area', 'remove_trees', 'tall_grass', 'clear_tall_grass', 'building_type'];
const EXT = { 'image/jpeg': 'jpg', 'image/png': 'png' };

// ------------------------------------------------------------------ pictures: size, GPS, resizing

// A picture's kind and size from its first bytes: { type, w, h }, or null if it's neither JPEG nor PNG
export function imageInfo(buf) {
  if (buf.length > 24 && buf.readUInt32BE(0) === 0x89504e47) return { type: 'image/png', w: buf.readUInt32BE(16), h: buf.readUInt32BE(20) };
  if (buf.length < 4 || buf[0] !== 0xff || buf[1] !== 0xd8) return null;
  for (let o = 2; o + 9 < buf.length;) {
    if (buf[o] !== 0xff) { o++; continue; }
    const m = buf[o + 1];
    if (m === 0xd8 || (m >= 0xd0 && m <= 0xd7) || m === 0x01 || m === 0xff) { o += m === 0xff ? 1 : 2; continue; }
    const len = buf.readUInt16BE(o + 2);
    // (the frame header: SOF0-SOF15, but not the tables that share the range)
    if (m >= 0xc0 && m <= 0xcf && m !== 0xc4 && m !== 0xc8 && m !== 0xcc) return { type: 'image/jpeg', h: buf.readUInt16BE(o + 5), w: buf.readUInt16BE(o + 7) };
    o += 2 + len;
  }
  return { type: 'image/jpeg', w: 0, h: 0 };
}

// Where a JPEG says it was taken (its Exif GPS data): { lat, lon, heading? } - heading in degrees
// clockwise from north, the way the camera faced - or null with none
export function exifGps(buf) {
  if (buf.length < 4 || buf[0] !== 0xff || buf[1] !== 0xd8) return null;
  let tiff = -1;
  for (let o = 2; o + 4 < buf.length;) {
    if (buf[o] !== 0xff) break;
    const m = buf[o + 1], len = buf.readUInt16BE(o + 2);
    if (m === 0xe1 && buf.toString('latin1', o + 4, o + 10) === 'Exif\0\0') { tiff = o + 10; break; }
    if (m === 0xda) break;
    o += 2 + len;
  }
  if (tiff < 0 || tiff + 8 > buf.length) return null;
  const le = buf.toString('latin1', tiff, tiff + 2) === 'II';
  const u16 = (o) => (o + 2 <= buf.length ? (le ? buf.readUInt16LE(o) : buf.readUInt16BE(o)) : 0);
  const u32 = (o) => (o + 4 <= buf.length ? (le ? buf.readUInt32LE(o) : buf.readUInt32BE(o)) : 0);
  const entries = (ifd) => {
    const out = new Map(), n = u16(ifd);
    for (let i = 0; i < Math.min(n, 200); i++) { const e = ifd + 2 + i * 12; out.set(u16(e), { type: u16(e + 2), count: u32(e + 4), at: e + 8 }); }
    return out;
  };
  const gpsAt = entries(tiff + u32(tiff + 4)).get(0x8825);
  if (!gpsAt) return null;
  const gps = entries(tiff + u32(gpsAt.at));
  const rationals = (e) => {
    if (!e || e.type !== 5) return null;
    const at = tiff + u32(e.at), out = [];
    for (let i = 0; i < Math.min(e.count, 3); i++) { const d = u32(at + i * 8 + 4); out.push(d ? u32(at + i * 8) / d : NaN); }
    return out;
  };
  const letter = (e) => (e ? String.fromCharCode(buf[e.at]) : '');
  const deg = (e, ref, neg) => {
    const r = rationals(e);
    if (!r || r.length < 3 || r.some((v) => !Number.isFinite(v))) return NaN;
    return (r[0] + r[1] / 60 + r[2] / 3600) * (letter(ref).toUpperCase() === neg ? -1 : 1);
  };
  const lat = deg(gps.get(2), gps.get(1), 'S'), lon = deg(gps.get(4), gps.get(3), 'W');
  if (!Number.isFinite(lat) || !Number.isFinite(lon) || Math.abs(lat) > 90 || Math.abs(lon) > 180 || (lat === 0 && lon === 0)) return null;
  const dir = rationals(gps.get(17))?.[0];
  return { lat, lon, ...(Number.isFinite(dir) && dir >= 0 && dir <= 360 ? { heading: dir % 360 } : {}) };
}

// A picture as it's sent to Claude: a JPEG no longer than SEND_EDGE on its long side (a big photo
// from a phone is several megabytes and far more pixels than the model looks at)
export function forSending(buf, info = imageInfo(buf)) {
  if (!info) throw new Error('Not a JPEG or PNG picture');
  const small = Math.max(info.w, info.h) <= SEND_EDGE && buf.length <= 3e6;
  if (small) return { data: buf, type: info.type, w: info.w, h: info.h };
  let w, h, at;   // (at: the pixel's first byte)
  if (info.type === 'image/jpeg') {
    const d = jpeg.decode(buf, { useTArray: true, maxMemoryUsageInMB: 1024, maxResolutionInMP: 120 });
    w = d.width; h = d.height;
    at = (i) => [d.data[i * 4], d.data[i * 4 + 1], d.data[i * 4 + 2]];
  } else {
    const d = decodePng(buf);
    w = d.w; h = d.h;
    at = (i) => [d.rgb[i * 3], d.rgb[i * 3 + 1], d.rgb[i * 3 + 2]];
  }
  const s = Math.min(1, SEND_EDGE / Math.max(w, h)), W = Math.max(1, Math.round(w * s)), H = Math.max(1, Math.round(h * s));
  const out = Buffer.alloc(W * H * 4, 255);
  // (each new pixel: the mean of the old ones it covers)
  for (let y = 0; y < H; y++) {
    const y0 = Math.floor((y * h) / H), y1 = Math.max(y0 + 1, Math.floor(((y + 1) * h) / H));
    for (let x = 0; x < W; x++) {
      const x0 = Math.floor((x * w) / W), x1 = Math.max(x0 + 1, Math.floor(((x + 1) * w) / W));
      let r = 0, g = 0, b = 0, n = 0;
      for (let v = y0; v < y1; v++) for (let u = x0; u < x1; u++) { const p = at(v * w + u); r += p[0]; g += p[1]; b += p[2]; n++; }
      const o = (y * W + x) * 4;
      out[o] = r / n; out[o + 1] = g / n; out[o + 2] = b / n;
    }
  }
  return { data: jpeg.encode({ width: W, height: H, data: out }, 88).data, type: 'image/jpeg', w: W, h: H };
}

// ------------------------------------------------------------------ the course, for placing things

const toLL = (geo, x, z) => [geo.lat[0] + geo.lat[1] * x + geo.lat[2] * z, geo.lon[0] + geo.lon[1] * x + geo.lon[2] * z];
export function fromLL(geo, lat, lon) {
  const [, a1, a2] = geo.lat, [, b1, b2] = geo.lon, det = a1 * b2 - a2 * b1, dl = lat - geo.lat[0], dn = lon - geo.lon[0];
  return { x: (b2 * dl - a2 * dn) / det, z: (a1 * dn - b1 * dl) / det };
}
const extent = (grid) => ({ minX: grid.minX, minZ: grid.minZ, maxX: grid.minX + (grid.nx - 1) * grid.cell, maxZ: grid.minZ + (grid.nz - 1) * grid.cell });
const inside = (e, x, z, pad = 0) => x >= e.minX - pad && x <= e.maxX + pad && z >= e.minZ - pad && z <= e.maxZ + pad;

// Each hole's tee and green from the course file: [{ number, par, tee: {x, z}, green: {x, z} }]
export function holeList(courseData) {
  return (courseData?.Holes || []).map((h) => {
    let tee = null, green = null;
    for (const t of h.Tees || []) {
      if (!t.Position) continue;
      const p = { x: t.Position.x, z: t.Position.z };
      if (t.TeeType === 'GreenCenterPoint') green = p;
      else if (!String(t.TeeType).startsWith('AimPoint') && !tee) tee = p;
    }
    const pins = (h.Pins || []).filter((p) => p.Position).map((p) => p.Position);
    if (!green && pins.length) green = { x: pins.reduce((s, p) => s + p.x, 0) / pins.length, z: pins.reduce((s, p) => s + p.z, 0) / pins.length };
    return { number: h.HoleNumber, par: h.Par, tee, green };
  }).filter((h) => h.tee && h.green);
}

// The hole a caption, file name or web address names ("Hole 7", "7th hole", "No. 7", "hole-07.jpg")
export function holeFromText(text, holes = 18) {
  const s = String(text || '').toLowerCase().replace(/%20|[_+]/g, ' ');
  const m = s.match(/(?:\b(?:hole|no\.?|number)|#)\s*-?\s*0?(\d{1,2})\b/) || s.match(/\b0?(\d{1,2})(?:st|nd|rd|th)\s*(?:hole|green|tee|fairway)\b/);
  const n = m ? +m[1] : 0;
  return n >= 1 && n <= Math.max(18, holes) ? n : null;
}

// The ground the aerial shows for a picture: round where it was taken, else its hole, else the
// whole course - { minX, minZ, maxX, maxZ, w, h } with w x h the aerial's pixels
export function aerialArea(photo, holes, grid) {
  const e = extent(grid);
  let box;
  if (photo.pos) box = { minX: photo.pos.x - 220, maxX: photo.pos.x + 220, minZ: photo.pos.z - 220, maxZ: photo.pos.z + 220 };
  else {
    const h = holes.find((x) => x.number === photo.hole);
    if (h) {
      const cx = (h.tee.x + h.green.x) / 2, cz = (h.tee.z + h.green.z) / 2;
      const half = Math.max(160, Math.max(Math.abs(h.tee.x - h.green.x), Math.abs(h.tee.z - h.green.z)) / 2 + 90);
      box = { minX: cx - half, maxX: cx + half, minZ: cz - half, maxZ: cz + half };
    } else box = { ...e };
  }
  const wM = box.maxX - box.minX, hM = box.maxZ - box.minZ, s = AERIAL_PX / Math.max(wM, hM);
  return { ...box, w: Math.max(28, Math.round(wM * s)), h: Math.max(28, Math.round(hM * s)) };
}
export const toPx = (a, x, z) => [Math.round(((x - a.minX) / (a.maxX - a.minX)) * a.w), Math.round(((a.maxZ - z) / (a.maxZ - a.minZ)) * a.h)];
export const fromPx = (a, px, py) => ({ x: a.minX + (px / a.w) * (a.maxX - a.minX), z: a.maxZ - (py / a.h) * (a.maxZ - a.minZ) });

// What the simulator has already built, for telling Claude and for checking its answer:
// { buildings: [{ pts, type }], trees: [{ x, z, h, r }] }. real: the course's .real.json.
export function builtThings(satDir, real, holes = []) {
  const read = (name) => { try { return JSON.parse(fs.readFileSync(path.join(satDir, name), 'utf8')); } catch { return null; } };
  const types = real?.buildingTypes || {}, list = read('buildings.json');
  const kept = keptBuildings(Array.isArray(list) ? list.filter((b) => b.pts?.length >= 3) : [], types);
  const at = (n, end) => holes.find((h) => h.number === n)?.[end];
  const kinds = classifyBuildings(kept, [at(1, 'tee'), at(9, 'green'), at(10, 'tee'), at(18, 'green')].filter(Boolean), types);
  const buildings = kept.map((b, i) => ({ pts: b.pts, type: kinds[i].type }));
  const trees = [], cm = read('canopy.json');
  let heightAt;
  if (cm?.available) {
    try {
      const heights = new Uint8Array(fs.readFileSync(path.join(satDir, 'canopy.bin')));
      trees.push(...treesFromCanopy({ ...cm, heights }, () => true));
      heightAt = (x, z) => {
        const i = Math.floor((x - cm.minX) / cm.res), j = Math.floor((cm.maxZ - z) / cm.res);
        return i >= 0 && j >= 0 && i < cm.w && j < cm.h ? heights[j * cm.w + i] : 0;
      };
    } catch { /* without */ }
  }
  addMappedTrees(trees, real?.trees || [], real?.treeRows || [], { heightAt });
  for (const [x, z, h, r] of read('phototrees.json')?.trees || []) trees.push({ x, z, h, r });
  const inBuilding = buildingTest(buildings);
  addTreeAreas(trees, real?.userTrees, real?.treeAreas, { heightAt, allowed: (x, z) => !inBuilding(x, z) });
  return { buildings, trees: removeTrees(trees, real?.removedTrees || []).filter((t) => !inBuilding(t.x, t.z)) };
}

// The aerial photo of that ground as JPEGs: { aerial, map } - aerial with a red cross where the
// picture was taken (if known), map the same dimmed, with the trees (green) and buildings (orange)
// the simulator has
export async function aerialJpeg(area, geo, photo, built) {
  const a = toLL(geo, area.minX, area.minZ), b = toLL(geo, area.maxX, area.maxZ);
  const img = await fetchPhotoRGB({ minLat: Math.min(a[0], b[0]), maxLat: Math.max(a[0], b[0]), minLon: Math.min(a[1], b[1]), maxLon: Math.max(a[1], b[1]) }, area.w, area.h);
  const data = Buffer.alloc(img.w * img.h * 4, 255);
  for (let i = 0; i < img.w * img.h; i++) { data[i * 4] = img.rgb[i * 3]; data[i * 4 + 1] = img.rgb[i * 3 + 1]; data[i * 4 + 2] = img.rgb[i * 3 + 2]; }
  if (photo.pos) {
    const [cx, cy] = toPx(area, photo.pos.x, photo.pos.z);
    for (let d = -7; d <= 7; d++) for (const [x, y] of [[cx + d, cy], [cx, cy + d], [cx + d, cy + 1], [cx + 1, cy + d]]) {
      if (x < 0 || y < 0 || x >= img.w || y >= img.h) continue;
      const o = (y * img.w + x) * 4;
      data[o] = 255; data[o + 1] = 30; data[o + 2] = 30;
    }
  }
  const aerial = jpeg.encode({ width: img.w, height: img.h, data }, 88).data;
  const seen = Buffer.from(data), mpp = (area.maxX - area.minX) / area.w;
  for (let i = 0; i < seen.length; i++) if (i % 4 < 3) seen[i] *= 0.6;
  const dot = (x, y, c, a) => {
    if (x < 0 || y < 0 || x >= img.w || y >= img.h) return;
    const o = (y * img.w + x) * 4;
    for (let k = 0; k < 3; k++) seen[o + k] = seen[o + k] * (1 - a) + c[k] * a;
  };
  for (const t of built.trees) {
    const [cx, cy] = toPx(area, t.x, t.z), r = Math.max(2, (t.r || 3) / mpp);
    if (cx < -r || cy < -r || cx > img.w + r || cy > img.h + r) continue;
    for (let y = Math.floor(cy - r); y <= cy + r; y++) for (let x = Math.floor(cx - r); x <= cx + r; x++) {
      const d = Math.hypot(x - cx, y - cy);
      if (d <= r) dot(x, y, [60, 230, 90], d > r - 1.5 ? 0.9 : 0.3);
    }
  }
  for (const b of built.buildings) {
    const ps = b.pts.map(([x, z]) => toPx(area, x, z)), xs = ps.map((p) => p[0]), ys = ps.map((p) => p[1]);
    const on = buildingTest([{ pts: ps }], 0);
    for (let y = Math.max(0, Math.min(...ys)); y <= Math.min(img.h - 1, Math.max(...ys)); y++) {
      for (let x = Math.max(0, Math.min(...xs)); x <= Math.min(img.w - 1, Math.max(...xs)); x++) if (on(x + 0.01, y + 0.01)) dot(x, y, [255, 150, 30], 0.7);
    }
  }
  return { aerial, map: jpeg.encode({ width: img.w, height: img.h, data: seen }, 88).data };
}

// ------------------------------------------------------------------ the store

const refsDir = (satDir) => path.join(satDir, 'refs');
const EMPTY = () => ({ version: 1, photos: [], suggestions: [], notes: [], wishlist: [], job: { state: 'idle' } });
export function readRefs(satDir) {
  try { return { ...EMPTY(), ...JSON.parse(fs.readFileSync(path.join(refsDir(satDir), 'refs.json'), 'utf8')) }; } catch { return EMPTY(); }
}
function writeRefs(satDir, refs) {
  fs.mkdirSync(refsDir(satDir), { recursive: true });
  fs.writeFileSync(path.join(refsDir(satDir), 'refs.json'), JSON.stringify(refs, null, 1));
  return refs;
}
// (jobs: a search or a look running for a course - kept here, not on disk, so one cut short by the
// helper closing doesn't read as still running)
const jobs = new Map();
export const refsState = (satDir) => ({ ...readRefs(satDir), job: jobs.get(satDir) || { state: 'idle' } });
export const refFile = (satDir, file) => (/^[\w-]+\.(jpg|png)$/.test(file) ? path.join(refsDir(satDir), file) : null);

// A picture added to the course's: { photo } or { error }. meta: { source, credit, page, caption,
// pos, heading, hole, url }; ctx: { geo, grid, holes }
export function addPhoto(satDir, buf, meta, ctx) {
  const info = imageInfo(buf);
  if (!info || !EXT[info.type]) return { error: 'Pick a JPEG or PNG picture' };
  if (buf.length > MAX_BYTES) return { error: 'That picture is too large (12 MB at most)' };
  const refs = readRefs(satDir);
  const hash = crypto.createHash('sha1').update(buf).digest('hex').slice(0, 12);
  const had = refs.photos.find((p) => p.id === hash);
  if (had) return { photo: had, already: true };
  if (refs.photos.length >= MAX_PHOTOS) return { error: `A course keeps ${MAX_PHOTOS} photos at most: take some out first` };
  const e = extent(ctx.grid);
  let pos = meta.pos && inside(e, meta.pos.x, meta.pos.z, 100) ? { x: meta.pos.x, z: meta.pos.z } : null, posFrom = pos ? meta.posFrom || 'you' : null, heading = Number.isFinite(meta.heading) ? meta.heading : null, elsewhere = false;
  const gps = info.type === 'image/jpeg' ? exifGps(buf) : null;
  if (!pos && gps) {
    const p = fromLL(ctx.geo, gps.lat, gps.lon);
    if (inside(e, p.x, p.z, 100)) { pos = { x: Math.round(p.x * 10) / 10, z: Math.round(p.z * 10) / 10 }; posFrom = 'gps'; if (heading === null && gps.heading !== undefined) heading = Math.round(gps.heading); }
    else elsewhere = true;   // (taken somewhere else: said, and the picture kept all the same)
  }
  const file = `${hash}.${EXT[info.type]}`;
  fs.mkdirSync(refsDir(satDir), { recursive: true });
  fs.writeFileSync(path.join(refsDir(satDir), file), buf);
  const caption = String(meta.caption || '').slice(0, 300);
  const photo = {
    id: hash, file, w: info.w, h: info.h, source: meta.source || 'upload', credit: String(meta.credit || '').slice(0, 200), page: String(meta.page || '').slice(0, 500), caption,
    pos, posFrom, heading, hole: Number.isInteger(meta.hole) ? meta.hole : holeFromText(caption, ctx.holes.length), ...(elsewhere ? { elsewhere: true } : {}),
    added: new Date().toISOString(), looked: null, summary: '',
  };
  refs.photos.push(photo);
  writeRefs(satDir, refs);
  return { photo };
}

// Where a picture was taken, which way it faced, its hole - set on the editor's map
export function updatePhoto(satDir, id, b, ctx) {
  const refs = readRefs(satDir), p = refs.photos.find((x) => x.id === id);
  if (!p) return { error: 'No such photo' };
  const fin = Number.isFinite;
  if (b.pos === null) { p.pos = null; p.posFrom = null; }
  else if (b.pos && fin(b.pos.x) && fin(b.pos.z) && inside(extent(ctx.grid), b.pos.x, b.pos.z, 100)) { p.pos = { x: Math.round(b.pos.x * 10) / 10, z: Math.round(b.pos.z * 10) / 10 }; p.posFrom = 'you'; delete p.elsewhere; }
  if (b.heading === null) p.heading = null; else if (fin(b.heading)) p.heading = ((Math.round(b.heading) % 360) + 360) % 360;
  if (b.hole === null) p.hole = null; else if (Number.isInteger(b.hole) && ctx.holes.some((h) => h.number === b.hole)) p.hole = b.hole;
  writeRefs(satDir, refs);
  return { photo: p };
}

// A picture taken out, with the suggestions that came from it (the wish list keeps what it showed)
export function removePhoto(satDir, id) {
  const refs = readRefs(satDir), p = refs.photos.find((x) => x.id === id);
  if (!p) return { error: 'No such photo' };
  fs.rmSync(path.join(refsDir(satDir), p.file), { force: true });
  refs.photos = refs.photos.filter((x) => x.id !== id);
  refs.suggestions = refs.suggestions.filter((s) => s.photo !== id);
  refs.notes = refs.notes.filter((n) => n.photo !== id);
  writeRefs(satDir, refs);
  return { ok: true };
}

// What the player did with suggestions: [{ id, state: 'applied' | 'skipped' | 'new' }]
export function markSuggestions(satDir, list) {
  const refs = readRefs(satDir);
  for (const m of Array.isArray(list) ? list : []) {
    const s = refs.suggestions.find((x) => x.id === m?.id);
    if (s && ['applied', 'skipped', 'new'].includes(m.state)) s.state = m.state;
  }
  writeRefs(satDir, refs);
  return { ok: true };
}

// ------------------------------------------------------------------ pictures from the web

const get = (url, ms = 20000) => fetch(url, { headers: { 'User-Agent': UA, 'Accept-Language': 'en' }, signal: AbortSignal.timeout(ms), redirect: 'follow' })
  .then((res) => { if (!res.ok) throw new Error(`${res.status} ${url}`); return res; });

// Wikimedia Commons pictures with coordinates inside the course: [{ url, credit, page, caption, lat, lon }]
async function commonsNear(info, ctx, log) {
  const e = extent(ctx.grid), r = Math.min(10000, Math.max(500, Math.round(Math.hypot(e.maxX - e.minX, e.maxZ - e.minZ) / 2)));
  const [lat, lon] = toLL(ctx.geo, (e.minX + e.maxX) / 2, (e.minZ + e.maxZ) / 2);
  const api = `https://commons.wikimedia.org/w/api.php?action=query&format=json&generator=geosearch&ggscoord=${lat}%7C${lon}&ggsradius=${r}&ggsnamespace=6&ggslimit=50`
    + '&prop=coordinates%7Cimageinfo&colimit=50&iiprop=url%7Cextmetadata%7Cmime&iiurlwidth=1600';
  let pages;
  try { pages = Object.values((await (await get(api)).json()).query?.pages || {}); } catch (err) { log(`Wikimedia Commons: ${err.message}`); return []; }
  const out = [];
  for (const pg of pages) {
    const ii = pg.imageinfo?.[0], c = pg.coordinates?.[0];
    if (!ii || !c || !EXT[ii.mime]) continue;
    const p = fromLL(ctx.geo, c.lat, c.lon);
    if (!inside(e, p.x, p.z)) continue;
    const meta = ii.extmetadata || {}, text = `${stripHtml(meta.ImageDescription?.value)} ${pg.title}`;
    // (maps, plans and pictures from the air are no use: the game has the aerial already)
    if (/\b(map|plan|diagram|logo|aerial|satellite|from the air|scorecard)\b/i.test(text)) continue;
    out.push({
      url: ii.thumburl || ii.url, source: 'commons', pos: p, posFrom: 'commons',
      credit: [stripHtml(meta.Artist?.value), stripHtml(meta.LicenseShortName?.value)].filter(Boolean).join(', ').slice(0, 200) || 'Wikimedia Commons',
      page: ii.descriptionurl || '', caption: (stripHtml(meta.ImageDescription?.value) || pg.title.replace(/^File:|\.\w+$/g, '')).slice(0, 300),
    });
  }
  // (anything can be photographed on a course - a car show, a wedding: the ones about the golf first)
  const golf = (c) => (/golf|hole|green|fairway|bunker|tee\b|links|course/i.test(c.caption) ? 1 : 0);
  out.sort((a, b) => golf(b) - golf(a));
  log(`Wikimedia Commons: ${out.length} pictures taken on the course`);
  return out;
}

const ENTITIES = { amp: '&', quot: '"', apos: "'", lt: '<', gt: '>', nbsp: ' ' };
const unescape = (s) => s.replace(/&(amp|quot|apos|lt|gt|nbsp|#(\d+));/g, (all, name, code) => (code ? String.fromCharCode(+code) : ENTITIES[name]));

// The pictures a web page shows, in the page's order: [{ url, caption }]
export function pageImages({ html, url }) {
  const out = [], seen = new Set();
  for (const tag of html.match(/<img[^>]+>/gi) || []) {
    if (NOT_THEIRS.test(tag) || /logo|icon|sprite|avatar|badge|spinner|pixel|placeholder/i.test(tag)) continue;
    // (the largest the tag offers: the last of its srcset, else its src)
    const set = (htmlAttr(tag, 'srcset') || htmlAttr(tag, 'data-srcset') || '').split(',').map((s) => s.trim().split(/\s+/)[0]).filter(Boolean);
    const src = set[set.length - 1] || htmlAttr(tag, 'data-src') || htmlAttr(tag, 'data-lazy-src') || htmlAttr(tag, 'src');
    if (!src || /^data:/i.test(src) || !/\.(jpe?g|png)(\?|$)/i.test(src)) continue;
    const w = +(htmlAttr(tag, 'width') || 0);
    if (w && w < 300) continue;
    let abs;
    try { abs = new URL(src.replace(/&amp;/g, '&').trim(), url).href; } catch { continue; }
    if (seen.has(abs)) continue;
    seen.add(abs);
    out.push({ url: abs, caption: unescape(stripHtml(htmlAttr(tag, 'alt') || htmlAttr(tag, 'title') || '')).slice(0, 300) });
  }
  return out;
}
// The pages of a site worth looking through for pictures of the course: its tour, holes, gallery
export function tourLinks({ html, url }) {
  const host = new URL(url).hostname, out = new Set();
  for (const a of html.match(/<a[^>]+>[\s\S]{0,200}?<\/a>/gi) || []) {
    const href = htmlAttr(a, 'href');
    if (!href || !/course|tour|hole|gallery|photo|layout|golf/i.test(`${href} ${stripHtml(a)}`)) continue;
    if (/\.(pdf|jpe?g|png|zip)(\?|$)|^(mailto|tel|javascript):|tee-?times|book|shop|store|login|event|wedding|menu|membership|lesson|career|contact/i.test(href)) continue;
    try { const u = new URL(href, url); if (u.hostname === host) { u.hash = ''; if (u.href !== url) out.add(u.href); } } catch { /* not an address */ }
  }
  // (the hole-by-hole pages first)
  return [...out].sort((a, b) => (/hole|tour|course/i.test(b) ? 1 : 0) - (/hole|tour|course/i.test(a) ? 1 : 0)).slice(0, 5);
}
async function websitePictures(info, log) {
  const front = await courseWebPages(info, log);
  if (!front.length) { log(`No website found for ${info.name}`); return []; }
  const pages = [...front];
  for (const link of tourLinks(front[0])) { try { const pg = await fetchPage(link, 10000); if (pg) pages.push(pg); } catch { /* a page that won't load: skipped */ } }
  const out = [], seen = new Set();
  for (const pg of pages) {
    const host = new URL(pg.url).hostname.replace(/^www\./, '');
    for (const im of pageImages(pg)) {
      if (seen.has(im.url)) continue;
      seen.add(im.url);
      out.push({ ...im, source: 'website', credit: `Photo: ${host}`, page: pg.url, hole: holeFromText(`${im.caption} ${im.url.split('/').pop()}`) || holeFromText(new URL(pg.url).pathname) });
    }
  }
  // (pictures that name a hole first: they can be placed)
  out.sort((a, b) => (b.hole ? 1 : 0) - (a.hole ? 1 : 0));
  log(`${new URL(front[0].url).hostname}: ${out.length} pictures on ${pages.length} pages`);
  return out.slice(0, 30);
}

// Pictures of the course found on the web and kept: { added, found, photos } (a job: see refsState)
export function findPhotos(satDir, info, ctx, log = () => {}) {
  if (jobs.get(satDir)?.state === 'run') return { error: 'Already busy with this course' };
  const job = { state: 'run', what: 'find', message: 'Looking on Wikimedia Commons', done: 0, total: 0 };
  jobs.set(satDir, job);
  const say = (m) => { job.message = m; log(m); };
  job.promise = (async () => {
    const found = [...await commonsNear(info, ctx, say)];
    job.message = "Looking on the course's website";
    try { found.push(...await websitePictures(info, say)); } catch (err) { say(`Website: ${err.message}`); }
    job.total = found.length;
    let added = 0;
    for (const c of found) {
      job.done++;
      if (added >= 16 || readRefs(satDir).photos.length >= MAX_PHOTOS) break;
      try {
        const buf = Buffer.from(await (await get(c.url, 25000)).arrayBuffer());
        const inf = imageInfo(buf);
        // (small pictures show nothing a tree could be told from; a wide strip is a banner)
        if (!inf || buf.length < 40000 || Math.min(inf.w, inf.h) < 480 || inf.w > inf.h * 3.2) continue;
        const r = addPhoto(satDir, buf, { ...c, url: c.url }, ctx);
        if (r.photo && !r.already) { added++; job.message = `${added} pictures kept`; }
      } catch (err) { log(`${c.url}: ${err.message}`); }
    }
    Object.assign(job, { state: 'done', message: added ? `${added} pictures found` : found.length ? 'Nothing new found' : 'No pictures of this course found on Wikimedia Commons or its website', added });
    return { added, found: found.length };
  })().catch((err) => { Object.assign(job, { state: 'failed', message: err.message }); return { error: err.message }; });
  return { started: true };
}

// ------------------------------------------------------------------ asking Claude

const SYSTEM = `You help make a golf course in Big Splash Golf, a golf simulator, look like the real course. The simulator has already built the course from OpenStreetMap, lidar heights and an aerial photo: its holes, greens, fairways, bunkers, water and most of its trees are there. Your job is to look at a photograph taken on the real course and say what it shows that would make the built course more like the real one.

Each request gives you three pictures and some facts. The first picture is the photograph. The second is the aerial photo of the same ground, north up, at a stated number of metres per pixel, with pixel positions given for the tees and greens of the holes in view (origin at the top left, x to the right, y down). If where the photograph was taken is known, it is marked on the aerial with a red cross and given as a pixel, with the direction the camera faced when that is known. The third picture is the simulator's map of the same ground, at the same scale and pixel positions: green circles are the trees it has already planted, orange shapes the buildings it has. Use the second picture to see what is really there and the third to see what is already built.

First work out where the photograph was taken and which way it looks, by matching what it shows (the shape of a green or bunker, water, a building, a tree line, a path) with the aerial. Then report what you see as findings. Place every finding as an absolute pixel position on the aerial picture, at the centre of the thing.

Work out depth before you place anything. From the camera's pixel, follow the line of sight across the aerial: things that hide others are nearer, things partly hidden are further along that line. Trees seen over a roof stand past the far wall of that building as seen from the camera, never on it or on the camera's side of it. Then look at the aerial at that spot: a tree must sit on a tree crown or its shadow there, not on a roof, road, lawn, sand or water. If the aerial shows no such tree along that line, leave it out.

What the simulator can build, and the only kinds of finding there are:
- tree: one tree that stands on its own or matters to how the hole plays. Give its species if you can tell, and its size: small is about 8 m tall, medium about 13 m, large about 20 m.
- tree_area: a group or stand of trees. Give the radius of the ground it covers in metres, how closely the trees stand (sparse, medium, dense), the species or mix, and the shortest and tallest trees in metres.
- remove_trees: ground the photograph shows to be open where trees could not be. Give the radius in metres. Use this only when the photograph clearly shows open ground.
- tall_grass: long native grass, fescue or heather. Give the radius in metres of the patch.
- clear_tall_grass: ground the photograph shows mown short. Give the radius in metres.
- building_type: what a building is. One of: ${BUILDING_TYPES.map((t) => t.id).join(', ')}.

Species must be one of: ${SPECIES.join(', ')}. Use a mix (broadleaf, conifer, desert, ornamental) when you can tell the kind of tree but not the species, and an empty string when you can't tell at all.

For each finding say how sure you are of both what it is and where it is: high when you can see the thing in the photograph and find the same thing on the aerial, medium when the match is likely, low when you are estimating. A ground-level photograph is hard to place exactly, so be honest: a finding you can't place is better left out, or said as a course note, than put in the wrong spot. Don't report what the simulator has already: where the third picture has green circles the trees are planted, and they need no finding. No trees to add is a good answer. If the species or height of the trees already there is the news, say it as a course note. Keep a tree_area's circle clear of buildings, and use several small ones rather than one that spreads over ground with no trees.

course_notes are for things true of the course as a whole or that you can't place: "the rough is fescue, knee high", "nearly all the trees are tall loblolly pines", "bunkers have steep grass faces".

cannot_build is for things in the photograph that matter to how the place looks but that none of the finding kinds can make: a stone bridge, a windmill, a waterfall, a rock wall, railway sleepers on a bunker face, a flower bed in the course's colours, a statue, a particular style of clubhouse, hole signs, a lighthouse. Say what it is, where it is in plain words, and why it can't be built from the list above. The developers read this list to decide what to add to the simulator, so be specific and leave out anything trivial.

Describe only what you can see. Don't guess at what is outside the frame, and don't name the course's features from memory.`;

const SCHEMA = {
  type: 'object', additionalProperties: false,
  required: ['summary', 'hole', 'camera', 'findings', 'course_notes', 'cannot_build'],
  properties: {
    summary: { type: 'string', description: 'One or two sentences: what the photograph shows and where on the course.' },
    hole: { type: ['integer', 'null'], description: 'The hole the photograph mostly shows, or null if it cannot be told.' },
    camera: {
      type: 'object', additionalProperties: false, required: ['x', 'y', 'facing_deg', 'sure'],
      properties: {
        x: { type: ['number', 'null'], description: 'Pixel x on the aerial of where the photograph was taken, or null.' },
        y: { type: ['number', 'null'] },
        facing_deg: { type: ['number', 'null'], description: 'The direction the camera faced, degrees clockwise from north.' },
        sure: { type: 'string', enum: ['high', 'medium', 'low'] },
      },
    },
    findings: {
      type: 'array',
      items: {
        type: 'object', additionalProperties: false,
        required: ['type', 'x', 'y', 'radius_m', 'species', 'size', 'density', 'height_min_m', 'height_max_m', 'building', 'note', 'sure'],
        properties: {
          type: { type: 'string', enum: TYPES },
          x: { type: 'number', description: 'Pixel x on the aerial picture.' },
          y: { type: 'number', description: 'Pixel y on the aerial picture.' },
          radius_m: { type: 'number', description: 'Metres. 0 for a single tree or a building.' },
          species: { type: 'string', enum: ['', ...SPECIES] },
          size: { type: 'string', enum: ['', 'small', 'medium', 'large'] },
          density: { type: 'string', enum: ['', 'sparse', 'medium', 'dense'] },
          height_min_m: { type: 'number', description: 'Shortest trees of a tree_area, metres. 0 otherwise.' },
          height_max_m: { type: 'number', description: 'Tallest trees of a tree_area, metres. 0 otherwise.' },
          building: { type: 'string', enum: ['', ...BUILDING_TYPES.map((t) => t.id)] },
          note: { type: 'string', description: 'What the photograph shows, in a few words.' },
          sure: { type: 'string', enum: ['high', 'medium', 'low'] },
        },
      },
    },
    course_notes: { type: 'array', items: { type: 'string' } },
    cannot_build: {
      type: 'array',
      items: {
        type: 'object', additionalProperties: false, required: ['what', 'where', 'why'],
        properties: { what: { type: 'string' }, where: { type: 'string' }, why: { type: 'string' } },
      },
    },
  },
};

// The buildings in view, for the facts: the nearest to the camera (or the middle) first
function nearBuildings(photo, area, buildings) {
  const c = photo.pos || { x: (area.minX + area.maxX) / 2, z: (area.minZ + area.maxZ) / 2 };
  const list = buildings.map((b) => ({ b, ...footprintInfo(b.pts) })).filter((f) => inside(area, f.cx, f.cz))
    .sort((p, q) => Math.hypot(p.cx - c.x, p.cz - c.z) - Math.hypot(q.cx - c.x, q.cz - c.z)).slice(0, 40);
  if (!list.length) return [];
  return ['Buildings the simulator has (the pixels each one spans on the aerial, and what it is there):', ...list.map(({ b }) => {
    const ps = b.pts.map(([x, z]) => toPx(area, x, z)), xs = ps.map((p) => p[0]), ys = ps.map((p) => p[1]);
    return `  ${b.type}: x ${Math.min(...xs)} to ${Math.max(...xs)}, y ${Math.min(...ys)} to ${Math.max(...ys)}`;
  })];
}

// The facts sent with a picture
export function factsFor(photo, area, holes, info, built = { buildings: [], trees: [] }) {
  const mpp = (area.maxX - area.minX) / area.w;
  const inView = holes.filter((h) => inside(area, h.tee.x, h.tee.z) || inside(area, h.green.x, h.green.z));
  const lines = [
    `Course: ${info.name}${info.location ? ` (${info.location})` : ''}.`,
    `The photograph: ${photo.source === 'upload' ? "the player's own" : photo.source === 'commons' ? 'from Wikimedia Commons' : "from the course's website"}${photo.caption ? `, captioned "${photo.caption}"` : ''}.`,
    photo.hole ? `It is said to show hole ${photo.hole}.` : '',
    `The aerial: ${area.w} x ${area.h} pixels, north up, ${mpp.toFixed(2)} metres per pixel (so 10 m is ${(10 / mpp).toFixed(1)} pixels).`,
    photo.pos
      ? `The photograph was taken at pixel (${toPx(area, photo.pos.x, photo.pos.z).join(', ')}) on the aerial, marked with a red cross (${photo.posFrom === 'gps' ? "from the picture's GPS data: good to several metres" : photo.posFrom === 'commons' ? 'from its coordinates on Wikimedia Commons: where the photographer said it was' : 'set by the player on the map'})${Number.isFinite(photo.heading) ? `, the camera facing ${photo.heading} degrees clockwise from north` : ''}.`
      : 'Where it was taken is not known: work it out if you can.',
    'Holes in view (pixels on the aerial):',
    ...inView.map((h) => `  hole ${h.number} (par ${h.par}): tee (${toPx(area, h.tee.x, h.tee.z).join(', ')}), green (${toPx(area, h.green.x, h.green.z).join(', ')})`),
    ...nearBuildings(photo, area, built.buildings),
  ];
  return lines.filter(Boolean).join('\n');
}

let client = null;
// Claude's answer for one picture: the schema's object. Throws with why it couldn't be asked.
async function askClaude({ picture, aerial, map, facts }) {
  const sdk = await import('@anthropic-ai/sdk').catch(() => null);
  if (!sdk) throw new Error("The game's Claude connection is missing (run the Big Splash Golf installer again to repair it)");
  const Anthropic = sdk.default;
  const { jsonSchemaOutputFormat } = await import('@anthropic-ai/sdk/helpers/json-schema');
  const image = (data, type) => ({ type: 'image', source: { type: 'base64', media_type: type, data: data.toString('base64') } });
  try {
    // (credentials from the environment: ANTHROPIC_API_KEY, or an `ant auth login` profile)
    client ??= new Anthropic();
    // (a refused request is run again on the model the API picks: server-side fallback, on the
    // models that have it)
    const fallback = /^claude-(opus-5|sonnet-5-5|fable-5-[12])/.test(MODEL);
    const response = await client.beta.messages.parse({
      model: MODEL,
      max_tokens: 16000,
      // (the same instructions for every picture of a run: read from the cache after the first)
      system: [{ type: 'text', text: SYSTEM, cache_control: { type: 'ephemeral' } }],
      output_config: { effort: 'high', format: jsonSchemaOutputFormat(SCHEMA) },
      messages: [{ role: 'user', content: [image(picture.data, picture.type), image(aerial, 'image/jpeg'), image(map, 'image/jpeg'), { type: 'text', text: facts }] }],
      ...(fallback ? { betas: ['server-side-fallback-2026-07-01'], fallbacks: 'default' } : {}),
    });
    if (response.stop_reason === 'refusal') throw new Error('The model declined to look at this picture');
    if (response.stop_reason === 'max_tokens' || !response.parsed_output) throw new Error('The model gave no usable answer');
    return response.parsed_output;
  } catch (err) {
    if (err instanceof Anthropic.AuthenticationError || err instanceof Anthropic.PermissionDeniedError) { client = null; throw new Error('Claude: the credentials were refused (run `ant auth login`, or set ANTHROPIC_API_KEY)'); }
    if (err instanceof Anthropic.NotFoundError) throw new Error(`Claude: no model called ${MODEL} for this account`);
    if (err instanceof Anthropic.RateLimitError) throw new Error('Claude: rate limited for now, try again in a minute');
    if (err instanceof Anthropic.APIConnectionError) throw new Error("Claude: couldn't reach the API");
    if (err instanceof Anthropic.APIError) throw new Error(`Claude: ${err.status || ''} ${err.message}`);
    if (/declined|usable answer/.test(err.message)) throw err;
    // (no credentials at all: the client says so as it's made, or on its first request)
    client = null;
    throw new Error(`Claude isn't set up: ${err.message} (run \`ant auth login\`, or set ANTHROPIC_API_KEY)`);
  }
}

// Claude's answer for a picture turned into the editor's things, in course space:
// { suggestions, notes, wishlist, hole, camera }. Anything off the course, or of no known kind, is dropped.
// With built (builtThings), so is what the simulator has already or could not stand there (dropped: how many).
export function readAnswer(answer, photo, area, grid, built = null) {
  const inBuilding = buildingTest(built?.buildings), trees = built?.trees || [];
  // (how much of a circle passes: 0-1)
  const share = (s, test) => {
    let n = 0, hit = 0;
    for (let i = -6; i <= 6; i++) for (let j = -6; j <= 6; j++) if (i * i + j * j <= 36) { n++; if (test(s.x + (i / 6) * s.r, s.z + (j / 6) * s.r)) hit++; }
    return hit / n;
  };
  const planted = (s) => { const near = trees.filter((t) => Math.hypot(t.x - s.x, t.z - s.z) < s.r + 15); return (x, z) => near.some((t) => Math.hypot(t.x - x, t.z - z) < (t.r || 3) + 2); };
  // Whether a suggestion would change anything, where it is
  const worthIt = (s) => {
    if (!built) return true;
    if (s.type === 'tree') return !inBuilding(s.x, s.z) && !trees.some((t) => Math.hypot(t.x - s.x, t.z - s.z) < Math.max(3, (t.r || 3) * 0.8));
    if (s.type === 'tree_area') { const has = planted(s); return !inBuilding(s.x, s.z) && share(s, inBuilding) < 0.4 && share(s, (x, z) => inBuilding(x, z) || has(x, z)) < 0.7; }
    if (s.type === 'remove_trees') return trees.some((t) => Math.hypot(t.x - s.x, t.z - s.z) <= s.r);
    if (s.type === 'building_type') {
      // (the building it stands on, else the nearest within 25 m: put on its centre, where the editor looks for it)
      const b = built.buildings.find((q) => buildingTest([q], 0)(s.x, s.z))
        || built.buildings.map((q) => { const f = footprintInfo(q.pts); return { q, d: Math.hypot(f.cx - s.x, f.cz - s.z) }; }).filter((o) => o.d < 25).sort((p, q) => p.d - q.d)[0]?.q;
      if (!b || b.type === s.building) return false;
      const f = footprintInfo(b.pts);
      s.x = Math.round(f.cx * 10) / 10; s.z = Math.round(f.cz * 10) / 10;
    }
    return true;
  };
  let dropped = 0;
  const e = extent(grid), fin = Number.isFinite, r1 = (v) => Math.round(v * 10) / 10;
  const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, fin(+v) ? +v : lo));
  const sure = (s) => (['high', 'medium', 'low'].includes(s) ? s : 'low');
  const suggestions = [];
  for (const f of Array.isArray(answer?.findings) ? answer.findings.slice(0, 60) : []) {
    if (!TYPES.includes(f?.type) || !fin(f.x) || !fin(f.y)) continue;
    const p = fromPx(area, f.x, f.y);
    if (!inside(e, p.x, p.z)) continue;
    const s = { id: crypto.randomUUID().slice(0, 8), photo: photo.id, type: f.type, x: r1(p.x), z: r1(p.z), note: String(f.note || '').slice(0, 200), sure: sure(f.sure), state: 'new' };
    const species = SPECIES.includes(f.species) ? f.species : '';
    if (f.type === 'tree') Object.assign(s, { size: ['small', 'medium', 'large'].includes(f.size) ? f.size : 'medium', ...(species ? { species } : {}) });
    else if (f.type === 'tree_area') {
      const lo = clamp(f.height_min_m, 2, 40), hi = clamp(f.height_max_m, 2, 40);
      Object.assign(s, { r: r1(clamp(f.radius_m, 5, 80)), density: ['sparse', 'medium', 'dense'].includes(f.density) ? f.density : 'medium', ...(species ? { species } : {}), ...(f.height_max_m > 0 ? { hMin: Math.min(lo, hi), hMax: Math.max(lo, hi) } : {}) });
    } else if (f.type === 'building_type') {
      if (!BUILDING_TYPES.some((t) => t.id === f.building)) continue;
      s.building = f.building;
    } else s.r = r1(clamp(f.radius_m, 2, f.type === 'remove_trees' ? 60 : 50));
    if (worthIt(s)) suggestions.push(s); else dropped++;
  }
  const text = (v, n) => String(v || '').replace(/\s+/g, ' ').trim().slice(0, n);
  const notes = (Array.isArray(answer?.course_notes) ? answer.course_notes : []).map((t) => text(t, 300)).filter(Boolean).slice(0, 12).map((t) => ({ photo: photo.id, text: t }));
  const wishlist = (Array.isArray(answer?.cannot_build) ? answer.cannot_build : []).map((w) => ({ what: text(w?.what, 160), where: text(w?.where, 160), why: text(w?.why, 240) })).filter((w) => w.what).slice(0, 12)
    .map((w) => ({ ...w, photo: photo.id, source: photo.page || (photo.source === 'upload' ? "the player's photo" : photo.source), at: new Date().toISOString() }));
  let camera = null;
  if (fin(answer?.camera?.x) && fin(answer?.camera?.y) && answer.camera.sure !== 'low') {
    const p = fromPx(area, answer.camera.x, answer.camera.y);
    if (inside(e, p.x, p.z)) camera = { x: r1(p.x), z: r1(p.z), ...(fin(answer.camera.facing_deg) ? { heading: ((Math.round(answer.camera.facing_deg) % 360) + 360) % 360 } : {}) };
  }
  return { suggestions, dropped, notes, wishlist, hole: Number.isInteger(answer?.hole) ? answer.hole : null, camera, summary: text(answer?.summary, 400) };
}

// Claude looks at the course's pictures (ids: these; else every one not looked at yet), two at a
// time. A job (see refsState); each picture's findings are saved as it's done.
// opts.ask stands in for Claude (tests); opts.aerial for the aerial photo.
export function lookAtPhotos(satDir, info, ctx, { ids = null, log = () => {}, ask = askClaude, aerial = aerialJpeg } = {}) {
  if (jobs.get(satDir)?.state === 'run') return { error: 'Already busy with this course' };
  const todo = readRefs(satDir).photos.filter((p) => (ids ? ids.includes(p.id) : !p.looked));
  if (!todo.length) return { error: ids ? 'No such photo' : 'Every photo has been looked at already' };
  const job = { state: 'run', what: 'look', message: `Looking at ${todo.length} photo${todo.length > 1 ? 's' : ''}`, done: 0, total: todo.length, failed: [] };
  jobs.set(satDir, job);
  const built = ctx.built?.() || { buildings: [], trees: [] };
  const one = async (p) => {
    try {
      const buf = fs.readFileSync(path.join(refsDir(satDir), p.file));
      const area = aerialArea(p, ctx.holes, ctx.grid);
      const answer = await ask({ picture: forSending(buf), ...await aerial(area, ctx.geo, p, built), facts: factsFor(p, area, ctx.holes, info, built) });
      const got = readAnswer(answer, p, area, ctx.grid, ctx.built ? built : null);
      // (saved a picture at a time, read afresh: the other of the pair may have saved meanwhile)
      const refs = readRefs(satDir), q = refs.photos.find((x) => x.id === p.id);
      if (!q) return;
      refs.suggestions = refs.suggestions.filter((s) => s.photo !== p.id || s.state !== 'new').concat(got.suggestions);
      refs.notes = refs.notes.filter((n) => n.photo !== p.id).concat(got.notes);
      // (looked at again: its wishes are replaced - the same things come back in other words)
      refs.wishlist = refs.wishlist.filter((w) => w.photo !== p.id).concat(got.wishlist);
      q.looked = new Date().toISOString(); q.summary = got.summary;
      if (!q.hole && got.hole && ctx.holes.some((h) => h.number === got.hole)) q.hole = got.hole;
      if (!q.pos && got.camera) { q.pos = { x: got.camera.x, z: got.camera.z }; q.posFrom = 'claude'; if (q.heading === null && got.camera.heading !== undefined) q.heading = got.camera.heading; }
      writeRefs(satDir, refs);
      log(`${p.file}: ${got.suggestions.length} suggestions${got.dropped ? ` (${got.dropped} left out: there already, or on a building)` : ''}, ${got.wishlist.length} for the wish list`);
    } catch (err) {
      job.failed.push({ photo: p.id, why: err.message });
      log(`${p.file}: ${err.message}`);
      // (no credentials, or the service down: the rest would fail the same way)
      if (/isn't set up|credentials|connection is missing|reach the API|no model called/.test(err.message)) job.stop = err.message;
    } finally { job.done++; job.message = `Looked at ${job.done} of ${job.total}`; }
  };
  job.promise = (async () => {
    const queue = [...todo];
    const worker = async () => { while (queue.length && !job.stop) await one(queue.shift()); };
    await Promise.all([worker(), worker()]);
    const ok = job.done - job.failed.length;
    Object.assign(job, { state: job.stop || !ok ? 'failed' : 'done', message: job.stop || (job.failed.length ? `Looked at ${ok}; ${job.failed.length} couldn't be: ${job.failed[0].why}` : `Looked at ${ok} photo${ok > 1 ? 's' : ''}`) });
    return { looked: ok, failed: job.failed };
  })();
  return { started: true, total: todo.length };
}
// (for tests and for the helper closing: the job running for a course, if any)
export const refsJob = (satDir) => jobs.get(satDir)?.promise || Promise.resolve(null);

// ------------------------------------------------------------------ the wish list, as text

// What the photos showed that the game can't build, written to paste into a Discord message:
// { count, parts } - parts of at most 1900 characters each (a message holds 2000)
export function wishlistText(satDir, info, version = '') {
  const refs = readRefs(satDir), items = refs.wishlist, looked = refs.photos.filter((p) => p.looked).length;
  const head = `**Big Splash Golf photo wish list: ${info.name}**${info.location ? ` (${info.location})` : ''}\n`
    + `${version ? `Game ${version} · ` : ''}${looked} photo${looked === 1 ? '' : 's'} looked at · ${new Date().toISOString().slice(0, 10)}\n`
    + 'Things in photos of the real course that the game has no way to build yet:\n';
  const lines = items.map((w, i) => `${i + 1}. **${w.what}**${w.where ? ` (${w.where})` : ''}${w.why ? `: ${w.why}` : ''}${/^https?:/.test(w.source || '') ? ` <${w.source}>` : ''}`);
  const parts = [];
  let cur = head;
  for (const l of lines) {
    if (cur.length + l.length + 1 > 1900) { parts.push(cur.trimEnd()); cur = ''; }
    cur += `${l.slice(0, 1800)}\n`;
  }
  if (items.length) parts.push(cur.trimEnd());
  return { count: items.length, parts };
}
// Things for the wish list from somewhere other than lookAtPhotos (an assistant working through
// lib/coursemcp.js): [{ what, where, why, photo? }] -> how many were added (the same thing twice isn't)
export function addWishes(satDir, items, source = '') {
  const refs = readRefs(satDir), text = (v, n) => String(v || '').replace(/\s+/g, ' ').trim().slice(0, n);
  let added = 0;
  for (const w of (Array.isArray(items) ? items : []).slice(0, 40)) {
    const what = text(w?.what, 160);
    if (!what || refs.wishlist.length >= 400 || refs.wishlist.some((x) => x.what.toLowerCase() === what.toLowerCase())) continue;
    const photo = refs.photos.find((p) => p.id === w.photo);
    refs.wishlist.push({ what, where: text(w.where, 160), why: text(w.why, 240), ...(photo ? { photo: photo.id } : {}), source: photo?.page || text(source, 200), at: new Date().toISOString() });
    added++;
  }
  if (added) writeRefs(satDir, refs);
  return added;
}
export function clearWishlist(satDir) {
  const refs = readRefs(satDir);
  refs.wishlist = [];
  writeRefs(satDir, refs);
  return { ok: true };
}
