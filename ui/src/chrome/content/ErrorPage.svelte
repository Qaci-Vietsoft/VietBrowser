<script lang="ts">
  // Localized navigation error page (navigation: navigation error pages). It names the host the
  // browser tried to reach and offers retry; the omnibox keeps the attempted URL and the
  // security indicator never shows a secure state for it.
  import type { NavError, NavErrorClass } from '../../protocol';
  import { t } from '../../lib/i18n';
  import { hostOf } from '../../lib/url-display';
  import Icon from '../../lib/ui/Icon.svelte';

  let { error, onretry }: { error: NavError; onretry: () => void } = $props();

  const MESSAGE: Record<NavErrorClass, string> = {
    nameNotResolved: 'error-name-not-resolved',
    connectionRefused: 'error-connection-refused',
    timedOut: 'error-timed-out',
    offline: 'error-offline',
    connectionFailed: 'error-connection-failed',
    blockedByPolicy: 'error-blocked-by-policy',
    other: 'error-other',
  };
  const CODE: Record<NavErrorClass, string> = {
    nameNotResolved: 'NAME_NOT_RESOLVED',
    connectionRefused: 'CONNECTION_REFUSED',
    timedOut: 'TIMED_OUT',
    offline: 'INTERNET_DISCONNECTED',
    connectionFailed: 'CONNECTION_FAILED',
    blockedByPolicy: 'BLOCKED_BY_POLICY',
    other: 'FAILED',
  };
</script>

<section class="content-page" aria-labelledby="error-page-title" data-testid="error-page" data-error={error.error}>
  <div class="content-page-body">
    <span class="big-icon"><Icon name="warning" /></span>
    <h1 id="error-page-title">{t(MESSAGE[error.error])}</h1>
    <p>{t(`${MESSAGE[error.error]}.description`, { host: hostOf(error.url) })}</p>
    <p class="code">{t('error-code', { code: CODE[error.error] })}</p>
    {#if error.error !== 'blockedByPolicy'}
      <div class="vb-actions start">
        <button type="button" class="vb-button primary" data-testid="error-retry" onclick={onretry}>{t('error-retry')}</button>
      </div>
    {/if}
  </div>
</section>
