import { defineConfig } from 'vitest/config';
import { svelte } from '@sveltejs/vite-plugin-svelte';

// Chrome UI assets are bundled with the application; no remote assets (design D11).
export default defineConfig({
  plugins: [svelte()],
  base: './',
  build: { target: 'es2022', outDir: 'dist', emptyOutDir: true, sourcemap: false },
  // The Fluent catalogs live in ../locales (shared with Rust) and are bundled via `?raw`
  // imports; the dev server may read them.
  server: { port: 5173, strictPort: true, fs: { allow: ['.', '../locales'] } },
  ...(process.env.VITEST ? { resolve: { conditions: ['browser'] } } : {}),
  test: {
    environment: 'jsdom',
    include: ['src/**/*.test.ts', 'tests/**/*.test.ts'],
  },
});
