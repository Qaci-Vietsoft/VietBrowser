<script lang="ts">
  // The omnibox (omnibox spec: display, keyboard interaction; localization: Vietnamese input).
  //
  // - Not focused and not edited: shows the active tab's committed URL (never a pending one; the
  //   core sends only committed URLs) with the registrable domain emphasized.
  // - Typing sends `omnibox.query` with a fresh query id; suggestions for older ids are dropped
  //   by the protocol client. Inline completion is applied only to the text it was computed for,
  //   only with the caret at the end, never during IME composition, and never right after a
  //   deletion (`allowInline: false`), so Backspace removes it for good.
  // - Enter submits (Alt+Enter in a new tab), but never while an input method is composing: the
  //   Enter that commits a composition only commits it.
  // - Escape reverts to the committed URL; a second Escape returns focus to the page.
  // - Shift+Delete removes the highlighted history suggestion.
  import { tick, untrack } from 'svelte';
  import type { Suggestion } from '../protocol';
  import { t } from '../lib/i18n';
  import { nfc } from '../lib/text/fold';
  import { displayText, splitUrl } from '../lib/url-display';
  import Icon from '../lib/ui/Icon.svelte';
  import type { ChromeState, TabUi } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let input: HTMLInputElement | undefined = $state();
  let value = $state('');
  let focused = $state(false);
  let editing = $state(false);
  let open = $state(false);
  let items = $state<Suggestion[]>([]);
  let highlighted = $state(-1);
  let tabId = 0;
  let composing = false;
  let compositionJustEnded = false;
  let justFocused = false;
  let lastQuery: { queryId: number; text: string; allowInline: boolean } | null = null;

  const ENGINE_NAMES: Record<string, string> = {
    google: 'search-engine-google',
    bing: 'search-engine-bing',
    coccoc: 'search-engine-coccoc',
    custom: 'search-engine-custom',
  };

  function committedText(tab: TabUi): string {
    if (tab.kind.kind === 'internal' && tab.kind.page === 'newTab') return '';
    return displayText(tab.url, tab.display);
  }

  let tab = $derived(chrome.active);
  let parts = $derived(tab && !(tab.kind.kind === 'internal' && tab.kind.page === 'newTab') ? splitUrl(tab.url, tab.display) : null);
  let showDisplay = $derived(!focused && !editing && parts !== null);

  // Follow the active tab: switching tabs restores that tab's unsubmitted draft (kept by the core
  // in `omniboxDraft`); a commit updates the text unless the user is editing.
  $effect(() => {
    const current = tab;
    if (!current) return;
    const id = current.tabId;
    const draft = current.omniboxDraft;
    void current.url;
    void current.display;
    untrack(() => {
      if (id !== tabId) {
        tabId = id;
        close();
        editing = draft !== undefined;
        value = draft ?? committedText(current);
        return;
      }
      if (!editing) value = committedText(current);
    });
  });

  // Suggestions from the core for this tab's latest query.
  $effect(() => {
    const s = chrome.suggestions;
    if (!s) return;
    untrack(() => {
      if (!focused || !lastQuery || s.tabId !== tabId || s.queryId !== lastQuery.queryId) return;
      items = s.items;
      open = items.length > 0;
      highlighted = -1;
      const completion = s.inlineCompletion;
      if (completion && lastQuery.allowInline && !composing && input && value === lastQuery.text) {
        const caretAtEnd = input.selectionStart === value.length && input.selectionEnd === value.length;
        if (caretAtEnd) {
          const typed = value;
          value = typed + completion;
          void tick().then(() => input?.setSelectionRange(typed.length, typed.length + completion.length, 'forward'));
        }
      }
    });
  });

  // Focus requests: Ctrl+L, F6, a new tab, focus handed back from the page.
  $effect(() => {
    const r = chrome.focusRequest;
    if (!r || (r.region !== 'omnibox' && r.region !== 'toolbar')) return;
    untrack(() => {
      input?.focus();
      if (r.selectAll) input?.select();
    });
  });

  function close() {
    open = false;
    items = [];
    highlighted = -1;
    if (tabId) chrome.client.cancelQuery(tabId);
    lastQuery = null;
  }

  async function query(allowInline: boolean) {
    if (!tabId) return;
    const text = value;
    if (text === '') {
      close();
    }
    const queryId = chrome.client.nextQueryId(tabId);
    lastQuery = { queryId, text, allowInline };
    const cursor = Math.min(input?.selectionStart ?? text.length, text.length);
    try {
      await chrome.client.command('omnibox.query', {
        windowId: chrome.windowId,
        tabId,
        queryId,
        text,
        cursor,
        allowInline,
      });
    } catch {
      // A failed query leaves the list as it is.
    }
  }

  function oninput(event: Event) {
    editing = true;
    if (composing) return;
    const inputType = (event as InputEvent).inputType ?? '';
    void query(!inputType.startsWith('delete'));
  }

  function revert() {
    const current = tab;
    close();
    editing = false;
    if (current) {
      value = committedText(current);
      void chrome.client.command('omnibox.revert', { windowId: chrome.windowId, tabId: current.tabId }).catch(() => {});
    }
    void tick().then(() => input?.select());
  }

  async function submit(disposition: 'currentTab' | 'newForegroundTab') {
    const item = highlighted >= 0 ? items[highlighted] : undefined;
    const text = nfc(item ? (item.kind === 'search' ? item.title : item.url) : value.trim());
    if (text === '' || !tabId) return;
    const target = tabId;
    close();
    editing = false;
    try {
      await chrome.client.command('omnibox.submit', { windowId: chrome.windowId, tabId: target, text, disposition });
    } catch {
      return;
    }
    input?.blur();
    void chrome.focusContent();
  }

  async function removeHighlighted(index = highlighted) {
    const item = items[index];
    if (!item?.removable) return;
    items = items.filter((_, i) => i !== index);
    highlighted = Math.min(highlighted, items.length - 1);
    open = items.length > 0;
    try {
      await chrome.client.command('omnibox.removeSuggestion', { url: item.url });
    } catch {
      return;
    }
    void query(false);
  }

  function isComposingEnter(event: KeyboardEvent): boolean {
    // Chromium sends the committing Enter with isComposing; WebKit sends it right after
    // compositionend with keyCode 229.
    return event.isComposing || composing || compositionJustEnded || event.keyCode === 229;
  }

  function onkeydown(event: KeyboardEvent) {
    if (isComposingEnter(event)) return;
    switch (event.key) {
      case 'ArrowDown':
        event.preventDefault();
        if (items.length > 0) {
          open = true;
          highlighted = (highlighted + 1) % items.length;
        }
        break;
      case 'ArrowUp':
        event.preventDefault();
        if (items.length > 0) highlighted = highlighted <= 0 ? -1 : highlighted - 1;
        break;
      case 'Enter':
        event.preventDefault();
        void submit(event.altKey ? 'newForegroundTab' : 'currentTab');
        break;
      case 'Escape':
        event.preventDefault();
        if (editing || open) {
          revert();
        } else {
          input?.blur();
          void chrome.focusContent();
        }
        break;
      case 'Delete':
        if (event.shiftKey && open && highlighted >= 0 && items[highlighted]?.removable) {
          event.preventDefault();
          void removeHighlighted();
        }
        break;
    }
  }

  function oncompositionstart() {
    composing = true;
  }

  function oncompositionend() {
    composing = false;
    compositionJustEnded = true;
    setTimeout(() => (compositionJustEnded = false), 0);
    editing = true;
    void query(true);
  }

  function onfocus() {
    focused = true;
    justFocused = true;
    input?.select();
  }

  function onmouseup(event: MouseEvent) {
    // Keep the whole text selected after the click that focused the omnibox.
    if (justFocused && input?.selectionStart === input?.selectionEnd) {
      event.preventDefault();
      input?.select();
    }
    justFocused = false;
  }

  function onblur() {
    focused = false;
    justFocused = false;
    close();
    const current = tab;
    if (current && !editing) value = committedText(current);
  }

  function optionClick(event: MouseEvent, index: number) {
    if ((event.target as Element).closest('[data-action="remove"]')) {
      void removeHighlighted(index);
      return;
    }
    highlighted = index;
    void submit('currentTab');
  }

  function engineName(): string {
    return t(ENGINE_NAMES[chrome.searchEngine] ?? 'search-engine-google');
  }
</script>

<div class="omnibox" class:display={showDisplay}>
  <input
    bind:this={input}
    bind:value
    class="omnibox-input"
    type="text"
    role="combobox"
    aria-label={t('omnibox.aria-label')}
    placeholder={t('omnibox.placeholder')}
    aria-autocomplete="both"
    aria-expanded={open}
    aria-controls="omnibox-suggestions"
    aria-activedescendant={highlighted >= 0 ? `omnibox-option-${highlighted}` : undefined}
    autocomplete="off"
    autocapitalize="off"
    spellcheck="false"
    data-testid="omnibox"
    {oninput}
    {onkeydown}
    {onfocus}
    {onblur}
    {onmouseup}
    {oncompositionstart}
    {oncompositionend}
  />
  {#if showDisplay && parts}
    <div class="display-text" aria-hidden="true" data-testid="omnibox-display">
      <span class="dim">{parts.prefix}{parts.subdomain}</span><span class="domain" data-testid="omnibox-domain"
        >{parts.domain}</span
      ><span class="dim">{parts.suffix}</span>
    </div>
  {/if}
  <!-- Suggestions overlay (an overlay view above the content in the real app, design D2). -->
  <ul
    id="omnibox-suggestions"
    class="suggestions vb-surface"
    role="listbox"
    aria-label={t('omnibox-suggestions.aria-label')}
    hidden={!open}
    data-testid="omnibox-suggestions"
  >
    {#each items as item, i (item.kind + item.url)}
      <!-- Keyboard users choose suggestions from the omnibox: arrows, Enter, Shift+Delete. -->
      <!-- svelte-ignore a11y_click_events_have_key_events -->
      <li
        id="omnibox-option-{i}"
        role="option"
        aria-selected={i === highlighted}
        class="suggestion"
        class:highlighted={i === highlighted}
        data-kind={item.kind}
        onpointerdown={(e) => e.preventDefault()}
        onclick={(e) => optionClick(e, i)}
      >
        <Icon name={item.kind === 'search' ? 'search' : item.kind === 'history' ? 'history' : 'globe'} />
        <span class="suggestion-text">
          <span class="suggestion-title">{item.title}</span>
          {#if item.kind === 'search'}
            <span class="suggestion-detail">{t('omnibox-search-with', { engine: engineName() })}</span>
          {:else if item.kind === 'history'}
            <span class="sr-only">{t('omnibox-suggestion-history')}</span>
            <span class="suggestion-detail">{item.url}</span>
          {:else}
            <span class="suggestion-detail">{t('omnibox-suggestion-url')}</span>
          {/if}
        </span>
        {#if item.removable}
          <span class="remove" data-action="remove" aria-hidden="true" title={t('omnibox-remove-suggestion')}>
            <Icon name="close" />
          </span>
        {/if}
      </li>
    {/each}
  </ul>
</div>

<style>
  .omnibox {
    position: relative;
    flex: 1 1 auto;
    min-width: 6rem;
    display: flex;
    align-items: center;
  }
  .omnibox-input {
    width: 100%;
    min-height: 2.25rem;
    padding: 0.375rem 0.5rem;
    border: 0;
    border-radius: 1.125rem;
    background: transparent;
    color: var(--vb-text);
    font-size: 1rem;
    line-height: 1.5;
  }
  .omnibox-input:focus-visible {
    outline: none;
  }
  .omnibox-input::placeholder {
    color: var(--vb-text-muted);
    opacity: 1;
  }
  /* Display mode: the input keeps the full URL for assistive technology and copy; the formatted
     text is drawn on top of it. */
  .omnibox.display .omnibox-input {
    color: transparent;
    caret-color: transparent;
    forced-color-adjust: none;
  }
  .display-text {
    position: absolute;
    inset: 0;
    display: flex;
    align-items: center;
    padding: 0.375rem 0.5rem;
    overflow: hidden;
    white-space: pre;
    pointer-events: none;
    font-size: 1rem;
    line-height: 1.5;
  }
  .dim {
    color: var(--vb-text-muted);
  }
  .domain {
    color: var(--vb-text);
    font-weight: 600;
  }
  .suggestions {
    position: absolute;
    z-index: 30;
    top: calc(100% + 0.375rem);
    left: -2.5rem;
    right: -0.5rem;
    margin: 0;
    padding: 0.25rem 0;
    list-style: none;
    max-height: 70vh;
    overflow-y: auto;
  }
  .suggestions[hidden] {
    display: none;
  }
  .suggestion {
    display: flex;
    align-items: center;
    gap: 0.75rem;
    padding: 0.375rem 0.75rem;
    cursor: pointer;
  }
  .suggestion:hover {
    background: var(--vb-hover);
  }
  .suggestion.highlighted {
    background: #d3e3fd;
  }
  .suggestion-text {
    display: flex;
    flex-direction: column;
    min-width: 0;
    flex: 1;
  }
  .suggestion-title,
  .suggestion-detail {
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .suggestion-detail {
    color: var(--vb-text-muted);
    font-size: 0.875rem;
  }
  .remove {
    display: inline-flex;
    padding: 0.25rem;
    border-radius: 50%;
  }
  .remove:hover {
    background: var(--vb-active);
  }
  @media (forced-colors: active) {
    .omnibox.display .omnibox-input {
      background: Field;
    }
    .display-text,
    .dim,
    .domain {
      forced-color-adjust: none;
      color: FieldText;
    }
    .suggestion.highlighted {
      forced-color-adjust: none;
      background: Highlight;
      color: HighlightText;
    }
  }
</style>
