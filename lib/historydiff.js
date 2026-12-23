// What changed between two versions of a course (lib/history.js), for its list of versions and for
// marking on the course editors' maps.

// What the game's designers and the editor's Trees and Grass tabs save in the course's game folder
export const GAME_FILES = {
  'trees_design.json': 'Trees, bushes and rocks (tree designer)', 'structures.json': 'Buildings, fences, roads and tracks', 'ground_edits.json': 'The ground\'s shape (ground designer)',
  'rough_edits.json': 'Deep rough painted', 'water_design.json': 'The water\'s look', 'bridges.json': 'Bridges',
  'biomes.json': 'Grass biomes', 'turf.json': 'The turf\'s grasses', 'grass.json': 'Tall grass and plants (grass designer)', 'flyover.json': 'Flyovers',
};

const KINDS = {
  green: ['green'], fairway: ['fairway'], bunker: ['bunker'], tee: ['tee box', 'tee boxes'], water: ['pond or stream', 'ponds and streams'], rough: ['rough area'],
  woods: ['wood'], cartpath: ['cart path'], parking: ['car park'], penalty: ['penalty area'], treeArea: ['tree area'],
};
const near = (a, b) => Math.abs(a - b) < 0.051;
export const same = (a, b) => JSON.stringify(a ?? null) === JSON.stringify(b ?? null);
const middle = (pts) => { const n = pts.length || 1; return [pts.reduce((s, p) => s + p[0], 0) / n, pts.reduce((s, p) => s + p[1], 0) / n]; };
const box = (pts) => { let a = 1e9, b = 1e9, c = -1e9, d = -1e9; for (const [x, z] of pts) { a = Math.min(a, x); b = Math.min(b, z); c = Math.max(c, x); d = Math.max(d, z); } return [a, b, c, d]; };
const r2 = (v) => Math.round(v * 100) / 100;
const outline = (pts) => pts.map((p) => [r2(p[0]), r2(p[1])]);
const ptsSame = (a, b) => a.length === b.length && a.every((p, i) => near(p[0], b[i][0]) && near(p[1], b[i][1]));

// Shapes of one kind: lists of { pts, x (what else counts) } -> [{ what, pts, was? }]
function shapeChanges(A, B) {
  // (found again by its first corner to the metre: a list of hundreds isn't compared each with each)
  const bin = new Map(), left = new Set(), out = [], fresh = [];
  const keys = (s) => { const [x, z] = s.pts[0], r = new Set(); for (const i of [-0.25, 0.25]) for (const j of [-0.25, 0.25]) r.add(`${Math.floor(x + i)},${Math.floor(z + j)}`); return [...r]; };
  for (const s of A) { left.add(s); for (const k of keys(s)) { if (!bin.has(k)) bin.set(k, []); bin.get(k).push(s); } }
  for (const s of B) {
    const was = keys(s).flatMap((k) => bin.get(k) || []).find((q) => left.has(q) && q.x === s.x && ptsSame(q.pts, s.pts));
    if (was) left.delete(was); else fresh.push(s);
  }
  // (one new over or near one gone: the same shape, moved, reshaped or made something else; the best matches first)
  const area = (q) => Math.max(1, (q[2] - q[0]) * (q[3] - q[1]));
  const look = (s) => { const b = box(s.pts); return { s, b, m: middle(s.pts), reach: Math.min(60, Math.max(10, Math.hypot(b[2] - b[0], b[3] - b[1]))) }; };
  const old = new Set([...left].map(look)), now = fresh.map(look), pairs = [];
  for (const n of now) for (const o of old) {
    const d = Math.hypot(n.m[0] - o.m[0], n.m[1] - o.m[1]), { b } = n;
    const w = Math.min(b[2], o.b[2]) - Math.max(b[0], o.b[0]), h = Math.min(b[3], o.b[3]) - Math.max(b[1], o.b[1]);
    if (d > 60 && !(w > 0 && h > 0)) continue;
    const over = w > 0 && h > 0 ? (w * h) / (area(b) + area(o.b) - w * h) : 0;
    // (moved whole: every corner by as much)
    const dx = n.s.pts[0][0] - o.s.pts[0][0], dz = n.s.pts[0][1] - o.s.pts[0][1];
    const whole = d <= 60 && ptsSame(n.s.pts, o.s.pts.map((p) => [p[0] + dx, p[1] + dz]));
    const v = whole ? 2 - d / 60 : Math.max(over, 0.5 * (1 - d / Math.min(n.reach, o.reach)));
    if (v > 0.1) pairs.push({ v, n, o });
  }
  const paired = new Map();
  for (const { n, o } of pairs.sort((p, q) => q.v - p.v)) if (old.has(o) && !paired.has(n)) { paired.set(n, o); old.delete(o); }
  for (const n of now) out.push(paired.has(n) ? { what: 'changed', pts: outline(n.s.pts), was: outline(paired.get(n).s.pts) } : { what: 'added', pts: outline(n.s.pts) });
  for (const o of old) out.push({ what: 'removed', pts: outline(o.s.pts) });
  return out;
}

// Points (trees, rocks): lists of { x, z, r, k (what else counts) }
function pointChanges(A, B) {
  const key = (p) => `${Math.round(p.x * 10)},${Math.round(p.z * 10)}`, out = [], old = new Map();
  for (const p of A) { const k = key(p); if (!old.has(k)) old.set(k, []); old.get(k).push(p); }
  for (const p of B) {
    const l = old.get(key(p)), w = l?.length ? l.splice(Math.max(0, l.findIndex((q) => q.k === p.k)), 1)[0] : null;
    if (!w) out.push({ what: 'added', x: r2(p.x), z: r2(p.z), r: p.r }); else if (w.k !== p.k) out.push({ what: 'changed', x: r2(p.x), z: r2(p.z), r: p.r });
  }
  for (const l of old.values()) for (const p of l) out.push({ what: 'removed', x: r2(p.x), z: r2(p.z), r: p.r });
  return out;
}

const LOOKS = {
  CourseName: 'Name', Location: 'Location', DefaultStimp: 'Green speed', Mowing: 'Mowing patterns', Grass: 'Rough and tall grass heights',
  Surface: 'Colors (game or aerial photo)', TreesOff: 'Tree species turned off', Plants: 'Plants', PhotoShift: 'Where the aerial photo sits',
};
const WORDS = { added: 'added', removed: 'taken out', changed: 'changed' };
const MAX_ITEMS = 1500;   // (marked on the map, of one group)

// What changed from A to B (each { course, real, game }):
// [{ title, text, n, items: [{ what: added | changed | removed, text, x?, z?, r?, pts?, was?, from?, line? }] }]
// (pts: a shape's outline, or with line a path's middle; was: as it was; from: where a tee or pin was)
export function compareStates(A, B) {
  const groups = [];
  const add = (title, items, one, words = WORDS) => {
    if (!items.length) return;
    const count = (w) => items.filter((i) => i.what === w).length;
    for (const i of items) {
      if (i.pts && i.x === undefined) { const [x, z] = middle(i.pts); i.x = r2(x); i.z = r2(z); }
      i.text ||= `${one[0].toUpperCase()}${one.slice(1)} ${words[i.what]}`;
    }
    groups.push({ title, text: ['added', 'changed', 'removed'].filter(count).map((w) => `${count(w)} ${words[w]}`).join(', '), n: items.length, items: items.slice(0, MAX_ITEMS) });
  };

  // ---- the holes
  const holes = [], pt = (p) => p && Number.isFinite(p.x) && Number.isFinite(p.z);
  const byNumber = (c) => new Map((c.Holes || []).map((h) => [h.HoleNumber, h])), HA = byNumber(A.course), HB = byNumber(B.course);
  const teeName = (t) => (/^Aim/.test(t) ? `aim point ${t.slice(8)}` : t === 'GreenCenterPoint' ? 'green\'s center' : `${t} tee`);
  const spots = (h) => new Map([...(h.Tees || []).filter((t) => pt(t.Position)).map((t) => [teeName(t.TeeType), t.Position]), ...(h.Pins || []).filter((p) => pt(p.Position)).map((p) => [`${p.Day} pin`, p.Position])]);
  for (const n of [...new Set([...HA.keys(), ...HB.keys()])].sort((a, b) => a - b)) {
    const a = HA.get(n), b = HB.get(n), at = spots(b || a), c = at.get('green\'s center') || [...at.values()][0], where = c ? { x: r2(c.x), z: r2(c.z), r: 15 } : {};
    if (!a || !b) { holes.push({ what: a ? 'removed' : 'added', text: `Hole ${n} ${a ? 'taken out' : 'added'}`, ...where }); continue; }
    if (a.Par !== b.Par) holes.push({ what: 'changed', text: `Hole ${n}: par ${a.Par} to ${b.Par}`, ...where });
    if (a.Index !== b.Index) holes.push({ what: 'changed', text: `Hole ${n}: index ${a.Index} to ${b.Index}`, ...where });
    const sa = spots(a);
    for (const [k, p] of at) {
      const w = sa.get(k);
      if (!w) holes.push({ what: 'added', text: `Hole ${n}: ${k} added`, x: r2(p.x), z: r2(p.z), r: 3 });
      else if (!near(p.x, w.x) || !near(p.z, w.z)) holes.push({ what: 'changed', text: `Hole ${n}: ${k} moved ${Math.hypot(p.x - w.x, p.z - w.z).toFixed(1)} m`, x: r2(p.x), z: r2(p.z), r: 3, from: [r2(w.x), r2(w.z)] });
    }
    for (const [k, p] of sa) if (!at.has(k)) holes.push({ what: 'removed', text: `Hole ${n}: ${k} taken out`, x: r2(p.x), z: r2(p.z), r: 3 });
  }
  add('Holes, tees and pins', holes, 'hole');

  // ---- the shapes
  const FA = A.real.features || {}, FB = B.real.features || {};
  const list = (l) => (Array.isArray(l) ? l : []).filter((s) => s?.pts?.length >= 2)
    .map((s) => ({ pts: s.pts, x: [s.hole ? 'hole' : '', s.flow ? 'stream' : '', s.banks ? 'banks' : '', s.sea ? 'sea' : '', s.width ?? '', s.surface ?? '', s.kind ?? '', s.density ?? '', s.hMin ?? '', s.hMax ?? ''].join('|') }));
  const coords = (l) => (l || []).filter((h) => h?.coords?.length >= 2).map((h) => ({ pts: h.coords.map((c) => [c.x, c.z]), x: h.innerOOB ? 'oob' : '' }));
  const shapes = (k, a, b) => { const [one, many = `${one}s`] = KINDS[k] || [k]; add(many[0].toUpperCase() + many.slice(1), shapeChanges(a, b).map((i) => (k === 'cartpath' ? { ...i, line: true } : i)), one); };
  for (const k of new Set([...Object.keys(KINDS).filter((q) => FA[q] || FB[q]), ...Object.keys(FA), ...Object.keys(FB)])) if (!same(FA[k], FB[k])) shapes(k, list(FA[k]), list(FB[k]));
  shapes('penalty', coords(A.course.Hazards), coords(B.course.Hazards));
  add('Out of bounds', shapeChanges(coords([A.course.pOOB]), coords([B.course.pOOB])), 'boundary');

  // ---- trees, tall grass, rocks, buildings, roads
  const R = { small: 3, medium: 4, large: 6 };
  const trees = (r) => (r.userTrees || []).map((t) => ({ x: t.x, z: t.z, r: R[t.size] || 4, k: `${t.size}|${t.kind || ''}` }));
  add('Your trees', pointChanges(trees(A.real), trees(B.real)), 'tree');
  shapes('treeArea', list(A.real.treeAreas), list(B.real.treeAreas));
  // (a mark that a tree is out: one more, a tree was taken out; one less, it's back)
  const marks = (r) => (r.removedTrees || []).map(([x, z]) => ({ x, z, r: 3, k: '' }));
  add('Trees found on the course', pointChanges(marks(A.real), marks(B.real)).map((i) => ({ ...i, what: i.what === 'added' ? 'removed' : 'added' })), 'tree', { ...WORDS, added: 'put back' });
  if (!same(A.real.tallGrass, B.real.tallGrass)) {
    const key = (s) => `${s.r}|${s.clear ? 1 : 0}|${s.pts.map((p) => `${Math.round(p[0] * 10)},${Math.round(p[1] * 10)}`).join(' ')}`;
    const strokes = (r) => (r.tallGrass || []).filter((g) => g?.pts?.length), left = new Map(), items = [];
    const at = (s) => { const [x, z] = middle(s.pts), q = box(s.pts); return { x: r2(x), z: r2(z), r: r2(Math.max(q[2] - q[0], q[3] - q[1]) / 2 + s.r) }; };
    const take = (s) => { const n = left.get(key(s)) || 0; if (n) left.set(key(s), n - 1); return n > 0; };
    for (const s of strokes(A.real)) left.set(key(s), (left.get(key(s)) || 0) + 1);
    for (const s of strokes(B.real)) if (!take(s)) items.push({ what: s.clear ? 'removed' : 'added', text: s.clear ? 'Tall grass rubbed out' : 'Tall grass painted', ...at(s) });
    for (const s of strokes(A.real)) if (take(s)) items.push({ what: s.clear ? 'added' : 'removed', text: s.clear ? 'Tall grass back where it was rubbed out' : 'Painted tall grass gone', ...at(s) });
    add('Tall grass', items, 'stroke', { ...WORDS, added: 'painted', removed: 'rubbed out' });
  }
  const rocks = (r) => (r.rocks || []).map((q) => ({ x: q.x, z: q.z, r: 2, k: `${q.size ?? ''}|${q.look ?? ''}` }));
  add('Rocks', pointChanges(rocks(A.real), rocks(B.real)), 'rock');
  const TA = A.real.buildingTypes || {}, TB = B.real.buildingTypes || {}, builds = [], guess = 'as the game guesses';
  for (const k of new Set([...Object.keys(TA), ...Object.keys(TB)])) {
    if (TA[k] === TB[k]) continue;
    const [x, z] = k.split(',').map(Number), out = TB[k] === 'removed', back = TA[k] === 'removed';
    builds.push({ what: out ? 'removed' : back ? 'added' : 'changed', text: out ? 'Building taken out' : back ? 'Building put back' : `Building: ${TA[k] || guess} to ${TB[k] || guess}`, x, z, r: 10 });
  }
  add('Buildings', builds, 'building', { ...WORDS, added: 'put back' });
  const DA = new Set(A.real.removedRoads || []), DB = new Set(B.real.removedRoads || []), roads = [];
  const road = (k, what) => { const pts = k.split(';').map((q) => q.split(',').map(Number)), [x, z] = pts[1] || pts[0]; roads.push({ what, text: what === 'removed' ? 'Road taken out' : 'Road put back', x, z, r: 8 }); };
  for (const k of DB) if (!DA.has(k)) road(k, 'removed');
  for (const k of DA) if (!DB.has(k)) road(k, 'added');
  add('Roads', roads, 'road', { ...WORDS, added: 'put back' });

  // ---- what has no place on the map
  const looks = [], say = (v) => (typeof v === 'string' ? `"${v}"` : typeof v === 'number' ? String(v) : null);
  for (const [k, name] of Object.entries(LOOKS)) {
    if (same(A.course[k], B.course[k])) continue;
    const a = say(A.course[k]), b = say(B.course[k]);
    looks.push({ what: 'changed', text: a && b ? `${name}: ${a} to ${b}` : `${name} changed` });
  }
  add('The course\'s look', looks, 'setting');
  add('The map\'s data', ['trees', 'treeRows'].filter((k) => !same(A.real[k], B.real[k])).map((k) => ({ what: 'changed', text: `The map's ${k === 'trees' ? 'trees' : 'tree rows'} changed` })), 'part');
  if (A.game && B.game) {
    const files = [...new Set([...Object.keys(A.game), ...Object.keys(B.game)])].filter((f) => !same(A.game[f], B.game[f]));
    add('Made with the designers', files.map((f) => ({ what: !A.game[f] ? 'added' : !B.game[f] ? 'removed' : 'changed', text: `${GAME_FILES[f] || f}${!A.game[f] ? ': added' : !B.game[f] ? ': taken out' : ': changed'}` })), 'design');
  }
  return groups;
}
