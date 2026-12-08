// The current UI language. It is reactive state: a component or effect that calls `t()` or
// `getLanguage()` updates when `setLanguage()` changes it, so a language switch applies live
// (browser-settings: language change applies live).
import { translate, type Lang, type MessageArgs } from './catalogs';

// Vietnamese until the core sends the UI language setting (the first-run decision is made in
// Rust by `vb_i18n::initial_language`).
let current = $state<Lang>('vi');

/** The current UI language. */
export function getLanguage(): Lang {
  return current;
}

/** Switches the UI language and the document language (used by screen readers). */
export function setLanguage(lang: Lang): void {
  current = lang;
  if (typeof document !== 'undefined') {
    document.documentElement.lang = lang;
  }
}

/** Formats the message `id` (or `message.attribute`) in the current UI language. */
export function t(id: string, args?: MessageArgs): string {
  return translate(current, id, args);
}
