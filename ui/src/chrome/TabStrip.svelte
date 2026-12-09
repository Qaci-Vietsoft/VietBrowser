<script lang="ts">
  // The tab strip (tab-management: reorder tabs; accessibility: keyboard operability, assistive
  // technology exposure).
  //
  // - ARIA tabs: `tablist` > `tab` with `aria-selected`; one tab is in the Tab order (roving
  //   tabindex). Arrow keys, Home and End move focus; Enter or Space activates; Delete closes;
  //   Ctrl+Shift+Left/Right moves the focused tab (announced in a live region).
  // - Each tab's name is its title (always rendered as text); loading or failure is its
  //   description, and `aria-busy` marks a loading tab.
  // - Drag a tab with the pointer to reorder it; dragging never activates it. The close glyph is
  //   a pointer shortcut only (a button inside a tab would be nested interactive content); the
  //   keyboard closes with Delete or Ctrl+W.
  import { tick } from 'svelte';
  import { t } from '../lib/i18n';
  import { hostOf } from '../lib/url-display';
  import Icon from '../lib/ui/Icon.svelte';
  import type { ChromeState, TabUi } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let list: HTMLElement | undefined = $state();
  let focusedTabId = $state<number | null>(null);
  let drag = $state<{ tabId: number; pointerId: number; startX: number; offset: number; dragging: boolean; target: number } | null>(null);
  let suppressClick = false;

  let tabbable = $derived(
    focusedTabId !== null && chrome.tabs.some((x) => x.tabId === focusedTabId) ? focusedTabId : chrome.activeTabId,
  );

  export function focusActive() {
    focusTab(chrome.activeTabId);
  }

  function titleOf(tab: TabUi): string {
    return tab.title || hostOf(tab.url) || t('tab-untitled');
  }

  function stateText(tab: TabUi): string {
    if (tab.load === 'loading') return t('tab-loading');
    if (tab.load === 'crashed') return t('tab-crashed');
    if (tab.load === 'unresponsive') return t('tab-unresponsive');
    return '';
  }

  function focusTab(tabId: number | undefined) {
    if (tabId === undefined) return;
    focusedTabId = tabId;
    void tick().then(() => list?.querySelector<HTMLElement>(`#tab-${tabId}`)?.focus());
  }

  function indexOf(tabId: number) {
    return chrome.tabs.findIndex((x) => x.tabId === tabId);
  }

  async function moveBy(tabId: number, delta: number) {
    const from = indexOf(tabId);
    const to = from + delta;
    if (from < 0 || to < 0 || to >= chrome.tabs.length) return;
    await chrome.move(tabId, to);
    chrome.announcement = t('tab-moved', { position: to + 1, total: chrome.tabs.length });
    focusTab(tabId);
  }

  async function close(tabId: number) {
    const i = indexOf(tabId);
    await chrome.closeTab(tabId);
    const next = chrome.tabs[Math.min(i, chrome.tabs.length - 1)];
    if (document.activeElement?.closest('[role="tablist"]') || !document.activeElement || document.activeElement === document.body) {
      focusTab(next?.tabId);
    }
  }

  function onkeydown(event: KeyboardEvent) {
    const el = (event.target as Element).closest<HTMLElement>('[role="tab"]');
    if (!el) return;
    const tabId = Number(el.dataset.tabId);
    const i = indexOf(tabId);
    const n = chrome.tabs.length;
    const ctrlShift = event.ctrlKey && event.shiftKey;
    switch (event.key) {
      case 'ArrowRight':
      case 'ArrowLeft': {
        event.preventDefault();
        const delta = event.key === 'ArrowRight' ? 1 : -1;
        if (ctrlShift) void moveBy(tabId, delta);
        else focusTab(chrome.tabs[(i + delta + n) % n]?.tabId);
        break;
      }
      case 'Home':
        event.preventDefault();
        focusTab(chrome.tabs[0]?.tabId);
        break;
      case 'End':
        event.preventDefault();
        focusTab(chrome.tabs[n - 1]?.tabId);
        break;
      case 'Enter':
      case ' ':
        event.preventDefault();
        void chrome.activate(tabId);
        break;
      case 'Delete':
        event.preventDefault();
        void close(tabId);
        break;
    }
  }

  function onpointerdown(event: PointerEvent, tab: TabUi) {
    if (event.button !== 0 || (event.target as Element).closest('[data-action="close"]')) return;
    drag = { tabId: tab.tabId, pointerId: event.pointerId, startX: event.clientX, offset: 0, dragging: false, target: indexOf(tab.tabId) };
    (event.currentTarget as HTMLElement).setPointerCapture?.(event.pointerId);
  }

  function onpointermove(event: PointerEvent) {
    if (!drag || event.pointerId !== drag.pointerId) return;
    const dx = event.clientX - drag.startX;
    if (!drag.dragging && Math.abs(dx) < 6) return;
    drag.dragging = true;
    drag.offset = dx;
    // The new index is the number of other tabs whose center is left of the pointer.
    let target = 0;
    for (const el of list?.querySelectorAll<HTMLElement>('[role="tab"]') ?? []) {
      if (Number(el.dataset.tabId) === drag.tabId) continue;
      const r = el.getBoundingClientRect();
      if (r.left + r.width / 2 < event.clientX) target += 1;
    }
    drag.target = target;
  }

  function onpointerup(event: PointerEvent) {
    if (!drag || event.pointerId !== drag.pointerId) return;
    const d = drag;
    drag = null;
    if (!d.dragging) return;
    suppressClick = true;
    setTimeout(() => (suppressClick = false), 0);
    if (d.target !== indexOf(d.tabId)) void chrome.move(d.tabId, d.target);
  }

  function dragTransform(tabId: number): string | undefined {
    return drag?.dragging && drag.tabId === tabId ? `translateX(${drag.offset}px)` : undefined;
  }

  function onclick(event: MouseEvent, tab: TabUi) {
    if (suppressClick) return;
    if ((event.target as Element).closest('[data-action="close"]')) {
      event.stopPropagation();
      void close(tab.tabId);
      return;
    }
    focusedTabId = tab.tabId;
    void chrome.activate(tab.tabId);
  }

  function onauxclick(event: MouseEvent, tab: TabUi) {
    if (event.button === 1) {
      event.preventDefault();
      void close(tab.tabId);
    }
  }
</script>

<div class="tab-strip">
  <div bind:this={list} class="tabs" role="tablist" aria-label={t('tab-strip.aria-label')} tabindex="-1">
    {#each chrome.tabs as tab (tab.tabId)}
      {@const active = tab.tabId === chrome.activeTabId}
      {@const status = stateText(tab)}
      <div
        id="tab-{tab.tabId}"
        role="tab"
        class="tab"
        class:active
        class:dragging={drag?.dragging && drag.tabId === tab.tabId}
        data-tab-id={tab.tabId}
        data-testid="tab"
        aria-selected={active}
        aria-controls="content-area"
        aria-busy={tab.load === 'loading'}
        aria-describedby={status ? `tab-${tab.tabId}-status` : undefined}
        aria-keyshortcuts="Delete Control+Shift+ArrowLeft Control+Shift+ArrowRight"
        tabindex={tab.tabId === tabbable ? 0 : -1}
        title={titleOf(tab)}
        style:transform={dragTransform(tab.tabId)}
        onpointerdown={(e) => onpointerdown(e, tab)}
        {onpointermove}
        {onpointerup}
        onpointercancel={() => (drag = null)}
        onclick={(e) => onclick(e, tab)}
        onauxclick={(e) => onauxclick(e, tab)}
        onfocus={() => (focusedTabId = tab.tabId)}
        {onkeydown}
      >
        {#if tab.load === 'loading'}
          <span class="spinner" aria-hidden="true"></span>
        {:else if tab.load === 'crashed' || tab.load === 'unresponsive' || tab.load === 'failed'}
          <Icon name="warning" />
        {:else if tab.kind.kind === 'internal'}
          <Icon name="page" />
        {:else}
          <Icon name="globe" />
        {/if}
        <span class="tab-title" data-testid="tab-title">{titleOf(tab)}</span>
        <span class="tab-close" data-action="close" aria-hidden="true" title={t('tab-close')}><Icon name="close" /></span>
      </div>
    {/each}
  </div>
  <button type="button" class="vb-icon-button new-tab" aria-label={t('tab-new')} title={t('tab-new')} onclick={() => chrome.newTab()}>
    <Icon name="plus" />
  </button>
  <div hidden>
    {#each chrome.tabs as tab (tab.tabId)}
      {#if stateText(tab)}<span id="tab-{tab.tabId}-status">{stateText(tab)}</span>{/if}
    {/each}
  </div>
</div>

<style>
  .tab-strip {
    display: flex;
    align-items: flex-end;
    gap: 0.25rem;
    padding: 0.375rem 0.5rem 0;
    background: var(--vb-chrome-bg);
    min-width: 0;
  }
  .tabs {
    display: flex;
    align-items: flex-end;
    gap: 1px;
    min-width: 0;
    overflow-x: auto;
    scrollbar-width: thin;
  }
  .tabs:focus-visible {
    outline-offset: -0.1875rem;
  }
  .tab {
    position: relative;
    display: flex;
    align-items: center;
    gap: 0.5rem;
    flex: 0 1 15em;
    min-width: 7em;
    min-height: 2.25rem;
    padding: 0.375rem 0.5rem 0.375rem 0.75rem;
    border-radius: 0.5rem 0.5rem 0 0;
    color: var(--vb-text);
    font-size: 0.875rem;
    user-select: none;
    cursor: default;
    touch-action: none;
  }
  .tab:hover {
    background: rgb(255 255 255 / 45%);
  }
  .tab.active {
    background: var(--vb-toolbar-bg);
  }
  .tab.dragging {
    z-index: 1;
    box-shadow: var(--vb-shadow);
  }
  .tab:focus-visible {
    outline-offset: -0.1875rem;
  }
  .tab-title {
    flex: 1;
    min-width: 0;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .tab-close {
    display: inline-flex;
    padding: 0.125rem;
    border-radius: 50%;
    cursor: pointer;
  }
  .tab-close:hover {
    background: var(--vb-active);
  }
  .spinner {
    width: 1.25em;
    height: 1.25em;
    flex: none;
    border: 0.15em solid var(--vb-divider);
    border-top-color: var(--vb-accent);
    border-radius: 50%;
    animation: spin 0.8s linear infinite;
  }
  @keyframes spin {
    to {
      transform: rotate(360deg);
    }
  }
  .new-tab {
    margin-bottom: 0.125rem;
  }
  @media (forced-colors: active) {
    .tab {
      border: 1px solid transparent;
    }
    .tab.active {
      border-color: CanvasText;
      border-bottom: 0.25rem solid Highlight;
    }
    .spinner {
      border-color: CanvasText;
      border-top-color: Highlight;
    }
  }
</style>
