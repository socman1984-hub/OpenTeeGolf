// The voices (lib/voice.js): which voice a name means, what's listed, and words kept once said - with
// an engine of the test's own, so no model is fetched.
//   node test/voice-test.js

import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { initVoice, isVoiceStyle, setVoiceEngine, voiceId, voiceList, voiceSay, voiceWarm, voiceReady, speakable, tidy, voiceName } from '../lib/voice.js';
import { caddieSay, caddieStatus, caddieWarm, initCaddie } from '../lib/caddie.js';

// units written short are said in full (a voice reads "yd" as "Y D"); words that look alike are left
assert.equal(speakable('Lob Wedge, land it 27 yd.'), 'Lob Wedge, land it 27 yards.');
assert.equal(speakable('1 yd, 12 ft, 8 mph, 137 m, 1 m, 40 cm, 4 m/s, 10 km/h, 75%'), '1 yard, 12 feet, 8 miles an hour, 137 metres, 1 metre, 40 centimetres, 4 metres a second, 10 kilometres an hour, 75 percent');
assert.equal(speakable('2 in the bunker, 3 min, par 4, the ft line'), '2 in the bunker, 3 min, par 4, the ft line');
// a voice's name, for the commentators: none for one without a real one
assert.equal(voiceName('kokoro:bm_george'), 'George');
assert.equal(voiceName('supertonic:M1'), '');

// a voice's file told from a web page in its place: a style's numbers may have a "<" among their bytes
const style = Buffer.alloc(51712, 0x3d);
style.set([0x5d, 0x6d, 0x1a, 0xbc, 0x38, 0x87, 0xbb, 0x3c], 0);   // (M2's own first bytes)
assert.equal(isVoiceStyle(style), true);
assert.equal(isVoiceStyle(style.subarray(0, 51711)), false);
assert.equal(isVoiceStyle(style.subarray(0, 512)), false);
for (const top of ['<!DOCTYPE html><html>', '\n  <html lang="en">', '\ufeff<?xml version="1.0"?>'])
  assert.equal(isVoiceStyle(Buffer.concat([Buffer.from(top), Buffer.alloc(4096 - Buffer.byteLength(top), 0x20)])), false);

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-voice-'));
initVoice(dir);

// which voice
delete process.env.OTG_CADDIE_VOICE;
assert.equal(voiceId(''), 'kokoro:am_michael');
assert.equal(voiceId('bm_george'), 'kokoro:bm_george');
assert.equal(voiceId('supertonic:F1'), 'supertonic:F1');
assert.equal(voiceId('supertonic:nobody'), 'kokoro:am_michael');
assert.equal(voiceId('nothing:M1'), 'kokoro:am_michael');
assert.equal(voiceId('../../etc'), 'kokoro:am_michael');
assert.equal(voiceId('am_santa'), 'kokoro:am_santa');   // (a Kokoro voice off the list, by name)
process.env.OTG_CADDIE_VOICE = 'bf_emma';
assert.equal(voiceId(''), 'kokoro:bf_emma');
assert.equal(voiceId('supertonic:M2'), 'supertonic:M2');
delete process.env.OTG_CADDIE_VOICE;

// an engine of the test's own: a tone, its length the words'
let makes = 0;
const tone = (id) => ({
  id, name: 'Test', about: 'a tone', needs: [], voices: [['one', 'One', 'Male', 'American'], ['two', 'Two', 'Female', 'British']], ready: false,
  async load() { this.ready = true; },
  async make(words, voice, speed) {
    makes++;
    await new Promise((r) => setTimeout(r, 5));
    const rate = voice === 'two' ? 44100 : 24000;
    const n = Math.round(words.length * rate * 0.05 / speed);
    return { samples: Float32Array.from({ length: n }, (_, i) => Math.sin(i / 20) * 2), rate };   // (too loud: clipped)
  },
});
setVoiceEngine('tone', tone('tone'));
assert.equal(voiceId('tone:two'), 'tone:two');

const list = await voiceList();
assert.ok(list.engines.find((e) => e.id === 'kokoro') && list.engines.find((e) => e.id === 'supertonic'));
const t = list.voices.filter((v) => v.engine === 'tone');
assert.equal(t.length, 2);
assert.equal(t[1].label, 'Two (British female, test)');
assert.equal(list.voice, 'kokoro:am_michael');

// said: a WAV the game can read, kept, and not made twice
assert.equal(voiceReady('tone:one'), false);
voiceWarm('tone:one');
await new Promise((r) => setTimeout(r, 20));
assert.equal(voiceReady('tone:one'), true);
const a = await voiceSay({ text: 'Pin high, twelve feet.', voice: 'tone:one' });
assert.equal(a.kept, false);
assert.equal(a.rate, 24000);
const b = fs.readFileSync(a.file);
assert.equal(b.toString('latin1', 0, 4), 'RIFF');
assert.equal(b.readUInt32LE(24), 24000);
assert.equal(b.readUInt32LE(40), b.length - 44);
assert.ok(Math.abs(a.seconds - (b.length - 44) / 2 / 24000) < 1e-9);
let peak = 0;
for (let i = 44; i < b.length; i += 2) peak = Math.max(peak, Math.abs(b.readInt16LE(i)));
assert.equal(peak, 32767);
const again = await voiceSay({ text: 'Pin high, twelve feet.', voice: 'tone:one' });
assert.equal(again.kept, true);
assert.equal(again.file, a.file);
assert.equal(makes, 1);
// (another voice, or another pace: its own)
const c = await voiceSay({ text: 'Pin high, twelve feet.', voice: 'tone:two' });
assert.notEqual(c.file, a.file);
assert.equal(c.rate, 44100);
const d = await voiceSay({ text: 'Pin high, twelve feet.', voice: 'tone:one', speed: 1.2 });
assert.notEqual(d.file, a.file);
assert.ok(d.seconds < a.seconds);
assert.equal(makes, 3);
// (asked for together: made one after the other, each once)
const many = await Promise.all(['One.', 'Two.', 'One.'].map((text) => voiceSay({ text, voice: 'tone:one' })));
assert.equal(many[0].file, many[2].file);
assert.equal(makes, 5);
assert.throws(() => voiceSay({ text: '  ' }), /Nothing to say/);
// (an engine that fails: its error, and the next still made)
setVoiceEngine('bad', { id: 'bad', name: 'Bad', needs: [], voices: [['x', 'X', 'Male', 'American']], async load() {}, async make() { throw new Error('no sound card'); } });
await assert.rejects(voiceSay({ text: 'Hello there.', voice: 'bad:x' }), /no sound card/);
assert.equal((await voiceSay({ text: 'Still here.', voice: 'tone:one' })).kept, false);
assert.ok(!fs.readdirSync(path.join(dir, 'caddie', 'said')).some((f) => f.endsWith('.part')));

// a commentator's line: the silence off its ends but for a breath, and as loud as any other
const speech = (loud, rate = 24000) => Float32Array.from({ length: rate * 2 }, (_, i) => (i < rate * 0.3 || i > rate * 1.5 || (i > rate * 0.8 && i < rate) ? 0 : Math.sin(i / 20) * loud));
const rmsOf = (x) => Math.sqrt(x.reduce((a, v) => a + v * v, 0) / x.length);
const [soft, loud] = [tidy(speech(0.05), 24000), tidy(speech(0.8), 24000)];
for (const x of [soft, loud]) assert.ok(Math.abs(x.length / 24000 - 1.31) < 0.03, `${x.length / 24000} s`);   // (its own pause, in the middle, kept)
assert.ok(Math.abs(rmsOf(soft) / rmsOf(loud) - 1) < 0.02);
assert.ok(Math.abs(soft[0]) < 1e-6 && Math.abs(soft.at(-1)) < 1e-6);
const click = new Float32Array(24000).fill(0.001); click[12000] = 0.9;
assert.ok(tidy(click, 24000).every((v) => Math.abs(v) <= 0.971));   // (never turned up till it clips)
assert.equal(tidy(new Float32Array(2400), 24000).length, 2400);   // (nothing but silence: left)
const trimmed = await voiceSay({ text: 'Pin high, twelve feet.', voice: 'tone:one', trim: true });
assert.equal(trimmed.kept, false);   // (not the caddie's own copy of the same words)
assert.notEqual(trimmed.file, a.file);

// the caddie's side of it
initCaddie(dir);
const viaCaddie = await caddieSay({ text: 'Pin high, twelve feet.', voice: 'tone:one' });
assert.equal(viaCaddie.kept, true);
assert.deepEqual(caddieWarm({ brain: 'plain', voice: 'tone:one' }), { voice: true });
assert.deepEqual(caddieWarm({ brain: 'plain', voice: false }), { voice: false });
const st = await caddieStatus();
assert.equal(st.voice, 'kokoro:am_michael');
assert.ok(st.voices.some((v) => v.id === 'tone:two'));
assert.equal(st.say, true);

fs.rmSync(dir, { recursive: true, force: true });
console.log('voice-test: passed');
