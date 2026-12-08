import { afterEach, describe, expect, it } from 'vitest';
import { flushSync } from 'svelte';
import { getLanguage, setLanguage, t } from './language.svelte';

afterEach(() => setLanguage('vi'));

describe('current language', () => {
  it('defaults to Vietnamese and switches with setLanguage', () => {
    expect(getLanguage()).toBe('vi');
    expect(t('history-yesterday')).toBe('Hôm qua');
    setLanguage('en');
    expect(getLanguage()).toBe('en');
    expect(t('history-yesterday')).toBe('Yesterday');
    expect(document.documentElement.lang).toBe('en');
  });

  it('is reactive: effects that call t() rerun on a language switch', () => {
    const seen: string[] = [];
    const stop = $effect.root(() => {
      $effect(() => {
        seen.push(t('nav-reload'));
      });
    });
    flushSync();
    setLanguage('en');
    flushSync();
    stop();
    expect(seen).toEqual(['Tải lại', 'Reload']);
  });
});
