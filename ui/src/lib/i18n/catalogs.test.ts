import { describe, expect, it } from 'vitest';
import { LANGS, catalogSources, hasMessage, isolate, translate } from './catalogs';

describe('catalogs', () => {
  it('bundles the shared locales/<lang>/*.ftl files for both languages', () => {
    for (const lang of LANGS) {
      expect(catalogSources(lang).length).toBeGreaterThanOrEqual(3);
    }
    expect(hasMessage('vi', 'history-today')).toBe(true);
    expect(hasMessage('en', 'omnibox.placeholder')).toBe(true);
    expect(hasMessage('en', 'omnibox')).toBe(false);
    expect(hasMessage('en', 'no-such-message')).toBe(false);
  });

  it('formats messages, attributes and terms', () => {
    expect(translate('vi', 'nav-back')).toBe('Quay lại');
    expect(translate('en', 'nav-back')).toBe('Back');
    expect(translate('vi', 'omnibox.placeholder')).toBe('Tìm kiếm hoặc nhập địa chỉ');
    expect(translate('vi', 'menu-about')).toBe('Giới thiệu về VietBrowser');
    expect(translate('en', 'app-name')).toBe('VietBrowser');
  });

  it('interpolates arguments without bidi isolation marks', () => {
    expect(translate('vi', 'error-connection-refused.description', { host: 'example.com' })).toBe(
      'example.com đã từ chối kết nối.',
    );
    expect(translate('en', 'tab-count', { count: 1 })).toBe('1 tab');
    expect(translate('en', 'tab-count', { count: 4 })).toBe('4 tabs');
    expect(translate('vi', 'tab-count', { count: 4 })).toBe('4 thẻ');
  });

  it('isolates page-controlled text only when asked', () => {
    expect(translate('vi', 'dialog-origin-says', { origin: isolate('https://مثال.example') })).toBe(
      '⁨https://مثال.example⁩ cho biết',
    );
  });

  it('falls back to the id for an unknown message instead of throwing', () => {
    expect(translate('vi', 'no-such-message')).toBe('no-such-message');
    expect(translate('vi', 'omnibox.no-such-attribute')).toBe('omnibox.no-such-attribute');
    expect(translate('en', 'error-timed-out.description')).toBe('{$host} took too long to respond.');
  });
});
