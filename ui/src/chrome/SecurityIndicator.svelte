<script lang="ts">
  // The connection-security indicator and its popover (connection-security: security state
  // indicator, certificate details; safe-browsing: no check is implied).
  //
  // The state is the core's state for the committed document. The popover shows the state and,
  // for HTTPS pages, the certificate fields the engine provides; without them it says that
  // details are unavailable and shows no placeholder certificate data. It never says or implies
  // that a page was checked for phishing or malware.
  import type { SecurityState } from '../protocol';
  import { formatDateLong, getLanguage, t } from '../lib/i18n';
  import Icon, { type IconName } from '../lib/ui/Icon.svelte';
  import Popover from './Popover.svelte';
  import type { ChromeState } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  let open = $state(false);
  let button: HTMLButtonElement | undefined = $state();

  const MESSAGE: Record<SecurityState, string> = {
    secure: 'security-secure',
    notSecure: 'security-not-secure',
    brokenHttps: 'security-broken-https',
    internal: 'security-internal',
    localFile: 'security-local-file',
    neutral: 'security-neutral',
  };
  const ICON: Record<SecurityState, IconName> = {
    secure: 'lock',
    notSecure: 'warning',
    brokenHttps: 'warning',
    internal: 'page',
    localFile: 'page',
    neutral: 'info',
  };

  let tab = $derived(chrome.active);
  // An error page, a failure page or an interstitial is never shown as secure, whatever the last
  // state was.
  let covered = $derived(!!tab && (tab.load === 'failed' || tab.load === 'crashed' || tab.interstitial !== undefined));
  let security = $derived<SecurityState>(!tab ? 'neutral' : tab.security === 'secure' && covered ? 'neutral' : tab.security);
  let warn = $derived(security === 'notSecure' || security === 'brokenHttps');
  let https = $derived(security === 'secure' || security === 'brokenHttps');
  let certificate = $derived(https ? tab?.certificate : undefined);

  $effect(() => {
    void chrome.activeTabId;
    open = false;
  });
</script>

<div class="indicator-wrap">
  <button
    bind:this={button}
    type="button"
    class="indicator"
    class:warn
    aria-label={t('security-indicator-named.aria-label', { state: t(MESSAGE[security]) })}
    aria-haspopup="dialog"
    aria-expanded={open}
    data-testid="security-indicator"
    data-state={security}
    onclick={() => (open = !open)}
  >
    <Icon name={ICON[security]} />
    {#if warn}<span class="label">{t(MESSAGE[security])}</span>{/if}
  </button>
  <Popover bind:open labelledby="security-popover-title" anchor={button} testid="security-popover" onclose={() => button?.focus()}>
    <h2 id="security-popover-title" class="title" class:warn>
      <Icon name={ICON[security]} />
      {t(MESSAGE[security])}
    </h2>
    <p class="description">{t(`${MESSAGE[security]}.description`)}</p>
    {#if https}
      <h3 class="cert-title">{t('cert-details-title')}</h3>
      {#if certificate}
        <dl class="cert" data-testid="certificate-details">
          <dt>{t('cert-subject')}</dt>
          <dd>{certificate.subject}</dd>
          <dt>{t('cert-issuer')}</dt>
          <dd>{certificate.issuer}</dd>
          <dt>{t('cert-valid-from')}</dt>
          <dd>{formatDateLong(certificate.validFromMs, getLanguage())}</dd>
          <dt>{t('cert-valid-until')}</dt>
          <dd>{formatDateLong(certificate.validToMs, getLanguage())}</dd>
          <dt>{t('cert-fingerprint')}</dt>
          <dd class="fingerprint">{certificate.sha256Fingerprint}</dd>
        </dl>
      {:else}
        <p class="unavailable" data-testid="certificate-unavailable">{t('cert-details-unavailable')}</p>
      {/if}
    {/if}
  </Popover>
</div>

<style>
  .indicator-wrap {
    position: relative;
    display: flex;
  }
  .indicator {
    display: inline-flex;
    align-items: center;
    gap: 0.375rem;
    min-height: 2rem;
    min-width: 2rem;
    padding: 0.25rem 0.5rem;
    border: 1px solid transparent;
    border-radius: 1rem;
    background: transparent;
    color: var(--vb-text);
    font-size: 0.875rem;
    white-space: nowrap;
  }
  .indicator:hover {
    background: var(--vb-hover);
  }
  .indicator.warn {
    color: var(--vb-danger);
    font-weight: 600;
  }
  .title {
    display: flex;
    align-items: center;
    gap: 0.5rem;
    margin: 0 0 0.5rem;
    font-size: 1rem;
  }
  .title.warn {
    color: var(--vb-danger);
  }
  .description {
    margin: 0 0 0.75rem;
  }
  .cert-title {
    margin: 0.75rem 0 0.25rem;
    font-size: 0.9375rem;
  }
  .cert {
    display: grid;
    grid-template-columns: max-content minmax(0, 1fr);
    gap: 0.25rem 0.75rem;
    margin: 0;
  }
  .cert dt {
    color: var(--vb-text-muted);
  }
  .cert dd {
    margin: 0;
    overflow-wrap: anywhere;
  }
  .fingerprint {
    font-family: ui-monospace, 'DejaVu Sans Mono', monospace;
    font-size: 0.8125rem;
  }
  .unavailable {
    margin: 0;
  }
  @media (forced-colors: active) {
    .indicator {
      border-color: ButtonText;
    }
  }
</style>
