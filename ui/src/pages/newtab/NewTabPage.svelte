<script lang="ts">
  // The new-tab page (vietbrowser://newtab/): a search box that submits like the omnibox (never
  // during IME composition; localization: Vietnamese input in browser UI) and the most visited
  // sites, each removable.
  import { t } from '../../lib/i18n';
  import Icon from '../../lib/ui/Icon.svelte';
  import { hostOf } from '../../lib/url-display';
  import { dispositionOf } from '../start';
  import type { NewTabModel } from './model.svelte';

  let { model }: { model: NewTabModel } = $props();

  let text = $state('');
  let composing = false;
  let compositionJustEnded = false;

  function onkeydown(event: KeyboardEvent) {
    if (event.key !== 'Enter') return;
    // An Enter that confirms an IME composition (Telex/VNI) must not submit.
    if (event.isComposing || composing || compositionJustEnded || event.keyCode === 229) return;
    event.preventDefault();
    if (text.trim() === '') return;
    void model.submit(text, event.altKey ? 'newForegroundTab' : 'currentTab');
  }

  function oncompositionend() {
    composing = false;
    // WebKit fires the confirming Enter's keydown after compositionend.
    compositionJustEnded = true;
    setTimeout(() => (compositionJustEnded = false), 0);
  }

  function label(site: { url: string; title: string }): string {
    return site.title.trim() || hostOf(site.url) || site.url;
  }

  function open(event: MouseEvent, url: string) {
    if (event.button !== 0 && event.button !== 1) return;
    event.preventDefault();
    void model.open(url, dispositionOf(event));
  }
</script>

<svelte:head>
  <title>{t('new-tab-title')}</title>
</svelte:head>

<main class="page" aria-labelledby="new-tab-title">
  <h1 id="new-tab-title" class="sr-only">{t('new-tab-title')}</h1>
  <div class="search" role="search">
    <span class="search-icon"><Icon name="search" /></span>
    <input
      type="search"
      class="vb-input"
      aria-label={t('new-tab-search.aria-label')}
      placeholder={t('new-tab-search.placeholder')}
      autocomplete="off"
      spellcheck="false"
      data-testid="new-tab-search"
      bind:value={text}
      {onkeydown}
      oncompositionstart={() => (composing = true)}
      {oncompositionend}
    />
  </div>
  {#if model.sites.length > 0}
    <section class="top-sites" aria-labelledby="top-sites-title">
      <h2 id="top-sites-title">{t('new-tab-top-sites')}</h2>
      <ul>
        {#each model.sites as site (site.url)}
          <li class="site" data-testid="top-site">
            <a href={site.url} onclick={(e) => open(e, site.url)} onauxclick={(e) => open(e, site.url)} data-testid="top-site-link">
              <span class="site-icon"><Icon name="globe" /></span>
              <span class="site-title">{label(site)}</span>
            </a>
            <button
              type="button"
              class="vb-icon-button remove"
              aria-label={t('new-tab-remove-top-site.aria-label', { title: label(site) })}
              data-testid="top-site-remove"
              onclick={() => model.remove(site.url)}
            >
              <Icon name="close" />
            </button>
          </li>
        {/each}
      </ul>
    </section>
  {/if}
</main>

<style>
  .page {
    max-width: 44rem;
    margin: 0 auto;
    padding: 18vh 1rem 3rem;
  }
  .search {
    position: relative;
    display: flex;
    align-items: center;
  }
  .search-icon {
    position: absolute;
    left: 1rem;
    display: inline-flex;
    color: var(--vb-text-muted);
    pointer-events: none;
  }
  .search input {
    min-height: 3rem;
    padding-left: 3rem;
    border-radius: 1.5rem;
    font-size: 1.0625rem;
  }
  .top-sites {
    margin-top: 2.5rem;
  }
  .top-sites h2 {
    font-size: 1rem;
    margin: 0 0 0.75rem;
  }
  ul {
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(10rem, 1fr));
    gap: 0.75rem;
    list-style: none;
    margin: 0;
    padding: 0;
  }
  .site {
    position: relative;
    display: flex;
    align-items: center;
    border: 1px solid var(--vb-divider);
    border-radius: var(--vb-radius);
  }
  .site a {
    display: flex;
    align-items: center;
    gap: 0.5rem;
    flex: 1 1 auto;
    min-width: 0;
    padding: 0.75rem;
    color: var(--vb-text);
    text-decoration: none;
  }
  .site a:hover .site-title {
    text-decoration: underline;
  }
  .site-icon {
    display: inline-flex;
    color: var(--vb-text-muted);
  }
  .site-title {
    overflow-wrap: anywhere;
  }
  .remove {
    flex: none;
    margin-right: 0.25rem;
  }
  @media (forced-colors: active) {
    .site a {
      color: LinkText;
    }
  }
</style>
