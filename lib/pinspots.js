// Hole locations on a green when the map has none: where a greenkeeper would cut them - well in
// from the edge, on a flat part of the green and back from any steep slope (a tier, a false front,
// a bank running down to water), with the four days spread front / back / left / right.
//
// green: polygon [[x, z], ...]; fwd / right: unit vectors of the line of play at the green;
// heightAt(x, z): the terrain (m); keep: holes already there (mapped ones) to stay apart from. Returns { Thursday: [x, z], ... }.

const DAYS = { Thursday: [0, 0], Friday: [-0.45, -0.35], Saturday: [0.45, 0.35], Sunday: [0.4, -0.4] };

// What counts as a good spot (relaxed step by step on small or rolling greens)
const EDGE_M = 4.5;     // in from the edge (about five paces)
const FLAT = 0.03;      // the ground around the hole no steeper than 3%
const STEEP = 0.07;     // a slope this steep or more is a tier or a bank...
const STEEP_CLEAR = 5;  // ...and the hole is kept this far from it
const SPREAD_M = 6;     // the days' holes apart from each other

function edgeDistance(poly, x, z) {
  let best = Infinity;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [ax, az] = poly[j], [bx, bz] = poly[i];
    const dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz || 1;
    const t = Math.max(0, Math.min(1, ((x - ax) * dx + (z - az) * dz) / l2));
    best = Math.min(best, Math.hypot(x - (ax + dx * t), z - (az + dz * t)));
  }
  return best;
}

function inPoly(poly, x, z) {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
}

export function placePins(green, fwd, right, heightAt, keep = []) {
  let minX = Infinity, maxX = -Infinity, minZ = Infinity, maxZ = -Infinity, cx = 0, cz = 0;
  for (const [x, z] of green) { minX = Math.min(minX, x); maxX = Math.max(maxX, x); minZ = Math.min(minZ, z); maxZ = Math.max(maxZ, z); }
  // spots on a 1 m grid over the green (and a little past it, for the slope around the edge)
  const step = 1, pad = STEEP_CLEAR + 2;
  const nx = Math.ceil((maxX - minX + 2 * pad) / step) + 1, nz = Math.ceil((maxZ - minZ + 2 * pad) / step) + 1;
  const x0 = minX - pad, z0 = minZ - pad;
  // slope at each grid point: the fall across 2 m each way
  const grad = new Float32Array(nx * nz);
  for (let j = 0; j < nz; j++) for (let i = 0; i < nx; i++) {
    const x = x0 + i * step, z = z0 + j * step;
    const gx = (heightAt(x + 2, z) - heightAt(x - 2, z)) / 4, gz = (heightAt(x, z + 2) - heightAt(x, z - 2)) / 4;
    grad[j * nx + i] = Math.hypot(gx, gz) || 0;
  }
  const spots = [];
  let n = 0;
  for (let j = 0; j < nz; j++) for (let i = 0; i < nx; i++) {
    const x = x0 + i * step, z = z0 + j * step;
    if (!inPoly(green, x, z)) continue;
    cx += x; cz += z; n++;
    // the worst slope within 1.5 m (the hole's own ground) and the nearest steep slope
    let local = 0, steepAt = Infinity;
    const r = Math.ceil(STEEP_CLEAR + 1);
    for (let dj = -r; dj <= r; dj++) for (let di = -r; di <= r; di++) {
      const ii = i + di, jj = j + dj;
      if (ii < 0 || jj < 0 || ii >= nx || jj >= nz) continue;
      const d = Math.hypot(di, dj) * step, g = grad[jj * nx + ii];
      if (d <= 1.5) local = Math.max(local, g);
      if (g >= STEEP) steepAt = Math.min(steepAt, d);
    }
    spots.push({ x, z, edge: edgeDistance(green, x, z), local, steepAt });
  }
  if (!spots.length) return null;
  cx /= n; cz /= n;
  const maxEdge = Math.max(...spots.map((s) => s.edge));
  const r = Math.sqrt(n * step * step / Math.PI);
  const pins = {};
  const taken = [...keep];
  for (const [day, [u, w]] of Object.entries(DAYS)) {
    // where this day's hole would go on a flat round green, pulled a little in
    const tx = cx + (fwd[0] * u + right[0] * w) * r * 0.8, tz = cz + (fwd[1] * u + right[1] * w) * r * 0.8;
    let pick = null;
    // the strict rules first; a small or rolling green relaxes them until a spot is found
    // (keeping the days apart gives way first: two holes close together beat one by a bank)
    for (const k of [1, 0.8, 0.6, 0.45, 0.3]) {
      const edgeMin = Math.min(EDGE_M * k, maxEdge * 0.7);
      const good = spots.filter((s) => s.edge >= edgeMin && s.local <= FLAT / k && s.steepAt >= STEEP_CLEAR * k);
      for (const spread of [SPREAD_M, SPREAD_M / 2, 0]) {
        const ok = good.filter((s) => taken.every((t) => Math.hypot(t[0] - s.x, t[1] - s.z) >= spread));
        if (ok.length) { pick = ok.reduce((a, b) => (Math.hypot(a.x - tx, a.z - tz) <= Math.hypot(b.x - tx, b.z - tz) ? a : b)); break; }
      }
      if (pick) break;
    }
    // nothing qualifies: the flattest spot well inside, near where it was meant to be
    if (!pick) {
      const score = (s) => s.local * 40 - Math.min(s.edge, EDGE_M) - Math.min(s.steepAt, STEEP_CLEAR) * 0.5 + Math.hypot(s.x - tx, s.z - tz) * 0.05;
      pick = spots.reduce((a, b) => (score(a) <= score(b) ? a : b));
    }
    pins[day] = [pick.x, pick.z];
    taken.push(pins[day]);
  }
  return pins;
}
