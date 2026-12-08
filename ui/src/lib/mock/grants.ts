// Mirror of the grant matrix (docs/architecture/trust-boundaries.md, implemented in
// crates/vb-security/src/grants.rs), used only by the mock protocol server so that UI tests fail
// when a view sends a command its zone is not granted. `grants.test.ts` compares this table with
// the documented one. Web content (Z3) has no channel at all and is not a caller here.
import type { CommandType } from '../protocol/types';

export type Caller = 'chrome' | 'overlay' | 'settings' | 'history' | 'newTab';
export type Grant = 'yes' | 'no' | 'subset';

export const CALLERS: readonly Caller[] = ['chrome', 'overlay', 'settings', 'history', 'newTab'];

/** Columns: chrome, overlay, settings page, history page, new-tab page. */
export const GRANTS: Readonly<Record<string, readonly [Grant, Grant, Grant, Grant, Grant]>> = {
  'window.new': ['yes', 'no', 'no', 'no', 'no'],
  'window.close': ['yes', 'no', 'no', 'no', 'no'],
  'window.snapshot': ['yes', 'no', 'no', 'no', 'no'],
  'tab.create': ['yes', 'no', 'no', 'no', 'no'],
  'tab.close': ['yes', 'no', 'no', 'no', 'no'],
  'tab.activate': ['yes', 'yes', 'no', 'no', 'no'],
  'tab.move': ['yes', 'no', 'no', 'no', 'no'],
  'tab.reopenClosed': ['yes', 'no', 'no', 'no', 'no'],
  'nav.open': ['yes', 'no', 'no', 'yes', 'yes'],
  'nav.back': ['yes', 'no', 'no', 'no', 'no'],
  'nav.forward': ['yes', 'no', 'no', 'no', 'no'],
  'nav.reload': ['yes', 'no', 'no', 'no', 'no'],
  'nav.stop': ['yes', 'no', 'no', 'no', 'no'],
  'nav.home': ['yes', 'no', 'no', 'no', 'no'],
  'omnibox.query': ['yes', 'yes', 'no', 'no', 'yes'],
  'omnibox.submit': ['yes', 'yes', 'no', 'no', 'yes'],
  'omnibox.revert': ['yes', 'yes', 'no', 'no', 'yes'],
  'omnibox.removeSuggestion': ['yes', 'yes', 'no', 'no', 'yes'],
  'layout.setContentInsets': ['yes', 'no', 'no', 'no', 'no'],
  'fullscreen.exit': ['yes', 'no', 'no', 'no', 'no'],
  'dialog.respond': ['yes', 'no', 'no', 'no', 'no'],
  'interstitial.respond': ['yes', 'no', 'no', 'no', 'no'],
  'externalScheme.respond': ['yes', 'no', 'no', 'no', 'no'],
  'history.query': ['no', 'no', 'no', 'yes', 'no'],
  'history.delete': ['no', 'no', 'no', 'yes', 'no'],
  'history.top': ['no', 'no', 'no', 'no', 'yes'],
  'settings.get': ['yes', 'no', 'yes', 'no', 'subset'],
  'settings.set': ['no', 'no', 'yes', 'no', 'no'],
  'settings.reset': ['no', 'no', 'yes', 'no', 'no'],
  'browsingData.clear': ['no', 'no', 'yes', 'yes', 'no'],
};

/** UI-LOCAL commands (src/lib/protocol/local.ts): proposed grants, chrome only. */
export const LOCAL_GRANTS: Readonly<Record<string, readonly [Grant, Grant, Grant, Grant, Grant]>> = {
  'focus.content': ['yes', 'no', 'no', 'no', 'no'],
  'app.restart': ['yes', 'no', 'no', 'no', 'no'],
};

/** The grant of `type` for `caller`; unknown types are refused. */
export function grantOf(caller: Caller, type: CommandType | string): Grant {
  const row = GRANTS[type] ?? LOCAL_GRANTS[type];
  if (!row) return 'no';
  return row[CALLERS.indexOf(caller)] ?? 'no';
}
