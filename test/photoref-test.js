// Photos of the real course (lib/photoref.js): a picture's size and GPS data read, pictures kept
// and placed, pixels on the aerial turned to course space and back, Claude's answer turned into
// the editor's suggestions (Claude stood in for here), and the wish list written out.
//   node test/photoref-test.js

import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import jpeg from 'jpeg-js';

const { imageInfo, exifGps, forSending, fromLL, holeList, holeFromText, aerialArea, toPx, fromPx, readRefs, refsState, refFile, addPhoto, updatePhoto, removePhoto,
  markSuggestions, factsFor, readAnswer, builtThings, lookAtPhotos, refsJob, wishlistText, clearWishlist, pageImages, tourLinks } = await import('../lib/photoref.js');

const near = (a, b, tol, what) => assert.ok(Math.abs(a - b) <= tol, `${what}: ${a} is not within ${tol} of ${b}`);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-refs-'));

// ---- a JPEG, plain and with GPS data
const picture = (w, h, shade = 120) => {
  const data = Buffer.alloc(w * h * 4, 255);
  for (let i = 0; i < w * h; i++) { data[i * 4] = shade; data[i * 4 + 1] = (i % w) & 255; data[i * 4 + 2] = 60; }
  return jpeg.encode({ width: w, height: h, data }, 80).data;
};
// (an Exif block with a GPS directory: latitude, longitude and the way the camera faced)
function withGps(jpg, lat, lon, heading, le = true) {
  const u16 = (v) => { const b = Buffer.alloc(2); le ? b.writeUInt16LE(v) : b.writeUInt16BE(v); return b; };
  const u32 = (v) => { const b = Buffer.alloc(4); le ? b.writeUInt32LE(v) : b.writeUInt32BE(v); return b; };
  const dms = (v) => { const a = Math.abs(v), d = Math.floor(a), m = Math.floor((a - d) * 60), s = Math.round(((a - d) * 60 - m) * 60 * 1000); return Buffer.concat([u32(d), u32(1), u32(m), u32(1), u32(s), u32(1000)]); };
  const entry = (tag, type, count, value) => Buffer.concat([u16(tag), u16(type), u32(count), value]);
  const ascii = (c) => Buffer.from([c.charCodeAt(0), 0, 0, 0]);
  // header (8) + IFD0: 1 entry (2 + 12 + 4 = 18) -> GPS directory at 26: 6 entries (2 + 72 + 4 = 78) -> data at 104
  const gpsAt = 26, dataAt = gpsAt + 78;
  const ifd0 = Buffer.concat([u16(1), entry(0x8825, 4, 1, u32(gpsAt)), u32(0)]);
  const gps = Buffer.concat([u16(6),
    entry(1, 2, 2, ascii(lat < 0 ? 'S' : 'N')), entry(2, 5, 3, u32(dataAt)),
    entry(3, 2, 2, ascii(lon < 0 ? 'W' : 'E')), entry(4, 5, 3, u32(dataAt + 24)),
    entry(16, 2, 2, ascii('T')), entry(17, 5, 1, u32(dataAt + 48)), u32(0)]);
  const tiff = Buffer.concat([Buffer.from(le ? 'II' : 'MM'), u16(42), u32(8), ifd0, gps, dms(lat), dms(lon), u32(Math.round(heading * 100)), u32(100)]);
  const body = Buffer.concat([Buffer.from('Exif\0\0', 'latin1'), tiff]);
  const len = Buffer.alloc(2); len.writeUInt16BE(body.length + 2);
  return Buffer.concat([jpg.subarray(0, 2), Buffer.from([0xff, 0xe1]), len, body, jpg.subarray(2)]);
}

const plain = picture(640, 480);
assert.deepEqual(imageInfo(plain), { type: 'image/jpeg', w: 640, h: 480 });
assert.equal(imageInfo(Buffer.from('not a picture at all, just words')), null);
assert.equal(exifGps(plain), null, 'a picture with no GPS data');
for (const le of [true, false]) {
  const g = exifGps(withGps(plain, 39.4675, -83.9152, 212.5, le));
  near(g.lat, 39.4675, 1e-5, 'latitude'); near(g.lon, -83.9152, 1e-5, 'longitude'); near(g.heading, 212.5, 0.01, 'heading');
  assert.deepEqual(imageInfo(withGps(plain, 39.4675, -83.9152, 212.5, le)), { type: 'image/jpeg', w: 640, h: 480 }, 'size read past the Exif block');
}
near(exifGps(withGps(plain, -33.9, 151.2, 0)).lat, -33.9, 1e-5, 'south of the equator');

// ---- a big picture is sent smaller, a small one as it is
assert.equal(forSending(plain).data, plain);
const big = forSending(picture(3200, 1800));
assert.deepEqual([big.w, big.h, big.type], [1568, 882, 'image/jpeg']);
assert.deepEqual(imageInfo(big.data), { type: 'image/jpeg', w: 1568, h: 882 });

// ---- the course: a frame at 39.467, -83.915, a grid 1200 m x 1500 m
const mLat = 111132.92, mLon = mLat * Math.cos((39.467 * Math.PI) / 180);
const geo = { lat: [39.467, 0, 1 / mLat], lon: [-83.915, 1 / mLon, 0] };
const grid = { minX: -600, minZ: -750, cell: 2, nx: 601, nz: 751 };
{ const p = fromLL(geo, 39.467 + 100 / mLat, -83.915 - 50 / mLon); near(p.x, -50, 1e-6, 'x from longitude'); near(p.z, 100, 1e-6, 'z from latitude'); }
const P = (x, z) => ({ x, y: 0, z });
const courseData = { Holes: [
  { HoleNumber: 1, Par: 4, Tees: [{ TeeType: 'Black', Position: null }, { TeeType: 'Blue', Position: P(0, -300) }, { TeeType: 'AimPoint1', Position: P(10, -150) }, { TeeType: 'GreenCenterPoint', Position: P(20, 40) }], Pins: [] },
  { HoleNumber: 7, Par: 3, Tees: [{ TeeType: 'White', Position: P(300, 200) }], Pins: [{ Day: 'Thursday', Position: P(300, 340) }, { Day: 'Friday', Position: P(310, 350) }] },
  { HoleNumber: 9, Par: 5, Tees: [{ TeeType: 'AimPoint1', Position: P(0, 0) }], Pins: [] },
] };
const holes = holeList(courseData);
assert.deepEqual(holes.map((h) => h.number), [1, 7], 'a hole with no tee is left out');
assert.deepEqual(holes[0].tee, { x: 0, z: -300 }); assert.deepEqual(holes[0].green, { x: 20, z: 40 });
assert.deepEqual(holes[1].green, { x: 305, z: 345 }, 'the green from the pins when no centre is given');
const ctx = { geo, grid, holes };

for (const [text, n] of [['Hole 7 from the tee', 7], ['the 12th green', 12], ['No. 3', 3], ['hole-07.jpg', 7], ['hole_14_tee.png', 14], ['#18 at dusk', 18], ['Clubhouse 2019', null], ['hole 44', null], ['a view of 9 trees', null]]) {
  assert.equal(holeFromText(text), n, `hole named by "${text}"`);
}

// ---- the aerial for a picture, and pixels on it
const byPos = aerialArea({ pos: { x: 100, z: -50 } }, holes, grid);
assert.deepEqual([byPos.minX, byPos.maxX, byPos.minZ, byPos.maxZ, byPos.w, byPos.h], [-120, 320, -270, 170, 1064, 1064]);
assert.deepEqual(toPx(byPos, 100, -50), [532, 532], 'where it was taken is the middle');
assert.deepEqual(toPx(byPos, -120, 170), [0, 0], 'north-west is the top left');
{ const p = fromPx(byPos, 798, 266); near(p.x, 210, 1e-9, 'x from a pixel'); near(p.z, 60, 1e-9, 'z from a pixel (north up)'); }
const byHole = aerialArea({ pos: null, hole: 1 }, holes, grid);
assert.ok(byHole.minZ <= -300 - 80 && byHole.maxZ >= 40 + 80 && byHole.w === 1064, 'a hole: tee and green both in view');
const whole = aerialArea({ pos: null, hole: null }, holes, grid);
assert.deepEqual([whole.minX, whole.maxX, whole.minZ, whole.maxZ, whole.w, whole.h], [-600, 600, -750, 750, 851, 1064]);

// ---- pictures kept
assert.equal(addPhoto(dir, Buffer.from('words'), {}, ctx).error, 'Pick a JPEG or PNG picture');
const a = addPhoto(dir, withGps(picture(800, 600, 90), 39.467 + 120 / mLat, -83.915 + 250 / mLon, 45), { source: 'upload', caption: 'Hole 7, looking at the green' }, ctx).photo;
near(a.pos.x, 250, 0.2, 'placed by its GPS data (x)'); near(a.pos.z, 120, 0.2, 'placed by its GPS data (z)');
assert.deepEqual([a.posFrom, a.heading, a.hole, a.w, a.h], ['gps', 45, 7, 800, 600]);
assert.ok(fs.existsSync(refFile(dir, a.file)));
assert.equal(refFile(dir, '../refs.json'), null, 'only pictures are served');
assert.ok(addPhoto(dir, withGps(picture(800, 600, 90), 39.467 + 120 / mLat, -83.915 + 250 / mLon, 45), {}, ctx).already, 'the same picture twice is one');
const far = addPhoto(dir, withGps(picture(800, 600, 30), 51.5, -0.12, 0), { source: 'upload' }, ctx).photo;
assert.deepEqual([far.pos, far.elsewhere], [null, true], 'taken somewhere else: kept, not placed');
const b = addPhoto(dir, picture(700, 500, 200), { source: 'website', credit: 'Photo: example.test', page: 'https://example.test/course/hole-1' }, ctx).photo;
assert.deepEqual([b.pos, b.hole], [null, null]);
assert.equal(readRefs(dir).photos.length, 3);
// placed on the editor's map
assert.deepEqual(updatePhoto(dir, b.id, { pos: { x: 12.34, z: -280.06 }, heading: 370, hole: 1 }, ctx).photo.pos, { x: 12.3, z: -280.1 });
{ const p = readRefs(dir).photos.find((x) => x.id === b.id); assert.deepEqual([p.posFrom, p.heading, p.hole], ['you', 10, 1]); }
assert.equal(updatePhoto(dir, b.id, { pos: { x: 99999, z: 0 }, hole: 44 }, ctx).photo.pos.x, 12.3, 'a place off the course is ignored');
assert.equal(updatePhoto(dir, 'nope', {}, ctx).error, 'No such photo');

// ---- the facts sent with a picture
const facts = factsFor(a, aerialArea(a, holes, grid), holes, { name: 'Test Links', location: 'Ohio' });
assert.match(facts, /Course: Test Links \(Ohio\)/);
assert.match(facts, /1064 x 1064 pixels, north up, 0\.41 metres per pixel/);
assert.match(facts, /taken at pixel \(532, 532\)[^\n]*GPS data[^\n]*facing 45 degrees/);
assert.match(facts, /hole 7 \(par 3\): tee \(653, 339\), green \(665, -12\)/);
assert.doesNotMatch(facts, /hole 1 \(/, 'holes out of view are left out');
assert.match(factsFor({ ...b, pos: null, hole: null }, whole, holes, { name: 'Test Links' }), /Where it was taken is not known/);

// ---- Claude's answer read
const area = aerialArea(a, holes, grid);   // 440 m across 1064 px, centred on (250, 120)
const F = (o) => ({ type: 'tree', x: 280, y: 280, radius_m: 0, species: '', size: '', density: '', height_min_m: 0, height_max_m: 0, building: '', note: '', sure: 'high', ...o, x: (o.x ?? 280) * 1.9, y: (o.y ?? 280) * 1.9 });   // (x, y: of 560)
const answer = {
  summary: 'The seventh green from the tee, a pond short right.', hole: 7, camera: { x: 281, y: 279, facing_deg: 44, sure: 'high' },
  findings: [
    F({ type: 'tree', x: 420, y: 140, species: 'oak', size: 'large', note: 'a big oak right of the green' }),
    F({ type: 'tree_area', x: 100, y: 100, radius_m: 300, species: 'conifer', density: 'dense', height_min_m: 30, height_max_m: 18, sure: 'medium' }),
    F({ type: 'tall_grass', x: 300, y: 300, radius_m: 12 }),
    F({ type: 'remove_trees', x: 310, y: 310, radius_m: 500, sure: 'low' }),
    F({ type: 'building_type', x: 200, y: 400, building: 'barn' }),
    F({ type: 'building_type', x: 200, y: 400, building: 'castle' }),      // not a type the game has
    F({ type: 'tree', x: 5000, y: 5000 }),                                 // off the course
    F({ type: 'fountain', x: 10, y: 10 }),                                 // not a kind there is
    F({ type: 'tree', x: 300, y: 320, species: 'baobab', size: 'huge' }),  // unknown species and size
  ],
  course_notes: ['  The rough is   fescue, knee high. ', ''],
  cannot_build: [{ what: 'Stone bridge', where: 'over the creek short of the green', why: 'no bridges of stone' }, { what: '', where: 'x', why: 'y' }],
};
const got = readAnswer(answer, a, area, grid);
assert.deepEqual(got.suggestions.map((s) => s.type), ['tree', 'tree_area', 'tall_grass', 'remove_trees', 'building_type', 'tree']);
{ const [oak, wood, grass, cut, barn, odd] = got.suggestions;
  near(oak.x, 360, 0.11, 'the oak (x)'); near(oak.z, 230, 0.11, 'the oak (z)');
  assert.deepEqual([oak.size, oak.species, oak.sure, oak.state, oak.photo], ['large', 'oak', 'high', 'new', a.id]);
  assert.deepEqual([wood.r, wood.density, wood.species, wood.hMin, wood.hMax, wood.sure], [80, 'dense', 'conifer', 18, 30, 'medium'], 'a radius and heights kept within bounds, the right way round');
  assert.deepEqual([grass.r, cut.r, cut.sure, barn.building], [12, 60, 'low', 'barn']);
  assert.deepEqual([odd.size, odd.species], ['medium', undefined], "a species the game hasn't is left to the game"); }
assert.deepEqual(got.notes, [{ photo: a.id, text: 'The rough is fescue, knee high.' }]);
assert.deepEqual(got.wishlist.map((w) => [w.what, w.where, w.photo]), [['Stone bridge', 'over the creek short of the green', a.id]]);
assert.deepEqual([got.hole, got.camera.heading], [7, 44]);
assert.equal(readAnswer({ ...answer, camera: { x: 281, y: 279, facing_deg: 44, sure: 'low' } }, a, area, grid).camera, null, 'an unsure camera position is not kept');
assert.deepEqual(readAnswer(null, a, area, grid).suggestions, [], 'no answer: nothing');

// ---- the aerial asked for in the shape its degrees have (else the server shows more ground than asked)
{ const { photoRequestSize, resizeRGB } = await import('../lib/imagery.js');
  const b = { minLat: 36.56, maxLat: 36.564, minLon: -121.945, maxLon: -121.94 };
  const q = photoRequestSize(b, 1064, 1064);
  assert.ok(q.w >= 1064 && q.h >= 1064); near(q.w / q.h, 1.25, 0.002, "the picture's shape is the area's");
  near(photoRequestSize(b, 4096, 4096).w, 4096, 0, 'no more than the server gives');
  const px = resizeRGB({ w: 4, h: 2, rgb: Uint8Array.from([0, 0, 0, 100, 0, 0, 200, 0, 0, 40, 0, 0, 0, 0, 0, 100, 0, 0, 200, 0, 0, 40, 0, 0]) }, 2, 4);
  assert.deepEqual([px.w, px.h, px.rgb.length, px.rgb[0], px.rgb[3], px.rgb[18], px.rgb[21]], [2, 4, 24, 50, 120, 50, 120]);
}

// ---- what's built there already: told to Claude, and its answer checked against it
{ const sat = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-built-'));
  const box = (x, z, w, h) => [[x - w / 2, z - h / 2], [x + w / 2, z - h / 2], [x + w / 2, z + h / 2], [x - w / 2, z + h / 2]];
  fs.writeFileSync(path.join(sat, 'buildings.json'), JSON.stringify([{ h: 6, pts: box(250, 160, 30, 20), kind: 'house' }, { h: 6, pts: box(100, 100, 12, 12), kind: 'house' }]));
  fs.writeFileSync(path.join(sat, 'phototrees.json'), JSON.stringify({ trees: [[200, 50, 12, 4], [205, 50, 12, 4], [300, 0, 12, 4]] }));
  const built = builtThings(sat, { buildingTypes: { '100,100': 'removed' }, removedTrees: [[300, 0]], treeAreas: [{ pts: box(250, 160, 60, 60), density: 'dense', hMin: 8, hMax: 9 }] }, holes);
  assert.deepEqual(built.buildings.map((q) => q.type), ['house'], 'a building taken out in the editor is not built');
  assert.ok(!built.trees.some((t) => t.x === 300), 'nor a tree taken out');
  assert.ok(built.trees.length > 10 && !built.trees.some((t) => Math.abs(t.x - 250) < 15 && Math.abs(t.z - 160) < 10), "an area's trees stand round the building, not in it");
  built.trees = built.trees.filter((t) => t.z < 100);
  assert.match(factsFor(a, area, holes, { name: 'Test Links' }, built), /house: x 496 to 568, y 411 to 459/);
  const f2 = (type, x, z, o = {}) => { const [px, py] = toPx(area, x, z); return { ...F({ type, ...o }), x: px, y: py }; };
  const r = readAnswer({ ...answer, findings: [
    f2('tree', 250, 160), f2('tree', 200, 50), f2('tree', 250, 190),
    f2('tree_area', 250, 160, { radius_m: 20 }), f2('tree_area', 202, 50, { radius_m: 5 }), f2('tree_area', 250, 200, { radius_m: 20 }),
    f2('remove_trees', 400, -50, { radius_m: 10 }), f2('remove_trees', 200, 50, { radius_m: 10 }),
    f2('building_type', 240, 155, { building: 'house' }), f2('building_type', 240, 155, { building: 'clubhouse' }), f2('building_type', 100, 100, { building: 'barn' }),
  ] }, a, area, grid, built);
  assert.deepEqual(r.suggestions.map((s) => `${s.type} ${Math.round(s.x)},${Math.round(s.z)}`), ['tree 250,190', 'tree_area 250,200', 'remove_trees 200,50', 'building_type 250,160'], 'only what would change something');
  assert.equal(r.dropped, 7);
  fs.rmSync(sat, { recursive: true, force: true });
}

// ---- Claude looks at the pictures (stood in for), two at a time, each saved as it's done
const asked = [];
const ask = async ({ picture: pic, aerial, map, facts: f }) => {
  asked.push(f);
  assert.ok(pic.data.length > 100 && aerial.equals(Buffer.from('aerial')) && map.equals(Buffer.from('map')));
  if (/Where it was taken is not known/.test(f)) throw new Error('The model gave no usable answer');
  return /said to show hole 7/.test(f) ? answer : { ...answer, summary: 'The first tee.', hole: 1, findings: [F({ type: 'tree', x: 200, y: 200 })], cannot_build: [{ what: 'Hole sign', where: 'by the tee', why: 'no signs' }] };
};
const fakeAerial = async () => ({ aerial: Buffer.from('aerial'), map: Buffer.from('map') });
assert.deepEqual(lookAtPhotos(dir, { name: 'Test Links', location: 'Ohio' }, ctx, { ask, aerial: fakeAerial }), { started: true, total: 3 });
assert.equal(lookAtPhotos(dir, { name: 'Test Links' }, ctx, { ask, aerial: fakeAerial }).error, 'Already busy with this course');
assert.equal(refsState(dir).job.state, 'run');
const ran = await refsJob(dir);
assert.equal(ran.looked, 2); assert.deepEqual(ran.failed.map((x) => x.photo), [far.id]);
assert.equal(asked.length, 3);
let refs = refsState(dir);
assert.equal(refs.job.state, 'done'); assert.match(refs.job.message, /Looked at 2; 1 couldn't be/);
assert.equal(refs.suggestions.filter((s) => s.photo === a.id).length, 6);
assert.equal(refs.suggestions.filter((s) => s.photo === b.id).length, 1);
assert.deepEqual(refs.wishlist.map((w) => w.what).sort(), ['Hole sign', 'Stone bridge']);
assert.ok(refs.photos.find((p) => p.id === a.id).looked && !refs.photos.find((p) => p.id === far.id).looked);
assert.equal(refs.photos.find((p) => p.id === a.id).posFrom, 'gps', "a place the picture gave isn't replaced by Claude's");
// looked at again: its untouched suggestions are replaced, the ones acted on kept, the wish list not doubled
const keep = refs.suggestions.find((s) => s.photo === a.id);
markSuggestions(dir, [{ id: keep.id, state: 'applied' }, { id: 'nope', state: 'applied' }, { id: keep.id, state: 'bogus' }]);
lookAtPhotos(dir, { name: 'Test Links' }, ctx, { ids: [a.id], ask, aerial: fakeAerial });
await refsJob(dir);
refs = refsState(dir);
assert.equal(refs.suggestions.filter((s) => s.photo === a.id).length, 7, 'six new and the one applied');
assert.equal(refs.suggestions.find((s) => s.id === keep.id).state, 'applied');
assert.equal(refs.wishlist.length, 2);
// no credentials: the run stops at the first picture and says why
const noKey = async () => { throw new Error("Claude isn't set up: no key (run `ant auth login`, or set ANTHROPIC_API_KEY)"); };
lookAtPhotos(dir, { name: 'Test Links' }, ctx, { ids: [a.id, b.id, far.id], ask: noKey, aerial: fakeAerial });
await refsJob(dir);
assert.equal(refsState(dir).job.state, 'failed'); assert.match(refsState(dir).job.message, /ant auth login/);
assert.equal(lookAtPhotos(dir, { name: 'Test Links' }, ctx, { ids: ['nope'], ask }).error, 'No such photo');

// ---- the wish list as text
const wl = wishlistText(dir, { name: 'Test Links', location: 'Ohio' }, '0.44.1');
assert.equal(wl.count, 2); assert.equal(wl.parts.length, 1);
assert.match(wl.parts[0], /^\*\*Big Splash Golf photo wish list: Test Links\*\* \(Ohio\)\nGame 0\.44\.1 · 2 photos looked at · \d{4}-\d\d-\d\d\n/);
assert.match(wl.parts[0], /\d\. \*\*Stone bridge\*\* \(over the creek short of the green\): no bridges of stone/);
assert.match(wl.parts[0], /\*\*Hole sign\*\* \(by the tee\): no signs <https:\/\/example\.test\/course\/hole-1>/);
// (a long list is cut into messages Discord will take)
{ const r = readRefs(dir); for (let i = 0; i < 40; i++) r.wishlist.push({ what: `Thing ${i}`, where: 'somewhere on the back nine', why: 'x'.repeat(120), photo: a.id, source: '' });
  fs.writeFileSync(path.join(dir, 'refs', 'refs.json'), JSON.stringify(r)); }
const long = wishlistText(dir, { name: 'Test Links' });
assert.ok(long.parts.length > 1 && long.parts.every((p) => p.length <= 1900), 'each part fits a Discord message');
assert.equal(long.parts.join('\n').match(/^\d+\. /gm).length, 42);
clearWishlist(dir);
assert.deepEqual(wishlistText(dir, { name: 'Test Links' }), { count: 0, parts: [] });

// ---- a picture taken out, with what came from it
removePhoto(dir, a.id);
refs = readRefs(dir);
assert.ok(!refs.photos.some((p) => p.id === a.id) && !refs.suggestions.some((s) => s.photo === a.id) && !fs.existsSync(path.join(dir, 'refs', a.file)));

// ---- pictures and pages on a course's website
const page = { url: 'https://www.example.test/course/', html: `
  <img class="site-logo" src="/img/logo.png"><img src="/img/facebook.png">
  <img src="/img/hole-07.jpg" alt="Hole 7 &amp; its pond" width="1200">
  <img src="/img/thumb.jpg" width="120"><img src="data:image/png;base64,xx">
  <img data-src="/img/lazy.jpg" srcset="/img/s.jpg 400w, /img/l.jpg 1600w">
  <img src="/img/anim.gif"><img src="/img/hole-07.jpg">
  <a href="/course/tour">Course tour</a><a href="/tee-times">Book golf</a><a href="https://elsewhere.test/golf">Golf news</a>
  <a href="/gallery#top">Photo gallery</a><a href="/scorecard.pdf">Course scorecard</a><a href="mailto:pro@example.test">Golf shop</a>` };
assert.deepEqual(pageImages(page), [{ url: 'https://www.example.test/img/hole-07.jpg', caption: 'Hole 7 & its pond' }, { url: 'https://www.example.test/img/l.jpg', caption: '' }]);
assert.deepEqual(tourLinks(page), ['https://www.example.test/course/tour', 'https://www.example.test/gallery']);

fs.rmSync(dir, { recursive: true, force: true });
console.log('photoref-test: ok');
