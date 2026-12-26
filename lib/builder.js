// Course builder: makes a playable course (course JSON + real terrain) for any golf course
// mapped in OpenStreetMap.
//
// Course space is a local metric frame: x = east, z = north (meters), y = height above the lowest
// point of the area. That matches the convention the rest of the app uses.

import fs from 'node:fs';
import path from 'node:path';
import {
  ROOT, fetchCourseElement, fetchCourseFeatures, AREA_PAD, localFrame, convertFeatures, closeRings, rings,
  fetchElevation, buildGrid,
  courseName as osmCourseName,
} from './realdata.js';
import { geoFromFunction } from './imagery.js';
import { findSea } from './seawater.js';
import { placePins } from './pinspots.js';
import { makeCourseData } from '../public/js/coursefile.js';
import { findMissing, describeMissing, traceMissing, generatedTee, assignTees, project } from './phototrace.js';
import { readProject, lostCourseData, photoFetcher, oldPhotoWater } from './lostcourse.js';

// (OTG_COURSES_DIR: the Unreal game's helper keeps them in Documents\OpenTeeGolf: lib/helper.js)
export const BUILT_DIR = process.env.OTG_COURSES_DIR || path.join(ROOT, 'courses');
const CELL = 2;
const MARGIN = 120;

// ------------------------------------------------------------------ geometry helpers

const centroid = (poly) => {
  let a = 0, cx = 0, cz = 0;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const f = poly[j][0] * poly[i][1] - poly[i][0] * poly[j][1];
    a += f; cx += (poly[j][0] + poly[i][0]) * f; cz += (poly[j][1] + poly[i][1]) * f;
  }
  if (Math.abs(a) < 1e-9) return [poly.reduce((s, p) => s + p[0], 0) / poly.length, poly.reduce((s, p) => s + p[1], 0) / poly.length];
  return [cx / (3 * a), cz / (3 * a)];
};
const area = (poly) => {
  let a = 0;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) a += poly[j][0] * poly[i][1] - poly[i][0] * poly[j][1];
  return Math.abs(a / 2);
};
// A centre line (in flow order) widened into water polygons, in pieces of about 150 m so each
// stays a simple shape. Each piece keeps its stretch of centre line. Very narrow ditches are drawn
// at least 2.5 m wide so they read on the terrain.
export function riverRibbon(line, width) {
  const hw = Math.max(2.5, width) / 2;
  // Even spacing (about 4 m) so the outline follows bends smoothly
  const pts = [line[0]];
  for (let i = 1; i < line.length; i++) {
    const [ax, az] = line[i - 1], [bx, bz] = line[i], n = Math.max(1, Math.round(Math.hypot(bx - ax, bz - az) / 4));
    for (let k = 1; k <= n; k++) pts.push([ax + ((bx - ax) * k) / n, az + ((bz - az) * k) / n]);
  }
  const r2 = (v) => Math.round(v * 100) / 100;
  const out = [];
  const piece = Math.max(2, Math.round(150 / 4));
  for (let s = 0; s < pts.length - 1; s += piece) {
    const seg = pts.slice(s, Math.min(pts.length, s + piece + 1));
    const left = [], right = [];
    for (let i = 0; i < seg.length; i++) {
      const a = seg[Math.max(0, i - 1)], b = seg[Math.min(seg.length - 1, i + 1)];
      // (the neighbours outside the piece keep the joins between pieces lined up)
      const pa = i === 0 && s > 0 ? pts[s - 1] : a, pb = i === seg.length - 1 && s + i + 1 < pts.length ? pts[s + i + 1] : b;
      let dx = pb[0] - pa[0], dz = pb[1] - pa[1];
      const l = Math.hypot(dx, dz) || 1;
      dx /= l; dz /= l;
      left.push([r2(seg[i][0] - dz * hw), r2(seg[i][1] + dx * hw)]);
      right.push([r2(seg[i][0] + dz * hw), r2(seg[i][1] - dx * hw)]);
    }
    out.push({ hole: false, pts: [...left, ...right.reverse()], flow: true, line: seg.map(([x, z]) => [r2(x), r2(z)]) });
  }
  return out;
}

export function pointInPoly(poly, x, z) {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
}
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
function convexHull(points) {
  const p = [...points].sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const cross = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const lower = [], upper = [];
  for (const q of p) { while (lower.length >= 2 && cross(lower[lower.length - 2], lower[lower.length - 1], q) <= 0) lower.pop(); lower.push(q); }
  for (const q of p.reverse()) { while (upper.length >= 2 && cross(upper[upper.length - 2], upper[upper.length - 1], q) <= 0) upper.pop(); upper.push(q); }
  return lower.slice(0, -1).concat(upper.slice(0, -1));
}
// Inside a polygon, or within m metres of its edge. (Not grow, for a course's boundary: where that cuts
// inward, pushing it away from its middle moves it into the course - Hobbit's Glen lost its 14th so)
export function withinPoly(poly, x, z, m) {
  if (pointInPoly(poly, x, z)) return true;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [ax, az] = poly[j], dx = poly[i][0] - ax, dz = poly[i][1] - az;
    const t = Math.max(0, Math.min(1, ((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz || 1)));
    if (Math.hypot(x - ax - t * dx, z - az - t * dz) <= m) return true;
  }
  return false;
}
// Push a polygon outward from its centroid (cheap buffer: only for round, convex shapes)
const grow = (poly, m) => { const c = centroid(poly); return poly.map(([x, z]) => { const d = Math.hypot(x - c[0], z - c[1]) || 1; return [x + ((x - c[0]) / d) * m, z + ((z - c[1]) / d) * m]; }); };

export const teeNamesFor = (n) => [
  [], ['White'], ['Blue', 'Red'], ['Blue', 'White', 'Red'], ['Black', 'Blue', 'White', 'Red'],
  ['Black', 'Blue', 'White', 'Green', 'Red'],
][Math.min(n, 5)];

export const slug = (s) => s.normalize('NFKD').replace(/[^\w\s-]/g, '').trim().replace(/\s+/g, '_').slice(0, 60) || 'course';

// The folder a course is built in, named after it in plain letters. A name with none (Korean, Japanese,
// Arabic..) goes by its English name on the map, or its number there. Never another course's folder: when the
// name is taken, the map's number goes on the end. Built before (the same place on the map): the same folder.
export function courseFolder(name, { type, id, tags = {} }, root = BUILT_DIR) {
  const plain = [name, tags['name:en'], tags.int_name].map((n) => slug(n || '')).filter((n) => n !== 'course' && /[a-z]/i.test(n));
  const base = plain[0] || 'course';
  const own = `${base}_${id}`;
  // (null: nothing built there; false: another course, or one that can't be read)
  const mine = (folder) => {
    let text;
    try { text = fs.readFileSync(path.join(root, folder, `${folder}.course.json`), 'utf8'); } catch (err) { return err.code === 'ENOENT' ? null : false; }
    try {
      const b = JSON.parse(text.replace(/^\uFEFF/, '')).GolfSimBuilder;
      return !!b && b.osmType === type && String(b.osmId) === String(id);
    } catch { return false; }
  };
  // ('course': what every name with no plain letters became before)
  for (const f of [base, own, slug(name), 'course']) if (mine(f)) return f;
  if (base !== 'course' && mine(base) === null) return base;
  for (let f = own, n = 2; ; f = `${own}_${n++}`) if (mine(f) === null) return f;
}

// ------------------------------------------------------------------ OSM analysis (shared by check + build)

// The area built (lat/lon): the course's own bounding box and a little round it, unless the player
// drew one (the builder's "Choose what to build": everything mapped in it, a neighbouring course too)
export const MAX_AREA_DEG = 0.12;   // (about 13 km north to south: past that the downloads are huge)
export function cleanArea(a) {
  if (!a) return null;
  const v = ['minlat', 'minlon', 'maxlat', 'maxlon'].map((k) => +a[k]);
  if (!v.every(Number.isFinite)) return null;
  let [minlat, minlon, maxlat, maxlon] = v;
  if (minlat > maxlat) [minlat, maxlat] = [maxlat, minlat];
  if (minlon > maxlon) [minlon, maxlon] = [maxlon, minlon];
  if (maxlat - minlat < 0.0005 || maxlon - minlon < 0.0005) return null;
  const cut = (lo, hi) => { const m = (lo + hi) / 2, h = Math.min(MAX_AREA_DEG, hi - lo) / 2; return [m - h, m + h]; };
  [minlat, maxlat] = cut(minlat, maxlat);
  [minlon, maxlon] = cut(minlon, maxlon);
  return { minlat, minlon, maxlat, maxlon };
}

// (fixedFrame { lat0, lon0 }: course space centred there, not on the boundary's middle - a shared course rebuilt
// where its sharer had it, so their shapes land where they drew them even if the map has changed since)
export async function loadOsm(osmType, osmId, log, chosenArea = null, fixedFrame = null) {
  const pick = cleanArea(chosenArea);
  log('Finding the course boundary…', { step: 'boundary' });
  const el = await fetchCourseElement(osmType, osmId, log);
  const bounds = el.bounds;
  const box = pick || { minlat: bounds.minlat - AREA_PAD, minlon: bounds.minlon - AREA_PAD, maxlat: bounds.maxlat + AREA_PAD, maxlon: bounds.maxlon + AREA_PAD };
  log('Downloading greens, fairways, bunkers, tees and water…', { step: 'features' });
  const osm = await fetchCourseFeatures(pick || bounds, log, pick ? 0 : AREA_PAD, !!pick);
  const mid = pick || bounds;
  const frame = Number.isFinite(fixedFrame?.lat0) && Number.isFinite(fixedFrame?.lon0)
    ? localFrame(fixedFrame.lat0, fixedFrame.lon0)
    : localFrame((mid.minlat + mid.maxlat) / 2, (mid.minlon + mid.maxlon) / 2);
  // Course boundary polygon(s) in course space
  const outline = (e) => {
    if (e.type === 'way' && e.geometry?.length >= 3) return e.geometry.map((p) => frame.toEN(p.lat, p.lon));
    if (e.type === 'relation' && e.members) {
      const outers = closeRings(rings(e).filter((r) => r.role !== 'inner')).map((r) => r.pts.map((p) => frame.toEN(p.lat, p.lon)));
      return outers.sort((a, b) => area(b) - area(a))[0] || null;
    }
    return null;
  };
  const own = outline(el);
  let boundary = own;
  // (a boundary mapped as more than one area - a course split by a road or a creek, its holes in
  // two parts: every part is the course's, not just the biggest; the out of bounds then goes round
  // all of it, as for a box round more than one course)
  const ownParts = el.type === 'relation' && el.members
    ? closeRings(rings(el).filter((r) => r.role !== 'inner')).map((r) => r.pts.map((p) => frame.toEN(p.lat, p.lon))).filter((pts) => pts.length >= 3 && area(pts) > 2000)
    : [];
  // (a box drawn round more than one course: each course in it whose middle is in the box, built
  // as one - the out of bounds then goes round all of it)
  const [bx0, bz0] = frame.toEN(box.minlat, box.minlon), [bx1, bz1] = frame.toEN(box.maxlat, box.maxlon);
  const inBox = (p) => !pick || (p[0] >= bx0 && p[0] <= bx1 && p[1] >= bz0 && p[1] <= bz1);
  const courses = ownParts.length > 1 ? ownParts.map((pts) => ({ name: osmCourseName(el.tags) || '', pts }))
    : boundary ? [{ name: osmCourseName(el.tags) || '', pts: boundary }] : [];
  if (ownParts.length > 1) boundary = null;
  if (pick) {
    for (const e of osm.elements) {
      if (e.tags?.leisure !== 'golf_course' || (e.type === el.type && e.id === el.id)) continue;
      const pts = outline(e);
      if (pts && inBox(centroid(pts))) courses.push({ name: osmCourseName(e.tags) || 'Neighbouring course', pts });
    }
    if (courses.length > 1) boundary = null;
  }
  // (the course's own boundary missing: nothing to tell its shapes from a neighbour's but the box)
  const fences = own ? courses.map((c) => c.pts) : null;
  const inCourse = (p) => inBox(p) && (!fences || fences.some((f) => withinPoly(f, p[0], p[1], 30)));
  const courseAt = (p) => fences && courses.length > 1 ? ((courses.find((c) => pointInPoly(c.pts, p[0], p[1])) || courses.find((c) => withinPoly(c.pts, p[0], p[1], 30)))?.name || '') : '';
  const holeLines = osm.elements
    .filter((e) => e.tags?.golf === 'hole' && e.geometry?.length >= 2)
    .map((e) => ({
      ref: e.tags.ref, par: +e.tags.par || null, handicap: +e.tags.handicap || null,
      group: e.tags['golf:course:name'] || e.tags['golf:course'] || courseAt(frame.toEN(e.geometry[e.geometry.length - 1].lat, e.geometry[e.geometry.length - 1].lon)),
      pts: e.geometry.map((p) => frame.toEN(p.lat, p.lon)),
      name: e.tags.name || '',
    }))
    .filter((h) => inCourse(h.pts[h.pts.length - 1]));
  // (two rounds mapped with the same hole numbers: a set each)
  splitRounds(holeLines);
  // Where the holes are cut, where they're mapped (golf=pin: a point on the green)
  const pinPts = osm.elements
    .filter((e) => e.type === 'node' && e.tags?.golf === 'pin' && Number.isFinite(e.lat))
    .map((e) => frame.toEN(e.lat, e.lon))
    .filter((p) => inCourse(p));
  const { features, trees, treeRows, waterLines } = convertFeatures(osm, frame);
  // Keep only features belonging to this course (the bbox can include neighbours). A course's
  // mapped boundary often stops short of its first tees and last greens (by the clubhouse, the
  // pro shop): shapes just outside it are kept when one of this course's holes starts or ends
  // at them, or runs over them.
  const toSeg = (p, a, b) => {
    const dx = b[0] - a[0], dz = b[1] - a[1], l2 = dx * dx + dz * dz || 1;
    const t = Math.max(0, Math.min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dz) / l2));
    return Math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dz);
  };
  const byHole = (k, c) => holeLines.some(({ pts }) => {
    if (k === 'tee' && Math.hypot(c[0] - pts[0][0], c[1] - pts[0][1]) < 120) return true;
    if (k === 'green' && Math.hypot(c[0] - pts[pts.length - 1][0], c[1] - pts[pts.length - 1][1]) < 40) return true;
    return /^(tee|green|fairway|bunker)$/.test(k) && pts.slice(1).some((b, i) => toSeg(c, pts[i], b) < 25);
  });
  for (const k of Object.keys(features)) features[k] = features[k].filter((f) => { const c = centroid(f.pts); return inCourse(c) || (inBox(c) && byHole(k, c)); });
  // Rivers and streams mapped as lines: the stretches through (and just around) the course, minus
  // any already mapped as water areas, become ribbons of water as wide as the river
  // (near any of the course's parts when its boundary is in more than one)
  const nearCourse = boundary ? [boundary] : ownParts.length > 1 ? ownParts : null;
  addRiverRibbons(features, waterLines, (p) => inBox(p) && (!nearCourse || nearCourse.some((f) => withinPoly(f, p[0], p[1], 120))));
  return {
    el, bounds, osm, frame, boundary, hasOwnBoundary: !!own, holeLines, pinPts, features,
    trees: pick ? trees.filter((t) => inBox(t)) : trees, treeRows,
    area: box, picked: !!pick, courseNames: [...new Set(courses.map((c) => c.name))],
  };
}

// Rivers, streams and ditches mapped as lines, where near(p), become water ribbons (not where a
// water area is mapped already)
function addRiverRibbons(features, waterLines, near) {
  const areas = features.water.filter((f) => !f.hole);
  const inArea = (p) => areas.some((f) => pointInPoly(f.pts, p[0], p[1]));
  for (const line of waterLines) {
    let run = [];
    const flush = () => { if (run.length >= 2) features.water.push(...riverRibbon(run, line.width)); run = []; };
    for (const p of line.pts) {
      if (near(p) && !inArea(p)) run.push(p);
      else { if (run.length) run.push(p); flush(); }
    }
    flush();
  }
}

// A lost course (lib/lostcourse.js): its holes clicked on an old photo, today's water round it
async function loadLost(id, log) {
  const p = readProject(id);
  if (!p) throw new Error('This lost course\'s photo and holes are not on this computer');
  log('Downloading today\'s water round the course…', { step: 'features' });
  const probe = lostCourseData({ ...p }, { elements: [] }, convertFeatures, log);
  const osm = await fetchCourseFeatures(probe.bounds, log, AREA_PAD);
  const d = lostCourseData(p, osm, convertFeatures, log);
  const inFence = (q) => withinPoly(d.boundary, q[0], q[1], 120);
  addRiverRibbons(d.features, d.waterLines, inFence);
  // (water areas: only those in or near the course)
  d.features.water = d.features.water.filter((f) => f.hole || f.pts.some(inFence));
  d.project = p;
  d.area = { minlat: d.bounds.minlat - AREA_PAD, minlon: d.bounds.minlon - AREA_PAD, maxlat: d.bounds.maxlat + AREA_PAD, maxlon: d.bounds.maxlon + AREA_PAD };
  log(`${p.holes.length} hole${p.holes.length === 1 ? '' : 's'} from the old photo (its pins agree to about ${d.alignment.rms} m)`, { step: 'holes' });
  return d;
}

// The number a mapped hole carries: its ref ("7", "07", "7A"), else its name ("Hole 7", "7th"); 0 for none
export function holeRef(h) {
  const m = String(h.ref ?? '').match(/\d+/) || String(h.name || '').match(/(?:hole|no\.?|#)\s*(\d+)|^\s*(\d+)(?:st|nd|rd|th)?\b/i);
  const n = m ? +(m[1] ?? m[2] ?? m[0]) : 0;
  return n >= 1 && n <= 99 ? n : 0;
}

// The rounds in one set of holes: [[{ h, n }]], n the hole's number on the map; holes with none in `none`.
// A number mapped more than once (two nines each 1 to 9, with nothing mapped to tell them apart) makes
// more than one round: each hole joins the round whose hole before it finishes nearest its tee. The
// longest round first; of rounds as long, the one that starts further west.
function roundsOf(lines) {
  const d2 = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
  const byNum = new Map(), none = [];
  for (const h of lines) { const n = holeRef(h); if (n) (byNum.get(n) || byNum.set(n, []).get(n)).push(h); else none.push(h); }
  const rounds = [];
  for (const n of [...byNum.keys()].sort((a, b) => a - b)) {
    const left = new Set(byNum.get(n)), open = new Set(rounds);
    const pairs = [];
    for (const h of left) for (const r of open) { const last = r[r.length - 1].h.pts; pairs.push({ h, r, d: d2(last[last.length - 1], h.pts[0]) }); }
    for (const p of pairs.sort((a, b) => a.d - b.d)) {
      if (!left.has(p.h) || !open.has(p.r)) continue;
      p.r.push({ h: p.h, n }); left.delete(p.h); open.delete(p.r);
    }
    for (const h of left) rounds.push([{ h, n }]);
  }
  const west = (r) => r[0].h.pts[0];
  rounds.sort((a, b) => b.length - a.length || west(a)[0] - west(b)[0] || west(a)[1] - west(b)[1]);
  return { rounds, none };
}

// The holes of one set numbered as the map numbers them: [{ h, number }] in playing order.
// More than one round in it (roundsOf): the later rounds are numbered on from the first (10 to 18).
// Holes with no number come last.
export function numberHoles(lines) {
  const { rounds, none } = roundsOf(lines);
  const out = [], used = new Set();
  let max = 0;
  for (const r of rounds) {
    const clash = r.some((x) => used.has(x.n)), off = clash ? max - r[0].n + 1 : 0;
    for (const x of r) { const number = x.n + off; out.push({ h: x.h, number }); used.add(number); }
    max = Math.max(...used);
  }
  for (const h of none) out.push({ h, number: ++max });
  return out.sort((a, b) => a.number - b.number);
}

// A set of holes that is really more than one round (roundsOf) made into a set for each, so each can
// be built on its own with its own numbers: "Nine A", "Nine B" (or "Round A" when not nine holes),
// after the set's name when it has one. Each hole keeps the set it came from as its `base`; the
// builder still offers them all as one course, numbered on. A stray duplicate (a round of one or two
// holes) splits nothing.
export function splitRounds(holeLines) {
  for (const base of new Set(holeLines.map((h) => h.group))) {
    const { rounds } = roundsOf(holeLines.filter((h) => h.group === base));
    if (rounds.length < 2 || rounds[1].length < 3) continue;
    rounds.forEach((r, i) => {
      const name = `${r.length === 9 ? 'Nine' : 'Round'} ${String.fromCharCode(65 + i)}`;
      for (const { h } of r) { h.base = base; h.group = base ? `${base} – ${name}` : name; }
    });
  }
  return holeLines;
}

function holeGroups(holeLines) {
  const groups = {};
  for (const h of holeLines) (groups[h.group] ??= []).push(h);
  return Object.entries(groups).map(([name, hs]) => ({
    name,
    holes: hs.length,
    refs: hs.map((h) => h.ref).filter(Boolean),
    par: hs.reduce((s, h) => s + (h.par || 0), 0),
    // (one of the rounds a set was split into: splitRounds)
    ...(hs[0].base !== undefined ? { split: true } : {}),
  })).sort((a, b) => b.holes - a.holes || (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
}
// (the group that means every set of holes, one after another: numbered 1 to the last)
export const ALL_HOLES = '*';

// What's mapped for this course, and how playable a build would be.
export async function checkCourse(osmType, osmId, log = () => {}, chosenArea = null) {
  const d = await loadOsm(osmType, osmId, log, chosenArea);
  const f = d.features;
  const groups = holeGroups(d.holeLines);
  const count = (k) => f[k].filter((x) => !x.hole).length;
  const summary = {
    name: osmCourseName(d.el.tags) || 'Unnamed course',
    osmType: d.el.type, osmId: d.el.id,
    hasBoundary: !!d.boundary || d.hasOwnBoundary,
    holes: d.holeLines.length,
    groups,
    greens: count('green'), fairways: count('fairway'), bunkers: count('bunker'), tees: count('tee'), water: count('water'),
    trees: d.trees.length,
    pins: d.pinPts.length,
    // (the area it takes the map from, lat/lon: the builder's box to draw and change)
    area: d.area, picked: d.picked, courses: d.courseNames,
  };
  // (more than one set of holes: all of them as one course too, numbered on from the first set)
  if (groups.length > 1) groups.push({ name: ALL_HOLES, holes: d.holeLines.length, refs: [], par: groups.reduce((s, g) => s + g.par, 0) });
  // (rounds told apart only by where they run: all of them as one course is what's built unless one is chosen)
  if (groups.some((g) => g.split)) summary.wholeFirst = true;
  // What each hole's line is missing (its green, fairway, tee, bunkers): the build traces those from
  // the aerial photo (lib/phototrace.js). Holes as the build numbers them, of the set it would build.
  const set = numberHoles(summary.wholeFirst && new Set(d.holeLines.map((h) => h.base ?? h.group)).size === 1 ? d.holeLines : d.holeLines.filter((h) => h.group === (groups[0]?.name ?? '')));
  const missing = findMissing(set.map(({ h, number }) => ({ number, line: h.pts })), f);
  const trace = describeMissing(missing);
  summary.trace = { greens: trace.greens, fairways: trace.fairways, tees: trace.tees, bunkers: trace.bunkers, text: trace.text };
  const notes = [];
  let quality;
  if (summary.holes >= 9 && summary.greens >= 9) { quality = 'good'; notes.push('Hole routing and greens are mapped — this should build well.'); }
  else if (summary.greens >= 9) { quality = 'partial'; notes.push('Greens are mapped but hole lines are missing; holes will be guessed and should be checked in the editor.'); }
  else if (summary.holes >= 9) {
    quality = trace.greens.length ? 'partial' : 'good';
    notes.push(trace.greens.length ? 'Hole lines are mapped but some greens are not.' : 'Hole routing is mapped, and every hole ends on a mapped green.');
  }
  else { quality = 'poor'; notes.push('Very little of this course is mapped. You can still build it and lay out holes in the editor.'); }
  // (what the build will trace from the aerial photo: said before it starts)
  if (trace.text) notes.push(`From the aerial photo, the build will trace ${trace.text} (the map has none; where the photo shows nothing usable, simple ones are generated). Review them in the course editor once it's built.`);
  if (summary.pins) notes.push(`${summary.pins} hole location${summary.pins === 1 ? ' is' : 's are'} mapped on the greens; the game puts its pins there.`);
  if (!summary.fairways && !trace.fairways.length) notes.push('No fairways mapped — they can be drawn in the editor.');
  if (!summary.bunkers && !trace.bunkers.length) notes.push('No bunkers mapped.');
  if (d.courseNames.length > 1) notes.push(`The area takes in ${d.courseNames.length} courses (${d.courseNames.filter(Boolean).join(', ')}): pick which holes to build, or every one of them.`);
  if (!summary.hasBoundary && d.courseNames.length <= 1) notes.push('No course boundary mapped; out of bounds will be generated around the features.');
  return { ...summary, quality, notes };
}

// How many of a course's greens, fairways, tees and bunkers are the map's, traced from the photo
// and generated: { green: { mapped, photo, gen }, ..., toReview } (null: all the map's)
export function shapeCounts(features) {
  const out = {};
  let toReview = 0;
  for (const k of ['green', 'fairway', 'tee', 'bunker']) {
    const list = (features[k] || []).filter((f) => !f.hole);
    out[k] = { mapped: list.filter((f) => !f.src).length, photo: list.filter((f) => f.src === 'photo').length, gen: list.filter((f) => f.src === 'gen').length };
    toReview += out[k].photo + out[k].gen;
  }
  return toReview ? { ...out, toReview } : null;
}
// "7 fairways and a green traced from the aerial photo, a tee generated"
export function reviewText(counts) {
  const say = (n, w) => (n === 1 ? (w === 'fairway' ? 'a fairway' : `a ${w}`) : `${n} ${w}s`);
  const join = (l) => (l.length <= 1 ? l.join('') : `${l.slice(0, -1).join(', ')} and ${l[l.length - 1]}`);
  const kinds = ['green', 'fairway', 'tee', 'bunker'];
  const photo = kinds.filter((k) => counts[k].photo).map((k) => say(counts[k].photo, k));
  const gen = kinds.filter((k) => counts[k].gen).map((k) => say(counts[k].gen, k));
  return [photo.length ? `${join(photo)} traced from the aerial photo` : '', gen.length ? `${join(gen)} generated` : ''].filter(Boolean).join(', ');
}

// ------------------------------------------------------------------ build

// id: write over this course folder (updating a course) instead of one named after the course
// keep: shapes of an earlier build to carry over (updating a course: the traced and generated
// shapes the player accepted or reshaped in the editor) - { green: [...], ... }, each dropped if the
// map now has its own shape there
export async function buildCourse({ osmType, osmId, group = null, name = null, location = '', id: keepId = null, keep = null, area: chosenArea = null, farKm = null, frame: fixedFrame = null }, log = () => {}) {
  const lost = osmType === 'lost';
  log(lost ? 'Reading the lost course\'s holes…' : 'Downloading course data from OpenStreetMap…');
  const d = lost ? await loadLost(String(osmId), log) : await loadOsm(osmType, osmId, log, chosenArea, fixedFrame);
  const { frame, features } = d;
  for (const [k, list] of Object.entries(keep || {})) {
    if (!features[k] || !Array.isArray(list)) continue;
    const mapped = features[k].filter((f) => !f.hole);
    for (const f of list) {
      const c = centroid(f.pts);
      if (!mapped.some((m) => pointInPoly(m.pts, c[0], c[1]))) features[k].push(f);
    }
  }
  const courseName = name || osmCourseName(d.el.tags) || 'New course';
  const greens = features.green.filter((g) => !g.hole);
  const teeBoxes = features.tee.filter((g) => !g.hole).map((t) => ({ c: centroid(t.pts), poly: t.pts }));

  // ---- holes
  let lines = d.holeLines;
  const groups = holeGroups(lines);
  // (rounds told apart only by where they run - splitRounds: all of them unless one is chosen)
  const chosen = group ?? (groups.some((g) => g.split) ? ALL_HOLES : groups[0]?.name ?? '');
  const byRef = (a, b) => (holeRef(a) || 999) - (holeRef(b) || 999);
  let all = chosen === ALL_HOLES && groups.length > 1;
  // (every round of one split set - all of them chosen, or a course built before they were told apart,
  // which has the set's own name: one course, the later rounds numbered on)
  const whole = all && new Set(lines.map((h) => h.base ?? h.group)).size === 1 ? lines
    : !groups.some((g) => g.name === chosen) && lines.some((h) => h.base === chosen) ? lines.filter((h) => h.base === chosen) : null;
  if (whole) { lines = whole; all = false; }
  else lines = all ? groups.flatMap((g) => lines.filter((h) => h.group === g.name).sort(byRef)) : lines.filter((h) => h.group === (chosen === ALL_HOLES ? groups[0]?.name ?? '' : chosen));
  const holes = [];
  let needsReview = false;
  // (the holes themselves guessed - no routing mapped: looked over before it's played; smaller
  // guesses, pars from the length or a green drawn in, are only noted)
  let holesGuessed = false;
  const guessed = new Set();
  if (lines.length) {
    log(`Laying out ${lines.length} holes from the mapped routing${all || whole ? ' (every set, one after another)' : chosen && chosen !== ALL_HOLES ? ` (${chosen})` : ''}…`, { step: 'holes' });
    // (numbered as the map numbers them: numberHoles)
    const numbered = all ? lines.map((h, i) => ({ h, number: i + 1 })) : numberHoles(lines);
    const moved = numbered.filter(({ h, number }) => holeRef(h) && holeRef(h) !== number).length;
    if (moved) log(`${moved} hole${moved === 1 ? ' shares its' : 's share their'} number with another on the map: numbered on from the rest (change any in the course editor${groups.some((g) => g.split) ? ', or build one round on its own from the course builder' : ''})`);
    for (const { h, number } of numbered) holes.push({ number, par: h.par, index: h.handicap, line: h.pts });
  } else if (greens.length) {
    // No routing mapped: one hole per green, chained by proximity, tees guessed.
    needsReview = true; holesGuessed = true;
    log(`No hole routing mapped — guessing ${Math.min(18, greens.length)} holes from the greens…`, { step: 'holes' });
    const left = greens.map((g) => centroid(g.pts));
    let cur = left.shift();
    const order = [cur];
    while (left.length && order.length < 18) {
      left.sort((a, b) => dist(a, cur) - dist(b, cur));
      cur = left.shift();
      order.push(cur);
    }
    const fairways = features.fairway.filter((f) => !f.hole);
    const claimed = new Set();
    order.forEach((g, i) => {
      // Follow the fairway that runs into this green back to the tee boxes behind it.
      const fw = fairways
        .filter((f) => !claimed.has(f) && Math.min(...f.pts.map((p) => dist(p, g))) < 40)
        .sort((a, b) => area(b.pts) - area(a.pts))[0];
      let start = null, aim = null;
      if (fw) {
        claimed.add(fw);
        const far = fw.pts.reduce((m, p) => (dist(p, g) > dist(m, g) ? p : m), fw.pts[0]);
        const fd = dist(far, g), dir = [(far[0] - g[0]) / fd, (far[1] - g[1]) / fd];
        const behind = teeBoxes.filter((t) => {
          const vx = t.c[0] - g[0], vz = t.c[1] - g[1];
          const along = vx * dir[0] + vz * dir[1], across = Math.abs(vx * dir[1] - vz * dir[0]);
          return along > fd * 0.8 && along < fd + 260 && across < 50;
        }).sort((a, b) => dist(a.c, far) - dist(b.c, far));
        start = behind[0]?.c || [far[0] + dir[0] * 40, far[1] + dir[1] * 40];
        // Dogleg: aim at the fairway's middle when it bends away from the straight line
        const mid = centroid(fw.pts);
        const ax = start[0] - g[0], az = start[1] - g[1], al = Math.hypot(ax, az) || 1;
        if (Math.abs((mid[0] - g[0]) * (az / al) - (mid[1] - g[1]) * (ax / al)) > 20) aim = mid;
      } else {
        // No fairway: most likely a par 3 — nearest free tee box at par-3 range
        const tee = teeBoxes.filter((t) => dist(t.c, g) > 80 && dist(t.c, g) < 230).sort((a, b) => dist(a.c, g) - dist(b.c, g))[0];
        start = tee ? tee.c : [g[0], g[1] - 150];
      }
      holes.push({ number: i + 1, par: null, index: null, line: aim ? [start, aim, g] : [start, g] });
    });
  }
  if (!holes.length) {
    needsReview = true; holesGuessed = true;
    log('Nothing to lay out holes from — creating a single placeholder hole to edit.', { step: 'holes' });
    holes.push({ number: 1, par: 4, index: 1, line: [[0, -150], [0, 150]] });
  }

  // ---- what the map leaves out (a hole's green, fairway, tee, bunkers), traced from the aerial
  // photo (lib/phototrace.js); never over the map's own shapes
  let traced = null;
  if (lines.length || greens.length) {
    try {
      traced = await traceMissing({ holes: holes.map((h) => ({ number: h.number, line: h.line })), features, toLL: (p) => frame.toLL(p), log, ...(lost ? { fetchPhoto: photoFetcher(d.project) } : {}) });
      for (const g of features.green) if (g.src === 'photo' && !greens.includes(g)) greens.push(g);
      for (const t of features.tee) if (t.src === 'photo' && !teeBoxes.some((b) => b.poly === t.pts)) teeBoxes.push({ c: centroid(t.pts), poly: t.pts });
      // (a tee the photo gave nothing for: a tee box where the line starts)
      for (const f of traced.failed) {
        if (f.kind !== 'tee') continue;
        const h = holes.find((x) => x.number === f.hole);
        if (h) features.tee.push({ hole: false, pts: generatedTee(h.line), src: 'gen', conf: 0, forHole: h.number });
      }
    } catch (err) { log(`Tracing from the aerial photo skipped (${err.message})`); }
  }

  // ---- per hole: green, pins, tees, aim points
  // (a mapped pin belongs to the hole whose line ends nearest it - two holes can share a green)
  const lineEnd = (h) => h.line[h.line.length - 1];
  const pinHole = new Map(d.pinPts.map((p) => [p, holes.reduce((m, h) => (dist(lineEnd(h), p) < dist(lineEnd(m), p) ? h : m), holes[0])]));
  const teeOwner = assignTees(holes, teeBoxes.map((t) => t.c));
  let pinsMapped = 0;
  const holeLen = (pts) => pts.slice(1).reduce((s, p, i) => s + dist(p, pts[i]), 0);
  for (const h of holes) {
    const end = h.line[h.line.length - 1];
    // Green: the mapped green containing (or nearest to) the end of the hole line
    let green = greens.find((g) => pointInPoly(g.pts, end[0], end[1]))
      || greens.map((g) => [g, dist(centroid(g.pts), end)]).filter(([, dd]) => dd < 45).sort((a, b) => a[1] - b[1])[0]?.[0];
    if (!green) {
      // Make a round green where the line ends
      needsReview = true; guessed.add('greens');
      const pts = [];
      for (let k = 0; k < 24; k++) { const a = (k / 24) * Math.PI * 2; pts.push([end[0] + Math.cos(a) * 14, end[1] + Math.sin(a) * 12]); }
      green = { pts, hole: false, generated: true, src: 'gen', conf: 0, forHole: h.number };
      features.green.push(green);
      greens.push(green);
    }
    const gc = pointInPoly(green.pts, end[0], end[1]) && !green.generated ? centroid(green.pts) : centroid(green.pts);
    h.greenCenter = gc;
    const before = h.line.length > 2 ? h.line[h.line.length - 2] : h.line[0];
    const ax = gc[0] - before[0], az = gc[1] - before[1], al = Math.hypot(ax, az) || 1;
    const fwd = [ax / al, az / al], right = [fwd[1], -fwd[0]];
    const r = Math.sqrt(area(green.pts) / Math.PI);
    // Thursday center, Friday front-left, Saturday back-right, Sunday back-left
    const offsets = { Thursday: [0, 0], Friday: [-0.45, -0.35], Saturday: [0.45, 0.35], Sunday: [0.4, -0.4] };
    h.pins = {};
    for (const [day, [u, w]] of Object.entries(offsets)) {
      let s = 1, p;
      do {
        p = [gc[0] + (fwd[0] * u + right[0] * w) * r * s, gc[1] + (fwd[1] * u + right[1] * w) * r * s];
        s *= 0.7;
      } while (!pointInPoly(green.pts, p[0], p[1]) && s > 0.05);
      h.pins[day] = p;
    }
    // Mapped pins on this green (or within a metre of its edge): the first, nearest where the hole's
    // line ends, is Saturday's (the pin a round starts with); more of them, the other days'
    const onGreen = (p) => pointInPoly(green.pts, p[0], p[1]) || pointInPoly(grow(green.pts, 1), p[0], p[1]);
    const mapped = d.pinPts.filter((p) => pinHole.get(p) === h && onGreen(p)).sort((a, b) => dist(a, end) - dist(b, end));
    mapped.slice(0, 4).forEach((p, k) => { h.pins[['Saturday', 'Sunday', 'Friday', 'Thursday'][k]] = [p[0], p[1]]; });
    if (mapped.length) pinsMapped++;
    // (the days the map gave no hole for are placed again once the terrain is known: away from the
    // edge and from steep slopes - see placePins)
    h.pinPlan = { green: green.pts, fwd, right, mappedDays: new Set(['Saturday', 'Sunday', 'Friday', 'Thursday'].slice(0, Math.min(4, mapped.length))) };
    // Tees: the tee boxes that are this hole's
    const start = h.line[0];
    h.teeSpots = teeBoxes.filter((t, i) => holes[teeOwner[i]] === h);
    const spots = h.teeSpots.map((t) => t.c);
    if (!spots.some((c) => dist(c, start) < 15)) spots.push(start);
    // Furthest from the green first; merge spots closer than 8 m
    spots.sort((a, b) => dist(b, gc) - dist(a, gc));
    const merged = [];
    for (const s2 of spots) if (!merged.some((m) => dist(m, s2) < 8)) merged.push(s2);
    const names = teeNamesFor(Math.min(5, merged.length));
    const pick = merged.length <= 5 ? merged : [0, 1, 2, 3, 4].map((k) => merged[Math.round((k * (merged.length - 1)) / 4)]);
    h.tees = Object.fromEntries(pick.map((p, k) => [names[k], p]));
    // Aim points: the line's bends (at most two, the sharpest), 50 m or more past every tee. One nearer
    // is only how the line leaves the tee: a tee shot aimed at it would go nowhere, or backwards
    const teesEnd = Math.max(0, ...pick.map((p) => project(h.line, p).s));
    const mids = h.line.slice(1, -1).map((p, i) => {
      const a = h.line[i], b = h.line[i + 2];
      const turn = Math.abs(Math.atan2(p[1] - a[1], p[0] - a[0]) - Math.atan2(b[1] - p[1], b[0] - p[0]));
      return { p, turn: Math.min(turn, Math.PI * 2 - turn), i };
    }).filter((m) => holeLen(h.line.slice(0, m.i + 2)) >= teesEnd + 50)
      .sort((a, b) => b.turn - a.turn).slice(0, 2).sort((a, b) => a.i - b.i);
    h.aims = mids.map((m) => m.p);
    const len = holeLen([h.tees[names[0]], ...h.aims, gc]);
    if (!h.par) { h.par = len < 230 ? 3 : len < 430 ? 4 : 5; needsReview = true; guessed.add('pars'); }
  }
  holes.sort((a, b) => a.number - b.number);
  if (pinsMapped) log(`Pins where the map has them on ${pinsMapped} of ${holes.length} greens`);
  // Handicap index: mapped, or by length
  if (holes.some((h) => !h.index)) {
    const byLen = [...holes].sort((a, b) => holeLen([Object.values(b.tees)[0], b.greenCenter]) - holeLen([Object.values(a.tees)[0], a.greenCenter]));
    byLen.forEach((h, i) => { if (!h.index) h.index = i + 1; });
  }

  // ---- out of bounds and penalty areas
  let oob = d.boundary;
  if (!oob) {
    const pts = [...holes.flatMap((h) => [...Object.values(h.tees), h.greenCenter, ...h.aims]), ...Object.values(features).flat().flatMap((f) => f.pts)];
    oob = grow(convexHull(pts), 40);
  }
  const hazards = features.water.filter((w) => !w.hole && area(w.pts) > 60).map((w) => w.pts);

  // ---- elevation
  const xs = [...oob.map((p) => p[0]), ...holes.flatMap((h) => [h.greenCenter[0], ...Object.values(h.tees).map((t) => t[0])])];
  const zs = [...oob.map((p) => p[1]), ...holes.flatMap((h) => [h.greenCenter[1], ...Object.values(h.tees).map((t) => t[1])])];
  const b = {
    minX: Math.floor((Math.min(...xs) - MARGIN) / CELL) * CELL, maxX: Math.ceil((Math.max(...xs) + MARGIN) / CELL) * CELL,
    minZ: Math.floor((Math.min(...zs) - MARGIN) / CELL) * CELL, maxZ: Math.ceil((Math.max(...zs) + MARGIN) / CELL) * CELL,
    cell: CELL,
  };
  const [la0, lo0] = frame.toLL([b.minX, b.minZ]), [la1, lo1] = frame.toLL([b.maxX, b.maxZ]);
  log('', { step: 'elevation' });
  const elevation = await fetchElevation({ minLat: la0, maxLat: la1, minLon: lo0, maxLon: lo1 }, log);
  const raw = (x, z) => { const [lat, lon] = frame.toLL([x, z]); return elevation.sample(lat, lon); };
  // Heights relative to the lowest point keep the numbers small; altitude kept separately
  let base = Infinity;
  for (let z = b.minZ; z <= b.maxZ; z += 20) for (let x = b.minX; x <= b.maxX; x += 20) { const v = raw(x, z); if (Number.isFinite(v)) base = Math.min(base, v); }
  if (!Number.isFinite(base)) base = 0;
  base = Math.floor(base);
  log('Building terrain…', { step: 'terrain' });
  const grid = buildGrid(b, (x, z) => raw(x, z) - base);
  const gh = Buffer.from(grid.heights, 'base64');
  // The sea beside the course, when the map leaves it out (OpenStreetMap has only the coastline):
  // from the elevation data and the aerial photo. It becomes water, and a penalty area.
  try {
    const hg = new Float32Array(gh.buffer, gh.byteOffset, grid.nx * grid.nz);
    const seaHeight = (x, z) => {
      const i = Math.round((x - b.minX) / CELL), j = Math.round((z - b.minZ) / CELL);
      return i < 0 || j < 0 || i >= grid.nx || j >= grid.nz ? Infinity : hg[j * grid.nx + i] + base;
    };
    const mapped = ['green', 'fairway', 'tee', 'bunker', 'water'].flatMap((k) => (features[k] || []).filter((f) => !f.hole));
    const keepOut = (x, z) => mapped.some((f) => pointInPoly(f.pts, x, z));
    const sea = await findSea({ grid: { ...grid, minX: b.minX, minZ: b.minZ }, heightAt: seaHeight, toLL: (p) => frame.toLL(p), keepOut, log });
    for (const w of sea) {
      features.water.push({ pts: w.pts, sea: true, ...(w.hole ? { hole: true } : {}) });
      if (!w.hole) hazards.push(w.pts);
    }
  } catch (err) { log(`Looking for the sea skipped (${err.message})`); }
  const hf = new Float32Array(gh.buffer, gh.byteOffset, grid.nx * grid.nz);
  const heightAt = (x, z) => {
    const i = Math.max(0, Math.min(grid.nx - 1, Math.round((x - b.minX) / CELL))), j = Math.max(0, Math.min(grid.nz - 1, Math.round((z - b.minZ) / CELL)));
    return Math.round(hf[j * grid.nx + i] * 1000) / 1000;
  };
  // (a lost course: its ponds traced from the old photo, where the ground agrees - lib/lostcourse.js)
  if (lost) {
    try {
      const mapped = features.water.filter((w) => !w.hole).map((w) => w.pts);
      for (const w of oldPhotoWater(d.project, (x, z) => frame.toLL([x, z]), oob, heightAt, mapped, log)) {
        features.water.push({ hole: false, pts: w.pts, src: 'photo', conf: w.conf });
        hazards.push(w.pts);
      }
    } catch (err) { log(`Water from the old photo skipped (${err.message})`); }
  }
  const P = ([x, z]) => ({ x: Math.round(x * 100) / 100, y: heightAt(x, z), z: Math.round(z * 100) / 100 });
  // Hole locations the map didn't give: on the flat, in from the edge, back from tiers and banks
  const smooth = (x, z) => {
    // (between grid points, so slopes read smoothly)
    const fx = (x - b.minX) / CELL, fz = (z - b.minZ) / CELL;
    const i = Math.max(0, Math.min(grid.nx - 2, Math.floor(fx))), j = Math.max(0, Math.min(grid.nz - 2, Math.floor(fz)));
    const u = Math.max(0, Math.min(1, fx - i)), v = Math.max(0, Math.min(1, fz - j));
    const at = (ii, jj) => hf[jj * grid.nx + ii];
    return (at(i, j) * (1 - u) + at(i + 1, j) * u) * (1 - v) + (at(i, j + 1) * (1 - u) + at(i + 1, j + 1) * u) * v;
  };
  for (const h of holes) {
    const plan = h.pinPlan;
    delete h.pinPlan;
    if (!plan || plan.mappedDays.size >= 4) continue;
    const placed = placePins(plan.green, plan.fwd, plan.right, smooth, [...plan.mappedDays].map((d) => h.pins[d]));
    if (placed) for (const [day, p] of Object.entries(placed)) if (!plan.mappedDays.has(day)) h.pins[day] = p;
  }

  // ---- course file
  const [clat, clon] = frame.toLL([(b.minX + b.maxX) / 2, (b.minZ + b.maxZ) / 2]);
  const courseData = makeCourseData({
    name: courseName, location, lat: clat, lon: clon, altitudeM: base,
    holes: holes.map((h) => ({
      number: h.number, par: h.par, index: h.index,
      tees: Object.fromEntries(Object.entries(h.tees).map(([k, p]) => [k, P(p)])),
      aims: h.aims.map(P), greenCenter: P(h.greenCenter),
      pins: Object.fromEntries(Object.entries(h.pins).map(([k, p]) => [k, P(p)])),
    })),
    hazards: hazards.map((poly) => ({ coords: poly.map(P) })),
    oob: oob.map(P),
    builder: {
      osmType: d.el.type, osmId: d.el.id, group: chosen, needsReview, built: new Date().toISOString(),
      ...(lost ? { lost: { year: d.project.year || '' } } : {}),
      // (the area the player chose to build, and how far the distant land reaches: kept for updates)
      ...(d.picked ? { area: d.area } : {}), ...(farKm ? { farKm } : {}),
      ...(shapeCounts(features) ? { shapes: shapeCounts(features) } : {}),
      frame: { lat0: frame.lat0, lon0: frame.lon0 },
    },
  });

  const real = {
    version: 1,
    generated: new Date().toISOString(),
    source: {
      osm: lost ? `Holes and shapes from an old photo of ${d.project.name}${d.project.year ? ` (${d.project.year})` : ''}; water © OpenStreetMap contributors (ODbL)`
        : `© OpenStreetMap contributors (ODbL) — ${d.el.tags?.name || ''} ${d.el.type}/${d.el.id}`,
      elevation: elevation.source,
    },
    geo: geoFromFunction((x, z) => frame.toLL([x, z])),
    grid,
    // (src: where a shape came from when not the map - 'photo' traced from the aerial photo, 'gen'
    // generated - with how sure the tracing was, conf, and the hole it's for; the course editor lists
    // them to review)
    features: Object.fromEntries(Object.entries(features).map(([k, list]) => [k, list.map(({ hole, pts, flow, sea, src, conf, forHole }) => ({
      hole, pts, ...(flow ? { flow } : sea ? { sea } : {}), ...(src ? { src, conf, forHole } : {}),
    }))])),
    trees: d.trees,
    treeRows: d.treeRows,
  };

  // ---- write
  const id = keepId || courseFolder(courseName, d.el);
  const dir = path.join(BUILT_DIR, id);
  fs.mkdirSync(dir, { recursive: true });
  const dataFile = path.join(dir, `${id}.course.json`);
  fs.writeFileSync(dataFile, JSON.stringify(courseData, null, 1));
  fs.writeFileSync(path.join(dir, `${id}.real.json`), JSON.stringify(real));
  const counts = shapeCounts(features);
  log(`Built ${courseName}: ${holes.length} holes, par ${holes.reduce((s, h) => s + h.par, 0)}${needsReview ? ' — some parts were guessed, review them in the editor' : ''}.`);
  return { dataFile, holes: holes.length, needsReview: holesGuessed, guessed: [...guessed], traced: counts ? reviewText(counts) : '', toReview: counts ? counts.toReview : 0 };
}
