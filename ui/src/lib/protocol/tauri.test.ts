// The chrome's Tauri IPC transport against a fake `__TAURI_INTERNALS__` (L1: how the transport
// uses Tauri's calls; that the real shell and Tauri behave so is verified at L4-linux).
import { describe, expect, it } from 'vitest';
import { DISPATCH_COMMAND, EVENT_NAME, TauriTransport, tauriInternals, windowOfLabel, type TauriInternals } from './tauri';
import type { AnyCommandEnvelope, AnyEventEnvelope, Response } from './types';

interface Call {
  cmd: string;
  args: Record<string, unknown> | undefined;
}

function fake(label: string, dispatch: (args: Record<string, unknown> | undefined) => unknown = () => null) {
  const calls: Call[] = [];
  const callbacks = new Map<number, (message: unknown) => void>();
  let next = 1;
  const internals: TauriInternals = {
    metadata: { currentWebview: { label } },
    transformCallback(callback) {
      const id = next++;
      callbacks.set(id, callback);
      return id;
    },
    invoke(cmd, args) {
      calls.push({ cmd, args });
      if (cmd === DISPATCH_COMMAND) return Promise.resolve().then(() => dispatch(args));
      return Promise.resolve(7);
    },
  };
  return { internals, calls, callbacks };
}

const envelope: AnyCommandEnvelope = { v: 1, id: 'c-1', type: 'tab.create', payload: { windowId: 2 } };

describe('TauriTransport', () => {
  it('takes the window from the chrome label only', () => {
    expect(windowOfLabel('chrome-1')).toBe(1);
    expect(windowOfLabel('chrome-42')).toBe(42);
    for (const label of ['chrome-', 'chrome-01', 'chrome-1a', 'main', 'Chrome-1', 'chrome-99999999999']) {
      expect(windowOfLabel(label)).toBeNull();
    }
  });

  it('finds Tauri internals only when they are injected', () => {
    expect(tauriInternals({})).toBeNull();
    const { internals } = fake('chrome-1');
    expect(tauriInternals({ __TAURI_INTERNALS__: internals })).toBe(internals);
  });

  it('refuses to connect outside a chrome webview', async () => {
    await expect(TauriTransport.connect(null)).rejects.toThrow();
    await expect(TauriTransport.connect(fake('overlay-1').internals)).rejects.toThrow();
  });

  it('listens for its own window before the first command', async () => {
    const { internals, calls } = fake('chrome-2');
    const t = await TauriTransport.connect(internals);
    expect(t.context).toEqual({ kind: 'chrome', windowId: 2 });
    expect(calls).toHaveLength(1);
    expect(calls[0]?.cmd).toBe('plugin:event|listen');
    expect(calls[0]?.args).toMatchObject({ event: EVENT_NAME, target: { kind: 'WebviewWindow', label: 'chrome-2' } });
  });

  it('sends the envelope as the only argument of vb_dispatch and returns the response', async () => {
    const response: Response = { v: 1, id: 'c-1', ok: true, result: { tabId: 5 } };
    const { internals, calls } = fake('chrome-2', () => response);
    const t = await TauriTransport.connect(internals);
    await expect(t.send(envelope)).resolves.toEqual(response);
    expect(calls[1]).toEqual({ cmd: DISPATCH_COMMAND, args: { envelope } });
  });

  it('turns an IPC failure into an error response instead of rejecting', async () => {
    const { internals } = fake('chrome-2', () => {
      throw new Error('not allowed');
    });
    const t = await TauriTransport.connect(internals);
    const r = await t.send(envelope);
    expect(r).toMatchObject({ id: 'c-1', ok: false, error: { code: 'CONFLICT' } });
  });

  it('delivers event payloads to subscribers until they unsubscribe', async () => {
    const { internals, callbacks } = fake('chrome-2');
    const t = await TauriTransport.connect(internals);
    const seen: AnyEventEnvelope[] = [];
    const off = t.subscribe((e) => seen.push(e));
    const event = { v: 1, windowId: 2, seq: 1, type: 'tab.closed', payload: { tabId: 1 } } as unknown as AnyEventEnvelope;
    const deliver = [...callbacks.values()][0];
    deliver?.({ event: EVENT_NAME, id: 7, payload: event });
    off();
    deliver?.({ event: EVENT_NAME, id: 7, payload: event });
    expect(seen).toEqual([event]);
  });
});
