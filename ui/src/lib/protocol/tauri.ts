// The chrome view's transport (design D7): Tauri IPC.
//
// - Commands: one Tauri command, `vb_dispatch`, with the envelope as its only argument. The shell
//   derives the caller from the webview that delivered the request (label `chrome-<windowId>`),
//   never from the envelope (design D5).
// - Events: the Tauri event `vb://event`, which the shell emits to this window's chrome webview
//   only. The listener is registered for this webview window as its target, so it receives what
//   the shell emits to this window and nothing emitted to another one.
//
// The page has no Tauri JavaScript package: Tauri injects `window.__TAURI_INTERNALS__` into the
// chrome webview (and only there), and this module uses the few calls it needs from it. The
// chrome capability allows exactly these: `vb_dispatch` and listening to events.
import type { WindowId } from '../../protocol';
import type { Transport, ViewContext } from './transport';
import { PROTOCOL_VERSION, type AnyCommandEnvelope, type AnyEventEnvelope, type Response } from './types';

/** The parts of Tauri 2's injected `window.__TAURI_INTERNALS__` this transport uses. */
export interface TauriInternals {
  invoke(cmd: string, args?: Record<string, unknown>): Promise<unknown>;
  transformCallback(callback: (message: unknown) => void, once?: boolean): number;
  metadata: { currentWebview: { label: string } };
}

/** The command entry of the shell. */
export const DISPATCH_COMMAND = 'vb_dispatch';
/** The event carrying event envelopes. */
export const EVENT_NAME = 'vb://event';

const LABEL = /^chrome-(0|[1-9][0-9]{0,9})$/;

/** The window of a chrome webview label (`chrome-3` -> 3); `null` for any other label. */
export function windowOfLabel(label: string): WindowId | null {
  const m = LABEL.exec(label);
  if (!m?.[1]) return null;
  const id = Number(m[1]);
  return id <= 0xffff_ffff ? id : null;
}

/** Tauri's internals in this document, when it is the chrome webview. */
export function tauriInternals(scope: object = globalThis): TauriInternals | null {
  const internals = (scope as { __TAURI_INTERNALS__?: TauriInternals }).__TAURI_INTERNALS__;
  return internals && typeof internals.invoke === 'function' ? internals : null;
}

export class TauriTransport implements Transport {
  readonly context: ViewContext;
  private readonly internals: TauriInternals;
  private readonly label: string;
  private readonly listeners = new Set<(event: AnyEventEnvelope) => void>();

  private constructor(internals: TauriInternals, label: string, windowId: WindowId) {
    this.internals = internals;
    this.label = label;
    this.context = { kind: 'chrome', windowId };
  }

  /**
   * Connects the chrome view. Resolves once the event listener is registered, so that no event
   * the shell emits after the first command is missed.
   */
  static async connect(internals: TauriInternals | null = tauriInternals()): Promise<TauriTransport> {
    if (!internals) throw new Error('not the chrome webview: Tauri internals are missing');
    const label = internals.metadata.currentWebview.label;
    const windowId = windowOfLabel(label);
    if (windowId === null) throw new Error('not a chrome webview label');
    const transport = new TauriTransport(internals, label, windowId);
    await transport.listen();
    return transport;
  }

  private async listen(): Promise<void> {
    const handler = this.internals.transformCallback((message) => {
      const payload = (message as { payload?: unknown } | null)?.payload;
      if (payload === undefined) return;
      for (const listener of [...this.listeners]) listener(payload as AnyEventEnvelope);
    });
    await this.internals.invoke('plugin:event|listen', {
      event: EVENT_NAME,
      target: { kind: 'WebviewWindow', label: this.label },
      handler,
    });
  }

  async send(envelope: AnyCommandEnvelope): Promise<Response> {
    try {
      return (await this.internals.invoke(DISPATCH_COMMAND, { envelope })) as Response;
    } catch {
      // The IPC layer refused or failed (never a core error: those are responses).
      return {
        v: PROTOCOL_VERSION,
        id: envelope.id,
        ok: false,
        error: { code: 'CONFLICT', message: 'the command could not be delivered to the core' },
      };
    }
  }

  subscribe(listener: (event: AnyEventEnvelope) => void): () => void {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  }
}
