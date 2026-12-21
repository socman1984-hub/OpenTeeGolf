#!/usr/bin/env node
// The courses as tools for an AI assistant (lib/coursemcp.js), for apps that start a program and
// talk to it over stdin and stdout rather than call a URL (Claude Desktop):
//   node mcp-stdio.js
// One JSON-RPC message a line each way. It works on the course files itself, so the game needn't
// be running; putting a course in the Unreal game is the one thing only the running helper does
// (POST /mcp there). OTG_COURSES_DIR says where the courses are, as it does for the helper.

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import readline from 'node:readline';
import { fileURLToPath } from 'node:url';

// (stdout carries the protocol and nothing else: whatever the libraries print goes to stderr)
console.log = console.info = console.warn = (...a) => console.error(...a);

const ROOT = path.dirname(fileURLToPath(import.meta.url));
const { createCourseMcp } = await import('./lib/coursemcp.js');
const { createHistory } = await import('./lib/history.js');
let version = '';
try { version = JSON.parse(fs.readFileSync(path.join(ROOT, 'package.json'), 'utf8')).version; } catch { /* unknown */ }
const coursesDir = process.env.OTG_COURSES_DIR || path.join(ROOT, 'courses'), log = (m) => console.error(`[mcp] ${m}`);
// (the game's courses folder, as server.js has it: its designers' files are part of a course's versions)
const gameDir = process.env.OTG_GAME_COURSES || path.join(process.env.USERPROFILE || os.homedir(), 'Documents', 'OpenTeeGolf', 'Courses');
const mcp = createCourseMcp({ coursesDir, version, history: createHistory({ coursesDir, gameDir, log }), log });

const session = {};
const send = (o) => process.stdout.write(`${JSON.stringify(o)}\n`);
let busy = Promise.resolve();
readline.createInterface({ input: process.stdin }).on('line', (line) => {
  if (!line.trim()) return;
  // (one at a time, in order: two edits at once would each save over the other)
  busy = busy.then(() => {
    let msg;
    try { msg = JSON.parse(line); } catch { return { jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } }; }
    return mcp.handle(msg, session);
  }).then((r) => { if (r) send(r); }, (err) => console.error(err));
}).on('close', () => busy.finally(() => process.exit(0)));
