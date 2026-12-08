// Chooses the transport for a view (design D7).
//
// - Production build: the chrome uses Tauri IPC (`./protocol/tauri.ts`); internal pages and
//   overlays use the per-view engine channel (`./protocol/engine-channel.ts`).
// - `mock` build mode (`npm run dev`, the Playwright suite): the in-page mock protocol server. The
//   dynamic import keeps the mock out of the production bundle.
import type { Component } from 'svelte';
import { setLanguage, type Lang } from './i18n';
import { EngineChannelTransport } from './protocol/engine-channel';
import { TauriTransport } from './protocol/tauri';
import type { Transport, ViewKind } from './protocol/transport';

export interface Connection {
  transport: Transport;
  /** Mock build only: the simulated content view drawn under the chrome's content area. */
  contentView?: Component<{ windowId: number }>;
}

export async function connect(kind: ViewKind): Promise<Connection> {
  if (import.meta.env.MODE === 'mock') {
    const { connectMock } = await import('./mock');
    const c = connectMock(kind);
    return { transport: c.transport, contentView: c.contentView };
  }
  const transport = kind === 'chrome' ? await TauriTransport.connect() : await EngineChannelTransport.connect(kind);
  return { transport };
}

/** The UI language from `<html lang>` (set by the internal-scheme handler, UI-local). */
export function documentLanguage(): Lang {
  return document.documentElement.lang === 'en' ? 'en' : 'vi';
}

/** Applies a `general.language` value. */
export function applyLanguage(value: unknown): void {
  if (value === 'vi' || value === 'en') setLanguage(value);
}
