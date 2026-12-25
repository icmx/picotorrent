// Installs PicoTorrent and checks what is on the machine after that. Runs only
// in GitHub Actions.
// Usage: node scripts/test-installer.ts build/x64-release

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

const ROOT = path.resolve(import.meta.dirname, '..');
const WORK_DIR = path.join(ROOT, 'build', 'installer-test');
const EXE_NAME = 'PicoTorrent.exe';

const UNINSTALL_KEY =
  'HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall';
const CLASSES_KEY = 'HKLM\\Software\\Classes';

const INSTALL_DIR = getFolder('ProgramFiles');
const START_MENU = 'Microsoft\\Windows\\Start Menu\\Programs\\PicoTorrent.lnk';
const SHORTCUT = path.join(process.env.ProgramData ?? '', START_MENU);
const EXE = path.join(INSTALL_DIR, EXE_NAME);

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

function expectInstalled(builtExe: string): void {
  const command = `"${EXE}" "%1"`;

  expect(
    fs.readFileSync(EXE).equals(fs.readFileSync(builtExe)),
    `${EXE} differs from the built one`,
  );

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

function testCleanInstall(setup: string, exe: string): void {
  install(setup);
  expectInstalled(exe);

  // The same installer again, as an update does
  install(setup);
  expectInstalled(exe);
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
  const setup = fs.readdirSync(distDir).find((name) => name.endsWith('.exe'));

  expect(setup !== undefined, `No installer in ${distDir}`);
  fs.mkdirSync(WORK_DIR, { recursive: true });

  testCleanInstall(
    path.resolve(distDir, setup!),
    path.join(buildDir, EXE_NAME),
  );

  console.log('Installer test passed');
} catch (error) {
  console.log(`Installer test failed: ${(error as Error).message}`);

  const log = path.join(WORK_DIR, 'setup.log');

  if (fs.existsSync(log)) {
    console.log(`\n${log}:\n${fs.readFileSync(log, 'utf8')}`);
  }

  process.exitCode = 1;
}
