// Checks the live feed (App/OTGLiveFeed.h, docs/live-feed.md) in the real game: a round for two is
// played with test shots while this listens as a dashboard would, then the driving range.
//
//   node unreal/tests/livefeed/feed_check.mjs [round|last|range|menu|off ...] [-course=<id>]
//   (the editor target built; no editor open; the course in Documents/OpenTeeGolf/Courses; no names: all
//   of them. Each has its own port and folder, so they can run at the same time, one command each)
//
// The game keeps its files in Saved_FeedTest_<name>, not the player's own. What was received is written
// there too (<name>.jsonl).

import { spawn } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import net from 'node:net';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const PROJECT_DIR = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../OpenTeeGolf');
const EDITOR = process.env.UE_EDITOR_CMD || 'C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe';
const COURSE = process.argv.find((a) => a.startsWith('-course='))?.slice(8) || 'Majestic_Springs_Golf_Club';
const RUNS = ['round', 'range', 'menu', 'off', 'last'];
const named = process.argv.slice(2).filter((a) => !a.startsWith('-'));
if (named.some((n) => !RUNS.includes(n))) { console.log(`Runs: ${RUNS.join(', ')}`); process.exit(2); }
const wanted = (n) => !named.length || named.includes(n);
let SAVED, PORT;

const failures = [];
const check = (ok, what) => { console.log(`  ${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failures.push(what); };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// What an HTTP request for a WebSocket gets back: its status
const ask = (headers) => new Promise((resolve) => {
  const q = http.get({ host: '127.0.0.1', port: PORT, headers, agent: false }, (r) => { r.resume(); resolve(r.statusCode); });
  q.on('upgrade', (r, s) => { s.destroy(); resolve(r.statusCode); });
  q.on('error', () => resolve(0));
});
const WS = { Connection: 'Upgrade', Upgrade: 'websocket', 'Sec-WebSocket-Version': '13', 'Sec-WebSocket-Key': 'dGhlIHNhbXBsZSBub25jZQ==' };

// (setup: the round's, over the usual; until: closed once what's been received passes it)
async function play(name, args, seconds, { setup = {}, done = () => false } = {}) {
  PORT = 9377 + RUNS.indexOf(name);
  SAVED = path.join(PROJECT_DIR, `Saved_FeedTest_${name}`);
  const taken = await new Promise((r) => { const s = net.connect(PORT, '127.0.0.1', () => { s.destroy(); r(true); }); s.on('error', () => r(false)); });
  if (taken) { console.log(`Port ${PORT} is in use`); process.exit(2); }
  seed(setup);
  const log = path.join(SAVED, `${name}.log`);
  const game = spawn(EDITOR, [path.join(PROJECT_DIR, 'OpenTeeGolf.uproject'), '-game', '-nullrhi', '-nosound', '-unattended', '-nocrashreports', '-nosplash', '-noscenery',
    `-saveddirsuffix=FeedTest_${name}`, `-feedport=${PORT}`, `-abslog=${log}`, ...args], { windowsHide: true, stdio: 'ignore' });
  let gone = false;
  game.on('exit', () => { gone = true; });
  const got = [], late = [], http = {};
  const until = Date.now() + seconds * 1000;
  const listen = (into) => new Promise((resolve) => {
    const s = new WebSocket(`ws://127.0.0.1:${PORT}`);
    s.onmessage = (m) => into.push({ ...JSON.parse(m.data), at: Date.now() });
    s.onopen = () => { s.send('{"anything":"ignored"}'); resolve(s); };
    s.onerror = () => resolve(null);
  });
  let main = null, second = null;
  while (!gone && Date.now() < until) {
    if (!main) {
      main = await listen(got);
      if (main) {
        http.page = await ask({});
        http.site = await ask({ ...WS, Origin: 'https://example.com' });
        http.local = await ask({ ...WS, Origin: 'http://localhost:3000' });
        http.program = await ask(WS);
      }
    }
    // (someone joining part way: told how things stand at once)
    if (!second && got.some((m) => m.type === 'result')) second = await listen(late);
    if (done(got)) { await sleep(500); game.kill(); gone = true; }
    await sleep(250);
  }
  if (!gone) { game.kill(); check(false, `${name}: the game closed by itself`); }
  fs.writeFileSync(path.join(SAVED, `${name}.jsonl`), got.map((m) => JSON.stringify(m)).join('\n'));
  return { got, late, http };
}

// The players and the round, for a game's own folder
function seed(setup) {
  const own = path.join(SAVED, 'OpenTeeGolf');
  fs.mkdirSync(own, { recursive: true });
  const colour = { r: 1, g: 0, b: 0, a: 1 };
  fs.writeFileSync(path.join(own, 'players.json'), JSON.stringify({ players: [
    { id: 'testAnn', name: 'Ann "Ace" Ø', colour, handicap: 0, bLeftHanded: true, tee: '', rounds: [] },
    { id: 'testBob', name: 'Bob', colour, handicap: 0, bLeftHanded: false, tee: '', rounds: [] }] }));
  fs.writeFileSync(path.join(own, 'setup.json'), JSON.stringify({ courseId: COURSE, tee: 'White', pin: 'Saturday', startHole: 1, holes: 18, format: 'stroke',
    picked: ['testAnn', 'testBob'], teams: {}, weather: 'breezy', windMph: 8, windDir: '0', ...setup }));
}

if (wanted('round')) {
  console.log('A round for two');
  // (a shot each, its flight skipped, then the hole finished for both)
  const steps = [];
  let t = 4;
  for (let i = 0; i < 2; i++) { steps.push(`${t}:OTG.Round.TestShot`, `${t + 2}:OTG.Round.Continue`); t += 8; }
  // (the last one taken back and hit again, its replay watched a moment)
  steps.push(`${t}:OTG.Round.Mulligan`, `${t + 1}:OTG.Round.TestShot`, `${t + 3}:OTG.Round.Continue`, `${t + 9}:OTG.Round.Replay`, `${t + 11}:OTG.Round.Continue`, `${t + 13}:OTG.Round.Continue`);
  t += 16;
  // (on to the second hole, and left there)
  steps.push(`${t}:OTG.Round.Finish`, `${t + 6}:OTG.Round.Finish`, `${t + 12}:OTG.Round.Continue`, `${t + 14}:OTG.Round.Continue`, `${t + 24}:OTG.Round.Quit`);
  const { got, late, http } = await play('round', [`-course=${COURSE}`, `-roundexec=${steps.join('|')}`], 600, { done: (g) => g.some((m) => m.type === 'roundEnd') && g.at(-1).screen === 'menu' });
  const of = (type) => got.filter((m) => m.type === type);
  const states = of('state');
  check(got[0]?.type === 'hello' && got[0]?.feed === 1, `hello first (version ${got[0]?.version})`);
  check(got[1]?.type === 'state', 'then how things stand');
  check(http.page === 426, `an ordinary request is told to use a WebSocket (${http.page})`);
  check(http.site === 403, `a website's page is refused (${http.site})`);
  check(http.local === 101 && http.program === 101, `a page from this PC and a program are let in (${http.local}, ${http.program})`);
  const ready = states.find((s) => s.ready);
  check(ready?.screen === 'round' && ready?.phase === 'ready' && ready?.stroke === 1 && ready?.lie?.code === 'tee', 'on the tee, ready for stroke 1');
  check(ready?.pin?.distanceYd > 30 && ready?.pin?.distanceYd < 800 && Number.isFinite(ready?.pin?.elevationFt), `flag ${ready?.pin?.distanceYd} yd, ${ready?.pin?.elevationFt} ft`);
  check(ready?.hole?.number === 1 && ready?.hole?.par >= 3 && ready?.holes?.length === ready?.players?.[0]?.scores?.length, `hole 1, par ${ready?.hole?.par}, ${ready?.holes?.length} holes on the card`);
  check(ready?.wind?.mph > 0 && Math.abs(ready?.wind?.fromDeg) <= 180, `wind ${ready?.wind?.mph} mph from ${ready?.wind?.fromDeg}`);
  check(ready?.players?.length === 2 && ready.players.filter((p) => p.up).length === 1, 'two players, one of them up');
  check(states.some((s) => s.players?.some((p) => p.name === 'Ann "Ace" Ø')), 'a name with quotes and an Ø arrives whole');
  check(states.some((s) => s.ready && s.hand === 'left' && s.players.some((p) => p.up && p.name.startsWith('Ann'))), 'Ann hits left-handed');
  const shots = of('shot'), results = of('result'), holes = of('hole');
  check(shots.length === 3 && results.length === 3, `3 shots and 3 results (got ${shots.length} and ${results.length})`);
  check(shots.every((s, i) => s.shot === i + 1 && results[i]?.shot === s.shot && results[i]?.player === s.player), 'each result goes with its shot');
  check(new Set(shots.map((s) => s.player)).size === 2, `both hit (${shots.map((s) => s.player).join(', ')})`);
  check(shots.every((s) => s.ball?.speedMph > 20 && s.clubData === null && s.from === 'tee' && s.hole === 1 && s.stroke === 1), 'the ball numbers; no club data from a test shot');
  for (const r of results) check(['rest', 'water', 'out', 'holed'].includes(r.outcome) && r.totalYd > 10 && Number.isFinite(r.carryYd), `${r.player}: carry ${r.carryYd}, total ${r.totalYd}, offline ${r.offlineYd}, ${r.outcome} in ${r.lie}, ${r.toPinYd} yd left`);
  check(holes.length === 2 && holes.every((h) => h.hole === 1 && h.strokes > 1 && h.toPar === h.strokes - h.par), `both finish hole 1 (${holes.map((h) => `${h.player} ${h.strokes}`).join(', ')})`);
  check(holes.every((h) => h.how === 'finished' && h.puttsAdded === 0), 'both finished from the menu');
  const names = got.filter((m) => !['hello', 'state'].includes(m.type)).map((m) => m.type);
  console.log(`  (${names.join(' ')})`);
  check(names.slice(0, 4).join(' ') === 'roundStart holeStart turn shot', 'the round, the hole, the turn, then the shot');
  const start = of('roundStart');
  check(start.length === 1 && start[0].holes === 18 && start[0].tee === 'White' && !start[0].resumed && start[0].players.map((p) => p.id).join() === 'testAnn,testBob', 'the round starts once, with both ids and the tees');
  check(got[0].units?.distance === 'yd' && ready.tee === 'White' && ready.players.every((p) => p.id && p.hitterId === p.id && p.tee === 'White'), 'units, ids and tees');
  check(Number.isFinite(ready.slope?.alongDeg) && Number.isFinite(ready.slope?.acrossDeg), `slope ${ready.slope?.alongDeg} along, ${ready.slope?.acrossDeg} across`);
  const mull = of('mulligan');
  check(mull.length === 1 && mull[0].shot === 2 && mull[0].playerId === shots[1].playerId && mull[0].stroke === 1, 'the mulligan takes back shot 2, stroke 1 again');
  const after = got.slice(got.indexOf(mull[0])).find((m) => m.type === 'turn');
  check(after?.playerId === mull[0]?.playerId && after?.stroke === 1 && shots[2]?.playerId === after?.playerId, 'then their turn again, and they hit');
  check(of('replay').map((m) => m.on).join() === 'true,false', `a replay on and off, not counted as a shot (${of('replay').map((m) => m.on)})`);
  check(of('turn').every((x) => x.playerId && x.stroke >= 1 && x.hole >= 1) && new Set(of('turn').map((x) => x.playerId)).size === 2, `${of('turn').length} turns, both players`);
  check(of('holeStart').map((h) => h.hole).join() === '1,2', `holes started: ${of('holeStart').map((h) => h.hole)}`);
  check(of('roundEnd').length === 1 && of('roundEnd')[0].finished === false, 'left part way: the round ends unfinished');
  const end = states.filter((s) => s.screen === 'round').at(-1);
  check(holes.every((h) => { const p = end?.players?.find((x) => x.name === h.player); return p?.scores?.[0] === h.strokes && p?.total === h.strokes; }), 'the scores in the state match');
  check(late[0]?.type === 'hello' && late[1]?.type === 'state' && late[1].at - late[0].at < 1000, 'someone joining part way is told how things stand at once');
  const gaps = states.slice(1).map((s, i) => s.at - states[i].at);
  console.log(`  (${states.length} states, ${Math.max(...states.map((s) => JSON.stringify(s).length))} bytes the longest, median gap ${gaps.sort((a, b) => a - b)[gaps.length >> 1]} ms)`);
}

if (wanted('last')) {
  console.log('The last hole, with auto-putt');
  // (onto the green from close by, the putts counted; more goes than two players should need)
  const steps = ['4:OTG.Round.Drop 35', '5:OTG.Round.TestShot', '7:OTG.Round.Continue', '14:OTG.Round.Drop 35'];
  for (let i = 0; i < 9; i++) steps.push(`${15 + i * 7}:OTG.Round.TestShot`, `${17 + i * 7}:OTG.Round.Continue`);
  const { got } = await play('last', [`-course=${COURSE}`, `-roundexec=${steps.join('|')}`], 400,
    { setup: { startHole: 18, bAutoPutt: true, autoPuttFt: 10 }, done: (g) => g.some((m) => m.type === 'roundEnd') });
  const holes = got.filter((m) => m.type === 'hole'), end = got.find((m) => m.type === 'roundEnd');
  check(holes.length === 2 && holes.every((h) => h.hole === 18 && h.playerId), `both finish: ${holes.map((h) => `${h.playerId} ${h.strokes} ${h.how} +${h.puttsAdded}`).join(', ')}`);
  check(holes.some((h) => h.how === 'autoPutt'), 'auto-putt at least once');
  for (const h of holes) {
    const hit = got.filter((m) => m.type === 'result' && m.playerId === h.playerId);
    const last = hit.at(-1);
    if (h.how === 'autoPutt') check([1, 2].includes(h.puttsAdded) && last.lie === 'green' && h.strokes === last.stroke + h.puttsAdded, `${h.playerId}: ${last.stroke} hit + ${h.puttsAdded} added = ${h.strokes}`);
    else check(h.puttsAdded === 0, `${h.playerId}: ${h.how}, no putts added`);
  }
  check(end?.finished === true && end.players.length === 2 && end.players.every((p) => p.holesPlayed === 1 && p.total === holes.find((h) => h.playerId === p.id)?.strokes), 'the round ends finished, with the scores');
}

if (wanted('range')) {
  console.log('The driving range');
  const { got } = await play('range', ['-range', '-execat=60:OTG.Round.TestShot|64:OTG.Round.Continue|72:quit'], 300);
  const s = got.find((m) => m.type === 'state' && m.ready), r = got.find((m) => m.type === 'result');
  check(s?.screen === 'range' && s.hole === null && s.pin === null && s.aim?.distanceYd > 0, `no hole or flag, aim ${s?.aim?.distanceYd} yd`);
  check(r?.carryYd > 10 && r.hole === null && r.toPinYd === null, `a result: carry ${r?.carryYd}`);
}

if (wanted('menu')) {
  console.log('The menu');
  const { got } = await play('menu', ['-quitafter=20'], 120);
  check(got[0]?.type === 'hello' && got[1]?.type === 'state' && got[1]?.screen === 'menu', 'says it is at the menu');
  // (once more to everyone for each of the two others let in: see http.local, http.program)
  check(got.length <= 4 && got.slice(1).every((m) => m.screen === 'menu'), `and nothing new while nothing changes (${got.length} messages)`);
}

if (wanted('off')) {
  console.log('The add-on turned off');
  const { got } = await play('off', ['-addons=none', '-quitafter=20'], 120);
  check(!got.length, 'nothing to connect to');
}

console.log(failures.length ? `\n${failures.length} check(s) failed` : '\nAll live feed checks passed');
process.exit(failures.length ? 1 : 0);
