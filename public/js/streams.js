// Streams and rivers drawn from a mapped centre line (lib/builder.js riverRibbon) are stored as
// ribbons in pieces of about 150 m: each piece's outline is its left bank, then its right bank
// backwards. The centre lines are mapped as a few straight stretches, so the bends are sharp
// corners. Here the pieces of each stream are joined back into one centre line, smoothed into
// gentle curves, and cut into pieces again. Each new piece keeps { chain, i0, i1 }: its stretch
// of the smoothed line (samples every 2 m: pts, hw half widths, s distance along), which the game
// uses to lay a proper stream mesh down the channel.
// Water areas mapped as outlines (riverbanks) are only rounded off a little. Ribbons fitted to
// the aerial photo (riverbanks.js, marked banks) vary in width and wander off the mapped line;
// they're read the same way.

const STEP = 2;
// Narrowest a stream is drawn (half width, m): a small creek, 2.5 m across. The export cuts its banks
// into the landscape along the outline itself (export-unreal.js), whose points are about a metre
// apart: across a narrower channel there'd often be none inside it, and the ground would span it.
export const MIN_HW = 1.25;
// Turn the downhill gradient into a visible current. A 1% drop is about 0.9 m/s; steeper runs
// accelerate quickly, with a practical cap before waterfalls become excessively fast.
export const flowSpeed = (slope) => Math.min(4.5, 0.16 + Math.max(0, slope) * 72);
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);

// Pools and riffles: a creek's bed isn't one depth all along. It shallows over riffles, where the
// water runs quick and broken over the stones, and deepens into slow pools between them, a few
// tens of metres apart. riffle(x, z): 1 over a riffle .. 0 in a pool (smooth value noise, so it
// comes and goes along the stream); streamDepth(x, z): how far below the water the bed goes there
// (course.js carves the channel to it); the current runs faster over the riffles (streamFlow).
const hash = (i, j) => { const s = Math.sin(i * 127.1 + j * 311.7) * 43758.5453; return s - Math.floor(s); };
function wobble(x, z) {
  const i = Math.floor(x), j = Math.floor(z), u = x - i, v = z - j, su = u * u * (3 - 2 * u), sv = v * v * (3 - 2 * v);
  const a = hash(i, j), b = hash(i + 1, j), c = hash(i, j + 1), d = hash(i + 1, j + 1);
  return a + (b - a) * su + (c - a) * sv + (a - b - c + d) * su * sv;
}
export function riffle(x, z) {
  const n = wobble(x * 0.045 + 13.7, z * 0.045 - 5.1);
  const t = Math.min(1, Math.max(0, (0.48 - n) / 0.22));
  return t * t * (3 - 2 * t);
}
export const streamDepth = (x, z) => 1.3 - 0.95 * riffle(x, z);

// A ribbon's centre line and half widths, or null if the outline isn't one (any width will do
// for one fitted to the photo; a mapped one is the same width all along)
function asRibbon(pts, banks = false) {
  const n = pts.length, m = n / 2;
  if (n < 4 || n % 2) return null;
  const centre = [], hw = [];
  for (let i = 0; i < m; i++) {
    const l = pts[i], r = pts[n - 1 - i];
    centre.push([(l[0] + r[0]) / 2, (l[1] + r[1]) / 2]);
    hw.push(dist(l, r) / 2);
  }
  const sorted = [...hw].sort((a, b) => a - b), med = sorted[m >> 1];
  if (!(med > 0.5) || (!banks && hw.some((w) => Math.abs(w - med) > med * 0.15))) return null;
  return { centre, hw };
}

// Points (with a value each) every `step` metres along a line
function resample(pts, vals, step) {
  const out = [[...pts[0]]], ov = [vals[0]];
  let carry = 0;
  for (let i = 1; i < pts.length; i++) {
    const a = pts[i - 1], b = pts[i], len = dist(a, b);
    let t = step - carry;
    while (t <= len) {
      const k = t / len;
      out.push([a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k]); ov.push(vals[i - 1] + (vals[i] - vals[i - 1]) * k);
      t += step;
    }
    carry = len - (t - step);
  }
  if (dist(out[out.length - 1], pts[pts.length - 1]) > step * 0.3) { out.push([...pts[pts.length - 1]]); ov.push(vals[vals.length - 1]); }
  else { out[out.length - 1] = [...pts[pts.length - 1]]; ov[ov.length - 1] = vals[vals.length - 1]; }
  return [out, ov];
}

// Moving average over r samples each side, narrowing at the ends so they stay put (that's where
// a stream meets a pond, or runs off the map)
function smoothLine(pts, vals, r, passes) {
  let p = pts, v = vals;
  for (let pass = 0; pass < passes; pass++) {
    const np = [], nv = [];
    for (let i = 0; i < p.length; i++) {
      const k = Math.min(r, i, p.length - 1 - i);
      let x = 0, z = 0, w = 0;
      for (let j = i - k; j <= i + k; j++) { x += p[j][0]; z += p[j][1]; w += v[j]; }
      const c = 2 * k + 1;
      np.push([x / c, z / c]); nv.push(w / c);
    }
    p = np; v = nv;
  }
  return [p, v];
}

// Unit normals (to the left) along a line, from the neighbouring samples
export const lineNormals = (pts) => pts.map((p, i) => {
  const a = pts[Math.max(0, i - 1)], b = pts[Math.min(pts.length - 1, i + 1)], l = dist(a, b) || 1;
  return [-(b[1] - a[1]) / l, (b[0] - a[0]) / l];
});

// Corner-cutting for a closed outline
function chaikin(ring, passes) {
  let p = ring;
  for (let k = 0; k < passes; k++) {
    const q = [];
    for (let i = 0; i < p.length; i++) {
      const a = p[i], b = p[(i + 1) % p.length];
      q.push([a[0] * 0.75 + b[0] * 0.25, a[1] * 0.75 + b[1] * 0.25], [a[0] * 0.25 + b[0] * 0.75, a[1] * 0.25 + b[1] * 0.75]);
    }
    p = q;
  }
  return p;
}

// The streams in a list of water features, joined up and smoothed: chains of { pts (every 2 m),
// hw (half widths), s (distance along), nrm (unit normals to the left), pieces (the features they
// came from), banks (all fitted to the photo) }; rest: everything else, as it was
export function streamChains(list) {
  const rest = [], ribbons = [];
  for (const f of list || []) {
    const r = f.flow && !f.hole ? asRibbon(f.pts, f.banks) : null;
    if (r) ribbons.push({ ...r, f });
    else rest.push(f);
  }
  // Join the pieces: one starts where another ends
  const next = ribbons.map((r) => ribbons.findIndex((o) => o !== r && dist(o.centre[0], r.centre[r.centre.length - 1]) < 0.3));
  const hasPrev = new Set(next.filter((i) => i >= 0));
  const used = new Set();
  const chains = [];
  const follow = (start) => {
    const pts = [], hw = [];
    const pieces = [];
    for (let i = start; i >= 0 && !used.has(i); i = next[i]) {
      used.add(i);
      const r = ribbons[i], skip = pts.length ? 1 : 0;
      pts.push(...r.centre.slice(skip)); hw.push(...r.hw.slice(skip));
      pieces.push(r.f);
    }
    if (pts.length >= 2) chains.push({ pts, hw, pieces });
    else rest.push(...pieces);
  };
  ribbons.forEach((r, i) => { if (!hasPrev.has(i)) follow(i); });
  ribbons.forEach((r, i) => { if (!used.has(i)) follow(i); }); // (loops)

  return { rest, chains: chains.map((c) => {
    // Smooth over about 12 m each side: sharp mapped corners become gentle bends. (Less for a
    // narrow stream: its bends are tighter, and smoothed as much it would leave its own channel)
    let [pts, hw] = resample(c.pts, c.hw, 1);
    const r = Math.round(Math.min(12, Math.max(5, Math.max(...c.hw) * 3)));
    [pts, hw] = smoothLine(pts, hw, r, 2);
    [pts, hw] = resample(pts, hw, STEP);
    const s = [0];
    for (let i = 1; i < pts.length; i++) s.push(s[i - 1] + dist(pts[i - 1], pts[i]));
    return { pts, hw, s, nrm: lineNormals(pts), pieces: c.pieces, banks: c.pieces.every((f) => f.banks) };
  }) };
}

// list: the course's mapped water ({ hole, pts, flow }); returns it with the streams smoothed
export function prepareStreams(list) {
  const { chains, rest } = streamChains(list);
  // (water areas: rounded off a little)
  const out = rest.map((f) => (f.flow && !f.hole ? { ...f, pts: chaikin(f.pts, 2) } : f));
  for (const { pts, hw, s, nrm } of chains) {
    const chain = { pts, hw, s, nrm };
    // Pieces of 75 samples (150 m), each sharing its end row with the next
    for (let i0 = 0; i0 < pts.length - 1; i0 += 75) {
      const i1 = Math.min(pts.length - 1, i0 + 75), left = [], right = [];
      for (let i = i0; i <= i1; i++) {
        const [x, z] = pts[i], [nx, nz] = nrm[i], w = Math.max(MIN_HW, hw[i]);
        left.push([x + nx * w, z + nz * w]); right.push([x - nx * w, z - nz * w]);
      }
      out.push({ hole: false, flow: true, pts: [...left, ...right.reverse()], ribbon: { chain, i0, i1 } });
    }
  }
  return out;
}

// Once each piece knows its water level: which way each stream runs (towards its lower end), how
// fast at each sample (from the slope over 50 m), and how sharply it drops over short stretches.
// Adds to each chain: level, down (distance downstream), speed and fall.
export function streamFlow(pieces) {
  const chains = new Set();
  for (const f of pieces) {
    const { chain, i0, i1 } = f.ribbon;
    chain.level ||= new Float32Array(chain.pts.length);
    for (let i = i0; i <= i1; i++) chain.level[i] = f.levelAt(...chain.pts[i]);
    chains.add(chain);
  }
  for (const c of chains) {
    const n = c.pts.length, len = c.s[n - 1];
    const dir = c.level[0] >= c.level[n - 1] ? 1 : -1;
    c.down = c.s.map((s) => (dir > 0 ? s : len - s));
    const K = Math.round(25 / STEP), raw = [], falls = [];
    for (let i = 0; i < n; i++) {
      const a = Math.max(0, i - K), b = Math.min(n - 1, i + K);
      const slope = b > a ? ((c.level[a] - c.level[b]) * dir) / (c.s[b] - c.s[a]) : 0;
      // (and quicker over the riffles, where the same water squeezes through less depth)
      raw.push(flowSpeed(slope) + 1.3 * riffle(...c.pts[i]));
      const fa = Math.max(0, i - 1), fb = Math.min(n - 1, i + 1);
      falls.push(fb > fa ? Math.abs(c.level[fa] - c.level[fb]) / (c.s[fb] - c.s[fa]) : 0);
    }
    [, c.speed] = smoothLine(c.pts, raw, 5, 1);
    [, c.fall] = smoothLine(c.pts, falls, 3, 1);
  }
}
