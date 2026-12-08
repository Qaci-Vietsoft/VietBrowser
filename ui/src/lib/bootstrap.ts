// Chooses the transport for a view (design D7). The `mock` build mode (`npm run dev`, the
// Playwright suite) uses the in-page mock protocol server; the dynamic import keeps the mock out
// of the production bundle. The Tauri IPC transport (chrome) and the per-view engine channel
// (overlays and internal pages on Linux) are added in Group 5.
import type { Component } from 'svelte';
import { setLanguage, type Lang } from './i18n';
import type { Transport, ViewKind } from './protocol/transport';

export interface Connection {
  transport: Transport;
  /** Mock build only: the simulated content view drawn under the chrome's content area. */
  contentView?: Component<{ windowId: number }>;
}

export class NoTransportError extends Error {
  constructor() {
    super('no transport for this build: the Tauri transport is added in Group 5 (use the mock build mode)');
    this.name = 'NoTransportError';
  }
}

export async function connect(kind: ViewKind): Promise<Connection> {
  if (import.meta.env.MODE === 'mock') {
    const { connectMock } = await import('./mock');
    const c = connectMock(kind);
    return { transport: c.transport, contentView: c.contentView };
  }
  throw new NoTransportError();
}

/** The UI language from `<html lang>` (set by the internal-scheme handler, UI-local). */
export function documentLanguage(): Lang {
  return document.documentElement.lang === 'en' ? 'en' : 'vi';
}

/** Applies a `general.language` value. */
export function applyLanguage(value: unknown): void {
  if (value === 'vi' || value === 'en') setLanguage(value);
}
