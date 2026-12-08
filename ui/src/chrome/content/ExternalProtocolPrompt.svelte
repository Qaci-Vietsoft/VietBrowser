<script lang="ts">
  // The external-application prompt (navigation: external protocol handling). It names the
  // requesting origin and the application; the core launches the application only after
  // "Open". The core never sends a prompt without a user gesture or for a blocked scheme.
  import { onMount } from 'svelte';
  import type { ExternalSchemePrompt } from '../../protocol';
  import { t } from '../../lib/i18n';

  let { prompt, onrespond }: { prompt: ExternalSchemePrompt; onrespond: (allow: boolean) => void } = $props();

  let cancelButton: HTMLButtonElement | undefined = $state();

  let app = $derived(
    prompt.appName ?? (prompt.scheme === 'mailto' ? t('external-protocol-default-mail') : t('external-protocol-unknown-app')),
  );

  // The safe choice has focus, so an accidental Enter does not launch anything.
  onMount(() => cancelButton?.focus());

  function onkeydown(event: KeyboardEvent) {
    if (event.key === 'Escape') {
      event.preventDefault();
      event.stopPropagation();
      onrespond(false);
    }
  }
</script>

<div
  class="tab-dialog vb-surface vb-dialog"
  role="dialog"
  aria-labelledby="external-prompt-title"
  aria-describedby="external-prompt-body"
  data-testid="external-prompt"
  tabindex="-1"
  {onkeydown}
>
  <h2 id="external-prompt-title">{t('external-protocol-title', { app })}</h2>
  <p id="external-prompt-body">{t('external-protocol-body', { origin: prompt.origin, app })}</p>
  <div class="vb-actions">
    <button bind:this={cancelButton} type="button" class="vb-button" data-testid="external-cancel" onclick={() => onrespond(false)}>
      {t('external-protocol-cancel')}
    </button>
    <button type="button" class="vb-button primary" data-testid="external-open" onclick={() => onrespond(true)}>
      {t('external-protocol-open', { app })}
    </button>
  </div>
</div>

<style>
  h2,
  p {
    overflow-wrap: anywhere;
  }
</style>
