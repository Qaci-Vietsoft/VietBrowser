<script lang="ts">
  // Browser-owned interstitials (connection-security: certificate error interstitial, HTTPS-first
  // upgrade). Both name the host. The primary action goes back to safety; proceeding needs a
  // secondary action (behind "Advanced" for certificate errors) and is not offered at all when
  // the core says the host cannot be bypassed (HSTS).
  import type { CertErrorKind, InterstitialAction, InterstitialShow } from '../../protocol';
  import { t } from '../../lib/i18n';
  import Icon from '../../lib/ui/Icon.svelte';

  let { interstitial, onrespond }: { interstitial: InterstitialShow; onrespond: (action: InterstitialAction) => void } =
    $props();

  let advanced = $state(false);

  const CERT_ERROR: Record<CertErrorKind, string> = {
    expired: 'cert-error-expired',
    notYetValid: 'cert-error-not-yet-valid',
    untrustedIssuer: 'cert-error-untrusted-issuer',
    hostnameMismatch: 'cert-error-hostname-mismatch',
    revoked: 'cert-error-revoked',
    invalid: 'cert-error-invalid',
  };

  let host = $derived(interstitial.host);
</script>

{#if interstitial.kind === 'certificateError'}
  <section
    class="content-page danger"
    aria-labelledby="interstitial-title"
    data-testid="cert-interstitial"
    data-error={interstitial.error ?? 'invalid'}
  >
    <div class="content-page-body">
      <span class="big-icon"><Icon name="warning" /></span>
      <h1 id="interstitial-title">{t('cert-error-title')}</h1>
      <p>{t('cert-error-intro', { host })}</p>
      <p data-testid="cert-error-reason">{t(CERT_ERROR[interstitial.error ?? 'invalid'], { host })}</p>
      <div class="vb-actions start">
        <button type="button" class="vb-button primary" data-testid="interstitial-back" onclick={() => onrespond('goBack')}>
          {t('cert-error-back')}
        </button>
        <button
          type="button"
          class="vb-button"
          aria-expanded={advanced}
          aria-controls="interstitial-advanced"
          data-testid="interstitial-advanced"
          onclick={() => (advanced = !advanced)}
        >
          {t('cert-error-advanced')}
        </button>
      </div>
      <div id="interstitial-advanced" class="advanced" hidden={!advanced}>
        {#if interstitial.canProceed}
          <button type="button" class="vb-button link" data-testid="interstitial-proceed" onclick={() => onrespond('proceed')}>
            {t('cert-error-proceed', { host })}
          </button>
        {:else}
          <p data-testid="interstitial-hsts">{t('cert-error-hsts', { host })}</p>
        {/if}
      </div>
    </div>
  </section>
{:else}
  <section class="content-page" aria-labelledby="interstitial-title" data-testid="https-first-warning">
    <div class="content-page-body">
      <span class="big-icon"><Icon name="warning" /></span>
      <h1 id="interstitial-title">{t('https-first-title')}</h1>
      <p>{t('https-first-body', { host })}</p>
      <div class="vb-actions start">
        <button type="button" class="vb-button primary" data-testid="interstitial-back" onclick={() => onrespond('goBack')}>
          {t('https-first-back')}
        </button>
        {#if interstitial.canProceed}
          <button type="button" class="vb-button" data-testid="interstitial-proceed" onclick={() => onrespond('proceed')}>
            {t('https-first-continue')}
          </button>
        {/if}
      </div>
    </div>
  </section>
{/if}

<style>
  .advanced {
    margin-top: 1rem;
  }
  .advanced p {
    margin: 0;
  }
</style>
