// Updates res/screenshot1.png: runs a copy of the built exe in a portable
// profile under build/smoke-test with made-up torrents and captures its
// window. Needs Windows 11 with the dark theme. Leave the mouse and the
// keyboard alone until it is done, the window has to stay active.
// Run it from an x64 Native Tools Command Prompt.
// Usage: node scripts/take-screenshot.ts build/x64-release/PicoTorrent.exe

import { spawn, spawnSync, type ChildProcess } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import type { AddressInfo } from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';

const MB = 1024 * 1024;

type TorrentFile = { name: string; size: number };

type Torrent = {
  name: string;
  // Without files, the torrent is a single file with this size
  size?: number;
  files?: TorrentFile[];
  // The part that is already on the disk
  done: number;
  // Bytes per second
  speed: number;
};

// Names and sizes are from the download pages and torrents of the
// distributions. The last torrent is the selected one.
const TORRENTS: Torrent[] = [
  {
    name: 'ubuntu-26.04.1-desktop-amd64.iso',
    size: 6482409472,
    done: 1,
    speed: 0,
  },
  {
    name: 'debian-13.8.0-amd64-netinst.iso',
    size: 794820608,
    done: 0.8,
    speed: 2 * MB,
  },
  {
    name: 'Fedora-Workstation-Live-x86_64-45',
    files: [
      { name: 'Fedora-Workstation-45-1.4-x86_64-CHECKSUM', size: 1062 },
      { name: 'Fedora-Workstation-Live-45-1.4.x86_64.iso', size: 2925092864 },
    ],
    done: 0,
    speed: 5 * MB,
  },
];

// Name, queue position, size, size remaining (hidden), status, progress and
// ETA, in pixels at the 100% scale
const COLUMN_WIDTHS = [250, 30, 70, 80, 95, 100, 80];

// The width that PicoTorrent gives to a new window
const DEFAULT_WINDOW_WIDTH = 450;

const ROOT = path.resolve(import.meta.dirname, '..');
const TARGET = path.join(ROOT, 'res', 'screenshot1.png');
const CAPTURE_SOURCE = path.join(ROOT, 'scripts', 'capture-window.cpp');

// The folder of the smoke test: Windows Firewall asks about every new path of
// the exe
const WORK_DIR = path.join(ROOT, 'build', 'smoke-test');
const EXE_NAME = 'PicoTorrent.exe';
const EXE = path.join(WORK_DIR, EXE_NAME);
const CAPTURE_EXE = path.join(WORK_DIR, 'capture-window.exe');
const DB_FILE = path.join(WORK_DIR, 'PicoTorrent.sqlite');
const DOWNLOADS_DIR = path.join(WORK_DIR, 'downloads');

const PIECE_SIZE = 4 * MB;

// The shown speed is an average and needs time to settle
const SPEED_UP_SECONDS = 8;

// Every process this script starts, to kill what is left after a failure
const APPS: ChildProcess[] = [];

function sleep(seconds: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, seconds * 1000));
}

function expect(condition: boolean, message: string): void {
  if (!condition) {
    throw new Error(message);
  }
}

async function waitFor(
  check: () => boolean,
  seconds: number,
  message: string,
): Promise<void> {
  const deadline = Date.now() + seconds * 1000;

  while (!check()) {
    expect(Date.now() < deadline, message);
    await sleep(0.25);
  }
}

type BencodeValue =
  | number
  | string
  | Buffer
  | BencodeValue[]
  | { [key: string]: BencodeValue };

function encodeBencode(value: BencodeValue): Buffer {
  if (typeof value === 'number') {
    return Buffer.from(`i${value}e`);
  }

  if (typeof value === 'string' || Buffer.isBuffer(value)) {
    const bytes = Buffer.from(value);

    return Buffer.concat([Buffer.from(`${bytes.length}:`), bytes]);
  }

  if (Array.isArray(value)) {
    return Buffer.concat([
      Buffer.from('l'),
      ...value.map(encodeBencode),
      Buffer.from('e'),
    ]);
  }

  const parts = [Buffer.from('d')];

  for (const key of Object.keys(value).sort()) {
    parts.push(encodeBencode(key), encodeBencode(value[key]));
  }

  parts.push(Buffer.from('e'));

  return Buffer.concat(parts);
}

function countBytes(torrent: Torrent): number {
  if (torrent.files === undefined) {
    return torrent.size ?? 0;
  }

  return torrent.files.reduce((sum, file) => sum + file.size, 0);
}

// The content is all zeros, so every full piece has the same hash
function hashPieces(size: number): Buffer {
  const hashZeros = (length: number): Buffer =>
    crypto.createHash('sha1').update(Buffer.alloc(length)).digest();

  const fullPieces = Math.floor(size / PIECE_SIZE);
  const rest = size % PIECE_SIZE;
  const hashes = [Buffer.alloc(fullPieces * 20, hashZeros(PIECE_SIZE))];

  if (rest > 0) {
    hashes.push(hashZeros(rest));
  }

  return Buffer.concat(hashes);
}

function writeTorrent(torrent: Torrent, port: number): string {
  const file = path.join(WORK_DIR, `${torrent.name}.torrent`);

  const info: { [key: string]: BencodeValue } = {
    name: torrent.name,
    'piece length': PIECE_SIZE,
    pieces: hashPieces(countBytes(torrent)),
    // Keeps the torrent out of DHT
    private: 1,
  };

  if (torrent.files === undefined) {
    info.length = countBytes(torrent);
  } else {
    info.files = torrent.files.map((entry) => ({
      length: entry.size,
      path: [entry.name],
    }));
  }

  const content: { [key: string]: BencodeValue } = { info };

  if (torrent.speed > 0) {
    content['url-list'] = [`http://127.0.0.1:${port}/${torrent.speed}/`];
  }

  fs.writeFileSync(file, encodeBencode(content));

  return file;
}

// A sparse file reads as zeros and takes no space on the disk
function writeContent(torrent: Torrent): void {
  if (torrent.done === 0) {
    return;
  }

  const file = path.join(DOWNLOADS_DIR, torrent.name);

  fs.writeFileSync(file, '');

  const result = spawnSync('fsutil', ['sparse', 'setflag', file]);

  expect(result.status === 0, `Could not make ${file} sparse`);
  fs.truncateSync(file, Math.floor(countBytes(torrent) * torrent.done));
}

// The last response for every speed that was asked for
const RESPONSES = new Map<number, Promise<void>>();

async function sendZeros(
  response: http.ServerResponse,
  size: number,
  speed: number,
): Promise<void> {
  const startedAt = Date.now();
  let sent = 0;

  while (sent < size && !response.destroyed) {
    await sleep(0.05);

    const seconds = (Date.now() - startedAt) / 1000;
    const due = Math.min(size, Math.floor(seconds * speed));

    response.write(Buffer.alloc(due - sent));
    sent = due;
  }

  response.end();
}

// Serves zeros; the first part of the path is the speed in bytes per second
function handleRequest(
  request: http.IncomingMessage,
  response: http.ServerResponse,
): void {
  const speed = Number(request.url?.split('/')[1]);
  const range = /^bytes=(\d+)-(\d+)$/.exec(request.headers.range ?? '');

  if (range === null) {
    response.writeHead(400).end();

    return;
  }

  const [first, last] = [Number(range[1]), Number(range[2])];
  const size = last - first + 1;

  response.writeHead(206, {
    'Content-Length': size,
    'Content-Range': `bytes ${first}-${last}/*`,
  });

  // libtorrent sends several requests at once. One after another, they keep
  // to the speed together.
  const previous = RESPONSES.get(speed) ?? Promise.resolve();

  RESPONSES.set(
    speed,
    previous.then(() => sendZeros(response, size, speed)),
  );
}

function startServer(): Promise<http.Server> {
  const server = http.createServer(handleRequest);

  return new Promise((resolve) => {
    server.listen(0, '127.0.0.1', () => resolve(server));
  });
}

// PicoTorrent has no dark theme setting of its own, it follows Windows
function isDarkTheme(): boolean {
  const result = spawnSync(
    'reg',
    [
      'query',
      'HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize',
      '/v',
      'AppsUseLightTheme',
    ],
    { encoding: 'utf8' },
  );

  return /\b0x0\b/.test(result.stdout);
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

function hasWindow(app: ChildProcess): boolean {
  const result = spawnSync(
    'tasklist',
    ['/FI', `PID eq ${app.pid}`, '/FI', 'WINDOWTITLE eq PicoTorrent', '/NH'],
    { encoding: 'utf8' },
  );

  return result.stdout.includes(EXE_NAME);
}

// Without /F, taskkill closes the window as a user would
async function closeApp(app: ChildProcess): Promise<void> {
  await waitFor(() => hasWindow(app), 15, 'PicoTorrent has no window');
  spawnSync('taskkill', ['/PID', String(app.pid)]);
  await waitFor(() => !isRunning(app), 15, 'PicoTorrent did not exit');
}

function killLeftovers(): void {
  for (const app of APPS) {
    if (isRunning(app)) {
      spawnSync('taskkill', ['/F', '/PID', String(app.pid)]);
    }
  }
}

// Setting values and window states are stored as JSON text
function updateProfile(): void {
  const db = new DatabaseSync(DB_FILE);

  const updateSetting = (key: string, value: unknown): void => {
    const query = 'UPDATE setting SET value = ? WHERE key = ?';
    const result = db.prepare(query).run(JSON.stringify(value), key);

    expect(result.changes === 1, `No setting ${key} in the database`);
  };

  const readState = (key: string): unknown => {
    const query = 'SELECT value FROM persistent_object WHERE key = ?';
    const row = db.prepare(query).get(key);

    expect(row !== undefined, `No window state ${key} in the database`);

    return JSON.parse(String(row?.value));
  };

  const updateState = (key: string, value: unknown): void => {
    const query = 'UPDATE persistent_object SET value = ? WHERE key = ?';

    db.prepare(query).run(JSON.stringify(value), key);
  };

  try {
    updateSetting('locale_name', 'en-US');
    updateSetting('update_checks.enabled', false);
    // Checks the files several times faster
    updateSetting('libtorrent.hashing_threads', os.availableParallelism());

    const width = Number(readState('Window/MainFrame/w'));
    const scale = width / DEFAULT_WINDOW_WIDTH;

    // JSON text inside a JSON string
    const widthsKey = 'torrentViewCtrl/TorrentListView/Widths';
    const widths: number[] = JSON.parse(String(readState(widthsKey)));

    COLUMN_WIDTHS.forEach((columnWidth, index) => {
      widths[index] = Math.round(columnWidth * scale);
    });

    updateState(widthsKey, JSON.stringify(widths));
  } finally {
    db.close();
  }
}

function hasCompiler(): boolean {
  return spawnSync('cl').error === undefined;
}

// Node cannot call Windows functions, so a small C++ program does it
function compileCapture(): void {
  const result = spawnSync(
    'cl',
    ['/nologo', '/W4', '/EHsc', `/Fe:${CAPTURE_EXE}`, CAPTURE_SOURCE],
    { cwd: WORK_DIR, encoding: 'utf8' },
  );

  expect(
    result.status === 0,
    `Could not compile ${CAPTURE_SOURCE}:\n${result.stdout}`,
  );
}

// Not spawnSync: it would stop the server and so the downloads
function captureWindow(): Promise<void> {
  const capture = spawn(CAPTURE_EXE, [TARGET], { stdio: 'inherit' });

  return new Promise((resolve, reject) => {
    capture.on('error', reject);
    capture.on('exit', (code) => {
      if (code === 0) {
        resolve();
      } else {
        reject(new Error(`capture-window.exe exited with code ${code}`));
      }
    });
  });
}

async function takeScreenshot(source: string): Promise<void> {
  fs.rmSync(WORK_DIR, { recursive: true, force: true });
  fs.mkdirSync(DOWNLOADS_DIR, { recursive: true });
  fs.copyFileSync(source, EXE);
  compileCapture();

  // The first run creates the profile
  await closeApp(startApp([]));
  updateProfile();

  const server = await startServer();
  const { port } = server.address() as AddressInfo;

  try {
    const torrents = TORRENTS.map((torrent) => writeTorrent(torrent, port));

    TORRENTS.forEach(writeContent);

    const app = startApp([
      '--silent',
      '--save-path',
      DOWNLOADS_DIR,
      ...torrents,
    ]);

    const downloads = TORRENTS.filter((torrent) => torrent.speed > 0);

    await waitFor(
      () => downloads.every((torrent) => RESPONSES.has(torrent.speed)),
      60,
      'The downloads did not start',
    );
    await sleep(SPEED_UP_SECONDS);
    await captureWindow();
    await closeApp(app);
  } finally {
    server.closeAllConnections();
    server.close();
  }
}

const source = process.argv[2];

if (source === undefined) {
  console.log('Usage: node scripts/take-screenshot.ts <PicoTorrent.exe>');
  process.exit(1);
}

// A second instance would hand the torrents to the running client
if (isPicoTorrentRunning()) {
  console.log(`${EXE_NAME} is running, close it and run again`);
  process.exit(1);
}

if (!hasCompiler()) {
  console.log('No C++ compiler, run from an x64 Native Tools Command Prompt');
  process.exit(1);
}

if (!isDarkTheme()) {
  console.log('Windows uses the light theme, switch it to dark and run again');
  process.exit(1);
}

try {
  await takeScreenshot(source);
  fs.rmSync(WORK_DIR, { recursive: true, force: true });
  console.log(`Saved ${TARGET}`);
} catch (error) {
  killLeftovers();
  console.log(`No screenshot: ${(error as Error).message}`);
  console.log(`The files are kept in ${WORK_DIR}`);
  process.exitCode = 1;
}
