// The per-view engine channel transport against a fake message handler (L1: the page side of the
// channel contract; the shell and adapter side is verified at L4-linux).
import { describe, expect, it } from 'vitest';
import { EngineChannelTransport, VIEW_CHANNEL_RECEIVER, channelHandler } from './engine-channel';
import type { AnyCommandEnvelope, AnyEventEnvelope } from './types';

interface Scope {
  [VIEW_CHANNEL_RECEIVER]?: { receive(text: string): void };
}

function fake() {
  const posted: string[] = [];
  const scope: Scope = {};
  const handler = { postMessage: (m: string) => posted.push(m) };
  const receive = (message: unknown) => scope[VIEW_CHANNEL_RECEIVER]?.receive(JSON.stringify(message));
  return { posted, scope, handler, receive };
}

const command = (id: string): AnyCommandEnvelope => ({ v: 1, id, type: 'settings.get', payload: {} }) as AnyCommandEnvelope;

describe('EngineChannelTransport', () => {
  it('finds the channel handler only in engine views', () => {
    expect(channelHandler({})).toBeNull();
    const handler = { postMessage: () => {} };
    expect(channelHandler({ webkit: { messageHandlers: { vbView: handler } } })).toBe(handler);
    expect(channelHandler({ webkit: { messageHandlers: { other: handler } } })).toBeNull();
  });

  it('says hello and takes its window and tab from the answer', async () => {
    const f = fake();
    const connecting = EngineChannelTransport.connect('settings', f.scope, f.handler);
    expect(f.posted).toEqual([JSON.stringify({ vbChannel: 'hello' })]);
    f.receive({ kind: 'context', context: { windowId: 3, tabId: 9 } });
    const t = await connecting;
    expect(t.context).toEqual({ kind: 'settings', windowId: 3, tabId: 9 });
  });

  it('rejects when the shell does not know the view', async () => {
    const f = fake();
    const connecting = EngineChannelTransport.connect('history', f.scope, f.handler);
    f.receive({ kind: 'context', context: null });
    await expect(connecting).rejects.toThrow();
  });

  it('rejects without a channel', async () => {
    await expect(EngineChannelTransport.connect('newTab', {}, null)).rejects.toThrow();
  });

  it('matches responses to commands in order, whatever their ids', async () => {
    const f = fake();
    const connecting = EngineChannelTransport.connect('settings', f.scope, f.handler);
    f.receive({ kind: 'context', context: { windowId: 1 } });
    const t = await connecting;
    const a = t.send(command('c-1'));
    const b = t.send(command('c-2'));
    expect(f.posted.slice(1).map((m) => (JSON.parse(m) as { id: string }).id)).toEqual(['c-1', 'c-2']);
    f.receive({ kind: 'response', response: { v: 1, id: 'c-1', ok: true, result: null } });
    f.receive({ kind: 'response', response: { v: 1, id: '', ok: false, error: { code: 'VALIDATION', message: 'x' } } });
    await expect(a).resolves.toMatchObject({ id: 'c-1', ok: true });
    await expect(b).resolves.toMatchObject({ ok: false });
  });

  it('delivers events to subscribers and ignores malformed messages', async () => {
    const f = fake();
    const connecting = EngineChannelTransport.connect('settings', f.scope, f.handler);
    f.receive({ kind: 'context', context: { windowId: 1 } });
    const t = await connecting;
    const seen: AnyEventEnvelope[] = [];
    t.subscribe((e) => seen.push(e));
    const event = { v: 1, windowId: 1, seq: 1, type: 'settings.changed', payload: {} } as unknown as AnyEventEnvelope;
    f.scope[VIEW_CHANNEL_RECEIVER]?.receive('not json');
    f.receive({ kind: 'event', event });
    expect(seen).toEqual([event]);
  });

  it('keeps its receiver: the page cannot replace it', async () => {
    const f = fake();
    void EngineChannelTransport.connect('settings', f.scope, f.handler);
    expect(() => {
      (f.scope as Record<string, unknown>)[VIEW_CHANNEL_RECEIVER] = { receive: () => {} };
    }).toThrow();
  });
});
