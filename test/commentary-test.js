// The commentators' lines (lib/commentary.js): what a shot is taken to be, what's said of it in each
// mood, by one voice or two, and that the same line doesn't come straight round again.
//   node test/commentary-test.js

import assert from 'node:assert/strict';
import { commentaryScript, commentaryBank, shotKeys, holedKeys, distanceWords } from '../lib/commentary.js';

const { LEAD, ANALYST, MOODS } = commentaryBank;

// every line: three moods, at least two to choose from, plain words a voice can say, only words that are filled
const KNOWN = new Set(['left', 'carry', 'total', 'hole', 'par', 'len', 'strokes', 'name', 'from']);
let count = 0;
for (const [bank, name] of [[LEAD, 'lead'], [ANALYST, 'analyst']]) {
  for (const [key, moods] of Object.entries(bank)) {
    assert.equal(moods.length, MOODS.length, `${name} ${key}: a set of lines for each mood`);
    for (const lines of moods) {
      assert.ok(lines.length >= 2, `${name} ${key}: at least two lines`);
      assert.equal(new Set(lines).size, lines.length, `${name} ${key}: no line twice`);
      for (const l of lines) {
        count++;
        assert.ok(l.length <= 110, `${name} ${key}: short enough to say in a breath: ${l}`);
        assert.ok(/[.!?]$/.test(l), `${name} ${key}: ends as a sentence: ${l}`);
        assert.ok(!/[*_#<>\[\]]|\d\s*(yd|ft|m)\b/.test(l), `${name} ${key}: nothing a voice can't say: ${l}`);
        for (const m of l.matchAll(/\{(\w+)\}/g)) assert.ok(KNOWN.has(m[1]), `${name} ${key}: {${m[1]}} isn't a word that's filled: ${l}`);
      }
    }
  }
}
assert.ok(count > 350, `a few hundred lines (${count})`);
for (const key of Object.keys(ANALYST)) assert.ok(LEAD[key], `the analyst answers a line the lead has: ${key}`);

// distances as they're said
assert.equal(distanceWords(3.66, false), '12 feet');
assert.equal(distanceWords(0.3, false), 'a foot');
assert.equal(distanceWords(137.2, false), '150 yards');
assert.equal(distanceWords(137.2, true), '137 metres');
assert.equal(distanceWords(0.42, true), '40 centimetres');
assert.equal(distanceWords(224, false, false), '245 yards');
assert.equal(distanceWords(NaN, false), '');

// what a shot is
const drive = { from: 'Tee', par: 4, finish: 'Fairway', result: 'rest', toPinBefore: 380, toPinAfter: 150, carry: 215, total: 232, flightSeconds: 6.2 };
assert.deepEqual(shotKeys(drive), { flight: 'f_long', rest: 'r_bigdrive', putt: false, drive: true, chip: false, holed: false });
assert.equal(shotKeys({ ...drive, total: 190, carry: 180 }).rest, 'r_fairway');
assert.equal(shotKeys({ ...drive, finish: 'Rough' }).rest, 'r_rough');
assert.equal(shotKeys({ ...drive, finish: 'Deep rough' }).flight, '');
assert.deepEqual([shotKeys({ ...drive, result: 'water' }).flight, shotKeys({ ...drive, result: 'water' }).rest], ['f_water', 'r_water']);
assert.deepEqual([shotKeys({ ...drive, result: 'oob' }).flight, shotKeys({ ...drive, result: 'oob' }).rest], ['f_oob', 'r_oob']);
assert.equal(shotKeys({ ...drive, finish: 'Sand' }).rest, 'r_sand');
assert.equal(shotKeys({ ...drive, finish: 'Rough', tree: true }).rest, 'r_trees');
const approach = { from: 'Fairway', par: 4, finish: 'Green', result: 'rest', toPinBefore: 140, toPinAfter: 2.2, carry: 138, total: 140, flightSeconds: 5.5 };
assert.deepEqual([shotKeys(approach).flight, shotKeys(approach).rest], ['f_good', 'r_green_close']);
assert.equal(shotKeys({ ...approach, toPinAfter: 7 }).rest, 'r_green_ok');
assert.equal(shotKeys({ ...approach, toPinAfter: 18 }).rest, 'r_green_far');
assert.equal(shotKeys({ ...approach, finish: 'Rough', toPinAfter: 20 }).rest, 'r_short');
assert.equal(shotKeys({ ...approach, finish: 'Fringe', toPinAfter: 12 }).rest, 'r_short');
assert.deepEqual([shotKeys({ ...approach, result: 'holed' }).flight, shotKeys({ ...approach, result: 'holed' }).rest], ['f_holing', '']);
// (a par 3's tee shot is an approach, not a drive)
assert.equal(shotKeys({ ...approach, from: 'Tee', par: 3 }).drive, false);
assert.equal(shotKeys({ ...approach, from: 'Tee', par: 3 }).rest, 'r_green_close');
const chip = { from: 'Rough', par: 4, finish: 'Green', result: 'rest', toPinBefore: 18, toPinAfter: 1.1, carry: 8, total: 17, flightSeconds: 1.2 };
assert.equal(shotKeys(chip).rest, 'r_chip_close');
assert.equal(shotKeys({ ...chip, toPinAfter: 9 }).rest, 'r_chip_poor');
assert.equal(shotKeys({ ...chip, finish: 'Rough', toPinAfter: 9 }).rest, 'r_chip_poor');
const putt = { from: 'Green', par: 4, finish: 'Green', result: 'rest', toPinBefore: 9, toPinAfter: 0.4, carry: 0, total: 8.7, flightSeconds: 0 };
assert.deepEqual([shotKeys(putt).flight, shotKeys(putt).rest], ['', 'r_putt_close']);
assert.equal(shotKeys({ ...putt, toPinAfter: 1.8 }).rest, 'r_putt_miss');
assert.equal(shotKeys({ ...putt, toPinAfter: 4 }).rest, 'r_putt_poor');
assert.equal(shotKeys({ ...putt, result: 'holed' }).rest, '');

// a holed ball
assert.deepEqual(holedKeys({ strokes: 1, par: 3, lastShot: 150 }), { how: '', score: 'h_ace' });
assert.deepEqual(holedKeys({ strokes: 2, par: 5, lastShot: 210 }), { how: 'h_chipin', score: 'h_albatross' });
assert.deepEqual(holedKeys({ strokes: 3, par: 5, fromGreen: true, lastShot: 3 }), { how: '', score: 'h_eagle' });
assert.deepEqual(holedKeys({ strokes: 3, par: 4, fromGreen: true, lastShot: 11 }), { how: 'h_longputt', score: 'h_birdie' });
assert.equal(holedKeys({ strokes: 4, par: 4, fromGreen: true, lastShot: 1 }).score, 'h_par');
assert.equal(holedKeys({ strokes: 5, par: 4 }).score, 'h_bogey');
assert.equal(holedKeys({ strokes: 6, par: 4 }).score, 'h_double');
assert.equal(holedKeys({ strokes: 9, par: 4 }).score, 'h_worse');
// (auto-putt's counted putts: no last shot to speak of)
assert.equal(holedKeys({ strokes: 4, par: 4, fromGreen: true, lastShot: 0 }).how, '');

// the script
const first = () => 0;
let s = commentaryScript({ event: 'shot', round: 'a', mood: 'serious', count: 1, level: 'all', facts: drive, random: first });
assert.deepEqual(s.lines.map((l) => [l.at, l.who]), [['flight', 0], ['rest', 0]]);
assert.equal(s.lines[0].voice, 'kokoro:bm_george');
assert.match(s.lines[1].text, /254 yards/);
assert.ok(!/\{/.test(s.lines.map((l) => l.text).join(' ')));
// (two: the analyst after the lead's word as it stops, in the other voice)
s = commentaryScript({ event: 'shot', round: 'a', mood: 'funny', count: 2, level: 'all', voices: ['supertonic:M1', 'supertonic:F1'], facts: approach, random: first });
assert.deepEqual(s.lines.map((l) => [l.at, l.who, l.voice]), [['flight', 0, 'supertonic:M1'], ['rest', 0, 'supertonic:M1'], ['rest', 1, 'supertonic:F1']]);
assert.match(s.lines[1].text, /7 feet/);
// (a voice there isn't: the usual one)
assert.equal(commentaryScript({ event: 'shot', round: 'a', count: 1, level: 'all', voices: ['nobody:x'], facts: drive, random: first }).lines[0].voice, 'kokoro:am_michael');
// (each mood its own words)
const said = MOODS.map((mood) => commentaryScript({ event: 'shot', round: `m-${mood}`, mood, count: 1, level: 'all', facts: { ...drive, result: 'water' }, random: first }).lines.map((l) => l.text).join(' '));
assert.equal(new Set(said).size, 3);
assert.equal(commentaryScript({ event: 'shot', round: 'a', mood: 'sarcastic', count: 1, level: 'all', facts: drive, random: first }).mood, 'serious');
// (metric: metres)
assert.match(commentaryScript({ event: 'shot', round: 'b', mood: 'serious', count: 1, level: 'all', metric: true, facts: approach, random: first }).lines.at(-1).text, /2 metres/);
// (highlights: an ordinary shot passes in silence; water doesn't)
assert.equal(commentaryScript({ event: 'shot', round: 'a', mood: 'mean', count: 2, level: 'highlights', facts: { ...drive, total: 190, finish: 'Rough' }, random: first }).lines.length, 0);
assert.ok(commentaryScript({ event: 'shot', round: 'a', mood: 'mean', count: 2, level: 'highlights', facts: { ...drive, result: 'water' }, random: first }).lines.length >= 2);
assert.equal(commentaryScript({ event: 'intro', round: 'a', count: 2, level: 'highlights', facts: { hole: 3, par: 4, length: 380 }, random: first }).lines.length, 0);
assert.equal(commentaryScript({ event: 'shot', round: 'a', count: 2, level: 'off', facts: drive }).lines.length, 0);
// (a hole's introduction, and a holed ball)
s = commentaryScript({ event: 'intro', round: 'a', mood: 'serious', count: 2, level: 'all', facts: { hole: 3, par: 4, length: 380 }, random: first });
assert.deepEqual(s.lines.map((l) => [l.at, l.who]), [['now', 0], ['now', 1]]);
assert.match(s.lines[0].text, /Hole 3.*par 4.*416 yards/);
assert.match(commentaryScript({ event: 'intro', round: 'a', mood: 'funny', count: 1, level: 'all', facts: { hole: 1, par: 5, length: 500, first: true }, random: first }).lines[0].text, /^Welcome/);
s = commentaryScript({ event: 'holed', round: 'a', mood: 'serious', count: 1, level: 'all', facts: { strokes: 3, par: 4, fromGreen: true, lastShot: 11 }, random: first });
assert.equal(s.lines.length, 2);
assert.match(s.lines[0].text, /36 feet/);
assert.match(s.lines[1].text, /birdie/i);
assert.match(commentaryScript({ event: 'holed', round: 'a', mood: 'mean', count: 1, level: 'all', facts: { strokes: 9, par: 4 }, random: first }).lines[0].text, /9/);
assert.equal(commentaryScript({ event: 'something', round: 'a', count: 1, level: 'all', facts: {} }).lines.length, 0);
// (the same thing again and again: every line of it heard before any comes back, and never the same twice running)
const heard = [];
for (let i = 0; i < 12; i++) heard.push(commentaryScript({ event: 'shot', round: 'again', mood: 'serious', count: 1, level: 'all', facts: { ...drive, total: 190, carry: 180, flightSeconds: 2 } }).lines[0].text);
for (let i = 1; i < heard.length; i++) assert.notEqual(heard[i], heard[i - 1]);
assert.equal(new Set(heard.slice(0, 3)).size, 3);

console.log(`commentary-test: passed (${count} lines)`);
