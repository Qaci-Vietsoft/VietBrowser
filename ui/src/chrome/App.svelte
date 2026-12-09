<script lang="ts">
  // The browser chrome of one window (browser-shell: browser chrome layout): tab strip,
  // navigation controls, omnibox with the security, permission and pop-up indicators, and the
  // menu. It reports the space it takes as content insets (`layout.setContentInsets`), so the
  // core sizes the native content view below it (design D2), and again whenever its size
  // changes (window resize, text size, notices, fullscreen).
  //
  // F6 and Shift+F6 cycle focus between the toolbar, the tab strip and the web content
  // (accessibility: keyboard operability).
  import type { Component } from 'svelte';
  import { tick, untrack } from 'svelte';
  import { t } from '../lib/i18n';
  import Icon from '../lib/ui/Icon.svelte';
  import ContentSurfaces from './content/ContentSurfaces.svelte';
  import FullscreenNotice from './FullscreenNotice.svelte';
  import MenuButton from './MenuButton.svelte';
  import Notices from './Notices.svelte';
  import Omnibox from './Omnibox.svelte';
  import PermissionIndicator from './PermissionIndicator.svelte';
  import PopupBlockedIndicator from './PopupBlockedIndicator.svelte';
  import SecurityIndicator from './SecurityIndicator.svelte';
  import { matchShortcut } from './shortcuts';
  import type { ChromeState } from './state.svelte';
  import TabStrip from './TabStrip.svelte';

  let { chrome, contentView }: { chrome: ChromeState; contentView?: Component<{ windowId: number }> | undefined } = $props();

  let header: HTMLElement | undefined = $state();
  let content: HTMLElement | undefined = $state();
  let tabStrip: TabStrip | undefined = $state();
  let lastInsets = '';

  let tab = $derived(chrome.active);
  let loading = $derived(tab?.load === 'loading');
  const ContentView = $derived(contentView);

  // ---------------------------------------------------------------------------------------------
  // Content insets

  function reportInsets() {
    if (!header || chrome.closing) return;
    const top = chrome.fullscreen ? 0 : Math.max(0, header.getBoundingClientRect().bottom);
    const insets = { windowId: chrome.windowId, top, right: 0, bottom: 0, left: 0, scale: window.devicePixelRatio || 1 };
    const key = JSON.stringify(insets);
    if (key === lastInsets) return;
    lastInsets = key;
    void chrome.client.command('layout.setContentInsets', insets).catch(() => {
      lastInsets = '';
    });
  }

  $effect(() => {
    if (!header) return;
    const observer = new ResizeObserver(() => reportInsets());
    observer.observe(header);
    const onresize = () => reportInsets();
    window.addEventListener('resize', onresize);
    let dpr = window.matchMedia(`(resolution: ${window.devicePixelRatio}dppx)`);
    const ondpr = () => {
      reportInsets();
      dpr.removeEventListener('change', ondpr);
      dpr = window.matchMedia(`(resolution: ${window.devicePixelRatio}dppx)`);
      dpr.addEventListener('change', ondpr);
    };
    dpr.addEventListener('change', ondpr);
    reportInsets();
    return () => {
      observer.disconnect();
      window.removeEventListener('resize', onresize);
      dpr.removeEventListener('change', ondpr);
    };
  });

  $effect(() => {
    void chrome.fullscreen;
    untrack(() => void tick().then(reportInsets));
  });

  // ---------------------------------------------------------------------------------------------
  // Focus regions (F6)

  type Region = 'toolbar' | 'tabStrip' | 'content';
  const REGIONS: Region[] = ['toolbar', 'tabStrip', 'content'];

  function currentRegion(): Region {
    const el = document.activeElement;
    if (el?.closest('[role="tablist"]') || el?.closest('.tab-strip')) return 'tabStrip';
    if (el?.closest('[data-region="toolbar"]')) return 'toolbar';
    return 'content';
  }

  function focusOmnibox(selectAll: boolean) {
    chrome.requestFocus('omnibox', selectAll);
  }

  function focusContentRegion() {
    // A browser-owned surface over the content (dialog, error page, interstitial) takes focus in
    // the chrome document; otherwise the core moves focus into the native content view.
    const surface = content?.querySelector<HTMLElement>('[role="dialog"]') ?? content?.querySelector<HTMLElement>('section');
    if (surface) {
      const target = surface.querySelector<HTMLElement>('button, input, [href]') ?? surface;
      if (target === surface && !surface.hasAttribute('tabindex')) surface.setAttribute('tabindex', '-1');
      target.focus();
      return;
    }
    (document.activeElement as HTMLElement | null)?.blur();
    void chrome.focusContent();
  }

  function focusRegion(region: Region) {
    if (region === 'toolbar') focusOmnibox(true);
    else if (region === 'tabStrip') tabStrip?.focusActive();
    else focusContentRegion();
  }

  function cycleRegion(delta: number) {
    const i = REGIONS.indexOf(currentRegion());
    const next = REGIONS[(i + delta + REGIONS.length) % REGIONS.length] ?? 'toolbar';
    focusRegion(next);
  }

  // Focus handed back by the core (F6 or Ctrl+L pressed in web content).
  $effect(() => {
    const r = chrome.focusRequest;
    if (r?.region === 'tabStrip') untrack(() => tabStrip?.focusActive());
  });

  // ---------------------------------------------------------------------------------------------
  // Shortcuts

  function onkeydown(event: KeyboardEvent) {
    if (event.defaultPrevented) return;
    const s = matchShortcut(event);
    if (!s) return;
    if (s.action === 'stop' && !chrome.fullscreen && !loading) return;
    event.preventDefault();
    switch (s.action) {
      case 'newTab':
        void chrome.newTab();
        break;
      case 'closeTab':
        void chrome.closeTab(chrome.activeTabId);
        break;
      case 'reopenClosedTab':
        void chrome.reopenClosed();
        break;
      case 'nextTab':
        void chrome.cycleTab(1);
        break;
      case 'previousTab':
        void chrome.cycleTab(-1);
        break;
      case 'selectTab':
        void chrome.selectTabAt(s.index);
        break;
      case 'lastTab':
        void chrome.selectTabAt(-1);
        break;
      case 'newWindow':
        void chrome.newWindow();
        break;
      case 'focusOmnibox':
        focusOmnibox(true);
        break;
      case 'reload':
        void chrome.reload(false);
        break;
      case 'hardReload':
        void chrome.reload(true);
        break;
      case 'back':
        void chrome.back();
        break;
      case 'forward':
        void chrome.forward();
        break;
      case 'stop':
        if (chrome.fullscreen) void chrome.exitFullscreen();
        else void chrome.stop();
        break;
      case 'nextRegion':
        cycleRegion(1);
        break;
      case 'previousRegion':
        cycleRegion(-1);
        break;
    }
  }
</script>

<svelte:window {onkeydown} />

<div class="chrome" class:fullscreen={chrome.fullscreen} data-testid="chrome">
  <header bind:this={header} class="chrome-header" data-testid="chrome-header">
    <TabStrip bind:this={tabStrip} {chrome} />
    <div class="toolbar" role="toolbar" aria-label={t('chrome-toolbar.aria-label')} data-region="toolbar" data-testid="toolbar">
      <button
        type="button"
        class="vb-icon-button"
        aria-label={t('nav-back')}
        title={t('nav-back')}
        disabled={!tab?.canBack}
        data-testid="nav-back"
        onclick={() => chrome.back()}
      >
        <Icon name="back" />
      </button>
      <button
        type="button"
        class="vb-icon-button"
        aria-label={t('nav-forward')}
        title={t('nav-forward')}
        disabled={!tab?.canForward}
        data-testid="nav-forward"
        onclick={() => chrome.forward()}
      >
        <Icon name="forward" />
      </button>
      {#if loading}
        <button
          type="button"
          class="vb-icon-button"
          aria-label={t('nav-stop')}
          title={t('nav-stop')}
          data-testid="nav-stop"
          onclick={() => chrome.stop()}
        >
          <Icon name="stop" />
        </button>
      {:else}
        <button
          type="button"
          class="vb-icon-button"
          aria-label={t('nav-reload')}
          title={t('nav-reload')}
          data-testid="nav-reload"
          onclick={(e) => chrome.reload(e.shiftKey || e.ctrlKey)}
        >
          <Icon name="reload" />
        </button>
      {/if}
      <button
        type="button"
        class="vb-icon-button"
        aria-label={t('nav-home')}
        title={t('nav-home')}
        data-testid="nav-home"
        onclick={() => chrome.home()}
      >
        <Icon name="home" />
      </button>
      <div class="omnibox-frame" data-testid="omnibox-frame">
        <SecurityIndicator {chrome} />
        <Omnibox {chrome} />
        <PermissionIndicator {chrome} />
        <PopupBlockedIndicator {chrome} />
      </div>
      <MenuButton {chrome} />
    </div>
    {#if loading}
      <div class="progress" aria-hidden="true" data-testid="progress">
        <div class="progress-bar" style:width="{Math.round((tab?.progress ?? 0.1) * 100)}%"></div>
      </div>
    {/if}
    <Notices {chrome} />
  </header>
  <main bind:this={content} id="content-area" class="content-area" aria-label={t('content-area.aria-label')} data-testid="content-area">
    <ContentSurfaces {chrome} />
  </main>
  <FullscreenNotice {chrome} />
  <div class="sr-only" aria-live="polite" data-testid="announcer">{chrome.announcement}</div>
</div>
{#if ContentView}
  <ContentView windowId={chrome.windowId} />
{/if}

<style>
  .chrome {
    display: flex;
    flex-direction: column;
    height: 100vh;
    height: 100dvh;
  }
  .chrome-header {
    position: relative;
    z-index: 20;
    flex: none;
    background: var(--vb-toolbar-bg);
    border-bottom: 1px solid var(--vb-divider);
  }
  .chrome.fullscreen .chrome-header {
    display: none;
  }
  .toolbar {
    display: flex;
    align-items: center;
    gap: 0.25rem;
    padding: 0.375rem 0.5rem;
    background: var(--vb-toolbar-bg);
  }
  .omnibox-frame {
    position: relative;
    display: flex;
    align-items: center;
    gap: 0.25rem;
    flex: 1 1 auto;
    min-width: 0;
    margin: 0 0.25rem;
    padding: 0 0.25rem;
    border: 1px solid transparent;
    border-radius: 1.25rem;
    background: var(--vb-field-bg);
  }
  .omnibox-frame:focus-within {
    border-color: var(--vb-focus);
    background: var(--vb-page-bg);
    box-shadow: 0 0 0 1px var(--vb-focus);
  }
  .progress {
    position: absolute;
    left: 0;
    right: 0;
    bottom: -1px;
    height: 0.1875rem;
  }
  .progress-bar {
    height: 100%;
    background: var(--vb-accent);
  }
  .content-area {
    position: relative;
    z-index: 1;
    flex: 1 1 auto;
    min-height: 0;
  }
  .content-area :global(.content-page) {
    position: absolute;
    inset: 0;
    overflow: auto;
    background: var(--vb-page-bg);
    color: var(--vb-text);
  }
  .content-area :global(.content-page-body) {
    max-width: 40rem;
    margin: 0 auto;
    padding: 3rem 1.5rem;
  }
  .content-area :global(.content-page h1) {
    font-size: 1.5rem;
    margin: 0.75rem 0;
    overflow-wrap: anywhere;
  }
  .content-area :global(.content-page p) {
    overflow-wrap: anywhere;
  }
  .content-area :global(.content-page.danger .big-icon) {
    color: var(--vb-danger);
  }
  .content-area :global(.big-icon) {
    display: inline-flex;
    font-size: 2.5rem;
    color: var(--vb-text-muted);
  }
  .content-area :global(.code) {
    color: var(--vb-text-muted);
    font-size: 0.875rem;
  }
  .content-area :global(.vb-actions.start) {
    justify-content: flex-start;
  }
  .content-area :global(.dialog-layer) {
    position: absolute;
    inset: 0;
    display: flex;
    justify-content: center;
    align-items: flex-start;
    padding-top: 2rem;
    background: rgb(0 0 0 / 30%);
    overflow: auto;
  }
  @media (forced-colors: active) {
    .omnibox-frame {
      border-color: ButtonText;
    }
    .omnibox-frame:focus-within {
      border-color: Highlight;
      box-shadow: none;
      outline: 2px solid Highlight;
    }
    .progress-bar {
      background: Highlight;
    }
  }
</style>
