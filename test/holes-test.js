// Hole numbers from the map (lib/builder.js): a hole's own number kept, whatever order the map lists
// them in, and two rounds mapped with the same numbers told apart.
//   node test/holes-test.js

import assert from 'node:assert/strict';
import { holeRef, numberHoles, splitRounds, withinPoly } from '../lib/builder.js';
import { assignTees, findMissing } from '../lib/phototrace.js';

// ---- a hole's number: its ref, else its name
assert.equal(holeRef({ ref: '7' }), 7);
assert.equal(holeRef({ ref: '07' }), 7);
assert.equal(holeRef({ ref: '7A' }), 7);
assert.equal(holeRef({ ref: 'Hole 12' }), 12);
assert.equal(holeRef({ name: 'Hole 5' }), 5);
assert.equal(holeRef({ name: '14th' }), 14);
assert.equal(holeRef({ name: '#3 Azalea' }), 3);
assert.equal(holeRef({ name: 'Azalea' }), 0);
assert.equal(holeRef({ ref: '', name: '' }), 0);
assert.equal(holeRef({ ref: '0' }), 0);

// a hole from (x, z) running 300 m north
const hole = (ref, x, z, more = {}) => ({ ref, pts: [[x, z], [x, z + 300]], ...more });
const nums = (lines) => numberHoles(lines).map(({ h, number }) => `${h.id ?? h.ref}:${number}`).join(' ');

// ---- in or near a course's boundary, where that cuts inward too (a U, its notch from the top)
{
  const U = [[0, 0], [300, 0], [300, 300], [200, 300], [200, 40], [100, 40], [100, 300], [0, 300]];
  assert.ok(withinPoly(U, 90, 200, 30), 'inside, beside the notch');
  assert.ok(withinPoly(U, 150, 30, 30), 'inside, under the notch');
  assert.ok(withinPoly(U, 150, 60, 30), 'in the notch, 20 m from the edge');
  assert.ok(!withinPoly(U, 150, 200, 30), 'in the notch, 50 m from every edge');
  assert.ok(withinPoly(U, -29, 100, 30) && !withinPoly(U, -31, 100, 30), 'outside');
}

// ---- every hole keeps its own number, in playing order, however the map lists them
assert.equal(nums([hole('3', 0, 0), hole('1', 50, 0), hole('2', 100, 0)]), '1:1 2:2 3:3');
// a number missing on the map stays missing (hole 4 is hole 4, not 3)
assert.equal(nums([hole('4', 0, 0), hole('1', 50, 0), hole('2', 100, 0)]), '1:1 2:2 4:4');
// numbers in the name, and a hole with none: last
assert.equal(nums([{ id: 'x', pts: [[0, 0], [0, 9]] }, hole('', 0, 0, { id: 'b', name: 'Hole 2' }), hole('1', 0, 0, { id: 'a' })]), 'a:1 b:2 x:3');
// 10 sorts after 9 (numbers, not text)
assert.equal(nums(['10', '9', '2', '1'].map((r, i) => hole(r, i * 50, 0))), '1:1 2:2 9:9 10:10');

// ---- two nines, each mapped 1 to 9: the second nine is 10 to 18, each hole with its own nine
// (nine A runs up the west side, nine B up the east; each hole starts where the one before finished)
const nine = (id, x) => Array.from({ length: 9 }, (_, i) => hole(String(i + 1), x, i * 320, { id: `${id}${i + 1}` }));
const A = nine('a', 0), B = nine('b', 2000);
const mixed = [];
for (let i = 8; i >= 0; i--) mixed.push(B[i], A[i]); // (listed backwards and interleaved)
const two = numberHoles(mixed);
assert.equal(two.length, 18);
assert.deepEqual(two.map((x) => x.number), Array.from({ length: 18 }, (_, i) => i + 1));
const first = two.slice(0, 9).map((x) => x.h.id), second = two.slice(9).map((x) => x.h.id);
assert.ok(first.every((id) => id[0] === first[0][0]) && second.every((id) => id[0] === second[0][0]) && first[0][0] !== second[0][0], `${first} / ${second}`);
assert.deepEqual(first.map((id) => +id.slice(1)), [1, 2, 3, 4, 5, 6, 7, 8, 9]);
assert.deepEqual(second.map((id) => +id.slice(1)), [1, 2, 3, 4, 5, 6, 7, 8, 9]);
// eighteen holes and a spare nine: the eighteen keep their numbers, the nine is 19 to 27
const big = [...Array.from({ length: 18 }, (_, i) => hole(String(i + 1), 0, i * 320, { id: `m${i + 1}` })), ...nine('s', 3000)];
const three = numberHoles(big);
assert.deepEqual(three.filter((x) => x.h.id[0] === 'm').map((x) => x.number), Array.from({ length: 18 }, (_, i) => i + 1));
assert.deepEqual(three.filter((x) => x.h.id[0] === 's').map((x) => x.number), Array.from({ length: 9 }, (_, i) => i + 19));
// no two holes ever share a number
for (const set of [two, three]) assert.equal(new Set(set.map((x) => x.number)).size, set.length);

// ---- two rounds with the same numbers are a set each, to build one on its own with its own numbers
const fresh = (list) => list.map((h) => ({ ...h, group: h.group ?? '' }));
const sets = (list) => { const o = {}; for (const h of list) (o[h.group] ??= []).push(h.id); return o; };
const split = splitRounds(fresh([...B, ...A].reverse()));
assert.deepEqual(Object.keys(sets(split)).sort(), ['Nine A', 'Nine B']);
// (the nine that starts further west is A, however the map lists them)
assert.ok(sets(split)['Nine A'].every((id) => id[0] === 'a') && sets(split)['Nine B'].every((id) => id[0] === 'b'));
assert.ok(split.every((h) => h.base === ''));
// one nine alone: its own 1 to 9
assert.equal(nums(split.filter((h) => h.group === 'Nine B')), 'b1:1 b2:2 b3:3 b4:4 b5:5 b6:6 b7:7 b8:8 b9:9');
// all of them still number on, as before they were split
assert.deepEqual(numberHoles(split).map((x) => x.number), Array.from({ length: 18 }, (_, i) => i + 1));
// a named set keeps its name in front; a set with one round, or a stray duplicate hole, is left alone
const named = splitRounds(fresh([...A, ...B].map((h) => ({ ...h, group: 'East' }))));
assert.deepEqual(Object.keys(sets(named)).sort(), ['East – Nine A', 'East – Nine B']);
assert.ok(named.every((h) => h.base === 'East'));
assert.ok(splitRounds(fresh(A)).every((h) => h.group === '' && h.base === undefined));
assert.ok(splitRounds(fresh([...A, hole('4', 900, 0, { id: 'x4' })])).every((h) => h.group === '' && h.base === undefined));
// rounds that aren't nine holes
assert.deepEqual(Object.keys(sets(splitRounds(fresh([...A.slice(0, 6), ...B.slice(0, 6)])))).sort(), ['Round A', 'Round B']);

// ---- each tee box goes to the hole it fits best, whichever hole is asked first
// (Maryland National's 1st and 10th, as mapped: the 1st starts 80 m past the 10th's tees and runs
// the other way, its line's first leg only 17 m long)
{
  const first = { number: 1, line: [[342, -47], [325, -44], [309, -41], [136, -8], [-1, -36]] };
  const tenth = { number: 10, line: [[421, -30], [456, -208], [504, -316]] };
  const boxes = [[271, -27], [316, -40], [340, -46], [418, -29], [424, -49], [435, -79], [449, -113], [258, 155]];
  assert.deepEqual(assignTees([first, tenth], boxes), [0, 0, 0, 1, 1, 1, 1, -1]);
  assert.deepEqual(assignTees([tenth, first], boxes), [1, 1, 1, 0, 0, 0, 0, -1]);
  // a back tee behind where the line starts is still the hole's, with no other hole near
  assert.deepEqual(assignTees([tenth], [[415, 10]]), [0]);
  // a hole whose only box in reach is another's has none of its own: traced from the photo
  const at = ([x, z]) => ({ hole: false, pts: [[x - 4, z - 3], [x + 4, z - 3], [x + 4, z + 3], [x - 4, z + 3]] });
  const has = (bs) => findMissing([first, tenth], { tee: bs.map(at) }).map((m) => m.tee);
  assert.deepEqual(has([[424, -49]]), [false, true]);
  assert.deepEqual(has([[424, -49], [340, -46]]), [true, true]);
}

console.log('hole numbers and tees: ok');
