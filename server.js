// Big Splash Golf server
//  - Serves the web app (http://localhost:8080)
//  - Lists the courses made with the builder (courses/<name>/<name>.course.json)
//  - Course builder: search OpenStreetMap, check a course's mapping, build it; course editor saves
//  - Listens for launch monitor shots using the OpenConnect protocol (TCP 921),
//    which is what the FlightScope FS Golf app uses to send Mevo+ shots to a simulator.
//  - Or takes shots from the Mevo+ directly (lib/mevo.js), from a Garmin R10 or Square Golf
//    through their bridges (lib/bridges.js), or from any Flight Relay Protocol device (lib/frp.js).
//  - Pushes shots to the browser over Server-Sent Events.
//
// Usage: node server.js
//   env: PORT (8080), OPENCONNECT_PORT (921); OTG_HELPER=1: run hidden for the Unreal game
//   (lib/helper.js: no launch monitor listeners, only this computer can connect)

import http from 'node:http';
import net from 'node:net';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { AsyncLocalStorage } from 'node:async_hooks';
import { normalizeSpin } from './public/js/physics.js';
import { TREE_SPECIES, TREE_MIXES } from './public/js/treeplace.js';
import { BUILDING_TYPES, REMOVED } from './public/js/buildingtypes.js';
import { searchCourses, worldCourses, placeName, withFreshOsm, withForeground, UA } from './lib/realdata.js';
import { VERSION, checkForUpdate, installUpdate, canInstall, cleanUpAfterUpdate } from './lib/updater.js';
import { checkCourse, buildCourse, BUILT_DIR } from './lib/builder.js';
import { listTerrainFiles, saveTerrainFile, addTerrainFile, deleteTerrainFile, terrainDir } from './lib/terrainfiles.js';
import { geoFor, ensureSatellite, recheckSatellite, imageryChoices, chooseSatellite } from './lib/imagery.js';
import { ensureBuildings } from './lib/buildings.js';
import { ensurePools } from './lib/pools.js';
import { ensurePaths } from './lib/paths.js';
import { ensureParking } from './lib/parking.js';
import { ensureRoads } from './lib/roads.js';
import { ensurePhoto, photoMeta, photoStale, savePhoto } from './lib/coursephoto.js';
import { refsState, refFile, addPhoto, updatePhoto, removePhoto, markSuggestions, findPhotos, lookAtPhotos, wishlistText, clearWishlist, holeList, builtThings } from './lib/photoref.js';
import { createCourseMcp, serveMcp } from './lib/coursemcp.js';
import { createHistory } from './lib/history.js';
import { ensureCanopy } from './lib/canopy.js';
import { ensureFarLand, farHalfFor } from './lib/farland.js';
import { listProjects, readProject, createProject, saveProject, deleteProject, alignment, photoFile, finishLost, tidyLost } from './lib/lostcourse.js';
import { MevoClient, DEFAULT_SETUP, fastWaitOf } from './lib/mevo.js';
import { FrpController } from './lib/frp.js';
import { BridgeProcess, BRIDGES } from './lib/bridges.js';
import { UnrealRound } from './lib/unrealplay.js';
import { HELPER, ensureTile, noteBuild, buildState, startExport, jobState, progress as helperProgress, cancelExport, watchParent, cleanStale, findBrowser, exportCourse, exportBusy } from './lib/helper.js';
import { initQueue, queueState, addToQueue, removeFromQueue, retryInQueue, clearFinished } from './lib/queue.js';
import { commentaryScript, commentaryColour, commentaryTalk } from './lib/commentary.js';
import { claudeNext, initCaddie, caddieStatus, caddieAsk, caddieHear, caddieSay, caddieWarm, caddiePull } from './lib/caddie.js';
import { findRunning, portOwner, openBrowser } from './lib/startup.js';
const BUILDING_TYPE_IDS = new Set([...BUILDING_TYPES.map((t) => t.id), REMOVED]);

const ROOT = path.dirname(fileURLToPath(import.meta.url));
let HTTP_PORT = +(process.env.PORT || 8080);
// (Start OpenTeeGolf.bat passes --no-browser after an update: the game page is already open)
const OPEN_BROWSER = !HELPER && !process.argv.includes('--no-browser');
// Started a second time? Open the one already running instead (before this copy grabs the
// launch monitor ports or the Mevo+)
if (!HELPER) {
  const running = await findRunning(HTTP_PORT);
  if (running) {
    console.log(`Big Splash Golf ${running.version} is already running at http://localhost:${running.port}${OPEN_BROWSER ? ' - opening it in your browser.' : '.'}`);
    console.log('You can close this window.');
    if (OPEN_BROWSER) openBrowser(`http://localhost:${running.port}`);
    process.exit(0);
  }
}
const OC_PORT = +(process.env.OPENCONNECT_PORT || 921);
const PHOTO_TREES_VERSION = 2;

// ---------------------------------------------------------------- courses

const COURSE_EXT = '.course.json';

// Each course is a folder: courses/<id>/<id>.course.json (+ .real.json, .sat/, photo)
const summaries = new Map(); // file -> { mtime, summary }
function findCourses() {
  let dirs;
  try { dirs = fs.readdirSync(BUILT_DIR, { withFileTypes: true }).filter((d) => d.isDirectory()); } catch { return []; }
  const out = [];
  for (const d of dirs) {
    const full = courseFile(d.name);
    if (!full) continue;
    try {
      const st = fs.statSync(full);
      let c = summaries.get(full);
      if (!c || c.mtime !== st.mtimeMs) {
        const cd = readCourseData(full);
        c = { mtime: st.mtimeMs, summary: {
          id: d.name,
          name: cd.CourseName || d.name,
          location: cd.Location || '',
          designer: cd.Designer || '',
          holes: (cd.Holes || []).length,
          par: (cd.Holes || []).reduce((s, h) => s + (h.Par || 0), 0),
          lat: +cd.CourseLat || 0, lon: +cd.CourseLong || 0,
          built: cd.GolfSimBuilder?.built || new Date(st.birthtimeMs).toISOString(),
          needsReview: !!cd.GolfSimBuilder?.needsReview,
          osmType: cd.GolfSimBuilder?.osmType || null,
          osmId: cd.GolfSimBuilder?.osmId ?? null,
        } };
        summaries.set(full, c);
      }
      const photo = photoMeta(path.dirname(full));
      out.push({
        ...c.summary,
        editable: true,
        hasReal: fs.existsSync(realFile(full)),
        hasAerial: fs.existsSync(path.join(satDir(full), 'manifest.json')),
        photo: photo ? (photo.file ? 'yes' : photoStale(photo) ? 'unknown' : 'none') : 'unknown',
        photoCredit: photo?.credit || '',
        photoKind: photo?.kind || 'photo',
      });
    } catch (err) {
      console.warn(`Skipping ${full}: ${err.message}`);
    }
  }
  return out.sort((a, b) => a.name.localeCompare(b.name));
}

// Real-world terrain/features and imagery, saved next to the course file
const realFile = (dataFile) => dataFile.slice(0, -COURSE_EXT.length) + '.real.json';
const satDir = (dataFile) => dataFile.slice(0, -COURSE_EXT.length) + '.sat';

function readCourseData(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8').replace(/^﻿/, ''));
}

// Course id = its folder name
function courseFile(id) {
  if (!/^[\w-]+$/.test(id || '')) return null;
  const file = path.join(BUILT_DIR, id, id + COURSE_EXT);
  return fs.existsSync(file) ? file : null;
}
const isEditable = (file) => !!file;

function photoInfo(file) {
  const cd = readCourseData(file);
  return { name: cd.CourseName, location: cd.Location || '', lat: +cd.CourseLat, lon: +cd.CourseLong, osmType: cd.GolfSimBuilder?.osmType, osmId: cd.GolfSimBuilder?.osmId };
}

// ---------------------------------------------------------------- browser events (SSE)

const sseClients = new Set();
function broadcast(type, data) {
  const msg = `event: ${type}\ndata: ${JSON.stringify(data)}\n\n`;
  for (const res of sseClients) res.write(msg);
  // (builds and updates, for the Unreal game, which asks rather than listens: /api/helper/build)
  if (type === 'build' && data?.jobId) noteBuild(data);
  // (a round being played in Unreal Engine plays every shot too)
  if (type === 'shot' && unrealRound) {
    try { unrealRound.onShot(data); } catch (err) { console.error('[unreal] shot failed:', err); }
  }
}
// The round being played in Unreal Engine, if any (lib/unrealplay.js, unreal/play_course.py)
let unrealRound = null;

// How much each loading step has downloaded, for the loading screen: every fetch made while a step
// runs (inside withTask) counts its bytes towards that step, and about once a second the step's
// total, its speed and the file coming in now go to the browser as a 'net' event.
const taskStore = new AsyncLocalStorage();
const realFetch = globalThis.fetch;
globalThis.fetch = async (...args) => {
  const t = taskStore.getStore();
  if (!t) return realFetch(...args);
  // (a request waiting for the server to answer: big imagery exports can take minutes to start)
  const wait = { host: (() => { try { return new URL(String(args[0]?.url || args[0])).host; } catch { return ''; } })(), since: Date.now() };
  t.waiting.add(wait);
  let res;
  try { res = await realFetch(...args); } finally { t.waiting.delete(wait); }
  if (!res.body || [101, 204, 205, 304].includes(res.status)) return res;
  const file = { got: 0, total: +res.headers.get('content-length') || 0 };
  t.file = file;
  t.files++;
  const counted = res.body.pipeThrough(new TransformStream({
    transform(chunk, ctl) { t.bytes += chunk.byteLength; file.got += chunk.byteLength; ctl.enqueue(chunk); },
  }));
  const out = new Response(counted, { status: res.status, statusText: res.statusText, headers: res.headers });
  Object.defineProperty(out, 'url', { value: res.url });
  return out;
};
async function withTask(course, task, fn) {
  const t = { bytes: 0, files: 0, file: null, waiting: new Set() };
  const t0 = Date.now();
  let lastBytes = 0, lastAt = t0, rate = 0;
  const send = (done = false) => {
    const now = Date.now();
    // (speed over the last few seconds, smoothed)
    const r = ((t.bytes - lastBytes) * 1000) / Math.max(1, now - lastAt);
    rate = rate ? rate * 0.6 + r * 0.4 : r;
    lastBytes = t.bytes; lastAt = now;
    // (the longest wait for a server to start answering, once it's been a few seconds)
    let w = null;
    for (const x of t.waiting) if (!w || x.since < w.since) w = x;
    const waiting = w && now - w.since > 4000 && r < 1024 ? { host: w.host, secs: Math.round((now - w.since) / 1000) } : null;
    if (!t.bytes && !waiting && !done) return;
    const f = t.file && t.file.got < t.file.total ? { got: t.file.got, total: t.file.total } : null;
    broadcast('net', { course, task, bytes: t.bytes, files: t.files, rate: done ? 0 : rate, file: f, waiting, done });
  };
  const timer = setInterval(send, 1000);
  try { return await taskStore.run(t, fn); } finally { clearInterval(timer); send(true); }
}

// Download progress for the loading screen: counts ("3/12") or percentages in a message become a bar
function reporter(course, task) {
  return (msg) => {
    console.log(`[${task}] ${msg}`);
    const n = /(\d+)\s*\/\s*(\d+)/.exec(msg), pct = /(\d+)%/.exec(msg);
    broadcast('progress', { course, task, msg, done: n ? +n[1] : pct ? +pct[1] : null, total: n ? +n[2] : pct ? 100 : null });
  };
}

const lmState = { connected: false, ready: false, ballDetected: false, device: null, address: null, lastShotAt: null, ocPort: OC_PORT, ocError: null };
const player = { Handed: 'RH', Club: 'DR', DistanceToTarget: 0 };

function setLm(patch) {
  Object.assign(lmState, patch);
  broadcast('lm', lmState);
}

// ---------------------------------------------------------------- OpenConnect (TCP 921)

const lmSockets = new Set();
let lastShot = { key: null, at: 0 };

function sendJson(sock, obj) {
  try { sock.write(JSON.stringify(obj)); } catch { /* socket gone */ }
}

function sendPlayer(sock) {
  sendJson(sock, { Code: 201, Message: 'Player Information', Player: player });
}

// Turn an OpenConnect shot message into what the game needs.
export function toShot(msg, source = 'launch-monitor') {
  const b = msg.BallData || {};
  // Unreadable or impossible numbers (a bad reading) are clamped, never passed on: a NaN or a
  // runaway value would leave the ball nowhere and stall the game
  const lim = (v, lo, hi) => (Number.isFinite(+v) ? Math.min(hi, Math.max(lo, +v)) : 0);
  const spin = normalizeSpin(b);
  const backSpin = lim(spin.backSpin, -4000, 15000), sideSpin = lim(spin.sideSpin, -8000, 8000);
  const total = Number.isFinite(+b.TotalSpin) && Math.abs(b.TotalSpin) <= 16000 ? +b.TotalSpin : Math.hypot(backSpin, sideSpin);
  return {
    source,
    device: msg.DeviceID || 'unknown',
    shotNumber: msg.ShotNumber ?? null,
    speedMph: lim(b.Speed, 0, 240),
    vla: lim(b.VLA, -20, 85),
    hla: lim(b.HLA, -60, 60),
    backSpin,
    sideSpin,
    totalSpin: total,
    spinAxis: Number.isFinite(+b.SpinAxis) ? lim(b.SpinAxis, -90, 90) : (Math.atan2(sideSpin, backSpin) * 180) / Math.PI,
    lmCarry: b.CarryDistance ?? null,
    units: msg.Units || 'Yards',
    club: msg.ClubData || null,
    at: Date.now(),
  };
}

// OpenGolfSim's own messages (rela set to "OpenGolfSim"), as OpenConnect ones;
// null for anything else. Nothing is answered to these.
export function fromOgs(msg) {
  if (msg.type === 'device') return { ShotDataOptions: { IsHeartBeat: true, LaunchMonitorIsReady: msg.status === 'ready' } };
  if (msg.type !== 'shot' || !msg.shot) return null;
  const s = msg.shot;
  return {
    BallData: {
      Speed: msg.unit === 'metric' ? s.ballSpeed * 2.2369363 : s.ballSpeed,
      VLA: s.verticalLaunchAngle, HLA: s.horizontalLaunchAngle, TotalSpin: s.spinSpeed, SpinAxis: s.spinAxis,
    },
  };
}

function handleMessage(sock, msg) {
  const ogs = fromOgs(msg);
  if (ogs) { msg = ogs; sock = { write() {} }; }
  const opts = msg.ShotDataOptions || {};
  if (msg.DeviceID && msg.DeviceID !== lmState.device) setLm({ device: msg.DeviceID });
  if ('LaunchMonitorIsReady' in opts || 'LaunchMonitorBallDetected' in opts) {
    const ready = opts.LaunchMonitorIsReady ?? lmState.ready;
    const ballDetected = opts.LaunchMonitorBallDetected ?? lmState.ballDetected;
    if (ready !== lmState.ready || ballDetected !== lmState.ballDetected) setLm({ ready, ballDetected });
  }
  if (opts.IsHeartBeat || opts.ContainsBallData === false || !msg.BallData) {
    sendJson(sock, { Code: 200, Message: 'Heartbeat received' });
    return;
  }
  const shot = toShot(msg);
  if (shot.speedMph <= 0) {
    sendJson(sock, { Code: 501, Message: 'Ball speed missing' });
    return;
  }
  // Some connectors resend a shot; ignore exact duplicates within a few seconds.
  const key = `${shot.shotNumber}|${shot.speedMph}|${shot.vla}|${shot.hla}`;
  if (key === lastShot.key && Date.now() - lastShot.at < 5000) {
    sendJson(sock, { Code: 200, Message: 'Shot received successfully' });
    return;
  }
  lastShot = { key, at: Date.now() };
  console.log(`Shot #${shot.shotNumber ?? '?'}: ${shot.speedMph.toFixed(1)} mph, VLA ${shot.vla.toFixed(1)}, HLA ${shot.hla.toFixed(1)}, spin ${Math.round(shot.totalSpin)} rpm, axis ${shot.spinAxis.toFixed(1)}`);
  setLm({ lastShotAt: shot.at });
  broadcast('shot', shot);
  sendJson(sock, { Code: 200, Message: 'Shot received successfully' });
}

// Messages arrive as back-to-back JSON objects with no delimiter; split on balanced braces.
function jsonSplitter(onObject) {
  let buf = '';
  return (chunk) => {
    buf += chunk;
    let depth = 0, inStr = false, esc = false, start = -1;
    let consumed = 0;
    for (let i = 0; i < buf.length; i++) {
      const c = buf[i];
      if (inStr) {
        if (esc) esc = false;
        else if (c === '\\') esc = true;
        else if (c === '"') inStr = false;
        continue;
      }
      if (c === '"') inStr = true;
      else if (c === '{') { if (depth++ === 0) start = i; }
      else if (c === '}' && depth > 0 && --depth === 0) {
        const text = buf.slice(start, i + 1);
        consumed = i + 1;
        try { onObject(JSON.parse(text)); } catch (err) { console.warn('Bad JSON from launch monitor:', err.message); }
      }
    }
    buf = buf.slice(consumed);
    if (depth === 0) buf = buf.replace(/^[^{]*/, '');
    if (buf.length > 1e6) buf = '';
  };
}

const ocServer = net.createServer((sock) => {
  sock.setEncoding('utf8');
  sock.setNoDelay(true);
  lmSockets.add(sock);
  const addr = `${sock.remoteAddress}:${sock.remotePort}`;
  console.log(`Launch monitor connected from ${addr}`);
  if (settings.lm.connection === 'fsgolf') setLm({ connected: true, address: addr });
  sendPlayer(sock);
  sock.on('data', jsonSplitter((msg) => handleMessage(sock, msg)));
  const gone = () => {
    if (!lmSockets.delete(sock)) return;
    console.log(`Launch monitor disconnected (${addr})`);
    if (settings.lm.connection === 'fsgolf') setLm({ connected: lmSockets.size > 0, ready: lmSockets.size > 0 && lmState.ready });
  };
  sock.on('close', gone);
  sock.on('error', gone);
});
const ocListen = () => ocServer.listen(OC_PORT, '0.0.0.0');
ocServer.on('listening', () => {
  console.log(`OpenConnect listener on port ${OC_PORT} (point FS Golf here)`);
  setLm({ ocError: null });
});
ocServer.on('error', (err) => {
  // Say so in the game too, and keep trying so closing the other program is enough
  const ocError = err.code === 'EADDRINUSE' ? `Port ${OC_PORT} is in use by another program` : `Can't listen on port ${OC_PORT}: ${err.code || err.message}`;
  if (ocError !== lmState.ocError) {
    if (err.code === 'EADDRINUSE') console.error(`\n!! Port ${OC_PORT} is already in use. Close any other simulator or connector using it so Big Splash Golf can receive Mevo+ shots.\n`);
    else console.error('OpenConnect server error:', err);
    setLm({ ocError });
  }
  setTimeout(ocListen, 5000).unref();
});
if (!HELPER) ocListen();

// ---------------------------------------------------------------- Mevo+ direct (no FS Golf)

// Saved choice of how shots arrive: 'fsgolf' (FS Golf → OpenConnect above), 'direct' (this PC
// joins the Mevo+ Wi-Fi and talks to the radar itself, see lib/mevo.js), 'r10' or 'square' (a
// Bluetooth launch monitor through its bridge) or 'frp' (any Flight Relay Protocol device at frpUrl)
const SETTINGS_FILE = process.env.SETTINGS_FILE || path.join(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'), 'settings.json');
const settings = (() => { try { return JSON.parse(fs.readFileSync(SETTINGS_FILE, 'utf8')); } catch { return {}; } })();
settings.lm = { connection: 'fsgolf', host: '192.168.2.1', port: 5100, videoPort: 8080, frpUrl: 'ws://127.0.0.1:5880/frp', ...settings.lm };
const CONNECTIONS = ['fsgolf', 'direct', 'r10', 'square', 'frp'];
const saveSettings = () => { fs.mkdirSync(path.dirname(SETTINGS_FILE), { recursive: true }); fs.writeFileSync(SETTINGS_FILE, JSON.stringify(settings, null, 1)); };

// The Mevo+ detection mode follows the club: putter → putting; a wedge for a short shot (or any
// club inside 25 yd) → chipping, since full-swing mode can miss slow, low chips; everything else
// full swing (the Mevo+'s mode 9, for nets and screens: lib/mevo.js MODES).
const WEDGES = ['PW', 'GW', 'SW', 'LW'];
const mevoMode = () => {
  if (player.Club === 'PT') return 'putting';
  const d = player.DistanceToTarget;
  if (d > 0 && (d < 25 || (d < 50 && WEDGES.includes(player.Club)))) return 'chipping';
  return 'full';
};
const DIRECT_TEXT = {
  connecting: 'Looking for the Mevo+…', searching: 'Mevo+ not found', handshake: 'Connecting to the Mevo+…',
  arming: 'Arming…', ready: 'ready', shot: 'Reading shot…', idle: 'disarmed', off: 'disconnected',
};
let mevo = null;
// Arming on the player's turn: after a shot is read the Mevo+ stays disarmed, and it's armed again
// (in the mode for the club) when the game says it's time for the next shot. Disarmed in the menu,
// between holes, after the round and while no game window is open. (settings.lm.armOnTurn: false
// turns this off: armed all the time, re-armed straight after each shot.)
const gameClients = new Set();
let gameTurn = false;
const armOnTurn = () => settings.lm.armOnTurn !== false;
function applyTurn() {
  if (!mevo) return;
  mevo.holdAfterShot = armOnTurn();
  if (!armOnTurn()) return;
  if (gameTurn) mevo.setMode(mevoMode());
  mevo.setArmed(gameTurn).catch((err) => mevoLog(`Mevo+: ${gameTurn ? 'arming' : 'disarming'} failed (${err.message})`));
}
let mevoOff = false; // the player disconnected it (until they connect again or restart the game)
// Every message to and from the Mevo+, written to data/mevo-log.txt (started fresh each run, kept
// under ~5 MB) so a connection problem can be looked at afterwards
const MEVO_LOG = path.join(path.dirname(SETTINGS_FILE), 'mevo-log.txt');
let mevoLogSize = 0;
function mevoWrite(line, always = false) {
  if (mevoLogSize > 5e6 && !always) return;
  mevoLogSize += line.length + 1;
  try { fs.appendFileSync(MEVO_LOG, `${new Date().toISOString().slice(11, 23)} ${line}\n`); } catch { /* not important */ }
}
try { fs.mkdirSync(path.dirname(MEVO_LOG), { recursive: true }); fs.writeFileSync(MEVO_LOG, ''); } catch { /* ignore */ }
function mevoLog(m) { console.log(m); mevoWrite(m, true); }
function mevoTrace(dir, f) {
  if (f.type === 0xaa && ['ready', 'idle'].includes(mevo?.state)) return; // the once-a-second status polls
  const hex = Buffer.from(f.payload).toString('hex').toUpperCase().replace(/(..)(?!$)/g, '$1 ');
  const txt = f.type === 0xe3 || f.type === 0xe5 ? `  "${Buffer.from(f.payload).toString('latin1').replace(/[^\x20-\x7e]/g, '')}"` : '';
  mevoWrite(`${dir} ${f.src.toString(16).padStart(2, '0')}->${f.dest.toString(16).padStart(2, '0')} ${f.type.toString(16).padStart(2, '0')} [${hex}]${txt}`);
}
function startMevo() {
  mevo?.removeAllListeners(); // (its last "off" mustn't overwrite the new one's status)
  mevo?.disconnect(); // disarms it if it was armed
  mevo = null;
  startRelay();
  if (settings.lm.connection !== 'direct' || mevoOff) {
    if (mevoOff && settings.lm.connection === 'direct') setLm({ connected: false, ready: false, battery: null, direct: { state: 'off', text: DIRECT_TEXT.off, error: null, mode: null } });
    else if (settings.lm.connection === 'fsgolf') setLm({ direct: null, relay: null, connected: lmSockets.size > 0, ready: lmSockets.size > 0 && lmState.ready, battery: null });
    else setLm({ direct: null });
    return;
  }
  setLm({ relay: null });
  mevo = new MevoClient({ host: settings.lm.host, port: settings.lm.port, mode: mevoMode(), log: mevoLog, trace: mevoTrace });
  if (settings.lm.setup) mevo.setup = { ...DEFAULT_SETUP, ...settings.lm.setup };
  mevo.holdAfterShot = armOnTurn();
  mevo.wantDisarmed = armOnTurn() && !gameTurn;
  // Everything the setup page shows, about once a second
  mevo.on('status', (s) => broadcast('mevo', s));
  mevo.on('status', (s) => setLm({
    connected: ['ready', 'shot', 'arming', 'idle'].includes(s.state),
    ready: s.state === 'ready',
    device: s.model ? `${s.model} ${s.ssid || ''}`.trim() : 'Mevo+',
    battery: s.battery ?? null,
    direct: { state: s.state, text: DIRECT_TEXT[s.state] || s.state, error: s.error || null, mode: s.mode },
  }));
  mevo.on('shot', (ball, meta = {}) => {
    const shot = toShot({ DeviceID: lmState.device || 'Mevo+', ShotNumber: meta.id, BallData: ball, ClubData: ball.ClubData }, 'mevo');
    // (fast shots: the early launch result, to start the ball at once; a 'shot-update' follows)
    if (meta.early) shot.early = true;
    // (the radar's first spin estimate, shown above the final spin)
    if (Number.isFinite(ball.EarlySpin)) shot.earlySpin = ball.EarlySpin;
    console.log(`Shot (direct${meta.early ? ', early' : ''}): ${shot.speedMph.toFixed(1)} mph, VLA ${shot.vla.toFixed(1)}, HLA ${shot.hla.toFixed(1)}, spin ${Math.round(shot.totalSpin)} rpm, axis ${shot.spinAxis.toFixed(1)}`);
    setLm({ lastShotAt: shot.at });
    broadcast('shot', shot);
  });
  // The full result of a shot already sent early: the game corrects the ball's flight with it
  mevo.on('shot-update', (ball, meta = {}) => {
    const shot = toShot({ DeviceID: lmState.device || 'Mevo+', ShotNumber: meta.id, BallData: ball, ClubData: ball.ClubData }, 'mevo');
    if (Number.isFinite(ball.EarlySpin)) shot.earlySpin = ball.EarlySpin;
    console.log(`Shot (direct, final):${shot.speedMph.toFixed(1)} mph, VLA ${shot.vla.toFixed(1)}, HLA ${shot.hla.toFixed(1)}, spin ${Math.round(shot.totalSpin)} rpm, axis ${shot.spinAxis.toFixed(1)}`);
    broadcast('shot-update', shot);
  });
  mevo.start();
}

// ---------------------------------------------------------------- Flight Relay Protocol

// A Garmin R10 or Square Golf through its bridge program, or any FRP device at settings.lm.frpUrl.
// Shots and status come in through the FRP controller; the bridge (if any) reports its own progress
// (searching, connecting, ready) until the controller has connected to it.
const BRIDGE_PORT = +(process.env.BRIDGE_PORT || 5881);
let relay = null; // { frp, bridge, kind }
// (the club in play too: the Square Golf arms for it - it putts and chips by club, not by mode)
const frpMode = () => ({ mode: mevoMode() === 'outdoor' ? 'full' : mevoMode(), handed: player.Handed === 'LH' ? 'lh' : 'rh', club: player.Club });
// The Square Golf bridge's club until the game names one (its own codes)
const SQUARE_CLUB = { DR: 'driver', W3: '3w', W5: '3w', H4: '3h', I4: '4i', I5: '5i', I6: '6i', I7: '7i', I8: '8i', I9: '9i', PW: 'pw', GW: 'gw', SW: 'sw', LW: 'lw', PT: 'putter' };
const squareArgs = () => [SQUARE_CLUB[player.Club] || 'driver'];
function relayPlayerChanged() {
  if (!relay) return;
  relay.frp.setMode(frpMode());
}
function startRelay() {
  if (relay) {
    relay.frp.removeAllListeners(); relay.frp.stop();
    relay.bridge?.removeAllListeners(); relay.bridge?.stop();
    relay = null;
  }
  const kind = settings.lm.connection;
  if (!['r10', 'square', 'frp'].includes(kind)) return;
  const name = BRIDGES[kind]?.name || 'Launch monitor';
  const bridge = BRIDGES[kind] ? new BridgeProcess(kind, { port: BRIDGE_PORT, args: kind === 'square' ? squareArgs() : [], log: mevoLog }) : null;
  const frp = new FrpController({ url: bridge ? bridge.url : settings.lm.frpUrl, log: mevoLog });
  relay = { kind, frp, bridge };
  const show = () => {
    const f = frp.status, b = bridge?.status;
    const live = f.state === 'connected';
    // the bridge's own progress until it has the device; then whether the device says it's ready
    const found = !b || b.state === 'ready';
    const st = !found ? b : live ? (f.ready === false ? { state: 'connected', text: 'connected, not ready' } : { state: 'ready', text: 'ready' }) : f;
    setLm({
      connected: live && found,
      ready: live && found && f.ready !== false,
      device: f.model || name,
      battery: f.battery ?? null,
      relay: { kind, state: st.state, text: st.text, error: f.error || b?.error || null },
    });
  };
  frp.on('status', show);
  bridge?.on('status', show);
  bridge?.on('log', (line) => mevoWrite(line));
  frp.on('shot', (ball, meta) => {
    const shot = toShot({ DeviceID: lmState.device || name, ShotNumber: meta.shotNumber, BallData: ball, ClubData: ball.ClubData }, kind);
    console.log(`Shot (${name}): ${shot.speedMph.toFixed(1)} mph, VLA ${shot.vla.toFixed(1)}, HLA ${shot.hla.toFixed(1)}, spin ${Math.round(shot.totalSpin)} rpm, axis ${shot.spinAxis.toFixed(1)}`);
    if (shot.speedMph <= 0) return;
    setLm({ lastShotAt: shot.at });
    broadcast('shot', shot);
  });
  frp.setMode(frpMode());
  bridge?.start();
  frp.start();
  show();
}
if (!HELPER) startMevo();
// (a bridge program is stopped with the game)
process.on('exit', () => relay?.bridge?.stop());
for (const sig of ['SIGINT', 'SIGTERM']) process.on(sig, () => { relay?.bridge?.stop(); process.exit(0); });

// The Mevo+ camera's live MJPEG stream (port 8080 on the Mevo+), passed through to the setup page
// so the browser never has to reach the device itself. The stream's path isn't documented, so the
// usual ones are tried and the first that answers with video is remembered.
const VIDEO_PATHS = ['/', '/stream', '/?action=stream', '/stream.mjpg', '/video', '/mjpeg', '/video.mjpg', '/cam.mjpg'];
let videoPath = null;
function proxyMevoVideo(req, res) {
  if (!mevo) { res.writeHead(409); return res.end('Not connected directly'); }
  const tryPath = (i) => {
    const pathTry = videoPath || VIDEO_PATHS[i];
    if (!pathTry) { res.writeHead(502); return res.end('No video stream found on the Mevo+'); }
    const up = http.get({ host: settings.lm.host, port: settings.lm.videoPort, path: pathTry, timeout: 4000 }, (r) => {
      const type = r.headers['content-type'] || '';
      if (r.statusCode !== 200 || !/multipart|image\/jpeg/i.test(type)) {
        r.resume();
        if (videoPath) { videoPath = null; return tryPath(0); }
        return tryPath(i + 1);
      }
      videoPath = pathTry;
      res.writeHead(200, { 'Content-Type': type, 'Cache-Control': 'no-cache, no-store', Connection: 'close' });
      r.pipe(res);
      req.on('close', () => up.destroy());
    });
    up.on('timeout', () => up.destroy(new Error('timeout')));
    up.on('error', () => {
      if (res.headersSent) return res.end();
      if (videoPath) { videoPath = null; return tryPath(0); }
      tryPath(i + 1);
    });
  };
  tryPath(0);
}

// ---------------------------------------------------------------- HTTP

const MIME = {
  '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8',
  '.json': 'application/json', '.png': 'image/png', '.jpg': 'image/jpeg', '.jpeg': 'image/jpeg', '.svg': 'image/svg+xml', '.mp3': 'audio/mpeg',
  '.webp': 'image/webp', '.gif': 'image/gif', '.wasm': 'application/wasm',
};

function serveFile(res, base, rel) {
  const file = path.join(base, rel);
  if (!file.startsWith(base + path.sep) && file !== base) return notFound(res);
  fs.stat(file, (err, st) => {
    if (err || !st.isFile()) return notFound(res);
    res.writeHead(200, { 'Content-Type': MIME[path.extname(file).toLowerCase()] || 'application/octet-stream', 'Cache-Control': 'no-cache' });
    fs.createReadStream(file).pipe(res);
  });
}
const notFound = (res) => { res.writeHead(404); res.end('Not found'); };
const json = (res, obj, code = 200) => { res.writeHead(code, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(obj)); };
const readBody = (req, limit = 1e5) => new Promise((resolve, reject) => {
  let b = '';
  req.on('data', (c) => { b += c; if (b.length > limit) req.destroy(); });
  req.on('end', () => { try { resolve(b ? JSON.parse(b) : {}); } catch (e) { reject(e); } });
});
// (a binary body, as a Buffer)
const readRaw = (req, limit) => new Promise((resolve, reject) => {
  const parts = [];
  let n = 0;
  req.on('data', (c) => { n += c.length; if (n > limit) { req.destroy(); reject(new Error('Too big')); } else parts.push(c); });
  req.on('end', () => resolve(Buffer.concat(parts)));
  req.on('error', reject);
});

const PUBLIC = path.join(ROOT, 'public');
// (courses exported for Unreal Engine; OTG_EXPORTS_DIR=- writes only the game's own copy)
const EXPORTS = process.env.OTG_EXPORTS_DIR === '-' ? '' : process.env.OTG_EXPORTS_DIR || path.join(ROOT, 'exports');
// (and where the Unreal game looks for courses to play: each export goes there too)
// (the Unreal game's courses folder: OTG_GAME_COURSES when the game has moved it)
const GAME_COURSES = process.env.OTG_GAME_COURSES || path.join(process.env.USERPROFILE || os.homedir(), 'Documents', 'OpenTeeGolf', 'Courses');

// An export's tree models left from an earlier one (tree_N.glb, its pictures, tree_models.json):
// the export for the Unreal game writes none (the game draws Unreal's own trees), and one that does
// names every picture it wrote in tree_models.json - written after trees.json, so one older than
// that is an earlier export's. Every tree_* file it doesn't name.
function staleTreeFiles(dir) {
  const mtime = (n) => { try { return fs.statSync(path.join(dir, n)).mtimeMs; } catch { return -1; } };
  const keep = new Set();
  if (mtime('tree_models.json') >= mtime('trees.json')) {
    try {
      keep.add('tree_models.json');
      for (const md of JSON.parse(fs.readFileSync(path.join(dir, 'tree_models.json'), 'utf8'))) for (const k of ['file', 'leaves', 'bark', 'barkNormal']) if (md[k]) keep.add(md[k]);
    } catch { return []; }
  }
  let names = [];
  try { names = fs.readdirSync(dir); } catch { return []; }
  return names.filter((n) => /^tree_(\d+(\.glb|_leaves\.png|_bark\.jpg|_bark_n\.jpg)|models\.json)$/.test(n) && !keep.has(n));
}

// The course's picture from the web (lib/coursephoto.js: a Wikimedia photo, or the club website's
// share picture or logo) put beside the game's copy of the course as card.<png|jpg> + card.json
// ({ file, kind: photo|logo, source, credit, page }; file null: nothing found), for the menu's course
// list and the course picked. Looked up once (found nothing: again after a while); the game only
// reads PNG and JPEG, so a picture in another format is left out.
function putCard(id, srcDir, meta) {
  const game = path.join(GAME_COURSES, id);
  if (!fs.existsSync(path.join(game, 'course.json'))) return null;
  const src = meta?.file && /\.(png|jpe?g)$/i.test(meta.file) ? path.join(srcDir, meta.file) : null;
  const out = src && fs.existsSync(src)
    ? { file: 'card' + path.extname(src).toLowerCase().replace('.jpeg', '.jpg'), kind: meta.kind === 'logo' ? 'logo' : 'photo', source: meta.source || '', credit: meta.credit || '', page: meta.page || '', saved: meta.saved || '' }
    : { file: null, tried: meta?.tried || new Date().toISOString() };
  const cardJson = path.join(game, 'card.json');
  let had = null;
  try { had = JSON.parse(fs.readFileSync(cardJson, 'utf8')); } catch { /* none yet */ }
  if (had && had.file === out.file && had.saved === out.saved && had.tried === out.tried && (!out.file || fs.existsSync(path.join(game, out.file)))) return had;
  for (const f of fs.readdirSync(game)) if (/^card\.(png|jpg)$/.test(f)) fs.rmSync(path.join(game, f), { force: true });
  if (out.file) fs.copyFileSync(src, path.join(game, out.file));
  fs.writeFileSync(cardJson, JSON.stringify(out, null, 1));
  return out;
}
async function ensureCard(id, { force = false } = {}) {
  const f = courseFile(id);
  if (!f) return null;
  const dir = path.dirname(f);
  const meta = await ensurePhoto(dir, photoInfo(f), { force, log: (m) => console.log(`[photo] ${m}`) });
  return putCard(id, dir, meta);
}
const THREE = path.join(ROOT, 'node_modules', 'three');
const JOLT = path.join(ROOT, 'node_modules', 'jolt-physics', 'dist');
const EZTREE = path.join(ROOT, 'node_modules', '@dgreenheck', 'ez-tree', 'build');
const LEAFLET = path.join(ROOT, 'node_modules', 'leaflet', 'dist');
const MARKERCLUSTER = path.join(ROOT, 'node_modules', 'leaflet.markercluster', 'dist');

// The cart paths and car parks saved from the course editor (real.json features.cartpath, .parking:
// the C++ editor's FOTGCourseSource::SaveBody), as paths.json and parking.json's lots have them; null: none saved
const fin5 = (v) => Number.isFinite(+v) && Math.abs(+v) < 1e5;
const okPts = (pts, min) => Array.isArray(pts) && pts.length >= min && pts.every((p) => fin5(p?.[0]) && fin5(p?.[1]));
function ownPaths(real) {
  const l = real?.features?.cartpath;
  if (!Array.isArray(l)) return null;
  return l.filter((p) => okPts(p?.pts, 2)).map((p) => ({ width: Math.min(8, Math.max(1, +p.width || 2.4)), pts: p.pts.map(([x, z]) => [+x, +z]), surface: typeof p.surface === 'string' ? p.surface : 'asphalt', ...(p.bridge === true ? { bridge: true } : {}) }));
}
function ownLots(real) {
  const l = real?.features?.parking;
  if (!Array.isArray(l)) return null;
  return l.filter((p) => okPts(p?.pts, 3)).map((p) => { const pts = p.pts.map(([x, z]) => [+x, +z]); return { pts: [...pts, pts[0]], surface: typeof p.surface === 'string' ? p.surface : 'asphalt' }; });
}

// Update a built course from OpenStreetMap: everything downloaded again (not from saved answers), the
// course rebuilt in place, then its cart paths, buildings, car parks and roads fetched afresh.
// Elevation and tree heights aren't from OpenStreetMap and are kept; the aerial photo is kept unless
// another source now has a clearly clearer one. (The endpoint, and the game's queue: lib/queue.js)
async function runUpdate(id, log) {
  courseHistory.before(id);
  updating.add(id);
  try { const r = await updateCourse(id, log); courseHistory.after(id, { kind: 'update' }); return r; } finally { updating.delete(id); }
}
async function updateCourse(id, log) {
  const f = courseFile(id);
  const cd = f && readCourseData(f);
  const b = cd?.GolfSimBuilder;
  if (!b?.osmType || !b?.osmId) throw new Error('This course was not made with the builder, so it has no OpenStreetMap source');
  // (a course someone shared, the game put next to it as <id>.shared.json: { course, real } - its design and its
  // shapes, trees and edits, without the heights and photos. Built again where they had it, then theirs laid over)
  const sharedFile = path.join(path.dirname(f), `${id}.shared.json`);
  let shared = null;
  try { shared = JSON.parse(fs.readFileSync(sharedFile, 'utf8')); } catch { shared = null; }
  if (shared) return runShared(id, b, cd, shared, sharedFile, log);
  // (trees added in the editor are the player's own: they carry over)
  let keep = {};
  // (and the shapes traced from the photo or generated that the player accepted or reshaped: kept
  // unless the map now has its own there - the rest are traced again)
  let keepShapes = null;
  try {
    const old = JSON.parse(fs.readFileSync(realFile(f), 'utf8'));
    keep = { userTrees: old.userTrees, treeAreas: old.treeAreas, tallGrass: old.tallGrass, removedTrees: old.removedTrees, buildingTypes: old.buildingTypes, removedRoads: old.removedRoads, rocks: old.rocks, cartpath: old.features?.cartpath, parking: old.features?.parking };
    keepShapes = Object.fromEntries(['green', 'fairway', 'tee', 'bunker'].map((k) => [k, (old.features?.[k] || []).filter((x) => !x.hole && (x.src === 'user' || (x.src && x.ok)))]));
  } catch { /* none */ }
  return withForeground(() => withFreshOsm(async () => {
    const r = await buildCourse({ osmType: b.osmType, osmId: b.osmId, group: b.group ?? null, name: cd.CourseName, location: cd.Location || '', id, keep: keepShapes, area: b.area || null, farKm: b.farKm || null }, log);
    if (keep.userTrees?.length || keep.treeAreas?.length || keep.tallGrass?.length || keep.removedTrees?.length || Object.keys(keep.buildingTypes || {}).length || keep.removedRoads?.length || keep.rocks?.length || keep.cartpath || keep.parking) {
      const rfNew = realFile(r.dataFile), nr = JSON.parse(fs.readFileSync(rfNew, 'utf8'));
      Object.assign(nr, { userTrees: keep.userTrees || [], treeAreas: keep.treeAreas || [], tallGrass: keep.tallGrass || [], removedTrees: keep.removedTrees || [], buildingTypes: keep.buildingTypes || {}, removedRoads: keep.removedRoads || [], ...(keep.rocks?.length ? { rocks: keep.rocks } : {}) });
      // (and the cart paths and car parks drawn or moved in the course editor)
      if (keep.cartpath || keep.parking) nr.features = { ...nr.features, ...(keep.cartpath ? { cartpath: keep.cartpath } : {}), ...(keep.parking ? { parking: keep.parking } : {}) };
      fs.writeFileSync(rfNew, JSON.stringify(nr));
      log('Kept the trees added in the editor.');
    }
    // (and the course's look chosen in the editor: mowing patterns, grass heights)
    if (cd.Mowing || cd.Grass || cd.Surface || cd.TreesOff || cd.Plants || cd.PhotoShift) {
      const nd0 = readCourseData(r.dataFile);
      if (cd.TreesOff) nd0.TreesOff = cd.TreesOff;
      if (cd.Plants) nd0.Plants = cd.Plants;
      if (cd.Mowing) nd0.Mowing = cd.Mowing;
      if (cd.Grass) nd0.Grass = cd.Grass;
      if (cd.Surface) nd0.Surface = cd.Surface;
      if (cd.PhotoShift) nd0.PhotoShift = cd.PhotoShift;
      fs.writeFileSync(r.dataFile, JSON.stringify(nd0, null, 1));
    }
    const sat = satDir(r.dataFile);
    for (const name of ['paths.json', 'buildings.json', 'buildings.src.json', 'pools.json', 'parking.json', 'roads.json', 'phototrees.json', 'heather.json']) fs.rmSync(path.join(sat, name), { force: true });
    summaries.delete(r.dataFile);
    const real = JSON.parse(fs.readFileSync(realFile(r.dataFile), 'utf8'));
    const nd = readCourseData(r.dataFile), geo = geoFor(nd, real);
    if (geo && fs.existsSync(sat)) {
      const oob = (nd.pOOB?.coords || []).map((c) => [c.x, c.z]);
      log('', { step: 'paths' }); await ensurePaths(sat, geo, real.grid, oob, log);
      log('', { step: 'buildings' }); await ensureBuildings(sat, geo, real.grid, log);
      log('', { step: 'parking' }); await ensureParking(sat, geo, real.grid, log);
      log('', { step: 'roads' }); await ensureRoads(sat, geo, real.grid, oob, log);
      log('', { step: 'imagery' });
      try { await recheckSatellite(sat, geo, real.grid, log); } catch (err) { log(`Aerial photo check skipped (${err.message})`); }
      if (b.osmType === 'lost') {
        try { await ensureCanopy(sat, geo, real.grid, log); } catch { /* tried again as it loads */ }
        await finishLostCourse(b.osmType, b.osmId, r.dataFile, { geo, sat }, log);
      }
    }
    return r;
  })).then((r) => ({ courseId: path.basename(path.dirname(r.dataFile)), needsReview: r.needsReview, guessed: r.guessed, traced: r.traced, toReview: r.toReview }));
}

// A shared course: built from the map where its sharer had it (their frame), its heights and photos downloaded
// afresh, then their course (holes, hazards, looks) and their shapes, trees and edits put over what was built
async function runShared(id, b, cd, shared, sharedFile, log) {
  log('A shared course: downloading its map data, heights and photos…');
  return withForeground(() => withFreshOsm(async () => {
    const r = await buildCourse({ osmType: b.osmType, osmId: b.osmId, group: b.group ?? null, name: cd.CourseName, location: cd.Location || '', id, area: b.area || null, farKm: b.farKm || null, frame: b.frame || null }, log);
    const rf = realFile(r.dataFile), built = JSON.parse(fs.readFileSync(rf, 'utf8'));
    const theirs = shared.real && typeof shared.real === 'object' ? shared.real : {};
    // (the heights, as downloaded here; everything else theirs)
    const { grid: _g, geo: _geo, generated: _gen, version: _v, ...keep } = theirs;
    fs.writeFileSync(rf, JSON.stringify({ ...built, ...keep, grid: built.grid, geo: built.geo }));
    if (shared.course && typeof shared.course === 'object') {
      const now = readCourseData(r.dataFile);
      fs.writeFileSync(r.dataFile, JSON.stringify({ ...shared.course, GolfSimBuilder: { ...(shared.course.GolfSimBuilder || {}), ...(now.GolfSimBuilder || {}), frame: b.frame || now.GolfSimBuilder?.frame } }, null, 1));
    }
    fs.rmSync(sharedFile, { force: true });
    summaries.delete(r.dataFile);
    log('Laid the shared course over it: its holes, shapes, trees and edits.');
    const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
    const nd = readCourseData(r.dataFile), geo = geoFor(nd, real), sat = satDir(r.dataFile);
    ensurePhoto(path.dirname(r.dataFile), photoInfo(r.dataFile), { log: (m) => console.log(`[photo] ${m}`) });
    if (geo) {
      try { log('', { step: 'imagery' }); await ensureSatellite(sat, geo, real.grid, log); } catch (err) { log(`Aerial photos skipped for now (${err.message})`); }
      const oob = (nd.pOOB?.coords || []).map((c) => [c.x, c.z]);
      try {
        log('', { step: 'paths' }); await ensurePaths(sat, geo, real.grid, oob, log);
        log('', { step: 'buildings' }); await ensureBuildings(sat, geo, real.grid, log);
        log('', { step: 'parking' }); await ensureParking(sat, geo, real.grid, log);
        log('', { step: 'roads' }); await ensureRoads(sat, geo, real.grid, oob, log);
      } catch (err) { log(`Some of the map's extras skipped (${err.message})`); }
    }
    return r;
  })).then((r) => ({ courseId: path.basename(path.dirname(r.dataFile)), needsReview: false }));
}

// A course's place on the map: { geo, grid, sat } (null without real-world data or a position)
function courseGeo(f) {
  const rf = f && realFile(f);
  if (!rf || !fs.existsSync(rf)) return null;
  const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
  const geo = geoFor(readCourseData(f), real);
  return geo ? { geo, grid: real.grid, sat: satDir(f) } : null;
}

// A lost course built (lib/lostcourse.js): its old photo laid into the aerial photo, today's tree
// heights and the buildings in play taken out inside it
async function finishLostCourse(osmType, osmId, dataFile, cg, log) {
  if (osmType !== 'lost') return;
  const p = readProject(String(osmId));
  if (!p) return;
  log('', { step: 'imagery' });
  try { await finishLost(p, dataFile, cg.sat, cg.geo, readCourseData, log); } catch (err) { log(`The old photo's finishing touches skipped (${err.message})`); }
  saveProject(p.id, { courseId: path.basename(path.dirname(dataFile)) });
}

// A lost course's tree heights and buildings in play taken out, whenever they've been downloaded.
// True for a lost course.
async function lostTidy(f, sat, geo) {
  const cd = readCourseData(f), b = cd?.GolfSimBuilder;
  if (b?.osmType !== 'lost') return false;
  const p = readProject(String(b.osmId));
  if (p) try { await tidyLost(p, cd, sat, geo, realFile(f), (msg) => console.log(`[lost] ${msg}`)); } catch (err) { console.log(`[lost] ${err.message}`); }
  return true;
}

// Build a course (the endpoint, and the game's queue): { courseId, needsReview }
async function runBuild(b, log) {
  const r = await withForeground(() => buildCourse({ osmType: b.osmType, osmId: b.osmId, group: b.group ?? null, name: b.name || null, location: b.location || '', area: b.area || null, farKm: b.farKm || null }, log));
  // (grass colours chosen in the builder)
  if (b.surface === 'photo') { const cd0 = readCourseData(r.dataFile); cd0.Surface = 'photo'; fs.writeFileSync(r.dataFile, JSON.stringify(cd0, null, 1)); }
  ensurePhoto(path.dirname(r.dataFile), photoInfo(r.dataFile), { log: (m) => console.log(`[photo] ${m}`) });
  // (the aerial photos: every source's downloaded and scored, the best in use - the course builder
  // shows them all to pick another; if it fails here, they're downloaded when the course is opened)
  log('', { step: 'imagery' });
  const id = path.basename(path.dirname(r.dataFile));
  try {
    const cg = courseGeo(r.dataFile);
    if (cg) {
      // (and meanwhile what opening the course downloads next - buildings, paths, car parks, roads,
      // tree heights, the distant land - so putting it in the game finds them all here: they came
      // one after the other before, the photos here and the rest as the course first loaded)
      const oob = (readCourseData(r.dataFile).pOOB?.coords || []).map((c) => [c.x, c.z]);
      const rest = Promise.allSettled([
        withTask(id, 'buildings', () => ensureBuildings(cg.sat, cg.geo, cg.grid, reporter(id, 'buildings'))),
        withTask(id, 'paths', () => ensurePaths(cg.sat, cg.geo, cg.grid, oob, reporter(id, 'paths'))),
        withTask(id, 'parking', () => ensureParking(cg.sat, cg.geo, cg.grid, reporter(id, 'parking'))),
        withTask(id, 'roads', () => ensureRoads(cg.sat, cg.geo, cg.grid, oob, reporter(id, 'roads'))),
        withTask(id, 'canopy', () => ensureCanopy(cg.sat, cg.geo, cg.grid, reporter(id, 'canopy'))),
        withTask(id, 'farland', () => ensureFarLand(cg.sat, cg.geo, cg.grid, reporter(id, 'farland'), farHalfFor(readCourseData(r.dataFile)?.GolfSimBuilder?.farKm))),
      ]);
      try {
        await withTask(id, 'imagery', () => ensureSatellite(cg.sat, cg.geo, cg.grid, log));
      } finally {
        // (any that failed are tried again as the course loads)
        for (const x of await rest) if (x.status === 'rejected') console.log(`[build] ${id}: ${x.reason?.message || x.reason} (tried again as it loads)`);
      }
      await finishLostCourse(b.osmType, b.osmId, r.dataFile, cg, log);
    }
  } catch (err) { log(`Aerial photos skipped for now (${err.message})`); }
  return { courseId: id, needsReview: r.needsReview, guessed: r.guessed, traced: r.traced, toReview: r.toReview };
}

// Each course's earlier versions, one kept with every save (lib/history.js)
const courseHistory = createHistory({ coursesDir: BUILT_DIR, gameDir: GAME_COURSES, log: (m) => console.log(`[history] ${m}`) });
const updating = new Set();   // (courses being built again from the map: not put back meanwhile)

// The courses as tools for the player's own AI assistant (lib/coursemcp.js): POST /mcp
const courseMcp = createCourseMcp({
  coursesDir: BUILT_DIR, version: VERSION, log: (m) => console.log(`[mcp] ${m}`),
  exportToGame: (id) => startExport(id, HTTP_PORT), exportState: jobState, history: courseHistory,
});

const httpServer = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://localhost');
  const p = decodeURIComponent(url.pathname);
  try {
    if (p === '/mcp') return await serveMcp(courseMcp, req, res, readBody);
    const am = p.match(/^\/api\/courses\/([\w-]+)\/assistant(?:\/(undo|approve|decide|one|archive|wishlist))?$/);
    if (am) {
      // What the player's AI assistant did to the course, for the course editors (lib/coursemcp.js):
      //   GET  assistant           { approve, sets: [{ id, at, by, note, changes, undone? }], pending }
      //   POST assistant/undo      { id }: that change set taken back, and those after it
      //   POST assistant/approve   { on }: the assistant's changes wait for the player's yes
      //   POST assistant/decide    { answers: [{ id, do: 'apply' | 'skip' }] } for those waiting
      //   POST assistant/one       { set, change: index | 'look', do: 'keep' | 'remove' }: one change made
      //                            (change 'all', do 'keep': every change of the set not yet decided)
      //   POST assistant/archive   { id, on }: a set put away from the list, or back (id 'undone': those taken back)
      //   DELETE (or POST) assistant/wishlist  the wish list emptied (GET assistant has it: { count, parts })
      try {
        const ed = courseMcp.editors, b = req.method === 'POST' ? await readBody(req, 1e6) : {};
        if (!am[2] && req.method === 'GET') return json(res, ed.state(am[1]));
        if (am[2] === 'undo' && req.method === 'POST') return json(res, ed.undo(am[1], typeof b.id === 'string' ? b.id : ''));
        if (am[2] === 'approve' && req.method === 'POST') return json(res, ed.approve(am[1], b.on));
        if (am[2] === 'decide' && req.method === 'POST') return json(res, ed.decide(am[1], b.answers));
        if (am[2] === 'one' && req.method === 'POST') return json(res, ed.one(am[1], b));
        if (am[2] === 'archive' && req.method === 'POST') return json(res, ed.archive(am[1], b));
        if (am[2] === 'wishlist' && (req.method === 'DELETE' || req.method === 'POST')) return json(res, ed.clearWishlist(am[1]));
        return notFound(res);
      } catch (err) { return json(res, { error: err.message }, 400); }
    }
    if (p === '/api/courses') return json(res, { dir: BUILT_DIR, courses: findCourses() });
    // ---- helper mode (the Unreal game builds and exports courses through these: lib/helper.js)
    if (p === '/api/helper/ping') return json(res, { ok: true, helper: HELPER, version: VERSION, browser: !!findBrowser(), dir: BUILT_DIR, game: GAME_COURSES });
    if (p === '/api/helper/job') return json(res, jobState());
    if (p === '/api/helper/tile') {
      const q = (k) => +url.searchParams.get(k);
      const file = await ensureTile(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'), UA, url.searchParams.get('layer') || 'photo', q('z'), q('x'), q('y'));
      return json(res, { file });
    }
    if (p === '/api/helper/build') return json(res, buildState(url.searchParams.get('job') || ''));
    if (p === '/api/helper/progress' && req.method === 'POST') { helperProgress(await readBody(req).catch(() => ({}))); return json(res, { ok: true }); }
    if (p === '/api/helper/export' && req.method === 'POST') {
      const id = url.searchParams.get('course') || '';
      if (!courseFile(id)) return json(res, { error: 'No such course' }, 404);
      const r = startExport(id, HTTP_PORT, { visible: url.searchParams.get('visible') === '1' });
      return json(res, r, r.error ? 409 : 200);
    }
    // (the courses' pictures from the web, for courses put in the game before there were any: looked
    // up in the background, a few at a time; the game reads card.json when they're there)
    if (p === '/api/helper/cards' && req.method === 'POST') {
      const b = await readBody(req).catch(() => ({}));
      const ids = (Array.isArray(b.ids) ? b.ids : []).filter((id) => courseFile(String(id))).slice(0, 500);
      for (const id of ids) ensureCard(String(id), { force: !!b.force }).catch((err) => console.log(`[photo] ${id}: ${err.message}`));
      return json(res, { ok: true, looking: ids.length });
    }
    if (p === '/api/helper/card' && req.method === 'GET') {
      const id = url.searchParams.get('course') || '';
      if (!courseFile(id)) return json(res, { error: 'No such course' }, 404);
      return json(res, (await ensureCard(id)) || { file: null });
    }
    if (p === '/api/helper/cancel' && req.method === 'POST') { cancelExport(); return json(res, jobState()); }
    // (the queue: courses built and put in the game in the background - lib/queue.js)
    if (p === '/api/helper/queue' && req.method === 'GET') return json(res, queueState());
    if (p === '/api/helper/queue' && req.method === 'POST') {
      const b = await readBody(req);
      if (b.kind !== 'build' && !courseFile(b.courseId || '')) return json(res, { error: 'No such course' }, 404);
      const r = addToQueue(b);
      return json(res, r, r.error ? 400 : 200);
    }
    if (p === '/api/helper/queue/remove' && req.method === 'POST') return json(res, removeFromQueue(url.searchParams.get('id') || ''));
    if (p === '/api/helper/queue/retry' && req.method === 'POST') return json(res, retryInQueue(url.searchParams.get('id') || ''));
    if (p === '/api/helper/queue/clear' && req.method === 'POST') return json(res, clearFinished());
    if (p === '/api/helper/quit' && req.method === 'POST' && HELPER) { json(res, { ok: true }); cancelExport(); setTimeout(() => process.exit(0), 100); return; }
    // (the caddie's voice: the game's question put into words, heard and spoken - lib/caddie.js)
    if (p === '/api/helper/caddie') {
      initCaddie(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'));   // (the recorded voices are looked for there)
      return json(res, await caddieStatus());
    }
    if (p.startsWith('/api/helper/caddie/') && req.method === 'POST') {
      const b = await readBody(req);
      initCaddie(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'));
      try {
        if (p === '/api/helper/caddie/ask') return json(res, await caddieAsk(b));
        if (p === '/api/helper/caddie/hear') return json(res, await caddieHear(String(b.file || '')));
        if (p === '/api/helper/caddie/say') return json(res, await caddieSay({ text: b.text, voice: b.voice, speed: b.speed, trim: b.trim === true }));
        if (p === '/api/helper/caddie/warm') return json(res, caddieWarm({ brain: b.brain, voice: b.voice === false ? false : typeof b.voice === 'string' ? b.voice : true }));
        if (p === '/api/helper/caddie/pull') return json(res, caddiePull(b.model));
      } catch (err) { return json(res, { error: err.message }, err.code >= 400 && err.code < 600 ? err.code : 500); }
    }
    // (the commentators' lines for what's just happened in the round: lib/commentary.js)
    if (p === '/api/helper/commentary/script' && req.method === 'POST') {
      const b = await readBody(req);
      initCaddie(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'));   // (the recorded voices are looked for there)
      // (whole: Claude is likely to write all of it in a moment, the lead's call too - worth a short wait. Not with
      // recorded voices: they can only say what they've recorded)
      const script = commentaryScript({ event: b.event, round: b.round, id: b.id, mood: b.mood, count: b.count, level: b.level, voices: b.voices, facts: b.facts, metric: b.metric, name: b.name, skill: b.skill, handicap: b.handicap });
      return json(res, { ...script, whole: !script.recorded && claudeNext(b.brain) });
    }
    // (and a line of the moment, written by the caddie's model: there in a second or several, or not at all)
    if (p === '/api/helper/commentary/colour' && req.method === 'POST') {
      const b = await readBody(req);
      return json(res, await commentaryColour({ event: b.event, round: b.round, id: b.id, mood: b.mood, count: b.count, level: b.level, voices: b.voices, facts: b.facts, metric: b.metric, name: b.name, skill: b.skill, handicap: b.handicap, brain: b.brain }));
    }
    // (or most of what they say written by it: a hole's introduction, a shot, the score - lines as the script's)
    if (p === '/api/helper/commentary/talk' && req.method === 'POST') {
      const b = await readBody(req);
      return json(res, await commentaryTalk({ event: b.event, round: b.round, id: b.id, mood: b.mood, count: b.count, level: b.level, voices: b.voices, facts: b.facts, metric: b.metric, name: b.name, skill: b.skill, handicap: b.handicap, brain: b.brain, ...(b.waitMs > 0 ? { waitMs: Math.round(Math.min(15000, Number(b.waitMs))) } : {}) }));
    }
    let m;
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/data$/))) {
      const f = courseFile(m[1]);
      return f ? json(res, readCourseData(f)) : notFound(res);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/real$/))) {
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      return rf && fs.existsSync(rf) ? serveFile(res, path.dirname(rf), path.basename(rf)) : notFound(res);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/satellite$/))) {
      // Aerial imagery manifest (downloads the imagery the first time a course is opened)
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, { error: 'No real-world data for this course' }, 404);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const geo = geoFor(readCourseData(f), real);
      if (!geo) return json(res, { error: 'Course position unknown — re-run the import to enable imagery' }, 404);
      const satDir = rf.replace(/\.real\.json$/i, '.sat');
      const manifest = await withTask(m[1], 'imagery', () => ensureSatellite(satDir, geo, real.grid, reporter(m[1], 'imagery')));
      return json(res, manifest);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/imagery$/))) {
      // The aerial photos to choose from (every source, scored; which is in use and who picked it),
      // and (POST { provider }: a source, or 'auto' for the best) the player's pick. The course's
      // photo.jpg is made from it the next time the course is put in the game (exported).
      const cg = courseGeo(courseFile(m[1]));
      if (!cg) return json(res, { error: 'No real-world data for this course' }, 404);
      const log = reporter(m[1], 'imagery');
      if (req.method === 'POST') {
        const b = await readBody(req).catch(() => ({}));
        if (typeof b.provider !== 'string' || !/^\w+$/.test(b.provider)) return json(res, { error: 'Pick a source' }, 400);
        try {
          await withTask(m[1], 'imagery', () => chooseSatellite(cg.sat, cg.geo, cg.grid, b.provider, log));
        } catch (err) { return json(res, { error: err.message }, 400); }
        summaries.delete(courseFile(m[1]));
      } else if (!fs.existsSync(path.join(cg.sat, 'manifest.json'))) {
        // (a course whose photos weren't downloaded yet: now)
        await withTask(m[1], 'imagery', () => ensureSatellite(cg.sat, cg.geo, cg.grid, log));
      }
      const ch = await withTask(m[1], 'imagery', () => imageryChoices(cg.sat, cg.geo, cg.grid, log));
      return json(res, ch ? { ...ch, candidates: ch.candidates.map((c) => ({ ...c, thumbUrl: c.thumb ? `/api/courses/${m[1]}/imagery/${c.thumb}` : null })) } : { candidates: [] });
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/imagery\/(thumb_\w+\.png)$/))) {
      const f = courseFile(m[1]);
      return f ? serveFile(res, satDir(f), m[2]) : notFound(res);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/paths$/))) {
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, []);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const cd = readCourseData(f);
      const geo = geoFor(cd, real);
      if (!geo) return json(res, []);
      // (the course's own once saved from the course editor - drawn, moved or aligned there - else the map's)
      const own = ownPaths(real);
      if (own) return json(res, own);
      const oob = (cd.pOOB?.coords || []).map((c) => [c.x, c.z]);
      return json(res, await withTask(m[1], 'paths', () => ensurePaths(rf.replace(/\.real\.json$/i, '.sat'), geo, real.grid, oob, reporter(m[1], 'paths'))));
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/heather$/))) {
      // The tall grass the game found in the aerial photo, saved by the game so the editor can show
      // it ({ minX, maxZ, res, w, h, runs: [start, length, ...] over the grid, row by row })
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, { runs: null });
      const satDir = rf.replace(/\.real\.json$/i, '.sat'), file = path.join(satDir, 'heather.json');
      if (req.method === 'PUT') {
        const b = await readBody(req, 2e7).catch(() => null);
        const fin = (v) => Number.isFinite(v) && Math.abs(v) < 1e6;
        const ok = b && ['minX', 'maxZ', 'res'].every((k) => fin(b[k])) && b.res > 0 && Number.isInteger(b.w) && Number.isInteger(b.h) && b.w > 0 && b.h > 0 && b.w * b.h < 6e7
          && Array.isArray(b.runs) && b.runs.length % 2 === 0 && b.runs.length < 4e6 && b.runs.every((v) => Number.isInteger(v) && v >= 0 && v <= b.w * b.h);
        if (!ok) return json(res, { error: 'Bad tall grass map' }, 400);
        fs.mkdirSync(satDir, { recursive: true });
        fs.writeFileSync(file, JSON.stringify({ minX: b.minX, maxZ: b.maxZ, res: b.res, w: b.w, h: b.h, runs: b.runs }));
        return json(res, { ok: true });
      }
      if (!fs.existsSync(file)) return json(res, { runs: null });
      return json(res, JSON.parse(fs.readFileSync(file, 'utf8')));
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/phototrees$/))) {
      // Trees the game saw in the aerial photo, saved by the game so the editor shows the same ones
      // ({ version, trees: [[x, z, height, radius], ...] }; an older version's are found again)
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, { trees: null });
      const satDir = rf.replace(/\.real\.json$/i, '.sat'), file = path.join(satDir, 'phototrees.json');
      if (req.method === 'PUT') {
        const b = await readBody(req, 4e6).catch(() => null);
        const r2 = (v) => Math.round(v * 100) / 100;
        const trees = Array.isArray(b?.trees) ? b.trees.slice(0, 60000).filter((t) => Array.isArray(t) && t.length === 4 && t.every(Number.isFinite)).map((t) => t.map(r2)) : null;
        if (!trees) return json(res, { error: 'Bad tree list' }, 400);
        fs.mkdirSync(satDir, { recursive: true });
        fs.writeFileSync(file, JSON.stringify({ version: PHOTO_TREES_VERSION, trees }));
        return json(res, { ok: true });
      }
      if (!fs.existsSync(file)) return json(res, { trees: null });
      const saved = JSON.parse(fs.readFileSync(file, 'utf8'));
      return json(res, saved.version === PHOTO_TREES_VERSION ? saved : { trees: null });
    }
    if ((m = p.match(/^\/api\/export\/([\w-]+)\/(heightmap\.png|photo\.jpg|layer_[a-z]+\.png|trees\.json|holes\.json|course\.json|tree_\d+\.glb|tree_\d+_leaves\.png|tree_\d+_bark\.jpg|tree_\d+_bark_n\.jpg|tree_models\.json|grass_tuft\.glb|water\.glb|water\.json|water_bodies\.json|sea\.glb|sea\.json|props_[a-z_]+\.glb|props\.json|play\.json|surfaces\.png|boulders\.json|parking\.json|farland\.json|farland_heights\.bin|far_\d\.jpg|photo_shift\.json|photo_colour\.png)$/)) && req.method === 'PUT') {
      // A course exported for Unreal Engine (public/js/export-unreal.js), written to exports/<id>/
      // and to the game's own courses folder (Documents\OpenTeeGolf\Courses\<id>\)
      if (!courseFile(m[1])) return json(res, { error: 'No such course' }, 404);
      const body = await readRaw(req, 300e6).catch(() => null);
      if (!body) return json(res, { error: 'Too big' }, 413);
      const dir = EXPORTS ? path.join(EXPORTS, m[1]) : null;
      if (dir) { fs.mkdirSync(dir, { recursive: true }); fs.writeFileSync(path.join(dir, m[2]), body); }
      const game = path.join(GAME_COURSES, m[1]);
      fs.mkdirSync(game, { recursive: true });
      fs.writeFileSync(path.join(game, m[2]), body);
      // (a full export's paths and car parks are the course's as it stands: the quick update's own copies of them go)
      if (m[2] === 'props.json') for (const n of ['paths_edit.json', 'parking_edit.json', 'heightmap_original.png']) fs.rmSync(path.join(game, n), { force: true });
      // (the export's last file: the course's picture from the web beside it, and tree models it
      // didn't write gone - see staleTreeFiles)
      if (m[2] === 'course.json') {
        for (const d of [dir, game]) if (d) for (const n of staleTreeFiles(d)) fs.rmSync(path.join(d, n), { force: true });
        ensureCard(m[1]).catch((err) => console.log(`[photo] ${m[1]}: ${err.message}`));
      }
      return json(res, { ok: true, path: dir ? path.join(dir, m[2]) : null, game: path.join(game, m[2]) });
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/bunkers$/)) && req.method === 'PUT') {
      // Bunkers lined up with their hollows or the aerial photo (public/js/bunkerfit.js): the
      // course's bunker list ({ bunker: [{ pts, hole, fit?, osm? }] }; osm: the map's own outline)
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, { error: 'No map data' }, 404);
      const b = await readBody(req, 20e6).catch(() => null);
      const fin = Number.isFinite, r2 = (v) => Math.round(v * 100) / 100;
      const ptsOk = (p) => Array.isArray(p) && p.length >= 3 && p.length < 5000 && p.every((q) => fin(q?.[0]) && fin(q?.[1]));
      const list = Array.isArray(b?.bunker) && b.bunker.length < 20000 && b.bunker.every((w) => ptsOk(w?.pts) && (!w.osm || ptsOk(w.osm)))
        ? b.bunker.map((w) => ({
          hole: !!w.hole, pts: w.pts.map((q) => [r2(q[0]), r2(q[1])]),
          ...(w.fit === 2 || w.fit === 'user' ? { fit: w.fit } : {}), ...(w.osm ? { osm: w.osm.map((q) => [r2(q[0]), r2(q[1])]) } : {}),
          // (where a bunker the map leaves out came from: traced from the photo, generated, the player's)
          ...(['photo', 'gen', 'user'].includes(w.src) ? { src: w.src, ...(fin(w.conf) ? { conf: w.conf } : {}), ...(fin(w.forHole) ? { forHole: w.forHole } : {}), ...(w.ok ? { ok: true } : {}) } : {}),
        })) : null;
      if (!list) return json(res, { error: 'Bad bunker list' }, 400);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      real.features = { ...(real.features || {}), bunker: list };
      fs.writeFileSync(rf, JSON.stringify(real));
      return json(res, { ok: true });
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/riverbanks$/)) && req.method === 'PUT') {
      // Rivers fitted to the aerial photo by the game (public/js/riverbanks.js): the course's water
      // list with its streams' outlines replaced ({ water: [{ pts, hole, flow?, banks?, sea? }] })
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, { error: 'No map data' }, 404);
      const b = await readBody(req, 20e6).catch(() => null);
      const fin = Number.isFinite, r2 = (v) => Math.round(v * 100) / 100;
      const water = Array.isArray(b?.water) && b.water.length < 20000 && b.water.every((w) => Array.isArray(w?.pts) && w.pts.length >= 3 && w.pts.every((q) => fin(q?.[0]) && fin(q?.[1])))
        ? b.water.map((w) => ({ hole: !!w.hole, pts: w.pts.map((q) => [r2(q[0]), r2(q[1])]), ...(w.flow ? { flow: true } : {}), ...(w.banks ? { banks: true } : {}), ...(w.sea ? { sea: true } : {}) })) : null;
      if (!water) return json(res, { error: 'Bad water list' }, 400);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      real.features = { ...(real.features || {}), water };
      fs.writeFileSync(rf, JSON.stringify(real));
      return json(res, { ok: true });
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/roads$/))) {
      // Public roads round the course (drawn by the game where its terrain reaches)
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      const none = { yellowCentre: false, roads: [] };
      if (!rf || !fs.existsSync(rf)) return json(res, none);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const cd = readCourseData(f);
      const geo = geoFor(cd, real);
      if (!geo) return json(res, none);
      const oob = (cd.pOOB?.coords || []).map((c) => [c.x, c.z]);
      return json(res, await withTask(m[1], 'roads', () => ensureRoads(rf.replace(/\.real\.json$/i, '.sat'), geo, real.grid, oob, reporter(m[1], 'roads'))));
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/parking$/))) {
      // Car parks (their bays and cars are laid out by the game)
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      const none = { lots: [], aisles: [], spaces: [] };
      if (!rf || !fs.existsSync(rf)) return json(res, none);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const geo = geoFor(readCourseData(f), real);
      if (!geo) return json(res, none);
      const mapped = await withTask(m[1], 'parking', () => ensureParking(rf.replace(/\.real\.json$/i, '.sat'), geo, real.grid, reporter(m[1], 'parking')));
      // (the car parks the course editor has - the map's moved, its own drawn or found in the photo - in place of the map's)
      const own = ownLots(real);
      return json(res, own ? { ...mapped, lots: own } : mapped);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/buildings$/))) {
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, []);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const geo = geoFor(readCourseData(f), real);
      if (!geo) return json(res, []);
      const list = await withTask(m[1], 'buildings', () => ensureBuildings(rf.replace(/\.real\.json$/i, '.sat'), geo, real.grid, reporter(m[1], 'buildings')));
      // (a lost course: the buildings in play taken out - see tidyLost)
      if (await lostTidy(f, rf.replace(/\.real\.json$/i, '.sat'), geo)) { try { return json(res, JSON.parse(fs.readFileSync(path.join(rf.replace(/\.real\.json$/i, '.sat'), 'buildings.json'), 'utf8'))); } catch { /* as downloaded */ } }
      return json(res, list);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/pools$/))) {
      // Swimming pools: the map's and the aerial photo's (after the photo and the buildings)
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, []);
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const geo = geoFor(readCourseData(f), real);
      if (!geo) return json(res, []);
      return json(res, await withTask(m[1], 'pools', () => ensurePools(rf.replace(/\.real\.json$/i, '.sat'), geo, real.grid, real.features || {}, reporter(m[1], 'pools'))));
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/canopy$/))) {
      // Tree heights (downloaded the first time a course is opened); the grid itself is canopy.bin
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, { available: false });
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const geo = geoFor(readCourseData(f), real);
      if (!geo) return json(res, { available: false });
      const canopy = await withTask(m[1], 'canopy', () => ensureCanopy(satDir(f), geo, real.grid, reporter(m[1], 'canopy')));
      await lostTidy(f, satDir(f), geo);
      return json(res, canopy);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/farland$/))) {
      // The land out to the horizon: elevation and a photo for 40 km around the course (downloaded
      // the first time); the heights themselves are farland.bin, the photo far_*.jpg
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf || !fs.existsSync(rf)) return json(res, { available: false });
      const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
      const geo = geoFor(readCourseData(f), real);
      if (!geo) return json(res, { available: false });
      try {
        return json(res, { available: true, ...(await withTask(m[1], 'farland', () => ensureFarLand(satDir(f), geo, real.grid, reporter(m[1], 'farland'), farHalfFor(readCourseData(f)?.GolfSimBuilder?.farKm)))) });
      } catch (err) {
        console.warn(`Distant land unavailable: ${err.message}`);
        return json(res, { available: false, error: err.message });
      }
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/farland\.bin$/))) {
      const f = courseFile(m[1]);
      return f ? serveFile(res, satDir(f), 'farland.bin') : notFound(res);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/canopy\.bin$/))) {
      const f = courseFile(m[1]);
      return f ? serveFile(res, satDir(f), 'canopy.bin') : notFound(res);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/satellite\/([\w.-]+\.jpg)$/))) {
      const f = courseFile(m[1]);
      const rf = f && realFile(f);
      if (!rf) return notFound(res);
      const dir = rf.replace(/\.real\.json$/i, '.sat');
      if (req.method === 'PUT' && /^photo_clean_\w+\.jpg$/.test(m[2])) {
        // The game's copy of the photo with the shadows taken out (for courses coloured by the
        // photo); the original photos stay as they are. Only the newest copy is kept.
        const body = await readRaw(req, 80e6).catch(() => null);
        if (!body || body[0] !== 0xff || body[1] !== 0xd8) return json(res, { error: 'Not a JPEG' }, 400);
        fs.mkdirSync(dir, { recursive: true });
        for (const old of fs.readdirSync(dir)) if (/^photo_clean_\w+\.jpg$/.test(old)) fs.rmSync(path.join(dir, old), { force: true });
        fs.writeFileSync(path.join(dir, m[2]), body);
        return json(res, { ok: true });
      }
      return serveFile(res, dir, m[2]);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/photo$/))) {
      const f = courseFile(m[1]);
      if (!f) return notFound(res);
      const dir = path.dirname(f);
      if (req.method === 'PUT') {
        // A picture chosen by the player (raw image bytes)
        const type = (req.headers['content-type'] || '').split(';')[0];
        const ext = { 'image/jpeg': 'jpg', 'image/png': 'png', 'image/webp': 'webp', 'image/gif': 'gif' }[type];
        if (!ext) return json(res, { error: 'Pick a JPG, PNG, WebP or GIF picture' }, 400);
        const chunks = []; let size = 0;
        for await (const c of req) { size += c.length; if (size > 1.2e7) return json(res, { error: 'Picture is too large (12 MB max)' }, 413); chunks.push(c); }
        return json(res, savePhoto(dir, Buffer.concat(chunks), ext, { source: 'user', credit: '' }));
      }
      const force = req.method === 'POST'; // look it up again
      const meta = await ensurePhoto(dir, photoInfo(f), { force, log: (msg) => console.log(`[photo] ${msg}`) });
      if (force || url.searchParams.has('meta')) return json(res, meta || { file: null });
      return meta?.file ? serveFile(res, dir, meta.file) : notFound(res);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/refs(?:\/([\w-]+)(?:\/([\w.-]+))?)?$/))) {
      // Photos of the real course, what Claude saw in them and the wish list (lib/photoref.js):
      //   GET  refs                  the photos, suggestions, notes, wish list, and the job running
      //   PUT  refs/photo            a picture of the player's (raw image bytes; ?caption=)
      //   POST refs/find             look for pictures on the web
      //   POST refs/look             Claude looks at them ({ ids? })
      //   POST refs/mark             { suggestions: [{ id, state }] }
      //   GET  refs/wishlist         the wish list as text; DELETE empties it
      //   GET  refs/img/<file>       a picture
      //   POST refs/photo/<id>       { pos, heading, hole }; DELETE takes it out
      // Off unless OTG_PHOTO_REFS=1: asking Claude costs more than it gives for now. The editor's
      // panel stays hidden while this says so, and nothing here can reach Claude or the web.
      if (process.env.OTG_PHOTO_REFS !== '1') return json(res, { disabled: true, error: 'Photos of the real course are turned off' }, !m[2] && req.method === 'GET' ? 200 : 403);
      const f = courseFile(m[1]);
      const cg = f && courseGeo(f);
      if (!cg) return json(res, { error: 'No real-world data for this course' }, 404);
      const dir = cg.sat, [, , what, arg] = m;
      const info = photoInfo(f), ctx = { geo: cg.geo, grid: cg.grid, holes: holeList(readCourseData(f)) };
      // (what's built there already: worked out when Claude is asked, not on every request)
      ctx.built = () => builtThings(dir, JSON.parse(fs.readFileSync(realFile(f), 'utf8')), ctx.holes);
      const log = (msg) => console.log(`[refs] ${m[1]}: ${msg}`);
      const done = (r) => json(res, r, r?.error ? 400 : 200);
      if (!what && req.method === 'GET') return json(res, refsState(dir));
      if (what === 'img' && arg) { const file = refFile(dir, arg); return file ? serveFile(res, path.dirname(file), arg) : notFound(res); }
      if (what === 'photo' && !arg && req.method === 'PUT') {
        const body = await readRaw(req, 1.2e7).catch(() => null);
        if (!body) return json(res, { error: 'That picture is too large (12 MB at most)' }, 413);
        return done(addPhoto(dir, body, { source: 'upload', caption: url.searchParams.get('caption') || '' }, ctx));
      }
      if (what === 'photo' && arg && req.method === 'POST') return done(updatePhoto(dir, arg, await readBody(req).catch(() => ({})), ctx));
      if (what === 'photo' && arg && req.method === 'DELETE') return done(removePhoto(dir, arg));
      if (what === 'find' && req.method === 'POST') return done(findPhotos(dir, info, ctx, log));
      if (what === 'look' && req.method === 'POST') {
        const b = await readBody(req).catch(() => ({}));
        return done(lookAtPhotos(dir, info, ctx, { ids: Array.isArray(b.ids) ? b.ids.map(String) : null, log }));
      }
      if (what === 'mark' && req.method === 'POST') return done(markSuggestions(dir, (await readBody(req, 1e6).catch(() => ({}))).suggestions));
      if (what === 'wishlist' && req.method === 'DELETE') return done(clearWishlist(dir));
      if (what === 'wishlist') return json(res, wishlistText(dir, info, VERSION));
      return notFound(res);
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/aerial$/))) {
      // The middle tile of the downloaded aerial imagery, for menu cards without a photo
      const f = courseFile(m[1]);
      const sd = f && satDir(f);
      let man = null;
      try { man = JSON.parse(fs.readFileSync(path.join(sd, 'manifest.json'), 'utf8')); } catch { return notFound(res); }
      const chunks = man.chunks || [];
      const mid = chunks[Math.floor(chunks.length / 2)];
      return mid ? serveFile(res, sd, mid.file) : notFound(res);
    }
    if (p === '/api/events') {
      res.writeHead(200, { 'Content-Type': 'text/event-stream', 'Cache-Control': 'no-cache', Connection: 'keep-alive' });
      res.write(`event: lm\ndata: ${JSON.stringify(lmState)}\n\n`);
      if (mevo) res.write(`event: mevo\ndata: ${JSON.stringify({ state: mevo.state, mode: mevo.mode, ...mevo.info })}\n\n`);
      sseClients.add(res);
      // (the game itself, as opposed to the setup page: while none is open the Mevo+ is disarmed)
      const isGame = url.searchParams.get('game') === '1';
      if (isGame) gameClients.add(res);
      const ping = setInterval(() => res.write(': ping\n\n'), 20000);
      req.on('close', () => {
        clearInterval(ping); sseClients.delete(res);
        if (isGame && gameClients.delete(res) && !gameClients.size) { gameTurn = false; applyTurn(); }
      });
      return;
    }
    // ---- a round in Unreal Engine (unreal/play_course.py): start it on a course exported for
    // Unreal, then Unreal asks for the state (and the last shot's path) a few times a second
    if (p === '/api/unreal/start' && req.method === 'POST') {
      const b = await readBody(req);
      const f = courseFile(b.course);
      if (!f) return json(res, { error: 'No such course' }, 404);
      const exportDir = path.join(EXPORTS, b.course);
      if (!fs.existsSync(path.join(exportDir, 'course.json'))) return json(res, { error: 'Export the course for Unreal first (Ctrl+Shift+U in the game)' }, 409);
      try {
        unrealRound = new UnrealRound({ id: b.course, dataFile: f, realFile: realFile(f), exportDir, startHole: +b.hole || 1 });
      } catch (err) {
        console.error('[unreal] start failed:', err);
        return json(res, { error: err.message }, 500);
      }
      console.log(`[unreal] round started: ${unrealRound.course.name}, hole ${unrealRound.hole().number}`);
      gameTurn = true; applyTurn();
      return json(res, unrealRound.state());
    }
    if (p === '/api/unreal/state') {
      if (!unrealRound) return json(res, { error: 'No round' }, 404);
      unrealRound.seen = Date.now();
      return json(res, unrealRound.state());
    }
    if (p === '/api/unreal/next' && req.method === 'POST') {
      if (!unrealRound) return json(res, { error: 'No round' }, 404);
      unrealRound.nextHole();
      return json(res, unrealRound.state());
    }
    if (p === '/api/unreal/stop' && req.method === 'POST') {
      if (unrealRound) console.log('[unreal] round stopped');
      unrealRound = null;
      if (!gameClients.size) { gameTurn = false; applyTurn(); }
      return json(res, { ok: true });
    }
    if (p === '/api/turn' && req.method === 'POST') {
      // The game says whether it's the player's turn to hit (with the club and distance, so the
      // Mevo+ arms in the right mode)
      const b = await readBody(req);
      if (b.club) player.Club = String(b.club);
      if (b.distanceToTarget != null) player.DistanceToTarget = +b.distanceToTarget || 0;
      gameTurn = !!b.ready;
      applyTurn();
      relayPlayerChanged();
      return json(res, { ok: true, state: mevo?.state || 'off' });
    }
    if (p === '/api/player' && req.method === 'POST') {
      const b = await readBody(req);
      if (b.club) player.Club = String(b.club);
      if (b.handed) player.Handed = b.handed === 'LH' ? 'LH' : 'RH';
      if (b.distanceToTarget != null) player.DistanceToTarget = +b.distanceToTarget || 0;
      for (const s of lmSockets) sendPlayer(s);
      mevo?.setMode(mevoMode());
      relayPlayerChanged();
      return json(res, { ok: true, player });
    }
    if (p === '/api/mevo') {
      // Mevo+ setup page: connection, live device status and the saved setup
      return json(res, {
        connection: settings.lm.connection, host: settings.lm.host,
        state: mevo?.state || 'off', info: mevo?.info || {}, mode: mevo?.mode || null, off: mevoOff,
        setup: { ...DEFAULT_SETUP, ...settings.lm.setup, armOnTurn: armOnTurn() }, custom: !!settings.lm.setup,
      });
    }
    if (p === '/api/mevo/setup' && req.method === 'POST') {
      const b = await readBody(req);
      const num = (v, lo, hi, d) => (Number.isFinite(+v) ? Math.min(hi, Math.max(lo, +v)) : d);
      const d = DEFAULT_SETUP;
      settings.lm.setup = {
        distanceM: num(b.distanceM, 1.5, 6, d.distanceM), surfaceIn: num(b.surfaceIn, 0, 10, d.surfaceIn),
        teeHeightIn: num(b.teeHeightIn, 0, 4, d.teeHeightIn), tiltTarget: num(b.tiltTarget, -10, 25, d.tiltTarget), ballType: b.ballType ? 1 : 0,
        trackPct: num(b.trackPct, 0.6, 1, d.trackPct), mode: 'auto', // (by club; there's no other choice now)
        fast: !!b.fast, fastWait: fastWaitOf(b.fastWait),
      };
      if (typeof b.armOnTurn === 'boolean') settings.lm.armOnTurn = b.armOnTurn;
      saveSettings();
      applyTurn();
      if (mevo && !armOnTurn() && mevo.state === 'idle') mevo.setArmed(true).catch(() => {});
      if (mevo) {
        try {
          await mevo.applySetup(settings.lm.setup);
          mevo.setMode(mevoMode());
        } catch (err) { return json(res, { error: err.message }, 502); }
      }
      return json(res, { ok: true, setup: settings.lm.setup });
    }
    if (p === '/api/mevo/camera' && req.method === 'POST') {
      const b = await readBody(req);
      // (armed or not: the camera board streams either way, and with "arm only on my turn" the
      // Mevo+ sits disarmed while you line up on the setup page)
      if (!mevo?.sock || !['ready', 'idle', 'shot', 'arming'].includes(mevo.state)) return json(res, { error: 'The Mevo+ is not connected directly' }, 409);
      try { await mevo.camera(!!b.on); } catch (err) { return json(res, { error: err.message }, 502); }
      return json(res, { ok: true, info: mevo.info });
    }
    if (p === '/api/mevo/power' && req.method === 'POST') {
      // { connect: false } disarms and hangs up; { connect: true } connects again;
      // { armed: false | true } stays connected but stops / starts detecting shots
      const b = await readBody(req);
      if (settings.lm.connection !== 'direct') return json(res, { error: 'The Mevo+ is not connected directly' }, 409);
      try {
        if (b.connect === false) {
          mevoOff = true;
          const m = mevo;
          mevo = null;
          await m?.disconnect();
          broadcast('mevo', { state: 'off', mode: null });
          startMevo();
        } else if (b.connect === true) {
          mevoOff = false;
          if (!mevo) startMevo();
        } else if (typeof b.armed === 'boolean') {
          if (!mevo) return json(res, { error: 'The Mevo+ is disconnected' }, 409);
          await mevo.setArmed(b.armed);
        }
      } catch (err) { return json(res, { error: err.message }, 502); }
      return json(res, { ok: true, state: mevo?.state || 'off' });
    }
    if (p === '/api/version') {
      // This version, and the newest release if it's newer (checked on GitHub every few hours)
      let update = null;
      try { update = await checkForUpdate({ force: url.searchParams.get('check') === '1' }); } catch (err) { update = { error: err.message }; }
      return json(res, { version: VERSION, update, canInstall: canInstall() });
    }
    if (p === '/api/update/install' && req.method === 'POST') {
      // Download and install the newest release, then restart (progress as 'update' events)
      try {
        const r = await installUpdate((p2) => broadcast('update', p2));
        broadcast('update', { stage: 'restart', msg: `Restarting with ${r.version}…` });
        json(res, { ok: true, version: r.version });
        console.log(`Updating to ${r.version}: the game restarts in a moment.`);
        setTimeout(() => process.exit(0), 800);
      } catch (err) {
        broadcast('update', { stage: 'error', msg: err.message });
        json(res, { error: err.message }, 400);
      }
      return;
    }
    if (p === '/api/mevo/log') {
      res.writeHead(200, { 'Content-Type': 'text/plain; charset=utf-8', 'Content-Disposition': 'attachment; filename="mevo-log.txt"' });
      return fs.createReadStream(MEVO_LOG).on('error', () => res.end('(no log yet)')).pipe(res);
    }
    if (p === '/api/mevo/video') return proxyMevoVideo(req, res);
    if (p === '/api/profiles') {
      // The players' profiles (name, colour, handicap, hand, tees, and their round history), kept
      // in data/profiles.json so they're there every time, whichever browser opens the game
      const file = path.join(path.dirname(SETTINGS_FILE), 'profiles.json');
      if (req.method === 'PUT') {
        const b = await readBody(req, 2e6).catch(() => null);
        if (!Array.isArray(b?.profiles) || b.profiles.length > 64) return json(res, { error: 'Bad profiles' }, 400);
        const str = (v, n) => String(v ?? '').slice(0, n);
        const profiles = b.profiles.filter((x) => x && typeof x.id === 'string' && str(x.name, 40).trim()).map((x) => ({
          id: str(x.id, 40), name: str(x.name, 40).trim(), colour: /^#[0-9a-f]{6}$/i.test(x.colour) ? x.colour : '#e53935',
          handicap: Number.isFinite(+x.handicap) ? Math.max(-10, Math.min(54, +x.handicap)) : 0,
          hand: x.hand === 'LH' ? 'LH' : 'RH', tee: str(x.tee, 20),
          rounds: Array.isArray(x.rounds) ? x.rounds.slice(-200).map((r) => ({ at: +r.at || 0, course: str(r.course, 80), holes: +r.holes || 0, strokes: +r.strokes || 0, par: +r.par || 0, format: str(r.format, 20) })) : [],
        }));
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, JSON.stringify({ profiles }, null, 1));
        return json(res, { profiles });
      }
      try { return json(res, JSON.parse(fs.readFileSync(file, 'utf8'))); } catch { return json(res, { profiles: [] }); }
    }
    if (p === '/api/lm') {
      // How shots arrive: FS Golf (OpenConnect), the Mevo+ directly, a Bluetooth monitor's bridge or FRP
      if (req.method === 'POST') {
        const b = await readBody(req);
        if (CONNECTIONS.includes(b.connection)) settings.lm.connection = b.connection;
        if (typeof b.frpUrl === 'string' && /^wss?:\/\/[\w.\-\[\]:]{1,100}(\/[\w.\-\/]*)?$/.test(b.frpUrl)) settings.lm.frpUrl = b.frpUrl;
        if (typeof b.host === 'string' && /^[\w.-]{1,64}$/.test(b.host)) settings.lm.host = b.host;
        if (Number.isInteger(b.port) && b.port > 0 && b.port < 65536) settings.lm.port = b.port;
        if (Number.isInteger(b.videoPort) && b.videoPort > 0 && b.videoPort < 65536) settings.lm.videoPort = b.videoPort;
        saveSettings();
        mevoOff = false;
        startMevo();
      }
      return json(res, { settings: settings.lm, state: lmState });
    }
    if (p === '/api/test-shot' && req.method === 'POST') {
      // Accepts the same BallData shape a launch monitor sends.
      const b = await readBody(req);
      const shot = toShot({ DeviceID: 'Test', BallData: b.BallData || b }, 'test');
      broadcast('shot', shot);
      return json(res, { ok: true, shot });
    }
    // ---- lost courses: rebuilt from an old aerial photo (lib/lostcourse.js, public/lost.html)
    if (p === '/api/lost' && req.method === 'GET') return json(res, { projects: listProjects() });
    if (p === '/api/lost' && req.method === 'POST') {
      const b = await readBody(req, 8e7);
      try { return json(res, createProject(b)); } catch (err) { return json(res, { error: err.message }, 400); }
    }
    if ((m = p.match(/^\/api\/lost\/([a-z0-9-]+)$/))) {
      if (req.method === 'DELETE') { try { deleteProject(m[1]); return json(res, { ok: true }); } catch (err) { return json(res, { error: err.message }, 404); } }
      let proj = readProject(m[1]);
      if (!proj) return notFound(res);
      if (req.method === 'PUT') {
        try { proj = saveProject(m[1], await readBody(req, 2e6)); } catch (err) { return json(res, { error: err.message }, 400); }
      }
      let fit = null;
      try { const a = alignment(proj); fit = { affine: a.affine, rms: a.rms, errors: a.errors, mPerPx: Math.round(a.mPerPx * 100) / 100 }; } catch (err) { fit = { error: err.message }; }
      return json(res, { ...proj, fit, built: proj.courseId && courseFile(proj.courseId) ? proj.courseId : null });
    }
    if ((m = p.match(/^\/api\/lost\/([a-z0-9-]+)\/photo$/))) {
      if (!readProject(m[1])) return notFound(res);
      return serveFile(res, path.dirname(photoFile(m[1])), 'photo.jpg');
    }
    if ((m = p.match(/^\/api\/lost\/([a-z0-9-]+)\/build$/)) && req.method === 'POST') {
      const proj = readProject(m[1]);
      if (!proj) return notFound(res);
      try { alignment(proj); } catch (err) { return json(res, { error: err.message }, 400); }
      if (!proj.holes.length) return json(res, { error: 'Click at least one hole first' }, 400);
      const args = { osmType: 'lost', osmId: proj.id, name: proj.name, location: proj.location || '' };
      // (the game's queue: built in the background and put in the game; without the game, here and now)
      if (HELPER) { const r = addToQueue({ kind: 'build', name: proj.name, args }); return json(res, r, r.error ? 400 : 200); }
      const jobId = Date.now().toString(36);
      const log = (msg, extra) => { if (msg) console.log(`[lost] ${msg}`); broadcast('build', { jobId, msg, ...extra }); };
      runBuild(args, log)
        .then((r) => broadcast('build', { jobId, done: true, courseId: r.courseId, needsReview: r.needsReview }))
        .catch((err) => { console.error(err); broadcast('build', { jobId, error: err.message }); });
      return json(res, { jobId });
    }
    // ---- the player's own terrain files (GeoTIFF heights: lib/terrainfiles.js): a build uses them where they cover the course
    if (p === '/api/terrain' && req.method === 'GET') {
      const lat = parseFloat(url.searchParams.get('lat')), lon = parseFloat(url.searchParams.get('lon'));
      return json(res, { dir: terrainDir(), files: await listTerrainFiles({ lat, lon }) });
    }
    // (the game's file window: { path } on this computer. Only for the game, and only as JSON, which a
    // web page elsewhere can't send here)
    if (p === '/api/terrain' && req.method === 'POST' && HELPER) {
      if (!/^application\/json\b/i.test(req.headers['content-type'] || '')) return json(res, { error: 'JSON only' }, 415);
      try { return json(res, { name: await addTerrainFile((await readBody(req)).path) }); } catch (err) { return json(res, { error: err.message }, 400); }
    }
    if ((m = p.match(/^\/api\/terrain\/([^/]+)$/)) && (req.method === 'PUT' || req.method === 'DELETE')) {
      let name = '';
      try { name = decodeURIComponent(m[1]); } catch { /* refused below */ }
      try {
        if (req.method === 'DELETE') { deleteTerrainFile(name); return json(res, { ok: true }); }
        return json(res, { name: await saveTerrainFile(name, req) });
      } catch (err) { return json(res, { error: err.message }, 400); }
    }
    // ---- course builder
    if (p === '/api/builder/search') {
      const q = (url.searchParams.get('q') || '').trim();
      if (q.length < 3) return json(res, { error: 'Type at least 3 letters' }, 400);
      const results = await withForeground(() => searchCourses(q));
      const built = findCourses();
      for (const r of results) r.built = built.find((c) => c.osmId === r.osmId)?.id || null;
      return json(res, { results });
    }
    if (p === '/api/builder/where') {
      const lat = +url.searchParams.get('lat'), lon = +url.searchParams.get('lon');
      if (!Number.isFinite(lat) || !Number.isFinite(lon)) return json(res, { error: 'Bad position' }, 400);
      return json(res, { location: await placeName(lat, lon).catch(() => '') });
    }
    if (p === '/api/builder/world') {
      // Every golf course in OpenStreetMap, for the builder's map ([[lat, lon, n/w/r, id, name]]),
      // gathered in the background: the ones after the first `from`, and how far it has got
      return json(res, worldCourses(Math.max(0, +url.searchParams.get('from') || 0)));
    }
    if (p === '/api/builder/check') {
      const id = url.searchParams.get('id');
      // (area=minlat,minlon,maxlat,maxlon: the box the player drew round it)
      const a = (url.searchParams.get('area') || '').split(',').map(Number);
      const area = a.length === 4 ? { minlat: a[0], minlon: a[1], maxlat: a[2], maxlon: a[3] } : null;
      return json(res, await withForeground(() => checkCourse(url.searchParams.get('type'), id, (msg) => broadcast('check', { osmId: +id, msg }), area)));
    }
    if (p === '/api/builder/build' && req.method === 'POST') {
      const b = await readBody(req);
      const jobId = Date.now().toString(36);
      const log = (msg, extra) => { if (msg) console.log(`[build] ${msg}`); broadcast('build', { jobId, msg, ...extra }); };
      runBuild(b, log)
        .then((r) => broadcast('build', { jobId, done: true, courseId: r.courseId, needsReview: r.needsReview }))
        .catch((err) => { console.error(err); broadcast('build', { jobId, error: err.message }); });
      return json(res, { jobId });
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/update$/)) && req.method === 'POST') {
      const f = courseFile(m[1]);
      if (!(f && readCourseData(f))?.GolfSimBuilder?.osmId) return json(res, { error: 'This course was not made with the builder, so it has no OpenStreetMap source' }, 400);
      const jobId = Date.now().toString(36);
      const log = (msg, extra) => { if (msg) console.log(`[update] ${msg}`); broadcast('build', { jobId, msg, ...extra }); };
      runUpdate(m[1], log)
        .then((r) => broadcast('build', { jobId, done: true, courseId: r.courseId, needsReview: r.needsReview }))
        .catch((err) => { console.error(err); broadcast('build', { jobId, error: err.message }); });
      return json(res, { jobId });
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)$/)) && req.method === 'PUT') {
      // Editor save: the course file plus the mapped shapes (terrain is kept)
      const f = courseFile(m[1]);
      if (!f || !isEditable(f)) return json(res, { error: 'Only courses made with the builder can be edited' }, 403);
      const b = await readBody(req, 5e7);
      if (!b.course?.Holes) return json(res, { error: 'Missing course data' }, 400);
      courseHistory.before(m[1]);
      fs.writeFileSync(f, JSON.stringify(b.course, null, 1));
      const rf = realFile(f);
      if (b.features && fs.existsSync(rf)) {
        const real = JSON.parse(fs.readFileSync(rf, 'utf8'));
        real.features = b.features;
        // (only well-formed entries: positions in metres, a known size or density)
        const fin = (v) => Number.isFinite(+v) && Math.abs(+v) < 1e5;
        const r2 = (v) => Math.round(+v * 100) / 100;
        // (species: one of the game's tree species or mixes; area heights 2-40 m)
        const kindOk = (k) => (TREE_SPECIES.some((s) => s.id === k) || TREE_MIXES.some((m) => m.id === k)) && k !== 'auto';
        const ht = (v) => (fin(v) ? Math.min(40, Math.max(2, Math.round(+v * 10) / 10)) : undefined);
        if (Array.isArray(b.userTrees)) {
          real.userTrees = b.userTrees.filter((t) => fin(t?.x) && fin(t?.z)).slice(0, 20000)
            .map((t) => ({ x: r2(t.x), z: r2(t.z), size: ['small', 'medium', 'large'].includes(t.size) ? t.size : 'medium', ...(kindOk(t.kind) ? { kind: t.kind } : {}) }));
        }
        if (Array.isArray(b.removedTrees)) {
          real.removedTrees = b.removedTrees.filter((p) => fin(p?.[0]) && fin(p?.[1])).slice(0, 50000).map((p) => [r2(p[0]), r2(p[1])]);
        }
        if (Array.isArray(b.treeAreas)) {
          real.treeAreas = b.treeAreas.filter((a) => Array.isArray(a?.pts) && a.pts.length >= 3 && a.pts.every((p) => fin(p?.[0]) && fin(p?.[1]))).slice(0, 2000)
            .map((a) => ({
              pts: a.pts.map((p) => [r2(p[0]), r2(p[1])]), density: ['sparse', 'medium', 'dense'].includes(a.density) ? a.density : 'medium',
              ...(kindOk(a.kind) ? { kind: a.kind } : {}),
              ...(ht(a.hMin) !== undefined && ht(a.hMax) !== undefined ? { hMin: ht(a.hMin), hMax: ht(a.hMax) } : {}),
            }));
        }
        // (tall grass painted in the editor: brush and eraser strokes { pts, r, clear })
        if (Array.isArray(b.tallGrass)) {
          real.tallGrass = b.tallGrass.filter((a) => Array.isArray(a?.pts) && a.pts.length >= 1 && a.pts.length <= 20000 && a.pts.every((p) => fin(p?.[0]) && fin(p?.[1])) && fin(a.r) && a.r > 0 && a.r <= 50).slice(0, 5000)
            .map((a) => ({ pts: a.pts.map((p) => [r2(p[0]), r2(p[1])]), r: r2(a.r), ...(a.clear ? { clear: true } : {}) }));
        }
        // (building types picked in the editor: { "x,z": type })
        if (b.buildingTypes && typeof b.buildingTypes === 'object') {
          real.buildingTypes = Object.fromEntries(Object.entries(b.buildingTypes)
            .filter(([k, v]) => /^-?\d+,-?\d+$/.test(k) && BUILDING_TYPE_IDS.has(v)).slice(0, 20000));
        }
        // (roads taken out in the editor: their keys, public/js/roads.js roadKey)
        if (Array.isArray(b.removedRoads)) real.removedRoads = b.removedRoads.filter((k) => /^-?\d+,-?\d+;-?\d+,-?\d+;-?\d+,-?\d+$/.test(k)).slice(0, 20000);
        real.edited = new Date().toISOString();
        fs.writeFileSync(rf, JSON.stringify(real));
      }
      courseHistory.after(m[1], { kind: 'save' });
      return json(res, { ok: true });
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)\/history(?:\/(compare|check|restore|delete))?$/))) {
      // The course's earlier versions, for the course editors (lib/history.js):
      //   GET  history               { versions, bytes, all }
      //   GET  history/compare       ?a=<version>&b=<version | now>: what changed from a to b
      //   POST history/check         the course kept as it is, if no version has it (as an editor opens it)
      //   POST history/restore       { id }: put back as it was then (as it is now is kept first)
      //   POST history/delete        { ids } or { older: true }: deleted for good, the course untouched
      const [, id, what] = m, post = req.method === 'POST';
      try {
        const b = post ? await readBody(req, 1e6) : {};
        if (!what && !post) return json(res, courseHistory.list(id));
        if (what === 'compare' && !post) return json(res, courseHistory.compare(id, url.searchParams.get('a') || '', url.searchParams.get('b') || 'now'));
        if (what === 'check' && post) { if (!updating.has(id)) courseHistory.before(id); return json(res, { ok: true }); }
        if (what === 'restore' && post) {
          if (updating.has(id)) return json(res, { error: 'The course is being updated from the map: try again when that is done' }, 409);
          const r = courseHistory.restore(id, String(b.id || ''));
          summaries.delete(courseFile(id));
          return json(res, r);
        }
        if (what === 'delete' && post) return json(res, courseHistory.remove(id, { ids: b.ids, older: b.older === true }));
        return notFound(res);
      } catch (err) { return json(res, { error: err.message }, 400); }
    }
    if ((m = p.match(/^\/api\/courses\/([\w-]+)$/)) && req.method === 'DELETE') {
      const f = courseFile(m[1]);
      if (!f || !isEditable(f)) return json(res, { error: 'Only courses made with the builder can be deleted' }, 403);
      fs.rmSync(path.dirname(f), { recursive: true, force: true });
      return json(res, { ok: true });
    }
    if (p.startsWith('/vendor/three/')) return serveFile(res, THREE, p.slice('/vendor/three/'.length));
    if (p.startsWith('/vendor/jolt/')) return serveFile(res, JOLT, p.slice('/vendor/jolt/'.length));
    if (p.startsWith('/vendor/ez-tree/')) return serveFile(res, EZTREE, p.slice('/vendor/ez-tree/'.length));
    if (p.startsWith('/vendor/leaflet/')) return serveFile(res, LEAFLET, p.slice('/vendor/leaflet/'.length));
    if (p.startsWith('/vendor/markercluster/')) return serveFile(res, MARKERCLUSTER, p.slice('/vendor/markercluster/'.length));
    return serveFile(res, PUBLIC, p === '/' ? 'index.html' : p.slice(1));
  } catch (err) {
    console.error(err);
    json(res, { error: err.message }, 500);
  }
});
// Port taken by some other program: say which, and try the next ones (the browser opens on
// whichever it gets)
const FIRST_PORT = HTTP_PORT;
httpServer.on('error', (err) => {
  if (err.code === 'EADDRINUSE' && !HELPER && HTTP_PORT < FIRST_PORT + 20) {
    if (HTTP_PORT === FIRST_PORT) {
      const who = portOwner(HTTP_PORT);
      console.log(`Port ${HTTP_PORT} is in use by ${who ? `another program (${who.name}, process ${who.pid})` : 'another program'}; using the next free port instead.`);
    }
    HTTP_PORT++;
    return httpServer.listen(HTTP_PORT);
  }
  console.error(err.code === 'EADDRINUSE' ? `Port ${HTTP_PORT} is in use; close the program using it, or set PORT to another value.` : err);
  process.exit(1);
});
httpServer.listen(HTTP_PORT, HELPER ? '127.0.0.1' : undefined);
httpServer.on('listening', () => {
  console.log(`Big Splash Golf ${VERSION} running at http://localhost:${HTTP_PORT}${HELPER ? ' (helper for the Unreal game)' : ''}`);
  if (OPEN_BROWSER) openBrowser(`http://localhost:${HTTP_PORT}`);
  // (the world's golf courses for the builder's map: the snapshot at once, then checked for new ones)
  if (HELPER) {
    watchParent(); cleanStale(); worldCourses(0);
    initQueue(path.join(process.env.OTG_DATA_DIR || path.join(ROOT, 'data'), 'queue.json'), {
      build: runBuild, update: runUpdate, exportBusy, cancelExport,
      exportCourse: (id, onProgress) => exportCourse(id, HTTP_PORT, onProgress),
    });
    console.log(`Courses folder: ${BUILT_DIR}`);
    return;
  }
  cleanUpAfterUpdate();
  checkForUpdate().then((u) => { if (u.available) console.log(`A new version is available: ${u.latest} (you have ${VERSION}). Update from the game's menu.`); }).catch(() => {});
  console.log(`Courses folder: ${BUILT_DIR} (${findCourses().length} course(s) found)`);
});

// Closing the game (Ctrl+C or closing its window) disarms the Mevo+ first, so it isn't left
// watching for shots
let quitting = false;
for (const sig of ['SIGINT', 'SIGTERM', 'SIGHUP', 'SIGBREAK']) {
  process.on(sig, async () => {
    if (quitting) process.exit(0);
    quitting = true;
    if (mevo) {
      console.log('Disarming the Mevo+…');
      await Promise.race([mevo.disconnect(), new Promise((r) => setTimeout(r, 3500))]);
    }
    process.exit(0);
  });
}
