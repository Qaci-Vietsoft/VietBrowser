// Task 4.2: the chrome layout and the content insets it reports (design D2), and page text
// rendered as text only. The content view here is the mock's stand-in for the native view.
import { expect, openChrome, test } from './support';

async function insets(page: import('@playwright/test').Page) {
  return page.evaluate(() => window.__vbMock!.server.insets(1));
}

// covers: browser-shell/browser-chrome-layout#window-resize
test('content insets follow the chrome on resize', async ({ page }) => {
  await page.setViewportSize({ width: 1200, height: 800 });
  await openChrome(page);
  const header = page.getByTestId('chrome-header');
  const content = page.getByTestId('simulated-content');

  const check = async () => {
    const h = await header.boundingBox();
    const reported = await insets(page);
    expect(reported).not.toBeNull();
    expect(reported!.top).toBeCloseTo(h!.y + h!.height, 0);
    const vp = page.viewportSize()!;
    const c = await content.boundingBox();
    // The content area fills the window below the chrome: no gap and no overlap.
    expect(c!.y).toBeCloseTo(h!.y + h!.height, 0);
    expect(c!.x).toBe(0);
    expect(c!.width).toBeCloseTo(vp.width, 0);
    expect(c!.y + c!.height).toBeCloseTo(vp.height, 0);
  };
  await check();
  await page.setViewportSize({ width: 640, height: 480 });
  await expect.poll(async () => (await content.boundingBox())?.width).toBeCloseTo(640, 0);
  await check();
  // A notice makes the chrome taller; the content area moves down with it.
  const before = (await insets(page))!.top;
  await page.evaluate(() => window.__vbMock!.server.notice('historyReset'));
  await expect(page.getByTestId('notice')).toBeVisible();
  await expect.poll(async () => (await insets(page))!.top).toBeGreaterThan(before);
  await check();
});

test('fullscreen content takes the whole window', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.enterFullscreen(null));
  await expect(page.getByTestId('chrome-header')).toBeHidden();
  await expect.poll(async () => (await insets(page))!.top).toBe(0);
  // Escape in the chrome document asks the core to leave fullscreen.
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('chrome-header')).toBeVisible();
  await expect.poll(async () => (await insets(page))!.top).toBeGreaterThan(0);
});

// covers: browser-shell/browser-chrome-layout#overlay-ui-above-content
test('suggestions and the menu are drawn above the content area', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('vnexpress');
  const list = page.getByTestId('omnibox-suggestions');
  await expect(list).toBeVisible();
  const options = list.getByRole('option');
  // The topmost element at the last option's center is the option itself, over the content.
  const last = options.last();
  const box = (await last.boundingBox())!;
  const contentTop = (await insets(page))!.top;
  expect(box.y + box.height).toBeGreaterThan(contentTop);
  const hit = await page.evaluate(([x, y]) => document.elementFromPoint(x!, y!)?.closest('[role="option"]')?.id ?? null, [
    box.x + box.width / 2,
    box.y + box.height / 2,
  ]);
  expect(hit).toBe(await last.getAttribute('id'));
  await omnibox.press('Escape');
  await omnibox.press('Escape');

  await page.getByTestId('menu-button').click();
  const menu = page.getByTestId('browser-menu');
  await expect(menu).toBeVisible();
  const item = menu.getByRole('menuitem').last();
  const ib = (await item.boundingBox())!;
  expect(ib.y + ib.height).toBeGreaterThan(contentTop);
  const menuHit = await page.evaluate(([x, y]) => document.elementFromPoint(x!, y!)?.closest('[role="menuitem"]') !== null, [
    ib.x + ib.width / 2,
    ib.y + ib.height / 2,
  ]);
  expect(menuHit).toBe(true);
  // And it is clickable: the settings item opens the settings page in a new tab.
  await item.click();
  await expect(page.getByTestId('tab')).toHaveCount(4);
});

// covers: trust-boundaries/browser-chrome-isolation#web-page-text-cannot-inject-into-chrome
test('a page title with markup is shown as text', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.commitUrl(server.activeTabId(), sites.markup);
  });
  const title = page.getByTestId('tab').first().getByTestId('tab-title');
  const expected = '<img src=x onerror="window.__vbInjected=1"><script>window.__vbInjected=2</script><b>Đậm</b>';
  await expect(title).toHaveText(expected);
  await expect(page.getByTestId('tab').first()).toHaveAttribute('title', expected);
  // No element was created from the title, and no script ran.
  expect(await page.locator('#app img, #app script, #app b').count()).toBe(0);
  await page.waitForTimeout(100);
  expect(await page.evaluate(() => (window as unknown as { __vbInjected?: number }).__vbInjected)).toBeUndefined();
  // The accessible name of the tab is the same text.
  await expect(page.getByRole('tab', { name: expected })).toHaveCount(1);
});

test('the built chrome document enforces the strict CSP', async ({ page }) => {
  await openChrome(page);
  const csp = await page.locator('meta[http-equiv="Content-Security-Policy"]').getAttribute('content');
  expect(csp).toContain("script-src 'self'");
  expect(csp).toContain("style-src 'self'");
  expect(csp).not.toContain('unsafe-inline');
  // No 'unsafe-eval' (eval from the test tool's own context is exempt, so it is not tried here).
  expect(csp).not.toContain('unsafe-eval');
  const result = await page.evaluate(async () => {
    const script = document.createElement('script');
    script.textContent = 'window.__vbInline = 1';
    document.head.append(script);
    const style = document.createElement('style');
    style.textContent = 'body { color: red }';
    document.head.append(style);
    await new Promise((r) => setTimeout(r, 50));
    const violations = window.__vbCsp ?? [];
    // Expected violations of this test only; the fixture checks that nothing else was refused.
    window.__vbCsp = [];
    script.remove();
    style.remove();
    return { ran: (window as unknown as { __vbInline?: number }).__vbInline ?? null, violations };
  });
  expect(result.ran).toBeNull();
  expect(result.violations.some((v) => v.startsWith('script-src'))).toBe(true);
  expect(result.violations.some((v) => v.startsWith('style-src'))).toBe(true);
});
