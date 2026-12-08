// Task 4.9: accessibility of the chrome and the internal pages.
//
// - axe-core (WCAG 2.2 A/AA rules) on every document and on each overlay and browser-owned
//   surface: no critical or serious violation in either engine. A seeded unlabeled control
//   (`?fixture=unlabeled-control`, mock build only) must make the check fail.
// - F6 focus regions, visible focus, and forced colors with 200% text: no control is clipped
//   (asserted programmatically; screenshots are attached to the report).
import type { Page, TestInfo } from '@playwright/test';
import { axe, clippedControls, expect, msg, openChrome, openPage, screenshot, test } from './support';

async function expectNoViolations(page: Page, testInfo: TestInfo) {
  const findings = await axe(page, testInfo);
  expect(findings, JSON.stringify(findings, null, 2)).toEqual([]);
}

// covers: accessibility/automated-accessibility-checks#missing-label-fails-build
test('the accessibility check fails on an unlabeled chrome button and names it', async ({ page }, testInfo) => {
  await openChrome(page, 'fixture=unlabeled-control');
  await expect(page.getByTestId('unlabeled-button')).toBeVisible();
  const findings = await axe(page, testInfo);
  // The check fails...
  expect(findings.length).toBeGreaterThan(0);
  // ...because of the seeded control, which it names.
  const finding = findings.find((f) => f.id === 'button-name');
  expect(finding, JSON.stringify(findings, null, 2)).toBeDefined();
  expect(finding!.impact).toBe('critical');
  expect(finding!.html.join('\n')).toContain('data-testid="unlabeled-button"');
  // Nothing else is reported.
  expect(findings.map((f) => f.id)).toEqual(['button-name']);
  expect(finding!.targets).toHaveLength(1);
});

test('axe: the chrome has no serious violations', async ({ page }, testInfo) => {
  await openChrome(page);
  await expectNoViolations(page, testInfo);
});

test('axe: the chrome with suggestions, menu and popovers open', async ({ page }, testInfo) => {
  await openChrome(page);
  await page.evaluate(() => {
    const { server } = window.__vbMock!;
    server.blockPermission(null, 'geolocation');
    server.blockPopup(null);
    server.notice('recoveryStopped');
  });
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('vnexpress');
  await page.keyboard.press('ArrowDown');
  await expect(page.getByTestId('omnibox-suggestions')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await page.keyboard.press('Escape');
  await page.keyboard.press('Escape');
  await page.getByTestId('menu-button').click();
  await expect(page.getByTestId('browser-menu')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await page.keyboard.press('Escape');
  for (const [button, popover] of [
    ['security-indicator', 'security-popover'],
    ['permission-indicator', 'permission-popover'],
    ['popup-indicator', 'popup-popover'],
  ] as const) {
    await page.getByTestId(button).click();
    await expect(page.getByTestId(popover)).toBeVisible();
    await expectNoViolations(page, testInfo);
    await page.keyboard.press('Escape');
  }
});

test('axe: browser-owned surfaces over the content area', async ({ page }, testInfo) => {
  await openChrome(page);
  const go = (site: string) =>
    page.evaluate((key) => {
      const { server, sites } = window.__vbMock!;
      server.dispatch({ caller: 'chrome', windowId: 1 }, { v: 1, id: `c-${key}`, type: 'nav.open', payload: { windowId: 1, url: sites[key as keyof typeof sites], disposition: 'currentTab' } });
    }, site);
  await go('unknownHost');
  await expect(page.getByTestId('error-page')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await go('expired');
  await page.getByTestId('interstitial-advanced').click();
  await expect(page.getByTestId('interstitial-proceed')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await go('httpOnly');
  await expect(page.getByTestId('https-first-warning')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await page.getByTestId('tab').nth(1).click();
  await page.evaluate(() => window.__vbMock!.server.showDialog(null, 'prompt', 'Tên?', ''));
  await expect(page.getByTestId('script-dialog')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await page.getByTestId('dialog-cancel').click();
  await page.evaluate(() => window.__vbMock!.server.promptExternal(null, 'mailto'));
  await expect(page.getByTestId('external-prompt')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await page.getByTestId('external-cancel').click();
  await page.evaluate(() => window.__vbMock!.server.crash(null, 'unresponsive'));
  await expect(page.getByTestId('renderer-failure')).toBeVisible();
  await expectNoViolations(page, testInfo);
});

test('axe: the settings page (with and without a reputation service)', async ({ page }, testInfo) => {
  await openPage(page, 'settings', 'platform=linux');
  await expectNoViolations(page, testInfo);
  await openPage(page, 'settings', 'platform=windows&lang=en');
  await expectNoViolations(page, testInfo);
  await page.getByRole('checkbox', { name: msg('en', 'settings-reputation') }).uncheck();
  await expect(page.getByTestId('settings-reputation-dialog')).toBeVisible();
  await expectNoViolations(page, testInfo);
  await page.keyboard.press('Escape');
  const home = page.getByRole('textbox', { name: msg('en', 'settings-home-page'), exact: true });
  await home.fill('nope');
  await home.press('Enter');
  await expect(page.getByTestId('setting-error')).toBeVisible();
  await expectNoViolations(page, testInfo);
});

test('axe: the history page and its clear-data dialog', async ({ page }, testInfo) => {
  await openPage(page, 'history');
  await expectNoViolations(page, testInfo);
  await page.getByTestId('history-clear-data').click();
  await expect(page.getByTestId('clear-data-dialog')).toBeVisible();
  await expectNoViolations(page, testInfo);
});

test('axe: the new-tab page', async ({ page }, testInfo) => {
  await openPage(page, 'newtab');
  await expectNoViolations(page, testInfo);
});

// covers: accessibility/keyboard-operability#focus-to-content-and-back
test('F6 cycles focus between the toolbar, the tab strip and the content', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  const content = page.getByTestId('simulated-content');
  await omnibox.click();
  await page.keyboard.press('F6');
  await expect(page.getByRole('tab', { selected: true })).toBeFocused();
  await page.keyboard.press('F6');
  // Focus is handed to the web content (the core moves it into the native view).
  await expect(content).toBeFocused();
  // F6 in the content returns to the toolbar.
  await page.keyboard.press('F6');
  await expect(omnibox).toBeFocused();
  // Shift+F6 goes the other way.
  await page.keyboard.press('Shift+F6');
  await expect(content).toBeFocused();
  await page.keyboard.press('Shift+F6');
  await expect(page.getByRole('tab', { selected: true })).toBeFocused();
  await page.keyboard.press('Shift+F6');
  await expect(omnibox).toBeFocused();
  const handoffs = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'focus.content').length);
  expect(handoffs).toBe(2);
});

test('F6 reaches a browser-owned dialog over the content', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.showDialog(null, 'confirm', 'Tiếp tục?'));
  await page.getByTestId('omnibox').click();
  await page.keyboard.press('F6');
  await page.keyboard.press('F6');
  await expect(page.getByTestId('script-dialog').getByRole('button').first()).toBeFocused();
});

// covers: browser-shell/keyboard-shortcuts#focus-omnibox
test('Ctrl+L in the content focuses the omnibox with its text selected', async ({ page }) => {
  await openChrome(page);
  const content = page.getByTestId('simulated-content');
  await content.focus();
  await page.keyboard.press('Control+l');
  const omnibox = page.getByTestId('omnibox');
  await expect(omnibox).toBeFocused();
  const selected = await omnibox.evaluate((el: HTMLInputElement) => [el.selectionStart, el.selectionEnd, el.value.length]);
  expect(selected[0]).toBe(0);
  expect(selected[1]).toBe(selected[2]);
  expect(selected[2]).toBeGreaterThan(0);
});

test('keyboard focus is always visible', async ({ page, browserName }) => {
  await openChrome(page);
  await page.getByTestId('omnibox').click();
  // Walk the toolbar with Tab and Shift+Tab; every focused control shows an outline or a ring.
  const seen: string[] = [];
  for (let i = 0; i < 6; i++) {
    await page.keyboard.press(browserName === 'webkit' ? 'Alt+Tab' : 'Tab');
    const info = await page.evaluate(() => {
      const el = document.activeElement as HTMLElement | null;
      if (!el || el === document.body) return null;
      const s = getComputedStyle(el);
      const frame = el.closest('.omnibox-frame');
      const ring = frame ? getComputedStyle(frame).boxShadow : 'none';
      return {
        name: el.getAttribute('aria-label') ?? el.textContent ?? el.tagName,
        outline: s.outlineStyle !== 'none' && parseFloat(s.outlineWidth) >= 2,
        ring: ring !== 'none',
      };
    });
    if (!info) continue;
    seen.push(info.name);
    expect(info.outline || info.ring, `focus indicator on ${info.name}`).toBe(true);
  }
  expect(seen.length).toBeGreaterThan(2);
  await openPage(page, 'settings');
  for (let i = 0; i < 4; i++) {
    await page.keyboard.press(browserName === 'webkit' ? 'Alt+Tab' : 'Tab');
    const outline = await page.evaluate(() => {
      const el = document.activeElement as HTMLElement;
      const s = getComputedStyle(el);
      return s.outlineStyle !== 'none' && parseFloat(s.outlineWidth) >= 2;
    });
    expect(outline).toBe(true);
  }
});

const DOCUMENTS: [string, (page: Page) => Promise<void>][] = [
  ['chrome', (page) => openChrome(page)],
  ['settings', (page) => openPage(page, 'settings', 'platform=windows')],
  ['history', (page) => openPage(page, 'history')],
  ['newtab', (page) => openPage(page, 'newtab')],
];

for (const [name, open] of DOCUMENTS) {
  test(`forced colors and 200% text keep every control whole: ${name}`, async ({ page }, testInfo) => {
    await page.setViewportSize({ width: 1280, height: 800 });
    await page.emulateMedia({ forcedColors: 'active' });
    await open(page);
    expect(await page.evaluate(() => matchMedia('(forced-colors: active)').matches)).toBe(true);
    // 200% text: the root font size (CSSOM, allowed by the strict CSP); the UI is sized in rem/em.
    await page.evaluate(() => document.documentElement.style.setProperty('font-size', '200%'));
    expect(await page.evaluate(() => getComputedStyle(document.documentElement).fontSize)).toBe('32px');
    if (name === 'chrome') {
      // Open an overlay too: suggestions must fit as well.
      await page.getByTestId('omnibox').click();
      await page.getByTestId('omnibox').fill('vnexpress');
      await expect(page.getByTestId('omnibox-suggestions')).toBeVisible();
    }
    const clipped = await clippedControls(page);
    await testInfo.attach(`${name}-forced-colors-200.png`, { body: await screenshot(page, { fullPage: true }), contentType: 'image/png' });
    expect(clipped).toEqual([]);
    // Every control is still reachable: in the viewport or scrollable into it.
    const unreachable = await page.evaluate(() =>
      [...document.querySelectorAll<HTMLElement>('button, input, select, a[href], [role="tab"]')]
        .filter((el) => !el.closest('[hidden]') && el.getClientRects().length > 0)
        .filter((el) => {
          const r = el.getBoundingClientRect();
          return r.width < 1 || r.height < 1;
        })
        .map((el) => `${el.tagName.toLowerCase()} ${el.dataset['testid'] ?? el.getAttribute('aria-label') ?? ''}`),
    );
    expect(unreachable).toEqual([]);
  });
}
