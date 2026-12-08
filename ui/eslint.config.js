import js from '@eslint/js';
import ts from 'typescript-eslint';
import svelte from 'eslint-plugin-svelte';
import globals from 'globals';
import vb from './eslint/plugin.js';

// Page-controlled strings must never reach the DOM as markup (design D5/D11):
// innerHTML/outerHTML/insertAdjacentHTML/document.write and {@html} are forbidden.
const noMarkupSinks = {
  'no-restricted-properties': [
    'error',
    { property: 'innerHTML', message: 'Use textContent or Svelte text bindings (design D11).' },
    { property: 'outerHTML', message: 'Use textContent or Svelte text bindings (design D11).' },
    { property: 'insertAdjacentHTML', message: 'Markup sinks are forbidden (design D11).' },
    { object: 'document', property: 'write', message: 'Markup sinks are forbidden (design D11).' },
    { object: 'document', property: 'writeln', message: 'Markup sinks are forbidden (design D11).' },
  ],
  'no-restricted-syntax': [
    'error',
    { selector: "NewExpression[callee.name='Function']", message: 'Dynamic code is forbidden (CSP).' },
    { selector: "CallExpression[callee.name='eval']", message: 'Dynamic code is forbidden (CSP).' },
  ],
  'svelte/no-at-html-tags': 'error',
};

export default ts.config(
  { ignores: ['dist/', 'dist-mock/', 'node_modules/', 'test-results/', 'playwright-report/', 'tests/lint-fixtures/'] },
  js.configs.recommended,
  ...ts.configs.recommended,
  ...svelte.configs.recommended,
  {
    languageOptions: { globals: { ...globals.browser, ...globals.node } },
    rules: noMarkupSinks,
  },
  {
    files: ['**/*.svelte', '**/*.svelte.ts'],
    languageOptions: { parserOptions: { parser: ts.parser, extraFileExtensions: ['.svelte'] } },
  },
  // User-visible text must come from the localization catalogs (design D10/D11). Tests and
  // tooling may use literals (test data, expected output).
  {
    files: ['**/*.svelte', 'src/**/*.ts', 'tests/lint-fixtures/**/*.ts'],
    ignores: ['**/*.test.ts'],
    plugins: { vb },
    rules: { 'vb/no-raw-literals': 'error' },
  },
);
