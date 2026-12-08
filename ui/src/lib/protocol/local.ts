// UI-LOCAL PROTOCOL TYPES (not in crates/vb-protocol yet).
//
// The chrome UI needs a few messages and fields that the v1 protocol (design D7) does not define
// yet. They are declared here, used by the UI and implemented by the mock protocol server, so that
// Group 5 can add them to `crates/vb-protocol` additively (design D7: additive fields and new
// message types are minor changes within v1). Every type here is listed in
// docs/architecture/chrome-ui.md ("UI-local protocol types"). Do not use them for anything that
// the generated types in `src/protocol/` already cover.

import type { TabId, WindowId } from '../../protocol';

/**
 * UI-LOCAL field `display` of `TabInfo` and `TabUpdate`: how the omnibox shows the committed
 * URL's host, decided by the core's host display policy (`vb_omnibox::display_host` and
 * `vb_omnibox::registrable_domain`). Without it the UI shows the URL's own host and emphasizes
 * all of it, because the UI has no Public Suffix List.
 */
export interface UrlDisplay {
  /** The host as the omnibox shows it (Unicode, or punycode when confusable). */
  host: string;
  /** The registrable domain in the same form as `host`; absent for IPs and unknown suffixes. */
  registrableDomain?: string;
}

/** Where keyboard focus goes in the chrome when the core hands it back from web content. */
export type ChromeFocusRegion = 'toolbar' | 'tabStrip' | 'omnibox';

/** UI-LOCAL commands (UI -> core). */
export type LocalCommand =
  /**
   * Move keyboard focus into the active tab's content view (F6 from the tab strip, the second
   * Escape in the omnibox). The content view is a native view that the chrome document cannot
   * focus itself. Grant: Z1 chrome only.
   */
  | { type: 'focus.content'; payload: { windowId: WindowId } }
  /**
   * Restart the browser after automatic recovery stopped (notice `recoveryStopped`).
   * Grant: Z1 chrome only.
   */
  | { type: 'app.restart'; payload: Record<string, never> };

/** UI-LOCAL events (core -> UI), with the same envelope and `seq` as protocol events. */
export type LocalEvent =
  /**
   * F6, Shift+F6 or Ctrl+L was pressed while a content view had focus; the core intercepted it
   * (design D2) and hands focus back to the chrome.
   */
  {
    type: 'focus.chrome';
    payload: { tabId: TabId; region: ChromeFocusRegion; selectAll: boolean };
  };

/** The command types that are UI-local. */
export const LOCAL_COMMAND_TYPES: ReadonlySet<string> = new Set<LocalCommand['type']>([
  'focus.content',
  'app.restart',
]);
