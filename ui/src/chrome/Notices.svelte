<script lang="ts">
  // Browser notices that are not tied to a page (`notice.show`): settings or history reset,
  // a tab that could not be created, automatic recovery stopped. They are part of the chrome
  // header, so the content area shrinks while one is shown.
  import type { NoticeKind } from '../protocol';
  import { t } from '../lib/i18n';
  import Icon from '../lib/ui/Icon.svelte';
  import type { ChromeState } from './state.svelte';

  let { chrome }: { chrome: ChromeState } = $props();

  const MESSAGE: Record<NoticeKind, string> = {
    settingsReset: 'notice-settings-reset',
    historyReset: 'notice-history-reset',
    tabCreationFailed: 'notice-tab-creation-failed',
    recoveryStopped: 'notice-recovery-stopped',
  };
</script>

<div class="notices" role="status">
  {#each chrome.notices as notice (notice)}
    <div class="notice" data-testid="notice" data-notice={notice}>
      <Icon name="info" />
      <p class="text">{t(MESSAGE[notice])}</p>
      {#if notice === 'recoveryStopped'}
        <button type="button" class="vb-button primary" onclick={() => chrome.restart()}>{t('notice-restart')}</button>
      {/if}
      <button type="button" class="vb-button" onclick={() => chrome.dismissNotice(notice)}>{t('notice-dismiss')}</button>
    </div>
  {/each}
</div>

<style>
  .notices:empty {
    display: none;
  }
  .notice {
    display: flex;
    align-items: center;
    flex-wrap: wrap;
    gap: 0.75rem;
    padding: 0.5rem 1rem;
    border-top: 1px solid var(--vb-divider);
    background: #fef7e0;
    color: var(--vb-text);
  }
  .text {
    flex: 1 1 20rem;
    margin: 0;
  }
  @media (forced-colors: active) {
    .notice {
      border: 1px solid CanvasText;
    }
  }
</style>
