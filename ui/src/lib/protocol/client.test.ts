import { describe, expect, it, vi } from 'vitest';
import type { WindowSnapshot } from '../../protocol';
import { ProtocolClient, ProtocolError } from './client';
import type { Transport, ViewContext } from './transport';
import type { AnyCommandEnvelope, AnyEventEnvelope, Event, Response } from './types';
import { createFixtureServer } from '../mock/fixtures';
import { MockTransport } from '../mock/transport';

/** A transport whose responses and events the test controls. */
class FakeTransport implements Transport {
  readonly context: ViewContext;
  readonly sent: AnyCommandEnvelope[] = [];
  private listener: ((e: AnyEventEnvelope) => void) | null = null;
  private readonly pending: { envelope: AnyCommandEnvelope; resolve: (r: Response) => void }[] = [];

  constructor(context: ViewContext = { kind: 'chrome', windowId: 1 }) {
    this.context = context;
  }
  send(envelope: AnyCommandEnvelope): Promise<Response> {
    this.sent.push(envelope);
    return new Promise((resolve) => this.pending.push({ envelope, resolve }));
  }
  subscribe(listener: (e: AnyEventEnvelope) => void) {
    this.listener = listener;
    return () => (this.listener = null);
  }
  /** Answers the oldest pending command. */
  respond(result: unknown, ok = true) {
    const p = this.pending.shift();
    if (!p) throw new Error('nothing pending');
    p.resolve(ok ? { v: 1, id: p.envelope.id, ok: true, result: result as never } : { v: 1, id: p.envelope.id, ok: false, error: result as never });
  }
  push(seq: number, event: Event, windowId = 1) {
    this.listener?.({ v: 1, windowId, seq, ...event } as AnyEventEnvelope);
  }
  pendingTypes() {
    return this.pending.map((p) => p.envelope.type);
  }
}

const flush = () => new Promise((r) => setTimeout(r, 0));

function snapshot(seq: number, titles: string[] = ['A']): WindowSnapshot {
  return {
    windowId: 1,
    seq,
    activeTabId: 1,
    fullscreen: false,
    tabs: titles.map((title, i) => ({
      tabId: i + 1,
      kind: { kind: 'web' },
      url: `https://${title.toLowerCase()}.example/`,
      title,
      load: 'idle',
      canBack: false,
      canForward: false,
      security: 'secure',
      blocked: [],
      popupBlocked: false,
    })),
  };
}

const titleEvent = (tabId: number, title: string): Event => ({ type: 'tab.updated', payload: { tabId, title } });

async function started(transport: FakeTransport, seq = 10) {
  const client = new ProtocolClient(transport, { kind: 'snapshot' });
  const seen: string[] = [];
  client.on('window.snapshot', (s) => seen.push(`snapshot@${s.seq}`));
  client.on('tab.updated', (u, env) => seen.push(`${u.title ?? ''}@${env.seq}`));
  const start = client.start();
  transport.respond(snapshot(seq));
  await start;
  return { client, seen };
}

describe('protocol client: commands', () => {
  it('sends v1 envelopes with unique ids and resolves with the result', async () => {
    const transport = new FakeTransport();
    const client = new ProtocolClient(transport, { kind: 'snapshot' });
    const first = client.command('tab.create', { windowId: 1 });
    const second = client.command('nav.back', { windowId: 1, tabId: 2 });
    expect(transport.sent.map((e) => [e.v, e.type])).toEqual([
      [1, 'tab.create'],
      [1, 'nav.back'],
    ]);
    expect(new Set(transport.sent.map((e) => e.id)).size).toBe(2);
    transport.respond({ tabId: 9 });
    transport.respond(null);
    await expect(first).resolves.toEqual({ tabId: 9 });
    await expect(second).resolves.toBeNull();
  });

  it('rejects failed commands with the error code and field', async () => {
    const transport = new FakeTransport();
    const client = new ProtocolClient(transport, { kind: 'snapshot' });
    const p = client.command('settings.set', { key: 'general.homePage', value: 'javascript:1', confirmed: false });
    transport.respond({ code: 'VALIDATION', message: 'must be an http or https address', field: 'general.homePage' }, false);
    const error = await p.catch((e: unknown) => e);
    expect(error).toBeInstanceOf(ProtocolError);
    expect(error).toMatchObject({ code: 'VALIDATION', field: 'general.homePage' });
  });
});

describe('protocol client: event sequence', () => {
  it('delivers events in seq order and drops duplicates', async () => {
    const transport = new FakeTransport();
    const { client, seen } = await started(transport, 10);
    transport.push(11, titleEvent(1, 'B'));
    transport.push(11, titleEvent(1, 'B-again'));
    transport.push(12, titleEvent(1, 'C'));
    transport.push(5, titleEvent(1, 'old'));
    expect(seen).toEqual(['snapshot@10', 'B@11', 'C@12']);
    expect(client.stats.duplicates).toBe(2);
  });

  it('requests window.snapshot on a gap and replays only the newer buffered events', async () => {
    const transport = new FakeTransport();
    const { client, seen } = await started(transport, 10);
    transport.push(11, titleEvent(1, 'B'));
    transport.push(13, titleEvent(1, 'D')); // 12 is missing
    expect(transport.pendingTypes()).toEqual(['window.snapshot']);
    transport.push(14, titleEvent(1, 'E'));
    transport.push(15, titleEvent(1, 'F'));
    expect(seen).toEqual(['snapshot@10', 'B@11']); // nothing delivered while recovering
    transport.respond(snapshot(14)); // the snapshot already includes 13 and 14
    await flush();
    expect(seen).toEqual(['snapshot@10', 'B@11', 'snapshot@14', 'F@15']);
    expect(client.stats.gaps).toBe(1);
    expect(client.stats.snapshotsRequested).toBe(2);
    transport.push(16, titleEvent(1, 'G'));
    expect(seen.at(-1)).toBe('G@16');
  });

  it('keeps events that arrive before the initial snapshot and drops those it includes', async () => {
    const transport = new FakeTransport();
    const client = new ProtocolClient(transport, { kind: 'snapshot' });
    const seen: string[] = [];
    client.on('tab.updated', (u, env) => seen.push(`${u.title ?? ''}@${env.seq}`));
    const start = client.start();
    transport.push(3, titleEvent(1, 'included'));
    transport.push(5, titleEvent(1, 'newer'));
    transport.respond(snapshot(4));
    await start;
    expect(seen).toEqual(['newer@5']);
  });

  it('ignores events for other windows', async () => {
    const transport = new FakeTransport();
    const { seen } = await started(transport, 1);
    transport.push(2, titleEvent(1, 'other'), 2);
    transport.push(2, titleEvent(1, 'mine'), 1);
    expect(seen).toEqual(['snapshot@1', 'mine@2']);
  });

  it('lets views without a snapshot grant resync on a gap', async () => {
    const transport = new FakeTransport({ kind: 'history', windowId: 1, tabId: 3 });
    const resync = vi.fn();
    const client = new ProtocolClient(transport, { kind: 'resync', resync });
    const seen: number[] = [];
    client.on('history.changed', (_p, env) => seen.push(env.seq));
    await client.start();
    expect(transport.sent).toEqual([]); // no window.snapshot from an internal page
    transport.push(7, { type: 'history.changed', payload: {} });
    transport.push(8, { type: 'history.changed', payload: {} });
    transport.push(11, { type: 'history.changed', payload: {} });
    transport.push(12, { type: 'history.changed', payload: {} });
    expect(seen).toEqual([7, 8, 11, 12]);
    expect(resync).toHaveBeenCalledTimes(1);
  });
});

describe('protocol client: omnibox queries', () => {
  it('drops suggestions whose queryId is not the latest for the tab', async () => {
    const transport = new FakeTransport();
    const { client } = await started(transport, 0);
    const got: number[] = [];
    client.on('omnibox.suggestions', (s) => got.push(s.queryId));
    const q1 = client.nextQueryId(1);
    const q2 = client.nextQueryId(1);
    const other = client.nextQueryId(2);
    transport.push(1, { type: 'omnibox.suggestions', payload: { tabId: 1, queryId: q2, items: [] } });
    transport.push(2, { type: 'omnibox.suggestions', payload: { tabId: 1, queryId: q1, items: [] } });
    transport.push(3, { type: 'omnibox.suggestions', payload: { tabId: 2, queryId: other, items: [] } });
    client.cancelQuery(2);
    transport.push(4, { type: 'omnibox.suggestions', payload: { tabId: 2, queryId: other, items: [] } });
    expect(got).toEqual([q2, other]);
    expect(client.stats.staleSuggestions).toBe(2);
  });
});

describe('protocol client on the mock protocol server', () => {
  it('starts from a snapshot of the fixture window and follows its events', async () => {
    const server = createFixtureServer({ fixture: 'default' });
    const client = new ProtocolClient(new MockTransport(server, { kind: 'chrome', windowId: 1 }), { kind: 'snapshot' });
    const snap = await client.start();
    expect(snap?.tabs).toHaveLength(3);
    const created: number[] = [];
    client.on('tab.created', (p) => created.push(p.index));
    const { tabId } = await client.command('tab.create', { windowId: 1 });
    expect(created).toEqual([1]); // after the active first tab
    expect(server.tabIds()).toEqual([snap?.tabs[0]?.tabId, tabId, snap?.tabs[1]?.tabId, snap?.tabs[2]?.tabId]);
  });

  it('recovers from a gap the server introduces', async () => {
    const server = createFixtureServer({ fixture: 'single' });
    const client = new ProtocolClient(new MockTransport(server, { kind: 'chrome', windowId: 1 }), { kind: 'snapshot' });
    await client.start();
    const snapshots: number[] = [];
    client.on('window.snapshot', (s) => snapshots.push(s.seq));
    server.skipSeq(3);
    server.notice('settingsReset');
    await flush();
    await flush();
    expect(client.stats.gaps).toBe(1);
    expect(snapshots).toHaveLength(1);
  });

  it('enforces the grant matrix and the own-window rule like the core', async () => {
    const server = createFixtureServer({ pageUrl: 'vietbrowser://history/' });
    const history = new ProtocolClient(new MockTransport(server, { kind: 'history', windowId: 1, tabId: 1 }), {
      kind: 'resync',
      resync: () => {},
    });
    await expect(history.command('settings.set', { key: 'general.homePage', value: 'https://a.example/', confirmed: false })).rejects.toMatchObject({
      code: 'UNAUTHORIZED',
    });
    await expect(history.command('history.query', { limit: 5 })).resolves.toMatchObject({ entries: expect.any(Array) });
    const chrome = new ProtocolClient(new MockTransport(server, { kind: 'chrome', windowId: 1 }), { kind: 'snapshot' });
    await expect(chrome.command('window.snapshot', { windowId: 2 })).rejects.toMatchObject({ code: 'UNAUTHORIZED', field: 'windowId' });
    const newTab = new ProtocolClient(new MockTransport(server, { kind: 'newTab', windowId: 1, tabId: 1 }), {
      kind: 'resync',
      resync: () => {},
    });
    await expect(newTab.command('settings.get', { keys: ['general.homePage'] })).rejects.toMatchObject({ code: 'UNAUTHORIZED' });
    const subset = await newTab.command('settings.get', { keys: [] });
    expect(subset.settings.map((s) => s.key)).toEqual(['general.language', 'search.defaultEngine']);
  });

  it('rejects an unsupported protocol version', () => {
    const server = createFixtureServer({ fixture: 'single' });
    const r = server.dispatch({ caller: 'chrome', windowId: 1 }, { v: 2, id: 'c-1', type: 'window.snapshot', payload: { windowId: 1 } });
    expect(r).toMatchObject({ ok: false, error: { code: 'UNSUPPORTED_VERSION' } });
  });
});
