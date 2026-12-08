import { describe, expect, it } from 'vitest';
import { displayText, hostOf, splitUrl } from './url-display';

describe('splitUrl', () => {
  it('emphasizes the registrable domain from the core display policy', () => {
    const parts = splitUrl('https://accounts.example.com.vn/login?x=1', {
      host: 'accounts.example.com.vn',
      registrableDomain: 'example.com.vn',
    });
    expect(parts).toEqual({ prefix: 'https://', subdomain: 'accounts.', domain: 'example.com.vn', suffix: '/login?x=1' });
  });

  it('emphasizes the whole host without a policy result (no guessing)', () => {
    expect(splitUrl('https://a.b.example.com.vn/x')).toEqual({ prefix: 'https://', subdomain: '', domain: 'a.b.example.com.vn', suffix: '/x' });
  });

  it('keeps credentials and the port out of the emphasized part', () => {
    const parts = splitUrl('https://user:pw@evil.example:8443/p', { host: 'evil.example', registrableDomain: 'evil.example' });
    expect(parts).toEqual({ prefix: 'https://user:pw@', subdomain: '', domain: 'evil.example', suffix: ':8443/p' });
  });

  it('ignores a registrable domain that does not belong to the host', () => {
    const parts = splitUrl('https://bank.example.attacker.test/', { host: 'bank.example.attacker.test', registrableDomain: 'bank.example' });
    expect(parts?.domain).toBe('bank.example.attacker.test');
  });

  it('shows the Unicode host form from the policy for IDNs', () => {
    expect(displayText('https://xn--tnmin-vxa3a.vn/', { host: 'tênmiền.vn', registrableDomain: 'tênmiền.vn' })).toBe('https://tênmiền.vn/');
  });

  it('returns null for URLs without an authority', () => {
    expect(splitUrl('about:blank')).toBeNull();
    expect(displayText('about:blank')).toBe('about:blank');
  });

  it('hostOf falls back to the text for invalid URLs', () => {
    expect(hostOf('https://vnexpress.net/a')).toBe('vnexpress.net');
    expect(hostOf('not a url')).toBe('not a url');
  });
});
