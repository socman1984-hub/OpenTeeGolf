// The voices the game speaks in (the caddie's, lib/caddie.js; the commentators', to come): words to a
// WAV file the game plays, made on this computer. Two engines, each with its own voices:
//   kokoro      Kokoro-82M (kokoro-js): the most natural, and the slower - about one and a half times
//               the speed it's heard on a laptop's processor with the game running.
//   supertonic  Supertonic (Supertone, through @huggingface/transformers, which the game has already for
//               listening): several times quicker for nearly the same sound.
// A voice is named "<engine>:<voice>" ("kokoro:am_michael", "supertonic:M1"); a bare name is Kokoro's.
// Each engine's model is fetched from Hugging Face the first time it's used, into <data>/caddie/models
// (Kokoro about 90 MB; Supertonic more). What's been said is kept (<data>/caddie/said, the
// newest few hundred): the same words in the same voice again cost nothing - a commentator's stock lines.
// A third kind isn't an engine at all: voices recorded ahead of time ("recorded:arthur", lib/recorded.js), which
// say only the lines that were recorded. They're the commentators', offered as a pair, and never the caddie's.
// OTG_CADDIE_VOICE is the voice when the game names none; OTG_VOICE_KOKORO_DTYPE Kokoro's precision
// (q8, fp16, fp32: scripts/voice-bench.js times them); OTG_VOICE_STEPS Supertonic's steps (more: better, slower).

import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { initRecorded, recordedMade, recordedName, recordedPairs, recordedSay, recordedVoice } from './recorded.js';

const KOKORO_MODEL = 'onnx-community/Kokoro-82M-v1.0-ONNX';
const KOKORO_DTYPE = process.env.OTG_VOICE_KOKORO_DTYPE || 'q8';
const SUPERTONIC_MODEL = 'onnx-community/Supertonic-TTS-ONNX';
const SUPERTONIC_STEPS = Math.max(2, Math.min(16, Number(process.env.OTG_VOICE_STEPS) || 5));
const KEPT = 800;   // (spoken lines kept: about 120 MB at most. A line that's kept comes at once, and the commentators' replies on time)

// Kokoro's English voices its makers grade C or better (kokoro-js has 28: the rest sound rough)
const KOKORO_VOICES = [
  ['am_michael', 'Michael', 'Male', 'American'], ['am_fenrir', 'Fenrir', 'Male', 'American'], ['am_puck', 'Puck', 'Male', 'American'],
  ['bm_george', 'George', 'Male', 'British'], ['bm_fable', 'Fable', 'Male', 'British'],
  ['af_heart', 'Heart', 'Female', 'American'], ['af_bella', 'Bella', 'Female', 'American'], ['af_nicole', 'Nicole', 'Female', 'American'],
  ['af_aoede', 'Aoede', 'Female', 'American'], ['af_kore', 'Kore', 'Female', 'American'], ['af_sarah', 'Sarah', 'Female', 'American'],
  ['af_alloy', 'Alloy', 'Female', 'American'], ['af_nova', 'Nova', 'Female', 'American'],
  ['bf_emma', 'Emma', 'Female', 'British'], ['bf_isabella', 'Isabella', 'Female', 'British'],
];
// (Supertonic's first four; scripts/voice-bench.js -voices looks for the six added since)
const SUPERTONIC_VOICES = [['M1', 'M1', 'Male', 'American'], ['M2', 'M2', 'Male', 'American'], ['F1', 'F1', 'Female', 'American'], ['F2', 'F2', 'Female', 'American']];

let dataDir = '';
export function initVoice(dir) { dataDir = path.join(dir, 'caddie'); initRecorded(dataDir); }
const modelsDir = () => path.join(dataDir, 'models');
const saidDir = () => path.join(dataDir, 'said');

const mods = {};
async function optional(name) {
  if (!(name in mods)) mods[name] = await import(name).catch(() => null);
  return mods[name];
}
const missing = (what) => { const e = new Error(what); e.code = 501; return e; };

// ---- the engines: each { id, name, about, needs, voices, load(), make(words, voice, speed) -> { samples, rate } }

let kokoro = null;
const kokoroEngine = {
  id: 'kokoro', name: 'Natural', about: 'Kokoro: the most natural voice, and the slower to speak', needs: ['kokoro-js', '@huggingface/transformers'], voices: KOKORO_VOICES, ready: false,
  async load() {
    const k = await optional('kokoro-js');
    if (!k) throw missing("Speaking isn't installed (kokoro-js)");
    const tf = await optional('@huggingface/transformers');
    if (tf) tf.env.cacheDir = modelsDir();
    kokoro ??= k.KokoroTTS.from_pretrained(KOKORO_MODEL, { dtype: KOKORO_DTYPE, device: 'cpu' });
    const tts = await kokoro.catch((err) => { kokoro = null; throw err; });
    this.ready = true;
    return tts;
  },
  async make(words, voice, speed) {
    const tts = await this.load();
    const a = await tts.generate(words, { voice, speed });
    return { samples: a.audio, rate: a.sampling_rate };
  },
};

// Is this a Supertonic voice's style, and not a web filter's page in its place? A style is whole 4-byte
// numbers. A page opens with a tag, in plain text: a "<" on its own proves nothing, as it's a byte the
// numbers have too (M2, F1 and F2 were turned away for one)
export function isVoiceStyle(b) {
  if (b.length < 1024 || b.length % 4) return false;
  return !/^(\xef\xbb\xbf)?\s*<[!?a-z][\t-\r\x20-\x7e]{8}/i.test(b.subarray(0, 64).toString('latin1'));
}

let supertonic = null;
const styles = {};   // (each Supertonic voice's style, read once)
const supertonicEngine = {
  id: 'supertonic', name: 'Fast', about: 'Supertonic: several times quicker to speak, nearly as natural', needs: ['@huggingface/transformers'], voices: SUPERTONIC_VOICES, ready: false,
  async load() {
    const tf = await optional('@huggingface/transformers');
    if (!tf) throw missing("Speaking isn't installed (@huggingface/transformers)");
    tf.env.cacheDir = modelsDir();
    supertonic ??= tf.pipeline('text-to-speech', SUPERTONIC_MODEL);
    const say = await supertonic.catch((err) => { supertonic = null; throw err; });
    this.ready = true;
    return say;
  },
  // (a voice's style: a small file beside the model, fetched once and kept)
  async style(voice) {
    if (styles[voice]) return styles[voice];
    const file = path.join(modelsDir(), 'supertonic-voices', `${voice}.bin`);
    if (!fs.existsSync(file)) {
      const r = await fetch(`https://huggingface.co/${SUPERTONIC_MODEL}/resolve/main/voices/${voice}.bin`, { signal: AbortSignal.timeout(60000) });
      if (!r.ok) throw new Error(`The voice ${voice} couldn't be fetched (${r.status})`);
      const b = Buffer.from(await r.arrayBuffer());
      if (!isVoiceStyle(b)) throw new Error(`The voice ${voice} couldn't be fetched (not a voice file)`);
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, b);
    }
    const b = fs.readFileSync(file);
    return (styles[voice] = new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length)));
  },
  async make(words, voice, speed) {
    const [say, style] = await Promise.all([this.load(), this.style(voice)]);
    const a = await say(words, { speaker_embeddings: style, num_inference_steps: SUPERTONIC_STEPS, speed: 1.05 * speed });
    return { samples: a.audio, rate: a.sampling_rate };
  },
};

// (recorded ahead: nothing to load or make, so the line's put together from its clips. Finished sound already)
const recordedEngine = {
  id: 'recorded', name: 'Recorded', needs: [], voices: [], ready: true, listed: false, finished: true,
  async load() {},
  async make(words, voice) { return recordedSay(voice, words); },
};

const ENGINES = { kokoro: kokoroEngine, supertonic: supertonicEngine, recorded: recordedEngine };
// (a test's own engine, in place of a real one: test/voice-test.js)
export function setVoiceEngine(id, engine) { ENGINES[id] = engine; }

// ---- which voice

const FALLBACK = 'kokoro:am_michael';
// "kokoro:am_michael" from whatever was asked for: an engine's own voice, else the default's
export function voiceId(asked) {
  const tryOne = (s) => {
    const v = String(s || '').trim();
    if (!/^[\w:-]{1,60}$/.test(v)) return '';
    const [a, b] = v.includes(':') ? v.split(':', 2) : ['kokoro', v];
    const e = ENGINES[a];
    // (an engine's listed voices - and any other Kokoro voice by name: OTG_CADDIE_VOICE has always taken them)
    if (!e) return '';
    if (e === recordedEngine) return recordedVoice(b) ? `${a}:${b}` : '';
    if (e.voices.some((x) => x[0] === b) || (a === 'kokoro' && /^[ab][fm]_[a-z]+$/.test(b))) return `${a}:${b}`;
    return '';
  };
  return tryOne(asked) || tryOne(process.env.OTG_CADDIE_VOICE) || FALLBACK;
}

// What there is to choose from: the game's voice pickers
export async function voiceList() {
  const engines = [];
  const voices = [];
  for (const e of Object.values(ENGINES)) {
    if (e.listed === false) continue;
    const installed = (await Promise.all((e.needs || []).map(optional))).every(Boolean);
    engines.push({ id: e.id, name: e.name, about: e.about, installed, ready: !!e.ready });
    if (!installed) continue;
    for (const [v, name, gender, accent] of e.voices) voices.push({ id: `${e.id}:${v}`, engine: e.id, name, gender, accent, label: `${name} (${accent} ${gender.toLowerCase()}, ${e.name.toLowerCase()})` });
  }
  return { engines, voices, voice: voiceId(''), pairs: recordedPairs() };
}

// A voice's own name, for the commentators to call each other by ('' for one without a real one: M1, F2)
export function voiceName(asked) {
  const [e, v] = voiceId(asked).split(':');
  if (e === 'recorded') return recordedName(v);
  const name = ENGINES[e]?.voices.find((x) => x[0] === v)?.[1] || '';
  return /^[A-Z][a-z]+$/.test(name) ? name : '';
}
export const voiceReady = (voice) => !!ENGINES[voiceId(voice).split(':')[0]]?.ready;
// A voice's engine loaded ahead of its first words (the first time, its download: a minute or more)
export function voiceWarm(voice) {
  const [e, v] = voiceId(voice).split(':');
  const engine = ENGINES[e];
  if (!engine.ready) Promise.resolve().then(() => engine.load()).then(() => engine.style?.(v)).catch((err) => console.log(`The voice couldn't load: ${err.message}`));
  return engine.ready;
}

// ---- say

// (a 16-bit mono WAV, its 44-byte header first: the game reads it as that)
function wav(samples, rate) {
  const b = Buffer.alloc(44 + samples.length * 2);
  b.write('RIFF', 0, 'latin1'); b.writeUInt32LE(36 + samples.length * 2, 4); b.write('WAVEfmt ', 8, 'latin1');
  b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(rate, 24); b.writeUInt32LE(rate * 2, 28);
  b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36, 'latin1'); b.writeUInt32LE(samples.length * 2, 40);
  for (let i = 0; i < samples.length; i++) b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, samples[i])) * 32767), 44 + i * 2);
  return b;
}

// A commentator's line made ready to answer or be answered: the engines leave about a third of a second of
// silence before the words and half a second after, which put a second between one voice and the other. All
// but a breath of it taken off, and every line brought to the same loudness, whichever voice says it
// (measured over the speech alone, not its pauses; never turned up so far that it clips)
const LOUD = 0.1, QUIET = 0.02;   // (-20 dB; and what counts as silence, against the line's loudest)
export function tidy(samples, rate) {
  const step = Math.max(1, Math.round(rate / 100));
  const level = [];
  for (let i = 0; i < samples.length; i += step) {
    let s = 0;
    const end = Math.min(samples.length, i + step);
    for (let j = i; j < end; j++) s += samples[j] * samples[j];
    level.push(Math.sqrt(s / (end - i)));
  }
  const floor = level.reduce((a, b) => Math.max(a, b), 0) * QUIET;
  if (!(floor > 0)) return samples;
  const first = level.findIndex((x) => x > floor);
  const last = level.findLastIndex((x) => x > floor);
  const from = Math.max(0, first * step - Math.round(rate * 0.03));
  const to = Math.min(samples.length, (last + 1) * step + Math.round(rate * 0.08));
  const out = Float32Array.from(samples.slice(from, to));
  const speech = level.filter((x) => x > floor);
  const rms = Math.sqrt(speech.reduce((a, x) => a + x * x, 0) / speech.length);
  const peak = out.reduce((a, x) => Math.max(a, Math.abs(x)), 0);
  const gain = Math.min(LOUD / rms, 0.97 / peak);
  // (faded in and out over the breath left at each end: no click where it was cut)
  const fadeIn = Math.min(out.length, Math.round(rate * 0.01)), fadeOut = Math.min(out.length, Math.round(rate * 0.05));
  for (let i = 0; i < out.length; i++) out[i] *= gain * Math.min(1, i / fadeIn, (out.length - 1 - i) / fadeOut);
  return out;
}

// (the oldest of what's been said cleared out, past the few hundred kept)
function prune() {
  try {
    const all = fs.readdirSync(saidDir()).filter((f) => f.endsWith('.wav')).map((f) => ({ f, t: fs.statSync(path.join(saidDir(), f)).mtimeMs }));
    if (all.length <= KEPT) return;
    all.sort((a, b) => a.t - b.t);
    for (const x of all.slice(0, all.length - KEPT)) fs.rmSync(path.join(saidDir(), x.f), { force: true });
  } catch { /* (nothing kept yet) */ }
}

// Written short, said in full: "27 yd" is "27 yards" (a voice reads "yd" as "Y D"). Only after a number,
// so a word that happens to be spelled the same is left alone
const UNITS = [
  [/yds?/, 'yard', 'yards'], [/ft/, 'foot', 'feet'], [/mph/, 'mile an hour', 'miles an hour'],
  [/km\/h|kph/, 'kilometre an hour', 'kilometres an hour'], [/m\/s/, 'metre a second', 'metres a second'], [/cm/, 'centimetre', 'centimetres'],
  [/m/, 'metre', 'metres'], [/°/, 'degree', 'degrees'], [/%/, 'percent', 'percent'],
];
export function speakable(text) {
  let s = String(text || '');
  for (const [re, one, many] of UNITS)
    s = s.replace(new RegExp(`(\\d+(?:\\.\\d+)?)\\s?(?:${re.source})(?![\\w/])`, 'g'), (_, n) => `${n} ${Number(n) === 1 ? one : many}`);
  return s;
}

let line = Promise.resolve();   // (one thing made at a time: two at once each take twice as long)
let made = 0;
// (trim: a commentator's line, tidied as above. The caddie's are left: it strings its sentences together, and
// the silence between them is its pauses)
export function voiceSay({ text, voice, speed, trim } = {}) {
  const asked = String(text || '').trim();
  if (!asked) { const e = new Error('Nothing to say'); e.code = 400; throw e; }
  const id = voiceId(voice);
  const [e, v] = id.split(':');
  const { finished } = ENGINES[e];
  const words = finished ? asked : speakable(asked).slice(0, 800);
  const pace = Math.max(0.7, Math.min(1.4, Number(speed) || 1));
  const as = finished ? `|${recordedMade(v)}` : trim ? '|trim1' : '';
  const file = path.join(saidDir(), `${crypto.createHash('sha1').update(`${id}|${pace}|${words}${as}`).digest('hex').slice(0, 24)}.wav`);
  const run = async () => {
    const t0 = Date.now();
    if (fs.existsSync(file)) {
      const b = fs.readFileSync(file);
      if (b.length > 44) {
        const now = new Date();
        fs.utimesSync(file, now, now);   // (said again: kept longer)
        const rate = b.readUInt32LE(24);
        return { file, rate, seconds: (b.length - 44) / 2 / rate, voice: id, kept: true, ms: Date.now() - t0 };
      }
    }
    const { samples: raw, rate } = await ENGINES[e].make(words, v, pace);
    if (!raw?.length) throw new Error('The voice made no sound');
    const samples = trim && !finished ? tidy(raw, rate) : raw;
    fs.mkdirSync(saidDir(), { recursive: true });
    // (written whole under another name first: the game never reads half a file)
    fs.writeFileSync(`${file}.part`, wav(samples, rate));
    fs.renameSync(`${file}.part`, file);
    if (++made % 50 === 1) prune();
    return { file, rate, seconds: samples.length / rate, voice: id, kept: false, ms: Date.now() - t0 };
  };
  const p = line.then(run, run);
  line = p.catch(() => {});
  return p;
}
