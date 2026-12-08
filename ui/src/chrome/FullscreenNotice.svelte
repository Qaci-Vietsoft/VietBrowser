<script lang="ts" module>
  /** How long the notice stays, in milliseconds (at least three seconds, per the spec). */
  export const NOTICE_MS = 4000;
</script>

<script lang="ts">
  // Browser-owned fullscreen notice (browser-shell: fullscreen exit affordance): names the
  // page's origin and the exit key, and stays for at least three seconds (four here). Escape
  // leaves fullscreen (handled by the chrome's shortcuts and, in content, by the core).
  import { t } from '../lib/i18n';
  import type { ChromeState } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let visible = $state(false);

  $effect(() => {
    const notice = chrome.fullscreenNotice;
    if (!notice) {
      visible = false;
      return;
    }
    visible = true;
    const timer = setTimeout(() => (visible = false), NOTICE_MS);
    return () => clearTimeout(timer);
  });
</script>

{#if visible && chrome.fullscreenNotice}
  <div class="fullscreen-notice vb-surface" role="status" data-testid="fullscreen-notice">
    {t('fullscreen-notice', { origin: chrome.fullscreenNotice.origin, key: t('fullscreen-key-escape') })}
  </div>
{/if}

<style>
  .fullscreen-notice {
    position: fixed;
    z-index: 50;
    top: 1.5rem;
    left: 50%;
    transform: translateX(-50%);
    max-width: calc(100vw - 2rem);
    padding: 0.75rem 1.25rem;
    pointer-events: none;
    background: #202124;
    color: #ffffff;
    overflow-wrap: anywhere;
  }
  @media (forced-colors: active) {
    .fullscreen-notice {
      background: Canvas;
      color: CanvasText;
    }
  }
</style>
