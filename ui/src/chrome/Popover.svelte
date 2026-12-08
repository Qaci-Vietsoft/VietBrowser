<script lang="ts">
  // A non-modal popover anchored to a chrome button (security, permission and pop-up
  // indicators). Opening moves focus into it; Escape or a click outside closes it and the owner
  // returns focus to its button. In the real app it is drawn in an overlay view above the
  // content (design D2).
  import type { Snippet } from 'svelte';

  let {
    open = $bindable(false),
    labelledby,
    anchor,
    testid,
    align = 'start',
    onclose,
    children,
  }: {
    open: boolean;
    labelledby: string;
    anchor: HTMLElement | undefined;
    testid: string;
    align?: 'start' | 'end';
    onclose: () => void;
    children: Snippet;
  } = $props();

  let element: HTMLElement | undefined = $state();

  function close() {
    open = false;
    onclose();
  }

  $effect(() => {
    if (!open || !element) return;
    const first = element.querySelector<HTMLElement>('button, [href], input, select, [tabindex="0"]');
    (first ?? element).focus();
  });

  $effect(() => {
    if (!open) return;
    const outside = (event: PointerEvent) => {
      const target = event.target as Node;
      if (element && !element.contains(target) && !anchor?.contains(target)) close();
    };
    document.addEventListener('pointerdown', outside, true);
    return () => document.removeEventListener('pointerdown', outside, true);
  });

  function onkeydown(event: KeyboardEvent) {
    if (event.key === 'Escape') {
      event.preventDefault();
      event.stopPropagation();
      close();
    }
  }
</script>

{#if open}
  <div
    bind:this={element}
    class="popover vb-surface"
    class:end={align === 'end'}
    role="dialog"
    aria-labelledby={labelledby}
    tabindex="-1"
    data-testid={testid}
    {onkeydown}
  >
    {@render children()}
  </div>
{/if}

<style>
  .popover {
    position: absolute;
    z-index: 40;
    top: calc(100% + 0.5rem);
    left: 0;
    width: max-content;
    max-width: min(26rem, calc(100vw - 1rem));
    padding: 1rem 1.25rem;
    font-size: 0.9375rem;
  }
  .popover.end {
    left: auto;
    right: 0;
  }
  .popover:focus-visible {
    outline-offset: -0.1875rem;
  }
</style>
