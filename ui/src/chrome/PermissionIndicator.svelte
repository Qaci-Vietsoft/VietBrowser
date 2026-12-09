<script lang="ts">
  // The blocked-permission indicator in the omnibox area (site-permissions: denied permission
  // indicator, origin-scoped decisions). It lists what the core reports in `blocked` for the
  // active tab, naming each permission and its requesting origin (and the embedding origin for
  // frames). The core clears the list when the tab navigates to another site.
  import type { BlockedPermission, PermissionKind } from '../protocol';
  import { t } from '../lib/i18n';
  import Icon from '../lib/ui/Icon.svelte';
  import Popover from './Popover.svelte';
  import type { ChromeState } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let open = $state(false);
  let button: HTMLButtonElement | undefined = $state();

  const NAME: Record<PermissionKind, string> = {
    camera: 'permission-camera',
    microphone: 'permission-microphone',
    geolocation: 'permission-geolocation',
    notifications: 'permission-notifications',
    clipboardRead: 'permission-clipboard-read',
    midiSysex: 'permission-midi-sysex',
    windowManagement: 'permission-window-management',
    localFonts: 'permission-local-fonts',
    other: 'permission-other',
  };

  let blocked = $derived<BlockedPermission[]>(chrome.active?.blocked ?? []);
  let names = $derived([...new Set(blocked.map((p) => t(NAME[p.kind])))].join(', '));

  $effect(() => {
    void chrome.activeTabId;
    if (blocked.length === 0) open = false;
  });
</script>

{#if blocked.length > 0}
  <div class="indicator-wrap">
    <button
      bind:this={button}
      type="button"
      class="vb-icon-button indicator"
      aria-label={t('permission-blocked-indicator.aria-label', { origin: blocked[0]?.origin ?? '' })}
      aria-describedby="permission-indicator-summary"
      aria-haspopup="dialog"
      aria-expanded={open}
      data-testid="permission-indicator"
      data-kinds={blocked.map((p) => p.kind).join(' ')}
      onclick={() => (open = !open)}
    >
      <Icon name={blocked.some((p) => p.kind === 'geolocation') ? 'location' : 'block'} />
      <span class="badge"><Icon name="block" /></span>
    </button>
    <span id="permission-indicator-summary" hidden>{t('permission-blocked-summary', { permissions: names })}</span>
    <Popover bind:open align="end" labelledby="permission-popover-title" anchor={button} testid="permission-popover" onclose={() => button?.focus()}>
      <h2 id="permission-popover-title" class="title">{t('permission-blocked-title')}</h2>
      <ul class="list">
        {#each blocked as p (p.kind + p.origin + (p.embeddingOrigin ?? ''))}
          <li>
            <span class="name">{t(NAME[p.kind])}</span>
            <span class="origin">
              {p.embeddingOrigin ? t('permission-blocked-embedded', { origin: p.origin, embedder: p.embeddingOrigin }) : p.origin}
            </span>
          </li>
        {/each}
      </ul>
    </Popover>
  </div>
{/if}

<style>
  .indicator-wrap {
    position: relative;
    display: flex;
  }
  .indicator {
    position: relative;
    min-width: 2rem;
    min-height: 2rem;
    padding: 0.25rem;
    color: var(--vb-danger);
  }
  .badge {
    position: absolute;
    right: -0.125rem;
    bottom: -0.125rem;
    display: inline-flex;
    font-size: 0.625rem;
  }
  .title {
    margin: 0 0 0.5rem;
    font-size: 1rem;
  }
  .list {
    margin: 0;
    padding: 0;
    list-style: none;
    display: grid;
    gap: 0.5rem;
  }
  .list li {
    display: flex;
    flex-direction: column;
  }
  .name {
    font-weight: 600;
  }
  .origin {
    color: var(--vb-text-muted);
    overflow-wrap: anywhere;
  }
</style>
