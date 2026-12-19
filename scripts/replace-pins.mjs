// Moves the hole locations the course builder made up (when the map had none) on courses built
// before lib/pinspots.js: away from the green's edge and from steep slopes, as new builds place them.
//
// Only pins still where the old builder put them are moved: Thursday on the green's centre and the
// other days on their fixed rays from it (lib/builder.js before 2026-12-14). Pins from the map,
// pins moved in the course editor and holes on edited greens are left alone.
//
//   node scripts/replace-pins.mjs            what would change
//   node scripts/replace-pins.mjs --apply    change it (the files are copied to local/pin-backups first)
//
// Course sources: courses/ (development) and Documents/OpenTeeGolf/CourseSources (the game's helper);
// the game's exports (Documents/OpenTeeGolf/Courses/<id>: play.json, holes.json) are changed to match.

import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import { fileURLToPath } from 'node:url';
import { placePins } from '../lib/pinspots.js';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const DOCS = path.join(os.homedir(), 'Documents', 'OpenTeeGolf');
const SOURCES = [path.join(ROOT, 'courses'), path.join(DOCS, 'CourseSources')];
const EXPORTS = path.join(DOCS, 'Courses');
const APPLY = process.argv.includes('--apply');
const BACKUP = path.join(ROOT, 'local', 'pin-backups', new Date().toISOString().slice(0, 19).replace(/[:T]/g, '-'));

const OLD = { Friday: [-0.45, -0.35], Saturday: [0.45, 0.35], Sunday: [0.4, -0.4] };
const DAYS = ['Thursday', 'Friday', 'Saturday', 'Sunday'];

const inPoly = (poly, x, z) => {
  let s = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) s = !s;
  }
  return s;
};
const area = (poly) => { let a = 0; for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) a += poly[j][0] * poly[i][1] - poly[i][0] * poly[j][1]; return Math.abs(a / 2); };
const centroid = (poly) => {
  let a = 0, cx = 0, cz = 0;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) { const f = poly[j][0] * poly[i][1] - poly[i][0] * poly[j][1]; a += f; cx += (poly[j][0] + poly[i][0]) * f; cz += (poly[j][1] + poly[i][1]) * f; }
  return Math.abs(a) < 1e-9 ? centroid0(poly) : [cx / (3 * a), cz / (3 * a)];
};
const centroid0 = (poly) => [poly.reduce((s, p) => s + p[0], 0) / poly.length, poly.reduce((s, p) => s + p[1], 0) / poly.length];
const r2 = (v) => Math.round(v * 100) / 100;

function terrain(grid) {
  const buf = Buffer.from(grid.heights, 'base64'), hf = new Float32Array(buf.buffer, buf.byteOffset, grid.nx * grid.nz);
  return (x, z) => {
    const fx = (x - grid.minX) / grid.cell, fz = (z - grid.minZ) / grid.cell;
    const i = Math.max(0, Math.min(grid.nx - 2, Math.floor(fx))), j = Math.max(0, Math.min(grid.nz - 2, Math.floor(fz)));
    const u = Math.max(0, Math.min(1, fx - i)), v = Math.max(0, Math.min(1, fz - j)), a = (ii, jj) => hf[jj * grid.nx + ii];
    return (a(i, j) * (1 - u) + a(i + 1, j) * u) * (1 - v) + (a(i, j + 1) * (1 - u) + a(i + 1, j + 1) * u) * v;
  };
}

// The days whose pins are still the old builder's on this green ({} when Thursday isn't on its centre)
function oldGenerated(pins, gc, green) {
  const t = pins.Thursday;
  if (!t || Math.hypot(t[0] - gc[0], t[1] - gc[1]) > 0.02) return [];
  const r = Math.sqrt(area(green) / Math.PI);
  const days = ['Thursday'];
  for (const [day, [u, w]] of Object.entries(OLD)) {
    const p = pins[day];
    if (!p) continue;
    const want = Math.hypot(u, w) * r, d = Math.hypot(p[0] - gc[0], p[1] - gc[1]);
    // (the old builder halved its way in by 0.7 until the pin was on the green)
    let s = 1, hit = false;
    while (s > 0.05 && !hit) { hit = Math.abs(d - want * s) < 0.03; s *= 0.7; }
    if (hit) days.push(day);
  }
  return days;
}

function backup(file) {
  const to = path.join(BACKUP, path.relative(path.parse(file).root, file).replace(/[:\\/]+/g, '_'));
  fs.mkdirSync(BACKUP, { recursive: true });
  fs.copyFileSync(file, to);
}

const sourceIds = new Map(); // id -> [source dir]
for (const s of SOURCES) if (fs.existsSync(s)) for (const id of fs.readdirSync(s)) {
  if (fs.existsSync(path.join(s, id, `${id}.course.json`)) && fs.existsSync(path.join(s, id, `${id}.real.json`))) (sourceIds.get(id) || sourceIds.set(id, []).get(id)).push(path.join(s, id));
}

let total = 0;
for (const [id, dirs] of sourceIds) {
  for (const dir of dirs) {
    const cf = path.join(dir, `${id}.course.json`), rf = path.join(dir, `${id}.real.json`);
    const course = JSON.parse(fs.readFileSync(cf, 'utf8')), real = JSON.parse(fs.readFileSync(rf, 'utf8'));
    if (!real.grid?.heights) continue;
    const H = terrain(real.grid), greens = (real.features?.green || []).filter((g) => !g.hole && !g.inner).map((g) => g.pts);
    const moved = new Map(); // `${hole} ${day}` -> {from: [x, z], to: [x, z]}
    for (const h of course.Holes || []) {
      const gcT = h.Tees.find((t) => t.TeeType === 'GreenCenterPoint')?.Position;
      if (!gcT) continue;
      const gc = [gcT.x, gcT.z];
      const pins = Object.fromEntries(h.Pins.filter((p) => p.Position).map((p) => [p.Day, [p.Position.x, p.Position.z]]));
      // the green the old builder used: the one this centre is the centroid of
      const green = greens.find((g) => inPoly(g, gc[0], gc[1]) && Math.hypot(...centroid(g).map((v, k) => v - gc[k])) < 0.02);
      if (!green) continue;
      const days = oldGenerated(pins, gc, green);
      if (!days.length) continue;
      // the line of play into the green: from the last aim point, else the back tee
      const aims = ['AimPoint2', 'AimPoint1'].map((n) => h.Tees.find((t) => t.TeeType === n)?.Position).filter(Boolean);
      const tees = h.Tees.filter((t) => t.Position && !/^(AimPoint|GreenCenter)/.test(t.TeeType)).map((t) => t.Position);
      const back = aims[0] || tees.sort((a, b) => Math.hypot(b.x - gc[0], b.z - gc[1]) - Math.hypot(a.x - gc[0], a.z - gc[1]))[0];
      if (!back) continue;
      const fl = Math.hypot(gc[0] - back.x, gc[1] - back.z) || 1, fwd = [(gc[0] - back.x) / fl, (gc[1] - back.z) / fl];
      const keep = DAYS.filter((d) => !days.includes(d) && pins[d]).map((d) => pins[d]);
      const placed = placePins(green, fwd, [fwd[1], -fwd[0]], H, keep);
      if (!placed) continue;
      for (const day of days) {
        const to = [r2(placed[day][0]), r2(placed[day][1])];
        // (written even when it hardly moves, so the next run doesn't take it for the old builder's)
        if (Math.hypot(to[0] - gc[0], to[1] - gc[1]) <= 0.02) to[0] = r2(to[0] + 0.05);
        moved.set(`${h.HoleNumber} ${day}`, { from: pins[day], to });
        const p = h.Pins.find((q) => q.Day === day);
        p.Position = { x: to[0], y: Math.round(H(to[0], to[1]) * 1000) / 1000, z: to[1] };
      }
    }
    const holesTouched = new Set([...moved.keys()].map((k) => k.split(' ')[0]));
    console.log(`${id} (${path.basename(path.dirname(dir))}): ${moved.size} pins on ${holesTouched.size} holes`);
    total += moved.size;
    if (!moved.size || !APPLY) continue;
    backup(cf);
    fs.writeFileSync(cf, JSON.stringify(course, null, 1));

    // the game's export of this course, where its pins are the ones moved
    const ed = path.join(EXPORTS, id), pf = path.join(ed, 'play.json'), hf = path.join(ed, 'holes.json');
    if (!fs.existsSync(pf) || !fs.existsSync(hf)) continue;
    const play = JSON.parse(fs.readFileSync(pf, 'utf8')), ue = JSON.parse(fs.readFileSync(hf, 'utf8'));
    let n = 0;
    for (const ph of play.holes) {
      const uh = ue.find((u) => u.number === ph.number);
      if (!uh?.green || !ph.greenCenter) continue;
      // (UE centimetres: x = (X - X0) * 100, y = (Z1 - Z) * 100, z = (height - base) * 100)
      const X0 = ph.greenCenter.x - uh.green.x / 100, Z1 = ph.greenCenter.z + uh.green.y / 100, base = ph.greenCenter.y - uh.green.z / 100;
      const lift = ph.greenCenter.y - H(ph.greenCenter.x, ph.greenCenter.z);
      for (const day of DAYS) {
        const m = moved.get(`${ph.number} ${day}`), p = ph.pins?.[day];
        if (!m || !p || Math.hypot(p.x - m.from[0], p.z - m.from[1]) > 0.05) continue;
        const y = Math.round((H(m.to[0], m.to[1]) + lift) * 1000) / 1000;
        ph.pins[day] = { x: m.to[0], y, z: m.to[1] };
        uh.pins[day] = { x: Math.round((m.to[0] - X0) * 100), y: Math.round((Z1 - m.to[1]) * 100), z: Math.round((y - base) * 100) };
        n++;
      }
      const maxPin = Math.max(0, ...Object.values(ph.pins).map((p) => Math.hypot(p.x - ph.greenCenter.x, p.z - ph.greenCenter.z)));
      ph.greenR = Math.round(Math.min(24, Math.max(12, maxPin / 0.82 + 3)) * 1000) / 1000;
    }
    if (n) {
      backup(pf); backup(hf);
      fs.writeFileSync(pf, JSON.stringify(play));
      fs.writeFileSync(hf, JSON.stringify(ue, null, 1));
      console.log(`  and ${n} in the game's copy`);
    }
  }
}
console.log(APPLY ? `Moved ${total} pins${total ? ` (originals in ${BACKUP})` : ''}` : `${total} pins would move - run with --apply to move them`);
