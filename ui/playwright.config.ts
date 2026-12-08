import { defineConfig, devices } from '@playwright/test';

// UI tests run against the UI built in `mock` mode (the in-page mock protocol server) in both a
// Chromium and a WebKit engine, mirroring WebView2 (Windows) and WebKitGTK (Linux) (design D11,
// level L2; the evidence is `simulated`). The built documents carry the strict CSP; every test
// fails on a CSP violation, an uncaught page error or a console error (e2e/support.ts).
export default defineConfig({
  testDir: './e2e',
  fullyParallel: true,
  forbidOnly: true,
  retries: 0,
  reporter: [['list']],
  use: {
    baseURL: 'http://localhost:4173',
    trace: 'off',
    locale: 'vi-VN',
    timezoneId: 'Asia/Ho_Chi_Minh',
  },
  projects: [
    { name: 'chromium', use: { ...devices['Desktop Chrome'] } },
    { name: 'webkit', use: { ...devices['Desktop Safari'] } },
  ],
  webServer: {
    command: 'npm run build:mock && npm run preview:mock',
    url: 'http://localhost:4173',
    reuseExistingServer: false,
    timeout: 120_000,
  },
});
