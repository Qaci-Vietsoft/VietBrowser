// @vitest-environment node
import { describe, expect, it } from 'vitest';
import { ESLint } from 'eslint';
import { fileURLToPath } from 'node:url';

// The lint configuration must reject markup sinks (design D5/D11). The fixtures are
// excluded from `npm run lint`; this test lints them explicitly and expects errors.
const root = fileURLToPath(new URL('..', import.meta.url));

async function lintFixture(name: string) {
  const eslint = new ESLint({ cwd: root, ignore: false });
  const [result] = await eslint.lintFiles([`tests/lint-fixtures/${name}`]);
  return (result?.messages ?? []).map((m) => m.ruleId);
}

describe('lint rules forbid markup sinks', () => {
  it('rejects {@html}', async () => {
    expect(await lintFixture('at-html.svelte')).toContain('svelte/no-at-html-tags');
  }, 30_000);
  it('rejects innerHTML assignment', async () => {
    expect(await lintFixture('inner-html.ts')).toContain('no-restricted-properties');
  }, 30_000);
});
