// The UI protocol client (design D7): correlates commands with responses, delivers events in
// `seq` order, recovers from sequence gaps, and drops omnibox suggestions for stale queries.
//
// Sequence rules, per window:
// - An event whose `seq` is the next one is delivered.
// - An event whose `seq` was already seen is a duplicate and is dropped.
// - An event that skips one or more `seq` values is a gap: the client stops delivering, keeps
//   the events that arrive meanwhile, and recovers. The chrome requests `window.snapshot`
//   (its result carries the `seq` of the last event it includes); views that may not request a
//   snapshot (internal pages, design D5) re-read their own state through `resync`.
// - After a snapshot, kept events with a later `seq` are delivered in order; older ones are
//   already part of the snapshot and are dropped.
//
// `omnibox.suggestions` events whose `queryId` is not the latest one this client issued for the
// tab are dropped: their text no longer matches what the user typed.
import type { ErrorCode, TabId, WindowSnapshot } from '../../protocol';
import type { Transport, ViewContext } from './transport';
import {
  PROTOCOL_VERSION,
  type AnyCommandEnvelope,
  type AnyEventEnvelope,
  type CommandType,
  type EventPayload,
  type EventType,
  type PayloadOf,
  type ResultOf,
} from './types';

/** A failed command: the core's error code (the UI picks localized text from it). */
export class ProtocolError extends Error {
  readonly code: ErrorCode;
  readonly field: string | undefined;

  constructor(code: ErrorCode, message: string, field?: string) {
    super(message);
    this.name = 'ProtocolError';
    this.code = code;
    this.field = field;
  }
}

export type GapPolicy =
  /** Request `window.snapshot` (the chrome; granted to Z1 chrome only). */
  | { kind: 'snapshot' }
  /** Re-read the view's own state (internal pages, which may not request a snapshot). */
  | { kind: 'resync'; resync: () => void | Promise<void> };

export interface ClientStats {
  delivered: number;
  duplicates: number;
  gaps: number;
  snapshotsRequested: number;
  staleSuggestions: number;
}

type Handler = (payload: never, envelope: AnyEventEnvelope) => void;

export class ProtocolClient {
  readonly context: ViewContext;
  readonly stats: ClientStats = {
    delivered: 0,
    duplicates: 0,
    gaps: 0,
    snapshotsRequested: 0,
    staleSuggestions: 0,
  };

  private readonly transport: Transport;
  private readonly gap: GapPolicy;
  private nextId = 0;
  private nextQuery = 0;
  private readonly latestQuery = new Map<TabId, number>();
  private readonly handlers = new Map<string, Set<Handler>>();
  private lastSeq: number | null = null;
  private recovering = false;
  private buffer: AnyEventEnvelope[] = [];
  private unsubscribe: (() => void) | null = null;

  constructor(transport: Transport, gap: GapPolicy) {
    this.transport = transport;
    this.context = transport.context;
    this.gap = gap;
  }

  /**
   * Starts receiving events. With the snapshot policy, resolves with the window's state once
   * the initial `window.snapshot` was applied (events that arrive earlier are kept and replayed).
   */
  async start(): Promise<WindowSnapshot | null> {
    if (!this.unsubscribe) {
      this.unsubscribe = this.transport.subscribe((event) => this.receive(event));
    }
    if (this.gap.kind !== 'snapshot') return null;
    this.recovering = true;
    try {
      const snapshot = await this.requestSnapshot();
      this.applySnapshot(snapshot);
      return snapshot;
    } catch (error) {
      this.recovering = false;
      throw error;
    }
  }

  stop(): void {
    this.unsubscribe?.();
    this.unsubscribe = null;
  }

  /** Sends a command; resolves with its result, rejects with a `ProtocolError`. */
  async command<T extends CommandType>(type: T, payload: PayloadOf<T>): Promise<ResultOf<T>> {
    this.nextId += 1;
    const envelope = { v: PROTOCOL_VERSION, id: `c-${this.nextId}`, type, payload } as AnyCommandEnvelope;
    const response = await this.transport.send(envelope);
    if (response.id !== envelope.id) {
      throw new ProtocolError('VALIDATION', `response id ${response.id} does not match ${envelope.id}`);
    }
    if (!response.ok) {
      const error = response.error ?? { code: 'VALIDATION' as const, message: 'failed without an error body' };
      throw new ProtocolError(error.code, error.message, error.field);
    }
    return (response.result ?? null) as ResultOf<T>;
  }

  /**
   * A new omnibox query id for `tabId`. It becomes the tab's latest query: suggestions for any
   * earlier id are dropped from now on.
   */
  nextQueryId(tabId: TabId): number {
    this.nextQuery += 1;
    this.latestQuery.set(tabId, this.nextQuery);
    return this.nextQuery;
  }

  /** Forgets the tab's pending query (the omnibox closed); late suggestions are dropped. */
  cancelQuery(tabId: TabId): void {
    this.latestQuery.set(tabId, 0);
  }

  /** Subscribes to one event type. Returns an unsubscribe function. */
  on<T extends EventType>(
    type: T,
    handler: (payload: EventPayload<T>, envelope: AnyEventEnvelope) => void,
  ): () => void {
    let set = this.handlers.get(type);
    if (!set) {
      set = new Set();
      this.handlers.set(type, set);
    }
    const h = handler as unknown as Handler;
    set.add(h);
    return () => set.delete(h);
  }

  private receive(event: AnyEventEnvelope): void {
    if (event.windowId !== this.context.windowId) return;
    if (event.type === 'window.snapshot') {
      // A snapshot pushed by the core resets the sequence like a requested one.
      this.applySnapshot(event.payload, event.seq);
      return;
    }
    if (this.recovering) {
      this.buffer.push(event);
      return;
    }
    if (this.lastSeq === null) {
      // Views without a snapshot take the first event as the baseline.
      this.lastSeq = event.seq;
      this.deliver(event);
      return;
    }
    if (event.seq <= this.lastSeq) {
      this.stats.duplicates += 1;
      return;
    }
    if (event.seq === this.lastSeq + 1) {
      this.lastSeq = event.seq;
      this.deliver(event);
      return;
    }
    this.stats.gaps += 1;
    if (this.gap.kind === 'snapshot') {
      this.buffer.push(event);
      void this.recoverWithSnapshot();
    } else {
      // The view re-reads its state; the event that revealed the gap is the new baseline.
      this.lastSeq = event.seq;
      this.deliver(event);
      void this.gap.resync();
    }
  }

  private async requestSnapshot(): Promise<WindowSnapshot> {
    this.stats.snapshotsRequested += 1;
    return this.command('window.snapshot', { windowId: this.context.windowId });
  }

  private async recoverWithSnapshot(): Promise<void> {
    if (this.recovering) return;
    this.recovering = true;
    try {
      this.applySnapshot(await this.requestSnapshot());
    } catch {
      // Keep the buffered events; the next event that arrives retries the recovery.
      this.recovering = false;
    }
  }

  private applySnapshot(snapshot: WindowSnapshot, envelopeSeq?: number): void {
    this.lastSeq = Math.max(snapshot.seq, envelopeSeq ?? 0);
    this.recovering = false;
    this.deliver({
      v: PROTOCOL_VERSION,
      windowId: snapshot.windowId,
      seq: this.lastSeq,
      type: 'window.snapshot',
      payload: snapshot,
    });
    const pending = this.buffer.sort((a, b) => a.seq - b.seq);
    this.buffer = [];
    for (const event of pending) this.receive(event);
  }

  private deliver(event: AnyEventEnvelope): void {
    if (event.type === 'omnibox.suggestions') {
      const latest = this.latestQuery.get(event.payload.tabId);
      if (latest !== event.payload.queryId) {
        this.stats.staleSuggestions += 1;
        return;
      }
    }
    this.stats.delivered += 1;
    for (const handler of this.handlers.get(event.type) ?? []) {
      (handler as (payload: unknown, envelope: AnyEventEnvelope) => void)(event.payload, event);
    }
  }
}
