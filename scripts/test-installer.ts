// Installs, updates and uninstalls PicoTorrent and checks what is left on the
// machine after each step. Runs only in GitHub Actions.
// Usage: node scripts/test-installer.ts build/x64-release

import { spawn, spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';

const ROOT = path.resolve(import.meta.dirname, '..');
const WORK_DIR = path.join(ROOT, 'build', 'installer-test');
const EXE_NAME = 'PicoTorrent.exe';
const FILES = [EXE_NAME, 'LICENSE.txt', 'THIRD-PARTY-LICENSES.txt'];

const UNINSTALL_KEY =
  'HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall';
const CLASSES_KEY = 'HKLM\\Software\\Classes';
const RUN_KEY = 'HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run';

// The last release of the original PicoTorrent. The checksums are the ones in
// the winget catalog.
const ORIGINAL_URL =
  'https://github.com/picotorrent/picotorrent/releases/download/v0.25.0';
const ORIGINALS = [
  {
    name: 'PicoTorrent-0.25.0-x64.exe',
    sha256: '3b034ac4eff0fc296634c27c8b41b2629d57284a4bb1e366150fd04cfa23d801',
    programFiles: 'ProgramFiles',
  },
  {
    name: 'PicoTorrent-0.25.0-x86.exe',
    sha256: 'aaa4ce1cc64870d2327a5d10be8aa9a1ee5fd8315920dc5124272f160d25a624',
    programFiles: 'ProgramFiles(x86)',
  },
];

const INSTALL_DIR = getFolder('ProgramFiles');
const PROFILE_DIR = getFolder('LOCALAPPDATA');
const START_MENU = 'Microsoft\\Windows\\Start Menu\\Programs\\PicoTorrent.lnk';
const SHORTCUT = path.join(process.env.ProgramData ?? '', START_MENU);
const EXE = path.join(INSTALL_DIR, EXE_NAME);
const PROFILE_DB = path.join(PROFILE_DIR, 'PicoTorrent.sqlite');

function sleep(seconds: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, seconds * 1000));
}

function expect(condition: boolean, message: string): void {
  if (!condition) {
    throw new Error(message);
  }
}

function getFolder(variable: string): string {
  const folder = process.env[variable];

  if (!folder) {
    throw new Error(`${variable} is not set`);
  }

  return path.join(folder, 'PicoTorrent');
}

function run(file: string, args: string[]): { code: number; output: string } {
  const result = spawnSync(file, args, {
    encoding: 'utf8',
    maxBuffer: 64 * 1024 * 1024,
    timeout: 5 * 60 * 1000,
  });

  if (result.error) {
    throw result.error;
  }

  return { code: result.status ?? -1, output: result.stdout };
}

// Without a name, reads the default value of the key
function readRegistry(key: string, name?: string): string | undefined {
  const value = name === undefined ? ['/ve'] : ['/v', name];
  const { output } = run('reg', ['query', key, ...value, '/reg:64']);

  return output.match(/\sREG_\w+\s+(.*?)\r?$/m)?.[1];
}

// Names of the installed programs called PicoTorrent, as Windows lists them
function listInstalled(): string[] {
  const search = ['/s', '/f', 'PicoTorrent', '/d', '/e'];

  return ['/reg:64', '/reg:32'].flatMap((view) => {
    const { output } = run('reg', ['query', UNINSTALL_KEY, ...search, view]);
    const keys = output.match(/^HKEY_.+?(?=\r?$)/gm) ?? [];

    return keys.map((key) => path.win32.basename(key));
  });
}

// Windows adds rules of its own for copies in other folders
function countFirewallRules(): number {
  const { code, output } = run('netsh', [
    ...['advfirewall', 'firewall', 'show', 'rule'],
    ...['name=all', 'dir=in', 'verbose'],
  ]);

  expect(code === 0, `netsh failed: ${output}`);

  const lines = output.toLowerCase().split(/\r?\n/);

  return lines.filter((line) => line.endsWith(` ${EXE.toLowerCase()}`)).length;
}

function expectEqual(actual: unknown, expected: unknown, name: string): void {
  const [left, right] = [actual, expected].map((value) =>
    JSON.stringify(value),
  );

  expect(left === right, `${name}: ${left}, expected ${right}`);
}

function install(setup: string): void {
  const { code } = run(setup, [
    '/VERYSILENT',
    '/SUPPRESSMSGBOXES',
    '/NORESTART',
    `/LOG=${path.join(WORK_DIR, 'setup.log')}`,
  ]);

  expectEqual(code, 0, 'Exit code of the installer');
}

function expectInstalled(buildDir: string): void {
  const command = `"${EXE}" "%1"`;

  for (const name of FILES) {
    const file = path.join(INSTALL_DIR, name);
    const built = path.join(buildDir, name);

    expect(fs.existsSync(file), `No ${file}`);
    expect(
      fs.readFileSync(file).equals(fs.readFileSync(built)),
      `${file} differs from the built one`,
    );
  }

  expect(fs.existsSync(SHORTCUT), `No shortcut ${SHORTCUT}`);
  expectEqual(listInstalled(), ['PicoTorrent_is1'], 'Installed programs');
  expectEqual(countFirewallRules(), 1, 'Firewall rules');

  expectEqual(
    readRegistry('HKLM\\Software\\PicoTorrent', 'InstallDirectory'),
    INSTALL_DIR,
    'InstallDirectory',
  );

  expectEqual(
    readRegistry(`${CLASSES_KEY}\\.torrent`),
    'PicoTorrent',
    'Type of .torrent files',
  );

  for (const type of ['PicoTorrent', 'magnet']) {
    expectEqual(
      readRegistry(`${CLASSES_KEY}\\${type}\\shell\\open\\command`),
      command,
      `Command of ${type}`,
    );
  }
}

async function runApp(exe: string, args: string[] = []): Promise<void> {
  const app = spawn(exe, args, { stdio: 'ignore' });

  await sleep(15);
  expect(app.exitCode === null, `${exe} exited within 15 s of start`);

  // Without /F, taskkill closes the window as a user would
  run('taskkill', ['/PID', String(app.pid)]);

  for (let second = 0; second < 60 && app.exitCode === null; second++) {
    await sleep(1);
  }

  expect(app.exitCode !== null, `${exe} did not exit within 60 s`);
}

// Windows does not care about letter case in paths, so neither should the app
async function runInstalledApp(): Promise<void> {
  await runApp(EXE.toUpperCase());

  expect(fs.existsSync(PROFILE_DB), `No profile in ${PROFILE_DIR}`);
  expect(
    !fs.existsSync(path.join(INSTALL_DIR, 'PicoTorrent.sqlite')),
    `The profile is in ${INSTALL_DIR}`,
  );
}

async function uninstall(): Promise<void> {
  const { code } = run(path.join(INSTALL_DIR, 'unins000.exe'), [
    '/VERYSILENT',
    '/SUPPRESSMSGBOXES',
    '/NORESTART',
  ]);

  expectEqual(code, 0, 'Exit code of the uninstaller');

  // A copy of the uninstaller in the temp folder removes the last files
  for (let second = 0; second < 30 && fs.existsSync(INSTALL_DIR); second++) {
    await sleep(1);
  }

  expect(!fs.existsSync(INSTALL_DIR), `${INSTALL_DIR} is left`);
  expect(!fs.existsSync(SHORTCUT), `${SHORTCUT} is left`);
  expectEqual(listInstalled(), [], 'Installed programs');
  expectEqual(countFirewallRules(), 0, 'Firewall rules');

  const keys = [
    'HKLM\\Software\\PicoTorrent',
    `${CLASSES_KEY}\\PicoTorrent`,
    `${CLASSES_KEY}\\magnet`,
  ];

  for (const key of keys) {
    const { code: found } = run('reg', ['query', key, '/reg:64']);

    expect(found !== 0, `${key} is left`);
  }

  expect(
    readRegistry(`${CLASSES_KEY}\\.torrent`) !== 'PicoTorrent',
    '.torrent files are still associated',
  );

  expect(fs.existsSync(PROFILE_DB), 'The profile is gone');
}

async function download(url: string, sha256: string): Promise<string> {
  const response = await fetch(url);

  expect(response.ok, `${url}: HTTP ${response.status}`);

  const content = Buffer.from(await response.arrayBuffer());
  const hash = crypto.createHash('sha256').update(content).digest('hex');
  const file = path.join(WORK_DIR, path.basename(url));

  expectEqual(hash, sha256, `SHA-256 of ${url}`);
  fs.writeFileSync(file, content);

  return file;
}

function writeTorrent(): string {
  const file = path.join(WORK_DIR, 'test.torrent');
  const pieces = 'A'.repeat(20);

  fs.writeFileSync(
    file,
    `d4:infod6:lengthi1e4:name1:a12:piece lengthi16384e6:pieces20:${pieces}ee`,
  );

  return file;
}

function queryProfile(sql: string): unknown {
  const db = new DatabaseSync(PROFILE_DB);

  try {
    return db.prepare(sql).get()?.value;
  } finally {
    db.close();
  }
}

async function testReplacement(
  setup: string,
  buildDir: string,
  original: (typeof ORIGINALS)[number],
): Promise<void> {
  const file = await download(
    `${ORIGINAL_URL}/${original.name}`,
    original.sha256,
  );

  const { code } = run(file, ['/install', '/quiet', '/norestart']);
  const originalExe = path.join(getFolder(original.programFiles), EXE_NAME);

  expectEqual(code, 0, `Exit code of ${original.name}`);
  await runApp(originalExe, [
    '--silent',
    '--save-path',
    WORK_DIR,
    writeTorrent(),
  ]);

  queryProfile(
    `UPDATE setting SET value = '"sv-SE"' WHERE key = 'locale_name'
     RETURNING value`,
  );

  // What the original writes when "start with Windows" is on
  const autostart = ['/v', 'PicoTorrent', '/d', `"${originalExe}"`, '/f'];

  expectEqual(run('reg', ['add', RUN_KEY, ...autostart]).code, 0, 'reg add');

  install(setup);
  expectInstalled(buildDir);
  expectEqual(readRegistry(RUN_KEY, 'PicoTorrent'), `"${EXE}"`, 'Autostart');

  expect(
    originalExe === EXE || !fs.existsSync(originalExe),
    `${originalExe} is left`,
  );

  await runInstalledApp();

  expectEqual(
    queryProfile(`SELECT value FROM setting WHERE key = 'locale_name'`),
    '"sv-SE"',
    'Language setting',
  );

  expectEqual(
    queryProfile('SELECT COUNT(*) AS value FROM torrent'),
    1,
    'Torrents in the profile',
  );

  await uninstall();
  expectEqual(readRegistry(RUN_KEY, 'PicoTorrent'), undefined, 'Autostart');
}

async function testCleanInstall(
  setup: string,
  buildDir: string,
): Promise<void> {
  install(setup);
  expectInstalled(buildDir);
  await runInstalledApp();

  // The same installer again, as an update does
  install(setup);
  expectInstalled(buildDir);

  await uninstall();
}

const buildDir = process.argv[2];

if (buildDir === undefined) {
  console.log('Usage: node scripts/test-installer.ts <build folder>');
  process.exit(1);
}

if (process.env.GITHUB_ACTIONS !== 'true') {
  console.log('This test changes the system, it runs only in GitHub Actions');
  process.exit(1);
}

try {
  const distDir = path.join(buildDir, 'dist');
  const name = fs.readdirSync(distDir).find((file) => file.endsWith('.exe'));

  expect(name !== undefined, `No installer in ${distDir}`);
  fs.mkdirSync(WORK_DIR, { recursive: true });

  const setup = path.resolve(distDir, name!);

  console.log('Clean install');
  await testCleanInstall(setup, buildDir);

  for (const original of ORIGINALS) {
    console.log(`Replacing ${original.name}`);
    fs.rmSync(PROFILE_DIR, { recursive: true });
    await testReplacement(setup, buildDir, original);
  }

  console.log('Installer test passed');
} catch (error) {
  console.log(`Installer test failed: ${(error as Error).message}`);

  const log = path.join(WORK_DIR, 'setup.log');

  if (fs.existsSync(log)) {
    console.log(`\n${log}:\n${fs.readFileSync(log, 'utf8')}`);
  }

  process.exitCode = 1;
}
