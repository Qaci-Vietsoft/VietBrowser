// Task 4.4: the omnibox (display, suggestions, keyboard interaction, IME-safe submission) over
// the mock protocol. Suggestions, inline completions and navigations come from the mock server.
import type { Page } from '@playwright/test';
import { expect, msg, openChrome, test } from './support';

function submits(page: Page) {
  return page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'omnibox.submit').map((c) => c.payload));
}

// covers: omnibox/omnibox-display#display-emphasis
test('the registrable domain is emphasized when the omnibox is not focused', async ({ page }) => {
  await openChrome(page);
  await page.getByTestId('tab').nth(2).click();
  const display = page.getByTestId('omnibox-display');
  await expect(display).toBeVisible();
  await expect(display).toHaveText('https://accounts.example.com.vn/login?x=1');
  const domain = page.getByTestId('omnibox-domain');
  await expect(domain).toHaveText('example.com.vn');
  const emphasized = await domain.evaluate((el) => {
    const s = getComputedStyle(el);
    return `${s.fontWeight}|${s.color}`;
  });
  const others = await display.locator('.dim').evaluateAll((els) =>
    els.map((el) => {
      const s = getComputedStyle(el);
      return `${s.fontWeight}|${s.color}`;
    }),
  );
  expect(others.length).toBeGreaterThan(0);
  for (const o of others) expect(o).not.toBe(emphasized);
  // The input holds the same text for assistive technology.
  await expect(page.getByTestId('omnibox')).toHaveValue('https://accounts.example.com.vn/login?x=1');
  // Focused, the full text is editable and the emphasis overlay is gone.
  await page.getByTestId('omnibox').focus();
  await expect(display).toHaveCount(0);
});

// covers: omnibox/omnibox-display#pending-navigation-does-not-spoof
test('a pending navigation does not change the omnibox', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await expect(omnibox).toHaveValue('https://vnexpress.net/');
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.startPendingNavigation(null, sites.maps);
  });
  await expect(page.getByTestId('nav-stop')).toBeVisible();
  await expect(omnibox).toHaveValue('https://vnexpress.net/');
  await expect(page.getByTestId('omnibox-domain')).toHaveText('vnexpress.net');
  await expect(page.getByTestId('security-indicator')).toHaveAttribute('data-state', 'secure');
  // On commit the omnibox shows the new URL.
  await page.evaluate(() => window.__vbMock!.server.holdNavigations(false));
  await expect(omnibox).toHaveValue('https://maps.example/');
});

// covers: omnibox/keyboard-interaction#escape-restores
test('Escape restores the committed URL, a second Escape returns focus to the page', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.pressSequentially('gõ gì đó');
  await expect(omnibox).toHaveValue('gõ gì đó');
  await page.keyboard.press('Escape');
  await expect(omnibox).toHaveValue('https://vnexpress.net/');
  await expect(omnibox).toBeFocused();
  await page.keyboard.press('Escape');
  await expect(omnibox).not.toBeFocused();
  await expect(page.getByTestId('simulated-content')).toBeFocused();
  const log = await page.evaluate(() => window.__vbMock!.server.log.map((c) => c.type));
  expect(log).toContain('omnibox.revert');
  expect(log).toContain('focus.content');
  await expect(omnibox).toHaveValue('https://vnexpress.net/');
});

// covers: omnibox/keyboard-interaction#remove-suggestion
test('Shift+Delete removes the highlighted history suggestion', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('thể thao');
  const list = page.getByTestId('omnibox-suggestions');
  const item = list.locator('[role="option"][data-kind="history"]', { hasText: 'Thể thao - VnExpress' });
  await expect(item).toBeVisible();
  // Arrow keys move the highlight; the omnibox points at it.
  while ((await item.getAttribute('aria-selected')) !== 'true') await page.keyboard.press('ArrowDown');
  await expect(omnibox).toHaveAttribute('aria-activedescendant', (await item.getAttribute('id'))!);
  await page.keyboard.press('Shift+Delete');
  await expect(list.getByText('Thể thao - VnExpress')).toHaveCount(0);
  const remaining = await page.evaluate(() => window.__vbMock!.server.historyEntries().map((e) => e.url));
  expect(remaining).not.toContain('https://vnexpress.net/the-thao');
});

// covers: omnibox/history-suggestions#inline-autocomplete
test('typing a frequent site inline-completes it with the completion selected', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.pressSequentially('vnex');
  await expect(omnibox).toHaveValue(/^vnexpress\.net/);
  const selection = await omnibox.evaluate((el: HTMLInputElement) => [el.selectionStart, el.selectionEnd, el.value.length]);
  expect(selection[0]).toBe(4);
  expect(selection[1]).toBe(selection[2]);
});

// covers: omnibox/history-suggestions#backspace-cancels-autocomplete
test('Backspace removes the inline completion for good', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.pressSequentially('vnex');
  await expect(omnibox).toHaveValue(/^vnexpress\.net/);
  await page.keyboard.press('Backspace');
  await expect(omnibox).toHaveValue('vnex');
  // The suggestions for this input arrive again, without reapplying the completion.
  const queries = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'omnibox.query').length);
  await expect.poll(() => page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'omnibox.query').length)).toBeGreaterThanOrEqual(queries);
  await page.waitForTimeout(200);
  await expect(omnibox).toHaveValue('vnex');
  await expect(page.getByTestId('omnibox-suggestions')).toBeVisible();
});

// covers: localization/vietnamese-input-in-browser-ui#composition-not-submitted-early
test('the Enter that confirms an IME composition does not submit', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('');
  // An input method composing "việt" (simulated events in the order both engines send them).
  await omnibox.evaluate((el: HTMLInputElement) => {
    el.dispatchEvent(new CompositionEvent('compositionstart', { data: '' }));
    el.value = 'việt';
    el.dispatchEvent(new InputEvent('input', { inputType: 'insertCompositionText', data: 'việt', isComposing: true }));
    // Chromium: the confirming Enter arrives while composing.
    el.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', isComposing: true, keyCode: 229, bubbles: true, cancelable: true }));
    el.dispatchEvent(new CompositionEvent('compositionend', { data: 'việt' }));
    // WebKit: the confirming Enter's keydown arrives right after compositionend.
    el.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', keyCode: 229, bubbles: true, cancelable: true }));
  });
  await expect(omnibox).toHaveValue(/^việt/);
  await expect(omnibox).toBeFocused();
  expect(await submits(page)).toEqual([]);
  // A later Enter submits the committed text.
  await omnibox.fill('việt nam');
  await page.keyboard.press('Enter');
  await expect.poll(() => submits(page)).toHaveLength(1);
  const [submitted] = (await submits(page)) as { text: string; disposition: string }[];
  expect(submitted!.text).toBe('việt nam');
  expect(submitted!.disposition).toBe('currentTab');
});

test('Enter navigates, Alt+Enter opens a new tab', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('maps.example');
  await page.keyboard.press('Enter');
  await expect(omnibox).toHaveValue('https://maps.example/');
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Bản đồ');
  await omnibox.click();
  await omnibox.fill('phở hà nội');
  await page.keyboard.press('Alt+Enter');
  await expect(page.getByTestId('tab')).toHaveCount(4);
  const [, second] = (await submits(page)) as { text: string; disposition: string }[];
  expect(second).toMatchObject({ text: 'phở hà nội', disposition: 'newForegroundTab' });
});

test('the search suggestion names the default search engine', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('bánh mì');
  const search = page.locator('#omnibox-suggestions [data-kind="search"]');
  await expect(search).toContainText(msg('vi', 'omnibox-search-with', { engine: msg('vi', 'search-engine-google') }));
});

// covers: omnibox/history-suggestions#suggestions-stay-local
test('typing in the omnibox makes no network request with the typed text', async ({ page }) => {
  const requests: string[] = [];
  page.on('request', (r) => requests.push(r.url()));
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.pressSequentially('bimatriengtu');
  await expect(page.getByTestId('omnibox-suggestions')).toBeVisible();
  await page.waitForTimeout(200);
  expect(requests.filter((u) => u.includes('bimatriengtu'))).toEqual([]);
});
