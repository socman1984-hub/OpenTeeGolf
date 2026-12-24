// Starting the web version when its port is taken: another Big Splash Golf already there (open it
// instead of starting twice), or some other program (name it, and move to the next free port)
import http from 'node:http';
import { spawn, execFileSync } from 'node:child_process';

// Is Big Splash Golf already running, on this port or one after it it moved to? Walks the ports up to
// the first free one (a copy can't be past that). { port, version } or null
export async function findRunning(port, count = 20) {
  for (let p = port; p < port + count; p++) {
    const v = await runningVersion(p);
    if (v === FREE) return null;
    if (v) return { port: p, version: v };
  }
  return null;
}
const FREE = Symbol('free');

// What answers on this port: Big Splash Golf's version, FREE (nothing listening), or null (some other
// program; one that holds the port but never answers counts as that)
function runningVersion(port, timeoutMs = 1500) {
  return new Promise((resolve) => {
    const req = http.get({ host: '127.0.0.1', port, path: '/api/version', timeout: timeoutMs }, (res) => {
      let body = '';
      res.setEncoding('utf8');
      res.on('data', (c) => { body += c; if (body.length > 65536) req.destroy(); });
      res.on('end', () => {
        try { const v = JSON.parse(body); resolve(typeof v?.version === 'string' && 'canInstall' in v ? v.version : null); } catch { resolve(null); }
      });
    });
    req.on('timeout', () => req.destroy());
    req.on('close', () => resolve(null)); // (cut short: whatever resolved first stands)
    req.on('error', (err) => resolve(err.code === 'ECONNREFUSED' ? FREE : null));
  });
}

// The program listening on a TCP port, by name and process id, or null (Windows only)
export function portOwner(port) {
  if (process.platform !== 'win32') return null;
  try {
    const out = execFileSync('netstat.exe', ['-ano', '-p', 'TCP'], { encoding: 'utf8', windowsHide: true, timeout: 5000 });
    const line = out.split(/\r?\n/).find((l) => {
      const f = l.trim().split(/\s+/);
      return f[0] === 'TCP' && f[3] === 'LISTENING' && f[1].endsWith(`:${port}`);
    });
    if (!line) return null;
    const pid = +line.trim().split(/\s+/)[4];
    if (!pid) return null;
    const row = execFileSync('tasklist.exe', ['/FI', `PID eq ${pid}`, '/FO', 'CSV', '/NH'], { encoding: 'utf8', windowsHide: true, timeout: 5000 });
    const name = /^"([^"]+)"/.exec(row.trim())?.[1] || null;
    return { pid, name };
  } catch { return null; }
}

// Open a page in the player's default browser
export function openBrowser(url) {
  try {
    const [cmd, args, extra] = process.platform === 'win32' ? ['cmd.exe', ['/c', `start "" "${url}"`], { windowsVerbatimArguments: true }]
      : process.platform === 'darwin' ? ['open', [url], {}] : ['xdg-open', [url], {}];
    spawn(cmd, args, { detached: true, stdio: 'ignore', windowsHide: true, ...extra }).on('error', () => {}).unref();
  } catch { /* no browser to open: the address is printed */ }
}
