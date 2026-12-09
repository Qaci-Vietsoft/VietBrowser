// Seed data for the mock protocol server (development and UI tests). Titles and URLs here are
// page-controlled data, never UI text.
import { MockServer, type MockPlatform } from './server';
import type { Lang } from '../i18n';

export const SITES = {
  news: 'https://vnexpress.net/',
  wiki: 'https://vi.wikipedia.org/wiki/%C4%90%C3%A0_N%E1%BA%B5ng',
  login: 'https://accounts.example.com.vn/login?x=1',
  noCert: 'https://nocert.example/',
  expired: 'https://expired.example/',
  hsts: 'https://hsts.example/',
  httpOnly: 'http://http-only.example/',
  plainHttp: 'http://plain.example/',
  unknownHost: 'https://khong-ton-tai.example/',
  untitled: 'https://untitled.example/',
  markup: 'https://markup.example/',
  maps: 'https://maps.example/',
} as const;

export const MARKUP_TITLE =
  '<img src=x onerror="window.__vbInjected=1"><script>window.__vbInjected=2</script><b>Đậm</b>';

const HOUR = 3_600_000;

/** Visit times relative to `now` in the local time zone: today, yesterday, and older days. */
export function visitTimes(now: number) {
  const midnight = new Date(now);
  midnight.setHours(0, 0, 0, 0);
  const sinceMidnight = now - midnight.getTime();
  // Today's visits stay after midnight even right after it; yesterday's is 22:00 yesterday.
  const today = (minutesAgo: number) => now - Math.min(minutesAgo * 60_000, Math.floor(sinceMidnight / 2));
  return {
    today,
    yesterday: midnight.getTime() - 2 * HOUR,
    daysAgo: (n: number) => midnight.getTime() - n * 24 * HOUR + 10 * HOUR,
  };
}

function seed(server: MockServer, now: number): void {
  const t = visitTimes(now);
  server.setPage(`host:nocert.example`, { title: 'Không có chứng chỉ', certificate: null });
  server.setPage(`host:expired.example`, { certError: 'expired' });
  server.setPage(`host:hsts.example`, { certError: 'expired', hsts: true });
  server.setPage(`host:http-only.example`, { httpOnly: true, title: 'Chỉ HTTP' });
  server.setPage(`host:plain.example`, { httpOnly: true, title: 'Trang HTTP' });
  server.setPage(`host:khong-ton-tai.example`, { error: 'nameNotResolved' });
  server.setPage(`host:refused.example`, { error: 'connectionRefused' });
  server.setPage(`host:untitled.example`, { title: '' });
  server.setPage(`host:markup.example`, { title: MARKUP_TITLE });
  server.setPage(`host:vnexpress.net`, { title: 'Tin tức - VnExpress' });
  server.setPage(`host:vi.wikipedia.org`, { title: 'Đà Nẵng – Wikipedia tiếng Việt' });
  server.setPage(`host:accounts.example.com.vn`, { title: 'Đăng nhập' });
  server.setPage(`host:maps.example`, { title: 'Bản đồ' });
  server.setPage(`host:tênmiền.vn`, { display: { host: 'tênmiền.vn', registrableDomain: 'tênmiền.vn' } });
  server.seedHistory([
    { url: SITES.news, title: 'Tin tức - VnExpress', visitMs: t.today(5) },
    { url: SITES.news, title: 'Tin tức - VnExpress', visitMs: t.today(40) },
    { url: SITES.news, title: 'Tin tức - VnExpress', visitMs: t.yesterday },
    { url: 'https://vnexpress.net/the-thao', title: 'Thể thao - VnExpress', visitMs: t.today(20) },
    { url: SITES.wiki, title: 'Đà Nẵng - Wikipedia', visitMs: t.today(90) },
    { url: 'https://example.com/', title: 'Example Domain', visitMs: t.yesterday - HOUR },
    { url: 'https://monngon.example/pho', title: 'Hướng dẫn nấu phở', visitMs: t.daysAgo(3) },
    { url: 'https://dulich.example/da-lat', title: 'Đường sách Đà Lạt', visitMs: t.daysAgo(5) },
  ]);
}

export interface FixtureOptions {
  fixture?: string;
  platform?: MockPlatform;
  language?: Lang;
  now?: number;
  /** For an internal page view: window 1 holds one tab showing this page. */
  pageUrl?: string;
}

/** A mock server with the named fixture: `default` (three tabs), `single`, `empty-history`. */
export function createFixtureServer(options: FixtureOptions = {}): MockServer {
  const server = new MockServer({ platform: options.platform ?? 'linux', language: options.language ?? 'vi' });
  const now = options.now ?? Date.now();
  seed(server, now);
  if (options.pageUrl) {
    if (options.fixture === 'empty-history') server.deleteAllHistory();
    server.createWindow([options.pageUrl]);
    return server;
  }
  switch (options.fixture ?? 'default') {
    case 'single':
      server.createWindow([SITES.news]);
      break;
    case 'empty-history':
      server.createWindow([SITES.news]);
      server.deleteAllHistory();
      break;
    default:
      server.createWindow([SITES.news, SITES.wiki, SITES.login], 0);
  }
  return server;
}
