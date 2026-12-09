import { fileURLToPath } from 'node:url';
import { defineConfig, type Plugin } from 'vitest/config';
import { svelte } from '@sveltejs/vite-plugin-svelte';

// Entry points (docs/architecture/chrome-ui.md): the browser chrome, and one HTML document per
// internal page; Group 5 serves the internal pages from the internal scheme.
const ENTRIES = {
  chrome: 'index.html',
  settings: 'settings.html',
  history: 'history.html',
  newtab: 'newtab.html',
};

// Content Security Policy of every UI document (design D5). Built documents get the strict
// policy: scripts and styles only from the bundle, no inline code, no eval, no frames or
// plugins. The dev server needs inline styles (hot reload) and its websocket.
const CSP_BUILD = [
  "default-src 'self'",
  "script-src 'self'",
  "style-src 'self'",
  "img-src 'self'",
  "font-src 'self'",
  "object-src 'none'",
  "frame-src 'none'",
  "base-uri 'none'",
  "connect-src 'self' ipc: http://ipc.localhost",
].join('; ');
const CSP_DEV = [
  "default-src 'self'",
  "script-src 'self'",
  "style-src 'self' 'unsafe-inline'",
  "img-src 'self'",
  "object-src 'none'",
  "frame-src 'none'",
  "connect-src 'self' ipc: http://ipc.localhost ws://localhost:*",
].join('; ');

function csp(): Plugin {
  let policy = CSP_BUILD;
  return {
    name: 'vb-csp',
    configResolved(config) {
      policy = config.command === 'serve' ? CSP_DEV : CSP_BUILD;
    },
    transformIndexHtml: {
      order: 'pre',
      handler: (html) => {
        if (!html.includes('__VB_CSP__')) throw new Error('UI document without the CSP placeholder');
        return html.replace('__VB_CSP__', policy);
      },
    },
  };
}

// Chrome UI assets are bundled with the application; no remote assets (design D11).
// `--mode mock` (npm run dev, the Playwright suite) includes the mock protocol server
// (src/lib/bootstrap.ts); the production build has no transport until Group 5.
export default defineConfig({
  plugins: [svelte(), csp()],
  base: './',
  build: {
    target: 'es2022',
    outDir: 'dist',
    emptyOutDir: true,
    sourcemap: false,
    rolldownOptions: {
      input: Object.fromEntries(Object.entries(ENTRIES).map(([k, v]) => [k, fileURLToPath(new URL(v, import.meta.url))])),
    },
  },
  // The Fluent catalogs live in ../locales (shared with Rust) and are bundled via `?raw`
  // imports; the dev server may read them.
  server: { port: 5173, strictPort: true, fs: { allow: ['.', '../locales'] } },
  ...(process.env.VITEST ? { resolve: { conditions: ['browser'] } } : {}),
  test: {
    environment: 'jsdom',
    include: ['src/**/*.test.ts', 'tests/**/*.test.ts'],
  },
});
