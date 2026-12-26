// Voices recorded ahead of time (Arthur and Walt, the commentators): one file with every line and phrase they
// say, <data>/caddie/recorded/<pair>.voices. Optional: without the file they aren't offered, and nothing else
// changes. data/voice-record made the recordings; what they say is lib/commentary-recorded.js.
//
// The file: "OTGVOX1\n", the length of what's next (4 bytes), that much JSON - { id, name, made, rate, voices:
// { arthur: { name, clips: { "On the green.": [start, samples, phrase] } } } } - then the sound, each clip on its own:
// 16-bit speech in 4 bits a sample (IMA ADPCM), start in bytes from the end of the JSON. phrase: 1 for one that's
// joined on to a line (a distance, a score), said a little under it.

import fs from 'node:fs';
import path from 'node:path';

const MAGIC = 'OTGVOX1\n';
const JOIN = 0.2, UNDER = 0.8;   // (the breath between the parts of a line, in seconds, and 2 dB: as a distance falls away in speech)

const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767];
const MOVE = [-1, -1, -1, -1, 2, 4, 6, 8];
// (one step of the decoder, which the encoder follows too, so the two never drift apart)
function next(s, code) {
  const step = STEP[s.i];
  let d = step >> 3;
  if (code & 4) d += step;
  if (code & 2) d += step >> 1;
  if (code & 1) d += step >> 2;
  s.v = Math.max(-32768, Math.min(32767, s.v + (code & 8 ? -d : d)));
  s.i = Math.max(0, Math.min(88, s.i + MOVE[code & 7]));
  return s.v;
}
export function squeeze(samples) {
  const out = Buffer.alloc((samples.length + 1) >> 1), s = { v: 0, i: 0 };
  for (let n = 0; n < samples.length; n++) {
    let d = Math.round(Math.max(-1, Math.min(1, samples[n])) * 32767) - s.v, code = 0, step = STEP[s.i];
    if (d < 0) { code = 8; d = -d; }
    if (d >= step) { code |= 4; d -= step; }
    step >>= 1;
    if (d >= step) { code |= 2; d -= step; }
    step >>= 1;
    if (d >= step) code |= 1;
    next(s, code);
    out[n >> 1] |= n & 1 ? code << 4 : code;
  }
  return out;
}
export function unsqueeze(bytes, count) {
  const out = new Float32Array(count), s = { v: 0, i: 0 };
  for (let n = 0; n < count; n++) out[n] = next(s, n & 1 ? bytes[n >> 1] >> 4 : bytes[n >> 1] & 15) / 32767;
  return out;
}

// A pair's file written: { id, name, rate, voices: { arthur: { name, clips: [[text, samples, phrase]] } } }
export function writeRecorded(file, { id, name, rate, voices }) {
  const head = { id, name, made: new Date().toISOString(), rate, voices: {} }, sound = [];
  let at = 0;
  for (const [v, { name: who, clips }] of Object.entries(voices)) {
    head.voices[v] = { name: who, clips: {} };
    for (const [text, samples, phrase] of clips) {
      const b = squeeze(samples);
      head.voices[v].clips[text] = phrase ? [at, samples.length, 1] : [at, samples.length];
      sound.push(b);
      at += b.length;
    }
  }
  const json = Buffer.from(JSON.stringify(head)), size = Buffer.alloc(4);
  size.writeUInt32LE(json.length);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(`${file}.part`, Buffer.concat([Buffer.from(MAGIC), size, json, ...sound]));
  fs.renameSync(`${file}.part`, file);
}

let dir = '';
export function initRecorded(dataDir) { dir = path.join(dataDir, 'recorded'); }

let packs = { key: '', list: [] };
// The pairs there are, each file's list read once (and again if the files change)
function there() {
  let files = [];
  try {
    files = fs.readdirSync(dir).filter((f) => f.endsWith('.voices')).map((f) => {
      const file = path.join(dir, f), st = fs.statSync(file);
      return { file, size: st.size, t: st.mtimeMs };
    });
  } catch { /* (none) */ }
  const key = files.map((f) => `${f.file}|${f.size}|${f.t}`).join('\n');
  if (key === packs.key) return packs.list;
  const list = [];
  for (const { file, size } of files) {
    let fd;
    try {
      fd = fs.openSync(file, 'r');
      const top = Buffer.alloc(12);
      fs.readSync(fd, top, 0, 12, 0);
      const n = top.readUInt32LE(8);
      if (top.toString('latin1', 0, 8) !== MAGIC || 12 + n > size) throw new Error('not a voices file');
      const b = Buffer.alloc(n);
      fs.readSync(fd, b, 0, n, 12);
      const head = JSON.parse(b.toString('utf8'));
      // (a file that was only half copied: not offered, rather than lines missing half way round)
      for (const v of Object.values(head.voices)) for (const [at, count] of Object.values(v.clips)) if (12 + n + at + ((count + 1) >> 1) > size) throw new Error('part of it is missing');
      list.push({ ...head, file, from: 12 + n });
    } catch (err) { console.log(`The recorded voices in ${path.basename(file)} can't be used: ${err.message}`); }
    finally { if (fd !== undefined) fs.closeSync(fd); }
  }
  packs = { key, list };
  return list;
}

const find = (voice) => { for (const p of there()) if (Object.hasOwn(p.voices, voice)) return { pack: p, voice: p.voices[voice] }; return null; };

// For the game's menu: [{ id, name, voices: ["recorded:arthur", "recorded:walt"], names: ["Arthur", "Walt"] }]
export const recordedPairs = () => there().map((p) => ({ id: p.id, name: p.name, voices: Object.keys(p.voices).map((v) => `recorded:${v}`), names: Object.values(p.voices).map((v) => v.name) }));
export const recordedVoice = (voice) => !!find(voice);
export const recordedName = (voice) => find(voice)?.voice.name || '';
export const recordedMade = (voice) => find(voice)?.pack.made || '';
export const recordedHas = (voice, text) => { const f = find(voice); return !!f && Object.hasOwn(f.voice.clips, text); };

// A line as the clips it's made of, the longest that fit first; null if some of it was never recorded
export function recordedParts(voice, text) {
  const clips = find(voice)?.voice.clips;
  if (!clips) return null;
  const words = String(text || '').trim().split(/\s+/);
  const dead = new Set();
  const from = (i) => {
    if (i === words.length) return [];
    if (dead.has(i)) return null;
    for (let j = words.length; j > i; j--) {
      const t = words.slice(i, j).join(' ');
      if (!Object.hasOwn(clips, t)) continue;
      const rest = from(j);
      if (rest) return [t, ...rest];
    }
    dead.add(i);
    return null;
  };
  return words[0] ? from(0) : null;
}

// The line's sound: { samples, rate }, its parts joined with a breath between them
export function recordedSay(voice, text) {
  const f = find(voice), parts = f && recordedParts(voice, text);
  if (!parts) throw new Error(f ? "That line isn't one of theirs" : "Those recorded voices aren't on this computer");
  const { pack } = f, rate = pack.rate, breath = Math.round(JOIN * rate);
  const fd = fs.openSync(pack.file, 'r');
  try {
    const got = parts.map((t, i) => {
      const [at, count, phrase] = f.voice.clips[t], b = Buffer.alloc((count + 1) >> 1);
      fs.readSync(fd, b, 0, b.length, pack.from + at);
      const s = unsqueeze(b, count);
      return i && phrase ? s.map((x) => x * UNDER) : s;
    });
    const samples = new Float32Array(got.reduce((a, s) => a + s.length, breath * (got.length - 1)));
    let n = 0;
    for (const s of got) { samples.set(s, n); n += s.length + breath; }
    return { samples, rate };
  } finally { fs.closeSync(fd); }
}
