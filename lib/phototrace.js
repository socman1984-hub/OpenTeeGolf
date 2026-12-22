// Shapes the map leaves out, traced from the aerial photo: when OpenStreetMap has a hole's line but
// not its green, fairway, tee or bunkers, they're found in the photo along that line.
//
//   greens and tees: mown turf is smoother and more even than what's round it. A region grown out
//     from where the hole's line ends (a green) or starts (a tee), over pixels like the ones there,
//     at a few strictnesses: the one before it spills out (its area jumps) is kept.
//   fairways: the same, grown from the smooth stretches of the line's middle, kept within a
//     corridor along the line, short of the green and the tee.
//   bunkers: pale sand near the green and along the fairway, in compact patches.
//
// Each traced shape carries src: 'photo', a confidence (conf, 0-1: how clean its edge was, how
// much it differs from round it, how plausible its size and shape are) and the hole it's for
// (forHole). What the photo gives nothing usable for is left to the builder's generated shapes
// (src: 'gen'). OpenStreetMap's own shapes are never changed: traced ones only fill the gaps.
//
// Course space: x east, z north, metres (lib/builder.js).

import { fetchPhotoRGB } from './imagery.js';

const PX = 0.5;               // m per raster cell (course space)
const MAX_SIDE = 1400;        // cells per side of one hole's raster

// ------------------------------------------------------------------ geometry

export const polyArea = (poly) => {
  let a = 0;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) a += poly[j][0] * poly[i][1] - poly[i][0] * poly[j][1];
  return Math.abs(a / 2);
};
const centroidOf = (poly) => {
  let a = 0, cx = 0, cz = 0;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const f = poly[j][0] * poly[i][1] - poly[i][0] * poly[j][1];
    a += f; cx += (poly[j][0] + poly[i][0]) * f; cz += (poly[j][1] + poly[i][1]) * f;
  }
  if (Math.abs(a) < 1e-9) return [poly.reduce((s, p) => s + p[0], 0) / poly.length, poly.reduce((s, p) => s + p[1], 0) / poly.length];
  return [cx / (3 * a), cz / (3 * a)];
};
const inPoly = (poly, x, z) => {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
};
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
const lineLen = (pts) => pts.slice(1).reduce((s, p, i) => s + dist(p, pts[i]), 0);
// The point a distance s along a line, and its direction there
function along(pts, s) {
  for (let i = 1; i < pts.length; i++) {
    const l = dist(pts[i - 1], pts[i]);
    if (s <= l || i === pts.length - 1) {
      const t = l ? Math.min(1, Math.max(0, s / l)) : 0, dx = (pts[i][0] - pts[i - 1][0]) / (l || 1), dz = (pts[i][1] - pts[i - 1][1]) / (l || 1);
      return { p: [pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * t, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * t], d: [dx, dz] };
    }
    s -= l;
  }
  return { p: pts[pts.length - 1], d: [0, 1] };
}
// Distance from a point to a line, and how far along the line its nearest point is
export function project(pts, q) {
  let best = Infinity, at = 0, acc = 0;
  for (let i = 1; i < pts.length; i++) {
    const a = pts[i - 1], b = pts[i], dx = b[0] - a[0], dz = b[1] - a[1], l2 = dx * dx + dz * dz || 1, l = Math.sqrt(l2);
    const t = Math.max(0, Math.min(1, ((q[0] - a[0]) * dx + (q[1] - a[1]) * dz) / l2));
    const d = Math.hypot(q[0] - a[0] - t * dx, q[1] - a[1] - t * dz);
    if (d < best) { best = d; at = acc + t * l; }
    acc += l;
  }
  return { d: best, s: at };
}

// ------------------------------------------------------------------ whose tee box is whose

// Which hole each tee box belongs to: [index into holes, or -1] for centres [[x, z], ...].
// A box can be a hole's when it's beside its line (wider further on: the forward tees of a bend stand
// off it), from 90 m behind where it starts to about half way. Holes side by side or starting back
// to back both reach some boxes: each goes to the hole it fits best, never just the first to ask.
// Being behind the start counts heavily against a hole, as lines are mostly mapped from the back tee:
// a box there is more likely the next hole's.
export function assignTees(holes, centres) {
  return centres.map((c) => {
    let best = -1, bestCost = Infinity;
    holes.forEach((h, i) => {
      const start = h.line[0], next = h.line[1], sl = dist(start, next) || 1;
      const dir = [(next[0] - start[0]) / sl, (next[1] - start[1]) / sl];
      const vx = c[0] - start[0], vz = c[1] - start[1];
      let s = vx * dir[0] + vz * dir[1], across = Math.abs(vx * dir[1] - vz * dir[0]);
      // (along the whole line, not just its first leg: that may be a few metres long)
      if (s > 0) ({ s, d: across } = project(h.line, c));
      if (s <= -90 || s >= Math.min(220, lineLen(h.line) * 0.55) || across >= 25 + 0.15 * Math.max(0, s)) return;
      const cost = (s < 0 ? -2.5 * s : s) + 2 * across;
      if (cost < bestCost) { best = i; bestCost = cost; }
    });
    return best;
  });
}

// ------------------------------------------------------------------ what each hole is missing

// The tests the builder uses to give each hole its shapes (lib/builder.js): a green holding (or
// within 45 m of) where the line ends; a fairway the middle of the line runs over (holes over
// 230 m); a tee box of its own (assignTees); a bunker near the green or along the fairway.
// holes: [{ number, line: [[x, z], ...] }]; features: { green, fairway, tee, bunker: [{ pts, hole }] }
export function findMissing(holes, features) {
  const solid = (k) => (features[k] || []).filter((f) => !f.hole && f.pts?.length >= 3);
  const greens = solid('green'), fairways = solid('fairway'), tees = solid('tee'), bunkers = solid('bunker');
  const owners = new Set(assignTees(holes, tees.map((t) => centroidOf(t.pts))));
  return holes.map((h, i) => {
    const line = h.line, end = line[line.length - 1], start = line[0], len = lineLen(line);
    const green = greens.some((g) => inPoly(g.pts, end[0], end[1])) || greens.some((g) => dist(centroidOf(g.pts), end) < 45);
    let fairway = true;
    if (len > 230) {
      fairway = false;
      for (let f = 0.3; f <= 0.85 && !fairway; f += 0.05) { const { p } = along(line, len * f); fairway = fairways.some((w) => inPoly(w.pts, p[0], p[1])); }
    }
    // (or it starts on a box two holes share)
    const tee = owners.has(i) || tees.some((t) => inPoly(t.pts, start[0], start[1]) || dist(centroidOf(t.pts), start) < 15);
    const bunker = bunkers.some((b) => {
      const c = centroidOf(b.pts);
      if (dist(c, end) < 50) return true;
      const pr = project(line, c);
      return pr.d < 35 && pr.s > len * 0.35;
    });
    return { number: h.number, green, fairway, tee, bunker, len };
  });
}

// What a build will trace, in words (the course check and the builder say it before the build)
export function describeMissing(missing) {
  const list = (k) => missing.filter((m) => !m[k]).map((m) => m.number);
  const greens = list('green'), fairways = list('fairway'), tees = list('tee'), bunkers = list('bunker');
  const holesTxt = (ns) => (ns.length === 1 ? `hole ${ns[0]}` : ns.length <= 6 ? `holes ${ns.slice(0, -1).join(', ')} and ${ns[ns.length - 1]}` : `${ns.length} holes`);
  const parts = [];
  if (greens.length) parts.push(`${greens.length === 1 ? 'the green' : 'greens'} of ${holesTxt(greens)}`);
  if (fairways.length) parts.push(`${fairways.length === 1 ? 'the fairway' : 'fairways'} of ${holesTxt(fairways)}`);
  if (tees.length) parts.push(`${tees.length === 1 ? 'the tee' : 'tees'} of ${holesTxt(tees)}`);
  if (bunkers.length) parts.push(`bunkers of ${holesTxt(bunkers)}`);
  return { greens, fairways, tees, bunkers, text: parts.length ? parts.length === 1 ? parts[0] : `${parts.slice(0, -1).join(', ')} and ${parts[parts.length - 1]}` : '' };
}

// ------------------------------------------------------------------ the photo, as a raster in course space

// The photo over a box of course space, resampled to PX-metre cells, x east and z north:
// { x0, z0, w, h, px, r, g, b } (Float32Array planes, j * w + i: the cell at x0 + i*px, z0 + j*px)
async function rasterFor(box, toLL, fetchPhoto) {
  const px = Math.max(PX, Math.max(box.maxX - box.minX, box.maxZ - box.minZ) / MAX_SIDE);
  const w = Math.ceil((box.maxX - box.minX) / px), h = Math.ceil((box.maxZ - box.minZ) / px);
  const corners = [[box.minX, box.minZ], [box.maxX, box.minZ], [box.minX, box.maxZ], [box.maxX, box.maxZ]].map(toLL);
  const bb = { minLat: Math.min(...corners.map((c) => c[0])), maxLat: Math.max(...corners.map((c) => c[0])), minLon: Math.min(...corners.map((c) => c[1])), maxLon: Math.max(...corners.map((c) => c[1])) };
  // (photo pixels square in degrees, as the imagery server makes them, a little finer than the cells)
  const dLat = bb.maxLat - bb.minLat, dLon = bb.maxLon - bb.minLon, deg = dLat / (h * 1.2);
  const ph = Math.min(2400, Math.round(dLat / deg)), pw = Math.min(4000, Math.round(dLon / deg));
  const photo = await fetchPhoto(bb, pw, ph);
  const r = new Float32Array(w * h), g = new Float32Array(w * h), b = new Float32Array(w * h);
  const o = toLL([box.minX, box.minZ]), ex = toLL([box.minX + 1, box.minZ]), ez = toLL([box.minX, box.minZ + 1]);
  let blank = 0;
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
    const x = (i + 0.5) * px, z = (j + 0.5) * px;
    const lat = o[0] + (ex[0] - o[0]) * x + (ez[0] - o[0]) * z, lon = o[1] + (ex[1] - o[1]) * x + (ez[1] - o[1]) * z;
    const fx = ((lon - bb.minLon) / dLon) * photo.w - 0.5, fy = ((bb.maxLat - lat) / dLat) * photo.h - 0.5;
    const x0 = Math.max(0, Math.min(photo.w - 2, Math.floor(fx))), y0 = Math.max(0, Math.min(photo.h - 2, Math.floor(fy)));
    const u = Math.max(0, Math.min(1, fx - x0)), v = Math.max(0, Math.min(1, fy - y0));
    const k = j * w + i;
    for (const [plane, c] of [[r, 0], [g, 1], [b, 2]]) {
      const s = (yy, xx) => photo.rgb[(yy * photo.w + xx) * 3 + c];
      plane[k] = s(y0, x0) * (1 - u) * (1 - v) + s(y0, x0 + 1) * u * (1 - v) + s(y0 + 1, x0) * (1 - u) * v + s(y0 + 1, x0 + 1) * u * v;
    }
    if (r[k] + g[k] + b[k] < 6) blank++;
  }
  if (blank > w * h * 0.3) throw new Error('no photo here');
  return { x0: box.minX, z0: box.minZ, w, h, px, r, g, b };
}

// Box sums over (2R+1)^2 cells, from an integral image
function boxMean(src, w, h, R) {
  const I = new Float64Array((w + 1) * (h + 1));
  for (let j = 0; j < h; j++) { let s = 0; for (let i = 0; i < w; i++) { s += src[j * w + i]; I[(j + 1) * (w + 1) + i + 1] = I[j * (w + 1) + i + 1] + s; } }
  const out = new Float32Array(w * h);
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
    const a = Math.max(0, i - R), b = Math.min(w, i + R + 1), c = Math.max(0, j - R), d = Math.min(h, j + R + 1);
    out[j * w + i] = (I[d * (w + 1) + b] - I[c * (w + 1) + b] - I[d * (w + 1) + a] + I[c * (w + 1) + a]) / ((b - a) * (d - c));
  }
  return out;
}

// What the tracing looks at, per cell: colour (smoothed a little), brightness and texture (how
// much the brightness varies round it: low on mown turf, high in rough and trees)
function describe(ras) {
  const { w, h } = ras, n = w * h;
  const L = new Float32Array(n), L2 = new Float32Array(n);
  for (let k = 0; k < n; k++) { L[k] = (ras.r[k] + ras.g[k] + ras.b[k]) / 3; L2[k] = L[k] * L[k]; }
  const R = Math.max(1, Math.round(1.5 / ras.px));   // (a 3.5 m window)
  const m = boxMean(L, w, h, R), m2 = boxMean(L2, w, h, R);
  const tex = new Float32Array(n);
  for (let k = 0; k < n; k++) tex[k] = Math.sqrt(Math.max(0, m2[k] - m[k] * m[k]));
  const s = Math.max(1, Math.round(0.5 / ras.px));
  return { ...ras, L, tex, sr: boxMean(ras.r, w, h, s), sg: boxMean(ras.g, w, h, s), sb: boxMean(ras.b, w, h, s) };
}

const cellOf = (ras, p) => [Math.floor((p[0] - ras.x0) / ras.px), Math.floor((p[1] - ras.z0) / ras.px)];
const posOf = (ras, i, j) => [ras.x0 + (i + 0.5) * ras.px, ras.z0 + (j + 0.5) * ras.px];

// ------------------------------------------------------------------ masks

function dilate(m, w, h, R) {
  if (R <= 0) return m;
  const t = new Uint8Array(w * h), o = new Uint8Array(w * h);
  for (let j = 0; j < h; j++) { let last = -1e9; for (let i = 0; i < w; i++) { if (m[j * w + i]) last = i; if (i - last <= R) t[j * w + i] = 1; } last = 1e9; for (let i = w - 1; i >= 0; i--) { if (m[j * w + i]) last = i; if (last - i <= R) t[j * w + i] = 1; } }
  for (let i = 0; i < w; i++) { let last = -1e9; for (let j = 0; j < h; j++) { if (t[j * w + i]) last = j; if (j - last <= R) o[j * w + i] = 1; } last = 1e9; for (let j = h - 1; j >= 0; j--) { if (t[j * w + i]) last = j; if (last - j <= R) o[j * w + i] = 1; } }
  return o;
}
const invert = (m) => m.map((v) => (v ? 0 : 1));
const erode = (m, w, h, R) => invert(dilate(invert(m), w, h, R));

// The 4-connected part of a mask holding any of the seed cells
function component(m, w, h, seeds) {
  const out = new Uint8Array(w * h), q = [];
  for (const k of seeds) if (m[k] && !out[k]) { out[k] = 1; q.push(k); }
  while (q.length) {
    const k = q.pop(), i = k % w, j = (k - i) / w;
    if (i > 0 && m[k - 1] && !out[k - 1]) { out[k - 1] = 1; q.push(k - 1); }
    if (i < w - 1 && m[k + 1] && !out[k + 1]) { out[k + 1] = 1; q.push(k + 1); }
    if (j > 0 && m[k - w] && !out[k - w]) { out[k - w] = 1; q.push(k - w); }
    if (j < h - 1 && m[k + w] && !out[k + w]) { out[k + w] = 1; q.push(k + w); }
  }
  return out;
}
// Separate parts of a mask: [{ cells: [k...] }]
function components(m, w, h) {
  const seen = new Uint8Array(w * h), out = [];
  for (let k0 = 0; k0 < w * h; k0++) {
    if (!m[k0] || seen[k0]) continue;
    const cells = [k0], q = [k0];
    seen[k0] = 1;
    while (q.length) {
      const k = q.pop(), i = k % w, j = (k - i) / w;
      for (const n of [i > 0 ? k - 1 : -1, i < w - 1 ? k + 1 : -1, j > 0 ? k - w : -1, j < h - 1 ? k + w : -1]) if (n >= 0 && m[n] && !seen[n]) { seen[n] = 1; cells.push(n); q.push(n); }
    }
    out.push({ cells });
  }
  return out;
}
// Fill a mask's holes (whatever the outside can't reach)
function fillHoles(m, w, h) {
  const out = new Uint8Array(w * h).fill(1), q = [];
  const visit = (k) => { if (!m[k] && out[k]) { out[k] = 0; q.push(k); } };
  for (let i = 0; i < w; i++) { visit(i); visit((h - 1) * w + i); }
  for (let j = 0; j < h; j++) { visit(j * w); visit(j * w + w - 1); }
  while (q.length) {
    const k = q.pop(), i = k % w, j = (k - i) / w;
    if (i > 0) visit(k - 1);
    if (i < w - 1) visit(k + 1);
    if (j > 0) visit(k - w);
    if (j < h - 1) visit(k + w);
  }
  return out;
}

// The outline of a single solid region (Moore neighbour tracing), as cell centres in course space
function outline(m, ras) {
  const { w, h } = ras;
  let start = -1;
  for (let k = 0; k < w * h; k++) if (m[k]) { start = k; break; }
  if (start < 0) return [];
  const at = (i, j) => i >= 0 && j >= 0 && i < w && j < h && m[j * w + i];
  const D = [[1, 0], [1, 1], [0, 1], [-1, 1], [-1, 0], [-1, -1], [0, -1], [1, -1]];
  const si = start % w, sj = (start - si) / w;
  const pts = [[si, sj]];
  let ci = si, cj = sj, back = 4; // (entered from the west)
  for (let guard = 0; guard < w * h * 4; guard++) {
    let found = -1;
    for (let t = 1; t <= 8; t++) { const d = (back + t) % 8; if (at(ci + D[d][0], cj + D[d][1])) { found = d; break; } }
    if (found < 0) break; // (a single cell)
    ci += D[found][0]; cj += D[found][1];
    back = (found + 4) % 8;
    if (ci === si && cj === sj) break;
    pts.push([ci, cj]);
  }
  return pts.map(([i, j]) => posOf(ras, i, j));
}

// Douglas-Peucker
function simplify(pts, tol) {
  if (pts.length < 4) return pts;
  const keep = new Uint8Array(pts.length);
  keep[0] = keep[pts.length - 1] = 1;
  const st = [[0, pts.length - 1]];
  while (st.length) {
    const [a, b] = st.pop();
    const [ax, az] = pts[a], [bx, bz] = pts[b], dx = bx - ax, dz = bz - az, l = Math.hypot(dx, dz) || 1;
    let best = -1, bd = tol;
    for (let k = a + 1; k < b; k++) { const d = Math.abs((pts[k][0] - ax) * dz - (pts[k][1] - az) * dx) / l; if (d > bd) { bd = d; best = k; } }
    if (best > 0) { keep[best] = 1; st.push([a, best], [best, b]); }
  }
  return pts.filter((_, k) => keep[k]);
}
// Chaikin corner cutting (closed)
function smooth(pts, n = 2) {
  for (let it = 0; it < n; it++) {
    const out = [];
    for (let k = 0; k < pts.length; k++) {
      const a = pts[k], b = pts[(k + 1) % pts.length];
      out.push([a[0] * 0.75 + b[0] * 0.25, a[1] * 0.75 + b[1] * 0.25], [a[0] * 0.25 + b[0] * 0.75, a[1] * 0.25 + b[1] * 0.75]);
    }
    pts = out;
  }
  return pts;
}
// Douglas-Peucker on a closed ring (split in two at the point furthest from its first)
function simplifyRing(ring, tol) {
  let far = 0;
  for (let k = 1; k < ring.length; k++) if (dist(ring[k], ring[0]) > dist(ring[far], ring[0])) far = k;
  if (!far) return ring;
  const a = simplify(ring.slice(0, far + 1), tol), b = simplify([...ring.slice(far), ring[0]], tol);
  return [...a, ...b.slice(1, -1)];
}
// A mask's outline as a tidy polygon (rounded to the centimetre)
function maskPolygon(m, ras, tol = 0.6) {
  const ring = outline(m, ras);
  if (ring.length < 4) return null;
  const poly = simplifyRing(smooth(simplifyRing(ring, tol), 2), 0.12);
  if (poly.length < 3) return null;
  return poly.map(([x, z]) => [Math.round(x * 100) / 100, Math.round(z * 100) / 100]);
}

// ------------------------------------------------------------------ growing a region

// Statistics of the cells in a list: mean colour and texture
function stats(d, cells) {
  let r = 0, g = 0, b = 0, t = 0;
  for (const k of cells) { r += d.sr[k]; g += d.sg[k]; b += d.sb[k]; t += d.tex[k]; }
  const n = cells.length || 1;
  return { r: r / n, g: g / n, b: b / n, tex: t / n };
}
// How unlike a seed a cell is (colour distance, texture above the seed's counting extra)
const unlike = (d, s, k) => Math.hypot(d.sr[k] - s.r, d.sg[k] - s.g, d.sb[k] - s.b) + 1.5 * Math.max(0, d.tex[k] - s.tex - 1.5);

// Grow from seed cells over cells whose cost is within each of a list of strictnesses (Infinity:
// never); returns [{ T, mask, area }]
function growSeries(d, cost, seeds, Ts) {
  const { w, h } = d, n = w * h;
  // (one flood: each cell's lowest "highest cost on the way" from a seed - a minimax path - and
  // then every strictness is a threshold on that)
  const reach = new Float32Array(n).fill(Infinity);
  const B = 256, buckets = Array.from({ length: B }, () => []);
  const bucket = (v) => Math.max(0, Math.min(B - 1, Math.floor(v)));
  for (const k of seeds) if (cost[k] < Infinity) { reach[k] = cost[k]; buckets[bucket(cost[k])].push(k); }
  for (let bi = 0; bi < B; bi++) {
    const bk = buckets[bi];
    while (bk.length) {
      const k = bk.pop(), i = k % w, j = (k - i) / w, c = reach[k];
      for (const nb of [i > 0 ? k - 1 : -1, i < w - 1 ? k + 1 : -1, j > 0 ? k - w : -1, j < h - 1 ? k + w : -1]) {
        if (nb < 0 || cost[nb] === Infinity) continue;
        const v = Math.max(c, cost[nb]);
        if (v < reach[nb]) { reach[nb] = v; const t = bucket(v); (t <= bi ? bk : buckets[t]).push(nb); }
      }
    }
  }
  return Ts.map((T) => {
    const mask = new Uint8Array(n);
    let area = 0;
    for (let k = 0; k < n; k++) if (reach[k] <= T) { mask[k] = 1; area++; }
    return { T, mask, area: area * d.px * d.px };
  });
}
// The cost of each allowed cell: how unlike the seed it is
function seedCost(d, seedStats, allowed) {
  const cost = new Float32Array(d.w * d.h);
  for (let k = 0; k < cost.length; k++) cost[k] = allowed[k] ? unlike(d, seedStats, k) : Infinity;
  return cost;
}

// Two kinds of ground told apart (the turf being traced, and what's round it): each cell's log
// likelihood of being the first rather than the second, from each one's colour and texture (median
// and spread, so stray cells in either sample count little). Returns { llr, sep } (sep: how far
// apart the two are, in spreads)
function twoClass(d, turf, other, turfFloor = 2) {
  const feats = [d.sr, d.sg, d.sb, d.tex];
  // (a small, even sample's spread is too tight to judge the rest of the turf by: at least floor)
  const robust = (cells, f, floor) => {
    const v = cells.map((k) => f[k]).sort((a, b) => a - b);
    const med = v[v.length >> 1], mad = v.map((x) => Math.abs(x - med)).sort((a, b) => a - b)[v.length >> 1];
    return { m: med, s: Math.max(floor, mad * 1.48) };
  };
  const A = feats.map((f, q) => robust(turf, f, q === 3 ? 1.5 : turfFloor)), Bs = feats.map((f) => robust(other, f, 2));
  const llr = new Float32Array(d.w * d.h);
  let sep = 0;
  for (let q = 0; q < 4; q++) sep += ((A[q].m - Bs[q].m) / Math.hypot(A[q].s, Bs[q].s)) ** 2;
  for (let k = 0; k < llr.length; k++) {
    let v = 0;
    for (let q = 0; q < 4; q++) {
      const x = feats[q][k];
      // (texture: only rougher-than counts against turf; turf smoother than its sample is still turf)
      const za = q === 3 ? Math.max(0, x - A[q].m) / A[q].s : (x - A[q].m) / A[q].s, zb = (x - Bs[q].m) / Bs[q].s;
      v += 0.5 * (Math.min(zb * zb, 25) - Math.min(za * za, 25)) + Math.log(Bs[q].s / A[q].s);
    }
    llr[k] = v;
  }
  return { llr, sep: Math.sqrt(sep) };
}

// A grown mask tidied: necks cut (opening), the seed's part kept, holes filled, edges rounded
function tidy(mask, d, seeds, open = 1.5) {
  const { w, h } = d, R = Math.max(1, Math.round(open / d.px));
  let m = dilate(erode(mask, w, h, R), w, h, R);
  m = component(m, w, h, seeds.filter((k) => m[k]).length ? seeds : seeds.flatMap((k) => { const out = []; for (let dj = -R * 2; dj <= R * 2; dj++) for (let di = -R * 2; di <= R * 2; di++) out.push(k + dj * w + di); return out.filter((q) => q >= 0 && q < w * h); }));
  m = fillHoles(m, w, h);
  return erode(dilate(m, w, h, R), w, h, R);
}

// How different a region is from the ring of ground just outside it (0-1)
function contrast(d, m, ring) {
  const { w, h } = d;
  const out = dilate(m, w, h, Math.round(ring / d.px));
  const inside = [], edge = [];
  for (let k = 0; k < w * h; k++) { if (m[k]) inside.push(k); else if (out[k]) edge.push(k); }
  if (!inside.length || !edge.length) return { c: 0, raw: 0 };
  const a = stats(d, inside), b = stats(d, edge);
  const c = Math.hypot(a.r - b.r, a.g - b.g, a.b - b.b) + 1.2 * Math.max(0, b.tex - a.tex);
  return { c: Math.min(1, c / 30), raw: c };
}
const maskArea = (m, d) => { let a = 0; for (let k = 0; k < m.length; k++) a += m[k]; return a * d.px * d.px; };
// Perimeter: edges between in and out cells
function compactness(m, d) {
  const { w, h } = d;
  let a = 0, p = 0;
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
    const k = j * w + i;
    if (!m[k]) continue;
    a++;
    if (i === 0 || !m[k - 1]) p++;
    if (i === w - 1 || !m[k + 1]) p++;
    if (j === 0 || !m[k - w]) p++;
    if (j === h - 1 || !m[k + w]) p++;
  }
  // (cell edges overcount a smooth outline by about 4/pi)
  const per = (p * Math.PI) / 4;
  return a ? (4 * Math.PI * a) / (per * per) : 0;
}
const clamp01 = (v) => Math.max(0, Math.min(1, v));

// The smoothest spot near a point (a seed on turf, not on the trees beside it): a disc of cells
function seedDisc(d, p, radius, search) {
  const [ci, cj] = cellOf(d, p), R = Math.round(radius / d.px), S = Math.round(search / d.px);
  let best = null;
  for (let dj = -S; dj <= S; dj += Math.max(1, Math.round(1 / d.px))) for (let di = -S; di <= S; di += Math.max(1, Math.round(1 / d.px))) {
    if (di * di + dj * dj > S * S) continue;
    const cells = [];
    for (let y = -R; y <= R; y++) for (let x = -R; x <= R; x++) {
      if (x * x + y * y > R * R) continue;
      const i = ci + di + x, j = cj + dj + y;
      if (i >= 0 && j >= 0 && i < d.w && j < d.h) cells.push(j * d.w + i);
    }
    if (!cells.length) continue;
    const s = stats(d, cells), greenish = s.g >= s.r * 0.9 && s.g >= s.b * 0.95 ? 0 : 6;
    // (smooth, then close to the point)
    const score = s.tex + greenish + Math.hypot(di, dj) * d.px * 0.15;
    if (!best || score < best.score) best = { score, cells, s };
  }
  return best;
}

// Pick a strictness: the last before the region spills (its area jumps); how steady the area was
// round it says how clean its edge is
function pick(series, minA, maxA, jump = 1.45) {
  let chosen = null;
  for (let k = 0; k < series.length; k++) {
    const s = series[k];
    if (s.area > maxA) break;
    const next = series[k + 1];
    if (s.area >= minA) chosen = { ...s, k };
    if (next && s.area >= minA && next.area > s.area * jump) break;
  }
  if (!chosen) return null;
  const prev = series[Math.max(0, chosen.k - 1)], next = series[Math.min(series.length - 1, chosen.k + 1)];
  const steady = clamp01(1 - (next.area - prev.area) / Math.max(1, chosen.area) / 1.2);
  return { ...chosen, steady };
}

const TS = [6, 8, 10, 12, 14, 16, 18, 20, 23, 26, 30, 34, 38, 43, 48];

// ------------------------------------------------------------------ greens, tees, fairways, bunkers

// A small mown area round a point (a green where the line ends, a tee where it starts): the turf
// there told from the ground round it (a ring ringIn-ringOut m out), grown from the seed
function traceSpot(d, at, blocked, { seedR, search, reach, ringIn, ringOut, minA, maxA, open, tol }) {
  const seed = seedDisc(d, at, seedR, search);
  if (!seed || seed.s.tex > 14) return null;
  const { w, h } = d, allowed = new Uint8Array(w * h), other = [];
  const c0 = seed.cells[Math.floor(seed.cells.length / 2)], ci = c0 % w, cj = (c0 - ci) / w;
  const R = Math.round(reach / d.px), R0 = Math.round(ringIn / d.px), R1 = Math.round(ringOut / d.px);
  for (let j = Math.max(0, cj - R1); j < Math.min(h, cj + R1); j++) for (let i = Math.max(0, ci - R1); i < Math.min(w, ci + R1); i++) {
    const k = j * w + i, r2 = (i - ci) ** 2 + (j - cj) ** 2;
    if (r2 <= R * R && !blocked[k]) allowed[k] = 1;
    if (r2 >= R0 * R0 && r2 <= R1 * R1 && (i + j) % 2 === 0) other.push(k);
  }
  const { llr, sep } = twoClass(d, seed.cells, other, 4);
  const cost = new Float32Array(w * h);
  for (let k = 0; k < cost.length; k++) cost[k] = allowed[k] ? Math.max(0, 20 - llr[k]) : Infinity;
  const taus = [-3, -2, -1, 0, 1, 2, 3, 4, 6, 8];
  const series = growSeries(d, cost, seed.cells, taus.map((t) => 20 - t));
  // (likelier this turf than not; stricter while it's too big, laxer while too small)
  let k = taus.indexOf(0);
  while (k < taus.length - 1 && series[k].area > maxA) k++;
  while (k > 0 && series[k].area < minA && series[k - 1].area <= maxA) k--;
  const p = series[k], prev = series[Math.max(0, k - 1)], next = series[Math.min(series.length - 1, k + 1)];
  const steady = clamp01(1 - (prev.area - next.area) / Math.max(1, p.area) / 0.8);
  const m = tidy(p.mask, d, seed.cells, open);
  const area = maskArea(m, d);
  if (area < minA * 0.7 || area > maxA * 1.15) return null;
  const poly = maskPolygon(m, d, tol);
  if (!poly) return null;
  // (touching the reach's edge: it ran on into the fairway or the apron)
  let rim = 0, n = 0;
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) if (m[j * w + i]) { n++; if ((i - ci) ** 2 + (j - cj) ** 2 > (R - 2) ** 2) rim++; }
  return { poly, area, mask: m, steady, sep, rim: rim / Math.max(1, n), comp: compactness(m, d), centre: centroidOf(poly) };
}

function traceGreen(d, end, before, blocked) {
  const r = traceSpot(d, end, blocked, { seedR: 4, search: 10, reach: 30, ringIn: 24, ringOut: 36, minA: 200, maxA: 1300, open: 1.5, tol: 0.5 });
  if (!r) return null;
  const conf = clamp01(0.1 + 0.3 * r.steady + 0.3 * clamp01((r.sep - 1) / 2.5) + 0.3 * clamp01((r.comp - 0.35) / 0.4)
    - r.rim * 4 - Math.max(0, dist(r.centre, end) - 12) * 0.03 - (r.area > 1100 ? 0.1 : 0) - (r.area < 250 ? 0.1 : 0));
  return { ...r, conf };
}

function traceTee(d, start, dir, blocked) {
  const r = traceSpot(d, start, blocked, { seedR: 2, search: 8, reach: 20, ringIn: 16, ringOut: 26, minA: 60, maxA: 700, open: 1, tol: 0.4 });
  if (!r) return null;
  const conf = clamp01(0.1 + 0.35 * r.steady + 0.35 * clamp01((r.sep - 1) / 2.5) + 0.2 * clamp01((r.comp - 0.3) / 0.4) - r.rim * 4);
  return { ...r, conf };
}

function traceFairway(d, line, len, greenPoly, blocked) {
  const { w, h } = d;
  // (from a third of the way, or 110 m, up to the green's front)
  const s0 = Math.min(Math.max(110, len * 0.3), len * 0.5), s1 = len - (greenPoly ? 12 : 25);
  if (s1 - s0 < 40) return null;
  // The corridor: within 40 m of the line, over that stretch; the ground beside the fairway, 26-45 m out
  const allowed = new Uint8Array(w * h), beside = [];
  const bi0 = cellOf(d, [Math.min(...line.map((p) => p[0])) - 50, Math.min(...line.map((p) => p[1])) - 50]);
  const bi1 = cellOf(d, [Math.max(...line.map((p) => p[0])) + 50, Math.max(...line.map((p) => p[1])) + 50]);
  for (let j = Math.max(0, bi0[1]); j < Math.min(h, bi1[1]); j++) for (let i = Math.max(0, bi0[0]); i < Math.min(w, bi1[0]); i++) {
    const k = j * w + i;
    if (blocked[k]) continue;
    const pr = project(line, posOf(d, i, j));
    if (pr.s < s0 - 15 || pr.s > s1 + 5) continue;
    if (pr.d < 40) allowed[k] = 1;
    if (pr.d > 26 && pr.d < 45 && (i + j) % 2 === 0) beside.push(k);
  }
  // Seeds: the smoother cells on the line (the line may cross rough at a dogleg)
  const samples = [];
  for (let s = s0; s <= s1; s += 3) {
    const [i, j] = cellOf(d, along(line, s).p);
    if (i >= 0 && j >= 0 && i < w && j < h && allowed[j * w + i]) samples.push(j * w + i);
  }
  if (samples.length < 8 || beside.length < 200) return null;
  const sorted = [...samples].sort((a, b) => d.tex[a] - d.tex[b]);
  const smooth = sorted.slice(0, Math.max(5, Math.round(sorted.length * 0.6)));
  const st = stats(d, smooth);
  if (st.tex > 16 || !(st.g >= st.r * 0.9)) return null;
  // (a disc round each seed sample: the turf's sample)
  const turf = [];
  for (const k of smooth) for (let dj = -2; dj <= 2; dj++) for (let di = -2; di <= 2; di++) { const q = k + dj * w + di; if (q >= 0 && q < w * h && allowed[q]) turf.push(q); }
  const { llr, sep } = twoClass(d, turf, beside);
  const cost = new Float32Array(w * h);
  for (let k = 0; k < cost.length; k++) cost[k] = allowed[k] ? Math.max(0, 20 - llr[k]) : Infinity;
  const seeds = smooth.filter((k) => llr[k] > 0);
  const taus = [-3, -2, -1, 0, 1, 2, 3, 4, 6, 8];
  const series = growSeries(d, cost, seeds, taus.map((t) => 20 - t));
  const L = s1 - s0, minA = L * 8, maxA = L * 60;
  // (likelier turf than not; stricter while it's too wide, laxer while too narrow)
  let k = taus.indexOf(0);
  while (k < taus.length - 1 && series[k].area / L > 48) k++;
  while (k > 0 && series[k].area / L < 18) k--;
  const p = series[k], prev = series[Math.max(0, k - 1)], next = series[Math.min(series.length - 1, k + 1)];
  const steady = clamp01(1 - (prev.area - next.area) / Math.max(1, p.area) / 0.8);
  const m = tidy(p.mask, d, seeds, 2.5);
  const area = maskArea(m, d);
  if (area < minA || area > maxA) return null;
  // (a fairway the map would draw in pieces - crossed by a stream, a path - is traced in pieces)
  const parts = components(m, w, h).filter((c) => c.cells.length * d.px * d.px >= 350);
  if (!parts.length) return null;
  // (how much of the line it covers, and how wide it is on average: over the stretch it spans
  // when it stands out clearly from the ground beside it, so a fairway broken by trees the line
  // runs through isn't counted as narrow for the gap; a blotchy trace that hardly stands out
  // isn't given that benefit)
  let on = 0;
  for (const q of samples) if (m[q]) on++;
  let spanLen = L;
  if (sep >= 1) {
    const spans = new Set();
    for (let k = 0; k < m.length; k++) if (m[k]) spans.add(Math.floor(project(line, posOf(d, k % w, Math.floor(k / w))).s / 5));
    spanLen = Math.max(40, Math.min(L, spans.size * 5));
  }
  const cover = on / samples.length, width = area / spanLen;
  const conf = clamp01(0.05 + 0.3 * steady + 0.3 * clamp01((sep - 1) / 2.5) + 0.35 * clamp01((cover - 0.4) / 0.5) - (width > 50 ? 0.2 : 0) - (width < 18 ? 0.15 : 0));
  const out = [];
  for (const c of parts) {
    const pm = new Uint8Array(w * h);
    for (const q of c.cells) pm[q] = 1;
    const poly = maskPolygon(pm, d, 0.8);
    // (a small piece off the line counts for less)
    if (poly) out.push({ poly, conf: clamp01(conf - (c.cells.length * d.px * d.px < 1200 ? 0.1 : 0)), area: polyArea(poly), mask: pm });
  }
  return out.length ? out : null;
}

// A window of the raster (cells i0..i1, j0..j1): everything describe gives, so it's worked on alone
function windowOf(d, i0, j0, i1, j1) {
  i0 = Math.max(0, i0); j0 = Math.max(0, j0); i1 = Math.min(d.w - 1, i1); j1 = Math.min(d.h - 1, j1);
  const w = i1 - i0 + 1, h = j1 - j0 + 1;
  const cut = (p) => { const o = new Float32Array(w * h); for (let j = 0; j < h; j++) o.set(p.subarray((j0 + j) * d.w + i0, (j0 + j) * d.w + i0 + w), j * w); return o; };
  return { x0: d.x0 + i0 * d.px, z0: d.z0 + j0 * d.px, w, h, px: d.px, i0, j0, L: cut(d.L), tex: cut(d.tex), sr: cut(d.sr), sg: cut(d.sg), sb: cut(d.sb) };
}

// What a pale patch m (in its window d) is like, for telling sand from a cart path, a creek's stones,
// dry grass or a gap in the trees' shade:
//   wide      its half width at its widest, m (a path's is 1.5 or so, a bunker's 4)
//   long      how long it is for its width (1: round)
//   contrast  how different it is from the 3 m of ground round it
//   greener   how much greener the ground 1-5 m out is than it is (0 on a photo with no colour)
//   dark      the part of that ground in deep shade (trees, a creek)
//   uneven    how much its brightness varies
function patchLook(d, m, med) {
  const { w, h, px } = d, cells = [], rim = [];
  for (let k = 0; k < w * h; k++) {
    if (!m[k]) continue;
    cells.push(k);
    const i = k % w, j = (k - i) / w;
    if (!i || !j || i === w - 1 || j === h - 1 || !m[k - 1] || !m[k + 1] || !m[k - w] || !m[k + w]) rim.push([i, j]);
  }
  const depth = cells.map((k) => { const i = k % w, j = (k - i) / w; let b = Infinity; for (const [x, y] of rim) b = Math.min(b, (x - i) ** 2 + (y - j) ** 2); return (Math.sqrt(b) + 0.5) * px; });
  const wide = depth.reduce((a, b) => Math.max(a, b), 0);
  const core = cells.filter((_, q) => depth[q] >= wide / 2);
  const out = dilate(m, w, h, Math.round(5 / px)), by = dilate(m, w, h, Math.round(1 / px)), ring = [];
  for (let k = 0; k < w * h; k++) if (out[k] && !by[k]) ring.push(k);
  const mid = (f, list) => { const v = list.map((k) => f[k]).sort((a, b) => a - b); return v.length ? v[v.length >> 1] : 0; };
  const green = (list) => { const r = mid(d.sr, list), g = mid(d.sg, list), b = mid(d.sb, list); return (g - (r + b) / 2) / Math.max(1, (r + g + b) / 3); };
  const Lc = mid(d.L, core);
  return {
    wide, long: (cells.length * px * px) / (4 * wide * wide), contrast: contrast(d, m, 3).raw, greener: green(ring) - green(core),
    dark: ring.filter((k) => d.L[k] < med * 0.6).length / Math.max(1, ring.length),
    uneven: Math.sqrt(core.reduce((s, k) => s + (d.L[k] - Lc) ** 2, 0) / core.length),
  };
}

// How likely such a patch is to be a bunker (0-1). The weights are fitted (logistic regression) to the
// photos of 18 mapped courses, each tried on the others' fit
export function bunkerOdds(p, colour = true) {
  const v = WEIGHTS.base + WEIGHTS.wide * Math.min(5, p.wide) + WEIGHTS.long * Math.min(6, p.long) + WEIGHTS.contrast * Math.min(160, p.contrast)
    + WEIGHTS.greener * (colour ? Math.max(-0.1, Math.min(0.3, p.greener)) : GREENER_USUAL) + WEIGHTS.dark * p.dark + WEIGHTS.uneven * Math.min(25, p.uneven);
  return 1 / (1 + Math.exp(-v));
}
const WEIGHTS = { base: -8.01, wide: 0.702, long: -0.727, contrast: 0.0552, greener: 10.71, dark: -7.01, uneven: -0.036 };
const GREENER_USUAL = 0.26;   // (a bunker's, on a photo with no colour to tell by)
export const BUNKER_MIN = 0.5;

function traceBunkers(d, line, len, end, blocked) {
  const { w, h } = d, n = w * h;
  const zone = new Uint8Array(n);
  const [ci, cj] = cellOf(d, end), R = Math.round(45 / d.px);
  const bi0 = cellOf(d, [Math.min(...line.map((p) => p[0])) - 50, Math.min(...line.map((p) => p[1])) - 50]);
  const bi1 = cellOf(d, [Math.max(...line.map((p) => p[0])) + 50, Math.max(...line.map((p) => p[1])) + 50]);
  const Ls = [];
  for (let j = Math.max(0, bi0[1]); j < Math.min(h, bi1[1]); j++) for (let i = Math.max(0, bi0[0]); i < Math.min(w, bi1[0]); i++) {
    const k = j * w + i;
    if (blocked[k]) continue;
    let ok = (i - ci) ** 2 + (j - cj) ** 2 <= R * R;
    if (!ok) { const pr = project(line, posOf(d, i, j)); ok = pr.d < 32 && pr.s > len * 0.35; }
    if (ok) { zone[k] = 1; Ls.push(d.L[k]); }
  }
  if (Ls.length < 100) return [];
  Ls.sort((a, b) => a - b);
  const med = Ls[Ls.length >> 1];
  // (looked for outside the zone too: a path or a bunker across its edge is judged whole, not by the
  // piece inside)
  // Sand: much paler than the turf round it, not green, not blue (water's glint), not grey-dark
  const sand = new Uint8Array(n);
  for (let k = 0; k < n; k++) {
    if (blocked[k]) continue;
    const r = d.sr[k], g = d.sg[k], b = d.sb[k], L = (r + g + b) / 3, hi = Math.max(r, g, b), lo = Math.min(r, g, b);
    if (L > Math.max(med * 1.45, med + 45) && L > 120 && g < r * 1.08 + 6 && b < r * 1.05 + 8 && (hi - lo) / hi < 0.45) sand[k] = 1;
  }
  const cleaned = dilate(erode(sand, w, h, 1), w, h, 1);
  // (a black and white photo: an old one, for a lost course)
  let sat = 0, seen = 0;
  for (let k = 0; k < n; k += 7) if (zone[k]) { sat += Math.max(d.sr[k], d.sg[k], d.sb[k]) - Math.min(d.sr[k], d.sg[k], d.sb[k]); seen++; }
  const colour = sat / Math.max(1, seen) > 6;
  const out = [], margin = Math.ceil(7 / d.px);
  for (const c of components(cleaned, w, h)) {
    const area = c.cells.length * d.px * d.px;
    if (area < 8 || area > 700) continue;
    if (c.cells.reduce((a, k) => a + zone[k], 0) < c.cells.length / 2) continue;
    let i0 = w, j0 = h, i1 = 0, j1 = 0;
    for (const k of c.cells) { const i = k % w, j = (k - i) / w; i0 = Math.min(i0, i); i1 = Math.max(i1, i); j0 = Math.min(j0, j); j1 = Math.max(j1, j); }
    const e = windowOf(d, i0 - margin, j0 - margin, i1 + margin, j1 + margin), m = new Uint8Array(e.w * e.h);
    for (const k of c.cells) { const i = k % w; m[((k - i) / w - e.j0) * e.w + i - e.i0] = 1; }
    const filled = fillHoles(dilate(m, e.w, e.h, 1), e.w, e.h);
    if (compactness(filled, e) < 0.25) continue;
    const poly = maskPolygon(filled, e, 0.35);
    if (!poly || polyArea(poly) < 8) continue;
    const look = patchLook(e, filled, med);
    out.push({ poly, conf: bunkerOdds(look, colour), area, look });
  }
  return out.sort((a, b) => b.conf - a.conf).slice(0, 8);
}

// ------------------------------------------------------------------ the shapes a course is missing

// holes: [{ number, line }]; features: the builder's (shapes added to it); toLL([x, z]) -> [lat, lon].
// Returns { shapes: [{ kind, pts, src, conf, forHole }], tried: { green, fairway, tee, bunker } (how
// many of each were looked for), failed: [{ hole, kind }] }
export async function traceMissing({ holes, features, toLL, log = () => {}, fetchPhoto = fetchPhotoRGB, debug = null, only = null }) {
  const missing = findMissing(holes, features);
  const todo = missing.filter((m) => !m.green || !m.fairway || !m.tee || !m.bunker);
  const shapes = [], failed = [], tried = { green: 0, fairway: 0, tee: 0, bunker: 0 };
  if (!todo.length) return { shapes, failed, tried, missing };
  log(`Tracing what the map leaves out from the aerial photo (${todo.length} hole${todo.length === 1 ? '' : 's'})…`, { step: 'trace' });
  for (const m of todo) {
    const h = holes.find((x) => x.number === m.number);
    const line = h.line, end = line[line.length - 1], start = line[0];
    const box = {
      minX: Math.min(...line.map((p) => p[0])) - 70, maxX: Math.max(...line.map((p) => p[0])) + 70,
      minZ: Math.min(...line.map((p) => p[1])) - 70, maxZ: Math.max(...line.map((p) => p[1])) + 70,
    };
    let d;
    try { d = describe(await rasterFor(box, toLL, fetchPhoto)); }
    catch (err) { log(`No aerial photo for hole ${m.number} (${err.message}): generated shapes used`); for (const k of ['green', 'fairway', 'tee', 'bunker']) if (!m[k]) failed.push({ hole: m.number, kind: k }); continue; }
    // (cells already taken: the mapped shapes - and the ones traced for this hole so far)
    debug?.(m.number, 'photo', null, d);
    // (a green or a tee may sit inside a mapped fairway's outline: fairways block only fairways)
    const blocked = new Uint8Array(d.w * d.h), blockedFw = new Uint8Array(d.w * d.h);
    const block = (poly, grow = 0, into = [blocked, blockedFw]) => {
      const xs = poly.map((p) => p[0]), zs = poly.map((p) => p[1]);
      const [i0, j0] = cellOf(d, [Math.min(...xs) - grow, Math.min(...zs) - grow]), [i1, j1] = cellOf(d, [Math.max(...xs) + grow, Math.max(...zs) + grow]);
      // (a row at a time, between the outline's crossings: a big lake's outline has thousands of points)
      for (let j = Math.max(0, j0); j <= Math.min(d.h - 1, j1); j++) {
        const z = posOf(d, 0, j)[1], cross = [];
        for (let a = 0, b = poly.length - 1; a < poly.length; b = a++) {
          const [xa, za] = poly[a], [xb, zb] = poly[b];
          if ((za > z) !== (zb > z)) cross.push(((xb - xa) * (z - za)) / (zb - za) + xa);
        }
        cross.sort((a, b) => a - b);
        for (let c = 0; c + 1 < cross.length; c += 2) {
          for (let i = Math.max(0, i0, Math.ceil((cross[c] - d.x0) / d.px - 0.5)); i <= Math.min(d.w - 1, i1) && posOf(d, i, j)[0] < cross[c + 1]; i++) for (const m of into) m[j * d.w + i] = 1;
        }
      }
    };
    const near = (f) => { const c = centroidOf(f.pts); return c[0] > box.minX - 60 && c[0] < box.maxX + 60 && c[1] > box.minZ - 60 && c[1] < box.maxZ + 60; };
    for (const k of ['green', 'fairway', 'tee', 'bunker', 'water']) for (const f of features[k] || []) if (!f.hole && f.pts?.length >= 3 && near(f)) block(f.pts, 0, k === 'fairway' ? [blockedFw] : [blocked, blockedFw]);
    const add = (kind, r) => {
      const s = { kind, pts: r.poly, src: 'photo', conf: Math.round(r.conf * 100) / 100, forHole: m.number };
      shapes.push(s);
      (features[kind] ||= []).push({ hole: false, pts: s.pts, src: 'photo', conf: s.conf, forHole: m.number });
      block(r.poly, 0, kind === 'fairway' ? [blockedFw] : [blocked, blockedFw]);
      debug?.(m.number, kind, r, d);
    };
    // green first (the fairway stops at it), then the tee, the fairway, the bunkers
    let greenPoly = null;
    if (!m.green && (!only || only.includes('green'))) {
      tried.green++;
      const r = traceGreen(d, end, line[line.length - 2], blocked);
      if (r && r.conf >= 0.2) { add('green', r); greenPoly = r.poly; } else failed.push({ hole: m.number, kind: 'green' });
    } else greenPoly = (features.green || []).find((g) => !g.hole && (inPoly(g.pts, end[0], end[1]) || dist(centroidOf(g.pts), end) < 45))?.pts || null;
    if (!m.tee && (!only || only.includes('tee'))) {
      tried.tee++;
      const next = line[1], sl = dist(start, next) || 1;
      const r = traceTee(d, start, [(next[0] - start[0]) / sl, (next[1] - start[1]) / sl], blocked);
      if (r && r.conf >= 0.2) add('tee', r); else failed.push({ hole: m.number, kind: 'tee' });
    }
    if (!m.fairway && (!only || only.includes('fairway'))) {
      tried.fairway++;
      const found = (traceFairway(d, line, m.len, greenPoly, blockedFw) || []).filter((r) => r.conf >= 0.2);
      for (const r of found) add('fairway', r);
      if (!found.length) failed.push({ hole: m.number, kind: 'fairway' });
    }
    if (!m.bunker && (!only || only.includes('bunker'))) {
      tried.bunker++;
      // (a mapped fairway's outline often runs round its bunkers: sand in one is still sand)
      const found = traceBunkers(d, line, m.len, end, blocked).filter((r) => r.conf >= BUNKER_MIN);
      for (const r of found) add('bunker', r);
    }
  }
  const n = (k) => shapes.filter((s) => s.kind === k).length;
  log(`Traced from the photo: ${[['green', 'green'], ['fairway', 'fairway'], ['tee', 'tee'], ['bunker', 'bunker']].map(([k, w]) => `${n(k)} ${w}${n(k) === 1 ? '' : 's'}`).join(', ')}`);
  return { shapes, failed, tried, missing };
}

// ------------------------------------------------------------------ fallbacks (generated shapes)

// A tee box where a hole's line starts: 12 x 7 m, square to the line
export function generatedTee(line) {
  const s = line[0], n = line[1], l = dist(s, n) || 1, f = [(n[0] - s[0]) / l, (n[1] - s[1]) / l], r = [f[1], -f[0]];
  const c = [s[0] - f[0] * 2, s[1] - f[1] * 2];
  return [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([a, b]) => [Math.round((c[0] + r[0] * a * 6 + f[0] * b * 3.5) * 100) / 100, Math.round((c[1] + r[1] * a * 6 + f[1] * b * 3.5) * 100) / 100]);
}
