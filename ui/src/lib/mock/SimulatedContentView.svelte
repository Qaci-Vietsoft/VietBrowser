<script lang="ts">
  // Stand-in for the native content view of the active tab (mock build only). In the real app
  // the engine host places a native web view over the content area, sized from the insets the
  // chrome reports with `layout.setContentInsets` (design D2). This element is positioned the
  // same way, from the insets the mock server received, so tests can check that the content area
  // fills the window below the chrome. Shortcuts the core intercepts in content (F6, Shift+F6,
  // Ctrl+L) are forwarded to the mock server, which hands focus back to the chrome.
  import { onMount } from 'svelte';
  import type { ContentInsets } from '../../protocol';
  import { t } from '../i18n';
  import { currentServer } from './current';

  let { windowId }: { windowId: number } = $props();
  const server = currentServer();

  let insets = $state<ContentInsets | null>(null);
  let title = $state('');
  let url = $state('');
  let element: HTMLElement | undefined = $state();

  function refresh() {
    const tab = server.tab(server.activeTabId(windowId));
    title = tab?.title ?? '';
    url = tab?.url ?? '';
  }

  function onkeydown(event: KeyboardEvent) {
    const key = event.key.toLowerCase();
    if (event.key === 'F6') {
      event.preventDefault();
      // Like F6 in the chrome: the toolbar region focuses the omnibox with its text selected.
      server.contentShortcut(windowId, event.shiftKey ? 'tabStrip' : 'toolbar', !event.shiftKey);
    } else if ((event.ctrlKey && key === 'l') || (event.altKey && key === 'd')) {
      event.preventDefault();
      server.contentShortcut(windowId, 'omnibox', true);
    }
  }

  onMount(() => {
    insets = server.insets(windowId);
    refresh();
    const stops = [
      server.onInsets((i) => {
        if (i.windowId === windowId) insets = { ...i };
      }),
      server.onContentFocus((id) => {
        if (id === windowId) element?.focus();
      }),
      server.subscribe(windowId, () => queueMicrotask(refresh)),
    ];
    return () => stops.forEach((stop) => stop());
  });

  // Attached here rather than in markup: this element stands for a native view, not a widget.
  $effect(() => {
    const el = element;
    if (!el) return;
    el.addEventListener('keydown', onkeydown);
    return () => el.removeEventListener('keydown', onkeydown);
  });
</script>

{#if insets}
  <section
    bind:this={element}
    class="simulated-content"
    data-testid="simulated-content"
    aria-label={t('content-area.aria-label')}
    tabindex="-1"
    style:top="{insets.top}px"
    style:right="{insets.right}px"
    style:bottom="{insets.bottom}px"
    style:left="{insets.left}px"
  >
    <h1 class="page-title">{title}</h1>
    <p class="page-url">{url}</p>
  </section>
{/if}

<style>
  .simulated-content {
    position: fixed;
    z-index: 0;
    box-sizing: border-box;
    padding: 2rem;
    overflow: auto;
    background: var(--vb-page-bg);
    color: var(--vb-text);
  }
  .simulated-content:focus-visible {
    outline: 3px solid var(--vb-focus);
    outline-offset: -3px;
  }
  .page-title {
    font-size: 1.5rem;
    margin: 0 0 0.5rem;
  }
  .page-url {
    margin: 0;
    overflow-wrap: anywhere;
  }
</style>
