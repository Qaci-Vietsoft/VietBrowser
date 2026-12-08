// Task 4.1: the protocol client over the mock protocol server, in both engines (smoke test; the
// sequencing rules themselves are unit-tested in src/lib/protocol/client.test.ts).
import { expect, openChrome, openPage, test } from './support';

test('chrome starts from a window snapshot', async ({ page }) => {
  await openChrome(page);
  await expect(page.getByTestId('tab')).toHaveCount(3);
  const log = await page.evaluate(() => window.__vbMock!.server.log.map((c) => `${c.caller}:${c.type}`));
  expect(log[0]).toBe('chrome:window.snapshot');
});

test('a sequence gap is recovered with a new snapshot', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.skipSeq(3);
    server.commitUrl(server.activeTabId(), sites.maps);
  });
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Bản đồ');
  const snapshots = await page.evaluate(
    () => window.__vbMock!.server.log.filter((c) => c.caller === 'chrome' && c.type === 'window.snapshot').length,
  );
  expect(snapshots).toBe(2);
});

test('suggestions for a superseded query are dropped', async ({ page }) => {
  await openChrome(page);
  // The answer to the first query arrives after the answer to the second one.
  await page.evaluate(() => {
    window.__vbMock!.server.suggestionDelayMs = (text) => (text === 'đà' ? 400 : 0);
  });
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('đà');
  await omnibox.fill('example');
  const list = page.getByTestId('omnibox-suggestions');
  await expect(list.getByRole('option').first()).toContainText('example');
  await page.waitForTimeout(600);
  await expect(list).not.toContainText('Đà Nẵng');
  await expect(list.getByRole('option').last()).toContainText('example');
});

test('an internal page re-reads its state after a sequence gap', async ({ page }) => {
  await openPage(page, 'history');
  const entries = page.getByTestId('history-entry');
  const before = await entries.count();
  await page.evaluate(() => {
    const { server } = window.__vbMock!;
    // The first event a page receives sets its baseline; the next one skips two numbers.
    server.emitRaw(1, { type: 'notice.show', payload: { notice: 'historyReset' } });
    server.seedHistory([{ url: 'https://moi.example/', title: 'Trang mới', visitMs: Date.now() }]);
    server.skipSeq(2);
    server.emitRaw(1, { type: 'notice.show', payload: { notice: 'historyReset' } });
  });
  await expect(entries).toHaveCount(before + 1);
  const snapshots = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'window.snapshot').length);
  expect(snapshots).toBe(0);
});
