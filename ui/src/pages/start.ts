// Shared start-up of the internal pages (settings.html, history.html, newtab.html). Each page is
// its own Vite entry point, served from the internal scheme in Group 5 (zone Z2, design D5).
//
// Internal pages may not request `window.snapshot`; on an event `seq` gap the protocol client
// asks the page model to re-read its own state (`load()`).
import '../styles/base.css';
import { mount, type Component } from 'svelte';
import type { InternalPage } from '../protocol';
import { connect } from '../lib/bootstrap';
import { ProtocolClient } from '../lib/protocol/client';

export interface PageModel {
  /** Reads the page's state from the core (initially and after an event gap). */
  load(): Promise<void>;
}

export async function startPage<M extends PageModel>(
  kind: InternalPage,
  create: (client: ProtocolClient) => M,
  Page: Component<{ model: M }>,
): Promise<void> {
  const target = document.getElementById('app');
  if (!target) throw new Error('missing #app');
  const { transport } = await connect(kind);
  const page: { model?: M } = {};
  const client = new ProtocolClient(transport, { kind: 'resync', resync: () => page.model?.load() });
  const model = create(client);
  page.model = model;
  await client.start();
  await model.load();
  mount(Page, { target, props: { model } });
  document.documentElement.dataset['vbReady'] = 'true';
}

/** The disposition for a link click: Ctrl/Cmd or middle click opens a background tab. */
export function dispositionOf(event: MouseEvent): 'currentTab' | 'newBackgroundTab' | 'newWindow' {
  if (event.shiftKey) return 'newWindow';
  if (event.ctrlKey || event.metaKey || event.button === 1) return 'newBackgroundTab';
  return 'currentTab';
}
