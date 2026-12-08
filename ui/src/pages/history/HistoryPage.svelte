<script lang="ts">
  // The history page (vietbrowser://history/; browsing-history: history page). Visits are
  // grouped by day, newest first, each with its title, host and time; an entry opens in the
  // current tab (Ctrl/middle click: a background tab). Search, per-entry delete, and "clear
  // browsing data" for a time range with the engine's cookies and cache.
  import type { DataKinds, HistoryEntry, TimeRange } from '../../protocol';
  import { formatTime, getLanguage, t } from '../../lib/i18n';
  import Icon from '../../lib/ui/Icon.svelte';
  import { hostOf } from '../../lib/url-display';
  import ConfirmDialog from '../ConfirmDialog.svelte';
  import { dispositionOf } from '../start';
  import { groupByDay } from './group';
  import type { HistoryModel } from './model.svelte';

  let { model }: { model: HistoryModel } = $props();

  const RANGES: { value: TimeRange; label: string }[] = [
    { value: 'lastHour', label: 'history-range-last-hour' },
    { value: 'lastDay', label: 'history-range-last-day' },
    { value: 'last7Days', label: 'history-range-last-7-days' },
    { value: 'last4Weeks', label: 'history-range-last-4-weeks' },
    { value: 'allTime', label: 'history-range-all-time' },
  ];

  let query = $state('');
  let clearDialog: ConfirmDialog | undefined = $state();
  let range = $state<TimeRange>('lastHour');
  let kinds = $state<DataKinds>({ history: true, cookies: false, cache: false });

  let groups = $derived(groupByDay(model.entries, Date.now(), getLanguage()));

  function label(entry: HistoryEntry): string {
    return entry.title.trim() || hostOf(entry.url) || entry.url;
  }

  function open(event: MouseEvent, url: string) {
    if (event.button !== 0 && event.button !== 1) return;
    event.preventDefault();
    void model.open(url, dispositionOf(event));
  }

  async function askClear() {
    model.cleared = false;
    if (await clearDialog?.ask()) await model.clear(range, { ...kinds });
  }
</script>

<svelte:head>
  <title>{t('history-title')}</title>
</svelte:head>

<div class="page">
  <header class="page-header">
    <h1 id="history-title">{t('history-title')}</h1>
    <input
      type="search"
      class="vb-input search"
      aria-label={t('history-search.aria-label')}
      placeholder={t('history-search.placeholder')}
      data-testid="history-search"
      bind:value={query}
      oninput={() => model.search(query)}
    />
    <button type="button" class="vb-button" data-testid="history-clear-data" onclick={askClear}>{t('clear-data-title')}</button>
  </header>
  <div class="status" role="status" data-testid="history-status">
    {#if model.cleared}{t('clear-data-done')}{/if}
  </div>
  <main class="page-main" aria-labelledby="history-title">
    {#each groups as group, i (group.heading)}
      <section class="day" aria-labelledby="day-{i}" data-testid="history-day">
        <h2 id="day-{i}" data-testid="history-day-heading">{group.heading}</h2>
        <ul class="entries">
          {#each group.entries as entry (entry.id)}
            <li class="entry" data-testid="history-entry" data-id={entry.id}>
              <span class="time" data-testid="history-time">{formatTime(entry.visitMs, getLanguage())}</span>
              <span class="icon"><Icon name="page" /></span>
              <span class="text">
                <a
                  class="title"
                  href={entry.url}
                  data-testid="history-link"
                  onclick={(e) => open(e, entry.url)}
                  onauxclick={(e) => open(e, entry.url)}>{label(entry)}</a
                >
                <span class="host" data-testid="history-host">{hostOf(entry.url)}</span>
              </span>
              <button
                type="button"
                class="vb-icon-button"
                aria-label={t('history-delete-entry-named.aria-label', { title: label(entry) })}
                title={t('history-delete-entry')}
                data-testid="history-delete"
                onclick={() => model.remove(entry.id)}
              >
                <Icon name="delete" />
              </button>
            </li>
          {/each}
        </ul>
      </section>
    {:else}
      {#if model.loaded}
        <p class="empty" data-testid="history-empty">
          {model.query.trim() ? t('history-no-results', { query: model.query.trim() }) : t('history-empty')}
        </p>
      {/if}
    {/each}
    {#if model.nextBefore !== undefined}
      <div class="more">
        <button type="button" class="vb-button" data-testid="history-more" onclick={() => model.more()}>{t('history-load-more')}</button>
      </div>
    {/if}
  </main>
</div>

<ConfirmDialog
  bind:this={clearDialog}
  id="clear-data-dialog"
  testid="clear-data-dialog"
  title={t('clear-data-title')}
  confirmLabel={t('clear-data-confirm')}
  cancelLabel={t('clear-data-cancel')}
  confirmDisabled={!(kinds.history || kinds.cookies || kinds.cache)}
>
  <div class="field">
    <label for="clear-data-range">{t('clear-data-time-range')}</label>
    <select id="clear-data-range" class="vb-input" data-testid="clear-data-range" bind:value={range}>
      {#each RANGES as r (r.value)}
        <option value={r.value}>{t(r.label)}</option>
      {/each}
    </select>
  </div>
  <div class="check">
    <input id="clear-data-history" type="checkbox" data-testid="clear-data-history" bind:checked={kinds.history} />
    <label for="clear-data-history">{t('clear-data-history')}</label>
  </div>
  <div class="check">
    <input id="clear-data-cookies" type="checkbox" data-testid="clear-data-cookies" bind:checked={kinds.cookies} />
    <label for="clear-data-cookies">{t('clear-data-cookies')}</label>
  </div>
  <div class="check">
    <input id="clear-data-cache" type="checkbox" data-testid="clear-data-cache" bind:checked={kinds.cache} />
    <label for="clear-data-cache">{t('clear-data-cache')}</label>
  </div>
</ConfirmDialog>

<style>
  .page {
    max-width: 48rem;
    margin: 0 auto;
    padding: 1.5rem 1rem 3rem;
  }
  .page-header {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 1rem;
    margin-bottom: 1rem;
  }
  .page-header h1 {
    margin: 0;
    font-size: 1.5rem;
    flex: 1 1 auto;
  }
  .search {
    flex: 1 1 16rem;
    max-width: 24rem;
  }
  .status:empty {
    display: none;
  }
  .status {
    margin-bottom: 1rem;
    padding: 0.5rem 0.75rem;
    border-radius: var(--vb-radius);
    background: var(--vb-field-bg);
  }
  .day {
    margin-bottom: 1.25rem;
    border: 1px solid var(--vb-divider);
    border-radius: var(--vb-radius);
    overflow: hidden;
  }
  .day h2 {
    margin: 0;
    padding: 0.75rem 1rem;
    font-size: 1rem;
    border-bottom: 1px solid var(--vb-divider);
  }
  .entries {
    list-style: none;
    margin: 0;
    padding: 0;
  }
  .entry {
    display: flex;
    align-items: center;
    gap: 0.75rem;
    padding: 0.375rem 0.5rem 0.375rem 1rem;
  }
  .entry + .entry {
    border-top: 1px solid var(--vb-divider);
  }
  .time {
    flex: none;
    min-width: 4.5rem;
    color: var(--vb-text-muted);
    font-variant-numeric: tabular-nums;
  }
  .icon {
    display: inline-flex;
    color: var(--vb-text-muted);
  }
  .text {
    display: flex;
    flex-wrap: wrap;
    align-items: baseline;
    gap: 0 0.75rem;
    flex: 1 1 auto;
    min-width: 0;
  }
  .title {
    color: var(--vb-text);
    text-decoration: none;
    overflow-wrap: anywhere;
  }
  .title:hover {
    text-decoration: underline;
  }
  .host {
    color: var(--vb-text-muted);
    overflow-wrap: anywhere;
  }
  .empty {
    color: var(--vb-text-muted);
  }
  .more {
    display: flex;
    justify-content: center;
  }
  .field {
    margin-bottom: 0.75rem;
  }
  .field label {
    display: block;
    margin-bottom: 0.25rem;
    font-weight: 600;
  }
  .check {
    display: flex;
    align-items: center;
    gap: 0.5rem;
    margin-bottom: 0.5rem;
  }
  .check input {
    width: 1.125rem;
    height: 1.125rem;
    margin: 0;
  }
  .check + :global(.vb-actions) {
    margin-top: 1rem;
  }
  @media (forced-colors: active) {
    .title {
      color: LinkText;
    }
  }
</style>
