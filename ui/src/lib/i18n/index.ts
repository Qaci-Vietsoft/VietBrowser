// The UI's i18n layer (design D10/D11): all user-visible text comes from here.
//
//   t('nav-back')                      -> text in the current language (reactive)
//   t('omnibox.placeholder')           -> an attribute of a message
//   t('error-timed-out.description', { host }) -> with arguments
//   setLanguage('en'), getLanguage()
//   formatDateLong(ms, getLanguage()), dayHeading(visitMs, nowMs, getLanguage())
export {
  LANGS,
  LOCALES,
  catalogSources,
  hasMessage,
  isolate,
  translate,
  type Lang,
  type MessageArgs,
} from './catalogs';
export { dayHeading, formatDateLong, formatDateShort, formatNumber, formatTime } from './format';
export { getLanguage, setLanguage, t } from './language.svelte';
