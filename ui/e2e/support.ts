// Shared fixtures and helpers of the L2 UI tests (mock protocol, Chromium and WebKit).
//
// - `test`: every test fails on a CSP violation, an uncaught page error or a console error, so
//   the strict CSP of the built documents is exercised by the whole suite.
// - `msg(lang, id, args)`: the catalog text, read from locales/ with Fluent, so assertions follow
//   the catalogs instead of repeating their text.
// - `openChrome` / `openPage`: load a document of the mock build and wait until it is ready.
// - `axe(page)`: the automated accessibility check (critical and serious violations).
import { readdirSync, readFileSync } from 'node:fs';
import { AxeBuilder } from '@axe-core/playwright';
import { FluentBundle, FluentResource, type FluentVariable } from '@fluent/bundle';
import { test as base, expect, type Page, type TestInfo } from '@playwright/test';

export { expect };

declare global {
  interface Window {
    __vbCsp?: string[];
    /** Set while the test tool itself acts on the page (see `screenshot`). */
    __vbCspIgnore?: boolean;
  }
}

export const test = base.extend<{ guard: void }>({
  guard: [
    async ({ page }, use) => {
      const problems: string[] = [];
      page.on('pageerror', (e) => problems.push(`page error: ${e.message}`));
      page.on('console', (m) => {
        // CSP violations are collected from `securitypolicyviolation` events below.
        if (m.type() === 'error' && !m.text().includes('Content Security Policy')) problems.push(`console error: ${m.text()}`);
      });
      await page.addInitScript(() => {
        document.addEventListener('securitypolicyviolation', (e) => {
          if (window.__vbCspIgnore) return;
          window.__vbCsp = [...(window.__vbCsp ?? []), `${e.violatedDirective} ${e.blockedURI}`];
        });
      });
      await use();
      const csp = await page.evaluate(() => window.__vbCsp ?? []).catch(() => [] as string[]);
      expect([...problems, ...csp.map((c) => `CSP violation: ${c}`)], 'page errors and CSP violations').toEqual([]);
    },
    { auto: true },
  ],
});

// ---------------------------------------------------------------------------------------------
// Catalogs

export type Lang = 'vi' | 'en';
const LOCALES = new URL('../../locales/', import.meta.url);
const bundles = new Map<Lang, FluentBundle>();

function bundle(lang: Lang): FluentBundle {
  let b = bundles.get(lang);
  if (!b) {
    b = new FluentBundle(lang === 'vi' ? 'vi-VN' : 'en-US', { useIsolating: false });
    const dir = new URL(`${lang}/`, LOCALES);
    for (const file of readdirSync(dir).filter((f) => f.endsWith('.ftl')).sort()) {
      const errors = b.addResource(new FluentResource(readFileSync(new URL(file, dir), 'utf8')));
      if (errors.length > 0) throw new Error(`${lang}/${file}: ${errors.map(String).join('; ')}`);
    }
    bundles.set(lang, b);
  }
  return b;
}

/** The catalog text of `id` (or `message.attribute`) in `lang`. */
export function msg(lang: Lang, id: string, args?: Record<string, FluentVariable>): string {
  const b = bundle(lang);
  const [name = '', attr] = id.split('.');
  const m = b.getMessage(name);
  const pattern = attr ? m?.attributes[attr] : m?.value;
  if (!pattern) throw new Error(`no message ${id} in ${lang}`);
  const errors: Error[] = [];
  const text = b.formatPattern(pattern, args ?? null, errors);
  if (errors.length > 0) throw new Error(`${id}: ${errors.map(String).join('; ')}`);
  return text;
}

// ---------------------------------------------------------------------------------------------
// Documents

async function ready(page: Page): Promise<void> {
  await page.locator('html[data-vb-ready="true"]').waitFor({ state: 'attached' });
}

/** Opens the chrome with mock options, e.g. `fixture=single&platform=windows&lang=en`. */
export async function openChrome(page: Page, query = ''): Promise<void> {
  await page.goto(`/index.html${query ? `?${query}` : ''}`);
  await ready(page);
}

/** Opens an internal page document: `settings`, `history` or `newtab`. */
export async function openPage(page: Page, name: 'settings' | 'history' | 'newtab', query = ''): Promise<void> {
  await page.goto(`/${name}.html${query ? `?${query}` : ''}`);
  await ready(page);
}

/**
 * A screenshot for the report. Playwright's WebKit screenshot inserts a style element into the
 * page, which the strict CSP refuses; violations while it runs come from the test tool, not from
 * the UI, and are not counted.
 */
export async function screenshot(page: Page, options: { fullPage?: boolean } = {}): Promise<Buffer> {
  await page.evaluate(() => {
    window.__vbCspIgnore = true;
  });
  try {
    return await page.screenshot({ ...options, caret: 'initial' });
  } finally {
    await page.evaluate(async () => {
      await new Promise((r) => setTimeout(r, 50));
      window.__vbCspIgnore = false;
    });
  }
}

// ---------------------------------------------------------------------------------------------
// Accessibility

export const AXE_TAGS = ['wcag2a', 'wcag2aa', 'wcag21a', 'wcag21aa', 'wcag22aa'];

export interface AxeFinding {
  id: string;
  impact: string;
  help: string;
  targets: string[];
  html: string[];
}

/** Critical and serious axe violations on the page (WCAG 2.2 A/AA rules). */
export async function axe(page: Page, testInfo?: TestInfo): Promise<AxeFinding[]> {
  const results = await new AxeBuilder({ page }).withTags(AXE_TAGS).analyze();
  const findings = results.violations
    .filter((v) => v.impact === 'critical' || v.impact === 'serious')
    .map((v) => ({
      id: v.id,
      impact: v.impact ?? '',
      help: v.help,
      targets: v.nodes.map((n) => n.target.join(' ')),
      html: v.nodes.map((n) => n.html),
    }));
  if (testInfo) {
    await testInfo.attach('axe-results.json', {
      body: JSON.stringify({ violations: results.violations, passes: results.passes.length }, null, 2),
      contentType: 'application/json',
    });
  }
  return findings;
}

/** Elements whose content overflows their box (a clipped control), as short descriptions. */
export async function clippedControls(page: Page): Promise<string[]> {
  return page.evaluate(() => {
    const out: string[] = [];
    const controls = document.querySelectorAll<HTMLElement>(
      'button, a[href], input, select, textarea, [role="tab"], [role="combobox"], [role="option"], [role="menuitem"], label, h1, h2',
    );
    for (const el of controls) {
      if (el.closest('[hidden], .sr-only') || el.getClientRects().length === 0) continue;
      const style = getComputedStyle(el);
      if (style.visibility === 'hidden' || style.display === 'none') continue;
      const name = `${el.tagName.toLowerCase()}${el.dataset['testid'] ? `[data-testid=${el.dataset['testid']}]` : ''}`;
      // Text cut off inside the control (single-line inputs scroll by design).
      const clipsX = el.scrollWidth > el.clientWidth + 1 && !(el instanceof HTMLInputElement) && style.overflowX !== 'visible';
      const clipsY = el.scrollHeight > el.clientHeight + 1 && style.overflowY !== 'visible' && !(el instanceof HTMLSelectElement);
      if ((clipsX || clipsY) && style.textOverflow !== 'ellipsis') out.push(`${name}: content overflows its box`);
      // The control outside the viewport horizontally (unreachable).
      const r = el.getBoundingClientRect();
      if (r.right > document.documentElement.clientWidth + 1 || r.left < -1) out.push(`${name}: outside the viewport`);
    }
    return out;
  });
}
