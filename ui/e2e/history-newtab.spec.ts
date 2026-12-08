// Task 4.7: the history page (grouped by day, search, delete, clear browsing data) and the
// new-tab page, as separate documents (history.html, newtab.html) over the mock protocol.
import type { Page } from '@playwright/test';
import { expect, msg, openPage, test } from './support';

function dayHeadings(page: Page) {
  return page.getByTestId('history-day-heading').allTextContents();
}

// covers: browsing-history/history-page#grouped-listing
test('visits are grouped under Today and Yesterday in the UI language', async ({ page }) => {
  await openPage(page, 'history', 'lang=vi');
  await expect(page.getByRole('heading', { level: 1 })).toHaveText(msg('vi', 'history-title'));
  const headings = await dayHeadings(page);
  expect(headings.slice(0, 2)).toEqual([msg('vi', 'history-today'), msg('vi', 'history-yesterday')]);
  // Newest first, with title, host and time.
  const today = page.getByTestId('history-day').first();
  const first = today.getByTestId('history-entry').first();
  await expect(first.getByTestId('history-link')).toHaveText('Tin tức - VnExpress');
  await expect(first.getByTestId('history-host')).toHaveText('vnexpress.net');
  await expect(first.getByTestId('history-time')).toHaveText(/^\d{1,2}:\d{2}$/);
  const times = await page.evaluate(() => window.__vbMock!.server.historyEntries().map((e) => e.visitMs));
  expect([...times].sort((a, b) => b - a)).toEqual(times);
  // An entry opens in the current tab.
  await first.getByTestId('history-link').click();
  const open = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'nav.open').map((c) => c.payload));
  expect(open).toEqual([expect.objectContaining({ url: 'https://vnexpress.net/', disposition: 'currentTab' })]);
});

test('day headings follow the UI language (English)', async ({ page }) => {
  await openPage(page, 'history', 'lang=en');
  await expect(page.getByRole('heading', { level: 1 })).toHaveText(msg('en', 'history-title'));
  expect((await dayHeadings(page)).slice(0, 2)).toEqual([msg('en', 'history-today'), msg('en', 'history-yesterday')]);
});

// covers: localization/locale-aware-formatting#vietnamese-date
test('older visits are headed with a Vietnamese date', async ({ page }) => {
  await openPage(page, 'history', 'lang=vi');
  const headings = await dayHeadings(page);
  const older = await page.evaluate(() => {
    const entries = window.__vbMock!.server.historyEntries();
    const e = entries.find((x) => x.title === 'Hướng dẫn nấu phở')!;
    return new Intl.DateTimeFormat('vi-VN', { dateStyle: 'full' }).format(e.visitMs);
  });
  expect(headings).toContain(older);
  // Vietnamese long dates: weekday and "tháng" (for example "Thứ Năm, 15 tháng 1, 2026").
  expect(older).toMatch(/tháng/u);
  expect(older).toMatch(/^(Thứ|Chủ)/u);
  const time = await page.getByTestId('history-time').first().textContent();
  expect(time).toMatch(/^\d{2}:\d{2}$/);
});

test('history search matches without diacritics and shows no results literally', async ({ page }) => {
  await openPage(page, 'history');
  const search = page.getByTestId('history-search');
  await search.fill('huong dan nau pho');
  await expect(page.getByTestId('history-entry')).toHaveCount(1);
  await expect(page.getByTestId('history-link')).toHaveText('Hướng dẫn nấu phở');
  const query = 'không "có" * OR gì';
  await search.fill(query);
  await expect(page.getByTestId('history-empty')).toHaveText(msg('vi', 'history-no-results', { query }));
  await search.fill('');
  await expect(page.getByTestId('history-entry').first()).toBeVisible();
});

test('an entry can be deleted from the history page', async ({ page }) => {
  await openPage(page, 'history');
  const entry = page.getByTestId('history-entry').filter({ hasText: 'Đường sách Đà Lạt' });
  await expect(entry).toHaveCount(1);
  const del = entry.getByRole('button', { name: msg('vi', 'history-delete-entry-named.aria-label', { title: 'Đường sách Đà Lạt' }) });
  await del.click();
  await expect(page.getByTestId('history-entry').filter({ hasText: 'Đường sách Đà Lạt' })).toHaveCount(0);
  const urls = await page.evaluate(() => window.__vbMock!.server.historyEntries().map((e) => e.url));
  expect(urls).not.toContain('https://dulich.example/da-lat');
});

test('clear browsing data asks for the range and the kinds of data', async ({ page }) => {
  await openPage(page, 'history');
  await page.getByTestId('history-clear-data').click();
  const dialog = page.getByTestId('clear-data-dialog');
  await expect(dialog).toBeVisible();
  await expect(page.getByRole('dialog', { name: msg('vi', 'clear-data-title') })).toBeVisible();
  await dialog.getByLabel(msg('vi', 'clear-data-time-range')).selectOption('allTime');
  await dialog.getByLabel(msg('vi', 'clear-data-cookies')).check();
  // Nothing selected: the confirm button is disabled.
  await dialog.getByLabel(msg('vi', 'clear-data-history')).uncheck();
  await dialog.getByLabel(msg('vi', 'clear-data-cookies')).uncheck();
  await expect(dialog.getByTestId('clear-data-dialog-confirm')).toBeDisabled();
  await dialog.getByLabel(msg('vi', 'clear-data-history')).check();
  await dialog.getByLabel(msg('vi', 'clear-data-cookies')).check();
  await dialog.getByTestId('clear-data-dialog-confirm').click();
  await expect(dialog).toBeHidden();
  await expect(page.getByTestId('history-status')).toHaveText(msg('vi', 'clear-data-done'));
  await expect(page.getByTestId('history-empty')).toHaveText(msg('vi', 'history-empty'));
  const cleared = await page.evaluate(() => window.__vbMock!.server.clearedData);
  expect(cleared).toEqual([{ kinds: { history: true, cookies: true, cache: false }, range: 'allTime' }]);
});

test('cancelling clear browsing data clears nothing', async ({ page }) => {
  await openPage(page, 'history');
  await page.getByTestId('history-clear-data').click();
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('clear-data-dialog')).toBeHidden();
  await page.getByTestId('history-clear-data').click();
  await page.getByTestId('clear-data-dialog-cancel').click();
  expect(await page.evaluate(() => window.__vbMock!.server.clearedData)).toEqual([]);
  await expect(page.getByTestId('history-entry').first()).toBeVisible();
});

test('an empty history says so', async ({ page }) => {
  await openPage(page, 'history', 'fixture=empty-history');
  await expect(page.getByTestId('history-empty')).toHaveText(msg('vi', 'history-empty'));
});

test('the history page may not read settings or request a snapshot', async ({ page }) => {
  await openPage(page, 'history');
  const refused = await page.evaluate(() => {
    const { server } = window.__vbMock!;
    const get = server.dispatch({ caller: 'history', windowId: 1 }, { v: 1, id: 'c-x1', type: 'settings.get', payload: { keys: [] } });
    const snap = server.dispatch({ caller: 'history', windowId: 1 }, { v: 1, id: 'c-x2', type: 'window.snapshot', payload: { windowId: 1 } });
    return [get.ok, snap.ok];
  });
  expect(refused).toEqual([false, false]);
  const own = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.caller === 'history' && !c.ok && !c.type.startsWith('settings') && c.type !== 'window.snapshot'));
  expect(own).toEqual([]);
});

test('the new-tab page searches like the omnibox and lists top sites', async ({ page }) => {
  await openPage(page, 'newtab');
  await expect(page).toHaveTitle(msg('vi', 'new-tab-title'));
  const sites = page.getByTestId('top-site');
  await expect(sites.first()).toContainText('Tin tức - VnExpress');
  const search = page.getByRole('searchbox', { name: msg('vi', 'new-tab-search.aria-label') });
  await search.fill('phở bò');
  // The Enter that confirms an IME composition does not submit.
  await search.evaluate((el: HTMLInputElement) => {
    el.dispatchEvent(new CompositionEvent('compositionstart', { data: '' }));
    el.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', isComposing: true, keyCode: 229, bubbles: true, cancelable: true }));
    el.dispatchEvent(new CompositionEvent('compositionend', { data: 'bò' }));
  });
  const submits = () => page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'omnibox.submit').map((c) => c.payload));
  expect(await submits()).toEqual([]);
  await page.waitForTimeout(20);
  await search.press('Enter');
  await expect.poll(submits).toEqual([expect.objectContaining({ text: 'phở bò', disposition: 'currentTab' })]);
});

test('a top site can be removed from the new-tab page', async ({ page }) => {
  await openPage(page, 'newtab');
  const site = page.getByTestId('top-site').filter({ hasText: 'Tin tức - VnExpress' });
  await site.getByRole('button', { name: msg('vi', 'new-tab-remove-top-site.aria-label', { title: 'Tin tức - VnExpress' }) }).click();
  await expect(page.getByTestId('top-site').filter({ hasText: 'Tin tức - VnExpress' })).toHaveCount(0);
  await page.getByTestId('top-site-link').first().click();
  const open = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'nav.open').length);
  expect(open).toBe(1);
});

test('the new-tab page follows the UI language', async ({ page }) => {
  await openPage(page, 'newtab', 'lang=en');
  await expect(page.getByRole('searchbox', { name: msg('en', 'new-tab-search.aria-label') })).toBeVisible();
  await expect(page.getByRole('heading', { name: msg('en', 'new-tab-top-sites') })).toBeVisible();
});
