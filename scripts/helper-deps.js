// The Node packages the helper runs with that the release copies whole (scripts/package-win.ps1): the
// caddie's Claude connection and its listening and voice (lib/caddie.js), with everything they pull
// in, as package-lock.json has it - only what runs on Windows x64, and no type definitions.
// Prints one folder under node_modules per line.
//   node scripts/helper-deps.js

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOTS = ['@anthropic-ai/sdk', '@huggingface/transformers', 'kokoro-js'];
const SKIP = new Set(['@types/node', 'undici-types']);   // (TypeScript's, not run)

const root = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const lock = JSON.parse(fs.readFileSync(path.join(root, 'package-lock.json'), 'utf8')).packages;
const seen = new Set();
function walk(name) {
  const key = `node_modules/${name}`;
  const p = lock[key];
  if (!p || seen.has(key) || SKIP.has(name)) return;
  if ((p.os && !p.os.includes('win32')) || (p.cpu && !p.cpu.includes('x64'))) return;
  if (!fs.existsSync(path.join(root, key))) throw new Error(`${key} is missing. Run "npm ci" first.`);
  seen.add(key);
  for (const d of Object.keys({ ...p.dependencies, ...p.optionalDependencies })) walk(d);
}
for (const r of ROOTS) walk(r);
for (const k of seen) console.log(k.slice('node_modules/'.length));
