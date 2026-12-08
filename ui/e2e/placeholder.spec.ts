import { expect, test } from '@playwright/test';

test('placeholder shell loads with an accessible name', async ({ page }) => {
  await page.goto('/');
  await expect(page.getByRole('main', { name: 'VietBrowser' })).toBeVisible();
});
