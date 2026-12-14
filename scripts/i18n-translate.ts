// Fills missing strings in lang/*.json through an OpenAI-compatible
// chat completions API.
// Usage: node scripts/i18n-translate.ts [locale...] [--keys key1,key2]

import fs from 'node:fs';
import path from 'node:path';
import { parseArgs } from 'node:util';

const ROOT = path.resolve(import.meta.dirname, '..');
const LANG_DIR = path.join(ROOT, 'lang');
const SRC_DIR = path.join(ROOT, 'src');
const ENV_FILE = path.join(ROOT, '.env');
const SOURCE_LOCALE = 'en-US';

if (fs.existsSync(ENV_FILE)) {
  process.loadEnvFile(ENV_FILE);
}

const API_URL = process.env.PICOTORRENT_I18N_TRANSLATE_API_URL;
const API_KEY = process.env.PICOTORRENT_I18N_TRANSLATE_API_KEY;
const MODEL = process.env.PICOTORRENT_I18N_TRANSLATE_MODEL;

if (!API_URL || !API_KEY || !MODEL) {
  console.error(
    'Set PICOTORRENT_I18N_TRANSLATE_API_URL, ' +
      'PICOTORRENT_I18N_TRANSLATE_API_KEY and ' +
      'PICOTORRENT_I18N_TRANSLATE_MODEL in the environment or in .env',
  );
  process.exit(1);
}

const { values: options, positionals } = parseArgs({
  allowPositionals: true,
  options: { keys: { type: 'string' } },
});

const FORCED_KEYS = (options.keys ?? '')
  .split(',')
  .map((key) => key.trim())
  .filter(Boolean);

type LangFile = { lines: Map<string, string>; values: Map<string, string> };

// Keeps each raw line next to its value, so untouched lines are written
// back byte-identical.
function readLangFile(locale: string): LangFile {
  const file = path.join(LANG_DIR, `${locale}.json`);
  const result: LangFile = { lines: new Map(), values: new Map() };

  if (!fs.existsSync(file)) {
    return result;
  }

  for (const line of fs.readFileSync(file, 'utf8').split(/\r?\n/)) {
    const raw = line.replace(/,$/, '');

    if (raw === '{' || raw === '}' || raw === '') {
      continue;
    }

    const [[key, value]] = Object.entries(JSON.parse(`{${raw}}`));

    result.lines.set(key, raw);
    result.values.set(key, value as string);
  }

  return result;
}

function writeLangFile(locale: string, file: LangFile, order: string[]): void {
  const known = order.filter((key) => file.lines.has(key));
  const unknown = [...file.lines.keys()].filter((key) => !order.includes(key));
  const body = [...known, ...unknown]
    .map((key) => file.lines.get(key))
    .join(',\n');

  fs.writeFileSync(path.join(LANG_DIR, `${locale}.json`), `{\n${body}\n}\n`);
}

// Collects up to three source lines that use each key, as
// "picotorrent/ui/mainframe.cpp: mainMenu->Append(...,
// i18n("main_menu.file.title"));".
function findUsages(): Map<string, string[]> {
  const usages = new Map<string, string[]>();
  const names = fs.readdirSync(SRC_DIR, { recursive: true }) as string[];
  const sources = names.filter((name) => /\.(cpp|hpp|h)$/.test(name));

  for (const name of sources) {
    const relative = name.replaceAll('\\', '/');
    const text = fs.readFileSync(path.join(SRC_DIR, name), 'utf8');

    for (const line of text.split('\n')) {
      for (const match of line.matchAll(/i18n\("([^"]+)"\)/g)) {
        const list = usages.get(match[1]) ?? [];

        if (list.length < 3) {
          list.push(`${relative}: ${line.trim()}`);
        }

        usages.set(match[1], list);
      }
    }
  }

  return usages;
}

function validate(english: string, translated: unknown): string[] {
  if (translated === undefined) {
    return ['missing from the response'];
  }

  if (typeof translated !== 'string' || translated.trim() === '') {
    return ['empty translation'];
  }

  const listPlaceholders = (text: string): string =>
    (text.match(/\{\d+\}/g) ?? []).sort().join(' ');
  const countAccelerators = (text: string): number =>
    text.replaceAll('&&', '').split('&').length - 1;
  const countNewlines = (text: string): number => text.split('\n').length - 1;
  const errors: string[] = [];

  if (listPlaceholders(english) !== listPlaceholders(translated)) {
    const expected = listPlaceholders(english) || 'none';

    errors.push(`placeholders must be exactly: ${expected}`);
  }

  if (countAccelerators(english) !== countAccelerators(translated)) {
    const expected = countAccelerators(english);

    errors.push(`must contain exactly ${expected} single '&' accelerator(s)`);
  }

  if (countNewlines(english) !== countNewlines(translated)) {
    errors.push(`must contain exactly ${countNewlines(english)} line break(s)`);
  }

  if (translated.length > english.length * 3 + 10) {
    errors.push('too long compared to the English text');
  }

  return errors;
}

function buildSystemPrompt(locale: string): string {
  const language = new Intl.DisplayNames(['en'], { type: 'language' })
    .of(locale);

  return `
You translate the user interface of PicoTorrent, a BitTorrent client for Windows, from English to ${language} (${locale}).

Rules:

- Translate each requested key. Return a JSON object that maps each requested key to its translated string, and nothing else.
- Keep placeholders such as {0}, {1}, {2} exactly as they are.
- A single '&' marks the keyboard accelerator: keep exactly one '&' before a suitable letter, or, where customary for the language, append '(&X)' with the English accelerator letter. '&&' is a literal ampersand.
- Keep line breaks, punctuation style, emoji and symbols.
- Keep strings short: they are menu items, buttons, column headers and labels.
- Use the terminology common in BitTorrent clients in this language and stay consistent with the existing translations.
- Do not translate these names and abbreviations: PicoTorrent, BitTorrent, libtorrent, Rasterbar-libtorrent, Boost, OpenSSL, wxWidgets, GitHub, DHT, PeX, LSD, UPnP, NAT-PMP, HTTP, SOCKS5, IP, URL, DL, UL, ETA.
`.trim();
}

type Context = {
  english: Map<string, string>;
  existing: Map<string, string>;
  usages: Map<string, string[]>;
};

async function request(
  locale: string,
  keys: string[],
  context: Context,
  feedback: string[],
): Promise<Record<string, unknown>> {
  const { english, existing, usages } = context;

  const translate = keys.map((key) => [
    key,
    { english: english.get(key), usedIn: usages.get(key) ?? [] },
  ]);

  const existingTranslations = [...existing]
    .filter(([key]) => !keys.includes(key))
    .map(([key, value]) => [
      key,
      { english: english.get(key), translated: value },
    ]);

  const input = {
    translate: Object.fromEntries(translate),
    existingTranslations: Object.fromEntries(existingTranslations),
  };

  const messages = [
    { role: 'system', content: buildSystemPrompt(locale) },
    { role: 'user', content: JSON.stringify(input, null, 2) },
  ];

  if (feedback.length > 0) {
    messages.push({
      role: 'user',
      content: `A previous attempt was rejected:\n${feedback.join('\n')}\n` +
        'Fix these translations.',
    });
  }

  const response = await fetch(API_URL!, {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      Authorization: `Bearer ${API_KEY}`,
    },
    body: JSON.stringify({
      model: MODEL,
      temperature: 0,
      messages,
      response_format: { type: 'json_object' },
    }),
  });

  if (!response.ok) {
    const text = (await response.text()).slice(0, 500);

    throw new Error(`HTTP ${response.status}: ${text}`);
  }

  const data = await response.json();
  const result = JSON.parse(data.choices[0].message.content);

  if (typeof result !== 'object' || result === null) {
    throw new Error('the response is not a JSON object');
  }

  return result;
}

async function translateLocale(
  locale: string,
  english: Map<string, string>,
  usages: Map<string, string[]>,
): Promise<void> {
  const order = [...english.keys()];
  const file = readLangFile(locale);
  const context = { english, existing: file.values, usages };
  const keys = order.filter(
    (key) => !file.values.has(key) || FORCED_KEYS.includes(key),
  );

  if (keys.length === 0) {
    console.log(`${locale}: nothing to translate`);
    return;
  }

  const accepted = new Map<string, string>();
  let failures = new Map<string, string[]>();
  let pending = keys;
  let feedback: string[] = [];

  for (let attempt = 1; attempt <= 2 && pending.length > 0; attempt++) {
    const result = await request(locale, pending, context, feedback);

    failures = new Map();

    for (const key of pending) {
      const errors = validate(english.get(key)!, result[key]);

      if (errors.length > 0) {
        failures.set(key, errors);
      } else {
        accepted.set(key, result[key] as string);
      }
    }

    pending = [...failures.keys()];
    feedback = [...failures].map(([key, errors]) => {
      const value = JSON.stringify(result[key]);

      return `${key}: ${value} — ${errors.join('; ')}`;
    });
  }

  for (const [key, value] of accepted) {
    const line = `  ${JSON.stringify(key)}: ${JSON.stringify(value)}`;

    file.lines.set(key, line);
  }

  writeLangFile(locale, file, order);

  const added = [...accepted.keys()].filter((key) => !file.values.has(key));
  const retranslated = accepted.size - added.length;

  console.log(
    `${locale}: ${added.length} added, ${retranslated} retranslated, ` +
      `${failures.size} skipped`,
  );

  for (const [key, errors] of failures) {
    console.log(`  skipped ${key}: ${errors.join('; ')}`);
  }
}

function isLocaleTag(tag: string): boolean {
  try {
    return Intl.getCanonicalLocales(tag)[0] === tag && tag.includes('-');
  } catch {
    return false;
  }
}

function listLocales(): string[] {
  return fs
    .readdirSync(LANG_DIR)
    .filter((file) => file.endsWith('.json'))
    .map((file) => file.slice(0, -'.json'.length))
    .filter((locale) => locale !== SOURCE_LOCALE);
}

const english = readLangFile(SOURCE_LOCALE).values;
const unknownKeys = FORCED_KEYS.filter((key) => !english.has(key));

if (unknownKeys.length > 0) {
  console.warn(`Unknown keys ignored: ${unknownKeys.join(', ')}`);
}

let locales = positionals;

if (locales.length === 0) {
  locales = listLocales();
}

const usages = findUsages();

for (const locale of locales) {
  if (locale === SOURCE_LOCALE || !isLocaleTag(locale)) {
    console.error(`${locale}: not a valid target locale tag`);
    process.exitCode = 1;
    continue;
  }

  try {
    await translateLocale(locale, english, usages);
  } catch (error) {
    console.error(`${locale}: ${(error as Error).message}`);
    process.exitCode = 1;
  }
}
