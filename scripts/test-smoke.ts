// Runs a copy of the built exe twice in a portable profile under
// build/smoke-test and checks its log and database after each run.
// Usage: node scripts/test-smoke.ts build/x64-release/PicoTorrent.exe

import { spawn, spawnSync, type ChildProcess } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';

const ROOT = path.resolve(import.meta.dirname, '..');
const WORK_DIR = path.join(ROOT, 'build', 'smoke-test');
const EXE_NAME = 'PicoTorrent.exe';
const EXE = path.join(WORK_DIR, EXE_NAME);
const DB_FILE = path.join(WORK_DIR, 'PicoTorrent.sqlite');
const LOGS_DIR = path.join(WORK_DIR, 'logs');
const DOWNLOADS_DIR = path.join(WORK_DIR, 'downloads');
const IPFILTER_ZIP = path.join(WORK_DIR, 'ipfilter.zip');

const MIGRATIONS = countFiles(path.join(ROOT, 'res', 'dbmigrations'), '.sql');
const TRANSLATIONS = countFiles(path.join(ROOT, 'lang'), '.json');

// CTest reports this exit code as skipped
const SKIP_EXIT_CODE = 77;

// Every process this script starts, to kill what is left after a failure
const APPS: ChildProcess[] = [];

function countFiles(dir: string, extension: string): number {
  return fs.readdirSync(dir).filter((file) => file.endsWith(extension)).length;
}

function sleep(seconds: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, seconds * 1000));
}

function expect(condition: boolean, message: string): void {
  if (!condition) {
    throw new Error(message);
  }
}

type BencodeValue = number | string | Buffer | { [key: string]: BencodeValue };

function encodeBencode(value: BencodeValue): Buffer {
  if (typeof value === 'number') {
    return Buffer.from(`i${value}e`);
  }

  if (typeof value === 'string' || Buffer.isBuffer(value)) {
    const bytes = Buffer.from(value);

    return Buffer.concat([Buffer.from(`${bytes.length}:`), bytes]);
  }

  const parts = [Buffer.from('d')];

  for (const key of Object.keys(value).sort()) {
    parts.push(encodeBencode(key), encodeBencode(value[key]));
  }

  parts.push(Buffer.from('e'));

  return Buffer.concat(parts);
}

// A single-file v1 torrent without trackers; the name makes the content and
// so the info hash differ.
function writeTorrent(name: string): string {
  const content = Buffer.from(`PicoTorrent smoke test file ${name}\n`);
  const file = path.join(WORK_DIR, `${name}.torrent`);

  const info = {
    length: content.length,
    name: `${name}.txt`,
    'piece length': 16384,
    pieces: crypto.createHash('sha1').update(content).digest(),
  };

  fs.writeFileSync(file, encodeBencode({ info }));

  return file;
}

// Two eMule DAT rules, the first with a description in Latin-1, and one
// malformed line, zipped
function writeIPFilter(): void {
  const datFile = path.join(WORK_DIR, 'ipfilter.dat');

  fs.writeFileSync(
    datFile,
    `001.002.003.000 - 001.002.003.255 , 000 , Smoke test range é
004.005.006.000 - 004.005.006.255 , 100 , Smoke test range two
this line is not a rule
`,
    'latin1',
  );

  const result = spawnSync(
    'powershell.exe',
    [
      '-NoProfile',
      '-NonInteractive',
      '-Command',
      'Compress-Archive -LiteralPath $env:PICOTORRENT_SMOKE_TEST_SOURCE ' +
        '-DestinationPath $env:PICOTORRENT_SMOKE_TEST_TARGET',
    ],
    {
      encoding: 'utf8',
      env: {
        ...process.env,
        PICOTORRENT_SMOKE_TEST_SOURCE: datFile,
        PICOTORRENT_SMOKE_TEST_TARGET: IPFILTER_ZIP,
      },
    },
  );

  expect(
    result.status === 0 && fs.existsSync(IPFILTER_ZIP),
    `Could not create ${IPFILTER_ZIP}: ${result.stderr}`,
  );
}

function isPicoTorrentRunning(): boolean {
  const result = spawnSync(
    'tasklist',
    ['/FI', `IMAGENAME eq ${EXE_NAME}`, '/FO', 'CSV', '/NH'],
    { encoding: 'utf8' },
  );

  expect(result.status === 0, `tasklist failed: ${result.stderr}`);

  return result.stdout.includes(`"${EXE_NAME}"`);
}

function startApp(args: string[]): ChildProcess {
  const app = spawn(EXE, args, { stdio: 'ignore' });

  APPS.push(app);

  return app;
}

function isRunning(app: ChildProcess): boolean {
  return app.exitCode === null && app.signalCode === null;
}

// The exit code, or null if the process is still running after the wait
async function waitForExit(
  app: ChildProcess,
  seconds: number,
): Promise<number | null> {
  const deadline = Date.now() + seconds * 1000;

  while (isRunning(app) && Date.now() < deadline) {
    await sleep(0.25);
  }

  return app.exitCode;
}

// Without /F, taskkill closes the window as a user would
async function closeApp(app: ChildProcess): Promise<void> {
  const result = spawnSync('taskkill', ['/PID', String(app.pid)], {
    encoding: 'utf8',
  });

  expect(result.status === 0, `taskkill failed: ${result.stderr.trim()}`);

  const code = await waitForExit(app, 60);

  expect(code !== null, 'PicoTorrent did not exit within 60 s');
  expect(code === 0, `PicoTorrent exited with code ${code}, expected 0`);
}

// Log names hold the start time, so the last name is the latest run
function findLatestLog(): string | undefined {
  if (!fs.existsSync(LOGS_DIR)) {
    return undefined;
  }

  const names = fs
    .readdirSync(LOGS_DIR)
    .filter((name) => name.endsWith('.log'))
    .sort();

  if (names.length === 0) {
    return undefined;
  }

  return path.join(LOGS_DIR, names[names.length - 1]);
}

// The log is complete only after the process exits
function readLatestLog(): string[] {
  const file = findLatestLog();

  if (file === undefined) {
    throw new Error(`No log files in ${LOGS_DIR}`);
  }

  const lines = fs
    .readFileSync(file, 'utf8')
    .split(/\r?\n/)
    .filter((line) => line !== '');

  const notable = lines.filter((line) => /\] (warning|error): /.test(line));

  if (notable.length > 0) {
    console.log(`Warnings and errors in ${file} (not checked):`);

    for (const line of notable) {
      console.log(`  ${line}`);
    }
  }

  return lines;
}

function expectLine(lines: string[], text: string): void {
  expect(
    lines.some((line) => line.includes(text)),
    `The log has no line with "${text}"`,
  );
}

function expectCommonLog(lines: string[]): void {
  const fatal = lines.filter((line) => /\] fatal: /.test(line));

  expect(fatal.length === 0, `The log has fatal lines:\n${fatal.join('\n')}`);
  expectLine(lines, `Found ${MIGRATIONS} migrations`);
}

function countAppliedMigrations(lines: string[]): number {
  return lines.filter((line) => /Migration \S+ applied$/.test(line)).length;
}

function countTorrents(): number {
  const db = new DatabaseSync(DB_FILE, { readOnly: true });

  try {
    const row = db.prepare('SELECT COUNT(*) AS count FROM torrent').get();

    return Number(row?.count);
  } finally {
    db.close();
  }
}

function expectTorrents(expected: number): void {
  const actual = countTorrents();

  expect(
    actual === expected,
    `The torrent table has ${actual} rows, expected ${expected}`,
  );
}

// Setting values are stored as JSON text
function updateSettings(settings: Record<string, unknown>): void {
  const db = new DatabaseSync(DB_FILE);

  try {
    const statement = db.prepare('UPDATE setting SET value = ? WHERE key = ?');

    for (const [key, value] of Object.entries(settings)) {
      const result = statement.run(JSON.stringify(value), key);

      expect(result.changes === 1, `No setting ${key} in the database`);
    }
  } finally {
    db.close();
  }
}

function prepare(source: string): void {
  fs.rmSync(WORK_DIR, { recursive: true, force: true });
  fs.mkdirSync(WORK_DIR, { recursive: true });
  fs.copyFileSync(source, EXE);
  writeIPFilter();
}

// Empty profile, a torrent from the command line
async function runFirst(torrent: string): Promise<void> {
  const app = startApp(['--silent', '--save-path', DOWNLOADS_DIR, torrent]);

  await sleep(15);
  expect(isRunning(app), 'Run 1: PicoTorrent exited within 15 s of start');
  await closeApp(app);

  const lines = readLatestLog();

  expectCommonLog(lines);

  const applied = countAppliedMigrations(lines);

  expect(
    applied === MIGRATIONS,
    `Run 1: ${applied} migrations applied, expected ${MIGRATIONS}`,
  );

  expectLine(lines, `Loaded ${TRANSLATIONS} embedded translations`);
  expectTorrents(1);
}

// Existing profile, a right-to-left language, an IP filter, and a second
// instance that hands its torrent to the running one
async function runSecond(torrent: string): Promise<void> {
  const app = startApp([]);

  await sleep(10);
  expect(isRunning(app), 'Run 2: PicoTorrent exited within 10 s of start');

  const second = startApp([
    '--silent',
    '--save-path',
    DOWNLOADS_DIR,
    torrent,
  ]);

  const secondCode = await waitForExit(second, 15);

  expect(secondCode !== null, 'Run 2: the second instance ran over 15 s');
  expect(
    secondCode === 0,
    `Run 2: the second instance exited with code ${secondCode}, expected 0`,
  );

  await sleep(5);
  await closeApp(app);

  const lines = readLatestLog();

  expectCommonLog(lines);

  const applied = countAppliedMigrations(lines);

  expect(applied === 0, `Run 2: ${applied} migrations applied, expected 0`);
  expect(!fs.existsSync(`${DB_FILE}.bak`), 'Run 2: the database was backed up');
  expectLine(lines, 'Loaded 2 IP filter rule(s) in ');
  expectLine(lines, 'Skipped 1 malformed IP filter line(s)');
  expectTorrents(2);
}

function killLeftovers(): void {
  for (const app of APPS) {
    if (isRunning(app)) {
      spawnSync('taskkill', ['/F', '/PID', String(app.pid)]);
    }
  }
}

async function runSmokeTest(source: string): Promise<void> {
  prepare(source);

  const torrentA = writeTorrent('a');
  const torrentB = writeTorrent('b');

  await runFirst(torrentA);

  updateSettings({
    locale_name: 'ar-SA',
    'ipfilter.enabled': true,
    'ipfilter.file_path': IPFILTER_ZIP,
  });

  await runSecond(torrentB);
}

const source = process.argv[2];

if (source === undefined) {
  console.log('Usage: node scripts/test-smoke.ts <path to PicoTorrent.exe>');
  process.exit(1);
}

// A second instance would hand the test torrents to the running client
if (isPicoTorrentRunning()) {
  console.log(`Skipped: ${EXE_NAME} is running, close it and run again`);
  process.exit(SKIP_EXIT_CODE);
}

try {
  await runSmokeTest(source);
  fs.rmSync(WORK_DIR, { recursive: true, force: true });
  console.log('Smoke test passed');
} catch (error) {
  killLeftovers();
  console.log(`Smoke test failed: ${(error as Error).message}`);

  const logFile = findLatestLog();

  if (logFile !== undefined) {
    console.log(`\n${logFile}:`);
    console.log(fs.readFileSync(logFile, 'utf8'));
  }

  console.log(`The files are kept in ${WORK_DIR}`);
  process.exitCode = 1;
}
