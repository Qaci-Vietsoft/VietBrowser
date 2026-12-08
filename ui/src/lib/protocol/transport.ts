// The transport abstraction (design D7). A transport carries command envelopes from one view to
// the core and events back. Implementations:
//
// - `MockTransport` (src/lib/mock/transport.ts): the in-page mock protocol server, for
//   development and the UI tests (L2 evidence is `simulated`, design D12). Included only in the
//   `mock` build mode.
// - Tauri IPC for the chrome view (`invoke('vb_dispatch')` and the `vb://event` event), and on
//   Linux the per-view engine channel for overlays and internal pages: added in Group 5.
import type { InternalPage, TabId, WindowId } from '../../protocol';
import type { AnyCommandEnvelope, AnyEventEnvelope, Response } from './types';

/** Which kind of view this document is. The core derives the real caller zone itself (D5). */
export type ViewKind = 'chrome' | InternalPage;

/**
 * Where this view lives. UI-LOCAL: the protocol has no message that tells a view its window and
 * tab; the transport provides them (Tauri: from the webview label; internal pages: from the view
 * the core created). Payloads still carry them because the protocol requires them, and the core
 * checks them against the delivering view ("own window only").
 */
export interface ViewContext {
  kind: ViewKind;
  windowId: WindowId;
  /** The tab hosting this view (internal pages only). */
  tabId?: TabId;
}

export interface Transport {
  /** The view this transport belongs to. */
  readonly context: ViewContext;
  /** Sends one command envelope; resolves with the core's response (never rejects for errors). */
  send(envelope: AnyCommandEnvelope): Promise<Response>;
  /** Receives every event pushed to this view, in delivery order. Returns an unsubscribe. */
  subscribe(listener: (event: AnyEventEnvelope) => void): () => void;
}
