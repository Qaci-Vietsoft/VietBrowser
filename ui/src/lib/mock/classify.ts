// A small stand-in for vb-omnibox used only by the mock protocol server: omnibox input
// classification, search URLs and the host display policy. The real rules live in Rust
// (crates/vb-omnibox) and are tested there; UI tests only need plausible, deterministic results.
import { nfc } from '../text/fold';
import type { UrlDisplay } from '../protocol/local';

/** Public suffixes known to the mock (longest match wins). */
const SUFFIXES = [
  'com.vn',
  'edu.vn',
  'gov.vn',
  'net.vn',
  'org.vn',
  'co.uk',
  'vn',
  'com',
  'net',
  'org',
  'io',
  'dev',
  'edu',
  'gov',
  'uk',
  'example',
  'test',
];

const IPV4 = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/u;

function isPrivateIpv4(host: string): boolean {
  const m = IPV4.exec(host);
  if (!m) return false;
  const [a, b] = [Number(m[1]), Number(m[2])];
  return a === 10 || a === 127 || (a === 192 && b === 168) || (a === 172 && b >= 16 && b <= 31);
}

/** The registrable domain of an ASCII or Unicode host, or `undefined`. */
export function registrableDomain(host: string): string | undefined {
  const h = host.toLowerCase().replace(/\.$/u, '');
  if (IPV4.test(h) || h.startsWith('[') || !h.includes('.')) return undefined;
  const suffix = SUFFIXES.filter((s) => h === s || h.endsWith(`.${s}`)).sort((a, b) => b.length - a.length)[0];
  if (!suffix || h === suffix) return undefined;
  const labels = h.slice(0, h.length - suffix.length - 1).split('.');
  return `${labels[labels.length - 1]}.${suffix}`;
}

/** The mock's host display policy for a URL. */
export function displayFor(url: string): UrlDisplay | undefined {
  let host: string;
  try {
    host = new URL(url).hostname;
  } catch {
    return undefined;
  }
  if (!host) return undefined;
  const domain = registrableDomain(host);
  return domain ? { host, registrableDomain: domain } : { host };
}

export type Classified = { kind: 'url'; url: string } | { kind: 'search'; text: string };

function hasKnownSuffix(host: string): boolean {
  return registrableDomain(host) !== undefined;
}

/** Classifies submitted omnibox text (simplified `vb_omnibox::classify`). */
export function classify(input: string): Classified {
  const text = nfc(input.trim());
  if (text === '' || /^javascript:/iu.test(text) || /^vbscript:/iu.test(text)) {
    return { kind: 'search', text };
  }
  if (/^vietbrowser:\/\//iu.test(text)) return { kind: 'url', url: text.toLowerCase() };
  if (/^[a-z][a-z0-9+.-]*:\/\//iu.test(text)) {
    try {
      return { kind: 'url', url: new URL(text.replace(/ /gu, '%20')).href };
    } catch {
      return { kind: 'search', text };
    }
  }
  if (/\s/u.test(text)) return { kind: 'search', text };
  const m = /^([^/:?#]+)(:\d+)?([/?#].*)?$/u.exec(text);
  if (!m) return { kind: 'search', text };
  const host = (m[1] ?? '').toLowerCase();
  const scheme = host === 'localhost' || isPrivateIpv4(host) ? 'http' : 'https';
  if (host === 'localhost' || IPV4.test(host) || hasKnownSuffix(host)) {
    try {
      return { kind: 'url', url: new URL(`${scheme}://${text}`).href };
    } catch {
      return { kind: 'search', text };
    }
  }
  return { kind: 'search', text };
}

/** The search URL for `text` with an OpenSearch template (`{searchTerms}`). */
export function searchUrl(template: string, text: string): string {
  return template.replace('{searchTerms}', encodeURIComponent(nfc(text)));
}

/** Whether `host` is exempt from HTTPS-first (local network). */
export function isLocalHost(host: string): boolean {
  return host === 'localhost' || isPrivateIpv4(host) || host.endsWith('.local');
}
