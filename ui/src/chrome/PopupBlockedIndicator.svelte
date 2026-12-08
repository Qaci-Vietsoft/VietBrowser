<script lang="ts">
  // The blocked pop-up indicator (tab-management: popup without user gesture). The core decides
  // to block and sets `popupBlocked` for the tab; the chrome only shows it.
  import { t } from '../lib/i18n';
  import Icon from '../lib/ui/Icon.svelte';
  import Popover from './Popover.svelte';
  import type { ChromeState } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let open = $state(false);
  let button: HTMLButtonElement | undefined = $state();
  let blocked = $derived(chrome.active?.popupBlocked ?? false);

  $effect(() => {
    void chrome.activeTabId;
    if (!blocked) open = false;
  });
</script>

{#if blocked}
  <div class="indicator-wrap">
    <button
      bind:this={button}
      type="button"
      class="vb-icon-button indicator"
      aria-label={t('popup-blocked')}
      aria-haspopup="dialog"
      aria-expanded={open}
      data-testid="popup-indicator"
      onclick={() => (open = !open)}
    >
      <Icon name="popup" />
    </button>
    <Popover bind:open align="end" labelledby="popup-popover-title" anchor={button} testid="popup-popover" onclose={() => button?.focus()}>
      <h2 id="popup-popover-title" class="title">{t('popup-blocked')}</h2>
      <p class="description">{t('popup-blocked.description')}</p>
    </Popover>
  </div>
{/if}

<style>
  .indicator-wrap {
    position: relative;
    display: flex;
  }
  .indicator {
    min-width: 2rem;
    min-height: 2rem;
    padding: 0.25rem;
    color: var(--vb-danger);
  }
  .title {
    margin: 0 0 0.5rem;
    font-size: 1rem;
  }
  .description {
    margin: 0;
  }
</style>
