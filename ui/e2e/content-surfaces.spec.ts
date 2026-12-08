// Task 4.6: browser-owned surfaces over the content area (script dialogs, the certificate
// interstitial, the HTTPS-first warning, the external-protocol prompt, error and renderer-failure
// pages). Each names the origin or host and offers the specified actions. The navigation outcomes
// behind them (DNS failure, certificate errors, crashes) are simulated by the mock server.
import type { Page } from '@playwright/test';
import { expect, msg, openChrome, test } from './support';

async function navigate(page: Page, site: string) {
  await page.evaluate((key) => {
    const { server, sites } = window.__vbMock!;
    const url = key in sites ? sites[key as keyof typeof sites] : key;
    void server.dispatch({ caller: 'chrome', windowId: 1 }, { v: 1, id: `c-nav-${Date.now()}`, type: 'nav.open', payload: { windowId: 1, url, disposition: 'currentTab' } });
  }, site);
}

// covers: navigation/browser-owned-script-dialogs#dialog-shows-origin
test('a confirm dialog names the page origin and answers the page', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.showDialog(null, 'confirm', 'Bạn có chắc không?'));
  const dialog = page.getByTestId('script-dialog');
  await expect(dialog).toBeVisible();
  await expect(dialog).toHaveAttribute('data-kind', 'confirm');
  await expect(dialog.getByTestId('dialog-origin')).toHaveText(msg('vi', 'dialog-origin-says', { origin: 'https://vnexpress.net' }));
  await expect(dialog).toContainText('Bạn có chắc không?');
  await expect(page.getByRole('dialog', { name: msg('vi', 'dialog-origin-says', { origin: 'https://vnexpress.net' }) })).toBeVisible();
  await expect(dialog.getByTestId('dialog-accept')).toBeFocused();
  await dialog.getByTestId('dialog-cancel').click();
  await expect(dialog).toHaveCount(0);
  expect(await page.evaluate(() => window.__vbMock!.server.dialogResponses)).toEqual([{ dialogId: 1, accept: false }]);
});

test('a prompt dialog returns the typed text', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.showDialog(null, 'prompt', 'Tên của bạn?', 'Lan'));
  const dialog = page.getByTestId('script-dialog');
  const field = dialog.getByRole('textbox', { name: msg('vi', 'dialog-prompt-input.aria-label') });
  await expect(field).toHaveValue('Lan');
  await field.fill('Nguyễn Văn A');
  await page.keyboard.press('Enter');
  await expect(dialog).toHaveCount(0);
  expect(await page.evaluate(() => window.__vbMock!.server.dialogResponses)).toEqual([{ dialogId: 1, accept: true, text: 'Nguyễn Văn A' }]);
});

// covers: navigation/browser-owned-script-dialogs#alert-in-background-tab
test('an alert in a background tab waits for that tab and blocks nothing else', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => {
    const { server } = window.__vbMock!;
    server.showDialog(server.tabIds()[1]!, 'alert', 'Thông báo từ thẻ nền');
  });
  await page.waitForTimeout(100);
  await expect(page.getByTestId('script-dialog')).toHaveCount(0);
  // The active tab and the chrome stay usable.
  const omnibox = page.getByTestId('omnibox');
  await omnibox.click();
  await omnibox.fill('maps.example');
  await page.keyboard.press('Enter');
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Bản đồ');
  // The alert appears when its tab is activated.
  await page.getByTestId('tab').nth(1).click();
  const dialog = page.getByTestId('script-dialog');
  await expect(dialog).toContainText('Thông báo từ thẻ nền');
  await expect(dialog.getByTestId('dialog-origin')).toHaveText(msg('vi', 'dialog-origin-says', { origin: 'https://vi.wikipedia.org' }));
  await expect(dialog.getByTestId('dialog-cancel')).toHaveCount(0);
  await dialog.getByTestId('dialog-accept').click();
  await expect(dialog).toHaveCount(0);
});

// covers: tab-management/close-tab#page-blocks-unload
test('closing a tab whose page blocks unload asks first', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.setBeforeUnload(null, true));
  const close = () => page.getByTestId('tab').first().locator('[data-action="close"]').click();
  await close();
  const dialog = page.getByTestId('script-dialog');
  await expect(dialog).toHaveAttribute('data-kind', 'beforeUnload');
  await expect(dialog).toContainText(msg('vi', 'dialog-leave-page-title'));
  await expect(dialog.getByTestId('dialog-origin')).toHaveText(msg('vi', 'dialog-origin-says', { origin: 'https://vnexpress.net' }));
  // Stay: the tab remains.
  await dialog.getByRole('button', { name: msg('vi', 'dialog-stay') }).click();
  await expect(page.getByTestId('tab')).toHaveCount(3);
  // Leave: the tab closes.
  await close();
  await page.getByTestId('script-dialog').getByRole('button', { name: msg('vi', 'dialog-leave') }).click();
  await expect(page.getByTestId('tab')).toHaveCount(2);
});

test('the certificate interstitial names the host and hides proceeding behind Advanced', async ({ page }) => {
  await openChrome(page);
  await navigate(page, 'expired');
  const page_ = page.getByTestId('cert-interstitial');
  await expect(page_).toBeVisible();
  await expect(page_).toHaveAttribute('data-error', 'expired');
  // The omnibox shows the URL the warning is about, never the previous page as secure.
  await expect(page.getByTestId('omnibox')).toHaveValue('https://expired.example/');
  await expect(page.getByTestId('security-indicator')).toHaveAttribute('data-state', 'brokenHttps');
  await expect(page_.getByTestId('cert-error-reason')).toHaveText(msg('vi', 'cert-error-expired', { host: 'expired.example' }));
  await expect(page_.getByTestId('interstitial-back')).toHaveText(msg('vi', 'cert-error-back'));
  await expect(page_.getByTestId('interstitial-proceed')).toBeHidden();
  const advanced = page_.getByTestId('interstitial-advanced');
  await expect(advanced).toHaveAttribute('aria-expanded', 'false');
  await advanced.click();
  await expect(advanced).toHaveAttribute('aria-expanded', 'true');
  await expect(page_.getByTestId('interstitial-proceed')).toHaveText(msg('vi', 'cert-error-proceed', { host: 'expired.example' }));
  await page_.getByTestId('interstitial-proceed').click();
  await expect(page.getByTestId('cert-interstitial')).toHaveCount(0);
  await expect(page.getByTestId('security-indicator')).toHaveAttribute('data-state', 'brokenHttps');
  await expect(page.getByTestId('security-indicator')).toContainText(msg('vi', 'security-broken-https'));
});

// covers: connection-security/certificate-error-interstitial#hsts-host
test('the interstitial for an HSTS host offers no way to proceed', async ({ page }) => {
  await openChrome(page);
  await navigate(page, 'hsts');
  const page_ = page.getByTestId('cert-interstitial');
  await expect(page_).toBeVisible();
  await page_.getByTestId('interstitial-advanced').click();
  await expect(page_.getByTestId('interstitial-hsts')).toHaveText(msg('vi', 'cert-error-hsts', { host: 'hsts.example' }));
  await expect(page_.getByTestId('interstitial-proceed')).toHaveCount(0);
  await expect(page_.getByRole('button', { name: msg('vi', 'cert-error-proceed', { host: 'hsts.example' }) })).toHaveCount(0);
  await page_.getByTestId('interstitial-back').click();
  await expect(page.getByTestId('cert-interstitial')).toHaveCount(0);
  await expect(page.getByTestId('omnibox')).toHaveValue('https://vnexpress.net/');
  await expect(page.getByTestId('security-indicator')).toHaveAttribute('data-state', 'secure');
});

test('the HTTPS-first warning names the host and offers to continue', async ({ page }) => {
  await openChrome(page);
  await navigate(page, 'httpOnly');
  const warning = page.getByTestId('https-first-warning');
  await expect(warning).toContainText(msg('vi', 'https-first-body', { host: 'http-only.example' }));
  await warning.getByTestId('interstitial-proceed').click();
  await expect(page.getByTestId('https-first-warning')).toHaveCount(0);
  await expect(page.getByTestId('security-indicator')).toHaveAttribute('data-state', 'notSecure');
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Chỉ HTTP');
});

// covers: navigation/external-protocol-handling#mailto-link-clicked
test('a mailto link asks before opening the default mail application', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.promptExternal(null, 'mailto'));
  const prompt = page.getByTestId('external-prompt');
  const app = msg('vi', 'external-protocol-default-mail');
  await expect(prompt.getByRole('heading')).toHaveText(msg('vi', 'external-protocol-title', { app }));
  await expect(prompt).toContainText(msg('vi', 'external-protocol-body', { origin: 'https://vnexpress.net', app }));
  // Cancel is the default; nothing is launched without confirmation.
  await expect(prompt.getByTestId('external-cancel')).toBeFocused();
  await prompt.getByTestId('external-cancel').click();
  expect(await page.evaluate(() => window.__vbMock!.server.launched)).toEqual([]);
  await page.evaluate(() => window.__vbMock!.server.promptExternal(null, 'mailto'));
  await page.getByTestId('external-prompt').getByTestId('external-open').click();
  await expect(page.getByTestId('external-prompt')).toHaveCount(0);
  expect(await page.evaluate(() => window.__vbMock!.server.launched)).toEqual(['mailto']);
});

// covers: navigation/navigation-error-pages#unknown-host
// covers: localization/supported-ui-languages#error-page-language
test('an unknown host shows a Vietnamese error page with retry', async ({ page }) => {
  await openChrome(page, 'lang=vi');
  await navigate(page, 'unknownHost');
  const error = page.getByTestId('error-page');
  await expect(error).toHaveAttribute('data-error', 'nameNotResolved');
  await expect(error.getByRole('heading', { level: 1 })).toHaveText(msg('vi', 'error-name-not-resolved'));
  await expect(error).toContainText(msg('vi', 'error-name-not-resolved.description', { host: 'khong-ton-tai.example' }));
  await expect(error.getByTestId('error-retry')).toHaveText(msg('vi', 'error-retry'));
  await expect(page.locator('html')).toHaveAttribute('lang', 'vi');
  await error.getByTestId('error-retry').click();
  const reloads = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'nav.reload').length);
  expect(reloads).toBe(1);
});

test('the error page follows the UI language (English)', async ({ page }) => {
  await openChrome(page, 'lang=en');
  await navigate(page, 'unknownHost');
  const error = page.getByTestId('error-page');
  await expect(error.getByRole('heading', { level: 1 })).toHaveText(msg('en', 'error-name-not-resolved'));
  await expect(error.getByTestId('error-retry')).toHaveText(msg('en', 'error-retry'));
});

// covers: navigation/navigation-error-pages#offline
test('offline shows the offline page and retry works once back online', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.setOffline(true));
  await navigate(page, 'maps');
  const error = page.getByTestId('error-page');
  await expect(error).toHaveAttribute('data-error', 'offline');
  await expect(error.getByRole('heading', { level: 1 })).toHaveText(msg('vi', 'error-offline'));
  await error.getByTestId('error-retry').click();
  await expect(page.getByTestId('error-page')).toHaveAttribute('data-error', 'offline');
  await page.evaluate(() => window.__vbMock!.server.setOffline(false));
  await page.getByTestId('error-retry').click();
  await expect(page.getByTestId('error-page')).toHaveCount(0);
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Bản đồ');
});

// covers: navigation/navigation-error-pages#error-page-cannot-be-spoofed-as-success
test('an error page shows the attempted URL and never a secure state', async ({ page }) => {
  await openChrome(page);
  await expect(page.getByTestId('security-indicator')).toHaveAttribute('data-state', 'secure');
  await navigate(page, 'unknownHost');
  await expect(page.getByTestId('error-page')).toBeVisible();
  await expect(page.getByTestId('omnibox')).toHaveValue('https://khong-ton-tai.example/');
  const indicator = page.getByTestId('security-indicator');
  await expect(indicator).not.toHaveAttribute('data-state', 'secure');
  await expect(indicator).not.toHaveAccessibleName(msg('vi', 'security-indicator-named.aria-label', { state: msg('vi', 'security-secure') }));
});

test('a crashed tab shows the failure page with reload', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.crash(null, 'crashed'));
  const failure = page.getByTestId('renderer-failure');
  await expect(failure).toHaveAttribute('data-kind', 'crashed');
  await expect(failure.getByRole('heading', { level: 1 })).toHaveText(msg('vi', 'error-renderer-crashed'));
  await expect(page.getByTestId('security-indicator')).not.toHaveAttribute('data-state', 'secure');
  await failure.getByTestId('renderer-reload').click();
  await expect(page.getByTestId('renderer-failure')).toHaveCount(0);
});

test('an unresponsive tab offers to wait or reload', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.crash(null, 'unresponsive'));
  const failure = page.getByTestId('renderer-failure');
  await expect(failure.getByRole('heading', { level: 1 })).toHaveText(msg('vi', 'error-renderer-unresponsive'));
  await failure.getByRole('button', { name: msg('vi', 'error-wait') }).click();
  await expect(page.getByTestId('renderer-failure')).toHaveCount(0);
});
