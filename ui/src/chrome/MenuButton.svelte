<script lang="ts">
  // The browser menu (browser-shell: browser chrome layout). ARIA menu button: Enter, Space or
  // ArrowDown opens it with the first item focused, arrows and Home/End move, Escape closes and
  // returns focus to the button, Tab closes it. In the real app the menu is an overlay view
  // above the content (design D2).
  import { tick } from 'svelte';
  import { t } from '../lib/i18n';
  import Icon from '../lib/ui/Icon.svelte';
  import type { ChromeState } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let open = $state(false);
  let button: HTMLButtonElement | undefined = $state();
  let menu: HTMLElement | undefined = $state();

  const items: { id: string; label: string; run: () => unknown }[] = [
    { id: 'new-tab', label: 'menu-new-tab', run: () => chrome.newTab() },
    { id: 'new-window', label: 'menu-new-window', run: () => chrome.newWindow() },
    { id: 'reopen', label: 'menu-reopen-closed-tab', run: () => chrome.reopenClosed() },
    { id: 'history', label: 'menu-history', run: () => chrome.open('vietbrowser://history/', 'newForegroundTab') },
    { id: 'settings', label: 'menu-settings', run: () => chrome.open('vietbrowser://settings/', 'newForegroundTab') },
  ];

  function menuItems(): HTMLElement[] {
    return [...(menu?.querySelectorAll<HTMLElement>('[role="menuitem"]') ?? [])];
  }

  async function show(focus: 'first' | 'last' = 'first') {
    open = true;
    await tick();
    const all = menuItems();
    (focus === 'first' ? all[0] : all[all.length - 1])?.focus();
  }

  function hide(returnFocus = true) {
    open = false;
    if (returnFocus) button?.focus();
  }

  function onbuttonkeydown(event: KeyboardEvent) {
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
      event.preventDefault();
      void show(event.key === 'ArrowDown' ? 'first' : 'last');
    }
  }

  function onmenukeydown(event: KeyboardEvent) {
    const all = menuItems();
    const i = all.indexOf(document.activeElement as HTMLElement);
    switch (event.key) {
      case 'ArrowDown':
        event.preventDefault();
        all[(i + 1) % all.length]?.focus();
        break;
      case 'ArrowUp':
        event.preventDefault();
        all[(i - 1 + all.length) % all.length]?.focus();
        break;
      case 'Home':
        event.preventDefault();
        all[0]?.focus();
        break;
      case 'End':
        event.preventDefault();
        all[all.length - 1]?.focus();
        break;
      case 'Escape':
        event.preventDefault();
        event.stopPropagation();
        hide();
        break;
      case 'Tab':
        hide(false);
        break;
    }
  }

  function choose(item: (typeof items)[number]) {
    hide(false);
    void item.run();
  }

  $effect(() => {
    if (!open) return;
    const outside = (event: PointerEvent) => {
      const target = event.target as Node;
      if (!menu?.contains(target) && !button?.contains(target)) hide(false);
    };
    document.addEventListener('pointerdown', outside, true);
    return () => document.removeEventListener('pointerdown', outside, true);
  });
</script>

<div class="menu-wrap">
  <button
    bind:this={button}
    type="button"
    class="vb-icon-button"
    aria-label={t('menu.aria-label')}
    title={t('menu.aria-label')}
    aria-haspopup="menu"
    aria-expanded={open}
    aria-controls="browser-menu"
    data-testid="menu-button"
    onclick={() => (open ? hide() : show())}
    onkeydown={onbuttonkeydown}
  >
    <Icon name="menu" />
  </button>
  <div
    bind:this={menu}
    id="browser-menu"
    class="menu vb-surface"
    role="menu"
    aria-label={t('menu.aria-label')}
    tabindex="-1"
    hidden={!open}
    data-testid="browser-menu"
    onkeydown={onmenukeydown}
  >
    {#each items as item (item.id)}
      <button type="button" role="menuitem" tabindex="-1" class="item" data-item={item.id} onclick={() => choose(item)}>
        {t(item.label)}
      </button>
    {/each}
  </div>
</div>

<style>
  .menu-wrap {
    position: relative;
    display: flex;
  }
  .menu {
    position: absolute;
    z-index: 40;
    top: calc(100% + 0.25rem);
    right: 0;
    min-width: 14rem;
    padding: 0.375rem 0;
    display: flex;
    flex-direction: column;
  }
  .menu[hidden] {
    display: none;
  }
  .item {
    min-height: 2.25rem;
    padding: 0.375rem 1rem;
    border: 0;
    background: transparent;
    text-align: start;
    white-space: nowrap;
  }
  .item:hover,
  .item:focus-visible {
    background: var(--vb-hover);
  }
  .item:focus-visible {
    outline-offset: -0.1875rem;
  }
  @media (forced-colors: active) {
    .item:focus-visible {
      forced-color-adjust: none;
      background: Highlight;
      color: HighlightText;
    }
  }
</style>
