<script lang="ts">
  // Browser-owned script dialogs (navigation: browser-owned script dialogs; tab-management:
  // page blocks unload). The dialog belongs to its tab: it is drawn over that tab's content
  // only while the tab is active, and never blocks other tabs or the chrome. It names the
  // requesting origin; the page's message is plain text.
  import { onMount } from 'svelte';
  import type { DialogShow } from '../../protocol';
  import { t } from '../../lib/i18n';

  let { dialog, onrespond }: { dialog: DialogShow; onrespond: (accept: boolean, text?: string) => void } = $props();

  let text = $state('');
  let primary: HTMLButtonElement | undefined = $state();
  let field: HTMLInputElement | undefined = $state();
  let unload = $derived(dialog.kind === 'beforeUnload');

  onMount(() => {
    text = dialog.defaultText ?? '';
    if (dialog.kind === 'prompt') {
      field?.focus();
      field?.select();
    } else {
      primary?.focus();
    }
  });

  function accept() {
    onrespond(true, dialog.kind === 'prompt' ? text : undefined);
  }

  function cancel() {
    onrespond(dialog.kind === 'alert');
  }

  function onsubmit(event: SubmitEvent) {
    event.preventDefault();
    accept();
  }

  function onkeydown(event: KeyboardEvent) {
    if (event.key === 'Escape') {
      event.preventDefault();
      event.stopPropagation();
      cancel();
    }
  }
</script>

<div
  class="tab-dialog vb-surface vb-dialog"
  role="dialog"
  aria-labelledby="script-dialog-title"
  aria-describedby="script-dialog-message"
  data-testid="script-dialog"
  data-kind={dialog.kind}
  tabindex="-1"
  {onkeydown}
>
  <form {onsubmit}>
    {#if unload}
      <p class="origin" data-testid="dialog-origin">{t('dialog-origin-says', { origin: dialog.origin })}</p>
      <h2 id="script-dialog-title">{t('dialog-leave-page-title')}</h2>
      <p id="script-dialog-message">{t('dialog-leave-page-body')}</p>
    {:else}
      <h2 id="script-dialog-title" data-testid="dialog-origin">{t('dialog-origin-says', { origin: dialog.origin })}</h2>
      <p id="script-dialog-message" class="message">{dialog.message}</p>
    {/if}
    {#if dialog.kind === 'prompt'}
      <input bind:this={field} bind:value={text} class="vb-input prompt" type="text" aria-label={t('dialog-prompt-input.aria-label')} />
    {/if}
    <div class="vb-actions">
      {#if dialog.kind !== 'alert'}
        <button type="button" class="vb-button" data-testid="dialog-cancel" onclick={cancel}>
          {unload ? t('dialog-stay') : t('dialog-cancel')}
        </button>
      {/if}
      <button bind:this={primary} type="submit" class="vb-button primary" data-testid="dialog-accept">
        {unload ? t('dialog-leave') : t('dialog-ok')}
      </button>
    </div>
  </form>
</div>

<style>
  .origin {
    margin: 0 0 0.25rem;
    color: var(--vb-text-muted);
    overflow-wrap: anywhere;
  }
  h2 {
    overflow-wrap: anywhere;
  }
  .message {
    white-space: pre-wrap;
    overflow-wrap: anywhere;
    max-height: 40vh;
    overflow-y: auto;
  }
  .prompt {
    margin-bottom: 1rem;
  }
</style>
