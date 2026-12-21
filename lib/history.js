// A course's earlier versions: every save (the course editors', the player's AI assistant's, an update
// from the map) keeps the course as it then is, so the player can compare any version with the course
// now, go back to it, or delete it to free its space.
//
// Kept small: the ground's heights - some 95% of a course's files, and nothing an editor changes -
// are left out, and the rest is kept in parts (each hole, each kind of shape, the trees, the looks...),
// compressed, each part once however many versions have it. A save adds only the parts it changed.
//
//   courses/<id>/history/index.br      the versions (JSON, brotli): { v, versions: [version] } newest first
//   courses/<id>/history/<hash>.br     a part, named by what's in it
//   version: { id, at, kind, by?, note?, did: [what it changed, a line each], ground, geo, game, parts, sets }
//     kind: first | save | assistant | takeback | update | restore | designers | other
//     parts: { name: hash | { l: [hash] } | { v: value } }  (a long list in runs; a small part in the index itself)
//
// In a version: the course file and the .real.json (all but heights, place and build notes), and what
// the game's own designers saved for the course in its game folder (trees, ground, turf, bridges...).
// Aerial photos, tree heights and the rest of what's downloaded aren't: no editor changes them.

import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import zlib from 'node:zlib';
import { compareStates, same, GAME_FILES } from './historydiff.js';

const COURSE_EXT = '.course.json';
const INLINE = 120;   // characters: a part this small is kept in the index
const RUN = [6000, 24000];   // characters: a long list is kept in runs of about this much
// (never kept, and left as they are when a version is put back)
const NOT_COURSE = new Set(['GolfSimBuilder']);
const NOT_REAL = new Set(['grid', 'geo', 'generated', 'version', 'source', 'edited']);

const sha = (s) => crypto.createHash('sha1').update(s).digest('base64url').slice(0, 16);
const pack = (s) => zlib.brotliCompressSync(Buffer.from(s), { params: { [zlib.constants.BROTLI_PARAM_QUALITY]: 9, [zlib.constants.BROTLI_PARAM_LGWIN]: 22 } });
const unpack = (f) => zlib.brotliDecompressSync(fs.readFileSync(f)).toString('utf8');
const readJson = (f) => JSON.parse(fs.readFileSync(f, 'utf8').replace(/^\uFEFF/, ''));
// (written beside it and moved over: a power cut never leaves half a file)
const writeWhole = (f, data) => { fs.writeFileSync(`${f}.part`, data); fs.renameSync(`${f}.part`, f); };
const sizeOf = (f) => { try { return fs.statSync(f).size; } catch { return 0; } };
const isPoint = (p) => p && Number.isFinite(p.x) && Number.isFinite(p.z);

// The ground's height as the editors work it out: bilinear on the grid
function heightOn(grid) {
  const h = new Float32Array(new Uint8Array(Buffer.from(grid.heights, 'base64')).buffer), { nx, nz, cell, minX, minZ } = grid;
  return (x, z) => {
    const fx = Math.max(0, Math.min(nx - 1.001, (x - minX) / cell)), fz = Math.max(0, Math.min(nz - 1.001, (z - minZ) / cell));
    const i = Math.floor(fx), j = Math.floor(fz), u = fx - i, v = fz - j, k = j * nx + i;
    return h[k] * (1 - u) * (1 - v) + h[k + 1] * u * (1 - v) + h[k + nx] * (1 - u) * v + h[k + nx + 1] * u * v;
  };
}

// ---- a course's state ({ course, real, game }) in parts, and back

function split({ course, real, game }) {
  const p = {};
  for (const [k, v] of Object.entries(course)) {
    if (k === 'Holes') (v || []).forEach((h, i) => { p[`hole:${i}`] = h; });
    else if (!NOT_COURSE.has(k)) p[`course:${k}`] = v;
  }
  for (const [k, v] of Object.entries(real)) {
    if (k === 'features') for (const [f, l] of Object.entries(v || {})) p[`shape:${f}`] = l;
    else p[`real:${k}`] = v;
  }
  for (const [k, v] of Object.entries(game || {})) p[`game:${k}`] = v;
  return p;
}
function join(parts, hasGame) {
  const course = {}, real = { features: {} }, game = hasGame ? {} : null, holes = [];
  for (const [name, v] of Object.entries(parts)) {
    const i = name.indexOf(':'), t = name.slice(0, i), k = name.slice(i + 1);
    if (t === 'hole') holes[+k] = v;
    else if (t === 'course') course[k] = v;
    else if (t === 'shape') real.features[k] = v;
    else if (t === 'real') real[k] = v;
    else if (t === 'game' && game) game[k] = v;
  }
  course.Holes = holes;
  return { course, real, game };
}
// A long list in runs, cut where an item's own hash says to: one item changed, added or taken out
// changes the run it's in and leaves the others as they were
function runs(list) {
  const out = [];
  let run = [], n = 0;
  for (const v of list) {
    const s = JSON.stringify(v ?? null);
    run.push(s); n += s.length;
    if (n >= RUN[1] || (n >= RUN[0] && crypto.createHash('sha1').update(s).digest()[0] % 4 === 0)) { out.push(`[${run.join(',')}]`); run = []; n = 0; }
  }
  if (run.length) out.push(`[${run.join(',')}]`);
  return out;
}
// (what stands for each part in the index, and the text of those kept as files)
function refsOf(state) {
  const parts = {}, texts = new Map();
  for (const [name, v] of Object.entries(split(state))) {
    const s = JSON.stringify(v);
    if (s === undefined) continue;
    const keep = (t) => { const h = sha(t); texts.set(h, t); return h; };
    if (s.length <= INLINE) parts[name] = { v }; else if (Array.isArray(v) && s.length > RUN[1]) parts[name] = { l: runs(v).map(keep) }; else parts[name] = keep(s);
  }
  return { parts, texts };
}
const sameParts = (a, b) => { const ka = Object.keys(a), kb = Object.keys(b); return ka.length === kb.length && ka.every((k) => k in b && same(a[k], b[k])); };
const own = (p) => Object.fromEntries(Object.entries(p).filter(([k]) => !k.startsWith('game:')));
// (with the course not in the game on one side - not put there yet, or taken out - the course alone counts)
const sameVersion = (v, parts, hasGame) => (v.game && hasGame ? sameParts(v.parts, parts) : sameParts(own(v.parts), own(parts)));
const filesOf = (v) => new Set(Object.values(v.parts).flatMap((r) => (typeof r === 'string' ? [r] : r.l || [])));

export function createHistory({ coursesDir, gameDir = null, log = () => {} }) {
  const baseOf = (id) => {
    const b = /^[\w-]+$/.test(id || '') ? path.join(coursesDir, id, id) : null;
    if (!b || !fs.existsSync(b + COURSE_EXT)) throw new Error('No such course');
    return b;
  };
  const dirOf = (id) => path.join(coursesDir, id, 'history');
  const partFile = (id, h) => path.join(dirOf(id), `${h}.br`);
  const gameFolder = (id) => { const d = gameDir && path.join(gameDir, id); return d && fs.existsSync(path.join(d, 'play.json')) ? d : null; };
  const listDir = (id) => { try { return fs.readdirSync(dirOf(id)); } catch { return []; } };
  const bytesOf = (id) => listDir(id).reduce((n, f) => n + sizeOf(path.join(dirOf(id), f)), 0);

  // (one that can't be read is never written over: the versions' parts are still there)
  function readIndex(id) {
    const f = path.join(dirOf(id), 'index.br');
    if (!fs.existsSync(f)) return { v: 1, versions: [] };
    try { const o = JSON.parse(unpack(f)); if (Array.isArray(o.versions)) return o; } catch { /* below */ }
    throw new Error('This course\'s list of earlier versions is damaged');
  }
  const writeIndex = (id, ix) => { fs.mkdirSync(dirOf(id), { recursive: true }); writeWhole(path.join(dirOf(id), 'index.br'), pack(JSON.stringify(ix))); };

  // The course as it's saved now: { course, real, game, ground, geo, parts, texts }
  function live(id) {
    const base = baseOf(id), course = readJson(base + COURSE_EXT);
    const full = fs.existsSync(`${base}.real.json`) ? readJson(`${base}.real.json`) : {};
    const real = Object.fromEntries(Object.entries(full).filter(([k]) => !NOT_REAL.has(k)));
    const dir = gameFolder(id);
    let game = null;
    if (dir) {
      game = {};
      for (const f of Object.keys(GAME_FILES)) {
        let j;
        try { j = readJson(path.join(dir, f)); } catch { continue; }
        if (!j || typeof j !== 'object') continue;
        // (the assistant's rocks are the course's own list, laid here by the game editor's Save)
        if (f === 'trees_design.json' && Array.isArray(j.rockEdits)) { j.rockEdits = j.rockEdits.filter((r) => !r?.source); if (!j.rockEdits.length) delete j.rockEdits; }
        game[f] = j;
      }
    }
    const state = { course, real, game };
    return { ...state, ground: full.grid?.heights ? sha(full.grid.heights) : '', geo: full.geo ? [...(full.geo.lat || []), ...(full.geo.lon || [])] : null, ...refsOf(state) };
  }
  function part(id, h) {
    let s = null;
    try { s = unpack(partFile(id, h)); } catch { /* missing or damaged */ }
    // (what's in it is its name: one damaged on the disk is never put in the course)
    if (s === null || sha(s) !== h) throw new Error('Part of that version is missing or damaged on this computer');
    return JSON.parse(s);
  }
  function load(id, v) {
    const parts = {};
    for (const [k, r] of Object.entries(v.parts)) {
      parts[k] = typeof r === 'string' ? part(id, r) : r.l ? r.l.flatMap((h) => part(id, h)) : r.v;
    }
    return join(parts, v.game);
  }

  // ---- the assistant's change sets as they stand (which the course has, which were taken back)
  const setsFile = (id) => path.join(coursesDir, id, `${id}.sat`, 'mcp', 'changes.json');
  const setList = (s) => (Array.isArray(s) ? s : s?.sets || []);
  function setsNow(id) {
    try {
      return setList(readJson(setsFile(id))).map((q) => ({ id: q.id, ...(q.undone ? { undone: 1 } : {}), ...(q.lookRemoved ? { look: 1 } : {}), out: (q.changes || []).flatMap((c, i) => (c.removed ? [i] : [])) }));
    } catch { return []; }
  }
  function putSets(id, was) {
    let s;
    try { s = readJson(setsFile(id)); } catch { return; }
    const now = new Date().toISOString(), old = new Map((was || []).map((q) => [q.id, q]));
    for (const q of setList(s)) {
      const w = old.get(q.id);
      if (!w || w.undone) { q.undone ||= now; continue; }
      delete q.undone;
      if (w.look) q.lookRemoved ||= now; else delete q.lookRemoved;
      (q.changes || []).forEach((c, i) => { if (w.out?.includes(i)) c.removed ||= now; else delete c.removed; });
    }
    writeWhole(setsFile(id), JSON.stringify(s, null, 1));
  }

  // The course as it is, kept as a version - unless it's what the newest one has
  function record(id, { kind = 'save', by, note } = {}) {
    const now = live(id), ix = readIndex(id), last = ix.versions[0];
    if (last && sameVersion(last, now.parts, !!now.game)) return;
    let did = [];
    if (last) {
      try {
        const groups = compareStates(load(id, last), now);
        did = groups.map((g) => (g.n === 1 ? g.items[0].text : `${g.title}: ${g.text}`)).slice(0, 8);
        if (kind === 'other' && groups.length && groups.every((g) => g.title === 'Made with the designers')) kind = 'designers';
      } catch { /* the version before can't be read: this one is kept all the same */ }
    } else if (kind === 'other') kind = 'first';
    fs.mkdirSync(dirOf(id), { recursive: true });
    for (const [h, s] of now.texts) if (!sizeOf(partFile(id, h))) writeWhole(partFile(id, h), pack(s));
    ix.versions.unshift({
      id: crypto.randomUUID().slice(0, 8), at: new Date().toISOString(), kind, ...(by ? { by: String(by).slice(0, 80) } : {}), ...(note ? { note: String(note).slice(0, 300) } : {}),
      did, ground: now.ground, geo: now.geo, game: !!now.game, parts: now.parts, sets: setsNow(id),
    });
    writeIndex(id, ix);
  }
  // (keeping a version never stands in the way of a save: what went wrong is logged)
  const safely = (id, o) => { try { record(id, o); } catch (err) { log(`${id}: this version wasn't kept (${err.message})`); } };

  const find = (ix, vid) => { const v = ix.versions.find((q) => q.id === vid); if (!v) throw new Error('That version is no longer kept'); return v; };
  // (the course built again round another point: an older version's places would all be off)
  const moved = (a, b) => !!(a && b && (Math.abs(a[0] - b[0]) > 5e-6 || Math.abs(a[3] - b[3]) > 5e-6));

  return {
    // Before a change is saved: what's there kept, if no version has it (the first save since versions
    // began, or changed since by the designers in a round). After: the course as saved, { kind, by, note }
    before(id) { safely(id, { kind: 'other' }); },
    after(id, o) { safely(id, o); },

    // { versions: [{ id, at, kind, by, note, did, own, current, moved }], bytes, all: { bytes, courses } }
    // own: the bytes deleting it alone would free; bytes: what all this course's versions take
    list(id) {
      const now = live(id), ix = readIndex(id), uses = new Map();
      for (const v of ix.versions) for (const h of filesOf(v)) uses.set(h, (uses.get(h) || 0) + 1);
      const current = ix.versions.find((v) => sameVersion(v, now.parts, !!now.game)), all = { bytes: 0, courses: 0 };
      for (const d of fs.readdirSync(coursesDir, { withFileTypes: true })) { const b = d.isDirectory() ? bytesOf(d.name) : 0; if (b) { all.bytes += b; all.courses++; } }
      return {
        versions: ix.versions.map((v) => ({
          id: v.id, at: v.at, kind: v.kind, by: v.by || '', note: v.note || '', did: v.did || [], current: v === current, moved: moved(v.geo, now.geo),
          own: [...filesOf(v)].reduce((n, h) => n + (uses.get(h) === 1 ? sizeOf(partFile(id, h)) : 0), 0),
        })),
        bytes: bytesOf(id), all,
      };
    },

    // What changed from one version to another (or 'now': the course as saved): { groups, n }
    compare(id, a, b = 'now') {
      const now = live(id), ix = readIndex(id);
      const get = (q) => { if (q === 'now') return now; const v = find(ix, q); return { ...load(id, v), geo: v.geo }; };
      const A = get(a), B = get(b);
      if (moved(A.geo, B.geo)) throw new Error('The course was built again round another point on the map between these two, so they can\'t be laid over each other');
      const groups = compareStates(A, B);
      return { a, b, groups, n: groups.reduce((n, g) => n + g.n, 0) };
    },

    // The course put back as it was in a version. What it is now is kept as a version first, so going
    // back can itself be gone back on: if that can't be kept, nothing is changed
    restore(id, vid) {
      const base = baseOf(id), v = find(readIndex(id), vid), cur = live(id);
      if (moved(v.geo, cur.geo)) throw new Error('The course was built again round another point on the map since that version, so it can\'t be put back');
      const old = load(id, v);
      record(id, { kind: 'other' });
      const had = readJson(base + COURSE_EXT), rf = `${base}.real.json`, realHad = fs.existsSync(rf) ? readJson(rf) : null, edited = new Date().toISOString();
      // (kept from now: where the course is, its heights, how it was built)
      const course = { ...old.course, ...(had.GolfSimBuilder ? { GolfSimBuilder: { ...had.GolfSimBuilder, edited } } : {}) };
      const real = realHad && { ...Object.fromEntries(Object.entries(realHad).filter(([k]) => NOT_REAL.has(k))), ...old.real, edited };
      if (cur.ground && cur.ground !== v.ground) {
        const h = heightOn(realHad.grid), set = (p) => { if (isPoint(p)) p.y = Math.round(h(p.x, p.z) * 1000) / 1000; };
        for (const q of course.Holes) for (const t of [...(q.Tees || []), ...(q.Pins || [])]) set(t.Position);
        for (const q of [course.pOOB, ...(course.Hazards || [])]) (q?.coords || []).forEach(set);
      }
      writeWhole(base + COURSE_EXT, JSON.stringify(course, null, 1));
      if (real) writeWhole(rf, JSON.stringify(real));
      putSets(id, v.sets);
      // (and the designers' files, when that version had the course in the game)
      const dir = gameFolder(id);
      if (old.game && dir) {
        for (const f of Object.keys(GAME_FILES)) {
          if (same(old.game[f], cur.game?.[f])) continue;
          const file = path.join(dir, f);
          let j = old.game[f];
          if (f === 'trees_design.json') {
            // (the assistant's rocks stay as they are: the game editor lays them from the course's list)
            let rocks = [];
            try { rocks = (readJson(file).rockEdits || []).filter((r) => r?.source); } catch { /* none */ }
            if (rocks.length) j = { version: 1, ...j, rockEdits: [...(j?.rockEdits || []), ...rocks] };
          }
          if (j) writeWhole(file, JSON.stringify(j)); else fs.rmSync(file, { force: true });
        }
      }
      safely(id, { kind: 'restore', note: v.at });
      log(`${id}: put back as it was ${v.at}`);
      return { ok: true, at: v.at };
    },

    // Versions deleted for good: { ids } or { older: true }, all but the course as it is now. The course
    // itself isn't touched. -> { deleted, freed }
    remove(id, { ids = [], older = false } = {}) {
      const now = older ? live(id) : null, ix = readIndex(id), was = bytesOf(id);
      const cur = now && ix.versions.find((v) => sameVersion(v, now.parts, !!now.game));
      const pick = new Set(Array.isArray(ids) ? ids : []), left = ix.versions.filter((v) => (older ? v === cur : !pick.has(v.id)));
      const deleted = ix.versions.length - left.length;
      if (!deleted) throw new Error(older ? 'No earlier versions to delete' : 'That version is no longer kept');
      ix.versions = left;
      writeIndex(id, ix);
      // (then the parts no version has any more)
      const used = new Set(left.flatMap((v) => [...filesOf(v)]));
      for (const f of listDir(id)) if (/^[\w-]{16}\.br(\.part)?$/.test(f) && !used.has(f.slice(0, 16))) fs.rmSync(path.join(dirOf(id), f), { force: true });
      const freed = Math.max(0, was - bytesOf(id));
      log(`${id}: ${deleted} version(s) deleted, ${freed} bytes freed`);
      return { deleted, freed };
    },
  };
}
