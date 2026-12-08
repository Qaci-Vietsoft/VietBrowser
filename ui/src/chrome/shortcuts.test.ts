import { describe, expect, it } from 'vitest';
import { matchShortcut } from './shortcuts';

const key = (k: string, mods: { ctrl?: boolean; shift?: boolean; alt?: boolean; meta?: boolean } = {}) => ({
  key: k,
  ctrlKey: mods.ctrl ?? false,
  shiftKey: mods.shift ?? false,
  altKey: mods.alt ?? false,
  metaKey: mods.meta ?? false,
});

describe('matchShortcut', () => {
  it('maps the desktop browser shortcuts', () => {
    expect(matchShortcut(key('t', { ctrl: true }))).toEqual({ action: 'newTab' });
    expect(matchShortcut(key('T', { ctrl: true, shift: true }))).toEqual({ action: 'reopenClosedTab' });
    expect(matchShortcut(key('w', { ctrl: true }))).toEqual({ action: 'closeTab' });
    expect(matchShortcut(key('F4', { ctrl: true }))).toEqual({ action: 'closeTab' });
    expect(matchShortcut(key('n', { ctrl: true }))).toEqual({ action: 'newWindow' });
    expect(matchShortcut(key('Tab', { ctrl: true }))).toEqual({ action: 'nextTab' });
    expect(matchShortcut(key('PageDown', { ctrl: true }))).toEqual({ action: 'nextTab' });
    expect(matchShortcut(key('Tab', { ctrl: true, shift: true }))).toEqual({ action: 'previousTab' });
    expect(matchShortcut(key('PageUp', { ctrl: true }))).toEqual({ action: 'previousTab' });
    expect(matchShortcut(key('l', { ctrl: true }))).toEqual({ action: 'focusOmnibox' });
    expect(matchShortcut(key('d', { alt: true }))).toEqual({ action: 'focusOmnibox' });
    expect(matchShortcut(key('F5'))).toEqual({ action: 'reload' });
    expect(matchShortcut(key('r', { ctrl: true }))).toEqual({ action: 'reload' });
    expect(matchShortcut(key('F5', { ctrl: true }))).toEqual({ action: 'hardReload' });
    expect(matchShortcut(key('F5', { shift: true }))).toEqual({ action: 'hardReload' });
    expect(matchShortcut(key('R', { ctrl: true, shift: true }))).toEqual({ action: 'hardReload' });
    expect(matchShortcut(key('ArrowLeft', { alt: true }))).toEqual({ action: 'back' });
    expect(matchShortcut(key('ArrowRight', { alt: true }))).toEqual({ action: 'forward' });
    expect(matchShortcut(key('Escape'))).toEqual({ action: 'stop' });
    expect(matchShortcut(key('F6'))).toEqual({ action: 'nextRegion' });
    expect(matchShortcut(key('F6', { shift: true }))).toEqual({ action: 'previousRegion' });
  });

  it('selects tabs 1-8 by index and 9 as the last tab', () => {
    expect(matchShortcut(key('1', { ctrl: true }))).toEqual({ action: 'selectTab', index: 0 });
    expect(matchShortcut(key('8', { ctrl: true }))).toEqual({ action: 'selectTab', index: 7 });
    expect(matchShortcut(key('9', { ctrl: true }))).toEqual({ action: 'lastTab' });
  });

  it('ignores plain typing and unrelated combinations', () => {
    expect(matchShortcut(key('t'))).toBeNull();
    expect(matchShortcut(key('l'))).toBeNull();
    expect(matchShortcut(key('ArrowLeft'))).toBeNull();
    expect(matchShortcut(key('t', { alt: true }))).toBeNull();
    expect(matchShortcut(key('Enter'))).toBeNull();
  });
});
