// Task 4.3: the tab strip (drag and keyboard reorder, ARIA tabs, keyboard operation) and the new
// tab command, over the mock protocol (the tab order and activation come from the mock server,
// which stands in for the core's tab reducer).
import type { Page } from '@playwright/test';
import { expect, msg, openChrome, test } from './support';

function titles(page: Page) {
  return page.getByTestId('tab-title').allTextContents();
}

async function activeTitle(page: Page) {
  return page.locator('[role="tab"][aria-selected="true"]').getByTestId('tab-title').textContent();
}

// covers: tab-management/reorder-tabs#drag-reorder
test('dragging a tab before the first one reorders the strip', async ({ page }) => {
  await openChrome(page);
  const [a, b, c] = (await titles(page)) as [string, string, string];
  expect(await activeTitle(page)).toBe(a);
  const tabs = page.getByTestId('tab');
  const from = (await tabs.nth(2).boundingBox())!;
  const to = (await tabs.nth(0).boundingBox())!;
  await page.mouse.move(from.x + from.width / 2, from.y + from.height / 2);
  await page.mouse.down();
  for (let i = 1; i <= 10; i++) {
    const x = from.x + from.width / 2 + ((to.x + 4 - (from.x + from.width / 2)) * i) / 10;
    await page.mouse.move(x, from.y + from.height / 2);
  }
  await page.mouse.up();
  await expect.poll(() => titles(page)).toEqual([c, a, b]);
  expect(await activeTitle(page)).toBe(a);
  const moves = await page.evaluate(() => window.__vbMock!.server.log.filter((x) => x.type === 'tab.move').map((x) => x.payload));
  expect(moves).toHaveLength(1);
  // A drag never activates the dragged tab.
  const activations = await page.evaluate(() => window.__vbMock!.server.log.filter((x) => x.type === 'tab.activate').length);
  expect(activations).toBe(0);
});

// covers: accessibility/keyboard-operability#tab-strip-by-keyboard
test('the tab strip is operable with the keyboard', async ({ page }) => {
  await openChrome(page);
  const [a, b, c] = (await titles(page)) as [string, string, string];
  await page.getByTestId('omnibox').click();
  // F6 moves from the toolbar to the tab strip, onto the selected tab.
  await page.keyboard.press('F6');
  await expect(page.getByRole('tab', { name: a })).toBeFocused();
  await expect(page.getByRole('tablist')).toBeVisible();
  // Arrow keys move focus between tabs without activating them.
  await page.keyboard.press('ArrowRight');
  await expect(page.getByRole('tab', { name: b })).toBeFocused();
  await expect(page.getByRole('tab', { name: a })).toHaveAttribute('aria-selected', 'true');
  await page.keyboard.press('End');
  await expect(page.getByRole('tab', { name: c })).toBeFocused();
  await page.keyboard.press('Home');
  await expect(page.getByRole('tab', { name: a })).toBeFocused();
  await page.keyboard.press('ArrowLeft');
  await expect(page.getByRole('tab', { name: c })).toBeFocused();
  // Enter activates the focused tab.
  await page.keyboard.press('ArrowLeft');
  await page.keyboard.press('Enter');
  await expect(page.getByRole('tab', { name: b })).toHaveAttribute('aria-selected', 'true');
  // Only one tab is in the Tab order (roving tabindex).
  await expect(page.locator('[role="tab"][tabindex="0"]')).toHaveCount(1);
  // The close action is reachable: Delete closes the focused tab and focus stays in the strip.
  await page.keyboard.press('Delete');
  await expect(page.getByTestId('tab')).toHaveCount(2);
  expect(await titles(page)).toEqual([a, c]);
  await expect(page.locator('[role="tab"]:focus')).toHaveCount(1);
});

test('tabs can be moved with the keyboard and the move is announced', async ({ page }) => {
  await openChrome(page);
  const [a, b, c] = (await titles(page)) as [string, string, string];
  await page.getByTestId('omnibox').click();
  await page.keyboard.press('F6');
  await page.keyboard.press('Control+Shift+ArrowRight');
  await expect.poll(() => titles(page)).toEqual([b, a, c]);
  await expect(page.getByRole('tab', { name: a })).toBeFocused();
  await expect(page.getByTestId('announcer')).toHaveText(msg('vi', 'tab-moved', { position: 2, total: 3 }));
  await page.keyboard.press('Control+Shift+ArrowRight');
  await expect.poll(() => titles(page)).toEqual([b, c, a]);
  await page.keyboard.press('Control+Shift+ArrowLeft');
  await expect.poll(() => titles(page)).toEqual([b, a, c]);
});

test('tabs expose their name, selected state and loading state', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.startPendingNavigation(server.tabIds()[1]!, sites.maps);
  });
  const loading = page.getByTestId('tab').nth(1);
  await expect(loading).toHaveAttribute('aria-busy', 'true');
  await expect(loading).toHaveAttribute('aria-selected', 'false');
  // The loading state is the tab's accessible description, in the UI language.
  const describedBy = await loading.getAttribute('aria-describedby');
  expect(describedBy).toBeTruthy();
  await expect(page.locator(`[id="${describedBy}"]`)).toHaveText(msg('vi', 'tab-loading'));
  await expect(page.getByRole('tab', { selected: true })).toHaveCount(1);
});

// covers: tab-management/create-tab#new-tab-command
test('the new tab command opens a tab after the active one and focuses the omnibox', async ({ page }) => {
  await openChrome(page, 'fixture=default');
  // Two tabs: A (active) and B.
  await page.evaluate(() => {
    const { server } = window.__vbMock!;
    server.dispatch({ caller: 'chrome', windowId: 1 }, { v: 1, id: 'c-t1', type: 'tab.close', payload: { windowId: 1, tabId: server.tabIds()[2]! } });
  });
  await expect(page.getByTestId('tab')).toHaveCount(2);
  const [a, b] = (await titles(page)) as [string, string];
  await page.keyboard.press('Control+t');
  await expect(page.getByTestId('tab')).toHaveCount(3);
  const after = await titles(page);
  expect(after[0]).toBe(a);
  expect(after[2]).toBe(b);
  await expect(page.getByTestId('tab').nth(1)).toHaveAttribute('aria-selected', 'true');
  await expect(page.getByTestId('omnibox')).toBeFocused();
  // The new-tab button does the same.
  await page.getByRole('button', { name: msg('vi', 'tab-new') }).click();
  await expect(page.getByTestId('tab')).toHaveCount(4);
  await expect(page.getByTestId('omnibox')).toBeFocused();
});

// covers: tab-management/create-tab#new-tab-creation-fails
test('a failed tab creation leaves no tab and shows a notice', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.failNextTabCreate());
  await page.getByRole('button', { name: msg('vi', 'tab-new') }).click();
  const notice = page.getByTestId('notice');
  await expect(notice).toHaveAttribute('data-notice', 'tabCreationFailed');
  await expect(notice).toContainText(msg('vi', 'notice-tab-creation-failed'));
  await expect(page.getByTestId('tab')).toHaveCount(3);
  await notice.getByRole('button', { name: msg('vi', 'notice-dismiss') }).click();
  await expect(page.getByTestId('notice')).toHaveCount(0);
});

// covers: tab-management/activate-tab#switch-tab-preserves-omnibox-edits
test('switching tabs keeps unsubmitted omnibox text', async ({ page }) => {
  await openChrome(page);
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.pressSequentially('đang gõ dở');
  await page.getByTestId('tab').nth(1).click();
  await expect(page.getByTestId('tab').nth(1)).toHaveAttribute('aria-selected', 'true');
  await expect(omnibox).not.toHaveValue('đang gõ dở');
  await page.getByTestId('tab').nth(0).click();
  await expect(page.getByTestId('tab').nth(0)).toHaveAttribute('aria-selected', 'true');
  await expect(omnibox).toHaveValue('đang gõ dở');
});

test('tab shortcuts switch, close and reopen tabs', async ({ page }) => {
  await openChrome(page);
  const [a, b, c] = (await titles(page)) as [string, string, string];
  await page.keyboard.press('Control+Tab');
  expect(await activeTitle(page)).toBe(b);
  await page.keyboard.press('Control+9');
  await expect.poll(() => activeTitle(page)).toBe(c);
  await page.keyboard.press('Control+1');
  await expect.poll(() => activeTitle(page)).toBe(a);
  await page.keyboard.press('Control+Shift+Tab');
  await expect.poll(() => activeTitle(page)).toBe(c);
  await page.keyboard.press('Control+w');
  await expect(page.getByTestId('tab')).toHaveCount(2);
  await page.keyboard.press('Control+Shift+t');
  await expect(page.getByTestId('tab')).toHaveCount(3);
  await expect.poll(() => titles(page)).toEqual([a, b, c]);
});
