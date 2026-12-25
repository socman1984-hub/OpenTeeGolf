// The commentators' lines (lib/commentary.js): what a shot is taken to be, what's said of it in each
// mood, by one voice or two, and that the same line doesn't come straight round again.
//   node test/commentary-test.js

import assert from 'node:assert/strict';
import fs from 'node:fs';
import { rangeKey, reactionTo, crowdFor, commentaryScript, gapFor, commentaryColour, commentaryTalk, talkTurns, keepOf, colourLine, roundSoFar, commentaryBank, levelOf, levelWords, strokesGiven, scoreKey, shotGrade, shotKeys, holedKeys, distanceWords } from '../lib/commentary.js';

const { LEAD, ANALYST, MOODS, TALK, RECALLS } = commentaryBank;

// every line: three moods, at least two to choose from, plain words a voice can say, only words that are filled
const KNOWN = new Set(['left', 'carry', 'total', 'hole', 'par', 'len', 'strokes', 'name', 'from', 'l', 'a', 'nth', 'before', 'score']);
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
// the exchanges: each a few turns, the lead's first, each turn marked who and how soon, as sayable as a line
let turns = 0;
// (each exchange without what it's marked with; and the words a voice can't say on their own: heard as others)
const bare = (x) => (/^[<>]/.test(x[0]) ? x.slice(1) : x);
const NOISE = /\b(ooh|ah|aah|ha|hmm|mm|mm-hm|mhm|oof|ugh|uh-oh|uh|um|er|phew|whoa)\b/i;
for (const [key, moods] of Object.entries(TALK)) {
  assert.ok(LEAD[key] || RECALLS[key], `an exchange about something that happens: ${key}`);
  if (RECALLS[key]) assert.ok(LEAD[RECALLS[key]], `${key} stands in for a line there is`);
  assert.equal(moods.length, MOODS.length, `talk ${key}: a set for each mood`);
  for (const exchanges of moods) {
    assert.ok(exchanges.length >= 2, `talk ${key}: at least two to choose from`);
    // (one with no names: there's something to say when the voices have none)
    assert.ok(exchanges.some((x) => !/^</.test(x[0]) && !/\{[la]\}/.test(x.join(' '))), `talk ${key}: one without names`);
    for (const marked of exchanges) {
      const x = bare(marked);
      assert.ok(marked === x || /^[<>][a-z]+$/.test(marked[0]), `talk ${key}: marked with a word: ${marked[0]}`);
      assert.ok(x.length >= 2 && x.length <= 5, `talk ${key}: two to five turns: ${x[0]}`);
      x.forEach((t, i) => {
        // (nobody answers themselves; a word under a line is short, the other one's, and said under a longer one)
        if (i && t[1] === '+') assert.ok(t[0] !== x[i - 1][0] && t.split(' ').length <= 5 && x[i - 1].split(' ').length >= 6, `talk ${key}: a word under the other's line: ${t}`);
        else if (i) assert.ok(t[0] !== x[i - 1][0] || x[i - 1][1] === '+', `talk ${key}: the turns take turns: ${t}`);
        // (cut off: never the first, which is said alone by one commentator, and always by the next)
        if (/\u2014$/.test(t)) assert.ok(i > 0 && x[i + 1]?.[1] === '!', `talk ${key}: cut off by the next: ${t}`);
      });
      assert.match(x[0], /^L[:!]/, `talk ${key}: the lead starts: ${x[0]}`);
      if (key.startsWith('c_') && !/again|another|\{nth\}|after|wipes|response|over|forgotten|revenge|bounced/i.test(x[0])) assert.fail(`talk ${key}: its first turn says it's happened before: ${x[0]}`);
      for (const t of x) {
        turns++;
        const m = t.match(/^([LA])([:~!+]) (.+)$/);
        assert.ok(m && !NOISE.test(m[3]), `talk ${key}: a word a voice says as another: ${t}`);
        assert.ok(m, `talk ${key}: who and how soon: ${t}`);
        assert.ok(m[3].length <= 110 && /[.!?\u2014]$/.test(m[3]) && !/[*_#<>\[\]]/.test(m[3]), `talk ${key}: a line to say: ${t}`);
        for (const w of m[3].matchAll(/\{(\w+)\}/g)) assert.ok(KNOWN.has(w[1]), `talk ${key}: {${w[1]}} isn't filled: ${t}`);
      }
    }
  }
}
count += turns;
// (what's come back to has been brought up, in the same mood - and the other way round)
for (let m = 0; m < MOODS.length; m++) {
  const marks = (c) => new Set(Object.values(TALK).flatMap((k) => k[m]).filter((x) => x[0][0] === c).map((x) => x[0].slice(1)));
  assert.deepEqual([...marks('<')].sort(), [...marks('>')].sort(), `${MOODS[m]}: brought up, and come back to`);
}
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
assert.equal(shotKeys({ ...approach, toPinAfter: 7 }, -6).rest, 'r_green_ok');
assert.equal(shotKeys({ ...approach, toPinAfter: 18 }, -6).rest, 'r_green_far');
assert.equal(shotKeys({ ...approach, toPinAfter: 24 }).rest, 'r_green_far');
assert.equal(shotKeys({ ...approach, finish: 'Rough', toPinAfter: 20 }).rest, 'r_short');
assert.equal(shotKeys({ ...approach, finish: 'Fringe', toPinAfter: 12 }, -6).rest, 'r_short');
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

// the player's level: what's picked, else their handicap; one of 0 is one nobody filled in
assert.equal(levelOf('average'), 18);
assert.equal(levelOf('pro', 25), -6);
assert.equal(levelOf('handicap', 7.4), 7.4);
assert.equal(levelOf('handicap', -2), -2);
for (const none of [0, undefined, null, 'x']) assert.equal(levelOf('handicap', none), 18);
assert.equal(levelOf('constructor', 9), 9);
assert.match(levelWords(18), /average club golfer, about an 18 handicap/);
assert.match(levelWords(-6), /professional/);
const PRO = levelOf('pro'), GOOD = levelOf('good'), AVG = levelOf('average'), NEW = levelOf('beginner');
const rests = (f) => [PRO, GOOD, AVG, NEW].map((hc) => shotKeys(f, hc).rest);
// (200 yards out, 35 feet away on the green: ordinary for a professional, a good one for the rest)
const long35 = { ...approach, toPinBefore: 183, toPinAfter: 10.7, total: 180 };
assert.deepEqual(rests(long35), ['r_green_ok', 'r_green_good', 'r_green_good', 'r_green_good']);
// (190 yards out and 15 short of the green)
assert.deepEqual(rests({ ...approach, finish: 'Fairway', toPinBefore: 174, toPinAfter: 14, total: 160 }), ['r_short', 'r_short', 'r_near', 'r_near']);
// (a chip to 20 feet: poor from a good player, all right from the rest - and never "nicely struck" and then poor)
const chip20 = { ...chip, toPinBefore: 25, toPinAfter: 6.1, flightSeconds: 5 };
assert.deepEqual(rests(chip20), ['r_chip_poor', 'r_green_ok', 'r_green_ok', 'r_green_ok']);
assert.equal(shotKeys(chip20, PRO).flight, '');
// (40 feet, putted to 10; and 60 feet, putted to 3)
assert.deepEqual(rests({ ...putt, toPinBefore: 12.2, toPinAfter: 3.1 }), ['r_putt_poor', 'r_putt_poor', 'r_putt_miss', 'r_putt_miss']);
assert.equal(shotKeys({ ...putt, toPinBefore: 18, toPinAfter: 0.9 }).rest, 'r_lag');
// (a big drive's big for who hit it; a long way out, nobody was going for the green)
assert.deepEqual(rests({ ...drive, total: 200 }), ['r_fairway', 'r_fairway', 'r_fairway', 'r_bigdrive']);
assert.equal(shotKeys({ ...approach, finish: 'Fairway', toPinBefore: 215, toPinAfter: 44 }, NEW).rest, 'r_fairway');
assert.equal(shotKeys({ ...approach, finish: 'Rough', toPinBefore: 160, toPinAfter: 44 }, NEW).rest, 'r_rough');
// (a better player is never judged more kindly for the same shot)
const KIND = ['r_green_close', 'r_green_good', 'r_green_ok', 'r_green_far'];
for (let before = 40; before <= 220; before += 10) for (let after = 1; after <= 30; after++) {
  const at = [PRO, 0, 5, 10, 18, 25, 32, 54].map((hc) => KIND.indexOf(shotKeys({ ...approach, toPinBefore: before, toPinAfter: after }, hc).rest));
  for (let i = 1; i < at.length; i++) assert.ok(at[i] >= 0 && at[i] <= at[i - 1], `${before} m to ${after} m: ${at}`);
}
assert.deepEqual([PRO, AVG].map((hc) => shotGrade(long35, hc)), ['an ordinary shot', 'a very good shot']);
assert.equal(shotGrade({ ...drive, total: 60 }), 'a poor shot');
assert.equal(shotGrade({ ...drive, result: 'water' }), 'a poor shot');
// (a score by the strokes the level gives there)
assert.deepEqual([strokesGiven(18, 18), strokesGiven(10, 10), strokesGiven(10, 11), strokesGiven(32, 14), strokesGiven(32, 15), strokesGiven(-6, 1), strokesGiven(18, 0)], [1, 1, 0, 2, 1, 0, 1]);
const scored = (strokes, hc, index = 9) => scoreKey({ strokes, par: 4, index }, hc);
assert.deepEqual([scored(4, AVG), scored(5, AVG), scored(6, AVG), scored(6, NEW), scored(7, NEW), scored(3, AVG)], ['h_par_good', 'h_ok', 'h_double', 'h_ok', 'h_worse', 'h_birdie']);
assert.deepEqual([scored(4, PRO), scored(5, PRO), scored(5, 5, 9), scored(5, 5, 3)], ['h_par', 'h_bogey', 'h_bogey', 'h_ok']);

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
assert.deepEqual(s.lines.slice(0, 3).map((l) => [l.at, l.who, l.voice]), [['flight', 0, 'supertonic:M1'], ['rest', 0, 'supertonic:M1'], ['rest', 1, 'supertonic:F1']]);
assert.match(s.lines[1].text, /7 feet/);
// (a voice there isn't: the usual one)
assert.equal(commentaryScript({ event: 'shot', round: 'a', count: 1, level: 'all', voices: ['nobody:x'], facts: drive, random: first }).lines[0].voice, 'kokoro:am_michael');
// ("a foot" at the start of a sentence: its capital)
for (let i = 0; i < 40; i++) for (const l of commentaryScript({ event: 'shot', round: 'cap', mood: MOODS[i % 3], count: 2, level: 'all', facts: { from: 'Green', par: 4, finish: 'Green', result: 'rest', toPinBefore: 3, toPinAfter: 0.3, total: 2.7 } }).lines) assert.ok(!/(^|[.!?]\s+)a foot/.test(l.text), l.text);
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
assert.deepEqual(s.lines.slice(0, 2).map((l) => [l.at, l.who]), [['now', 0], ['now', 1]]);
// (they call each other by name: George and Puck, the usual two)
assert.match(s.lines[0].text, /Puck\?/);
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

// (an exchange answers in turn: the reply quick, the lead first at an ordinary pace; nothing left unfilled)
s = commentaryScript({ event: 'shot', round: 'x', mood: 'funny', count: 2, level: 'all', facts: { ...drive, finish: 'Rough' }, random: first });
assert.deepEqual(s.lines.map((l) => l.who), [0, 1, 0, 1]);
assert.equal(s.lines[0].gap, 0.4);
assert.ok(s.lines.slice(1, 3).every((l) => l.gap >= 0 && l.gap < 0.35) && s.lines[3].gap < 0, JSON.stringify(s.lines.map((l) => l.gap)));
// (marked as an exchange: the game never puts a model's line in place of one of its turns)
assert.ok(s.lines.every((l) => l.exchange === true));
assert.ok(commentaryScript({ event: 'shot', round: 'x1', mood: 'funny', count: 1, level: 'all', facts: { ...drive, finish: 'Rough' }, random: first }).lines.every((l) => !l.exchange));
// (voices without names: the exchanges that use them are left out)
for (let i = 0; i < 6; i++) {
  const t = commentaryScript({ event: 'shot', round: 'noname', mood: 'funny', count: 2, level: 'all', voices: ['supertonic:M1', 'supertonic:F1'], facts: { ...approach, toPinAfter: 1.5 }, random: first }).lines.map((l) => l.text).join(' ');
  assert.ok(!/\{|undefined|M1|F1/.test(t), t);
}
// (excitement: a hole in one said quicker, every line of it up; the mean pair only so far; a par not at all)
s = commentaryScript({ event: 'holed', round: 'e', mood: 'serious', count: 2, level: 'all', facts: { strokes: 1, par: 3, lastShot: 150 }, random: first });
assert.equal(s.lines[0].excite, 2);
assert.equal(s.lines[0].speed, 1.14);
assert.ok(s.lines[1].excite >= 1 && s.lines[1].gap < 0 && s.lines[1].gap >= -0.3);
// (how soon: cutting in overlaps, a beat waits, a word or two is quicker; varied, but the same words the same)
const gaps = (mark) => Array.from({ length: 60 }, (_, i) => gapFor(mark, `Some words to say, number ${i}.`));
assert.ok(gaps('!').every((g) => g >= -0.3 && g <= -0.15) && gaps('~').every((g) => g >= 0.6 && g <= 0.9) && gaps(':').every((g) => g >= 0.1 && g <= 0.32));
assert.ok(new Set(gaps(':')).size > 5);
assert.equal(gapFor(':', 'He knows it.'), gapFor(':', 'He knows it.'));
assert.ok(gapFor(':', 'Oh, lovely.') <= 0.24 && gapFor(':', 'Oh, lovely.', 2) < gapFor(':', 'Oh, lovely.'));
assert.ok(commentaryScript({ event: 'holed', round: 'e', mood: 'mean', count: 2, level: 'all', facts: { strokes: 1, par: 3, lastShot: 150 }, random: first }).lines.every((l) => l.excite <= 1));
assert.ok(commentaryScript({ event: 'holed', round: 'e2', mood: 'serious', count: 2, level: 'all', facts: { strokes: 4, par: 4, fromGreen: true, lastShot: 1 }, random: first }).lines.every((l) => l.excite === 0 && l.speed === 1));
// (the round remembered: the second ball in the water is the second; a birdie after a bogey bounces back)
const wet = { ...drive, result: 'water' };
assert.ok(!/second/.test(commentaryScript({ event: 'shot', round: 'mem', mood: 'serious', count: 2, level: 'all', facts: wet, random: first }).lines.map((l) => l.text).join(' ')));
assert.match(commentaryScript({ event: 'shot', round: 'mem', mood: 'serious', count: 2, level: 'all', facts: wet, random: first }).lines.map((l) => l.text).join(' '), /second/);
commentaryScript({ event: 'holed', round: 'mem', mood: 'funny', count: 2, level: 'all', facts: { strokes: 5, par: 4 }, random: first });
assert.match(commentaryScript({ event: 'holed', round: 'mem', mood: 'funny', count: 2, level: 'all', facts: { strokes: 3, par: 4, fromGreen: true, lastShot: 2 }, random: first }).lines[0].text, /last hole|Revenge/);
// (one commentator remembers too, in the lead's own voice only)
commentaryScript({ event: 'shot', round: 'one', mood: 'mean', count: 1, level: 'all', facts: wet, random: first });
s = commentaryScript({ event: 'shot', round: 'one', mood: 'mean', count: 1, level: 'all', facts: wet, random: first });
assert.ok(s.lines.every((l) => l.who === 0));
assert.match(s.lines.at(-1).text, /second/);
// (what the booth's brought up: come back to later in the round, once; never without it, in another round or by one alone)
{
  const talkOf = (round, count, event, facts, random = Math.random) => commentaryScript({ event, round, mood: 'funny', count, level: 'all', facts, random }).lines.map((l) => l.text).join(' ');
  const start = { hole: 1, par: 4, length: 380, first: true }, bird = { strokes: 3, par: 4, fromGreen: true, lastShot: 2 };
  const back = /left knee/;
  let came = 0;
  for (let r = 0; r < 60; r++) {
    const intro = talkOf(`joke${r}`, 2, 'intro', start);
    let times = 0;
    for (let i = 0; i < 6; i++) times += back.test(talkOf(`joke${r}`, 2, 'holed', bird)) ? 1 : 0;
    assert.ok(times <= 1, 'come back to once');
    if (times) { came++; assert.match(intro, /good feeling/, 'only if it was brought up'); }
  }
  assert.ok(came >= 3, `it is come back to (${came} of 60)`);
  for (let i = 0; i < 40; i++) { talkOf('alone', 1, 'intro', start); assert.ok(!back.test(talkOf('alone', 1, 'holed', bird))); }
}
// (a word under a line: the other one's, quiet, under a long enough line, and not the word its reply starts with)
{
  const long = { at: 'rest', who: 0, text: 'That is in the water, and that is a penalty.', excite: 1, gap: 0.4 };
  const reply = { at: 'rest', who: 1, text: 'Ouch. Drop it and go again.', excite: 0, gap: 0.2 };
  for (let i = 0; i < 1; i += 0.1) {
    const seq = [0.9, i], got = reactionTo([long, reply], 'r_water', 'serious', ['v0', 'v1'], () => seq.shift());
    assert.deepEqual(got.map((l) => [l.who, l.voice ?? '', !!l.under]), [[0, '', false], [1, 'v1', true], [1, '', false]]);
    assert.ok(!/^Ouch/.test(got[1].text) && !NOISE.test(got[1].text) && got[1].under > 0 && got[1].under < 1, got[1].text);
  }
  assert.equal(reactionTo([long, reply], 'r_water', 'serious', ['v0', 'v1'], () => 0.5).length, 2);   // (not every time)
  assert.equal(reactionTo([{ ...long, text: 'In the water.' }, reply], 'r_water', 'serious', ['v0', 'v1'], () => 0.9).length, 2);
  assert.equal(reactionTo([long, reply], 'h_par', 'serious', ['v0', 'v1'], () => 0.9).length, 2);   // (nothing to react to)
}
// (whole rounds, by chance: every line sayable, the lead first at each moment, nobody under themselves)
for (let r = 0; r < 60; r++) for (const [event, facts] of [['intro', { hole: 1, par: 4, length: 380, first: true }], ['shot', { ...drive, result: r % 3 ? 'rest' : 'water' }], ['shot', approach], ['shot', { ...putt, toPinAfter: 0.5 }], ['holed', { strokes: 3 + (r % 5), par: 4, fromGreen: true, lastShot: 9 }]]) {
  const ls = commentaryScript({ event, round: `whole${r % 6}`, mood: MOODS[r % 3], count: 2, level: 'all', facts }).lines;
  ls.forEach((l, i) => {
    assert.ok(/[.!?\u2014]$/.test(l.text) && !/[{}<>]|undefined/.test(l.text), l.text);
    if (!i || l.at !== ls[i - 1].at) assert.equal(l.who, 0, 'the lead first');
    if (l.under) assert.ok(l.who !== ls[i - 1].who && !ls[i - 1].under, l.text);
  });
}
// (a new round forgets)
assert.ok(!/second/.test(commentaryScript({ event: 'shot', round: 'fresh', mood: 'mean', count: 1, level: 'all', facts: wet, random: first }).lines.map((l) => l.text).join(' ')));

// ---- the line of the moment

// what a model wrote, made safe to say
assert.equal(colourLine('  "That is the third fairway missed left today."  '), 'That is the third fairway missed left today.');
assert.equal(colourLine('Analyst: **Brutal.** Three balls in the water now.'), 'Brutal. Three balls in the water now.');
assert.equal(colourLine('<think>hmm</think>A birdie at last'), 'A birdie at last.');
assert.equal(colourLine('Brutal stuff. Two is a much longer sentence that goes on and on and on and on and on and on and on and on and on and on and on and on and on and on.'), 'Brutal stuff.');
assert.equal(colourLine(''), '');
assert.equal(colourLine('Ok'), '');
assert.equal(colourLine('See https://example.com for more.'), '');
assert.equal(colourLine('x'.repeat(200) + '.'), '');

// the round as the model is told it
const R = 'colour-round';
const play = (id, event, facts) => commentaryScript({ event, round: R, id, mood: 'serious', count: 2, level: 'all', facts, random: first });
play(1, 'intro', { hole: 1, par: 4, length: 380, first: true });
play(2, 'shot', { ...drive, hole: 1, result: 'water' });
play(3, 'shot', { ...approach, hole: 1, from: 'Rough', toPinAfter: 9 });
play(4, 'shot', { ...putt, hole: 1, toPinAfter: 2 });
play(5, 'shot', { ...putt, hole: 1, toPinBefore: 2, toPinAfter: 0.5, total: 1.6 });
play(6, 'shot', { ...putt, hole: 1, toPinBefore: 0.5, total: 0.5, result: 'holed' });
play(7, 'holed', { hole: 1, par: 4, strokes: 6, fromGreen: true, lastShot: 0.5 });
play(8, 'shot', { ...drive, hole: 2 });
const so = roundSoFar(R);
assert.match(so, /Score: 2 over par after 1 hole/);
assert.match(so, /hole 1 \(par 4\) 6/);
assert.match(so, /1 of 2 fairways hit/);
assert.match(so, /1 in the water/);
assert.match(so, /1 hole with three putts or more/);
assert.match(so, /This hole \(2, par 4\), shot by shot: 1\. drive of 254 yards from the tee, finishing in fairway, 164 yards from the hole/);
assert.equal(roundSoFar('another round'), '');
// (the same thing told twice - the same id: counted once, and the same lines back)
const again = play(8, 'shot', { ...drive, hole: 2 });
assert.equal(roundSoFar(R), so);
assert.deepEqual(again.lines, play(8, 'shot', { ...drive, hole: 2 }).lines);

// asked of a model: told the round, what happened and what the lead said; its sentence in the analyst's voice
let asked = null;
const model = (text, ms = 0) => async (q) => { asked = q; if (ms) await new Promise((r) => setTimeout(r, ms)); return { text, source: 'claude', model: 'test' }; };
const base = { round: R, mood: 'mean', count: 2, level: 'all', voices: ['supertonic:M1', 'supertonic:F1'], brain: 'auto', random: first };
let c = await commentaryColour({ ...base, event: 'shot', id: 9, facts: { ...approach, hole: 2, result: 'water' }, write: model('"Two balls in the water in two holes, a pace nobody can afford."') });
assert.deepEqual([c.text, c.who, c.voice, c.source], ['Two balls in the water in two holes, a pace nobody can afford.', 1, 'supertonic:F1', 'claude']);
assert.match(asked.system, /the analyst, the second of two commentators/);
assert.match(asked.system, /merciless/);
assert.match(asked.user, /Score: 2 over par after 1 hole/);
assert.match(asked.user, /Just now: an approach of 153 yards from the fairway.*It finished in water.*penalty stroke/s);
assert.match(asked.user, /Just said in the booth: "Lead: /);
assert.equal(asked.brain, 'auto');
// (one commentator: their own next line, in their own voice)
c = await commentaryColour({ ...base, count: 1, mood: 'funny', event: 'holed', id: 10, facts: { hole: 2, par: 4, strokes: 3, fromGreen: true, lastShot: 2 }, write: model('That is the bounce back of the day.') });
assert.deepEqual([c.who, c.voice], [0, 'supertonic:M1']);
assert.match(asked.system, /You are the commentator/);
assert.match(asked.user, /3 strokes on hole 2, a par 4: a birdie/);
assert.match(asked.user, /You have just said: "/);
// (nobody asked: no model wanted, commentary off, a hole's introduction, an ordinary shot with only highlights
// wanted, and one in three ordinary shots anyway)
asked = null;
const ordinary = { ...drive, hole: 3, total: 190, finish: 'Rough' };
assert.deepEqual(await commentaryColour({ ...base, brain: 'plain', event: 'shot', id: 11, facts: ordinary, write: model('No.') }), {});
assert.deepEqual(await commentaryColour({ ...base, level: 'off', event: 'shot', id: 11, facts: ordinary, write: model('No.') }), {});
assert.deepEqual(await commentaryColour({ ...base, event: 'intro', id: 12, facts: { hole: 3, par: 4, length: 300 }, write: model('No.') }), {});
assert.deepEqual(await commentaryColour({ ...base, level: 'highlights', event: 'shot', id: 11, facts: ordinary, write: model('No.') }), {});
assert.deepEqual(await commentaryColour({ ...base, random: () => 0.9, event: 'shot', id: 11, facts: ordinary, write: model('No.') }), {});
assert.equal(asked, null);
assert.ok((await commentaryColour({ ...base, level: 'highlights', event: 'shot', id: 13, facts: { ...drive, hole: 3, result: 'oob' }, write: model('That one needed a passport and did not have one.') })).text);
// (nothing sayable, the model failing, and one too slow: none, and why)
assert.match((await commentaryColour({ ...base, event: 'shot', id: 14, facts: ordinary, write: model('**') })).why, /nothing sayable/);
assert.match((await commentaryColour({ ...base, event: 'shot', id: 14, facts: ordinary, write: async () => { throw new Error('offline'); } })).why, /offline/);
assert.match((await commentaryColour({ ...base, event: 'shot', id: 14, facts: ordinary, write: async () => ({ why: 'Claude: rate limited for now' }) })).why, /rate limited/);
assert.match((await commentaryColour({ ...base, event: 'shot', id: 14, facts: ordinary, waitMs: 30, write: model('Far too late to matter.', 200) })).why, /too slow/);
// (asked before its script: the script's lines are the same when it comes)
c = await commentaryColour({ ...base, event: 'shot', id: 15, facts: { ...approach, hole: 3 }, write: model('A birdie chance, which is new.') });
const boothSaid = asked.user.match(/Just said in the booth: "([^"]+)"/)[1];
assert.equal(commentaryScript({ ...base, event: 'shot', id: 15, facts: { ...approach, hole: 3 } }).lines.map((l) => `${l.who ? 'Analyst' : 'Lead'}: ${l.text}`).join(' '), boothSaid);

// (the model's told the level, and how good the shot was for it)
for (const [skill, handicap, level, grade] of [['pro', 20, /a tour professional/, /that is an ordinary shot\./], ['handicap', 20, /about a 20 handicap/, /that is a very good shot\./], ['handicap', 0, /about an 18 handicap/, /that is a very good shot\./]]) {
  await commentaryColour({ ...base, round: `lv-${skill}-${handicap}`, skill, handicap, event: 'shot', id: 1, facts: { ...long35, hole: 1 }, write: model('That will do very nicely indeed.') });
  assert.match(asked.user, level);
  assert.match(asked.user, grade);
}
assert.match(asked.system, /never by a tour professional's/);
await commentaryColour({ ...base, round: 'lv-bogey', skill: 'average', event: 'holed', id: 1, facts: { hole: 1, par: 4, strokes: 5, index: 3 }, write: model('That keeps the round ticking along.') });
assert.match(asked.user, /a bogey\. For a player of this level, that is a good enough score/);
// (a run of bogeys is a bad run for a professional, and nothing of the kind for an average golfer)
for (const [skill, bad] of [['pro', true], ['average', false]]) {
  let t = '';
  for (let i = 1; i <= 4; i++) t = commentaryScript({ event: 'holed', round: `run-${skill}`, id: i, skill, mood: 'serious', count: 2, level: 'all', facts: { hole: i, par: 4, strokes: 5, index: i }, random: first }).lines.map((l) => l.text).join(' ');
  assert.equal(/slide|settle|Dropped another|in a row/.test(t), bad, t);
  assert.ok(!/\{|undefined/.test(t), t);
}

// ---- most of the talk written by a model

// what it wrote, as turns: the right one first, taking turns, sayable, and no number it wasn't told
const tt = (text, o) => talkTurns(text, o).map((t) => `${t.who}${t.text}`);
assert.deepEqual(tt('LEAD: On in two, 30 feet away. ANALYST: That will do.', { told: '30 feet' }), ['0On in two, 30 feet away.', '1That will do.']);
assert.deepEqual(tt('LEAD: On in two, 31 feet away. ANALYST: That will do.', { told: '30 feet' }), []);
assert.deepEqual(tt('ANALYST: That will do.'), []);
assert.deepEqual(tt('ANALYST: That will do nicely.', { first: 1 }), ['1That will do nicely.']);
assert.deepEqual(tt('That will do nicely', { first: 1 }), ['1That will do nicely.']);
assert.deepEqual(tt('That will do nicely'), []);
assert.deepEqual(tt('LEAD: In the rough. LEAD: And again in the rough.'), ['0In the rough.']);
assert.deepEqual(tt('LEAD: One line here. ANALYST: Two lines here. LEAD: Three lines here.', { most: 2 }), ['0One line here.', '1Two lines here.']);
assert.deepEqual(tt('What a lovely shot', { two: false }), ['0What a lovely shot.']);
assert.deepEqual(tt('LEAD: Good. ANALYST: See https://x.com'), []);
assert.deepEqual(tt('LEAD: That is in the sand. ANALYST: No! LEAD: It is.'), ['0That is in the sand.', '1No!', '0It is.']);   // (a word or two, once it's going)
// (one cut off, and the one who cuts in; left hanging with nobody after, it isn't said)
assert.deepEqual(tt('LEAD: On in two. ANALYST: You know, back in my day I\u2014 LEAD: Not now.'), ['0On in two.', '1You know, back in my day I\u2014', '0Not now.']);
// (which stock lines stand when only the reply's written: to the lead's last call)
assert.equal(keepOf([{ who: 0, gap: 0.4 }, { who: 1, gap: 0.2 }, { who: 0, gap: 0.2 }]), 1);
assert.equal(keepOf([{ who: 0, gap: 0.4 }, { who: 1, gap: -0.2 }, { who: 0, gap: 0.4 }]), 3);
s = commentaryScript({ event: 'shot', round: 'tail', id: 1, mood: 'funny', count: 2, level: 'all', facts: { ...drive, finish: 'Rough' }, random: first });
assert.deepEqual(s.lines.map((l) => !!l.tail), [false, true, true, true]);

// (Claude: the whole of it, in both voices, in place of the stock lines)
const by = (source, text) => async (q) => { asked = q; return { text, source }; };
const T = { mood: 'funny', count: 2, level: 'all', voices: ['supertonic:M1', 'supertonic:F1'], brain: 'auto', skill: 'average', random: first };
let w = await commentaryTalk({ ...T, round: 'w1', event: 'intro', id: 1, facts: { hole: 1, par: 4, length: 380, first: true, course: 'Cassel Hills' }, write: by('claude', 'LEAD: Welcome to Cassel Hills. Hole 1, par 4, 416 yards. ANALYST: Clean card, clear skies in our hearts.') });
assert.deepEqual(w.lines.map((l) => [l.at, l.who, l.voice]), [['now', 0, 'supertonic:M1'], ['now', 1, 'supertonic:F1']]);
assert.equal(w.keep, 0);
assert.match(asked.user, /Cassel Hills/);
assert.match(asked.user, /get across: hole 1, par 4, 416 yards/);
assert.match(asked.user, /an 18 handicap/);
// (the next: told what was said lately, and the shot as it was)
w = await commentaryTalk({ ...T, round: 'w1', event: 'shot', id: 2, facts: { ...approach, hole: 1, toPinAfter: 9 }, write: by('claude', 'LEAD: On the green, 30 feet away. ANALYST: Lovely.') });
assert.equal(w.lines[0].at, 'rest');
assert.match(asked.user, /Said lately:\n.*Cassel Hills/);
assert.match(asked.user, /finished on the green, 30 feet from the hole/);
assert.match(asked.user, /a very good shot/);
// (a number out of its own head, or from the examples it was shown: the stock lines stand)
assert.match((await commentaryTalk({ ...T, round: 'w1', event: 'shot', id: 3, facts: { ...approach, hole: 1 }, write: by('claude', 'LEAD: On the green, 77 feet away. ANALYST: Lovely.') })).why, /nothing sayable/);
// (a model on this computer: only the reply, after the lead's stock call, which it's told)
w = await commentaryTalk({ ...T, round: 'w2', event: 'holed', id: 1, facts: { hole: 1, par: 4, strokes: 5, index: 9, fromGreen: true, lastShot: 1 }, write: by('local', 'ANALYST: That could have been a great deal messier.') });
assert.deepEqual([w.keep, w.lines.map((l) => [l.at, l.who, l.exchange])], [1, [['now', 1, true]]]);
assert.match(asked.local.user, /LEAD has just said: /);
assert.match(asked.local.system, /ANALYST first/);
assert.ok(!/get across/.test(asked.local.user));
// (the last hole's shots aren't this one's)
await commentaryTalk({ ...T, round: 'w1', event: 'intro', id: 9, facts: { hole: 2, par: 3, length: 150 }, write: by('claude', 'LEAD: Hole 2, par 3.') });
assert.ok(!/shot by shot/.test(asked.user));
// (one commentator: one voice)
w = await commentaryTalk({ ...T, count: 1, round: 'w3', event: 'shot', id: 1, facts: drive, write: by('claude', 'LEAD: That is miles down there.') });
assert.deepEqual(w.lines.map((l) => l.who), [0]);
// (nothing worth a word, nobody to ask, too slow)
asked = null;
assert.deepEqual(await commentaryTalk({ ...T, level: 'highlights', round: 'w4', event: 'shot', id: 1, facts: { ...drive, total: 190, finish: 'Rough' }, write: by('claude', 'LEAD: No.') }), {});
assert.deepEqual(await commentaryTalk({ ...T, brain: 'plain', round: 'w4', event: 'shot', id: 2, facts: drive, write: by('claude', 'LEAD: No.') }), {});
assert.deepEqual(await commentaryTalk({ ...T, round: 'w4', event: 'shot', id: 3, facts: { ...putt, result: 'holed' }, write: by('claude', 'LEAD: No.') }), {});
assert.equal(asked, null);
assert.match((await commentaryTalk({ ...T, round: 'w4', event: 'shot', id: 4, facts: drive, waitMs: 20, write: model('LEAD: Late.', 100) })).why, /too slow/);

// (the way there: a model on this computer - a stand-in for Ollama - asked with the wait as the game sends it,
// a fraction of a millisecond and all; then asked again without being looked for first)
{
  const http = await import('node:http');
  const seenUrls = [];
  const srv = http.createServer((q, r) => { seenUrls.push(q.url); q.resume(); q.on('end', () => { r.setHeader('content-type', 'application/json'); r.end(JSON.stringify(q.url === '/api/tags' ? { models: [{ name: 'stand-in' }] } : { message: { content: 'ANALYST: That could have been a great deal messier.' } })); }); });
  await new Promise((ok) => srv.listen(0, '127.0.0.1', ok));
  delete process.env.OTG_CADDIE_LOCAL_MODEL;   // (one picked on the computer the test's run on)
  process.env.OTG_CADDIE_LOCAL_URL = `http://127.0.0.1:${srv.address().port}`;
  const { caddieWrite } = await import('../lib/caddie.js?standin');
  const log = console.log;
  console.log = () => {};
  for (const id of [1, 2]) {
    const got = await commentaryTalk({ ...T, brain: 'local', round: 'w5', event: 'shot', id, facts: { ...drive, hole: 1 }, waitMs: 14200.37, write: caddieWrite });
    assert.deepEqual([got.source, got.lines?.[0].text], ['local', 'That could have been a great deal messier.'], got.why);
  }
  console.log = log;
  assert.deepEqual(seenUrls, ['/api/tags', '/api/chat', '/api/chat']);
  srv.closeAllConnections?.();
  srv.close();
}

// ---- the crowd
// (every clip there, a 16-bit mono WAV the game can play)
const crowdNames = new Set();
for (const [event, facts] of [['holed', { strokes: 1, par: 3, lastShot: 150 }], ['holed', { strokes: 3, par: 4, fromGreen: true, lastShot: 2 }], ['shot', { ...drive, result: 'water' }], ['shot', { ...drive, result: 'oob' }],
  ['shot', { ...putt, toPinAfter: 0.5 }], ['shot', { ...putt, toPinAfter: 0.1 }], ['shot', { ...approach, result: 'holed' }], ['shot', approach]])
  for (const r of [() => 0, () => 0.99]) for (const c of crowdFor(event, facts, r)) {
    crowdNames.add(c.file);
    const b = fs.readFileSync(c.file);
    assert.equal(b.toString('latin1', 0, 4), 'RIFF', c.file);
    assert.equal(b.readUInt16LE(22), 1, `${c.file}: mono`);
    assert.equal(b.readUInt16LE(34), 16, `${c.file}: 16-bit`);
    assert.ok(c.volume > 0 && c.volume <= 1 && c.delay >= 0);
  }
assert.ok(crowdNames.size >= 7, `the clips are used (${crowdNames.size})`);
// (what the crowd does when)
const clip = (event, facts, r = () => 0) => crowdFor(event, facts, r).map((c) => `${c.at}:${c.file.match(/([\w-]+)\.wav$/)[1]}`);
assert.deepEqual(clip('holed', { strokes: 1, par: 3, lastShot: 150 }), ['now:roar']);
assert.deepEqual(clip('holed', { strokes: 3, par: 4, fromGreen: true, lastShot: 11 }), ['now:roar']);
assert.deepEqual(clip('holed', { strokes: 3, par: 4, fromGreen: true, lastShot: 1 }), ['now:applause-1']);
assert.deepEqual(clip('holed', { strokes: 3, par: 4, fromGreen: true, lastShot: 1 }, () => 0.99), ['now:applause-2']);
assert.deepEqual(clip('holed', { strokes: 4, par: 4, fromGreen: true, lastShot: 1 }), []);
assert.deepEqual(clip('shot', { ...approach, result: 'holed' }), ['flight:shout']);
assert.equal(crowdFor('shot', { ...approach, result: 'holed', flightSeconds: 5.5 })[0].delay, 4.3);
assert.deepEqual(clip('shot', approach), ['rest:applause-1']);
assert.deepEqual(clip('shot', { ...drive, result: 'water' }), ['rest:groan']);
assert.deepEqual(clip('shot', { ...putt, toPinAfter: 0.5 }), ['rest:aww']);
assert.deepEqual(clip('shot', { ...putt, toPinAfter: 0.1 }), ['rest:ooh-aww']);
assert.deepEqual(clip('shot', { ...drive, total: 190, finish: 'Rough' }), []);
// (with the script, and none with the commentary off)
assert.equal(commentaryScript({ event: 'holed', round: 'cr', count: 1, level: 'all', facts: { strokes: 1, par: 3, lastShot: 150 }, random: first }).crowd.length, 1);
assert.equal(commentaryScript({ event: 'holed', round: 'cr', count: 1, level: 'off', facts: { strokes: 1, par: 3, lastShot: 150 } }).crowd, undefined);

// ---- several players: whose shot as the turn changes, and each one's round kept apart

const G = 'two-players';
const turnOf = (id, name, event, facts, extra = {}) => commentaryScript({ event, round: G, id, name, mood: 'serious', count: 1, level: 'all', facts, random: first, ...extra });
let g = turnOf(1, 'Sam (Team A)', 'shot', { ...drive, hole: 1 });
assert.deepEqual(g.lines.map((l) => l.at), ['flight', 'flight', 'rest']);
assert.match(g.lines[0].text, /^Sam to play\.$/);
// (the same player again: not named again; the next player: named)
assert.ok(!turnOf(2, 'Sam (Team A)', 'shot', { ...approach, hole: 1 }).lines.some((l) => /Sam/.test(l.text)));
assert.match(turnOf(3, 'Alex', 'shot', { ...drive, hole: 1, result: 'water' }).lines[0].text, /Alex/);
assert.match(turnOf(4, 'Sam (Team A)', 'shot', { ...putt, hole: 1, result: 'holed' }).lines[0].text, /Sam/);
g = turnOf(5, 'Sam (Team A)', 'holed', { hole: 1, par: 4, strokes: 3, fromGreen: true, lastShot: 2 });
assert.match(g.lines[0].text, /^Sam is in\.$/);
assert.match(g.lines[1].text, /birdie/i);
// (the highlights only: no naming; one player, no name: none either)
assert.ok(!turnOf(6, 'Alex', 'shot', { ...drive, hole: 1, result: 'oob' }, { level: 'highlights' }).lines.some((l) => /Alex/.test(l.text)));
assert.ok(!commentaryScript({ event: 'holed', round: G, mood: 'serious', count: 1, level: 'all', facts: { hole: 1, par: 4, strokes: 4 }, random: first }).lines.some((l) => /is in\./.test(l.text)));
assert.match(roundSoFar(G, 'Sam'), /Score: 1 under par after 1 hole/);
assert.match(roundSoFar(G, 'Alex'), /No hole finished yet/);
assert.match(roundSoFar(G, 'Alex'), /1 in the water/);
assert.ok(!/water/.test(roundSoFar(G, 'Sam')));
asked = null;
await commentaryColour({ round: G, name: 'Alex', mood: 'funny', count: 2, level: 'all', brain: 'auto', random: first, event: 'shot', id: 7, facts: { ...approach, hole: 1 }, write: model('Alex has found dry land at last.') });
assert.match(asked.user, /^The player: Alex \(one of several playing/);
assert.match(asked.user, /1 in the water/);
assert.match(asked.system, /by the name you are given/);

// ---- the driving range's games: a word on each ball, from what the game says of it

for (const say of ['Bullseye! 10 points  ·  3 ft from the middle', 'In the hole! 10 points', '12 ft from the pin  ·  closest so far!', '284 yd, 4 yd left  ·  counts 280 yd  ·  longest so far!', 'Knocked it down! 6 blocks down  ·  30 points', 'Hit it on the full at 92 mph!'])
  assert.equal(rangeKey(say), 'g_great', say);
for (const say of ['Off the range  ·  no points', 'No points  ·  14 yd from the middle', "Off the green, 40 ft from the pin  ·  doesn't count", 'Out of the grid, 30 yd right  ·  doesn\'t count', 'Missed  ·  no points', 'Sam: into the pond'])
  assert.equal(rangeKey(say), 'g_bad', say);
for (const say of ['4 points  ·  9 yd from the middle', '22 ft from the pin', 'Rolled into it', '3 blocks down'])
  assert.equal(rangeKey(say), 'g_ok', say);
assert.equal(rangeKey(''), '');
const range = (facts, extra = {}) => commentaryScript({ event: 'range', round: 'range', mood: 'funny', count: 2, level: 'all', facts, random: first, ...extra }).lines;
assert.deepEqual(range({ game: 'targets', say: 'Bullseye! 10 points' }).slice(0, 2).map((l) => [l.at, l.who]), [['now', 0], ['now', 1]]);
assert.equal(range({ game: 'targets', say: '4 points  ·  9 yd from the middle' }).length, 1);
// (the last ball: the game's end after it - a new best its own line)
assert.match(range({ game: 'targets', say: '4 points', over: true }).at(-1).text, /lot|game|done/i);
assert.match(range({ game: 'targets', say: '4 points', over: true, newBest: true }).find((l) => /best/i.test(l.text)).text, /best/i);
// (the highlights: the good ones and the end; a miss passes in silence)
assert.equal(range({ game: 'long', say: 'Off the range  ·  no points' }, { level: 'highlights' }).length, 0);
assert.ok(range({ game: 'long', say: '284 yd  ·  longest so far!' }, { level: 'highlights' }).length >= 1);
// (no line of the moment is asked for a range ball)
assert.deepEqual(await commentaryColour({ round: 'range', mood: 'funny', count: 2, level: 'all', brain: 'auto', event: 'range', facts: { say: 'Bullseye!' }, write: model('No.') }), {});

console.log(`commentary-test: passed (${count} lines)`);
