<script lang="ts">
  // Tab-level renderer failure page (engine-host: renderer failure recovery): crashed pages
  // offer reload; unresponsive pages offer to wait or reload.
  import { t } from '../../lib/i18n';
  import Icon from '../../lib/ui/Icon.svelte';

  let {
    kind,
    onreload,
    onwait,
  }: { kind: 'crashed' | 'unresponsive'; onreload: () => void; onwait: () => void } = $props();

  let message = $derived(kind === 'crashed' ? 'error-renderer-crashed' : 'error-renderer-unresponsive');
</script>

<section class="content-page" aria-labelledby="renderer-failure-title" data-testid="renderer-failure" data-kind={kind}>
  <div class="content-page-body">
    <span class="big-icon"><Icon name="warning" /></span>
    <h1 id="renderer-failure-title">{t(message)}</h1>
    <p>{t(`${message}.description`)}</p>
    <div class="vb-actions start">
      {#if kind === 'unresponsive'}
        <button type="button" class="vb-button" onclick={onwait}>{t('error-wait')}</button>
      {/if}
      <button type="button" class="vb-button primary" data-testid="renderer-reload" onclick={onreload}>{t('error-reload')}</button>
    </div>
  </div>
</section>
