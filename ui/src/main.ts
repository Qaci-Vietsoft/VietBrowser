// Entry point of the browser chrome (index.html). Connects to the core, applies the window's
// snapshot, then mounts the chrome. Internal pages have their own entry points
// (settings.html, history.html, newtab.html; see docs/architecture/chrome-ui.md).
import './styles/base.css';
import { mount } from 'svelte';
import App from './chrome/App.svelte';
import { ChromeState } from './chrome/state.svelte';
import { connect } from './lib/bootstrap';
import { ProtocolClient } from './lib/protocol/client';

async function main(): Promise<void> {
  const target = document.getElementById('app');
  if (!target) throw new Error('missing #app');
  const { transport, contentView } = await connect('chrome');
  const client = new ProtocolClient(transport, { kind: 'snapshot' });
  // The state subscribes first: the initial snapshot and the events after it reach it in order.
  const state = new ChromeState(client);
  await client.start();
  await state.loadSettings();
  mount(App, { target, props: { chrome: state, contentView } });
  document.documentElement.dataset['vbReady'] = 'true';
}

void main();
