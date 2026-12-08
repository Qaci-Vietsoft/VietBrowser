// Entry point of the mock protocol (build mode `mock` only; see src/lib/bootstrap.ts). Reads
// the fixture options from the page URL:
//
//   ?fixture=default|single|empty-history   seed data (src/lib/mock/fixtures.ts)
//   ?fixture=unlabeled-control               default data plus a seeded accessibility defect
//   &platform=linux|windows                  whether a reputation service exists
//   &lang=vi|en                              the UI language setting (default vi)
//
// and exposes the server to tests as `window.__vbMock` (development and test builds only).
import { mount, type Component } from 'svelte';
import type { InternalPage } from '../../protocol';
import type { ViewContext, ViewKind } from '../protocol/transport';
import { setCurrentServer } from './current';
import { createFixtureServer, SITES } from './fixtures';
import { MockServer, type MockPlatform } from './server';
import SimulatedContentView from './SimulatedContentView.svelte';
import { MockTransport } from './transport';
import UnlabeledControlFixture from './UnlabeledControlFixture.svelte';

export { MockServer, MockTransport, SITES, createFixtureServer };

declare global {
  interface Window {
    __vbMock?: { server: MockServer; sites: typeof SITES };
  }
}

const PAGE_URL: Record<InternalPage, string> = {
  settings: 'vietbrowser://settings/',
  history: 'vietbrowser://history/',
  newTab: 'vietbrowser://newtab/',
};

export interface MockConnection {
  transport: MockTransport;
  server: MockServer;
  contentView: Component<{ windowId: number }>;
}

export function connectMock(kind: ViewKind): MockConnection {
  const params = new URLSearchParams(window.location.search);
  const platform: MockPlatform = params.get('platform') === 'windows' ? 'windows' : 'linux';
  const language = params.get('lang') === 'en' ? 'en' : 'vi';
  const fixture = params.get('fixture') ?? 'default';
  // The internal-scheme handler serves pages with the UI language in <html lang> (UI-local).
  document.documentElement.lang = language;
  const pageUrl = kind === 'chrome' ? undefined : PAGE_URL[kind];
  const server = createFixtureServer(
    pageUrl === undefined ? { fixture, platform, language } : { fixture, platform, language, pageUrl },
  );
  setCurrentServer(server);
  const windowId = 1;
  const context: ViewContext =
    kind === 'chrome' ? { kind, windowId } : { kind, windowId, tabId: server.activeTabId(windowId) };
  window.__vbMock = { server, sites: SITES };
  if (fixture === 'unlabeled-control') {
    const host = document.createElement('div');
    document.body.append(host);
    mount(UnlabeledControlFixture, { target: host });
  }
  return { transport: new MockTransport(server, context), server, contentView: SimulatedContentView };
}
