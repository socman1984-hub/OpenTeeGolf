// The courses as MCP tools (lib/coursemcp.js): the protocol, each tool on a small made-up course,
// change sets and taking them back, the HTTP door and the stdio one.
//   node test/coursemcp-test.js
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { EventEmitter } from 'node:events';
import { fileURLToPath } from 'node:url';
import jpeg from 'jpeg-js';
import { createCourseMcp, serveMcp, viewFromId, fetchPicture, MCP_VERSIONS } from '../lib/coursemcp.js';

const ROOT = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-mcp-'));
const ID = 'Test_Links', base = path.join(dir, ID, ID);
fs.mkdirSync(`${base}.sat`, { recursive: true });
const P = (x, z) => ({ x, y: 0, z });
const hole = (n, tee, green) => ({ HoleNumber: n, Par: 4, Tees: [{ TeeType: 'Black', Position: P(...tee) }, { TeeType: 'GreenCenterPoint', Position: P(...green) }], Pins: [] });
fs.writeFileSync(`${base}.course.json`, JSON.stringify({ CourseName: 'Test Links', Location: 'Nowhere', CourseLat: 40, CourseLong: -83, DefaultStimp: 10, Holes: [hole(1, [-300, -300], [-300, 0]), hole(2, [100, 100], [300, 300])] }));
const square = (x, z, h) => [[x - h, z - h], [x + h, z - h], [x + h, z + h], [x - h, z + h]];
fs.writeFileSync(`${base}.real.json`, JSON.stringify({
  geo: { lat: [40, 0, 1 / 111000], lon: [-83, 1 / 85000, 0] }, grid: { minX: -500, minZ: -500, cell: 10, nx: 101, nz: 101 },
  features: { green: [], water: [{ hole: false, pts: square(0, -200, 30) }] }, trees: [], treeRows: [],
}));
fs.writeFileSync(path.join(`${base}.sat`, 'buildings.json'), JSON.stringify([{ pts: square(200, -100, 8) }]));
const real = () => JSON.parse(fs.readFileSync(`${base}.real.json`, 'utf8'));
const courseData = () => JSON.parse(fs.readFileSync(`${base}.course.json`, 'utf8'));

const picture = (w, h) => jpeg.encode({ width: w, height: h, data: Buffer.alloc(w * h * 4, 120) }, 80).data;
const mcp = createCourseMcp({
  coursesDir: dir, version: '9.9.9',
  aerial: async (area) => ({ aerial: picture(area.w, area.h), map: picture(area.w, area.h) }),
  download: async () => picture(800, 600),
});
let n = 0;
const rpc = (method, params, session) => mcp.handle({ jsonrpc: '2.0', id: ++n, method, ...(params ? { params } : {}) }, session);
const tool = async (name, args) => {
  const r = await rpc('tools/call', { name, arguments: args });
  assert.ok(r.result, JSON.stringify(r.error));
  return { ...r.result, text: r.result.content[0].text };
};

// ---- the protocol
const session = {};
let r = await rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test-client', version: '1' } }, session);
assert.equal(r.result.protocolVersion, '2025-06-18');
assert.deepEqual(r.result.capabilities, { tools: { listChanged: false } });
assert.equal(r.result.serverInfo.version, '9.9.9');
assert.match(r.result.instructions, /x east, z north/);
assert.equal(session.client, 'test-client');
assert.equal((await rpc('initialize', { protocolVersion: '1999-01-01' })).result.protocolVersion, MCP_VERSIONS[0], 'an unknown version gets the latest');
assert.equal(await mcp.handle({ jsonrpc: '2.0', method: 'notifications/initialized' }), null, 'a notification gets no reply');
assert.deepEqual((await rpc('ping')).result, {});
assert.equal((await rpc('resources/list')).error.code, -32601);
assert.equal((await mcp.handle({ id: 1, method: 'ping' })).error.code, -32600);
r = await rpc('tools/list', { _meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' } });
assert.equal(r.error.code, -32022, 'a newer revision is told which are supported');
assert.deepEqual(r.error.data.supported, MCP_VERSIONS);
const listed = (await rpc('tools/list')).result.tools;
assert.ok(listed.every((t) => /^[\w-]{1,64}$/.test(t.name) && t.description && t.inputSchema.type === 'object'));
assert.ok(listed.find((t) => t.name === 'get_course').annotations.readOnlyHint);
assert.ok(listed.find((t) => t.name === 'edit_course').annotations.destructiveHint);
assert.ok(!listed.some((t) => t.name === 'put_course_in_game'), 'no export tool without the helper');
assert.equal((await rpc('tools/call', { name: 'nope' })).error.code, -32602);
r = await tool('get_course', { course: 'Missing' });
assert.ok(r.isError && /list_courses/.test(r.text), 'a mistake of the assistant is a tool error, not a protocol one');

// ---- reading
assert.deepEqual(JSON.parse((await tool('list_courses')).text).courses, [{ id: ID, name: 'Test Links', location: 'Nowhere', holes: 2 }]);
const got = JSON.parse((await tool('get_course', { course: ID })).text);
assert.deepEqual(got.extent, { minX: -500, minZ: -500, maxX: 500, maxZ: 500 });
assert.deepEqual(got.holes[0], { hole: 1, par: 4, tee: { x: -300, z: -300 }, green: { x: -300, z: 0 }, length_m: 300 });
assert.equal(got.buildings.count, 1);
assert.deepEqual(got.water, [{ kind: 'pond', x: 0, z: -200 }]);
assert.ok(got.the_game_has.tree_species.oak && got.the_game_has.building_types.includes('clubhouse'));
const wasType = got.buildings.list[0].type;

r = await tool('view_course_area', { course: ID, hole: 2, layer: 'both' });
assert.equal(r.content.length, 3, 'text and two pictures');
assert.equal(r.content[1].type, 'image');
assert.equal(r.content[1].mimeType, 'image/jpeg');
assert.equal(Buffer.from(r.content[1].data, 'base64')[0], 0xff);
const view = r.text.match(/^view: (.+)$/m)[1], area = viewFromId(view);
assert.deepEqual(area, { minX: 30, minZ: 30, maxX: 370, maxZ: 370, w: 784, h: 784 });
assert.match(r.text, /Hole 2 \(par 4\): tee at pixel \(161, 623\), green at pixel \(623, 161\)/);
assert.match(r.text, /0 trees here/);
assert.equal((await tool('view_course_area', { course: ID })).content.length, 2);
assert.ok((await tool('view_course_area', { course: ID, x: 5000, z: 0 })).isError);
assert.equal(viewFromId('1,2,3'), null);

// ---- changing
const before = fs.readFileSync(`${base}.real.json`, 'utf8');
r = await tool('edit_course', {
  course: ID, note: 'From the 2nd hole photo', view,
  changes: [
    { type: 'add_tree', x: 150, z: 150, size: 'large', species: 'oak' },
    { type: 'add_tree', px: 392, py: 392, size: 'small' },                 // the middle of the view: (200, 200)
    { type: 'add_tree', x: 150.5, z: 150, size: 'large' },                 // one stands there now
    { type: 'add_tree', x: 9000, z: 0 },                                   // off the course
    { type: 'add_tree', x: 200, z: -100 },                                 // on the building
    { type: 'add_tree_area', x: -100, z: 300, radius_m: 30, density: 'dense', species: 'conifer', height_min_m: 18, height_max_m: 28 },
    { type: 'add_tree_area', points: [[300, -300], [340, -300], [340, -260]], density: 'sparse' },
    { type: 'tall_grass', x: 0, z: 0, radius_m: 12 },
    { type: 'set_building', x: 201, z: -99, building: wasType === 'barn' ? 'shed' : 'barn' },
    { type: 'set_water', x: 5, z: -205, water: 'stream', banks: true },
    { type: 'add_tree', x: 0, z: 0, species: 'triffid' },
    { type: 'dig_lake', x: 0, z: 0 },
  ],
  look: { green_speed: 12, rough_height_cm: 9, fairway_mowing: 'diamond', rough_colours: 'photo', trees_off: ['palm'] },
});
assert.ok(!r.isError, r.text);
assert.match(r.text, /^Change set \w{8}: 12 made, 5 left out/);
assert.match(r.text, /3\. add_tree: a tree stands at \(150\.5, 150\) already/);
assert.match(r.text, /4\. add_tree: \(9000, 0\) is off the course/);
assert.match(r.text, /11\. add_tree: "triffid" isn't a species/);
assert.match(r.text, /12\. dig_lake: unknown type/);
let now = real();
assert.deepEqual(now.userTrees, [{ x: 150, z: 150, size: 'large', kind: 'oak' }, { x: 200, z: 200, size: 'small' }]);
assert.equal(now.treeAreas.length, 2);
assert.equal(now.treeAreas[0].pts.length, 14);
assert.deepEqual([now.treeAreas[0].density, now.treeAreas[0].kind, now.treeAreas[0].hMin, now.treeAreas[0].hMax], ['dense', 'conifer', 18, 28]);
assert.deepEqual(now.tallGrass, [{ pts: [[0, 0]], r: 12 }]);
assert.deepEqual(now.buildingTypes, { '200,-100': wasType === 'barn' ? 'shed' : 'barn' });
assert.deepEqual([now.features.water[0].flow, now.features.water[0].banks], [true, true]);
let cd = courseData();
assert.equal(cd.DefaultStimp, 12);
assert.equal(cd.Mowing.fairway, 'diamond');
assert.deepEqual(cd.Surface, { fairway: 'game', green: 'game', rough: 'photo' });
assert.deepEqual(cd.TreesOff, ['palm']);
assert.ok(Math.abs(cd.Grass.roughScale * 7 - 9) < 0.1);
assert.equal(cd.Holes.length, 2, 'the holes are untouched');
const first = r.text.match(/^Change set (\w+)/)[1];

r = await tool('edit_course', { course: ID, note: 'second', changes: [{ type: 'remove_trees', x: 150, z: 150, radius_m: 10 }, { type: 'clear_tall_grass', x: 0, z: 0, radius_m: 5 }, { type: 'set_building', x: 200, z: -100, building: 'removed' }] });
assert.match(r.text, /3 made/);
now = real();
assert.deepEqual(now.userTrees, [{ x: 200, z: 200, size: 'small' }]);
assert.equal(now.tallGrass[1].clear, true);
assert.equal(now.buildingTypes['200,-100'], 'removed');
assert.equal(JSON.parse((await tool('get_course', { course: ID })).text).buildings.count, 0);
r = await tool('edit_course', { course: ID, note: 'nothing', changes: [{ type: 'remove_trees', x: -400, z: -400, radius_m: 10 }] });
assert.match(r.text, /^Nothing changed/);
assert.ok((await tool('edit_course', { course: ID, note: 'x' })).isError);
assert.ok((await tool('edit_course', { course: ID, note: 'x', look: { green_speed: 40 } })).isError);
assert.equal(courseData().DefaultStimp, 12, 'a refused look changes nothing');
assert.ok((await tool('edit_course', { course: ID, note: 'x', view: 'here', changes: [{ type: 'add_tree', px: 1, py: 1 }] })).isError);

// ---- taking it back
let sets = JSON.parse((await tool('list_changes', { course: ID })).text).change_sets;
assert.deepEqual(sets.map((s) => [s.note, s.made, s.skipped]), [['second', 3, 0], ['From the 2nd hole photo', 12, 5]]);
r = await tool('undo_changes', { course: ID });
assert.match(r.text, /second/);
assert.equal(real().userTrees.length, 2);
assert.ok(!real().tallGrass[1]);
r = await tool('undo_changes', { course: ID, id: first });
const back = real();
delete back.edited;
assert.deepEqual(back, JSON.parse(before), 'the course is as it was');
assert.deepEqual([courseData().DefaultStimp, courseData().Mowing, courseData().TreesOff], [10, undefined, undefined]);
assert.ok((await tool('undo_changes', { course: ID })).isError, 'nothing left to take back');
assert.ok((await tool('undo_changes', { course: ID, id: first })).isError);

// ---- what the editors are told: each change of a set, where it is
r = await tool('edit_course', { course: ID, note: 'marked', view, changes: [{ type: 'add_tree', px: 392, py: 392, size: 'large', why: 'a lone oak' }, { type: 'add_tree_area', points: [[300, -300], [340, -300], [340, -260]] }, { type: 'remove_trees', x: 200, z: 200, radius_m: 8 }], look: { green_speed: 9 } });
let ed = mcp.editors.state(ID);
assert.equal(ed.approve, false);
assert.deepEqual(ed.sets[0].changes.map((c) => [c.type, c.x, c.z, c.r, c.why]), [['add_tree', 200, 200, 6, 'a lone oak'], ['add_tree_area', 326.7, -286.7, undefined, undefined], ['remove_trees', 200, 200, 8, undefined]]);
assert.equal(ed.sets[0].changes[1].pts.length, 3);
assert.deepEqual(ed.sets[0].look, ['green speed 9']);
assert.match(ed.sets[0].changes[2].text, /^1 tree taken out/);
assert.match(JSON.parse((await tool('list_changes', { course: ID })).text).change_sets[0].changes[0], /a large tree at \(200, 200\)/);
mcp.editors.undo(ID, ed.sets[0].id);
assert.ok(mcp.editors.state(ID).sets[0].undone);
assert.throws(() => mcp.editors.undo(ID, 'nope'), /No such change set/);

// ---- asked first: the changes wait, and nothing changes until the player says
const untouched = fs.readFileSync(`${base}.real.json`, 'utf8'), untouchedCourse = fs.readFileSync(`${base}.course.json`, 'utf8');
r = await tool('edit_course', { course: ID, note: 'to approve', mode: 'suggest', changes: [{ type: 'add_tree', x: -50, z: -50, size: 'small', why: 'a sapling' }, { type: 'add_tree', x: -50, z: -50 }, { type: 'tall_grass', x: 50, z: 50, radius_m: 9 }], look: { green_speed: 13 } });
assert.match(r.text, /^3 changes wait for the player to approve/);
assert.match(r.text, /2\. add_tree: a tree stands at \(-50, -50\) already/, 'each checked against those before it');
assert.equal(fs.readFileSync(`${base}.real.json`, 'utf8'), untouched, 'nothing changed');
assert.equal(fs.readFileSync(`${base}.course.json`, 'utf8'), untouchedCourse);
ed = mcp.editors.state(ID);
assert.deepEqual(ed.pending.map((p) => [p.type, p.x, p.z, p.r]), [['look', undefined, undefined, undefined], ['add_tree', -50, -50, 3], ['tall_grass', 50, 50, 9]]);
assert.deepEqual(ed.pending[1].change, { type: 'add_tree', x: -50, z: -50, size: 'small' });
assert.equal(JSON.parse((await tool('list_changes', { course: ID })).text).waiting_for_the_player.length, 3);
let d = mcp.editors.decide(ID, [{ id: ed.pending[1].id, do: 'apply' }, { id: ed.pending[2].id, do: 'skip' }, { id: 'nope', do: 'apply' }]);
assert.deepEqual(d, { applied: 1, skipped: 1, left: [] });
assert.deepEqual(real().userTrees, [{ x: -50, z: -50, size: 'small' }]);
ed = mcp.editors.state(ID);
assert.deepEqual([ed.pending.length, ed.sets[0].note, ed.sets[0].changes[0].why], [1, 'to approve', 'a sapling']);
d = mcp.editors.decide(ID, [{ id: ed.pending[0].id, do: 'apply' }]);
assert.equal(d.applied, 1);
assert.equal(courseData().DefaultStimp, 13);
// (the player's switch: asked first whatever the assistant asks for; a change that no longer fits is said)
assert.deepEqual(mcp.editors.approve(ID, true), { approve: true });
r = await tool('edit_course', { course: ID, note: 'switched on', changes: [{ type: 'add_tree', x: 60, z: 60 }] });
assert.match(r.text, /the player has asked to approve each change first/);
assert.equal(real().userTrees.length, 1);
mcp.editors.approve(ID, false);
await tool('edit_course', { course: ID, note: 'meanwhile', changes: [{ type: 'add_tree', x: 60, z: 60 }] });
d = mcp.editors.decide(ID, mcp.editors.state(ID).pending.map((p) => ({ id: p.id, do: 'apply' })));
assert.equal(d.applied, 0);
assert.match(d.left[0], /a tree stands at \(60, 60\) already/);
assert.equal(mcp.editors.state(ID).pending.length, 0);

// ---- photos and the wish list
r = await tool('add_reference_photo', { course: ID, url: 'https://example.org/hole-2.jpg', caption: 'Hole 2 from the tee', page: 'https://example.org/tour' });
assert.match(r.text, /^Kept: photo \w{12}, 800x600, hole 2/);
const photo = r.text.match(/photo (\w+)/)[1];
assert.match((await tool('add_reference_photo', { course: ID, url: 'https://example.org/hole-2.jpg' })).text, /kept already/);
r = await tool('place_reference_photo', { course: ID, photo, x: 100, z: 100, heading: 45 });
assert.deepEqual(JSON.parse(r.text), { id: photo, hole: 2, taken_at: { x: 100, z: 100 }, facing_deg: 45 });
const photos = JSON.parse((await tool('list_reference_photos', { course: ID })).text);
assert.deepEqual([photos.photos[0].id, photos.photos[0].from, photos.search], [photo, 'https://example.org/tour', 'not running']);
r = await tool('view_reference_photo', { course: ID, photo });
assert.equal(r.content[1].type, 'image');
assert.match(r.text, /Taken at \(100, 100\), facing 45 degrees/);
assert.ok((await tool('view_reference_photo', { course: ID, photo: 'none' })).isError);
r = await tool('log_cannot_build', { course: ID, items: [{ what: 'Stone bridge', where: 'short of the 2nd green', why: 'no stone bridges', photo }, { what: 'stone bridge' }, { what: 'Windmill' }, { what: ' ' }] });
assert.match(r.text, /^2 added to the wish list \(2 were there already, or empty\)/);
r = await tool('get_wish_list', { course: ID });
assert.match(r.text, /Test Links/);
assert.match(r.text, /1\. \*\*Stone bridge\*\* \(short of the 2nd green\): no stone bridges <https:\/\/example\.org\/tour>/);
assert.match(r.text, /2\. \*\*Windmill\*\*/);

// ---- only pictures on the web
for (const bad of ['file:///C:/x.jpg', 'http://localhost:8080/x.jpg', 'http://127.0.0.1/x.jpg', 'http://192.168.1.4/x.jpg', 'http://[::1]/x.jpg', 'not an address']) {
  await assert.rejects(fetchPicture(bad), /Only http|on this computer|isn't a web address/, bad);
}

// ---- over HTTP
const post = async (headers, body, { method = 'POST', remote = '127.0.0.1' } = {}) => {
  const req = Object.assign(new EventEmitter(), { method, headers: { host: 'localhost:8080', ...headers }, socket: { remoteAddress: remote } });
  const out = {};
  const res = { writeHead: (code, h) => { out.code = code; out.headers = h; }, end: (b) => { out.body = b ? JSON.parse(b) : undefined; } };
  await serveMcp(mcp, req, res, async () => { if (body === undefined) throw new Error('bad'); return body; });
  return out;
};
r = await post({ 'user-agent': 'claude-code/2.1 (cli)' }, { jsonrpc: '2.0', id: 1, method: 'tools/list' });
assert.equal(r.code, 200);
assert.equal(r.headers['Content-Type'], 'application/json');
assert.ok(r.body.result.tools.length >= 12);
assert.equal((await post({}, { jsonrpc: '2.0', method: 'notifications/initialized' })).code, 202);
assert.equal((await post({}, {}, { method: 'GET' })).code, 405);
assert.equal((await post({}, {}, { remote: '192.168.1.20' })).code, 403, 'not from another computer');
assert.equal((await post({ origin: 'https://evil.example' }, {})).code, 403, 'not from a web page elsewhere');
assert.equal((await post({ host: 'evil.example' }, {})).code, 403, 'not under another name');
assert.equal((await post({ origin: 'http://localhost:8080' }, { jsonrpc: '2.0', id: 2, method: 'ping' })).code, 200);
assert.equal((await post({ 'mcp-protocol-version': '2026-07-28' }, {})).code, 400);
assert.equal((await post({}, undefined)).body.error.code, -32700);
await post({ 'user-agent': 'codex-cli/1.0' }, { jsonrpc: '2.0', id: 3, method: 'tools/call', params: { name: 'edit_course', arguments: { course: ID, note: 'by name', look: { green_speed: 11 } } } });
assert.equal(JSON.parse((await tool('list_changes', { course: ID })).text).change_sets[0].by, 'codex-cli');

// ---- one change kept, or taken out with the rest left
const realNow = () => { const o = real(); delete o.edited; return o; };
const beforeOne = realNow(), stimpBefore = courseData().DefaultStimp;
r = await tool('edit_course', { course: ID, note: 'one by one', changes: [
  { type: 'add_tree', x: -120, z: 40, size: 'large' }, { type: 'add_tree_area', x: 250, z: -300, radius_m: 15 },
  { type: 'tall_grass', x: -200, z: 200, radius_m: 6 }, { type: 'set_building', x: 200, z: -100, building: 'clubhouse' },
  { type: 'set_water', x: 0, z: -200, water: 'pond' }, { type: 'remove_trees', x: -50, z: -50, radius_m: 4 },
], look: { green_speed: 8 } });
assert.match(r.text, /6 made/);
let one = mcp.editors.state(ID).sets[0];
assert.ok(one.changes.every((c) => c.undo && Object.keys(c.undo).length), 'each change says what it did');
assert.deepEqual(mcp.editors.one(ID, { set: one.id, change: 0, do: 'keep' }), { ok: true });
assert.ok(mcp.editors.state(ID).sets[0].changes[0].kept);
for (let i = 1; i < one.changes.length; i++) mcp.editors.one(ID, { set: one.id, change: i, do: 'remove' });
let left = realNow();
assert.ok(left.userTrees.some((t) => t.x === -120 && t.z === 40), 'the kept tree stays');
const asSet = (l) => (l || []).map((t) => JSON.stringify(t)).sort();
assert.deepEqual(asSet(left.userTrees.filter((t) => !(t.x === -120 && t.z === 40))), asSet(beforeOne.userTrees), 'the sapling remove_trees took out is back');
const parts = (o) => [o.treeAreas || [], o.tallGrass || [], o.buildingTypes || {}, o.removedTrees || [], o.features.water];
assert.deepEqual(parts(left), parts(beforeOne), 'the rest as it was (an empty list where there was none)');
assert.throws(() => mcp.editors.one(ID, { set: one.id, change: 1, do: 'remove' }), /taken out already/);
assert.equal(courseData().DefaultStimp, 8);
mcp.editors.one(ID, { set: one.id, change: 'look', do: 'remove' });
assert.equal(courseData().DefaultStimp, stimpBefore, 'the look taken back alone');
assert.match(JSON.parse((await tool('list_changes', { course: ID })).text).change_sets[0].changes[1], /the player took this out/);
r = await tool('edit_course', { course: ID, note: 'all kept', changes: [{ type: 'add_tree', x: -170, z: 80 }, { type: 'add_tree', x: -190, z: 100 }] });
mcp.editors.one(ID, { set: mcp.editors.state(ID).sets[0].id, change: 'all', do: 'keep' });
assert.ok(mcp.editors.state(ID).sets[0].changes.every((c) => c.kept), 'Keep all');
// (a change made before changes said what they did: found by where it is)
r = await tool('edit_course', { course: ID, note: 'old kind', changes: [{ type: 'add_tree', x: -150, z: 60, size: 'small' }, { type: 'tall_grass', x: -220, z: 220, radius_m: 5 }] });
const store = path.join(`${base}.sat`, 'mcp', 'changes.json'), st = JSON.parse(fs.readFileSync(store, 'utf8'));
for (const c of st.sets[0].changes) delete c.undo;
fs.writeFileSync(store, JSON.stringify(st));
const treesThen = real().userTrees.length, grassThen = real().tallGrass.length;
mcp.editors.one(ID, { set: st.sets[0].id, change: 0, do: 'remove' });
mcp.editors.one(ID, { set: st.sets[0].id, change: 1, do: 'remove' });
assert.deepEqual([real().userTrees.length, real().tallGrass.length], [treesThen - 1, grassThen - 1]);
assert.ok(!real().userTrees.some((t) => t.x === -150 && t.z === 60));

// ---- rocks: a boulder, a pile, a wall line; none inside a building; each taken out by itself
r = await tool('edit_course', { course: ID, note: 'rocks', changes: [
  { type: 'add_rocks', rocks: 'single', x: -260, z: 120, rock_size_m: 2 },
  { type: 'add_rocks', rocks: 'pile', x: 40, z: -165, radius_m: 4, count: 12, rock_look: 'river' },
  { type: 'add_rocks', rocks: 'line', points: [[-100, 300], [-80, 300], [-80, 310]], rows: 2, rock_size_m: 0.6 },
  { type: 'add_rocks', rocks: 'line', points: [[190, -100], [210, -100]], rock_size_m: 0.5 },
  { type: 'add_rocks', rocks: 'pile', x: 900, z: 0 },
  { type: 'add_rocks', rocks: 'wall', x: 0, z: 0 },
] });
assert.match(r.text, /4 made, 2 left out/);
assert.match(r.text, /a 2 m boulder at \(-260, 120\)/);
assert.match(r.text, /a pile of 12 stones 8 m across \(river\)/);
assert.match(r.text, /line of \d+ stones 30 m long/);
assert.match(r.text, /left out \(in a building/, 'the stones inside the building are left out');
let rk = real().rocks;
assert.equal(rk.length, 4);
assert.deepEqual(rk[0], { pts: [[-260, 120, 2]] });
assert.equal(rk[1].pts.length, 12);
assert.equal(rk[1].look, 'river');
assert.ok(rk[1].pts.every(([x, z, sz]) => Math.hypot(x - 40, z + 165) <= 4 && sz >= 0.3 && sz <= 4));
assert.ok(rk[2].pts.length > 60, 'two rows along 30 m');
assert.ok(rk[3].pts.every(([x]) => x < 192 || x > 208), 'none inside the building');
const rset = mcp.editors.state(ID).sets[0];
assert.deepEqual(rset.changes.map((c) => c.type), ['add_rocks', 'add_rocks', 'add_rocks', 'add_rocks']);
assert.equal(rset.changes[2].r > 10, true, 'a line is marked round its middle');
mcp.editors.one(ID, { set: rset.id, change: 1, do: 'remove' });
assert.equal(real().rocks.length, 3);
assert.ok(!real().rocks.some((g) => g.look === 'river'));
assert.deepEqual(JSON.parse((await tool('get_course', { course: ID })).text).rocks_added.map((g) => g.stones)[0], 1);
// (suggested first: the line waits, then is laid as asked)
await tool('edit_course', { course: ID, note: 'rocks later', mode: 'suggest', changes: [{ type: 'add_rocks', rocks: 'line', points: [[-300, -100], [-290, -100]] }] });
const wait = mcp.editors.state(ID).pending.at(-1);
assert.deepEqual(wait.change.points, [[-300, -100], [-290, -100]]);
mcp.editors.decide(ID, [{ id: wait.id, do: 'apply' }]);
assert.equal(real().rocks.length, 4);

// ---- the wish list, for the editors to show and copy
await tool('log_cannot_build', { course: ID, items: [{ what: 'Stacked stone retaining wall', where: 'behind the 7th green', why: 'rocks are separate stones' }] });
let wl = mcp.editors.state(ID).wishlist;
assert.ok(wl.count >= 1);
assert.match(wl.parts[0], /Stacked stone retaining wall/);
assert.match(wl.parts[0], /^\*\*Big Splash Golf photo wish list: Test Links/);
assert.deepEqual(mcp.editors.clearWishlist(ID), { ok: true });
assert.equal(mcp.editors.state(ID).wishlist.count, 0);

// ---- change sets put away from the list: the course untouched
const courseBefore = fs.readFileSync(`${base}.real.json`, 'utf8');
let sts = mcp.editors.state(ID).sets;
assert.deepEqual(mcp.editors.archive(ID, { id: sts[0].id }), { ok: true, archived: 1 });
assert.ok(mcp.editors.state(ID).sets[0].archived);
mcp.editors.archive(ID, { id: sts[0].id, on: false });
assert.ok(!mcp.editors.state(ID).sets[0].archived, 'back in the list');
const nUndone = sts.filter((q) => q.undone).length;
assert.deepEqual(mcp.editors.archive(ID, { id: 'undone', on: true }), { ok: true, archived: nUndone });
assert.ok(mcp.editors.state(ID).sets.every((q) => !!q.archived === !!q.undone));
assert.throws(() => mcp.editors.archive(ID, { id: 'nope' }), /No such change set/);
assert.equal(fs.readFileSync(`${base}.real.json`, 'utf8'), courseBefore, 'the course is untouched');

// ---- over stdio
const child = spawn(process.execPath, [path.join(ROOT, 'mcp-stdio.js')], { env: { ...process.env, OTG_COURSES_DIR: dir }, stdio: ['pipe', 'pipe', 'inherit'] });
let outText = '';
child.stdout.on('data', (d) => { outText += d; });
child.stdin.write(`${JSON.stringify({ jsonrpc: '2.0', id: 1, method: 'initialize', params: { protocolVersion: '2025-03-26', clientInfo: { name: 'desktop' } } })}\n`);
child.stdin.write(`${JSON.stringify({ jsonrpc: '2.0', method: 'notifications/initialized' })}\n`);
child.stdin.write('this is not json\n');
child.stdin.write(`${JSON.stringify({ jsonrpc: '2.0', id: 2, method: 'tools/call', params: { name: 'list_courses', arguments: {} } })}\n`);
child.stdin.end();
const code = await new Promise((res) => child.on('close', res));
assert.equal(code, 0);
const lines = outText.trim().split('\n').map((l) => JSON.parse(l));
assert.equal(lines.length, 3, 'a reply a line, and nothing else on stdout');
assert.equal(lines[0].result.protocolVersion, '2025-03-26');
assert.equal(lines.find((l) => l.id === null).error.code, -32700);
assert.match(lines.find((l) => l.id === 2).result.content[0].text, /Test Links/);

fs.rmSync(dir, { recursive: true, force: true });
console.log('coursemcp-test: ok');
