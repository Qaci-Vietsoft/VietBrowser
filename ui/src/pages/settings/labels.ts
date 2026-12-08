// Catalog ids of the settings page: section names, setting labels and choice labels, keyed by
// the setting keys of `crates/vb-core/src/settings.rs` (mirrored for the mock in
// src/lib/mock/settings-schema.ts). The settings search matches these texts in both UI
// languages (browser-settings: settings page).
import { LANGS, translate } from '../../lib/i18n';
import { matchesAllWords } from '../../lib/text/fold';

export const SECTIONS = ['search', 'startup', 'languages', 'privacy'] as const;
export type Section = (typeof SECTIONS)[number];

export const SECTION_LABEL: Readonly<Record<Section, string>> = {
  search: 'settings-section-search',
  startup: 'settings-section-startup',
  languages: 'settings-section-languages',
  privacy: 'settings-section-privacy',
};

export interface SettingText {
  /** The setting's label (a message with optional `.description` / `.placeholder`). */
  label: string;
  description?: boolean;
  placeholder?: boolean;
  /** Choice settings: the label of each option. */
  options?: Readonly<Record<string, string>>;
  /** Text settings: the message shown when the core rejects the value. */
  error?: string;
  /** Choice options whose label is a language name (rendered with that `lang`). */
  optionLang?: Readonly<Record<string, string>>;
}

export const SETTING_TEXT: Readonly<Record<string, SettingText>> = {
  'search.defaultEngine': {
    label: 'settings-search-engine',
    description: true,
    options: {
      google: 'search-engine-google',
      bing: 'search-engine-bing',
      coccoc: 'search-engine-coccoc',
      custom: 'settings-search-engine-custom',
    },
  },
  'search.customTemplate': {
    label: 'settings-search-template',
    description: true,
    placeholder: true,
    error: 'settings-error-search-template',
  },
  'startup.behavior': {
    label: 'settings-startup',
    options: { newTab: 'settings-startup-new-tab', homePage: 'settings-startup-home-page' },
  },
  'general.homePage': {
    label: 'settings-home-page',
    placeholder: true,
    error: 'settings-error-home-page',
  },
  'newTab.content': {
    label: 'settings-new-tab-page',
    options: { topSites: 'settings-new-tab-page-top-sites', blank: 'settings-new-tab-page-blank' },
  },
  'general.language': {
    label: 'settings-ui-language',
    description: true,
    options: { vi: 'language-vi', en: 'language-en' },
    optionLang: { vi: 'vi', en: 'en' },
  },
  'general.contentLanguages': {
    label: 'settings-content-languages',
    description: true,
    options: {
      auto: 'settings-content-languages-auto',
      'vi,en': 'settings-content-languages-vi-en',
      'en,vi': 'settings-content-languages-en-vi',
    },
  },
  'privacy.reputationChecking': {
    label: 'settings-reputation',
  },
};

/** Extra searchable messages of a setting that are not part of its label (notices, disclosures). */
const EXTRA_TEXT: Readonly<Record<string, readonly string[]>> = {
  'privacy.reputationChecking': [
    'settings-reputation-disclosure',
    'settings-protection-unavailable',
    'settings-protection-unavailable.description',
  ],
};

/** Every text of `key` in both UI languages: label, description, option labels, notices. */
export function searchableText(key: string): string {
  const text = SETTING_TEXT[key];
  if (!text) return key;
  const ids = [text.label, ...Object.values(text.options ?? {}), ...(EXTRA_TEXT[key] ?? [])];
  if (text.description) ids.push(`${text.label}.description`);
  return LANGS.flatMap((lang) => ids.map((id) => translate(lang, id))).join('\n');
}

/** Whether the setting `key` in `section` matches the settings search `query`. */
export function settingMatches(key: string, section: Section, query: string): boolean {
  if (query.trim() === '') return true;
  const sectionText = LANGS.map((lang) => translate(lang, SECTION_LABEL[section])).join('\n');
  return matchesAllWords(`${sectionText}\n${searchableText(key)}`, query);
}
