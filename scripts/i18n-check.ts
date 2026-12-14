// Checks lang/*.json against the i18n keys used in src and against en-US.
// Usage: node scripts/i18n-check.ts

import fs from 'node:fs';
import path from 'node:path';

const ROOT = path.resolve(import.meta.dirname, '..');
const LANG_DIR = path.join(ROOT, 'lang');
const SRC_DIR = path.join(ROOT, 'src');
const SOURCE_LOCALE = 'en-US';

function readLangFile(locale: string): Map<string, string> {
  const file = path.join(LANG_DIR, `${locale}.json`);
  const data = JSON.parse(fs.readFileSync(file, 'utf8'));
  const values = new Map<string, string>();

  for (const [key, value] of Object.entries(data)) {
    if (typeof value !== 'string') {
      throw new Error(`${key}: the value is not a string`);
    }

    values.set(key, value);
  }

  return values;
}

function listLocales(): string[] {
  return fs
    .readdirSync(LANG_DIR)
    .filter((file) => file.endsWith('.json'))
    .map((file) => file.slice(0, -'.json'.length))
    .filter((locale) => locale !== SOURCE_LOCALE);
}

type Usages = { keys: Set<string>; dynamic: string[] };

// Collects the keys of i18n("...") calls, and lists the calls whose key is
// not a string literal, since their keys cannot be checked.
function findUsages(): Usages {
  const usages: Usages = { keys: new Set(), dynamic: [] };
  const names = fs.readdirSync(SRC_DIR, { recursive: true }) as string[];
  const sources = names.filter((name) => /\.(cpp|hpp|h)$/.test(name));

  for (const name of sources) {
    const relative = name.replaceAll('\\', '/');
    const text = fs.readFileSync(path.join(SRC_DIR, name), 'utf8');

    for (const [index, line] of text.split('\n').entries()) {
      if (line.trimStart().startsWith('#define')) {
        continue;
      }

      const calls = line.match(/\bi18n\(/g) ?? [];
      const literals = [...line.matchAll(/\bi18n\("([^"]+)"\)/g)];

      for (const match of literals) {
        usages.keys.add(match[1]);
      }

      if (calls.length > literals.length) {
        usages.dynamic.push(`${relative}:${index + 1}: ${line.trim()}`);
      }
    }
  }

  return usages;
}

// fmt-style replacement fields such as {0}, sorted; {{ and }} are
// literal braces.
function listPlaceholders(text: string): string {
  const fields = text
    .replaceAll('{{', '')
    .replaceAll('}}', '')
    .match(/\{[^{}]*\}/g) ?? [];

  return fields.sort().join(' ') || 'none';
}

const problems = new Map<string, string[]>();

function report(title: string, line: string): void {
  const lines = problems.get(title) ?? [];

  lines.push(line);
  problems.set(title, lines);
}

const english = readLangFile(SOURCE_LOCALE);
const usages = findUsages();

for (const key of [...usages.keys].sort()) {
  if (!english.has(key)) {
    report(`Used in src, missing from ${SOURCE_LOCALE}`, key);
  }
}

for (const key of english.keys()) {
  if (!usages.keys.has(key)) {
    report(`In ${SOURCE_LOCALE}, not used in src`, key);
  }
}

for (const call of usages.dynamic) {
  report('i18n() calls with a non-literal key', call);
}

for (const locale of listLocales()) {
  let values: Map<string, string>;

  try {
    values = readLangFile(locale);
  } catch (error) {
    report('Unreadable files', `${locale}: ${(error as Error).message}`);
    continue;
  }

  for (const [key, value] of values) {
    const source = english.get(key);

    if (source === undefined) {
      report(
        `In other locales, missing from ${SOURCE_LOCALE}`,
        `${locale}: ${key}`,
      );
      continue;
    }

    const expected = listPlaceholders(source);
    const actual = listPlaceholders(value);

    if (expected !== actual) {
      report(
        `Placeholders differ from ${SOURCE_LOCALE}`,
        `${locale}: ${key}: expected ${expected}, got ${actual}`,
      );
    }
  }
}

if (problems.size === 0) {
  console.log('No problems found');
} else {
  for (const [title, lines] of problems) {
    console.log(`${title} (${lines.length}):`);

    for (const line of lines) {
      console.log(`  ${line}`);
    }

    console.log();
  }

  process.exitCode = 1;
}
