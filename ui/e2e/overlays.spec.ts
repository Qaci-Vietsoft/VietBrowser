// Task 4.5: overlays of the chrome (suggestions are in omnibox.spec.ts): the browser menu, the
// security popover with certificate details, the blocked-permission and blocked-popup indicators,
// and the fullscreen notice. Engine-side events (denials, pop-ups, fullscreen) are simulated by
// the mock server.
import type { Page } from '@playwright/test';
import { expect, msg, openChrome, test, type Lang } from './support';

async function openSecurity(page: Page) {
  await page.getByTestId('security-indicator').click();
  const popover = page.getByTestId('security-popover');
  await expect(popover).toBeVisible();
  return popover;
}

// covers: connection-security/certificate-details#view-certificate
test('the security popover shows the certificate of a valid HTTPS page', async ({ page }) => {
  await openChrome(page);
  // A page loaded after start-up (`security.state` carries the certificate).
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.commitUrl(null, sites.wiki);
  });
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Đà Nẵng – Wikipedia tiếng Việt');
  const indicator = page.getByTestId('security-indicator');
  await expect(indicator).toHaveAttribute('data-state', 'secure');
  await expect(indicator).toHaveAccessibleName(msg('vi', 'security-indicator-named.aria-label', { state: msg('vi', 'security-secure') }));
  const popover = await openSecurity(page);
  await expect(popover.getByRole('heading', { level: 2 })).toHaveText(msg('vi', 'security-secure'));
  const details = popover.getByTestId('certificate-details');
  const cert = await page.evaluate(() => window.__vbMock!.server.certificate(window.__vbMock!.server.activeTabId()));
  expect(cert).not.toBeNull();
  for (const label of ['cert-subject', 'cert-issuer', 'cert-valid-from', 'cert-valid-until', 'cert-fingerprint']) {
    await expect(details).toContainText(msg('vi', label));
  }
  await expect(details).toContainText(cert!.subject);
  await expect(details).toContainText(cert!.issuer);
  await expect(details).toContainText(cert!.sha256Fingerprint);
  const from = await page.evaluate((ms) => new Intl.DateTimeFormat('vi-VN', { dateStyle: 'full' }).format(ms), cert!.validFromMs);
  const to = await page.evaluate((ms) => new Intl.DateTimeFormat('vi-VN', { dateStyle: 'full' }).format(ms), cert!.validToMs);
  await expect(details).toContainText(from);
  await expect(details).toContainText(to);
  // Escape closes the popover and returns focus to the indicator.
  await page.keyboard.press('Escape');
  await expect(popover).toBeHidden();
  await expect(page.getByTestId('security-indicator')).toBeFocused();
});

test('the certificate details of the committed page are restored from the window snapshot', async ({ page }) => {
  await openChrome(page);
  // The events of this commit come after a sequence gap, so the chrome drops them and rebuilds
  // its state from `window.snapshot`, the only source of the new page's certificate here.
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.skipSeq(3);
    server.commitUrl(server.activeTabId(), sites.wiki);
  });
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Đà Nẵng – Wikipedia tiếng Việt');
  const snapshots = await page.evaluate(
    () => window.__vbMock!.server.log.filter((c) => c.caller === 'chrome' && c.type === 'window.snapshot').length,
  );
  expect(snapshots).toBe(2);
  const cert = await page.evaluate(() => window.__vbMock!.server.certificate(window.__vbMock!.server.activeTabId()));
  expect(cert).not.toBeNull();
  const details = (await openSecurity(page)).getByTestId('certificate-details');
  await expect(details).toContainText(cert!.subject);
  await expect(details).toContainText(cert!.sha256Fingerprint);
});

// covers: connection-security/certificate-details#details-unavailable
test('without certificate details the popover says so and shows no certificate data', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.commitUrl(null, sites.noCert);
  });
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Không có chứng chỉ');
  const popover = await openSecurity(page);
  await expect(popover.getByRole('heading', { level: 2 })).toHaveText(msg('vi', 'security-secure'));
  await expect(popover.getByTestId('certificate-unavailable')).toHaveText(msg('vi', 'cert-details-unavailable'));
  await expect(popover.getByTestId('certificate-details')).toHaveCount(0);
  for (const label of ['cert-subject', 'cert-issuer', 'cert-valid-from', 'cert-valid-until', 'cert-fingerprint']) {
    await expect(popover).not.toContainText(msg('vi', label));
  }
});

for (const lang of ['vi', 'en'] as Lang[]) {
  // covers: safe-browsing/platforms-without-a-reputation-service#no-check-is-implied
  test(`without a reputation service the security popover claims no phishing check (${lang})`, async ({ page }) => {
    await openChrome(page, `platform=linux&lang=${lang}`);
    const claims = ['lừa đảo', 'độc hại', 'nguy hiểm', 'SmartScreen', 'đã kiểm tra', 'phishing', 'malware', 'dangerous', 'checked', 'scanned'];
    const pages: [string, string][] = [
      ['news', 'security-secure'],
      ['plainHttp', 'security-not-secure'],
      ['noCert', 'security-secure'],
    ];
    for (const [site, state] of pages) {
      await page.evaluate((key) => {
        const { server, sites } = window.__vbMock!;
        server.commitUrl(null, sites[key as keyof typeof sites]);
      }, site);
      await expect(page.getByTestId('security-indicator')).toHaveAttribute('aria-label', msg(lang, 'security-indicator-named.aria-label', { state: msg(lang, state) }));
      const popover = await openSecurity(page);
      const text = (await popover.textContent()) ?? '';
      for (const claim of claims) expect(text.toLowerCase()).not.toContain(claim.toLowerCase());
      await page.keyboard.press('Escape');
    }
  });
}

// covers: site-permissions/denied-permission-indicator#indicator-after-denial
test('a denied location request shows the blocked indicator for that tab', async ({ page }) => {
  await openChrome(page);
  await expect(page.getByTestId('permission-indicator')).toHaveCount(0);
  await page.evaluate(() => window.__vbMock!.server.blockPermission(null, 'geolocation'));
  const indicator = page.getByTestId('permission-indicator');
  await expect(indicator).toBeVisible();
  await expect(indicator).toHaveAttribute('data-kinds', 'geolocation');
  await expect(indicator).toHaveAccessibleName(msg('vi', 'permission-blocked-indicator.aria-label', { origin: 'https://vnexpress.net' }));
  await expect(indicator).toHaveAccessibleDescription(msg('vi', 'permission-blocked-summary', { permissions: msg('vi', 'permission-geolocation') }));
  await indicator.click();
  const popover = page.getByTestId('permission-popover');
  await expect(popover).toContainText(msg('vi', 'permission-blocked-title'));
  await expect(popover).toContainText(msg('vi', 'permission-geolocation'));
  await expect(popover).toContainText('https://vnexpress.net');
  await page.keyboard.press('Escape');
  // The indicator belongs to the tab: another tab does not show it.
  await page.getByTestId('tab').nth(1).click();
  await expect(page.getByTestId('permission-indicator')).toHaveCount(0);
  await page.getByTestId('tab').nth(0).click();
  await expect(page.getByTestId('permission-indicator')).toBeVisible();
});

test('a permission denied to an embedded frame names both origins', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.blockPermission(null, 'camera', 'https://maps.example', 'https://vnexpress.net'));
  await page.getByTestId('permission-indicator').click();
  await expect(page.getByTestId('permission-popover')).toContainText(
    msg('vi', 'permission-blocked-embedded', { origin: 'https://maps.example', embedder: 'https://vnexpress.net' }),
  );
});

// covers: site-permissions/denied-permission-indicator#indicator-cleared-on-navigation
test('the blocked indicator is removed when the tab navigates to another site', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.blockPermission(null, 'geolocation'));
  await expect(page.getByTestId('permission-indicator')).toBeVisible();
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.commitUrl(null, sites.maps);
  });
  await expect(page.getByTestId('tab').first().getByTestId('tab-title')).toHaveText('Bản đồ');
  await expect(page.getByTestId('permission-indicator')).toHaveCount(0);
});

test('a blocked pop-up is indicated until the tab leaves the site', async ({ page }) => {
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.blockPopup(null));
  const indicator = page.getByTestId('popup-indicator');
  await expect(indicator).toHaveAccessibleName(msg('vi', 'popup-blocked'));
  await indicator.click();
  await expect(page.getByTestId('popup-popover')).toContainText(msg('vi', 'popup-blocked.description'));
  await page.keyboard.press('Escape');
  await page.evaluate(() => {
    const { server, sites } = window.__vbMock!;
    server.commitUrl(null, sites.maps);
  });
  await expect(page.getByTestId('popup-indicator')).toHaveCount(0);
});

test('the browser menu is a keyboard-operable menu', async ({ page }) => {
  await openChrome(page);
  const button = page.getByTestId('menu-button');
  await expect(button).toHaveAccessibleName(msg('vi', 'menu.aria-label'));
  await button.focus();
  await page.keyboard.press('Enter');
  const menu = page.getByTestId('browser-menu');
  await expect(menu).toBeVisible();
  await expect(button).toHaveAttribute('aria-expanded', 'true');
  await expect(menu.getByRole('menuitem').first()).toBeFocused();
  await page.keyboard.press('ArrowDown');
  await expect(menu.getByRole('menuitem').nth(1)).toBeFocused();
  await page.keyboard.press('Escape');
  await expect(menu).toBeHidden();
  await expect(button).toBeFocused();
  // History opens the history page in a new tab.
  await button.click();
  await menu.getByRole('menuitem', { name: msg('vi', 'menu-history') }).click();
  await expect(page.getByTestId('tab')).toHaveCount(4);
  const open = await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'nav.open').map((c) => c.payload));
  expect(open).toEqual([expect.objectContaining({ url: 'vietbrowser://history/', disposition: 'newForegroundTab' })]);
});

// covers: browser-shell/fullscreen-exit-affordance#page-enters-fullscreen
test('entering fullscreen shows the origin and the exit key for at least three seconds', async ({ page }) => {
  await page.clock.install();
  await openChrome(page);
  await page.evaluate(() => window.__vbMock!.server.enterFullscreen(null));
  const notice = page.getByTestId('fullscreen-notice');
  await expect(notice).toHaveText(msg('vi', 'fullscreen-notice', { origin: 'https://vnexpress.net', key: msg('vi', 'fullscreen-key-escape') }));
  await expect(notice).toHaveAttribute('role', 'status');
  await page.clock.runFor(3000);
  await expect(notice).toBeVisible();
  await page.clock.runFor(1500);
  await expect(notice).toBeHidden();
});
