// State of the settings page (browser-settings: settings page). Values come only from the core
// (`settings.get`, `settings.changed`); every change is a `settings.set` that the core validates.
//
// Less-safe changes (browser-settings: security-sensitive settings require confirmation): the
// page sends the change without `confirmed`; the core refuses a less-safe value with `CONFLICT`
// (field = the key); the page then asks the user and, after confirmation, sends it again with
// `confirmed: true`. The page never decides on its own which values are less safe.
import type { JsonValue, SettingEntry } from '../../protocol';
import { applyLanguage } from '../../lib/bootstrap';
import { ProtocolError, type ProtocolClient } from '../../lib/protocol/client';
import type { PageModel } from '../start';

export type SetResult =
  | { ok: true }
  | { ok: false; reason: 'needsConfirmation' }
  | { ok: false; reason: 'invalid' | 'failed'; code: string };

export class SettingsModel implements PageModel {
  readonly client: ProtocolClient;
  entries = $state<SettingEntry[]>([]);
  /** Per key: the error code of the last rejected change (cleared by a successful one). */
  errors = $state<Record<string, string>>({});

  constructor(client: ProtocolClient) {
    this.client = client;
    client.on('settings.changed', ({ key, value }) => {
      if (key === 'general.language') applyLanguage(value);
      const entry = this.entry(key);
      if (entry) entry.value = value;
      // `isDefault` is not part of the event; re-read the entries.
      void this.load();
    });
  }

  entry(key: string): SettingEntry | undefined {
    return this.entries.find((e) => e.key === key);
  }

  async load(): Promise<void> {
    const r = await this.client.command('settings.get', { keys: [] });
    this.entries = r.settings;
    applyLanguage(this.entry('general.language')?.value);
  }

  async set(key: string, value: JsonValue, confirmed = false): Promise<SetResult> {
    try {
      await this.client.command('settings.set', { key, value, confirmed });
      const errors = { ...this.errors };
      delete errors[key];
      this.errors = errors;
      const entry = this.entry(key);
      if (entry) entry.value = value;
      return { ok: true };
    } catch (e) {
      if (!(e instanceof ProtocolError)) throw e;
      if (e.code === 'CONFLICT' && !confirmed) return { ok: false, reason: 'needsConfirmation' };
      this.errors = { ...this.errors, [key]: e.code };
      return { ok: false, reason: e.code === 'VALIDATION' ? 'invalid' : 'failed', code: e.code };
    }
  }

  async reset(section: string): Promise<void> {
    await this.client.command('settings.reset', { section });
    const errors = { ...this.errors };
    for (const e of this.entries) if (e.section === section) delete errors[e.key];
    this.errors = errors;
    await this.load();
  }
}
