// State of the history page (browsing-history: history page, delete history). Results come from
// the core (`history.query`); the search text is matched by the core (case- and
// diacritic-insensitive, literal), the page only normalizes it to NFC.
//
// The history page may not read settings (grant matrix): its language comes from `<html lang>`,
// set by the internal-scheme handler (UI-local), and follows `settings.changed`.
import type { DataKinds, HistoryEntry, TimeRange } from '../../protocol';
import { applyLanguage, documentLanguage } from '../../lib/bootstrap';
import { setLanguage } from '../../lib/i18n';
import type { ProtocolClient } from '../../lib/protocol/client';
import { nfc } from '../../lib/text/fold';
import type { PageModel } from '../start';

const PAGE_SIZE = 100;

export class HistoryModel implements PageModel {
  readonly client: ProtocolClient;
  entries = $state<HistoryEntry[]>([]);
  nextBefore = $state<number | undefined>(undefined);
  query = $state('');
  loaded = $state(false);
  /** Set after browsing data was cleared (the page shows a confirmation). */
  cleared = $state(false);
  private token = 0;

  constructor(client: ProtocolClient) {
    this.client = client;
    setLanguage(documentLanguage());
    client.on('history.changed', () => void this.load());
    client.on('settings.changed', ({ key, value }) => {
      if (key === 'general.language') applyLanguage(value);
    });
  }

  private request(before?: number) {
    const text = nfc(this.query).trim();
    return this.client.command('history.query', {
      limit: PAGE_SIZE,
      ...(text ? { text } : {}),
      ...(before !== undefined ? { before } : {}),
    });
  }

  async load(): Promise<void> {
    const token = ++this.token;
    const page = await this.request();
    if (token !== this.token) return; // a newer search replaced this one
    this.entries = page.entries;
    this.nextBefore = page.nextBefore;
    this.loaded = true;
  }

  async more(): Promise<void> {
    if (this.nextBefore === undefined) return;
    const token = this.token;
    const page = await this.request(this.nextBefore);
    if (token !== this.token) return;
    this.entries = [...this.entries, ...page.entries];
    this.nextBefore = page.nextBefore;
  }

  search(text: string): Promise<void> {
    this.query = text;
    return this.load();
  }

  async remove(id: number): Promise<void> {
    await this.client.command('history.delete', { ids: [id] });
  }

  open(url: string, disposition: 'currentTab' | 'newBackgroundTab' | 'newWindow') {
    const { windowId, tabId } = this.client.context;
    return this.client.command('nav.open', { windowId, url, disposition, ...(tabId !== undefined ? { tabId } : {}) });
  }

  async clear(range: TimeRange, kinds: DataKinds): Promise<void> {
    this.cleared = false;
    await this.client.command('browsingData.clear', { range, kinds });
    this.cleared = true;
  }
}
