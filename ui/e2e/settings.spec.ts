// Task 4.8: the settings page (settings.html) over the mock protocol, whose schema and validators
// mirror crates/vb-core/src/settings.rs (checked by src/lib/mock/drift.test.ts).
import type { Page } from '@playwright/test';
import { expect, msg, openPage, test } from './support';

function setting(page: Page, key: string) {
  return page.locator(`[data-testid="setting"][data-key="${key}"]`);
}

function setCommands(page: Page) {
  return page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'settings.set').map((c) => ({ ...(c.payload as object), ok: c.ok })));
}

// covers: browser-settings/settings-page#find-setting-by-vietnamese-name
test('searching "tìm kiếm" shows the search engine setting', async ({ page }) => {
  await openPage(page, 'settings', 'lang=vi');
  await expect(page.getByRole('heading', { level: 1 })).toHaveText(msg('vi', 'settings-title'));
  await page.getByRole('searchbox', { name: msg('vi', 'settings-search.aria-label') }).fill('tìm kiếm');
  await expect(setting(page, 'search.defaultEngine')).toBeVisible();
  await expect(page.getByLabel(msg('vi', 'settings-search-engine'))).toBeVisible();
  // Settings that do not match are hidden.
  await expect(setting(page, 'general.homePage')).toHaveCount(0);
});

test('settings search matches names in both languages and without diacritics', async ({ page }) => {
  await openPage(page, 'settings', 'lang=vi');
  const search = page.getByTestId('settings-search');
  await search.fill('home page');
  await expect(setting(page, 'general.homePage')).toBeVisible();
  await expect(setting(page, 'search.defaultEngine')).toHaveCount(0);
  await search.fill('ngon ngu hien thi');
  await expect(setting(page, 'general.language')).toBeVisible();
  await search.fill('không có gì như thế này');
  await expect(page.getByTestId('settings-no-results')).toHaveText(msg('vi', 'settings-no-results', { query: 'không có gì như thế này' }));
});

// covers: browser-settings/foundation-settings#built-in-search-engines
test('the search engine setting offers Google, Bing, Cốc Cốc and a custom option', async ({ page }) => {
  await openPage(page, 'settings');
  const select = page.getByLabel(msg('vi', 'settings-search-engine'));
  const options = await select.locator('option').allTextContents();
  expect(options).toEqual(['Google', 'Bing', 'Cốc Cốc', msg('vi', 'settings-search-engine-custom')]);
  expect(await select.inputValue()).toBe('google');
});

// covers: browser-settings/settings-page#reset-section
test('resetting the search section restores its defaults', async ({ page }) => {
  await openPage(page, 'settings');
  const template = page.getByLabel(msg('vi', 'settings-search-template'));
  await template.fill('https://tim.example/?q=%s');
  await template.press('Enter');
  const engine = page.getByLabel(msg('vi', 'settings-search-engine'));
  await engine.selectOption('bing');
  await expect.poll(() => page.evaluate(() => window.__vbMock!.server.getSetting('search.defaultEngine'))).toBe('bing');
  // An unrelated section is not reset.
  await page.getByLabel(msg('vi', 'settings-new-tab-page')).selectOption('blank');
  const reset = page.getByRole('button', {
    name: msg('vi', 'settings-reset-section-named.aria-label', { section: msg('vi', 'settings-section-search') }),
  });
  await reset.click();
  const dialog = page.getByTestId('settings-reset-dialog');
  await expect(dialog).toBeVisible();
  await expect(dialog).toContainText(msg('vi', 'settings-reset-confirm'));
  await dialog.getByTestId('settings-reset-dialog-confirm').click();
  await expect(engine).toHaveValue('google');
  await expect(template).toHaveValue('');
  const values = await page.evaluate(() => {
    const { server } = window.__vbMock!;
    return [server.getSetting('search.defaultEngine'), server.getSetting('search.customTemplate'), server.getSetting('newTab.content')];
  });
  expect(values).toEqual(['google', '', 'blank']);
});

test('cancelling a reset changes nothing', async ({ page }) => {
  await openPage(page, 'settings');
  await page.getByLabel(msg('vi', 'settings-search-engine')).selectOption('coccoc');
  await page.locator('[data-section="search"]').getByTestId('settings-reset-section').click();
  await page.getByTestId('settings-reset-dialog-cancel').click();
  expect(await page.evaluate(() => window.__vbMock!.server.getSetting('search.defaultEngine'))).toBe('coccoc');
  expect(await page.evaluate(() => window.__vbMock!.server.log.filter((c) => c.type === 'settings.reset').length)).toBe(0);
});

test('an invalid home page is rejected with a message', async ({ page }) => {
  await openPage(page, 'settings');
  const home = page.getByRole('textbox', { name: msg('vi', 'settings-home-page'), exact: true });
  await home.fill('javascript:alert(1)');
  await home.press('Enter');
  const error = setting(page, 'general.homePage').getByTestId('setting-error');
  await expect(error).toHaveText(msg('vi', 'settings-error-home-page'));
  await expect(home).toHaveAttribute('aria-invalid', 'true');
  await expect(home).toHaveAccessibleDescription(msg('vi', 'settings-error-home-page'));
  await home.fill('https://trangchu.example/');
  await home.press('Enter');
  await expect(error).toHaveCount(0);
  expect(await page.evaluate(() => window.__vbMock!.server.getSetting('general.homePage'))).toBe('https://trangchu.example/');
});

test('changing the display language applies to the page immediately', async ({ page }) => {
  await openPage(page, 'settings', 'lang=vi');
  await page.getByLabel(msg('vi', 'settings-ui-language')).selectOption('en');
  await expect(page.getByRole('heading', { level: 1 })).toHaveText(msg('en', 'settings-title'));
  await expect(page.locator('html')).toHaveAttribute('lang', 'en');
  await expect(page.getByLabel(msg('en', 'settings-ui-language'))).toHaveValue('en');
});

// covers: safe-browsing/platforms-without-a-reputation-service#protection-unavailable-notice
test('without a reputation service the security section says protection is unavailable', async ({ page }) => {
  await openPage(page, 'settings', 'platform=linux');
  const section = page.locator('[data-testid="settings-section"][data-section="privacy"]');
  await expect(section.getByRole('heading', { level: 2 })).toHaveText(msg('vi', 'settings-section-privacy'));
  const notice = section.getByTestId('settings-protection-unavailable');
  await expect(notice).toContainText(msg('vi', 'settings-protection-unavailable'));
  await expect(notice).toContainText(msg('vi', 'settings-protection-unavailable.description'));
  // No reputation control, enabled or otherwise.
  await expect(section.getByRole('checkbox')).toHaveCount(0);
  await expect(section.getByText(msg('vi', 'settings-reputation'))).toHaveCount(0);
});

// covers: browser-settings/security-sensitive-settings-require-confirmation#disable-smartscreen
test('turning SmartScreen off needs confirmation before it is saved', async ({ page }) => {
  await openPage(page, 'settings', 'platform=windows');
  const toggle = page.getByRole('checkbox', { name: msg('vi', 'settings-reputation') });
  await expect(toggle).toBeChecked();
  await toggle.uncheck();
  const dialog = page.getByTestId('settings-reputation-dialog');
  await expect(dialog).toBeVisible();
  await expect(dialog.getByRole('heading')).toHaveText(msg('vi', 'settings-reputation-disable-title'));
  await expect(dialog).toContainText(msg('vi', 'settings-reputation-disable-body'));
  // Not saved yet.
  expect(await page.evaluate(() => window.__vbMock!.server.getSetting('privacy.reputationChecking'))).toBe(true);
  // Cancel keeps protection on.
  await dialog.getByTestId('settings-reputation-dialog-cancel').click();
  await expect(toggle).toBeChecked();
  expect(await page.evaluate(() => window.__vbMock!.server.getSetting('privacy.reputationChecking'))).toBe(true);
  // Confirm turns it off.
  await toggle.uncheck();
  await page.getByTestId('settings-reputation-dialog-confirm').click();
  await expect(toggle).not.toBeChecked();
  await expect.poll(() => page.evaluate(() => window.__vbMock!.server.getSetting('privacy.reputationChecking'))).toBe(false);
  const sets = await setCommands(page);
  expect(sets).toEqual([
    { key: 'privacy.reputationChecking', value: false, confirmed: false, ok: false },
    { key: 'privacy.reputationChecking', value: false, confirmed: false, ok: false },
    { key: 'privacy.reputationChecking', value: false, confirmed: true, ok: true },
  ]);
  // Turning it back on needs no confirmation.
  await toggle.check();
  await expect.poll(() => page.evaluate(() => window.__vbMock!.server.getSetting('privacy.reputationChecking'))).toBe(true);
  await expect(dialog).toBeHidden();
});

// covers: safe-browsing/privacy-disclosure#disclosure-shown
test('with SmartScreen the security section shows the disclosure and the privacy statement link', async ({ page }) => {
  await openPage(page, 'settings', 'platform=windows');
  const section = page.locator('[data-testid="settings-section"][data-section="privacy"]');
  await expect(section).toContainText(msg('vi', 'settings-reputation-disclosure'));
  const link = section.getByRole('link', { name: msg('vi', 'settings-reputation-privacy-link') });
  await expect(link).toHaveAttribute('href', /^https:\/\/privacy\.microsoft\.com\//u);
  await expect(page.getByRole('checkbox', { name: msg('vi', 'settings-reputation') })).toHaveAccessibleDescription(
    msg('vi', 'settings-reputation-disclosure'),
  );
});
