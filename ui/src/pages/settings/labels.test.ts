import { describe, expect, it } from 'vitest';
import { SCHEMA } from '../../lib/mock/settings-schema';
import { SECTION_LABEL, SECTIONS, SETTING_TEXT, settingMatches } from './labels';
import { hasMessage, LANGS } from '../../lib/i18n';

describe('settings labels', () => {
  // The mock schema mirrors crates/vb-core/src/settings.rs (src/lib/mock/drift.test.ts).
  it('label every setting of the schema and every section in both languages', () => {
    for (const { key, section } of SCHEMA) {
      expect(SECTIONS as readonly string[]).toContain(section);
      const text = SETTING_TEXT[key];
      expect(text, key).toBeDefined();
      for (const lang of LANGS) {
        expect(hasMessage(lang, text!.label), `${lang} ${text!.label}`).toBe(true);
        for (const id of Object.values(text!.options ?? {})) expect(hasMessage(lang, id), `${lang} ${id}`).toBe(true);
        if (text!.error) expect(hasMessage(lang, text!.error)).toBe(true);
      }
    }
    for (const section of SECTIONS) for (const lang of LANGS) expect(hasMessage(lang, SECTION_LABEL[section])).toBe(true);
  });

  it('search matches setting names in either language, without diacritics', () => {
    expect(settingMatches('search.defaultEngine', 'search', 'tìm kiếm')).toBe(true);
    expect(settingMatches('search.defaultEngine', 'search', 'search engine')).toBe(true);
    expect(settingMatches('search.defaultEngine', 'search', 'cong cu')).toBe(true);
    expect(settingMatches('general.homePage', 'startup', 'home page')).toBe(true);
    expect(settingMatches('general.homePage', 'startup', 'tìm kiếm')).toBe(false);
    expect(settingMatches('privacy.reputationChecking', 'privacy', 'smartscreen')).toBe(true);
    expect(settingMatches('general.language', 'languages', 'English')).toBe(true);
    expect(settingMatches('general.language', 'languages', '')).toBe(true);
  });
});
