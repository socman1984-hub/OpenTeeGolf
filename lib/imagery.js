// Aerial/satellite imagery for a course, downloaded once and cached next to the course's real data.
//
//   US:        USGS NAIP orthoimagery (0.3–0.6 m, public domain), Esri World Imagery and the USGS
//              imagery basemap, every one downloaded and kept; each scored for clarity (haze and
//              cloud), sharpness and natural colour, and the best put in use. The course builder
//              shows them all and the player can pick another (chooseSatellite).
//   elsewhere: Esri World Imagery (attribution required; for personal, non-commercial use)
// (No Google or Bing imagery: their terms don't allow downloading it for use as a game texture.)
//
// Images are requested in plain lat/lon (EPSG:4326). Course space maps to lat/lon by an affine
// transform ("geo"), so the browser can place every image with a single canvas transform.

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { UA, localFrame } from './realdata.js';

const NAIP = 'https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer/exportImage';
const ESRI = 'https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/export';
const USGS = 'https://basemap.nationalmap.gov/arcgis/rest/services/USGSImageryOnly/MapServer/export';
export const PROVIDERS = {
  naip: { url: NAIP, name: 'USGS NAIP', attribution: 'Imagery: USGS / USDA National Agriculture Imagery Program (public domain)' },
  esri: { url: ESRI, name: 'Esri World Imagery', attribution: 'Imagery: Esri, Maxar, Earthstar Geographics, and the GIS User Community' },
  usgs: { url: USGS, name: 'USGS imagery', attribution: 'Imagery: USGS The National Map (public domain)' },
  // (a lost course's old photo laid into today's: made by lib/lostcourse.js, never downloaded)
  lost: { url: null, name: 'Old photo', attribution: 'Imagery: an old photo supplied by the player, laid into today\'s aerial photo' },
};
const CHUNK = 2048;       // max pixels per request side (smaller requests render faster on the servers)
const METERS_PER_PX = 0.5;
const SURROUND_M = 1500;  // low-res imagery around the course for the horizon

// Course (x, z) -> lat/lon affine: lat = a0 + a1*x + a2*z, lon = b0 + b1*x + b2*z
export function geoFor(courseData, real) {
  if (real?.geo) return real.geo;
  const f = courseData?.GolfSimBuilder?.frame;
  if (f) {
    const fr = localFrame(f.lat0, f.lon0);
    return { lat: [f.lat0, 0, 1 / fr.mLat], lon: [f.lon0, 1 / fr.mLon, 0] };
  }
  return null;
}
// Fit the affine from any course->[lat, lon] function
export function geoFromFunction(toLatLon) {
  const o = toLatLon(0, 0), ex = toLatLon(1, 0), ez = toLatLon(0, 1);
  return { lat: [o[0], ex[0] - o[0], ez[0] - o[0]], lon: [o[1], ex[1] - o[1], ez[1] - o[1]] };
}
const toLL = (geo, x, z) => [geo.lat[0] + geo.lat[1] * x + geo.lat[2] * z, geo.lon[0] + geo.lon[1] * x + geo.lon[2] * z];

export const inUS = (b) => b.minLon > -170 && b.maxLon < -60 && b.minLat > 17 && b.maxLat < 72;

async function exportImage(provider, b, w, h) {
  const base = `${PROVIDERS[provider].url}?bbox=${b.minLon},${b.minLat},${b.maxLon},${b.maxLat}&bboxSR=4326&imageSR=4326&size=${w},${h}&format=jpg`;
  // f=json reports the extent the server actually used; the same request with f=image returns the pixels.
  const metaRes = await fetch(`${base}&f=json`, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(60000) });
  const metaText = await metaRes.text();
  if (!metaRes.ok || metaText.trimStart().startsWith('<')) throw new Error(`${PROVIDERS[provider].name} server busy (${metaRes.status})`);
  const meta = JSON.parse(metaText);
  if (!meta.extent) throw new Error(`${provider} imagery unavailable`);
  const res = await fetch(`${base}&f=image`, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(180000) });
  if (!res.ok) throw new Error(`${provider} imagery HTTP ${res.status}`);
  const buf = Buffer.from(await res.arrayBuffer());
  // Blank / no-coverage responses are tiny for their size
  if (buf.length < (w * h) / 60) throw new Error(`${provider} has no imagery here`);
  const e = meta.extent;
  return { buf, extent: { minLon: e.xmin, minLat: e.ymin, maxLon: e.xmax, maxLat: e.ymax } };
}

export async function fetchArea(provider, b, metersPerPx, maxSide, dir, prefix, log) {
  const mLat = 111132.92;
  const px = Math.max(metersPerPx, (Math.max((b.maxLat - b.minLat), (b.maxLon - b.minLon)) * mLat) / maxSide) / mLat;
  const W = Math.ceil((b.maxLon - b.minLon) / px), H = Math.ceil((b.maxLat - b.minLat) / px);
  const cols = Math.ceil(W / CHUNK), rows = Math.ceil(H / CHUNK);
  const out = [];
  for (let r = 0; r < rows; r++) for (let c = 0; c < cols; c++) {
    const cw = Math.min(CHUNK, W - c * CHUNK), ch = Math.min(CHUNK, H - r * CHUNK);
    const cb = {
      minLon: b.minLon + c * CHUNK * px, maxLon: b.minLon + (c * CHUNK + cw) * px,
      maxLat: b.maxLat - r * CHUNK * px, minLat: b.maxLat - (r * CHUNK + ch) * px,
    };
    log(`Downloading ${prefix.startsWith('surround') ? 'surrounding ' : ''}aerial imagery ${out.length + 1}/${rows * cols}…`);
    // Esri's finest level is broken in places (Innerkip, Ontario: every export at 0.5 m/px there
    // answers 500 "Error: bytes", at 0.55 m/px it's fine): a chunk refused like that is asked
    // again a little less sharp - the same area in fewer pixels (each chunk keeps its own size)
    let img, scale = 1;
    for (let attempt = 1; ; attempt++) {
      const w = Math.max(16, Math.round(cw * scale)), h = Math.max(16, Math.round(ch * scale));
      try { img = { ...(await exportImage(provider, cb, w, h)), w, h }; break; }
      catch (err) {
        if (/no imagery/.test(err.message)) throw err;
        if (/HTTP 500/.test(err.message) && scale > 0.7) {
          scale = scale === 1 ? 0.85 : 0.7;
          log(`${err.message} — asking for that part a little less sharp…`);
          continue;
        }
        // (a slow or shaky connection drops a piece now and then, and one piece missing loses the whole
        // photo: a few tries, a little further apart each time)
        if (attempt >= 4) throw err;
        log(`${err.message} — retrying…`);
        await new Promise((r) => setTimeout(r, 1500 * attempt));
      }
    }
    const file = `${prefix}${r}_${c}.jpg`;
    fs.writeFileSync(path.join(dir, file), img.buf);
    out.push({ file, extent: img.extent, width: img.w, height: img.h });
  }
  return out;
}

// ---- picking the clearest source

// A minimal PNG reader (8-bit RGB or RGBA, not interlaced: what the imagery servers send for
// format=png24/png32) -> { w, h, rgb }
export function decodePng(buf) {
  if (buf.readUInt32BE(0) !== 0x89504e47) throw new Error('not a PNG');
  let o = 8, w = 0, h = 0, type = 0, depth = 0, inter = 0;
  const idat = [];
  while (o < buf.length) {
    const len = buf.readUInt32BE(o), kind = buf.toString('ascii', o + 4, o + 8), d = buf.subarray(o + 8, o + 8 + len);
    if (kind === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); depth = d[8]; type = d[9]; inter = d[12]; }
    else if (kind === 'IDAT') idat.push(d);
    else if (kind === 'IEND') break;
    o += 12 + len;
  }
  if (depth !== 8 || inter || (type !== 2 && type !== 6)) throw new Error('unsupported PNG');
  const bpp = type === 6 ? 4 : 3, stride = w * bpp, raw = zlib.inflateSync(Buffer.concat(idat));
  const out = Buffer.alloc(h * stride), rgb = new Uint8Array(w * h * 3);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], line = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    for (let x = 0; x < stride; x++) {
      const a = x >= bpp ? out[y * stride + x - bpp] : 0, b = y ? out[(y - 1) * stride + x] : 0, c = x >= bpp && y ? out[(y - 1) * stride + x - bpp] : 0;
      let v = line[x];
      if (f === 1) v += a; else if (f === 2) v += b; else if (f === 3) v += (a + b) >> 1;
      else if (f === 4) { const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
      out[y * stride + x] = v & 255;
    }
  }
  for (let i = 0; i < w * h; i++) { rgb[i * 3] = out[i * bpp]; rgb[i * 3 + 1] = out[i * bpp + 1]; rgb[i * 3 + 2] = out[i * bpp + 2]; }
  return { w, h, rgb };
}

// How clear an aerial photo is: rich colour and contrast score up; haze and cloud (a bright
// "dark channel": even the darkest of red, green and blue round each spot is pale) score down.
export function clarityScore({ w, h, rgb }) {
  const n = w * h, mn = new Float32Array(n), lum = new Float32Array(n);
  let sat = 0;
  for (let i = 0; i < n; i++) {
    const r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2], hi = Math.max(r, g, b), lo = Math.min(r, g, b);
    mn[i] = lo; lum[i] = 0.299 * r + 0.587 * g + 0.114 * b; sat += (hi - lo) / (hi + 1);
  }
  sat /= n;
  // dark channel: the smallest channel's minimum over a 9 x 9 neighbourhood (rows, then columns)
  const R = 4, t = new Float32Array(n);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { let m = 255; for (let k = Math.max(0, x - R); k <= Math.min(w - 1, x + R); k++) m = Math.min(m, mn[y * w + k]); t[y * w + x] = m; }
  let dark = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { let m = 255; for (let k = Math.max(0, y - R); k <= Math.min(h - 1, y + R); k++) m = Math.min(m, t[k * w + x]); dark += m; }
  dark /= n;
  let mean = 0; for (let i = 0; i < n; i++) mean += lum[i]; mean /= n;
  let vr = 0, edge = 0;
  for (let i = 0; i < n; i++) vr += (lum[i] - mean) ** 2;
  for (let y = 1; y < h - 1; y++) for (let x = 1; x < w - 1; x++) { const i = y * w + x; edge += Math.abs(4 * lum[i] - lum[i - 1] - lum[i + 1] - lum[i - w] - lum[i + w]); }
  const std = Math.sqrt(vr / n);
  edge /= (w - 2) * (h - 2);
  if (std < 3) return -Infinity; // (blank: no coverage)
  return sat * 100 + std * 0.5 - dark * 0.5 + edge * 0.3;
}

// A photo of an area as plain RGB (w x h pixels, north up), from Esri World Imagery (worldwide):
// for working things out from the colours, e.g. where the sea is (see seawater.js)
export async function fetchPhotoRGB(b, w, h) {
  const ask = photoRequestSize(b, w, h);
  const url = `${ESRI}?bbox=${b.minLon},${b.minLat},${b.maxLon},${b.maxLat}&bboxSR=4326&imageSR=4326&size=${ask.w},${ask.h}&format=png24&f=image`;
  const res = await fetch(url, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(90000) });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  return resizeRGB(decodePng(Buffer.from(await res.arrayBuffer())), w, h);
}
// The size to ask for: the server widens an area whose shape in degrees isn't the picture's shape (a
// square of ground is wider than high in degrees), which would put everything off the centre in the
// wrong place. So it's asked for in the shape the degrees have, no smaller than w x h (up to the
// server's 4096), and brought to w x h here.
export function photoRequestSize(b, w, h) {
  const k = (b.maxLon - b.minLon) / (b.maxLat - b.minLat), s = Math.max(w / k, h);
  const H = Math.min(s, 4096, 4096 / k);
  return { w: Math.max(1, Math.round(H * k)), h: Math.max(1, Math.round(H)) };
}
export function resizeRGB(img, w, h) {
  if (img.w === w && img.h === h) return img;
  // (one way, then the other: each new pixel the mean of what it covers)
  const along = (src, n, m, lines, at, put) => {
    for (let i = 0; i < m; i++) {
      const a = (i * n) / m, z = ((i + 1) * n) / m;
      for (let l = 0; l < lines; l++) for (let c = 0; c < 3; c++) {
        let v = 0;
        for (let k = Math.floor(a); k < Math.min(n, Math.ceil(z - 1e-9)); k++) v += src[at(k, l) * 3 + c] * (Math.min(z, k + 1) - Math.max(a, k));
        put(i, l, c, v / (z - a));
      }
    }
  };
  const mid = new Float32Array(w * img.h * 3), rgb = new Uint8Array(w * h * 3);
  along(img.rgb, img.w, w, img.h, (k, l) => l * img.w + k, (i, l, c, v) => { mid[(l * w + i) * 3 + c] = v; });
  along(mid, img.h, h, w, (k, l) => k * w + l, (i, l, c, v) => { rgb[(i * w + l) * 3 + c] = Math.round(v); });
  return { ...img, w, h, rgb };
}

// ---- every source kept, scored, the best picked (and the player's pick kept)
//
// Each source's photo of the course is downloaded and kept on disk (course_<source>_<row>_<col>.jpg),
// so the photo can be changed in the course builder without downloading again. Each is scored from
// a small preview of the whole course (kept as thumb_<source>.png, for the builder to show) and a
// few crops at the download's own resolution:
//   clarity    rich colour and contrast up; haze and cloud down (clarityScore)
//   sharpness  fine detail against coarser detail: a soft or blurred photo has less of the finest
//              (sharpnessScore: independent of how contrasty the place is)
//   colour     natural colour: grass a natural green-yellow hue, neither washed out nor garish, not
//              too dark or bright, few blown-out whites (colourScore)
// The manifest says which is in use ("provider", its chunks and attribution), who picked it
// ("pick": auto or user) and every candidate with its scores.

const SCORING = 2;        // (candidates scored by an older version are scored again)
const THUMB = 512, CROP = 320;
const mLatDeg = 111132.92;

async function fetchPng(provider, b, w, h) {
  const url = `${PROVIDERS[provider].url}?bbox=${b.minLon},${b.minLat},${b.maxLon},${b.maxLat}&bboxSR=4326&imageSR=4326&size=${w},${h}&format=png24&f=image`;
  const res = await fetch(url, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(60000) });
  if (!res.ok) throw new Error(`${PROVIDERS[provider].name} HTTP ${res.status}`);
  const buf = Buffer.from(await res.arrayBuffer());
  return { buf, img: decodePng(buf) };
}

const lumOf = ({ w, h, rgb }) => {
  const L = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) L[i] = 0.299 * rgb[i * 3] + 0.587 * rgb[i * 3 + 1] + 0.114 * rgb[i * 3 + 2];
  return L;
};
function boxBlur(src, w, h, r) {
  const t = new Float32Array(w * h), out = new Float32Array(w * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    let s = 0, n = 0;
    for (let k = Math.max(0, x - r); k <= Math.min(w - 1, x + r); k++) { s += src[y * w + k]; n++; }
    t[y * w + x] = s / n;
  }
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    let s = 0, n = 0;
    for (let k = Math.max(0, y - r); k <= Math.min(h - 1, y + r); k++) { s += t[k * w + x]; n++; }
    out[y * w + x] = s / n;
  }
  return out;
}

// How sharp a photo is at its own resolution: the finest detail (the picture less a 3 x 3 blur of
// it) against the next coarser band (that blur less a 7 x 7 one). A photo upscaled from a coarser
// one, or soft from the lens or the air, has little of the finest. null when the crop is flat.
export function sharpnessScore(img) {
  const { w, h } = img, L = lumOf(img), b1 = boxBlur(L, w, h, 1), b2 = boxBlur(b1, w, h, 3);
  let hf = 0, mf = 0;
  for (let y = 4; y < h - 4; y++) for (let x = 4; x < w - 4; x++) { const i = y * w + x; hf += Math.abs(L[i] - b1[i]); mf += Math.abs(b1[i] - b2[i]); }
  const n = (w - 8) * (h - 8);
  if (mf / n < 0.4) return null;
  return hf / mf;
}

// How natural a photo's colours look: grass (green the strongest of the three) of a natural hue
// (about 87 to 123 degrees: yellow-green to mint, not blue-green or olive-brown), neither washed out nor
// garish; the whole not too dark or bright; few blown-out whites. 20 at best.
export function colourScore({ w, h, rgb }) {
  const n = w * h;
  let veg = 0, hx = 0, hy = 0, vs = 0, lum = 0, clip = 0;
  for (let i = 0; i < n; i++) {
    const r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2], hi = Math.max(r, g, b), lo = Math.min(r, g, b);
    const l = 0.299 * r + 0.587 * g + 0.114 * b;
    lum += l;
    if (hi >= 252 || l > 240) clip++;
    if (g >= r && g >= b && hi - lo > 8) {
      const hue = (60 * (b - r) / (hi - lo) + 120) * Math.PI / 180;
      hx += Math.cos(hue); hy += Math.sin(hue); vs += (hi - lo) / hi; veg++;
    }
  }
  lum /= n;
  const out = { hue: null, vegSat: null, lum: Math.round(lum), clip: Math.round((clip / n) * 1000) / 10, veg: Math.round((veg / n) * 100) };
  let score = 20;
  if (veg / n >= 0.08) {
    out.hue = Math.round((Math.atan2(hy, hx) * 180) / Math.PI);
    out.vegSat = Math.round((vs / veg) * 100) / 100;
    score -= Math.max(0, Math.abs(out.hue - 105) - 18) * 0.8;
    score -= out.vegSat < 0.15 ? (0.15 - out.vegSat) * 150 : out.vegSat > 0.5 ? (out.vegSat - 0.5) * 100 : 0;
  }
  score -= lum < 70 ? (70 - lum) * 0.4 : lum > 160 ? (lum - 160) * 0.4 : 0;
  score -= (clip / n) * 200;
  out.score = r1(Math.max(-40, score));
  return out;
}

const r1 = (v) => Math.round(v * 10) / 10;
const latLonSpan = (b) => ({ lat: b.maxLat - b.minLat, lon: b.maxLon - b.minLon, cos: Math.cos((((b.minLat + b.maxLat) / 2) * Math.PI) / 180) });

// One source scored for the course's area (and its preview kept as thumb_<source>.png)
async function assess(provider, b, satDir) {
  const s = latLonSpan(b);
  // (pixels square in degrees, as the chunks are: the preview's shape in metres is thumbAspect)
  const tw = s.lon >= s.lat ? THUMB : Math.max(64, Math.round((THUMB * s.lon) / s.lat));
  const th = s.lon >= s.lat ? Math.max(64, Math.round((THUMB * s.lat) / s.lon)) : THUMB;
  const { buf, img } = await fetchPng(provider, b, tw, th);
  const clarity = clarityScore(img);
  if (!Number.isFinite(clarity)) throw new Error(`${PROVIDERS[provider].name} has no imagery here`);
  const thumb = `thumb_${provider}.png`;
  fs.writeFileSync(path.join(satDir, thumb), buf);
  // crops at the resolution the photo is downloaded at: the middle and two on the diagonal
  const halfLat = (CROP * METERS_PER_PX) / 2 / mLatDeg, halfLon = halfLat / s.cos;
  const spots = [[0.5, 0.5], [0.3, 0.3], [0.7, 0.7]];
  const sharp = (await Promise.all(spots.map(async ([fx, fy]) => {
    const cLat = b.minLat + s.lat * fy, cLon = b.minLon + s.lon * fx;
    const cb = { minLat: cLat - halfLat, maxLat: cLat + halfLat, minLon: cLon - halfLon, maxLon: cLon + halfLon };
    try { return sharpnessScore((await fetchPng(provider, cb, Math.round(CROP / s.cos), CROP)).img); } catch { return null; }
  }))).filter((v) => v != null);
  const sharpness = sharp.length ? sharp.reduce((a, v) => a + v, 0) / sharp.length : null;
  const colour = colourScore(img);
  // (points: a sharpness ratio of 0.6 against 0.9 is about 15 points)
  const sharpPts = sharpness == null ? 0 : (sharpness - 0.6) * 50;
  return {
    thumb, thumbAspect: r1(((s.lon * s.cos) / s.lat) * 100) / 100, scoring: SCORING,
    scores: { clarity: r1(clarity), sharpness: sharpness == null ? null : Math.round(sharpness * 100) / 100, sharpPts: r1(sharpPts), colour: r1(colour.score), total: r1(clarity + sharpPts + colour.score) },
    colour,
  };
}

const courseBox = (geo, grid) => {
  const maxX = grid.minX + (grid.nx - 1) * grid.cell, maxZ = grid.minZ + (grid.nz - 1) * grid.cell;
  const c = [[grid.minX, grid.minZ], [maxX, grid.minZ], [grid.minX, maxZ], [maxX, maxZ]].map(([x, z]) => toLL(geo, x, z));
  return { minLat: Math.min(...c.map((p) => p[0])), maxLat: Math.max(...c.map((p) => p[0])), minLon: Math.min(...c.map((p) => p[1])), maxLon: Math.max(...c.map((p) => p[1])) };
};
// (the course's grid widened by SURROUND_M all round)
const surroundBox = (geo, grid) => courseBox(geo, {
  minX: grid.minX - SURROUND_M, minZ: grid.minZ - SURROUND_M, cell: 1,
  nx: (grid.nx - 1) * grid.cell + 2 * SURROUND_M + 1, nz: (grid.nz - 1) * grid.cell + 2 * SURROUND_M + 1,
});

// The sources for an area: in the US three, elsewhere Esri only
export const sourcesFor = (b) => (inUS(b) ? ['naip', 'esri', 'usgs'] : ['esri']);
// (NAIP wins near-ties: public domain and consistent from course to course)
const rankOf = (c) => (c?.scores ? c.scores.total + (c.provider === 'naip' ? 2 : 0) : -Infinity);
const ranked = (cands) => Object.values(cands).sort((a, b) => rankOf(b) - rankOf(a));

// The candidates in a manifest (an older one has only the one it used)
function candidatesOf(man) {
  const c = {};
  for (const [p, v] of Object.entries(man?.candidates || {})) c[p] = { ...v };
  if (man?.provider && !c[man.provider]) {
    const old = man.scores?.[man.provider];
    c[man.provider] = { provider: man.provider, chunks: man.chunks, surround: man.surround, scores: Number.isFinite(old) ? { total: old } : null };
  }
  for (const [p, v] of Object.entries(c)) Object.assign(v, { provider: p, name: PROVIDERS[p]?.name || p, attribution: PROVIDERS[p]?.attribution || '' });
  return c;
}
// (a source that has nothing here isn't asked again; one whose server was busy is, after a while)
const lastingError = (c) => !!c?.error && (/no imagery/.test(c.error) || Date.now() - (c.errorAt || 0) < 5 * 60000);
const readManifest = (satDir) => { try { return JSON.parse(fs.readFileSync(path.join(satDir, 'manifest.json'), 'utf8')); } catch { return null; } };
const filesThere = (satDir, list) => !!list?.length && list.every((ch) => fs.existsSync(path.join(satDir, ch.file)));

// Every source for the course scored (those scored already kept) and, with download, its photo
// downloaded (those on disk kept)
async function gather(satDir, geo, grid, man, log, download) {
  fs.mkdirSync(satDir, { recursive: true });
  const course = courseBox(geo, grid), cands = candidatesOf(man);
  const list = sourcesFor(course);
  for (const p of list) cands[p] ||= { provider: p, name: PROVIDERS[p].name, attribution: PROVIDERS[p].attribution, chunks: null, scores: null };
  const todo = list.filter((p) => !(cands[p].scoring === SCORING && cands[p].thumb && fs.existsSync(path.join(satDir, cands[p].thumb))));
  if (todo.length) log(list.length > 1 ? `Comparing the aerial photos of ${list.length} sources (clarity, sharpness, colour)…` : 'Scoring the aerial photo…');
  await Promise.all(list.map(async (p) => {
    const c = cands[p];
    if (todo.includes(p)) {
      try { Object.assign(c, await assess(p, course, satDir)); delete c.error; delete c.errorAt; } catch (err) { c.error = err.message; c.errorAt = Date.now(); c.scores = null; }
    }
    if (c.chunks && !filesThere(satDir, c.chunks)) c.chunks = null;
    if (download && !c.chunks && !c.error) {
      try { c.chunks = await fetchArea(p, course, METERS_PER_PX, 8000, satDir, `course_${p}_`, (m) => log(`${m.replace(/…$/, '')} (${PROVIDERS[p].name})…`)); }
      catch (err) { c.error = err.message; log(`${PROVIDERS[p].name}: ${err.message}`); }
    }
  }));
  const order = ranked(cands).filter((c) => c.scores);
  if (todo.length && order.length) log(`Scores: ${order.map((c) => `${c.name} ${c.scores.total}`).join(', ')}`);
  return cands;
}

// The photo in use set to one candidate (its photo downloaded if it isn't yet, and the surroundings
// too); what was worked out from the old photo goes
async function useCandidate(satDir, geo, grid, cands, provider, pick, oldMan, log) {
  const c = cands[provider];
  if (!c) throw new Error('No such aerial photo source');
  if (!c.chunks || !filesThere(satDir, c.chunks)) {
    log(`Downloading the aerial photo from ${c.name}…`);
    c.chunks = await fetchArea(provider, courseBox(geo, grid), METERS_PER_PX, 8000, satDir, `course_${provider}_`, log);
    delete c.error;
  }
  if (!c.surround || !filesThere(satDir, c.surround)) {
    try { c.surround = await fetchArea(provider, surroundBox(geo, grid), 3, 3000, satDir, `surround_${provider}_`, log); }
    catch (err) { c.surround = null; log(`Surrounding imagery skipped (${err.message})`); }
  }
  const changed = oldMan?.provider !== provider;
  if (changed && oldMan) {
    // (the photo trees, tall grass and the shadow-free copy came from the old photo: found again)
    for (const f of fs.readdirSync(satDir)) if (/^photo_clean_\w+\.jpg$/.test(f) || f === 'phototrees.json' || f === 'heather.json') fs.rmSync(path.join(satDir, f), { force: true });
  }
  const manifest = {
    version: 2, provider, attribution: c.attribution, source: c.name, pick, geo,
    chunks: c.chunks, surround: c.surround || (oldMan?.surround && filesThere(satDir, oldMan.surround) ? oldMan.surround : null),
    scores: Object.fromEntries(Object.values(cands).filter((x) => x.scores).map((x) => [x.provider, x.scores.total])),
    candidates: cands,
    created: changed || !oldMan?.created ? new Date().toISOString() : oldMan.created,
    picked: changed || !oldMan?.picked ? new Date().toISOString() : oldMan.picked,
  };
  fs.writeFileSync(path.join(satDir, 'manifest.json'), JSON.stringify(manifest));
  return manifest;
}

// (one change to a course's imagery at a time)
const pending = new Map();
function serial(satDir, fn) {
  const prev = pending.get(satDir) || Promise.resolve();
  const job = prev.catch(() => {}).then(fn);
  // (the caller gets job's failure; this copy only keeps the line, so its failure is dropped - left
  // unhandled, Node stopped the whole helper whenever a course's aerial photo couldn't be had)
  const tail = job.catch(() => {}).finally(() => { if (pending.get(satDir) === tail) pending.delete(satDir); });
  pending.set(satDir, tail);
  return job;
}

// Returns the imagery manifest, downloading the imagery the first time: every source's photo,
// the best one in use.
export function ensureSatellite(satDir, geo, grid, log = () => {}) {
  const man = readManifest(satDir);
  if (man && !pending.has(satDir)) return Promise.resolve(man);
  return serial(satDir, async () => {
    const have = readManifest(satDir);
    if (have) return have;
    const cands = await gather(satDir, geo, grid, null, log, true);
    const best = ranked(cands).find((c) => c.chunks);
    if (!best) throw new Error(Object.values(cands).map((c) => c.error).filter(Boolean)[0] || 'No aerial imagery here');
    log(`Aerial photo: ${best.name}${Object.keys(cands).length > 1 ? ' (the best of the sources: you can pick another in the course builder)' : ''}`);
    const m = await useCandidate(satDir, geo, grid, cands, best.provider, 'auto', null, log);
    log('Aerial imagery ready.');
    return m;
  });
}

// For a course rebuilt: every source scored and downloaded (an older course's too), and, unless the
// player picked one, the best put in use if it's clearly better than the one in use. Returns true
// when the photo changed.
export function recheckSatellite(satDir, geo, grid, log = () => {}) {
  return serial(satDir, async () => {
    const man = readManifest(satDir);
    if (!man) return false;
    const cands = await gather(satDir, geo, grid, man, log, true);
    const cur = cands[man.provider], best = ranked(cands).find((c) => c.chunks);
    const switchTo = man.pick !== 'user' && best && best.provider !== man.provider && rankOf(best) > rankOf(cur) + 4 ? best.provider : man.provider;
    if (switchTo !== man.provider) log(`Switching the aerial photo to ${cands[switchTo].name} (it scores better)…`);
    const m = await useCandidate(satDir, geo, grid, cands, switchTo, switchTo === man.provider ? (man.pick || 'auto') : 'auto', man, log);
    return m.provider !== man.provider;
  });
}

// The aerial photos to choose from for the course builder: every source (scored, its preview kept,
// for an older course the first time it's asked), which is in use and who picked it.
// { provider, pick, source, attribution, candidates: [{ provider, name, attribution, scores,
//   colour, thumb, thumbFile, thumbAspect, downloaded, error, inUse, best }] } (best first)
export function imageryChoices(satDir, geo, grid, log = () => {}) {
  return serial(satDir, async () => {
    let man = readManifest(satDir);
    if (!man) return null;
    const cands = candidatesOf(man);
    const stale = sourcesFor(courseBox(geo, grid)).some((p) => !(cands[p]?.scoring === SCORING && cands[p].thumb && fs.existsSync(path.join(satDir, cands[p].thumb))) && !lastingError(cands[p]));
    if (stale) {
      const got = await gather(satDir, geo, grid, man, log, false);
      man = { ...man, candidates: got, scores: Object.fromEntries(Object.values(got).filter((x) => x.scores).map((x) => [x.provider, x.scores.total])) };
      fs.writeFileSync(path.join(satDir, 'manifest.json'), JSON.stringify(man));
    }
    const all = ranked(candidatesOf(man)), best = all.find((c) => c.scores)?.provider;
    return {
      provider: man.provider, pick: man.pick || 'auto', source: PROVIDERS[man.provider]?.name || man.provider, attribution: man.attribution, picked: man.picked || man.created,
      candidates: all.map((c) => ({
        provider: c.provider, name: c.name, attribution: c.attribution, scores: c.scores || null, colour: c.colour || null,
        thumb: c.thumb || null, thumbFile: c.thumb ? path.join(satDir, c.thumb) : null, thumbAspect: c.thumbAspect || 1,
        downloaded: filesThere(satDir, c.chunks), error: c.error || null, none: /no imagery/.test(c.error || ''), inUse: c.provider === man.provider, best: c.provider === best,
      })),
    };
  });
}

// The player's pick: that source's photo put in use (downloaded first if it isn't on disk). provider
// 'auto' goes back to the best-scoring one. Returns the manifest.
export function chooseSatellite(satDir, geo, grid, provider, log = () => {}) {
  return serial(satDir, async () => {
    const man = readManifest(satDir);
    if (!man) throw new Error('This course has no aerial photo yet');
    const cands = candidatesOf(man);
    const auto = provider === 'auto';
    const p = auto ? ranked(cands).find((c) => c.chunks || !c.error)?.provider : provider;
    if (!p || !cands[p]) throw new Error('No such aerial photo source');
    log(`Using the aerial photo from ${cands[p].name}…`);
    return useCandidate(satDir, geo, grid, cands, p, auto ? 'auto' : 'user', man, log);
  });
}
