// A course's earlier versions (lib/history.js): one kept with each save, small, compared, put back
// and deleted, on a small made-up course; and the AI assistant's changes kept as versions too.
//   node test/history-test.js [a course's folder: how big its versions are, on a copy]
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { compareStates } from '../lib/historydiff.js';
import { createHistory } from '../lib/history.js';
import { createCourseMcp } from '../lib/coursemcp.js';

const root = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-history-'));
const dir = path.join(root, 'courses'), games = path.join(root, 'game');
const ID = 'Test_Links', base = path.join(dir, ID, ID), game = path.join(games, ID);
fs.mkdirSync(`${base}.sat`, { recursive: true });
fs.mkdirSync(game, { recursive: true });
const read = (f) => JSON.parse(fs.readFileSync(f, 'utf8')), write = (f, o) => fs.writeFileSync(f, JSON.stringify(o));
const course = () => read(`${base}.course.json`), real = () => read(`${base}.real.json`);
const P = (x, z) => ({ x, y: 0, z });
const hole = (n, tee, green) => ({ HoleNumber: n, Par: 4, Index: n, Tees: [{ TeeType: 'Black', Position: P(...tee) }, { TeeType: 'GreenCenterPoint', Position: P(...green) }], Pins: [{ Day: 'Thursday', Position: P(...green) }] });
const square = (x, z, h) => [[x - h, z - h], [x + h, z - h], [x + h, z + h], [x - h, z + h]];
// (a real course's lists are far longer than the index keeps in itself)
const many = (n, f) => Array.from({ length: n }, (_, i) => f(i));
const grid = (y) => ({ minX: -500, minZ: -500, cell: 10, nx: 101, nz: 101, heights: Buffer.from(new Float32Array(101 * 101).fill(y).buffer).toString('base64') });
write(`${base}.course.json`, { CourseName: 'Test Links', Location: 'Nowhere', CourseLat: 40, CourseLong: -83, DefaultStimp: 10, Holes: [hole(1, [-300, -300], [-300, 0]), hole(2, [100, 100], [300, 300])], Hazards: [], pOOB: { coords: [] }, GolfSimBuilder: { osmId: 7, frame: { lat0: 40, lon0: -83 } } });
write(`${base}.real.json`, {
  geo: { lat: [40, 0, 1 / 111000], lon: [-83, 1 / 85000, 0] }, grid: grid(0), generated: 'then',
  features: { green: many(18, (i) => ({ hole: false, pts: square(i * 40 - 400, 0, 9) })), bunker: many(40, (i) => ({ hole: false, pts: square(i * 20 - 400, 60, 4) })), water: [{ hole: false, pts: square(0, -200, 30) }] },
  trees: many(300, (i) => [i, -i]), treeRows: [], userTrees: [],
});
fs.writeFileSync(path.join(game, 'play.json'), '{}');
const rock = { x: 5, z: 5, added: true, size: 1, source: true };
write(path.join(game, 'trees_design.json'), { version: 1, size: 1, trees: many(30, (i) => ({ x: i, z: i, size: 1.5 })), rockEdits: [rock] });

const logs = [];
const H = createHistory({ coursesDir: dir, gameDir: games, log: (m) => logs.push(m) });
const save = (change, o = { kind: 'save' }) => { H.before(ID); const c = course(), r = real(); change(c, r); write(`${base}.course.json`, c); write(`${base}.real.json`, r); H.after(ID, o); };

// ---- kept with each save
assert.deepEqual(H.list(ID).versions, [], 'none yet');
const c0 = course(), r0 = real();
save((c, r) => { r.features.bunker[3].pts = square(-338, 62, 5); r.features.bunker.push({ hole: false, pts: square(200, 200, 5) }); c.Holes[1].Pins[0].Position = P(305, 300); });
let l = H.list(ID);
assert.deepEqual(l.versions.map((v) => v.kind), ['save', 'first'], 'the course as it was before the first save is kept too');
assert.deepEqual(l.versions.map((v) => v.current), [true, false]);
assert.ok(l.versions[0].did.includes('Bunkers: 1 added, 1 changed'), JSON.stringify(l.versions[0].did));
assert.ok(l.versions[0].did.includes('Hole 2: Thursday pin moved 5.0 m'));
const first = l.versions[1].id;
save(() => {});
H.before(ID);
assert.equal(H.list(ID).versions.length, 2, 'nothing changed, nothing kept');
const size2 = H.list(ID).bytes;
save((c) => { c.DefaultStimp = 12; });
assert.ok(H.list(ID).bytes - size2 < 200, 'a small change takes next to nothing');
assert.ok(l.bytes < fs.statSync(`${base}.real.json`).size / 10, 'heights left out');
assert.equal(l.all.courses, 1);

// ---- the designers' files: a version of their own, noticed as an editor opens the course
write(path.join(game, 'turf.json'), { fairway: { main: 'a'.repeat(200) } });
H.before(ID);
l = H.list(ID);
assert.equal(l.versions[0].kind, 'designers');
// (the assistant's rocks laid by the game editor's Save are the course's own list, not a design)
const d = read(path.join(game, 'trees_design.json')); d.rockEdits.push({ ...rock, x: 9 }); write(path.join(game, 'trees_design.json'), d);
H.before(ID);
assert.equal(H.list(ID).versions.length, l.versions.length);

// ---- the player's own buildings, fences, roads and tracks: kept, and put back or taken away with the version
{
  const f = path.join(game, 'structures.json');
  const without = H.list(ID).versions[0].id;
  const house = { version: 1, buildings: [{ id: 'a1', type: 'house', x: 10, z: 20, yaw: 0, width: 15, depth: 11, seed: 7 }], lines: [] };
  write(f, house);
  H.before(ID);
  const withOne = H.list(ID).versions[0].id;
  assert.notEqual(withOne, without, 'a version of their own');
  assert.ok(H.compare(ID, without, withOne).groups.some((g) => g.items.some((i) => /Buildings, fences, roads and tracks/.test(i.text))));
  H.restore(ID, without);
  assert.ok(!fs.existsSync(f), 'none in the version, none left');
  H.restore(ID, withOne);
  assert.deepEqual(read(f), house, 'back as they were');
  H.restore(ID, without);
}

// ---- compared
const cmp = H.compare(ID, first);
const bunkers = cmp.groups.find((g) => g.title === 'Bunkers');
assert.deepEqual(bunkers.items.map((i) => i.what).sort(), ['added', 'changed']);
assert.deepEqual(bunkers.items.find((i) => i.what === 'changed').was, square(-340, 60, 4));
assert.ok(cmp.groups.some((g) => g.items.some((i) => i.text === 'Green speed: 10 to 12')));
assert.ok(cmp.groups.some((g) => g.title === 'Made with the designers'));
assert.equal(H.compare(ID, first, first).n, 0);
{ // a shape moved clear of where it was is one shape moved, whatever was added or taken out by it
  const sq = (x, z, r = 4) => ({ pts: [[x, z], [x + r, z], [x + r, z + r], [x, z + r]] }), st = (bunker) => ({ course: {}, real: { features: { bunker } } });
  const [g] = compareStates(st([sq(0, 0), sq(12, 0, 5), sq(200, 0)]), st([sq(9, 3), sq(200, 0), sq(100, 0)]));
  assert.equal(g.text, '1 added, 1 changed, 1 taken out');
  assert.deepEqual(g.items.find((i) => i.what === 'changed').was[0], [0, 0]);
}
assert.throws(() => H.compare(ID, 'nope'), /no longer kept/);

// ---- put back: all of it, but not the heights or how it was built; and gone back on
const before = { c: course(), r: real() };
write(`${base}.real.json`, { ...real(), grid: grid(7) });   // (the ground downloaded again since)
const n0 = H.list(ID).versions.length;
H.restore(ID, first);
assert.deepEqual(real().features, r0.features);
assert.deepEqual(real().grid, grid(7), 'the heights as they are now');
assert.equal(course().DefaultStimp, 10);
assert.equal(course().GolfSimBuilder.osmId, 7);
assert.equal(course().Holes[1].Pins[0].Position.y, 7, 'on the ground as it is now');
assert.deepEqual({ ...course().Holes[1].Pins[0].Position, y: 0 }, c0.Holes[1].Pins[0].Position);
assert.ok(!fs.existsSync(path.join(game, 'turf.json')), 'a design made since is out');
assert.equal(read(path.join(game, 'trees_design.json')).rockEdits.length, 2, 'the assistant\'s rocks left to the editor');
l = H.list(ID);
assert.equal(l.versions.length, n0 + 1);
assert.equal(l.versions[0].kind, 'restore');
H.restore(ID, l.versions[1].id);
assert.deepEqual(real().features, before.r.features, 'and back again');
assert.equal(course().DefaultStimp, 12);
assert.ok(fs.existsSync(path.join(game, 'turf.json')));

// ---- a damaged part is never put in the course; nor is anything changed
{
  const hd = path.join(dir, ID, 'history'), was = fs.readFileSync(`${base}.real.json`, 'utf8');
  const big = fs.readdirSync(hd).filter((f) => f !== 'index.br').map((f) => path.join(hd, f)), kept = big.map((f) => fs.readFileSync(f));
  big.forEach((f) => fs.writeFileSync(f, 'junk'));
  assert.throws(() => H.restore(ID, first), /damaged/);
  assert.equal(fs.readFileSync(`${base}.real.json`, 'utf8'), was);
  big.forEach((f, i) => fs.writeFileSync(f, kept[i]));
  const ix = fs.readFileSync(path.join(hd, 'index.br'));
  fs.writeFileSync(path.join(hd, 'index.br'), 'junk');
  save((c) => { c.DefaultStimp = 9; });
  assert.equal(course().DefaultStimp, 9, 'the save goes through all the same');
  assert.ok(logs.some((m) => /wasn't kept/.test(m)));
  assert.equal(fs.readFileSync(path.join(hd, 'index.br'), 'utf8'), 'junk', 'and the list is not written over');
  assert.throws(() => H.restore(ID, first), /damaged/);
  fs.writeFileSync(path.join(hd, 'index.br'), ix);
}

// ---- the AI assistant's changes: a version each, and its list of change sets goes with the version
const mcp = createCourseMcp({ coursesDir: dir, history: H });
const tool = async (name, args) => { const r = await mcp.handle({ jsonrpc: '2.0', id: 1, method: 'tools/call', params: { name, arguments: args } }, {}); assert.ok(r.result && !r.result.isError, JSON.stringify(r)); return r.result; };
await tool('edit_course', { course: ID, note: 'an oak', changes: [{ type: 'add_tree', x: 50, z: 50, size: 'large' }] });
l = H.list(ID);
assert.deepEqual([l.versions[0].kind, l.versions[0].note], ['assistant', 'an oak']);
const withOak = l.versions[0].id;
assert.equal(real().userTrees.length, 1);
mcp.editors.undo(ID, mcp.editors.state(ID).sets[0].id);
assert.equal(H.list(ID).versions[0].kind, 'takeback');
H.restore(ID, withOak);
assert.equal(real().userTrees.length, 1);
assert.ok(!mcp.editors.state(ID).sets[0].undone, 'the set is in the course again');
H.restore(ID, first);
assert.ok(mcp.editors.state(ID).sets[0].undone, 'made after that version: not in the course');

// ---- built again round another point: not put back, not laid over
write(`${base}.real.json`, { ...real(), geo: { lat: [40.01, 0, 1 / 111000], lon: [-83, 1 / 85000, 0] } });
assert.ok(H.list(ID).versions.every((v) => v.moved));
assert.throws(() => H.restore(ID, withOak), /another point/);
assert.throws(() => H.compare(ID, withOak), /another point/);
write(`${base}.real.json`, { ...real(), geo: r0.geo });

// ---- deleted: only what no other version has goes, and the course is untouched
l = H.list(ID);
const was = [fs.readFileSync(`${base}.course.json`, 'utf8'), fs.readFileSync(`${base}.real.json`, 'utf8')];
const one = l.versions.find((v) => v.id === withOak);
let gone = H.remove(ID, { ids: [withOak] });
assert.equal(gone.deleted, 1);
assert.ok(Math.abs(gone.freed - one.own) < 600, `about its own size: ${gone.freed}, ${one.own}`);
assert.equal(H.list(ID).versions.length, l.versions.length - 1);
for (const v of H.list(ID).versions) H.compare(ID, v.id);   // (all the others still whole)
assert.throws(() => H.remove(ID, { ids: [withOak] }), /no longer kept/);
gone = H.remove(ID, { older: true });
l = H.list(ID);
assert.deepEqual(l.versions.map((v) => v.current), [true]);
assert.throws(() => H.remove(ID, { older: true }), /No earlier/);
assert.equal(H.compare(ID, l.versions[0].id).n, 0);
assert.deepEqual([fs.readFileSync(`${base}.course.json`, 'utf8'), fs.readFileSync(`${base}.real.json`, 'utf8')], was);
for (const bad of ['../Test_Links', '', 'Nope']) assert.throws(() => H.list(bad), /No such course/);

// ---- a real course's sizes, on a copy
if (process.argv[2]) {
  const id = path.basename(process.argv[2]), to = path.join(dir, id);
  fs.mkdirSync(to);
  for (const e of ['.course.json', '.real.json']) fs.copyFileSync(path.join(process.argv[2], id + e), path.join(to, id + e));
  const rf = path.join(to, `${id}.real.json`), kb = (n) => `${(n / 1024).toFixed(1)} KB`;
  const t0 = performance.now(); H.before(id); const t1 = performance.now();
  let b = H.list(id).bytes, line = `${id}: file ${kb(fs.statSync(rf).size)}, first version ${kb(b)} (${Math.round(t1 - t0)} ms)`;
  for (const [what, change] of [['a tree', (r) => { (r.userTrees ||= []).push({ x: 1, z: 2, size: 'medium' }); }], ['a bunker moved', (r) => { const s = (r.features.bunker || r.features.green)[0]; s.pts = s.pts.map(([x, z]) => [x + 3, z]); }], ['a fairway moved', (r) => { const s = r.features.fairway[0]; s.pts = s.pts.map(([x, z]) => [x + 3, z]); }]]) {
    const r = read(rf); change(r); const t = performance.now(); H.before(id); fs.writeFileSync(rf, JSON.stringify(r)); H.after(id, { kind: 'save' });
    const n = H.list(id).bytes; line += `; ${what} +${kb(n - b)} (${Math.round(performance.now() - t)} ms)`; b = n;
  }
  console.log(line);
}
fs.rmSync(root, { recursive: true, force: true });
console.log('history: ok');
