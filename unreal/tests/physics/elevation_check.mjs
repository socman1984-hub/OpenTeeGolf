// The game's carry at elevation against Titleist's published rule (elevation_main.cpp): builds it with
// Visual Studio's compiler and prints each shot's gain over sea level beside the rule's. Exits 1 when a
// carry is off the rule.
//
//   node unreal/tests/physics/elevation_check.mjs

import fs from 'node:fs';
import path from 'node:path';
import { execFileSync, execSync, spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const SRC = path.resolve(HERE, '../../OpenTeeGolf/Plugins/OTGBallPhysics/Source/OTGBallPhysics');
const OUT = path.join(HERE, 'build');
const EXE = path.join(OUT, 'elevation.exe');

fs.mkdirSync(OUT, { recursive: true });
const vswhere = 'C:\\Program Files (x86)\\Microsoft Visual Studio\\Installer\\vswhere.exe';
const vs = execFileSync(vswhere, ['-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath']).toString().trim();
const vcvars = path.join(vs, 'VC/Auxiliary/Build/vcvars64.bat');
const cmd = `call "${vcvars}" >nul && cl /nologo /std:c++17 /O2 /EHsc /fp:precise /I "${path.join(SRC, 'Public')}" "${path.join(SRC, 'Private/Physics/OTGBallPhysics.cpp')}" "${path.join(HERE, 'elevation_main.cpp')}" /Fe:"${EXE}" /Fo:"${OUT}\\\\"`;
execSync(`cmd /d /s /c "${cmd}"`, { stdio: ['ignore', 'pipe', 'inherit'], cwd: OUT });
const run = spawnSync(EXE, { stdio: 'inherit' });
process.exit(run.status ?? 1);
