// Mirror of the settings schema in crates/vb-core/src/settings.rs (`SCHEMA`), used only by the
// mock protocol server. The UI itself never reads this file: the settings page renders what
// `settings.get` returns. `settings-schema.test.ts` compares it with the Rust source so that the
// mock cannot drift from the core.

export type Rule = 'bool' | 'choice' | 'homePage' | 'searchTemplate';
export type Availability = 'always' | 'reputationService';

export interface MockSettingDef {
  key: string;
  section: string;
  options: readonly string[];
  rule: Rule;
  /** `null`: the first-run UI language. */
  default: boolean | string | null;
  restartRequired: boolean;
  /** The less safe value whose selection needs `confirmed: true`. */
  lessSafe: boolean | null;
  availability: Availability;
}

export const NEW_TAB_URL = 'vietbrowser://newtab/';

export const SCHEMA: readonly MockSettingDef[] = [
  {
    key: 'search.defaultEngine',
    section: 'search',
    options: ['google', 'bing', 'coccoc', 'custom'],
    rule: 'choice',
    default: 'google',
    restartRequired: false,
    lessSafe: null,
    availability: 'always',
  },
  {
    key: 'search.customTemplate',
    section: 'search',
    options: [],
    rule: 'searchTemplate',
    default: '',
    restartRequired: false,
    lessSafe: null,
    availability: 'always',
  },
  {
    key: 'startup.behavior',
    section: 'startup',
    options: ['newTab', 'homePage'],
    rule: 'choice',
    default: 'newTab',
    restartRequired: false,
    lessSafe: null,
    availability: 'always',
  },
  {
    key: 'general.homePage',
    section: 'startup',
    options: [],
    rule: 'homePage',
    default: NEW_TAB_URL,
    restartRequired: false,
    lessSafe: null,
    availability: 'always',
  },
  {
    key: 'newTab.content',
    section: 'startup',
    options: ['topSites', 'blank'],
    rule: 'choice',
    default: 'topSites',
    restartRequired: false,
    lessSafe: null,
    availability: 'always',
  },
  {
    key: 'general.language',
    section: 'languages',
    options: ['vi', 'en'],
    rule: 'choice',
    default: null,
    restartRequired: false,
    lessSafe: null,
    availability: 'always',
  },
  {
    key: 'general.contentLanguages',
    section: 'languages',
    options: ['auto', 'vi,en', 'en,vi'],
    rule: 'choice',
    default: 'auto',
    restartRequired: false,
    lessSafe: null,
    availability: 'always',
  },
  {
    key: 'privacy.reputationChecking',
    section: 'privacy',
    options: [],
    rule: 'bool',
    default: true,
    restartRequired: false,
    lessSafe: false,
    availability: 'reputationService',
  },
];

/** Built-in search engines (`vb_omnibox::BUILTIN_ENGINES`): id and search template. */
export const BUILTIN_ENGINES: Readonly<Record<string, string>> = {
  google: 'https://www.google.com/search?q={searchTerms}',
  bing: 'https://www.bing.com/search?q={searchTerms}',
  coccoc: 'https://coccoc.com/search?query={searchTerms}',
};

/** Keys the new-tab page may read (`vb_security::grants::NEW_TAB_READABLE_SETTINGS`). */
export const NEW_TAB_READABLE_SETTINGS: readonly string[] = ['general.language', 'search.defaultEngine'];
