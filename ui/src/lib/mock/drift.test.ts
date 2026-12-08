// @vitest-environment node
// The mock protocol server mirrors two things from the core: the settings schema and the grant
// matrix. These tests read the Rust source and the trust-boundaries document so that the mirror
// fails loudly when either changes.
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { CALLERS, GRANTS } from './grants';
import { BUILTIN_ENGINES, NEW_TAB_READABLE_SETTINGS, SCHEMA } from './settings-schema';

const repo = fileURLToPath(new URL('../../../../', import.meta.url));
const read = (path: string) => readFileSync(`${repo}${path}`, 'utf8');

function stringArray(source: string): string[] {
  return [...source.matchAll(/"([^"]*)"/gu)].map((m) => m[1] ?? '');
}

describe('mock settings schema matches crates/vb-core/src/settings.rs', () => {
  const rust = read('crates/vb-core/src/settings.rs');
  const constants = new Map<string, string[]>();
  for (const m of rust.matchAll(/pub const (\w+): &\[&str\] = &\[([^\]]*)\];/gu)) {
    constants.set(m[1] ?? '', stringArray(m[2] ?? ''));
  }
  const schemaBlock = rust.slice(rust.indexOf('pub const SCHEMA'), rust.indexOf('];', rust.indexOf('pub const SCHEMA')));
  const defs = [...schemaBlock.matchAll(/SettingDef \{([\s\S]*?)\n {4}\}/gu)].map((m) => `${m[1] ?? ''}\n`);
  const field = (def: string, name: string) => new RegExp(`${name}: ([^\\n]*),\\n`, 'u').exec(def)?.[1]?.trim() ?? '';

  it('declares the same settings in the same order', () => {
    expect(defs.map((d) => JSON.parse(field(d, 'key')))).toEqual(SCHEMA.map((d) => d.key));
  });

  it.each(SCHEMA.map((d, i) => [d.key, i] as const))('%s has the same section, options, rule and flags', (_key, i) => {
    const def = defs[i] ?? '';
    const mine = SCHEMA[i]!;
    expect(JSON.parse(field(def, 'section'))).toBe(mine.section);
    const options = field(def, 'options');
    expect(options.startsWith('&[') ? stringArray(options) : constants.get(options)).toEqual([...mine.options]);
    const rule = field(def, 'rule').replace('Rule::', '');
    expect(rule.charAt(0).toLowerCase() + rule.slice(1)).toBe(mine.rule);
    const dflt = field(def, 'default');
    const expected =
      mine.default === null ? 'Default::InitialLanguage' : typeof mine.default === 'boolean' ? `Default::Bool(${mine.default})` : `Default::Str(${JSON.stringify(mine.default)})`;
    expect(dflt.replace('NEW_TAB_URL', JSON.stringify('vietbrowser://newtab/'))).toBe(expected);
    expect(field(def, 'restart_required')).toBe(String(mine.restartRequired));
    expect(field(def, 'less_safe')).toBe(mine.lessSafe === null ? 'None' : `Some(${mine.lessSafe})`);
    expect(field(def, 'availability')).toBe(mine.availability === 'always' ? 'Availability::Always' : 'Availability::ReputationService');
  });

  it('offers the same built-in search engines as vb-omnibox', () => {
    const omnibox = read('crates/vb-omnibox/src/search.rs');
    const engines = [...omnibox.matchAll(/id: "(\w+)",\n\s+name: "[^"]+",\n\s+template: "([^"]+)"/gu)].map((m) => [m[1], m[2]]);
    expect(Object.fromEntries(engines)).toEqual(BUILTIN_ENGINES);
  });

  it('uses the new-tab read subset of vb-security', () => {
    const grants = read('crates/vb-security/src/grants.rs');
    const m = /NEW_TAB_READABLE_SETTINGS: &\[&str\] = &\[([^\]]*)\]/u.exec(grants);
    expect(stringArray(m?.[1] ?? '')).toEqual([...NEW_TAB_READABLE_SETTINGS]);
  });
});

describe('mock grant matrix matches docs/architecture/trust-boundaries.md', () => {
  const doc = read('docs/architecture/trust-boundaries.md');
  const section = doc.slice(doc.indexOf('## Grant matrix'), doc.indexOf('Payload-dependent rules'));
  const rows = section
    .split('\n')
    .filter((l) => /^\| `[a-zA-Z.]+` \|/u.test(l))
    .map((l) => l.split('|').map((c) => c.trim()).filter(Boolean));

  it('lists the same commands', () => {
    expect(rows.map((r) => r[0]?.replaceAll('`', ''))).toEqual(Object.keys(GRANTS));
  });

  it('grants each command to the same callers (web content gets nothing)', () => {
    for (const row of rows) {
      const type = row[0]?.replaceAll('`', '') ?? '';
      expect(row.slice(1, 1 + CALLERS.length), type).toEqual([...(GRANTS[type] ?? [])]);
      expect(row[1 + CALLERS.length], `${type} for web content`).toBe('no');
    }
  });
});
