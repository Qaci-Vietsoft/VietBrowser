<script lang="ts">
  // A modal confirmation of an internal page (native <dialog>: focus is trapped and returned by
  // the browser, Escape cancels). `ask()` opens it and resolves with the user's choice.
  import type { Snippet } from 'svelte';

  let {
    id,
    title,
    confirmLabel,
    cancelLabel,
    danger = false,
    confirmDisabled = false,
    testid,
    children,
  }: {
    id: string;
    title: string;
    confirmLabel: string;
    cancelLabel: string;
    danger?: boolean;
    confirmDisabled?: boolean;
    testid: string;
    children?: Snippet;
  } = $props();

  let dialog: HTMLDialogElement | undefined = $state();
  let resolve: ((confirmed: boolean) => void) | null = null;

  export function ask(): Promise<boolean> {
    if (!dialog) return Promise.resolve(false);
    resolve?.(false);
    dialog.returnValue = '';
    dialog.showModal();
    return new Promise((r) => (resolve = r));
  }

  function onclose() {
    const r = resolve;
    resolve = null;
    r?.(dialog?.returnValue === 'confirm');
  }
</script>

<dialog bind:this={dialog} class="vb-surface vb-dialog page-dialog" aria-labelledby="{id}-title" data-testid={testid} {onclose}>
  <form method="dialog">
    <h2 id="{id}-title">{title}</h2>
    {@render children?.()}
    <div class="vb-actions">
      <button type="submit" class="vb-button" value="cancel" data-testid="{testid}-cancel">{cancelLabel}</button>
      <button
        type="submit"
        class="vb-button {danger ? 'danger' : 'primary'}"
        value="confirm"
        disabled={confirmDisabled}
        data-testid="{testid}-confirm">{confirmLabel}</button
      >
    </div>
  </form>
</dialog>

<style>
  .page-dialog {
    max-width: min(32rem, calc(100vw - 2rem));
    padding: 1.25rem 1.5rem;
    border: 1px solid var(--vb-border);
    color: var(--vb-text);
  }
  .page-dialog::backdrop {
    background: rgb(0 0 0 / 35%);
  }
  @media (forced-colors: active) {
    .page-dialog {
      border: 2px solid CanvasText;
    }
  }
</style>
