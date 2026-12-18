// The commentators' lines for the video's shots, with the game's own lines and voices
// (lib/commentary.js, lib/voice.js): node commentary.mjs <events.json> <outdir>
// events.json: [{ name, event, facts, mood, count, seed }] -> <outdir>/<name>_<i>.wav and <outdir>/<name>.json
// ([{ file, at, who, text, gap, seconds }] in order: when each is said is placed by mix.py).
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const { commentaryScript } = await import(pathToFileURL(path.join(ROOT, 'lib', 'commentary.js')));
const { initVoice, voiceSay } = await import(pathToFileURL(path.join(ROOT, 'lib', 'voice.js')));
initVoice(path.join(ROOT, 'data'));

const [eventsFile, out] = process.argv.slice(2);
fs.mkdirSync(out, { recursive: true });
// (a seeded random: the same lines each run)
const seeded = (s) => () => ((s = (s * 1664525 + 1013904223) >>> 0) / 4294967296);
for (const ev of JSON.parse(fs.readFileSync(eventsFile, 'utf8'))) {
  const { lines, crowd } = commentaryScript({ event: ev.event, round: ev.round || 'video', id: ev.name, mood: ev.mood || 'serious',
    count: ev.count || 2, level: 'all', facts: ev.facts, metric: false, name: ev.player || '', random: seeded(ev.seed || 1) });
  const said = [];
  for (const [i, l] of lines.entries()) {
    const r = await voiceSay({ text: l.text, voice: l.voice, speed: l.speed });
    const file = path.join(out, `${ev.name}_${i}.wav`);
    fs.copyFileSync(r.file, file);
    said.push({ file: path.basename(file), at: l.at, who: l.who, text: l.text, gap: l.gap, seconds: r.seconds });
    console.log(ev.name, l.at, l.who ? 'A' : 'L', r.seconds.toFixed(2), l.text);
  }
  fs.writeFileSync(path.join(out, `${ev.name}.json`), JSON.stringify({ lines: said, crowd }, null, 1));
  if (crowd?.length) console.log(ev.name, 'crowd', JSON.stringify(crowd));
}
