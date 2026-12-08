// State of the new-tab page (vietbrowser://newtab/). It may read only the settings subset granted
// to it (`general.language`, `search.defaultEngine`; grant matrix), its top sites
// (`history.top`), and submit searches like the omnibox (`omnibox.submit`).
import type { Disposition, TopSite } from '../../protocol';
import { applyLanguage } from '../../lib/bootstrap';
import type { ProtocolClient } from '../../lib/protocol/client';
import { nfc } from '../../lib/text/fold';
import type { PageModel } from '../start';

const TOP_SITES = 8;

export class NewTabModel implements PageModel {
  readonly client: ProtocolClient;
  sites = $state<TopSite[]>([]);
  searchEngine = $state('google');

  constructor(client: ProtocolClient) {
    this.client = client;
    client.on('history.changed', () => void this.loadSites());
    client.on('settings.changed', ({ key, value }) => {
      if (key === 'general.language') applyLanguage(value);
      if (key === 'search.defaultEngine' && typeof value === 'string') this.searchEngine = value;
    });
  }

  async load(): Promise<void> {
    const r = await this.client.command('settings.get', { keys: ['general.language', 'search.defaultEngine'] });
    for (const s of r.settings) {
      if (s.key === 'general.language') applyLanguage(s.value);
      if (s.key === 'search.defaultEngine' && typeof s.value === 'string') this.searchEngine = s.value;
    }
    await this.loadSites();
  }

  async loadSites(): Promise<void> {
    const r = await this.client.command('history.top', { limit: TOP_SITES });
    this.sites = r.sites;
  }

  private get tabId(): number {
    return this.client.context.tabId ?? 0;
  }

  submit(text: string, disposition: Disposition) {
    const { windowId } = this.client.context;
    return this.client.command('omnibox.submit', { windowId, tabId: this.tabId, text: nfc(text).trim(), disposition });
  }

  open(url: string, disposition: Disposition) {
    const { windowId } = this.client.context;
    return this.client.command('nav.open', { windowId, tabId: this.tabId, url, disposition });
  }

  remove(url: string) {
    return this.client.command('omnibox.removeSuggestion', { url });
  }
}
