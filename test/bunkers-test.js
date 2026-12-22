// Bunkers traced from the aerial photo (lib/phototrace.js): sand found, and what only looks like it
// (cart paths, a creek's stones, dry grass, gaps in the trees' shade) left alone.
//   node test/bunkers-test.js

import assert from 'node:assert/strict';
import { traceMissing } from '../lib/phototrace.js';

const M = 111320;                                  // (course space on the equator: m per degree)
const toLL = ([x, z]) => [z / M, x / M];
const line = [[0, 0], [0, 300]];                   // one hole, 300 m north
const noise = (x, z) => { const s = Math.sin(Math.floor(x * 2) * 12.9898 + Math.floor(z * 2) * 78.233) * 43758.5453; return (s - Math.floor(s) - 0.5) * 8; };

// A photo of turf with things painted on it: things = [(x, z) -> [r, g, b] or null]
const photo = (things, gray = false) => async (b, w, h) => {
  const rgb = new Uint8Array(w * h * 3);
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
    const x = (b.minLon + ((i + 0.5) / w) * (b.maxLon - b.minLon)) * M, z = (b.maxLat - ((j + 0.5) / h) * (b.maxLat - b.minLat)) * M;
    let c = [70, 100, 55];
    for (const t of things) c = t(x, z) || c;
    if (gray) { const l = (c[0] + c[1] + c[2]) / 3; c = [l, l, l]; }
    for (let q = 0; q < 3; q++) rgb[(j * w + i) * 3 + q] = Math.max(1, Math.min(255, c[q] + noise(x, z)));
  }
  return { w, h, rgb };
};
const trace = async (things, { gray = false, features = {} } = {}) => {
  const f = { green: [], fairway: [], tee: [], bunker: [], water: [], ...features };
  const r = await traceMissing({ holes: [{ number: 1, line }], features: f, toLL, fetchPhoto: photo(things, gray), only: ['bunker'] });
  return r.shapes.map((s) => ({ x: s.pts.reduce((a, p) => a + p[0], 0) / s.pts.length, z: s.pts.reduce((a, p) => a + p[1], 0) / s.pts.length, xs: s.pts.map((p) => p[0]), conf: s.conf }));
};
const SAND = [225, 210, 180], PATH = [170, 160, 150], DRY = [145, 135, 95];
const oval = (cx, cz, a, b, c = SAND) => (x, z) => (((x - cx) / a) ** 2 + ((z - cz) / b) ** 2 <= 1 ? c : null);
const at = (found, x, z) => found.some((f) => Math.hypot(f.x - x, f.z - z) < 2);

// ---- sand beside the green and down the fairway: both, and only those
{
  const found = await trace([oval(18, 295, 7, 5), oval(-20, 180, 5, 9)]);
  assert.equal(found.length, 2);
  assert.ok(at(found, 18, 295) && at(found, -20, 180));
}
// ---- on a black and white photo too (a lost course)
{
  const found = await trace([oval(18, 295, 7, 5)], { gray: true });
  assert.ok(found.length === 1 && at(found, 18, 295), 'black and white');
}
// ---- inside a mapped fairway's outline: still sand
{
  const fairway = [{ hole: false, pts: [[-30, 100], [30, 100], [30, 270], [-30, 270]] }];
  const found = await trace([oval(-20, 180, 5, 9)], { features: { fairway } });
  assert.ok(found.length === 1 && at(found, -20, 180), 'in a fairway');
}
// ---- across the edge of where it looks (32 m from the line): whole, not cut off there
{
  const found = await trace([oval(30, 180, 6, 6)]);
  assert.equal(found.length, 1);
  assert.ok(Math.max(...found[0].xs) > 34.5, `cut off at ${Math.max(...found[0].xs)}`);
}
// ---- cart paths: winding past the green, and one that only crosses a corner of where it looks
assert.deepEqual(await trace([(x, z) => (Math.abs(x - 22 - 5 * Math.sin(z / 25)) < 1.5 ? PATH : null)]), [], 'a path');
assert.deepEqual(await trace([(x, z) => (Math.abs(x - 45 + (z - 180) * 0.6) < 2 && z < 215 && z > 150 ? PATH : null)]), [], "a path's end");
// ---- dry grass: pale in the middle, fading into the turf round it
{
  const TURF = [70, 100, 55];
  const dry = (x, z) => { const t = Math.max(0, 1 - Math.hypot(x - 20, z - 200) / 12); return t ? TURF.map((v, q) => v + (DRY[q] - v) * Math.min(1, t * 1.6)) : null; };
  assert.deepEqual(await trace([dry]), [], 'dry grass');
}
// ---- pale ground seen between trees' shade
{
  const shade = (x, z) => (Math.hypot(x - 22, z - 200) < 14 ? [25, 32, 24] : null);
  assert.deepEqual(await trace([shade, oval(22, 200, 3, 2.5, PATH)]), [], 'between shadows');
}

console.log('bunkers-test: ok');
