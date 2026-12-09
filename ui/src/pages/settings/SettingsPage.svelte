<script lang="ts">
  // The settings page (vietbrowser://settings/; browser-settings: settings page). Lists every
  // setting the core reports, grouped by section, with a search over setting names in both UI
  // languages, a reset per section, confirmation of less-safe changes, and the "protection
  // unavailable" notice where the platform has no reputation service (safe-browsing).
  import type { JsonValue, SettingEntry } from '../../protocol';
  import { t } from '../../lib/i18n';
  import ConfirmDialog from '../ConfirmDialog.svelte';
  import { SECTION_LABEL, SECTIONS, SETTING_TEXT, settingMatches, type Section } from './labels';
  import type { SettingsModel } from './model.svelte';

  let { model }: { model: SettingsModel } = $props();

  let query = $state('');
  let resetDialog: ConfirmDialog | undefined = $state();
  let reputationDialog: ConfirmDialog | undefined = $state();
  let resetSection = $state<Section>('search');
  /** Draft values of text settings while the user edits them (committed on change). */
  let drafts = $state<Record<string, string>>({});

  const PRIVACY_STATEMENT = 'https://privacy.microsoft.com/privacystatement';

  function visible(section: Section): SettingEntry[] {
    return model.entries.filter((e) => e.section === section && SETTING_TEXT[e.key] && settingMatches(e.key, section, query));
  }

  let shown = $derived(SECTIONS.map((s) => ({ section: s, entries: visible(s) })).filter((g) => g.entries.length > 0));

  async function change(entry: SettingEntry, value: JsonValue, control?: HTMLInputElement | HTMLSelectElement) {
    const key = entry.key;
    let r = await model.set(key, value);
    if (!r.ok && r.reason === 'needsConfirmation') {
      r = (await reputationDialog?.ask()) ? await model.set(key, value, true) : r;
    }
    if (r.ok) {
      drafts = without(drafts, key);
      return;
    }
    // Not saved: a checkbox or a list shows the stored value again (text keeps the user's input
    // next to the error so it can be corrected).
    await model.load();
    const stored = model.entry(key)?.value;
    if (control instanceof HTMLInputElement && control.type === 'checkbox') control.checked = stored === true;
    else if (control instanceof HTMLSelectElement) control.value = String(stored);
  }

  async function askReset(section: Section) {
    resetSection = section;
    if (await resetDialog?.ask()) {
      await model.reset(section);
      const keys = new Set(model.entries.filter((e) => e.section === section).map((e) => e.key));
      drafts = Object.fromEntries(Object.entries(drafts).filter(([k]) => !keys.has(k)));
    }
  }

  function without<T>(record: Record<string, T>, key: string): Record<string, T> {
    const copy = { ...record };
    delete copy[key];
    return copy;
  }

  function errorText(entry: SettingEntry): string {
    const code = model.errors[entry.key];
    if (!code) return '';
    const id = SETTING_TEXT[entry.key]?.error;
    return code === 'VALIDATION' && id ? t(id) : t('settings-error-generic');
  }

  function textValue(entry: SettingEntry): string {
    return drafts[entry.key] ?? (typeof entry.value === 'string' ? entry.value : '');
  }

  function controlId(key: string): string {
    return `setting-${key.replace(/[^a-zA-Z0-9]/gu, '-')}`;
  }
</script>

<svelte:head>
  <title>{t('settings-title')}</title>
</svelte:head>

<div class="page">
  <header class="page-header">
    <h1 id="settings-title">{t('settings-title')}</h1>
    <input
      type="search"
      class="vb-input search"
      aria-label={t('settings-search.aria-label')}
      placeholder={t('settings-search.placeholder')}
      data-testid="settings-search"
      bind:value={query}
    />
  </header>
  <main class="page-main" aria-labelledby="settings-title">
    {#each shown as group (group.section)}
      {@const headingId = `section-${group.section}`}
      <section class="section" aria-labelledby={headingId} data-testid="settings-section" data-section={group.section}>
        <div class="section-head">
          <h2 id={headingId}>{t(SECTION_LABEL[group.section])}</h2>
          <button
            type="button"
            class="vb-button"
            aria-label={t('settings-reset-section-named.aria-label', { section: t(SECTION_LABEL[group.section]) })}
            data-testid="settings-reset-section"
            onclick={() => askReset(group.section)}
          >
            {t('settings-reset-section')}
          </button>
        </div>
        {#each group.entries as entry (entry.key)}
          {@const text = SETTING_TEXT[entry.key]}
          {@const id = controlId(entry.key)}
          {@const error = errorText(entry)}
          {#if text}
            <div class="setting" data-testid="setting" data-key={entry.key}>
              {#if entry.key === 'privacy.reputationChecking' && !entry.available}
                <div class="unavailable" role="note" data-testid="settings-protection-unavailable">
                  <p class="label">{t('settings-protection-unavailable')}</p>
                  <p class="description">{t('settings-protection-unavailable.description')}</p>
                </div>
              {:else if entry.kind.type === 'bool'}
                <div class="bool">
                  <input
                    {id}
                    type="checkbox"
                    checked={entry.value === true}
                    aria-describedby={entry.key === 'privacy.reputationChecking' ? `${id}-disclosure` : undefined}
                    data-testid="setting-control"
                    onchange={(e) => change(entry, e.currentTarget.checked, e.currentTarget)}
                  />
                  <label for={id}>{t(text.label)}</label>
                </div>
                {#if entry.key === 'privacy.reputationChecking'}
                  <p class="description" id="{id}-disclosure">{t('settings-reputation-disclosure')}</p>
                  <p class="description">
                    <a href={PRIVACY_STATEMENT} rel="noreferrer">{t('settings-reputation-privacy-link')}</a>
                  </p>
                {/if}
              {:else if entry.kind.type === 'choice'}
                <label class="label" for={id}>{t(text.label)}</label>
                {#if text.description}<p class="description" id="{id}-description">{t(`${text.label}.description`)}</p>{/if}
                <select
                  {id}
                  class="vb-input select"
                  aria-describedby={text.description ? `${id}-description` : undefined}
                  data-testid="setting-control"
                  value={entry.value}
                  onchange={(e) => change(entry, e.currentTarget.value, e.currentTarget)}
                >
                  {#each entry.kind.options as option (option)}
                    <option value={option} lang={text.optionLang?.[option]}>{t(text.options?.[option] ?? option)}</option>
                  {/each}
                </select>
              {:else}
                <label class="label" for={id}>{t(text.label)}</label>
                {#if text.description}<p class="description" id="{id}-description">{t(`${text.label}.description`)}</p>{/if}
                <input
                  {id}
                  type="text"
                  inputmode="url"
                  class="vb-input"
                  spellcheck="false"
                  placeholder={text.placeholder ? t(`${text.label}.placeholder`) : undefined}
                  aria-invalid={error ? 'true' : undefined}
                  aria-describedby={[text.description ? `${id}-description` : '', error ? `${id}-error` : ''].filter(Boolean).join(' ') ||
                    undefined}
                  data-testid="setting-control"
                  value={textValue(entry)}
                  oninput={(e) => (drafts = { ...drafts, [entry.key]: e.currentTarget.value })}
                  onchange={(e) => change(entry, e.currentTarget.value.normalize('NFC').trim())}
                />
                {#if error}<p class="error" id="{id}-error" data-testid="setting-error">{error}</p>{/if}
              {/if}
              {#if entry.restartRequired && !entry.isDefault}
                <p class="description">{t('settings-restart-required')}</p>
              {/if}
              {#if error && entry.kind.type !== 'text'}<p class="error" data-testid="setting-error">{error}</p>{/if}
            </div>
          {/if}
        {/each}
      </section>
    {:else}
      <p class="empty" role="status" data-testid="settings-no-results">{t('settings-no-results', { query })}</p>
    {/each}
  </main>
</div>

<ConfirmDialog
  bind:this={resetDialog}
  id="settings-reset-dialog"
  testid="settings-reset-dialog"
  title={t(SECTION_LABEL[resetSection])}
  confirmLabel={t('settings-reset')}
  cancelLabel={t('settings-cancel')}
>
  <p>{t('settings-reset-confirm')}</p>
</ConfirmDialog>

<ConfirmDialog
  bind:this={reputationDialog}
  id="settings-reputation-dialog"
  testid="settings-reputation-dialog"
  title={t('settings-reputation-disable-title')}
  confirmLabel={t('settings-reputation-disable-confirm')}
  cancelLabel={t('settings-cancel')}
  danger
>
  <p>{t('settings-reputation-disable-body')}</p>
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
    margin-bottom: 1.5rem;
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
  .section {
    margin-bottom: 1.5rem;
    padding: 1rem 1.25rem;
    border: 1px solid var(--vb-divider);
    border-radius: var(--vb-radius);
  }
  .section-head {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 0.5rem;
    margin-bottom: 0.5rem;
  }
  .section-head h2 {
    margin: 0;
    font-size: 1.125rem;
  }
  .setting {
    padding: 0.75rem 0;
    border-top: 1px solid var(--vb-divider);
  }
  .label {
    display: block;
    margin: 0 0 0.25rem;
    font-weight: 600;
  }
  .bool {
    display: flex;
    align-items: flex-start;
    gap: 0.5rem;
    font-weight: 600;
  }
  .bool input {
    width: 1.25rem;
    height: 1.25rem;
    margin: 0.1rem 0 0;
    flex: none;
  }
  .description {
    margin: 0.25rem 0 0.5rem;
    color: var(--vb-text-muted);
    overflow-wrap: anywhere;
  }
  .select {
    width: auto;
    max-width: 100%;
  }
  .error {
    margin: 0.25rem 0 0;
    color: var(--vb-danger);
  }
  .unavailable {
    padding: 0.75rem 1rem;
    border-left: 0.25rem solid var(--vb-danger);
    background: #fdf1f0;
  }
  .unavailable p {
    margin: 0;
  }
  .unavailable .description {
    margin-top: 0.25rem;
    color: var(--vb-text);
  }
  a {
    color: var(--vb-accent);
  }
  @media (forced-colors: active) {
    .unavailable {
      border: 2px solid CanvasText;
      border-left-width: 0.25rem;
    }
    .error {
      color: CanvasText;
    }
  }
</style>
