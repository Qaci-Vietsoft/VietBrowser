// The mock protocol server (task 4.1): an in-page stand-in for the native core that speaks the
// v1 protocol (design D7) to the UI. It enforces the grant matrix and the own-window rule,
// keeps a window and tab model, scripts navigation outcomes, history and settings, and exposes
// hooks that tests use to inject engine-side events (permission denials, dialogs, crashes,
// fullscreen, sequence gaps, slow suggestions).
//
// Results from this server are `simulated` evidence (design D4, D12). It never stands in for
// the core's reducers and policies, which are tested in Rust (Group 3); its behavior only has to
// be plausible and deterministic for the UI.
import type {
  BlockedPermission,
  CertErrorKind,
  CertificateInfo,
  ChromeFocusRegion,
  ContentInsets,
  DialogKind,
  ErrorBody,
  ErrorCode,
  HistoryEntry,
  InternalPage,
  JsonValue,
  NavErrorClass,
  NoticeKind,
  PermissionKind,
  SecurityState,
  SettingEntry,
  Suggestion,
  TabInfo,
  TabKind,
  TimeRange,
  UrlDisplay,
  WindowSnapshot,
} from '../../protocol';
import { translate, type Lang } from '../i18n';
import type { AnyCommandEnvelope, AnyEventEnvelope, Command, Event, PayloadOf, Response } from '../protocol/types';
import { fold, nfc } from '../text/fold';
import { classify, displayFor, isLocalHost, searchUrl } from './classify';
import { grantOf, type Caller } from './grants';
import { BUILTIN_ENGINES, NEW_TAB_READABLE_SETTINGS, NEW_TAB_URL, SCHEMA, type MockSettingDef } from './settings-schema';

export type MockPlatform = 'linux' | 'windows';

/** A scripted outcome for a URL. */
export interface MockPage {
  /** Page title; empty means the page has none (the tab shows the host). */
  title?: string;
  security?: SecurityState;
  /** `null`: the engine does not provide certificate details. Default: generated for HTTPS. */
  certificate?: CertificateInfo | null;
  /** The navigation fails with this error class. */
  error?: NavErrorClass;
  /** Top-level certificate error. */
  certError?: CertErrorKind;
  /** The host sent HSTS: no proceed option on certificate errors. */
  hsts?: boolean;
  /** The site serves only HTTP: the HTTPS-first upgrade fails. */
  httpOnly?: boolean;
  /** Overrides the host display policy result. */
  display?: UrlDisplay;
}

export interface Caller_ {
  caller: Caller;
  windowId: number;
}

interface SessionEntry {
  url: string;
  title: string;
  kind: TabKind;
  security: SecurityState;
  certificate: CertificateInfo | undefined;
  display: UrlDisplay | undefined;
}

interface MockTab {
  info: TabInfo;
  session: SessionEntry[];
  index: number;
  certificate: CertificateInfo | undefined;
  beforeUnload: boolean;
  pending: { url: string; run: () => void; timer: ReturnType<typeof setTimeout> | null } | null;
}

interface MockWindow {
  id: number;
  tabs: MockTab[];
  activeTabId: number;
  fullscreen: boolean;
  seq: number;
  insets: ContentInsets | null;
}

interface ClosedTab {
  windowId: number;
  index: number;
  url: string;
  title: string;
  kind: TabKind;
}

interface PendingDialog {
  dialogId: number;
  windowId: number;
  tabId: number;
  kind: DialogKind;
}

interface PendingInterstitial {
  interstitialId: number;
  windowId: number;
  tabId: number;
  kind: 'certificateError' | 'httpsFirst';
  url: string;
  page: MockPage;
  /** What the tab showed before (restored by "go back"). */
  previous: { url: string; title: string; security: SecurityState; display: UrlDisplay | undefined; certificate: CertificateInfo | undefined };
}

interface PendingPrompt {
  promptId: number;
  tabId: number;
  scheme: string;
}

export interface LoggedCommand {
  caller: Caller;
  type: string;
  payload: unknown;
  ok: boolean;
  code?: ErrorCode;
}

type EventListener = (event: AnyEventEnvelope) => void;

const INTERNAL_PAGES: Record<string, InternalPage> = {
  settings: 'settings',
  history: 'history',
  newtab: 'newTab',
};
const INTERNAL_TITLE: Record<InternalPage, string> = {
  settings: 'settings-title',
  history: 'history-title',
  newTab: 'new-tab-title',
};
const DAY = 86_400_000;
const RANGE_MS: Record<TimeRange, number | null> = {
  lastHour: 3_600_000,
  lastDay: DAY,
  last7Days: 7 * DAY,
  last4Weeks: 28 * DAY,
  allTime: null,
};

function err(code: ErrorCode, message: string, field?: string): ErrorBody {
  return field === undefined ? { code, message } : { code, message, field };
}

class CommandError extends Error {
  readonly body: ErrorBody;
  constructor(body: ErrorBody) {
    super(body.message);
    this.body = body;
  }
}

function fail(code: ErrorCode, message: string, field?: string): never {
  throw new CommandError(err(code, message, field));
}

function hostOf(url: string): string {
  try {
    return new URL(url).hostname;
  } catch {
    return '';
  }
}

function originOf(url: string): string {
  try {
    const u = new URL(url);
    return u.origin === 'null' ? url : u.origin;
  } catch {
    return url;
  }
}

/** A deterministic fake SHA-256 fingerprint for a host. */
function fingerprint(host: string): string {
  let h = 2166136261;
  const bytes: string[] = [];
  for (let i = 0; i < 32; i += 1) {
    h ^= host.charCodeAt(i % Math.max(host.length, 1)) + i;
    h = Math.imul(h, 16777619) >>> 0;
    bytes.push((h & 0xff).toString(16).toUpperCase().padStart(2, '0'));
  }
  return bytes.join(':');
}

export function mockCertificate(host: string): CertificateInfo {
  return {
    subject: `CN=${host}`,
    issuer: 'CN=VietBrowser Mock CA, O=VietBrowser Test, C=VN',
    validFromMs: Date.UTC(2026, 0, 15),
    validToMs: Date.UTC(2027, 0, 15),
    sha256Fingerprint: fingerprint(host),
  };
}

function internalPageOf(url: string): InternalPage | null {
  const m = /^vietbrowser:\/\/([a-z]+)\/?/iu.exec(url);
  return m ? (INTERNAL_PAGES[(m[1] ?? '').toLowerCase()] ?? null) : null;
}

/**
 * Sets the tab's URL together with its display form, as the core does, and returns the `display`
 * that `tab.updated` sends with the URL (`null` when the URL has no host).
 */
function setUrl(t: MockTab, url: string, display: UrlDisplay | undefined): UrlDisplay | null {
  t.info.url = url;
  if (display) t.info.display = display;
  else delete t.info.display;
  return display ?? null;
}

export class MockServer {
  platform: MockPlatform;
  /** Every command the server received, in order (for test assertions). */
  readonly log: LoggedCommand[] = [];
  /** External applications launched after the prompt (scheme). */
  readonly launched: string[] = [];
  /** Answers given to script dialogs. */
  readonly dialogResponses: { dialogId: number; accept: boolean; text?: string }[] = [];
  /** Answers given to interstitials. */
  readonly interstitialResponses: { interstitialId: number; action: string }[] = [];
  /** Kinds cleared by `browsingData.clear`. */
  readonly clearedData: { kinds: { history: boolean; cookies: boolean; cache: boolean }; range: TimeRange }[] = [];
  restarts = 0;

  private readonly windows = new Map<number, MockWindow>();
  private readonly listeners = new Map<number, Set<EventListener>>();
  private readonly insetListeners = new Set<(insets: ContentInsets) => void>();
  private readonly focusListeners = new Set<(windowId: number) => void>();
  private readonly pages = new Map<string, MockPage>();
  private readonly settings = new Map<string, unknown>();
  private history: HistoryEntry[] = [];
  private closed: ClosedTab[] = [];
  private readonly dialogs = new Map<number, PendingDialog>();
  private readonly interstitials = new Map<number, PendingInterstitial>();
  private readonly prompts = new Map<number, PendingPrompt>();
  private readonly httpsFirstExempt = new Set<string>();
  private nextWindowId = 1;
  private nextTabId = 1;
  private nextVisitId = 1;
  private nextDialogId = 1;
  private nextInterstitialId = 1;
  private nextPromptId = 1;
  private seqSkip = 0;
  private holdNavs = false;
  private offline = false;
  private failNextCreate = false;
  private initialLanguage: Lang;
  /** Delay before navigations commit, in milliseconds. */
  navDelayMs = 20;
  /** Delay before suggestions are sent, per query text (default 0). */
  suggestionDelayMs: (text: string) => number = () => 0;

  constructor(options: { platform?: MockPlatform; language?: Lang } = {}) {
    this.platform = options.platform ?? 'linux';
    this.initialLanguage = options.language ?? 'vi';
    this.settings.set('general.language', this.initialLanguage);
  }

  // -------------------------------------------------------------------------------------------
  // Model setup (fixtures and tests)

  /** Creates a window with tabs at the given URLs (committed immediately); returns its id. */
  createWindow(urls: string[] = [NEW_TAB_URL], activeIndex = 0): number {
    const id = this.nextWindowId++;
    const w: MockWindow = { id, tabs: [], activeTabId: 0, fullscreen: false, seq: 0, insets: null };
    this.windows.set(id, w);
    for (const url of urls) {
      const tab = this.newTab(url);
      w.tabs.push(tab);
      this.commitNow(w, tab, url, false);
    }
    w.activeTabId = w.tabs[Math.min(activeIndex, w.tabs.length - 1)]?.info.tabId ?? 0;
    return id;
  }

  /** Scripts the outcome of navigations to `url` (exact URL, or `host:<name>` for a host). */
  setPage(key: string, page: MockPage): void {
    this.pages.set(key, page);
  }

  seedHistory(entries: { url: string; title: string; visitMs: number }[]): void {
    for (const e of entries) {
      this.history.push({ id: this.nextVisitId++, url: e.url, title: e.title, visitMs: e.visitMs });
    }
    this.history.sort((a, b) => b.visitMs - a.visitMs);
  }

  historyEntries(): HistoryEntry[] {
    return this.history.map((e) => ({ ...e }));
  }

  deleteAllHistory(): void {
    this.history = [];
  }

  setSetting(key: string, value: unknown): void {
    this.settings.set(key, value);
  }

  getSetting(key: string): unknown {
    const def = SCHEMA.find((d) => d.key === key);
    return def ? this.effective(def) : undefined;
  }

  // -------------------------------------------------------------------------------------------
  // Transport side

  subscribe(windowId: number, listener: EventListener): () => void {
    let set = this.listeners.get(windowId);
    if (!set) {
      set = new Set();
      this.listeners.set(windowId, set);
    }
    set.add(listener);
    return () => set.delete(listener);
  }

  /** Handles one command envelope from `from`; never throws. */
  dispatch(from: Caller_, envelope: AnyCommandEnvelope): Response {
    const id = typeof envelope.id === 'string' ? envelope.id : '';
    const entry: LoggedCommand = { caller: from.caller, type: String(envelope.type), payload: envelope.payload, ok: true };
    this.log.push(entry);
    try {
      if (envelope.v !== 1) fail('UNSUPPORTED_VERSION', `unsupported protocol version ${String(envelope.v)}`);
      if (!/^[A-Za-z0-9._:-]{1,64}$/u.test(id)) fail('VALIDATION', 'invalid id', 'id');
      const grant = grantOf(from.caller, envelope.type);
      if (grant === 'no') fail('UNAUTHORIZED', `${envelope.type} is not granted to ${from.caller}`);
      const payload = (envelope.payload ?? {}) as Record<string, unknown>;
      if ('windowId' in payload && payload.windowId !== from.windowId) {
        fail('UNAUTHORIZED', 'a view may only name its own window', 'windowId');
      }
      if (grant === 'subset' && envelope.type === 'settings.get') {
        const keys = (payload.keys as string[] | undefined) ?? [];
        if (keys.some((k) => !NEW_TAB_READABLE_SETTINGS.includes(k))) {
          fail('UNAUTHORIZED', 'setting outside the new-tab read subset', 'keys');
        }
      }
      const result = this.handle(from, envelope as unknown as Command);
      return { v: 1, id, ok: true, result: (result ?? null) as JsonValue };
    } catch (e) {
      const body = e instanceof CommandError ? e.body : err('VALIDATION', String(e));
      entry.ok = false;
      entry.code = body.code;
      return { v: 1, id, ok: false, error: body };
    }
  }

  // -------------------------------------------------------------------------------------------
  // Hooks for tests and the simulated content view

  onInsets(listener: (insets: ContentInsets) => void): () => void {
    this.insetListeners.add(listener);
    return () => this.insetListeners.delete(listener);
  }

  insets(windowId = 1): ContentInsets | null {
    return this.windows.get(windowId)?.insets ?? null;
  }

  onContentFocus(listener: (windowId: number) => void): () => void {
    this.focusListeners.add(listener);
    return () => this.focusListeners.delete(listener);
  }

  /** The content view saw a shortcut the core intercepts (F6, Shift+F6, Ctrl+L), design D2. */
  contentShortcut(windowId: number, region: ChromeFocusRegion, selectAll = false): void {
    const w = this.win(windowId);
    this.emit(w, { type: 'focus.chrome', payload: { tabId: w.activeTabId, region, selectAll } });
  }

  /** The next event skips `n` sequence numbers (a gap). */
  skipSeq(n = 1): void {
    this.seqSkip += n;
  }

  /** Emits an arbitrary event (with the next `seq`). */
  emitRaw(windowId: number, event: Event): void {
    this.emit(this.win(windowId), event);
  }

  /** Re-sends an event with an old `seq` (a duplicate). */
  emitDuplicate(windowId: number, event: Event, seq: number): void {
    const envelope = { v: 1, windowId, seq, ...event } as AnyEventEnvelope;
    for (const l of this.listeners.get(windowId) ?? []) l(envelope);
  }

  holdNavigations(hold: boolean): void {
    this.holdNavs = hold;
    if (!hold) {
      for (const w of this.windows.values()) {
        for (const t of w.tabs) {
          if (t.pending && t.pending.timer === null) t.pending.run();
        }
      }
    }
  }

  setOffline(offline: boolean): void {
    this.offline = offline;
  }

  failNextTabCreate(): void {
    this.failNextCreate = true;
  }

  tabIds(windowId = 1): number[] {
    return this.win(windowId).tabs.map((t) => t.info.tabId);
  }

  activeTabId(windowId = 1): number {
    return this.win(windowId).activeTabId;
  }

  tab(tabId: number): TabInfo | undefined {
    for (const w of this.windows.values()) {
      const t = w.tabs.find((x) => x.info.tabId === tabId);
      if (t) return structuredClone(t.info);
    }
    return undefined;
  }

  /** The certificate details the engine reported for the tab's committed page, if any. */
  certificate(tabId: number): CertificateInfo | null {
    for (const w of this.windows.values()) {
      const t = w.tabs.find((x) => x.info.tabId === tabId);
      if (t) return t.certificate ? structuredClone(t.certificate) : null;
    }
    return null;
  }

  /** A page script on tab `tabId` (or the active tab) asked for a permission; the core denied it. */
  blockPermission(tabId: number | null, kind: PermissionKind, origin?: string, embeddingOrigin?: string): void {
    const { w, t } = this.locate(tabId);
    const permission: BlockedPermission = { kind, origin: origin ?? originOf(t.info.url) };
    if (embeddingOrigin !== undefined) permission.embeddingOrigin = embeddingOrigin;
    t.info.blocked.push(permission);
    this.emit(w, { type: 'permission.blocked', payload: { tabId: t.info.tabId, permission } });
    this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, blocked: structuredClone(t.info.blocked) } });
  }

  blockPopup(tabId: number | null): void {
    const { w, t } = this.locate(tabId);
    t.info.popupBlocked = true;
    this.emit(w, { type: 'popup.blocked', payload: { tabId: t.info.tabId } });
    this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, popupBlocked: true } });
  }

  enterFullscreen(tabId: number | null): void {
    const { w, t } = this.locate(tabId);
    w.fullscreen = true;
    this.emit(w, { type: 'fullscreen.changed', payload: { tabId: t.info.tabId, fullscreen: true, origin: originOf(t.info.url) } });
  }

  showDialog(tabId: number | null, kind: DialogKind, message: string, defaultText?: string): number {
    const { w, t } = this.locate(tabId);
    const dialogId = this.nextDialogId++;
    this.dialogs.set(dialogId, { dialogId, windowId: w.id, tabId: t.info.tabId, kind });
    const payload: Record<string, unknown> = {
      dialogId,
      tabId: t.info.tabId,
      kind,
      origin: originOf(t.info.url),
      message,
    };
    if (defaultText !== undefined) payload.defaultText = defaultText;
    this.emit(w, { type: 'dialog.show', payload } as Event);
    return dialogId;
  }

  dismissDialog(dialogId: number): void {
    const d = this.dialogs.get(dialogId);
    if (!d) return;
    this.dialogs.delete(dialogId);
    this.emit(this.win(d.windowId), { type: 'dialog.dismissed', payload: { dialogId } });
  }

  promptExternal(tabId: number | null, scheme: string, appName?: string): number {
    const { w, t } = this.locate(tabId);
    const promptId = this.nextPromptId++;
    this.prompts.set(promptId, { promptId, tabId: t.info.tabId, scheme });
    const payload: Record<string, unknown> = { promptId, tabId: t.info.tabId, origin: originOf(t.info.url), scheme };
    if (appName !== undefined) payload.appName = appName;
    this.emit(w, { type: 'externalScheme.prompt', payload } as Event);
    return promptId;
  }

  setBeforeUnload(tabId: number | null, on: boolean): void {
    this.locate(tabId).t.beforeUnload = on;
  }

  crash(tabId: number | null, state: 'crashed' | 'unresponsive' = 'crashed'): void {
    const { w, t } = this.locate(tabId);
    t.info.load = state;
    this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, load: state } });
  }

  notice(notice: NoticeKind, windowId = 1): void {
    this.emit(this.win(windowId), { type: 'notice.show', payload: { notice } });
  }

  /** Starts a navigation that does not commit until `holdNavigations(false)`. */
  startPendingNavigation(tabId: number | null, url: string): void {
    const { w, t } = this.locate(tabId);
    const held = this.holdNavs;
    this.holdNavs = true;
    this.navigate(w, t, url);
    this.holdNavs = held;
  }

  /** Commits `url` in a tab immediately (a link click in the page, a same-document change). */
  commitUrl(tabId: number | null, url: string, options: { sameDocument?: boolean } = {}): void {
    const { w, t } = this.locate(tabId);
    if (options.sameDocument) {
      const entry = this.entryFor(url, t.info.title);
      t.session = t.session.slice(0, t.index + 1);
      t.session.push(entry);
      t.index = t.session.length - 1;
      const display = setUrl(t, url, entry.display);
      t.info.canBack = true;
      t.info.canForward = false;
      this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, url, display, canBack: true, canForward: false } });
      return;
    }
    this.commitNow(w, t, url, true);
  }

  // -------------------------------------------------------------------------------------------
  // Command handlers

  private handle(from: Caller_, command: Command): unknown {
    const w = this.win(from.windowId);
    switch (command.type) {
      case 'window.new':
        return { windowId: this.createWindow([NEW_TAB_URL]) };
      case 'window.close':
        this.closeWindow(w);
        return null;
      case 'window.snapshot':
        return this.snapshot(w);
      case 'tab.create': {
        const p = command.payload;
        if (this.failNextCreate) {
          this.failNextCreate = false;
          this.emit(w, { type: 'notice.show', payload: { notice: 'tabCreationFailed' } });
          fail('ENGINE', 'the engine could not create a web view');
        }
        const after = p.afterTabId ?? w.activeTabId;
        const index = Math.max(0, w.tabs.findIndex((t) => t.info.tabId === after)) + 1;
        const tab = this.insertTab(w, p.url ?? NEW_TAB_URL, index, true);
        return { tabId: tab.info.tabId };
      }
      case 'tab.close':
        this.closeTab(w, this.tabIn(w, command.payload.tabId), false);
        return null;
      case 'tab.activate':
        this.activate(w, this.tabIn(w, command.payload.tabId).info.tabId);
        return null;
      case 'tab.move': {
        const t = this.tabIn(w, command.payload.tabId);
        const from_ = w.tabs.indexOf(t);
        const to = Math.min(command.payload.toIndex, w.tabs.length - 1);
        if (command.payload.toIndex > 10_000) fail('VALIDATION', 'must be at most 10000', 'toIndex');
        if (from_ !== to) {
          w.tabs.splice(from_, 1);
          w.tabs.splice(to, 0, t);
          this.emit(w, { type: 'tab.moved', payload: { tabId: t.info.tabId, toIndex: to } });
        }
        return null;
      }
      case 'tab.reopenClosed': {
        const c = this.closed.pop();
        if (!c) return null;
        const index = Math.min(c.index, w.tabs.length);
        this.insertTab(w, c.url, index, true);
        return null;
      }
      case 'nav.open': {
        const p = command.payload;
        const current = this.tabIn(w, p.tabId ?? w.activeTabId);
        this.openWithDisposition(w, current, p.url, p.disposition);
        return null;
      }
      case 'nav.back':
      case 'nav.forward': {
        const t = this.tabIn(w, command.payload.tabId);
        const target = t.index + (command.type === 'nav.back' ? -1 : 1);
        const entry = t.session[target];
        if (!entry) fail('CONFLICT', 'no session history entry');
        t.index = target;
        this.applyEntry(w, t, entry);
        return null;
      }
      case 'nav.reload': {
        const t = this.tabIn(w, command.payload.tabId);
        this.navigate(w, t, t.info.url, { reload: true });
        return null;
      }
      case 'nav.stop': {
        const t = this.tabIn(w, command.payload.tabId);
        if (t.pending) {
          if (t.pending.timer) clearTimeout(t.pending.timer);
          t.pending = null;
          t.info.load = 'idle';
          this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, load: 'idle' } });
        }
        return null;
      }
      case 'nav.home': {
        const t = this.tabIn(w, command.payload.tabId);
        this.navigate(w, t, String(this.getSetting('general.homePage')));
        return null;
      }
      case 'omnibox.query': {
        const p = command.payload;
        const t = this.tabIn(w, p.tabId);
        if (p.cursor > p.text.length) fail('VALIDATION', 'must not be past the end of text', 'cursor');
        t.info.omniboxDraft = p.text;
        this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, omniboxDraft: p.text } });
        const items = this.suggestions(p.text);
        const inline = p.allowInline ? this.inlineCompletion(p.text) : undefined;
        const send = () => {
          const payload: Record<string, unknown> = { tabId: p.tabId, queryId: p.queryId, items };
          if (inline) payload.inlineCompletion = inline;
          this.emit(w, { type: 'omnibox.suggestions', payload } as Event);
        };
        const delay = this.suggestionDelayMs(p.text);
        if (delay > 0) setTimeout(send, delay);
        else send();
        return null;
      }
      case 'omnibox.submit': {
        const p = command.payload;
        if (p.text.trim() === '') fail('VALIDATION', 'must not be empty', 'text');
        const t = this.tabIn(w, p.tabId);
        this.clearDraft(w, t);
        const c = classify(p.text);
        const url = c.kind === 'url' ? c.url : searchUrl(this.searchTemplate(), c.text);
        this.openWithDisposition(w, t, url, p.disposition);
        return null;
      }
      case 'omnibox.revert':
        this.clearDraft(w, this.tabIn(w, command.payload.tabId));
        return null;
      case 'omnibox.removeSuggestion': {
        const before = this.history.length;
        this.history = this.history.filter((e) => e.url !== command.payload.url);
        if (this.history.length !== before) this.emitAll({ type: 'history.changed', payload: {} });
        return null;
      }
      case 'layout.setContentInsets': {
        const p = command.payload;
        for (const edge of ['top', 'right', 'bottom', 'left'] as const) {
          if (!Number.isFinite(p[edge]) || p[edge] < 0 || p[edge] > 8192) fail('VALIDATION', 'must be between 0 and 8192', edge);
        }
        if (!(p.scale >= 0.25 && p.scale <= 8)) fail('VALIDATION', 'must be between 0.25 and 8', 'scale');
        w.insets = { ...p };
        for (const l of this.insetListeners) l(w.insets);
        return null;
      }
      case 'fullscreen.exit': {
        if (w.fullscreen) {
          w.fullscreen = false;
          const t = this.tabIn(w, w.activeTabId);
          this.emit(w, { type: 'fullscreen.changed', payload: { tabId: t.info.tabId, fullscreen: false, origin: originOf(t.info.url) } });
        }
        return null;
      }
      case 'dialog.respond': {
        const p = command.payload;
        const d = this.dialogs.get(p.dialogId);
        if (!d) fail('NOT_FOUND', 'no such dialog', 'dialogId');
        this.dialogs.delete(p.dialogId);
        const response: { dialogId: number; accept: boolean; text?: string } = { dialogId: p.dialogId, accept: p.accept };
        if (p.text !== undefined) response.text = p.text;
        this.dialogResponses.push(response);
        if (d.kind === 'beforeUnload' && p.accept) {
          const dw = this.win(d.windowId);
          const t = dw.tabs.find((x) => x.info.tabId === d.tabId);
          if (t) this.closeTab(dw, t, true);
        }
        return null;
      }
      case 'interstitial.respond': {
        const p = command.payload;
        const i = this.interstitials.get(p.interstitialId);
        if (!i) fail('NOT_FOUND', 'no such interstitial', 'interstitialId');
        this.interstitials.delete(p.interstitialId);
        this.interstitialResponses.push({ interstitialId: p.interstitialId, action: p.action });
        const iw = this.win(i.windowId);
        const t = this.tabIn(iw, i.tabId);
        if (p.action === 'proceed') {
          if (i.kind === 'certificateError') {
            this.commitNow(iw, t, i.url, true, { ...i.page, security: 'brokenHttps', certificate: null });
          } else {
            this.httpsFirstExempt.add(hostOf(i.url));
            this.commitNow(iw, t, i.url, true, { ...i.page, security: 'notSecure' });
          }
        } else {
          const prev = i.previous;
          t.info.load = 'idle';
          const display = setUrl(t, prev.url, prev.display);
          t.info.title = prev.title;
          t.info.security = prev.security;
          t.certificate = prev.certificate;
          this.emit(iw, {
            type: 'tab.updated',
            payload: { tabId: t.info.tabId, url: prev.url, display, title: prev.title, load: 'idle', security: prev.security },
          });
          const sec: Record<string, unknown> = { tabId: t.info.tabId, state: prev.security };
          if (prev.certificate) sec.certificate = prev.certificate;
          this.emit(iw, { type: 'security.state', payload: sec } as Event);
        }
        return null;
      }
      case 'externalScheme.respond': {
        const p = command.payload;
        const pr = this.prompts.get(p.promptId);
        if (!pr) fail('NOT_FOUND', 'no such prompt', 'promptId');
        this.prompts.delete(p.promptId);
        if (p.allow) this.launched.push(pr.scheme);
        return null;
      }
      case 'history.query':
        return this.queryHistory(command.payload);
      case 'history.delete': {
        const p = command.payload;
        const given = [p.ids, p.host, p.range].filter((x) => x !== undefined).length;
        if (given !== 1) fail('VALIDATION', 'exactly one of ids, host and range is required', 'ids');
        if (p.ids) {
          const ids = new Set(p.ids);
          this.history = this.history.filter((e) => !ids.has(e.id));
        } else if (p.host !== undefined) {
          this.history = this.history.filter((e) => hostOf(e.url) !== p.host);
        } else if (p.range) {
          this.deleteRange(p.range);
        }
        this.emitAll({ type: 'history.changed', payload: {} });
        return null;
      }
      case 'history.top': {
        const counts = new Map<string, { url: string; title: string; n: number; last: number }>();
        for (const e of this.history) {
          const c = counts.get(e.url) ?? { url: e.url, title: e.title, n: 0, last: e.visitMs };
          c.n += 1;
          counts.set(e.url, c);
        }
        const sites = [...counts.values()]
          .sort((a, b) => b.n - a.n || b.last - a.last)
          .slice(0, command.payload.limit)
          .map(({ url, title }) => ({ url, title }));
        return { sites };
      }
      case 'settings.get': {
        let keys = command.payload.keys;
        if (from.caller === 'newTab' && keys.length === 0) keys = [...NEW_TAB_READABLE_SETTINGS];
        const defs = keys.length === 0 ? SCHEMA : keys.map((k) => SCHEMA.find((d) => d.key === k) ?? fail('NOT_FOUND', 'unknown setting', 'keys'));
        return { settings: defs.map((d) => this.entry(d)) };
      }
      case 'settings.set': {
        const p = command.payload;
        this.setSettingChecked(p.key, p.value, p.confirmed ?? false);
        return null;
      }
      case 'settings.reset': {
        const defs = SCHEMA.filter((d) => d.section === command.payload.section);
        if (defs.length === 0) fail('NOT_FOUND', 'unknown section', 'section');
        for (const d of defs) {
          if (!this.available(d) || !this.settings.has(d.key) || d.key === 'general.language') continue;
          const before = this.effective(d);
          this.settings.delete(d.key);
          const after = this.effective(d);
          if (JSON.stringify(before) !== JSON.stringify(after)) {
            this.emitAll({ type: 'settings.changed', payload: { key: d.key, value: after as never } });
          }
        }
        if (command.payload.section === 'languages' && this.settings.get('general.language') !== this.initialLanguage) {
          this.settings.set('general.language', this.initialLanguage);
          this.emitAll({ type: 'settings.changed', payload: { key: 'general.language', value: this.initialLanguage } });
        }
        return null;
      }
      case 'browsingData.clear': {
        const p = command.payload;
        if (!(p.kinds.history || p.kinds.cookies || p.kinds.cache)) fail('VALIDATION', 'must select at least one kind', 'kinds');
        if (p.kinds.history) this.deleteRange(p.range);
        this.clearedData.push({ kinds: { ...p.kinds }, range: p.range });
        this.emitAll({ type: 'browsingData.cleared', payload: { kinds: { ...p.kinds }, range: p.range } });
        if (p.kinds.history) this.emitAll({ type: 'history.changed', payload: {} });
        return null;
      }
      case 'focus.content':
        for (const l of this.focusListeners) l(w.id);
        return null;
      case 'app.restart':
        this.restarts += 1;
        return null;
      default:
        return fail('VALIDATION', 'unknown command type', 'type');
    }
  }

  // -------------------------------------------------------------------------------------------
  // Windows and tabs

  private win(windowId: number): MockWindow {
    const w = this.windows.get(windowId);
    if (!w) fail('NOT_FOUND', 'no such window', 'windowId');
    return w;
  }

  private tabIn(w: MockWindow, tabId: number): MockTab {
    const t = w.tabs.find((x) => x.info.tabId === tabId);
    if (!t) fail('NOT_FOUND', 'no such tab', 'tabId');
    return t;
  }

  private locate(tabId: number | null): { w: MockWindow; t: MockTab } {
    for (const w of this.windows.values()) {
      const id = tabId ?? w.activeTabId;
      const t = w.tabs.find((x) => x.info.tabId === id);
      if (t) return { w, t };
    }
    return fail('NOT_FOUND', 'no such tab', 'tabId');
  }

  private newTab(url: string): MockTab {
    const tabId = this.nextTabId++;
    return {
      info: {
        tabId,
        kind: { kind: 'web' },
        url,
        title: '',
        load: 'idle',
        canBack: false,
        canForward: false,
        security: 'neutral',
        blocked: [],
        popupBlocked: false,
      },
      session: [],
      index: -1,
      certificate: undefined,
      beforeUnload: false,
      pending: null,
    };
  }

  private snapshot(w: MockWindow): WindowSnapshot {
    return {
      windowId: w.id,
      // The certificate details of the committed page restore the security popover.
      tabs: w.tabs.map((t) => structuredClone(t.certificate ? { ...t.info, certificate: t.certificate } : t.info)),
      activeTabId: w.activeTabId,
      fullscreen: w.fullscreen,
      seq: w.seq,
    };
  }

  private insertTab(w: MockWindow, url: string, index: number, activate: boolean): MockTab {
    const tab = this.newTab(url);
    const internal = internalPageOf(url);
    if (internal) {
      const entry = this.entryFor(url, '');
      tab.session = [entry];
      tab.index = 0;
      Object.assign(tab.info, { kind: entry.kind, title: entry.title, security: entry.security });
      setUrl(tab, url, entry.display);
    } else {
      setUrl(tab, url, this.pageFor(url).display ?? displayFor(url));
      tab.info.title = hostOf(url) || url;
    }
    w.tabs.splice(index, 0, tab);
    this.emit(w, { type: 'tab.created', payload: { tab: structuredClone(tab.info), index } });
    if (activate) this.activate(w, tab.info.tabId);
    if (!internal) this.navigate(w, tab, url);
    return tab;
  }

  private activate(w: MockWindow, tabId: number): void {
    if (w.activeTabId === tabId) return;
    w.activeTabId = tabId;
    this.emit(w, { type: 'tab.activated', payload: { tabId } });
  }

  private closeTab(w: MockWindow, t: MockTab, force: boolean): void {
    if (t.beforeUnload && !force) {
      const dialogId = this.nextDialogId++;
      this.dialogs.set(dialogId, { dialogId, windowId: w.id, tabId: t.info.tabId, kind: 'beforeUnload' });
      this.emit(w, {
        type: 'dialog.show',
        payload: { dialogId, tabId: t.info.tabId, kind: 'beforeUnload', origin: originOf(t.info.url), message: '' },
      });
      return;
    }
    const index = w.tabs.indexOf(t);
    w.tabs.splice(index, 1);
    if (t.pending?.timer) clearTimeout(t.pending.timer);
    this.closed.push({ windowId: w.id, index, url: t.info.url, title: t.info.title, kind: t.info.kind });
    if (this.closed.length > 25) this.closed.shift();
    for (const [id, d] of this.dialogs) if (d.tabId === t.info.tabId) this.dialogs.delete(id);
    this.emit(w, { type: 'tab.closed', payload: { tabId: t.info.tabId } });
    if (w.tabs.length === 0) {
      this.closeWindow(w);
      return;
    }
    if (w.activeTabId === t.info.tabId) {
      const next = w.tabs[index] ?? w.tabs[index - 1];
      if (next) this.activate(w, next.info.tabId);
    }
  }

  private closeWindow(w: MockWindow): void {
    this.emit(w, { type: 'window.closing', payload: {} });
    this.windows.delete(w.id);
  }

  // -------------------------------------------------------------------------------------------
  // Navigation

  private openWithDisposition(w: MockWindow, current: MockTab, url: string, disposition: string): void {
    if (disposition === 'currentTab') {
      this.navigate(w, current, url);
      return;
    }
    if (disposition === 'newWindow') {
      this.createWindow([url]);
      return;
    }
    const index = w.tabs.indexOf(current) + 1;
    this.insertTab(w, url, index, disposition === 'newForegroundTab');
  }

  private pageFor(url: string): MockPage {
    return this.pages.get(url) ?? this.pages.get(`host:${hostOf(url)}`) ?? {};
  }

  private entryFor(url: string, fallbackTitle: string, page: MockPage = this.pageFor(url)): SessionEntry {
    const internal = internalPageOf(url);
    if (internal) {
      return {
        url,
        title: translate(this.language(), INTERNAL_TITLE[internal]),
        kind: { kind: 'internal', page: internal },
        security: 'internal',
        certificate: undefined,
        // Like the core: every URL with a host has a display form (`newtab`, `settings`).
        display: displayFor(url),
      };
    }
    const scheme = url.split(':', 1)[0]?.toLowerCase();
    const host = hostOf(url);
    const security: SecurityState =
      page.security ?? (scheme === 'https' ? 'secure' : scheme === 'http' ? 'notSecure' : scheme === 'file' ? 'localFile' : 'neutral');
    const certificate =
      page.certificate === null
        ? undefined
        : (page.certificate ?? (scheme === 'https' && security !== 'brokenHttps' ? mockCertificate(host) : undefined));
    return {
      url,
      title: page.title === undefined ? fallbackTitle || host || url : page.title || host || url,
      kind: { kind: 'web' },
      security,
      certificate,
      display: page.display ?? displayFor(url),
    };
  }

  private navigate(w: MockWindow, t: MockTab, rawUrl: string, options: { reload?: boolean } = {}): void {
    if (t.pending?.timer) clearTimeout(t.pending.timer);
    t.pending = null;
    let url = rawUrl;
    if (!internalPageOf(url)) {
      try {
        url = new URL(rawUrl).href;
      } catch {
        // keep as given
      }
    }
    if (internalPageOf(url)) {
      this.commitNow(w, t, url, true);
      return;
    }
    t.info.load = 'loading';
    this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, load: 'loading' } });
    this.emit(w, { type: 'nav.progress', payload: { tabId: t.info.tabId, progress: 0.1 } });
    const run = () => {
      if (!this.windows.has(w.id) || !w.tabs.includes(t)) return;
      t.pending = null;
      this.finishNavigation(w, t, url, options.reload ?? false);
    };
    if (this.holdNavs) {
      t.pending = { url, run, timer: null };
    } else {
      t.pending = { url, run, timer: setTimeout(run, this.navDelayMs) };
    }
  }

  private finishNavigation(w: MockWindow, t: MockTab, url: string, reload: boolean): void {
    let target = url;
    const page = this.pageFor(target);
    const host = hostOf(target);
    if (this.offline) return this.failNavigation(w, t, target, 'offline');
    if (page.error) return this.failNavigation(w, t, target, page.error);
    if (target.startsWith('http://') && !isLocalHost(host) && !this.httpsFirstExempt.has(host)) {
      if (page.httpOnly) {
        return this.showInterstitial(w, t, 'httpsFirst', target, page);
      }
      target = `https://${target.slice('http://'.length)}`;
    }
    const finalPage = target === url ? page : this.pageFor(target);
    if (target.startsWith('https://') && finalPage.certError) {
      return this.showInterstitial(w, t, 'certificateError', target, finalPage);
    }
    this.commitNow(w, t, target, !reload, finalPage);
  }

  private failNavigation(w: MockWindow, t: MockTab, url: string, error: NavErrorClass): void {
    // The error page shows the attempted URL, with its display form.
    const display = setUrl(t, url, this.pageFor(url).display ?? displayFor(url));
    t.info.load = 'failed';
    t.info.security = 'neutral';
    t.info.title = hostOf(url) || url;
    t.certificate = undefined;
    this.emit(w, {
      type: 'tab.updated',
      payload: { tabId: t.info.tabId, url, display, title: t.info.title, load: 'failed', security: 'neutral', blocked: [], popupBlocked: false },
    });
    this.emit(w, { type: 'security.state', payload: { tabId: t.info.tabId, state: 'neutral' } });
    this.emit(w, { type: 'nav.error', payload: { tabId: t.info.tabId, url, error } });
  }

  // An interstitial is shown like an error page (assumption for the core, see
  // docs/architecture/chrome-ui.md): the tab shows the attempted URL with a not-secure state.
  private showInterstitial(w: MockWindow, t: MockTab, kind: 'certificateError' | 'httpsFirst', url: string, page: MockPage): void {
    const interstitialId = this.nextInterstitialId++;
    const previous = { url: t.info.url, title: t.info.title, security: t.info.security, display: t.info.display, certificate: t.certificate };
    this.interstitials.set(interstitialId, { interstitialId, windowId: w.id, tabId: t.info.tabId, kind, url, page, previous });
    const security: SecurityState = kind === 'certificateError' ? 'brokenHttps' : 'notSecure';
    t.info.load = 'idle';
    const display = setUrl(t, url, page.display ?? displayFor(url));
    t.info.title = hostOf(url);
    t.info.security = security;
    t.certificate = undefined;
    this.emit(w, {
      type: 'tab.updated',
      payload: { tabId: t.info.tabId, url, display, title: t.info.title, load: 'idle', security, blocked: [], popupBlocked: false },
    });
    this.emit(w, { type: 'security.state', payload: { tabId: t.info.tabId, state: security } });
    const payload: Record<string, unknown> = {
      interstitialId,
      tabId: t.info.tabId,
      kind,
      host: hostOf(url),
      canProceed: kind === 'httpsFirst' || !page.hsts,
    };
    if (kind === 'certificateError') payload.error = page.certError ?? 'invalid';
    this.emit(w, { type: 'interstitial.show', payload } as Event);
  }

  /** Commits `url` in `t` now: new session entry, tab update, security state, history visit. */
  private commitNow(w: MockWindow, t: MockTab, url: string, newEntry: boolean, page?: MockPage): void {
    const entry = this.entryFor(url, '', page ?? this.pageFor(url));
    if (newEntry || t.index < 0) {
      t.session = t.session.slice(0, t.index + 1);
      t.session.push(entry);
      t.index = t.session.length - 1;
    } else {
      t.session[t.index] = entry;
    }
    this.applyEntry(w, t, entry);
    if (entry.kind.kind === 'web' && /^https?:/u.test(url)) {
      this.history.unshift({ id: this.nextVisitId++, url, title: entry.title, visitMs: Date.now() });
      this.emitAll({ type: 'history.changed', payload: {} });
    }
  }

  private applyEntry(w: MockWindow, t: MockTab, entry: SessionEntry): void {
    const leftSite = originOf(t.info.url) !== originOf(entry.url);
    const display = setUrl(t, entry.url, entry.display);
    t.info.title = entry.title;
    t.info.kind = entry.kind;
    t.info.load = 'idle';
    t.info.canBack = t.index > 0;
    t.info.canForward = t.index < t.session.length - 1;
    t.info.security = entry.security;
    t.certificate = entry.certificate;
    if (leftSite) {
      t.info.blocked = [];
      t.info.popupBlocked = false;
    }
    if (!this.windows.has(w.id)) return;
    this.emit(w, {
      type: 'tab.updated',
      payload: {
        tabId: t.info.tabId,
        url: entry.url,
        display,
        title: entry.title,
        kind: entry.kind,
        load: 'idle',
        canBack: t.info.canBack,
        canForward: t.info.canForward,
        security: entry.security,
        blocked: structuredClone(t.info.blocked),
        popupBlocked: t.info.popupBlocked,
      },
    });
    const security: Record<string, unknown> = { tabId: t.info.tabId, state: entry.security };
    if (entry.certificate) security.certificate = entry.certificate;
    this.emit(w, { type: 'security.state', payload: security } as Event);
    this.emit(w, { type: 'nav.progress', payload: { tabId: t.info.tabId, progress: 1 } });
  }

  private clearDraft(w: MockWindow, t: MockTab): void {
    if (t.info.omniboxDraft === undefined) return;
    delete t.info.omniboxDraft;
    this.emit(w, { type: 'tab.updated', payload: { tabId: t.info.tabId, omniboxDraft: null } });
  }

  // -------------------------------------------------------------------------------------------
  // Omnibox

  private searchTemplate(): string {
    const engine = String(this.getSetting('search.defaultEngine'));
    if (engine === 'custom') {
      return String(this.getSetting('search.customTemplate')).replace('%s', '{searchTerms}');
    }
    return BUILTIN_ENGINES[engine] ?? BUILTIN_ENGINES.google ?? '';
  }

  private suggestions(text: string): Suggestion[] {
    const query = fold(text.trim());
    if (query === '') return [];
    const byUrl = new Map<string, { e: HistoryEntry; n: number }>();
    for (const e of this.history) {
      const bare = fold(e.url.replace(/^[a-z]+:\/\/(www\.)?/u, ''));
      if (bare.startsWith(query) || fold(e.title).includes(query) || fold(e.url).includes(query)) {
        const c = byUrl.get(e.url) ?? { e, n: 0 };
        c.n += 1;
        byUrl.set(e.url, c);
      }
    }
    const history = [...byUrl.values()]
      .sort((a, b) => b.n - a.n || b.e.visitMs - a.e.visitMs)
      .slice(0, 8)
      .map(({ e }): Suggestion => ({ kind: 'history', url: e.url, title: e.title || e.url, removable: true }));
    const items: Suggestion[] = [];
    const c = classify(text);
    if (c.kind === 'url' && !history.some((h) => h.url === c.url)) {
      items.push({ kind: 'url', url: c.url, title: c.url, removable: false });
    }
    items.push(...history);
    items.push({ kind: 'search', url: searchUrl(this.searchTemplate(), text.trim()), title: text.trim(), removable: false });
    return items;
  }

  private inlineCompletion(text: string): string | undefined {
    const typed = text.toLowerCase();
    if (typed === '' || /\s/u.test(typed)) return undefined;
    const counts = new Map<string, number>();
    for (const e of this.history) {
      const host = hostOf(e.url).replace(/^www\./u, '');
      if (host.startsWith(typed) && host.length > typed.length) counts.set(host, (counts.get(host) ?? 0) + 1);
    }
    const best = [...counts.entries()].sort((a, b) => b[1] - a[1])[0];
    return best ? best[0].slice(typed.length) : undefined;
  }

  // -------------------------------------------------------------------------------------------
  // History

  private queryHistory(p: PayloadOf<'history.query'>) {
    if (p.limit < 1 || p.limit > 500) fail('VALIDATION', 'must be between 1 and 500', 'limit');
    const words = fold(nfc(p.text ?? '')).split(/\s+/u).filter(Boolean);
    const matches = this.history.filter((e) => {
      if (p.before !== undefined && e.visitMs >= p.before) return false;
      const hay = fold(`${e.title} ${e.url}`);
      return words.every((w) => hay.includes(w));
    });
    const entries = matches.slice(0, p.limit).map((e) => ({ ...e }));
    const last = entries[entries.length - 1];
    return matches.length > p.limit && last ? { entries, nextBefore: last.visitMs } : { entries };
  }

  private deleteRange(range: TimeRange): void {
    const span = RANGE_MS[range];
    const since = span === null ? -Infinity : Date.now() - span;
    this.history = this.history.filter((e) => e.visitMs < since);
  }

  // -------------------------------------------------------------------------------------------
  // Settings

  private language(): Lang {
    return this.settings.get('general.language') === 'en' ? 'en' : 'vi';
  }

  private available(d: MockSettingDef): boolean {
    return d.availability === 'always' || this.platform === 'windows';
  }

  private defaultOf(d: MockSettingDef): unknown {
    return d.default === null ? this.initialLanguage : d.default;
  }

  private effective(d: MockSettingDef): unknown {
    if (!this.available(d)) return d.rule === 'bool' ? false : this.defaultOf(d);
    return this.settings.has(d.key) ? this.settings.get(d.key) : this.defaultOf(d);
  }

  private entry(d: MockSettingDef): SettingEntry {
    const available = this.available(d);
    return {
      key: d.key,
      section: d.section,
      kind: d.rule === 'bool' ? { type: 'bool' } : d.rule === 'choice' ? { type: 'choice', options: [...d.options] } : { type: 'text' },
      value: this.effective(d) as SettingEntry['value'],
      isDefault: !available || !this.settings.has(d.key) || (d.key === 'general.language' && this.settings.get(d.key) === this.initialLanguage),
      restartRequired: d.restartRequired,
      sensitive: d.lessSafe !== null,
      available,
    };
  }

  private validTemplate(value: string): boolean {
    const t = value.trim().replace('%s', '{searchTerms}');
    if (!t.includes('{searchTerms}')) return false;
    try {
      const u = new URL(t.replace(/\{searchTerms\}/gu, 'q'));
      return u.protocol === 'https:' && u.username === '' && u.password === '' && !u.host.includes('q');
    } catch {
      return false;
    }
  }

  private setSettingChecked(key: string, value: unknown, confirmed: boolean): void {
    const d = SCHEMA.find((x) => x.key === key);
    if (!d) fail('NOT_FOUND', 'unknown setting', key);
    if (!this.available(d)) fail('VALIDATION', 'not available on this platform', key);
    switch (d.rule) {
      case 'bool':
        if (typeof value !== 'boolean') fail('VALIDATION', 'must be true or false', key);
        break;
      case 'choice':
        if (typeof value !== 'string' || !d.options.includes(value)) fail('VALIDATION', `must be one of: ${d.options.join(', ')}`, key);
        break;
      case 'homePage': {
        const ok =
          typeof value === 'string' &&
          (value === NEW_TAB_URL ||
            (() => {
              try {
                const u = new URL(value);
                return (u.protocol === 'http:' || u.protocol === 'https:') && u.hostname !== '';
              } catch {
                return false;
              }
            })());
        if (!ok) fail('VALIDATION', 'must be an http or https address', key);
        break;
      }
      case 'searchTemplate':
        if (typeof value !== 'string') fail('VALIDATION', 'must be text', key);
        if (value.trim() !== '' && !this.validTemplate(value)) fail('VALIDATION', 'invalid search template', key);
        break;
    }
    const current = this.effective(d);
    if (key === 'search.defaultEngine' && value === 'custom' && !this.validTemplate(String(this.getSetting('search.customTemplate')))) {
      fail('VALIDATION', 'set a valid search.customTemplate before selecting custom', key);
    }
    if (key === 'search.customTemplate' && this.getSetting('search.defaultEngine') === 'custom' && String(value).trim() === '') {
      fail('VALIDATION', 'the custom template is in use by search.defaultEngine', key);
    }
    if (d.lessSafe !== null && value === d.lessSafe && current !== d.lessSafe && !confirmed) {
      fail('CONFLICT', 'confirmation required for a less safe value', key);
    }
    this.settings.set(key, value);
    if (JSON.stringify(current) !== JSON.stringify(value)) {
      this.emitAll({ type: 'settings.changed', payload: { key, value: value as never } });
    }
  }

  // -------------------------------------------------------------------------------------------
  // Events

  private emit(w: MockWindow, event: Event): void {
    w.seq += 1 + this.seqSkip;
    this.seqSkip = 0;
    const envelope = { v: 1, windowId: w.id, seq: w.seq, ...event } as AnyEventEnvelope;
    for (const l of this.listeners.get(w.id) ?? []) l(envelope);
  }

  private emitAll(event: Event): void {
    for (const w of this.windows.values()) this.emit(w, event);
  }
}
