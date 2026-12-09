// @vitest-environment node
import { describe, expect, it } from 'vitest';
import { ESLint } from 'eslint';
import { fileURLToPath } from 'node:url';

// The lint configuration must reject markup sinks (design D5/D11) and raw user-visible text
// (design D10/D11). The fixtures are excluded from `npm run lint`; these tests lint them
// explicitly and expect errors.
const root = fileURLToPath(new URL('..', import.meta.url));

async function lintMessages(name: string) {
  const eslint = new ESLint({ cwd: root, ignore: false });
  const [result] = await eslint.lintFiles([`tests/lint-fixtures/${name}`]);
  return result?.messages ?? [];
}

async function lintFixture(name: string) {
  return (await lintMessages(name)).map((m) => m.ruleId);
}

async function rawLiteralLines(name: string) {
  return (await lintMessages(name)).filter((m) => m.ruleId === 'vb/no-raw-literals').map((m) => m.line);
}

describe('lint rules forbid markup sinks', () => {
  it('rejects {@html}', async () => {
    expect(await lintFixture('at-html.svelte')).toContain('svelte/no-at-html-tags');
  }, 30_000);
  it('rejects innerHTML assignment', async () => {
    expect(await lintFixture('inner-html.ts')).toContain('no-restricted-properties');
  }, 30_000);
});

describe('lint rules forbid raw user-visible literals', () => {
  // covers: localization/supported-ui-languages#catalog-completeness
  it('rejects raw text, attributes and markup expressions in Svelte components', async () => {
    // title text; aria-label and title; placeholder; alt; text; ternary; template; option label
    expect(await rawLiteralLines('raw-literals.svelte')).toEqual([6, 7, 7, 8, 9, 10, 11, 12, 13]);
  }, 30_000);

  // covers: localization/supported-ui-languages#catalog-completeness
  it('rejects raw strings written to user-visible DOM properties and attributes', async () => {
    expect(await rawLiteralLines('raw-literals.ts')).toEqual([2, 3, 4]);
  }, 30_000);

  // covers: localization/supported-ui-languages#catalog-completeness
  it('accepts text that comes from the catalogs', async () => {
    expect(await lintMessages('localized.svelte')).toEqual([]);
  }, 30_000);

  it('names the offending text and the fix', async () => {
    const [first] = (await lintMessages('raw-literals.svelte')).filter(
      (m) => m.ruleId === 'vb/no-raw-literals',
    );
    expect(first?.message).toContain('"VietBrowser"');
    expect(first?.message).toContain("t('message-id')");
  }, 30_000);
});
