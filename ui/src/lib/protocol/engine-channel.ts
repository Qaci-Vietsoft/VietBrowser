// The transport of internal pages and overlays on Linux (design D7): the per-view engine channel.
//
// These views are WebKitGTK views of the chrome environment that the engine adapter creates; Tauri
// does not know them, so they have no Tauri IPC. The adapter registers a script message handler,
// `vbView`, on these views only (never on content views). Messages are strings:
//
// - page -> shell: `window.webkit.messageHandlers.vbView.postMessage(text)`. The first is
//   `{"vbChannel":"hello"}`; every other one is a command envelope.
// - shell -> page: the adapter calls `window.__vbView.receive(text)` with
//   `{"kind":"context","context":{windowId,tabId}|null}` (the answer to hello),
//   `{"kind":"response","response":...}` (one per command, in command order) or
//   `{"kind":"event","event":...}` (every event of the page's window).
//
// The shell derives the caller from the view that delivered the message, never from its text
// (design D5); the context it sends back only tells the page where it lives (UI-local).
import type { TabId, WindowId } from '../../protocol';
import type { Transport, ViewContext } from './transport';
import type { AnyCommandEnvelope, AnyEventEnvelope, Response } from './types';

/** The script message handler the engine adapter registers on internal-page and overlay views. */
export const VIEW_CHANNEL_HANDLER = 'vbView';
/** The page object the adapter hands messages to. */
export const VIEW_CHANNEL_RECEIVER = '__vbView';

interface MessageHandler {
  postMessage(message: string): void;
}

type Incoming =
  | { kind: 'context'; context: { windowId: WindowId; tabId?: TabId } | null }
  | { kind: 'response'; response: Response }
  | { kind: 'event'; event: AnyEventEnvelope };

/** The channel's message handler in this document, when it is an internal page or overlay view. */
export function channelHandler(scope: object = globalThis): MessageHandler | null {
  const handlers = (scope as { webkit?: { messageHandlers?: Record<string, MessageHandler | undefined> } }).webkit
    ?.messageHandlers;
  const handler = handlers?.[VIEW_CHANNEL_HANDLER];
  return handler && typeof handler.postMessage === 'function' ? handler : null;
}

export class EngineChannelTransport implements Transport {
  readonly context: ViewContext;
  private readonly handler: MessageHandler;
  private readonly listeners = new Set<(event: AnyEventEnvelope) => void>();
  /** Commands waiting for their response, oldest first (responses come in command order). */
  private readonly pending: ((response: Response) => void)[] = [];

  private constructor(handler: MessageHandler, context: ViewContext) {
    this.handler = handler;
    this.context = context;
  }

  /**
   * Connects an internal page or overlay of kind `kind`: installs the receiver, says hello and
   * waits for the view's context. Rejects when the shell does not know this view.
   */
  static connect(
    kind: ViewContext['kind'],
    scope: object = globalThis,
    handler: MessageHandler | null = channelHandler(scope),
  ): Promise<EngineChannelTransport> {
    if (!handler) return Promise.reject(new Error('not an engine view: the channel handler is missing'));
    const channel = handler;
    return new Promise((resolve, reject) => {
      let transport: EngineChannelTransport | null = null;
      const receive = (text: unknown): void => {
        let message: Incoming;
        try {
          message = JSON.parse(String(text)) as Incoming;
        } catch {
          return;
        }
        if (message.kind === 'context') {
          if (transport) return;
          if (!message.context) {
            reject(new Error('the shell does not know this view'));
            return;
          }
          const context: ViewContext = { kind, windowId: message.context.windowId };
          if (message.context.tabId !== undefined) context.tabId = message.context.tabId;
          transport = new EngineChannelTransport(channel, context);
          resolve(transport);
        } else if (message.kind === 'response') {
          transport?.pending.shift()?.(message.response);
        } else if (message.kind === 'event') {
          transport?.deliver(message.event);
        }
      };
      Object.defineProperty(scope, VIEW_CHANNEL_RECEIVER, {
        value: Object.freeze({ receive }),
        writable: false,
        configurable: false,
        enumerable: false,
      });
      channel.postMessage(JSON.stringify({ vbChannel: 'hello' }));
    });
  }

  private deliver(event: AnyEventEnvelope): void {
    for (const listener of [...this.listeners]) listener(event);
  }

  send(envelope: AnyCommandEnvelope): Promise<Response> {
    return new Promise((resolve) => {
      this.pending.push(resolve);
      this.handler.postMessage(JSON.stringify(envelope));
    });
  }

  subscribe(listener: (event: AnyEventEnvelope) => void): () => void {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  }
}
