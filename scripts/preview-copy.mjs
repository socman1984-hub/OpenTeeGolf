// Starts the helper on a copy of the courses folder, for trying things that change courses without
// touching the real ones:  node scripts/preview-copy.mjs  (PORT, default 8141; OTG_COURSES_FROM, the
// folder copied, default ./courses or the main checkout's when this is a git worktree)
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.dirname(path.dirname(fileURLToPath(import.meta.url)));
const from = [process.env.OTG_COURSES_FROM, path.join(ROOT, 'courses'), path.join(ROOT, '..', '..', '..', 'courses')].find((d) => d && fs.existsSync(d));
if (!from) throw new Error('No courses folder to copy');
const to = path.join(os.tmpdir(), 'otg-preview-courses');
fs.rmSync(to, { recursive: true, force: true });
fs.cpSync(from, to, { recursive: true });
Object.assign(process.env, { OTG_COURSES_DIR: to, PORT: process.env.PORT || '8141', OPENCONNECT_PORT: process.env.OPENCONNECT_PORT || '9141' });
console.log(`Courses copied from ${from} to ${to}`);
process.argv.push('--no-browser');
await import('../server.js');
