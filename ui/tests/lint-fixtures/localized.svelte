<script lang="ts">
  import { t } from '../../src/lib/i18n';

  let count = $state(2);
  let element: HTMLElement | undefined = $state();

  $effect(() => {
    element?.setAttribute('aria-label', t('tab-strip.aria-label'));
  });
</script>

<svelte:head><title>{t('app-name')}</title></svelte:head>
<button aria-label={t('tab-close')} title={t('tab-count', { count })}>×</button>
<input placeholder={t('omnibox.placeholder')} class="omnibox" type="search" />
<p bind:this={element}>{t('history-today')} → {count}</p>
<p>&nbsp;&rarr; 42</p>

<style>
  p {
    color: red;
  }
</style>
