// The caddie's voice (the Unreal game's: FOTGRoundCaddieTalk). The game works out the numbers - the
// club, what the shot plays, every club flown from the ball - and sends them with the player's
// question; here they're put into words, heard and spoken:
//   ask   the question and the situation to Claude (the Anthropic API), a short spoken answer back.
//         On the driving range with the swing coach on (role "coach": the game's OTGRoundCoach.cpp),
//         Claude answers as a swing coach instead, from the game's read of each shot (face, path,
//         strike, the faults costing most), and may be shown four pictures of the swing.
//         No credentials, or the SDK not installed: a model on this computer instead (Ollama, if
//         it's running), and failing that the game's own plain wording.
//   hear  a recording (16 kHz mono WAV, written by the game) to text, on this computer (Whisper,
//         @huggingface/transformers), and whether it began "Hey Caddie".
//   say   the answer to a WAV the game plays, on this computer, in the voice the player picked
//         (lib/voice.js: Kokoro or the quicker Supertonic).
// The three packages ship with the game (scripts/package-win.ps1, scripts/helper-deps.js); in a
// checkout they come with npm install (the speech two as optional dependencies)
// (the two speech models, about 170 MB, are fetched from Hugging Face the first time each is used,
// into <data>/caddie/models). Credentials: `ant auth login`, or the ANTHROPIC_API_KEY environment
// variable - never kept in the project. OTG_CADDIE_MODEL picks another Claude model, OTG_CADDIE_VOICE
// the voice when the game names none; OTG_CADDIE_LOCAL_MODEL picks the local model, run on the processor unless
// OTG_CADDIE_LOCAL_GPU=1.

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { initVoice, voiceSay, voiceWarm, voiceReady, voiceId, voiceList } from './voice.js';

// (Haiku: the quickest answer, and plenty for putting numbers the game has worked out into words)
const MODEL = process.env.OTG_CADDIE_MODEL || 'claude-haiku-5-5';
const HEAR_MODEL = 'onnx-community/whisper-base.en';
export const INSTALL = 'run the Big Splash Golf installer again to repair it';

const SYSTEM = `You are the player's caddie in Big Splash Golf, a golf simulator. The player hits real shots into a launch monitor and talks to you out loud between them; what you write is spoken to them by a text-to-speech voice, and shown as a line of text on the screen.

Each message from the player comes with the situation the game has worked out for the shot in front of them: the hole, the lie, the wind, the club it recommends and why, what every club in their bag is expected to do from where the ball lies, how far they hit each club, and how they're striking it today. Those numbers come from the game's own physics and the player's own recorded shots, so trust them and use them as given. Don't do your own distance arithmetic or invent numbers that aren't there; if the player asks for something the situation doesn't include, say you don't have that and offer what you do have.

How to talk:
- Like an experienced caddie walking alongside them: calm, direct, on their side. A recommendation first, then the one or two reasons that matter. Usually one to three short sentences.
- It will be heard, not read: plain sentences, no lists, no symbols, no markdown. Say numbers the way a person would ("one fifty-eight", "about six yards left"), in the units the situation gives.
- If they push back or ask "what about the six iron?", look at what that club does from here and give them an honest answer, including agreeing with them when their idea is fine.
- If their strike is off today, work with it without making a thing of it.
- Small talk and questions about their round are welcome; keep it brief and get back to the shot when there's one to hit.
- The recording is transcribed by software, so a question may arrive slightly garbled. Answer what they most likely meant; if you really can't tell, ask them to say it again.`;

const COACH_SYSTEM = `You are the player's swing coach in Big Splash Golf, a golf simulator. The player is on the driving range hitting real shots into a launch monitor, and talks to you between shots; what you write is spoken to them by a text-to-speech voice and shown on screen.

Each message comes with what the game has worked out from their shots with the club in hand: each shot read by the ball-flight laws (where the face pointed and where the club travelled at impact, the face against the path, the strike), the club's shots taken together, and the faults ranked by how many yards they cost, each with what's seen, why it happens, a cue, and the drills the game can grade. Trust those numbers and use them as given; don't invent any. When face and path were "worked out from the ball's start and curve" rather than measured, say so if it matters - it's a good estimate, not a measurement.

How to coach:
- One thing at a time: the costliest fault the game is sure of, unless the player asks about something else. Say what the ball is doing, then why in plain cause and effect (the ball starts mostly where the face points; it curves away from the path, toward the face), then what to do.
- Give a cue about the ball, the club or the target, not about body parts: "send the club out toward right field", "start it through the gate", not "rotate your hips". That's what learning research favours.
- When you suggest a drill, prefer one of the game's own (drillsInTheGame): the player can pick it from the Drill menu and the game will grade every ball. Say which one by name.
- Use their history when it's there: earlier sessions with this club, skills test scores, how they've done on the course. Praise real progress plainly.
- If they say it hurts, tell them to stop and see a professional; don't coach through pain.
- If pictures of the swing come with the message (address, top of the backswing, impact, finish, from a single camera), describe only what you can clearly see, say the camera angle limits what one view shows, and tie what you see to the numbers. Never guess at what isn't visible.
- It will be heard, not read: plain sentences, no lists, no symbols, no markdown, usually three to five sentences. Numbers said the way a person would.
- The recording is transcribed by software, so a question may arrive slightly garbled: answer what they most likely meant.`;

let dataDir = '';
export function initCaddie(dir) { dataDir = path.join(dir, 'caddie'); initVoice(dir); }
const modelsDir = () => path.join(dataDir, 'models');

// (a package that may not be installed: null then, and remembered)
const mods = {};
async function optional(name) {
  if (!(name in mods)) mods[name] = await import(name).catch(() => null);
  return mods[name];
}

// ---- ask
// Who answers: Claude when it can (the SDK installed, credentials there), else a model running on
// this computer (Ollama, if it's running with a model pulled: free, nothing leaves the computer, slower
// and plainer), else the game's own words. OTG_CADDIE_BRAIN=claude or local keeps it to the one.

const BRAIN = (process.env.OTG_CADDIE_BRAIN || 'auto').toLowerCase();
const LOCAL_URL = (process.env.OTG_CADDIE_LOCAL_URL || 'http://127.0.0.1:11434').replace(/\/+$/, '');
// (the local model: this one, else the first of these that's been pulled, else whichever is there)
const LOCAL_MODEL = process.env.OTG_CADDIE_LOCAL_MODEL || '';
// The model this computer gets, chosen from its processor and memory - it runs on the processor (below),
// so the graphics card doesn't come into it. Gemma 4 E4B gives the better advice and answers in a few
// seconds on 12 or more threads with the game running (about 10 s with the game, 3 s without, on 20);
// on less, E2B: twice as quick, and plainer. Measured on an i7-12700K, December 2026
const PC = { threads: os.availableParallelism?.() || os.cpus().length, memGB: Math.round(os.totalmem() / 2 ** 30) };
const PC_MODEL = PC.threads >= 12 && PC.memGB >= 16
  ? { name: 'gemma4:e4b-it-qat', gb: 6.1, why: `${PC.threads} processor threads and ${PC.memGB} GB of memory: room for the larger model, which gives the better advice` }
  : { name: 'gemma4:e2b-it-qat', gb: 4.3, why: `${PC.threads} processor threads and ${PC.memGB} GB of memory: the smaller model, which answers quicker on this computer` };
// (whichever of these is pulled: this computer's first)
const LOCAL_LIKED = [...new Set([PC_MODEL.name, 'gemma4:e4b-it-qat', 'gemma4:e2b-it-qat', 'gemma4', 'llama3.2', 'gemma3', 'qwen2.5', 'phi4-mini', 'mistral'])];
// (on the processor, not the graphics card: on the course the game keeps the card near flat out and a
// model there gets only slivers of it - a 45 s answer that takes 1 s on the processor. A small model
// is quick enough there. OTG_CADDIE_LOCAL_GPU=1 puts it back on the card, for a large model.)
const LOCAL_OPTIONS = /^(1|true|yes)$/i.test(process.env.OTG_CADDIE_LOCAL_GPU || '') ? {} : { num_gpu: 0 };

let client = null;
let claudeOffUntil = 0;      // (no credentials: not tried again for a minute)
let claudeWhy = '';
let claudeAnswered = false;  // (it has, since the helper started: the credentials may be a profile's, seen only by its answering)
let localOffUntil = 0;       // (Ollama not running: not looked for again for half a minute)
let localWhy = '';
let localModel = '';
let localSeen = 0;           // (when it last answered: not looked for again for a few minutes)
let talk = { round: '', turns: [] };   // (this round's last few exchanges: "what about the six?")

function plainAnswer(situation) {
  return (situation && typeof situation.plain === 'string' && situation.plain) || "I've nothing for this one.";
}
const tidy = (s) => String(s || '').replace(/<think>[\s\S]*?<\/think>/g, ' ').replace(/[*_#`]/g, '').replace(/\s+/g, ' ').trim();

// Claude's answer: { text, model }, or { why } it couldn't be asked
async function askClaude(messages, system = SYSTEM) {
  if (Date.now() < claudeOffUntil) return { why: claudeWhy };
  const sdk = await optional('@anthropic-ai/sdk');
  if (!sdk) return { why: "The game's Claude connection is missing (run the installer again to repair it)" };
  const Anthropic = sdk.default;
  const off = (why, ms = 60000) => { claudeWhy = why; claudeOffUntil = Date.now() + ms; return { why }; };
  try {
    // (credentials from the environment: ANTHROPIC_API_KEY, or an `ant auth login` profile)
    client ??= new Anthropic();
    // (a refused request is run again on the model the API picks: server-side fallback, on the
    // models that have it)
    const fallback = /^claude-(opus-5|sonnet-5-5|fable-5-[12])/.test(MODEL);
    const response = await client.beta.messages.create({
      model: MODEL,
      max_tokens: 2000,
      output_config: { effort: 'low' },   // (a quick spoken answer: the numbers are already worked out)
      system,
      messages,
      ...(fallback ? { betas: ['server-side-fallback-2026-07-01'], fallbacks: 'default' } : {}),
    });
    if (response.stop_reason === 'refusal') return { why: 'The model declined to answer' };
    const text = tidy(response.content.filter((b) => b.type === 'text').map((b) => b.text).join(' '));
    if (text) claudeAnswered = true;
    return text ? { text, model: response.model } : { why: 'The model gave no answer' };
  } catch (err) {
    if (err instanceof Anthropic.AuthenticationError || err instanceof Anthropic.PermissionDeniedError) { client = null; return off('Claude: the credentials were refused (run `ant auth login`, or set ANTHROPIC_API_KEY)'); }
    if (err instanceof Anthropic.NotFoundError) return off(`Claude: no model called ${MODEL} for this account`);
    if (err instanceof Anthropic.RateLimitError) return off('Claude: rate limited for now', 15000);
    if (err instanceof Anthropic.APIConnectionError) return off("Claude: couldn't reach the API", 15000);
    if (err instanceof Anthropic.APIError) return { why: `Claude: ${err.status || ''} ${err.message}` };
    // (no credentials at all: the client says so as it's made, or on its first request)
    client = null;
    return off(`Claude isn't set up: ${err.message} (run \`ant auth login\`, or set ANTHROPIC_API_KEY)`);
  }
}

// The local model to use (Ollama's list of what's been pulled), '' with none
async function findLocal() {
  // (making a voice holds this process up for a second or two, long enough for a look at a model that's
  // there to time out - so one that's answered lately is simply asked)
  if (localModel && Date.now() < localSeen + 300000) return localModel;
  if (Date.now() < localOffUntil) return '';
  const off = (why) => { localWhy = why; localOffUntil = Date.now() + 30000; localModel = ''; return ''; };
  try {
    const r = await fetch(`${LOCAL_URL}/api/tags`, { signal: AbortSignal.timeout(4000) });
    if (!r.ok) return off(`The local model server answered ${r.status}`);
    const names = ((await r.json()).models || []).map((m) => String(m.name || '')).filter(Boolean);
    if (!names.length) return off(`Ollama is running but has no model (ollama pull ${LOCAL_PULL})`);
    const has = (want) => names.find((n) => n === want || n.split(':')[0] === want);
    if (LOCAL_MODEL) { localModel = has(LOCAL_MODEL) || ''; return localModel || off(`Ollama has no model called ${LOCAL_MODEL} (ollama pull ${LOCAL_MODEL})`); }
    localModel = LOCAL_LIKED.map(has).find(Boolean) || names[0];
    localSeen = Date.now();
    return localModel;
  } catch { return off(`No local model: Ollama isn't running at ${LOCAL_URL}`); }
}

// The local model's answer: { text, model }, or { why }
// (temperature: livelier for the commentators; waitMs: given up on after that, so a late answer doesn't hold up the next)
async function askLocal(messages, system = SYSTEM, { temperature = 0.4, waitMs = 45000 } = {}) {
  const model = await findLocal();
  if (!model) return { why: localWhy };
  try {
    const r = await fetch(`${LOCAL_URL}/api/chat`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      // (kept loaded between questions; a short answer: it's spoken; no thinking first - a model
      // like gemma4 otherwise spends the whole answer's length thinking and says nothing)
      body: JSON.stringify({ model, stream: false, think: false, keep_alive: '30m', options: { ...LOCAL_OPTIONS, temperature, num_predict: 220 }, messages: [{ role: 'system', content: system }, ...messages.map(textOnly)] }),
      signal: AbortSignal.timeout(Math.max(1, Math.round(waitMs))),
    });
    if (!r.ok) localSeen = 0;
    if (!r.ok) return { why: `The local model answered ${r.status}: ${(await r.text()).slice(0, 160)}` };
    const j = await r.json();
    localSeen = Date.now();
    const text = tidy(j?.message?.content);
    // (where its time went, in the helper's log: reading the question, then writing the answer)
    const s = (ns) => ((ns || 0) / 1e9).toFixed(1);
    console.log(`Caddie (${model}): read ${j?.prompt_eval_count ?? '?'} tokens in ${s(j?.prompt_eval_duration)} s (${j?.prompt_eval_cached_count ?? 0} already read), wrote ${j?.eval_count ?? '?'} in ${s(j?.eval_duration)} s${j?.load_duration > 1e9 ? `, loading ${s(j.load_duration)} s` : ''}`);
    return text ? { text, model } : { why: 'The local model gave no answer' };
  } catch (err) { if (err.name !== 'TimeoutError') localSeen = 0; return { why: `The local model didn't answer (${err.name === 'TimeoutError' ? 'too slow' : err.message})` }; }
}

// The local model downloaded (Ollama's own pull: this computer's model, 4 to 6 GB), its progress kept for the
// game's setup page
const LOCAL_PULL = PC_MODEL.name;
let pull = { state: 'idle', model: '', frac: 0, message: '' };
export function caddiePull(model) {
  const name = String(model || LOCAL_MODEL || LOCAL_PULL);
  if (!/^[\w.:\/-]{1,80}$/.test(name)) { const e = new Error('Not a model name'); e.code = 400; throw e; }
  if (pull.state === 'run') return pull;
  pull = { state: 'run', model: name, frac: 0, message: 'Starting' };
  (async () => {
    try {
      const r = await fetch(`${LOCAL_URL}/api/pull`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ model: name, name, stream: true }) });
      if (!r.ok) throw new Error(`Ollama answered ${r.status}: ${(await r.text()).slice(0, 160)}`);
      // (a line of JSON for each step: { status, total, completed } - or { error })
      const dec = new TextDecoder();
      let buf = '';
      for await (const chunk of r.body) {
        buf += dec.decode(chunk, { stream: true });
        let nl;
        while ((nl = buf.indexOf('\n')) >= 0) {
          const line = buf.slice(0, nl).trim();
          buf = buf.slice(nl + 1);
          if (!line) continue;
          const j = JSON.parse(line);
          if (j.error) throw new Error(j.error);
          if (j.total > 0) pull.frac = Math.max(pull.frac, Math.min(1, (j.completed || 0) / j.total));
          pull.message = String(j.status || '');
        }
      }
      pull = { state: 'done', model: name, frac: 1, message: 'Downloaded' };
      localOffUntil = 0;
    } catch (err) {
      pull = { state: 'failed', model: name, frac: pull.frac, message: /fetch failed|ECONNREFUSED/i.test(String(err.message)) ? "Ollama isn't running: start it, then try again" : err.message };
    }
  })();
  return pull;
}

// (a message's words only: for a model that can't be shown pictures)
function textOnly(m) {
  if (typeof m.content === 'string') return m;
  const text = m.content.filter((b) => b.type === 'text').map((b) => b.text).join('\n');
  const pictures = m.content.some((b) => b.type === 'image');
  return { role: m.role, content: pictures ? `${text}\n\n(Pictures of the swing came with this, but you can't be shown them: say so, and coach from the numbers.)` : text };
}

// The swing's pictures the game wrote for the coach (Saved/Coach/Look/*.jpg): only those, at most four,
// none over 3 MB - as image blocks for Claude
function swingPictures(frames) {
  if (!Array.isArray(frames)) return [];
  const out = [];
  for (const f of frames.slice(0, 4)) {
    const file = path.resolve(String(f || ''));
    const parts = file.split(path.sep).map((x) => x.toLowerCase());
    const n = parts.length;
    if (n < 3 || parts[n - 3] !== 'coach' || parts[n - 2] !== 'look' || !/\.jpe?g$/i.test(file)) continue;
    try {
      const st = fs.statSync(file);
      if (!st.isFile() || st.size > 3 * 1024 * 1024) continue;
      out.push({ type: 'image', source: { type: 'base64', media_type: 'image/jpeg', data: fs.readFileSync(file).toString('base64') } });
    } catch { /* (gone: left out) */ }
  }
  return out;
}

// The facts cut down for a model on this computer: it reads every word of them again each shot (a
// Gemma model can't keep what it read of the last question), and with the game running each hundred
// words is most of a second. Every club's full swing from here keeps the pick, the nearly-as-good one
// and the two either side; their stock distances go (the swings from here say it). Claude gets all of it
function leanFacts(facts) {
  const out = { ...facts };
  const every = facts?.everyClubAFullSwingFromHere;
  if (Array.isArray(every) && every.length > 5) {
    const keep = new Set([facts?.recommended?.club, facts?.recommended?.nearlyAsGood].filter(Boolean));
    const at = every.findIndex((c) => c?.club === facts?.recommended?.club);
    out.everyClubAFullSwingFromHere = every.filter((c, i) => keep.has(c?.club) || (at >= 0 && Math.abs(i - at) <= 2));
  }
  if (Array.isArray(out.everyClubAFullSwingFromHere) && out.everyClubAFullSwingFromHere.length) delete out.theirStockDistances;
  return out;
}

const talks = {};   // (each role's conversation: the caddie's on the course, the coach's on the range)
export async function caddieAsk({ question, situation, brain, role }) {
  const q = String(question || '').trim().slice(0, 600);
  if (!q) return { text: '', source: 'none' };
  const coach = role === 'coach';
  const system = coach ? COACH_SYSTEM : SYSTEM;
  const round = String(situation?.round || '');
  if (coach) { if (talks.coach?.round !== round) talks.coach = { round, turns: [] }; }
  else if (round !== talk.round) talk = { round, turns: [] };
  const conv = coach ? talks.coach : talk;
  const { plain: _unused, frames, ...facts } = situation || {};
  const pictures = coach ? swingPictures(frames) : [];
  // (the facts packed tight: a local model reads every character of them again each shot - laid out one
  // to a line they were the most of what it read, and of its wait, with the game running)
  const say = (f) => `The situation, from the game:\n${JSON.stringify(f)}\n\nThe player says: "${q}"`;
  const words = say(facts);
  const messages = [
    ...conv.turns,
    { role: 'user', content: pictures.length ? [...pictures, { type: 'text', text: words }] : words },
  ];
  const localMessages = coach ? messages : [...conv.turns, { role: 'user', content: say(leanFacts(facts)) }];
  const whys = [];
  const want = ['auto', 'claude', 'local', 'plain'].includes(brain) ? brain : BRAIN;
  for (const [source, ask] of [['claude', askClaude], ['local', askLocal]]) {
    if (want !== 'auto' && want !== source) continue;
    const t0 = Date.now();
    let a = await ask(source === 'local' ? localMessages : messages, system);
    // (the pictures refused - a model without vision: asked again with the words alone)
    if (!a.text && pictures.length && source === 'claude' && !/rate limited|reach the API|credentials|isn't set up/.test(a.why || '')) a = await ask(messages.map((m, i) => (i === messages.length - 1 ? textOnly(m) : m)), system);
    if (!a.text) { whys.push(a.why); continue; }
    // (kept as the words only: the next question brings its own situation)
    conv.turns.push({ role: 'user', content: `The player says: "${q}"` }, { role: 'assistant', content: a.text });
    if (conv.turns.length > 12) conv.turns.splice(0, conv.turns.length - 12);
    return { text: a.text, source, model: a.model, ms: Date.now() - t0, pictures: pictures.length };
  }
  return { text: plainAnswer(situation), source: 'numbers', why: whys.filter(Boolean).join('; ') };
}

// Whether Claude is who'd be asked next (as far as can be told without asking)
export function claudeNext(brain) {
  const want = ['auto', 'claude', 'local', 'plain'].includes(brain) ? brain : BRAIN;
  return (want === 'auto' || want === 'claude') && Date.now() >= claudeOffUntil && (claudeAnswered || !!(process.env.ANTHROPIC_API_KEY || process.env.ANTHROPIC_AUTH_TOKEN));
}

// Something written by whoever answers the caddie's questions - Claude, else a model on this computer -
// for another part of the game (the commentators' lines of the moment, lib/commentary.js):
// { text, source, model, ms }, or { why } nobody wrote it ("plain": nobody's asked)
// (lively: for the commentators, who shouldn't say the same thing twice; waitMs: how long it's any use)
// (local: the words for a model on this computer, if they're to be others)
export async function caddieWrite({ system, user, local, brain, waitMs, lively } = {}) {
  const want = ['auto', 'claude', 'local', 'plain'].includes(brain) ? brain : BRAIN;
  const whys = [];
  for (const [source, ask] of [['claude', askClaude], ['local', askLocal]]) {
    if (want !== 'auto' && want !== source) continue;
    const t0 = Date.now();
    const words = source === 'local' && local ? local : { system, user };
    const a = await ask([{ role: 'user', content: String(words.user || '') }], String(words.system || ''), { ...(lively ? { temperature: 0.9 } : {}), ...(waitMs > 0 ? { waitMs } : {}) });
    if (a.text) return { text: a.text, source, model: a.model, ms: Date.now() - t0 };
    whys.push(a.why);
  }
  return { why: whys.filter(Boolean).join('; ') || 'No model is asked' };
}

// ---- hear

// A 16-bit PCM WAV's samples (mono, or its first channel) and rate
function readWav(file) {
  const b = fs.readFileSync(file);
  if (b.length < 44 || b.toString('latin1', 0, 4) !== 'RIFF' || b.toString('latin1', 8, 12) !== 'WAVE') throw new Error('Not a WAV file');
  let at = 12, rate = 16000, channels = 1, bits = 16;
  while (at + 8 <= b.length) {
    const id = b.toString('latin1', at, at + 4), size = b.readUInt32LE(at + 4);
    if (id === 'fmt ') { channels = b.readUInt16LE(at + 10); rate = b.readUInt32LE(at + 12); bits = b.readUInt16LE(at + 22); }
    if (id === 'data') {
      if (bits !== 16) throw new Error('Not 16-bit');
      const n = Math.floor(Math.min(size, b.length - at - 8) / (2 * channels));
      const out = new Float32Array(n);
      for (let i = 0; i < n; i++) out[i] = b.readInt16LE(at + 8 + i * 2 * channels) / 32768;
      return { samples: out, rate };
    }
    at += 8 + size + (size & 1);
  }
  throw new Error('No sound in the WAV file');
}

// "Hey Caddie, what's the play?" -> the words after it (Whisper's spellings of it too)
const WAKE = /^[\s"'.,!?-]*(?:hey|hay|hi|ok|okay|yo)[\s,.!-]+(?:cadd(?:ie|y|i)|cady|kadd(?:ie|y)|catty|caddies)\b[\s,.!?-]*/i;
export function wakeOf(text) {
  const m = WAKE.exec(text);
  return m ? { wake: true, rest: text.slice(m[0].length).trim() } : { wake: false, rest: text.trim() };
}

let hearing = null;   // (the recogniser, loaded once: a few seconds, and the first time its download)
export async function caddieHear(file) {
  const tf = await optional('@huggingface/transformers');
  if (!tf) { const e = new Error(`Listening isn't installed (${INSTALL})`); e.code = 501; throw e; }
  if (!/\.wav$/i.test(file) || !fs.existsSync(file)) { const e = new Error('No such recording'); e.code = 404; throw e; }
  const { samples, rate } = readWav(file);
  if (rate !== 16000) { const e = new Error('The recording must be 16 kHz'); e.code = 400; throw e; }
  tf.env.cacheDir = modelsDir();
  hearing ??= tf.pipeline('automatic-speech-recognition', HEAR_MODEL, { dtype: 'q8' });
  const asr = await hearing.catch((err) => { hearing = null; throw err; });
  const out = await asr(samples);
  // (Whisper's notes on a recording with no speech in it: "[BLANK_AUDIO]", "(wind blowing)")
  const text = String(out?.text || '').replace(/\[[^\]]*\]|\([^)]*\)/g, ' ').replace(/\s+/g, ' ').trim();
  return { text, ...wakeOf(text) };
}

// ---- say

// The voice loaded ahead of the first answer (the game asks when a round starts): the first time,
// its download - otherwise the first answer waits a minute or more, silent
// - and the local model, when it's the one that will answer: loaded into memory now (7 s or so on the
// processor), not on the first question
// (voice: false for none, else the voice the player picked - '' or true for the default)
export function caddieWarm({ brain, voice = true } = {}) {
  const which = typeof voice === 'string' ? voice : '';
  if (voice !== false) voiceWarm(which);
  const want = ['auto', 'claude', 'local', 'plain'].includes(brain) ? brain : BRAIN;
  const claudeLikely = !!(process.env.ANTHROPIC_API_KEY || process.env.ANTHROPIC_AUTH_TOKEN);
  if (want === 'local' || (want === 'auto' && !claudeLikely)) warmLocal();
  return { voice: voice !== false && voiceReady(which) };
}
async function warmLocal() {
  const model = await findLocal();
  if (!model) return;
  // (a request with no prompt only loads the model - with the same options a question uses, so it isn't
  // loaded again differently for the first one)
  fetch(`${LOCAL_URL}/api/generate`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ model, keep_alive: '30m', options: LOCAL_OPTIONS }), signal: AbortSignal.timeout(120000) })
    .then((r) => r.text()).catch((err) => console.log(`Caddie's local model couldn't load: ${err.message}`));
}
// (text, and the voice to say it in: lib/voice.js)
export const caddieSay = (b) => voiceSay(typeof b === 'string' ? { text: b } : b);

// What's there: the game asks before it opens the microphone
export async function caddieStatus() {
  localOffUntil = 0; localSeen = 0;   // (asked for outright: looked for again now)
  const [sdk, tf, local, list] = await Promise.all([optional('@anthropic-ai/sdk'), optional('@huggingface/transformers'), findLocal(), voiceList()]);
  // (whether credentials are there at all - never what they are)
  const credentials = !!(process.env.ANTHROPIC_API_KEY || process.env.ANTHROPIC_AUTH_TOKEN);
  const running = !!local || /has no model/.test(localWhy);
  const claude = !!sdk && credentials && Date.now() >= claudeOffUntil;
  return {
    ask: claude || !!local, claude, local: local || '',
    claudeSdk: !!sdk, claudeCredentials: credentials, claudeWhy: claude ? '' : claudeWhy, claudeModel: MODEL,
    localRunning: running, localWhy: local ? '' : localWhy, localSuggested: LOCAL_MODEL || LOCAL_PULL,
    localSuggestedGB: LOCAL_MODEL ? 0 : PC_MODEL.gb, localSuggestedWhy: LOCAL_MODEL ? 'chosen with OTG_CADDIE_LOCAL_MODEL' : PC_MODEL.why, pull,
    hear: !!tf, say: list.voices.length > 0, voice: voiceId(''), voices: list.voices, pairs: list.pairs, engines: list.engines, install: INSTALL,
  };
}
