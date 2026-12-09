// Fluent catalogs shared with Rust (design D10): every `locales/<lang>/*.ftl` file at the
// repository root is bundled into the UI at build time through Vite `?raw` imports, so no
// catalog is fetched over the network. The localization check (`i18n-check`) guarantees the
// languages have the same messages; the ESLint rule `vb/no-raw-literals` keeps user-visible
// text out of the UI sources.
import { FluentBundle, FluentResource, type FluentVariable } from '@fluent/bundle';

/** A supported UI language. */
export type Lang = 'vi' | 'en';

/** Every supported language, Vietnamese first. */
export const LANGS: readonly Lang[] = ['vi', 'en'];

/** Formatting locale of each language; the same as `Lang::locale` in Rust. */
export const LOCALES: Readonly<Record<Lang, string>> = { vi: 'vi-VN', en: 'en-US' };

/** Arguments of a message, by variable name (without the `$`). */
export type MessageArgs = Record<string, FluentVariable>;

const SOURCES = import.meta.glob<string>('../../../../locales/*/*.ftl', {
  query: '?raw',
  import: 'default',
  eager: true,
});

/** The catalog sources of `lang` in file name order. */
export function catalogSources(lang: Lang): string[] {
  return Object.keys(SOURCES)
    .filter((path) => path.includes(`/locales/${lang}/`))
    .sort()
    .map((path) => SOURCES[path] ?? '');
}

// Bidi isolation marks are disabled: both languages are left-to-right, and the marks would
// end up in accessible names, test assertions and copied text. Interpolated text from web
// content that may be right-to-left (a page title, an IDN host) is wrapped with `isolate`.
function createBundle(lang: Lang): FluentBundle {
  const bundle = new FluentBundle(LOCALES[lang], { useIsolating: false });
  for (const source of catalogSources(lang)) {
    bundle.addResource(new FluentResource(source));
  }
  return bundle;
}

const bundles: Readonly<Record<Lang, FluentBundle>> = {
  vi: createBundle('vi'),
  en: createBundle('en'),
};

function pattern(lang: Lang, id: string) {
  const dot = id.indexOf('.');
  const message = bundles[lang].getMessage(dot < 0 ? id : id.slice(0, dot));
  return dot < 0 ? message?.value : message?.attributes[id.slice(dot + 1)];
}

/** Whether `lang` has the message `id` (or the attribute `message.attribute`) with text. */
export function hasMessage(lang: Lang, id: string): boolean {
  return Boolean(pattern(lang, id));
}

/**
 * Formats the message `id` (or the attribute `message.attribute`) in `lang`.
 *
 * Never throws: an unknown id returns the id itself (visible and searchable), and a missing
 * argument leaves its placeable as `{$name}`.
 */
export function translate(lang: Lang, id: string, args?: MessageArgs): string {
  const found = pattern(lang, id);
  if (!found) return id;
  return bundles[lang].formatPattern(found, args ?? null, []);
}

/** Wraps `text` in first-strong isolate marks (U+2068 ... U+2069), as `vb_i18n::isolate`. */
export function isolate(text: string): string {
  return `⁨${text}⁩`;
}
