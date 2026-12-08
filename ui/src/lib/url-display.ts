// How the omnibox shows a committed URL when it is not focused (omnibox/omnibox-display): the
// URL is split into parts so that the registrable domain can be emphasized. The host form and
// the registrable domain come from the core's host display policy (UI-local `display` field);
// the UI never guesses a registrable domain, because it has no Public Suffix List.
import type { UrlDisplay } from './protocol/local';

export interface UrlParts {
  /** Scheme and `://`, plus credentials if any (shown de-emphasized). */
  prefix: string;
  /** Subdomains before the registrable domain (de-emphasized). */
  subdomain: string;
  /** The emphasized part: the registrable domain, or the whole host without a policy result. */
  domain: string;
  /** Port, path, query and fragment (de-emphasized). */
  suffix: string;
}

const AUTHORITY = /^([a-z][a-z0-9+.-]*:\/\/)([^/?#]*)(.*)$/isu;

/** Splits `url` for display; `null` when the URL has no authority (`about:blank`, `data:`). */
export function splitUrl(url: string, display?: UrlDisplay): UrlParts | null {
  const m = AUTHORITY.exec(url);
  if (!m) return null;
  const scheme = m[1] ?? '';
  let authority = m[2] ?? '';
  const rest = m[3] ?? '';
  let credentials = '';
  const at = authority.lastIndexOf('@');
  if (at >= 0) {
    credentials = authority.slice(0, at + 1);
    authority = authority.slice(at + 1);
  }
  let host = authority;
  let port = '';
  const portMatch = /^(.*?)(:\d+)$/u.exec(authority);
  if (portMatch && !authority.endsWith(']')) {
    host = portMatch[1] ?? '';
    port = portMatch[2] ?? '';
  }
  const shownHost = display?.host ?? host;
  const domain = display?.registrableDomain;
  let subdomain = '';
  let emphasized = shownHost;
  const bare = shownHost.endsWith('.') ? shownHost.slice(0, -1) : shownHost;
  if (domain && (bare === domain || bare.endsWith(`.${domain}`))) {
    subdomain = bare.slice(0, bare.length - domain.length);
    emphasized = domain + shownHost.slice(bare.length);
  }
  return { prefix: scheme + credentials, subdomain, domain: emphasized, suffix: port + rest };
}

/** The text of the parts, as the omnibox shows it. */
export function displayText(url: string, display?: UrlDisplay): string {
  const parts = splitUrl(url, display);
  return parts ? parts.prefix + parts.subdomain + parts.domain + parts.suffix : url;
}

/** The host of a URL (for error pages and fallbacks), or the URL itself. */
export function hostOf(url: string): string {
  try {
    return new URL(url).hostname || url;
  } catch {
    return url;
  }
}
