// The voice engines timed on this computer (lib/voice.js): how long each takes before its first words,
// and how fast it speaks against how long the words take to hear - with a sample of each to listen to
// in data/caddie/bench. Run it with the game open on a course: that's when the voice is made.
//   node scripts/voice-bench.js              Kokoro (q8, fp16, fp32) and Supertonic (2, 5, 8 steps)
//   node scripts/voice-bench.js -quick       Kokoro q8 and Supertonic at 5 steps only
//   node scripts/voice-bench.js -voices      which Supertonic voices there are to fetch
// Each model is fetched from Hugging Face the first time (about 0.9 GB for all of them).

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const data = path.join(process.env.OTG_DATA_DIR || path.join(root, 'data'), 'caddie');
const out = path.join(data, 'bench');
const quick = process.argv.includes('-quick');

// (what the game sends: an answer's short first piece, then its sentences)
const LINES = [
  'A hundred and fifty-two to the pin,',
  'playing a hundred and sixty with the wind into you off the left.',
  "It's a smooth seven iron: land it on the front and let it release.",
  "Oh, that's found the water short and right of the green.",
];

const SUPERTONIC = 'onnx-community/Supertonic-TTS-ONNX';
const voiceUrl = (v) => `https://huggingface.co/${SUPERTONIC}/resolve/main/voices/${v}.bin`;

if (process.argv.includes('-voices')) {
  for (const v of ['M1', 'M2', 'M3', 'M4', 'M5', 'F1', 'F2', 'F3', 'F4', 'F5']) {
    const r = await fetch(voiceUrl(v), { method: 'HEAD', redirect: 'follow' }).catch((err) => ({ status: err.message }));
    console.log(`${v}: ${r.status === 200 ? 'there' : `not there (${r.status})`}`);
  }
  process.exit(0);
}

function wav(samples, rate) {
  const b = Buffer.alloc(44 + samples.length * 2);
  b.write('RIFF', 0, 'latin1'); b.writeUInt32LE(36 + samples.length * 2, 4); b.write('WAVEfmt ', 8, 'latin1');
  b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(rate, 24); b.writeUInt32LE(rate * 2, 28);
  b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36, 'latin1'); b.writeUInt32LE(samples.length * 2, 40);
  for (let i = 0; i < samples.length; i++) b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, samples[i])) * 32767), 44 + i * 2);
  return b;
}

const rows = [];
// One engine: loaded, warmed with a line that isn't counted, then the lines twice (the better kept)
async function time(name, load) {
  try {
    const t0 = Date.now();
    const make = await load();
    const loadS = (Date.now() - t0) / 1000;
    await make('Warming up the voice.');
    let best = null;
    for (let pass = 0; pass < 2; pass++) {
      let first = 0, work = 0, heard = 0;
      const all = [];
      for (const [i, words] of LINES.entries()) {
        const t = Date.now();
        const a = await make(words);
        const ms = Date.now() - t;
        if (i === 0) first = ms;
        work += ms; heard += a.audio.length / a.sampling_rate * 1000;
        all.push(a);
      }
      if (!best || work < best.work) best = { first, work, heard, all };
    }
    const rate = best.all[0].sampling_rate;
    const gap = new Float32Array(Math.round(rate * 0.25));
    const joined = Float32Array.from(best.all.flatMap((a) => [...a.audio, ...gap]));
    fs.mkdirSync(out, { recursive: true });
    fs.writeFileSync(path.join(out, `${name.replace(/[^\w.-]+/g, '-')}.wav`), wav(joined, rate));
    rows.push({ voice: name, 'loads in (s)': loadS.toFixed(1), 'first words after (s)': (best.first / 1000).toFixed(2), 'times faster than heard': (best.heard / best.work).toFixed(1) });
    console.log(`${name}: first words after ${(best.first / 1000).toFixed(2)} s, ${(best.heard / best.work).toFixed(1)} times faster than it's heard`);
  } catch (err) {
    rows.push({ voice: name, 'loads in (s)': '-', 'first words after (s)': '-', 'times faster than heard': `failed: ${err.message.slice(0, 80)}` });
    console.log(`${name}: failed (${err.message})`);
  }
}

const tf = await import('@huggingface/transformers');
tf.env.cacheDir = path.join(data, 'models');
const { KokoroTTS } = await import('kokoro-js');

for (const dtype of quick ? ['q8'] : ['q8', 'fp16', 'fp32']) {
  await time(`kokoro ${dtype} (am_michael)`, async () => {
    const tts = await KokoroTTS.from_pretrained('onnx-community/Kokoro-82M-v1.0-ONNX', { dtype, device: 'cpu' });
    return (words) => tts.generate(words, { voice: 'am_michael' });
  });
}
let say = null;
for (const steps of quick ? [5] : [2, 5, 8]) {
  await time(`supertonic ${steps} steps (M1)`, async () => {
    say ??= await tf.pipeline('text-to-speech', SUPERTONIC);
    const r = await fetch(voiceUrl('M1'));
    if (!r.ok) throw new Error(`its voice couldn't be fetched (${r.status})`);
    const style = new Float32Array(await r.arrayBuffer());
    return (words) => say(words, { speaker_embeddings: style, num_inference_steps: steps, speed: 1.05 });
  });
}

const cpu = os.cpus();
console.log(`\n${cpu[0]?.model?.trim()}, ${cpu.length} threads, ${Math.round(os.totalmem() / 2 ** 30)} GB`);
console.table(rows);
console.log(`Samples to listen to: ${out}`);
