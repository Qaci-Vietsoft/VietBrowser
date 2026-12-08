// Keyboard shortcuts handled by the chrome while it has focus (browser-shell: keyboard
// shortcuts), following common desktop browser conventions on Windows and Linux. While web
// content has focus the core intercepts the same keys (design D2) and runs the same commands.

export type ShortcutAction =
  | { action: 'newTab' }
  | { action: 'closeTab' }
  | { action: 'reopenClosedTab' }
  | { action: 'nextTab' }
  | { action: 'previousTab' }
  | { action: 'selectTab'; index: number }
  | { action: 'lastTab' }
  | { action: 'newWindow' }
  | { action: 'focusOmnibox' }
  | { action: 'reload' }
  | { action: 'hardReload' }
  | { action: 'back' }
  | { action: 'forward' }
  | { action: 'stop' }
  | { action: 'nextRegion' }
  | { action: 'previousRegion' };

export interface KeyInput {
  key: string;
  ctrlKey: boolean;
  shiftKey: boolean;
  altKey: boolean;
  metaKey: boolean;
}

/** The action bound to a key press, or `null`. */
export function matchShortcut(e: KeyInput): ShortcutAction | null {
  if (e.metaKey) return null;
  const key = e.key.length === 1 ? e.key.toLowerCase() : e.key;
  const ctrl = e.ctrlKey && !e.altKey;
  const plainCtrl = ctrl && !e.shiftKey;
  const ctrlShift = ctrl && e.shiftKey;
  const none = !e.ctrlKey && !e.altKey && !e.shiftKey;

  if (key === 'F6' && !e.ctrlKey && !e.altKey) return { action: e.shiftKey ? 'previousRegion' : 'nextRegion' };
  if (plainCtrl && key === 't') return { action: 'newTab' };
  if (ctrlShift && key === 't') return { action: 'reopenClosedTab' };
  if (plainCtrl && (key === 'w' || key === 'F4')) return { action: 'closeTab' };
  if (plainCtrl && key === 'n') return { action: 'newWindow' };
  if ((plainCtrl && key === 'Tab') || (plainCtrl && key === 'PageDown')) return { action: 'nextTab' };
  if ((ctrlShift && key === 'Tab') || (plainCtrl && key === 'PageUp')) return { action: 'previousTab' };
  if (plainCtrl && /^[1-8]$/u.test(key)) return { action: 'selectTab', index: Number(key) - 1 };
  if (plainCtrl && key === '9') return { action: 'lastTab' };
  if ((plainCtrl && key === 'l') || (e.altKey && !e.ctrlKey && !e.shiftKey && key === 'd')) return { action: 'focusOmnibox' };
  if ((plainCtrl && key === 'F5') || (ctrlShift && key === 'r') || (e.shiftKey && !e.ctrlKey && !e.altKey && key === 'F5')) {
    return { action: 'hardReload' };
  }
  if ((none && key === 'F5') || (plainCtrl && key === 'r')) return { action: 'reload' };
  if (e.altKey && !e.ctrlKey && !e.shiftKey && key === 'ArrowLeft') return { action: 'back' };
  if (e.altKey && !e.ctrlKey && !e.shiftKey && key === 'ArrowRight') return { action: 'forward' };
  if (none && key === 'Escape') return { action: 'stop' };
  return null;
}
