// A transport to the in-page mock protocol server. Messages are serialized to JSON and back in
// both directions, as they would be over Tauri IPC or an engine message channel, so that nothing
// that cannot cross a real transport is passed by reference. Events and responses are delivered
// asynchronously and in the order the server produced them.
import type { Transport, ViewContext } from '../protocol/transport';
import type { AnyCommandEnvelope, AnyEventEnvelope, Response } from '../protocol/types';
import type { Caller } from './grants';
import type { MockServer } from './server';

const CALLER: Record<ViewContext['kind'], Caller> = {
  chrome: 'chrome',
  settings: 'settings',
  history: 'history',
  newTab: 'newTab',
};

function clone<T>(value: T): T {
  return JSON.parse(JSON.stringify(value)) as T;
}

export class MockTransport implements Transport {
  readonly context: ViewContext;
  private readonly server: MockServer;
  private readonly caller: Caller;

  constructor(server: MockServer, context: ViewContext, caller?: Caller) {
    this.server = server;
    this.context = context;
    this.caller = caller ?? CALLER[context.kind];
  }

  send(envelope: AnyCommandEnvelope): Promise<Response> {
    const wire = clone(envelope);
    return new Promise((resolve) => {
      queueMicrotask(() => {
        resolve(clone(this.server.dispatch({ caller: this.caller, windowId: this.context.windowId }, wire)));
      });
    });
  }

  subscribe(listener: (event: AnyEventEnvelope) => void): () => void {
    return this.server.subscribe(this.context.windowId, (event) => {
      const wire = clone(event);
      queueMicrotask(() => listener(wire));
    });
  }
}
