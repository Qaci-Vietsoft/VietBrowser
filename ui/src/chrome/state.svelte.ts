// The chrome's view of one window, built only from what the core sends (design D6: "the UI
// never derives truth on its own"). Commands go out through the protocol client; the state
// changes when the core's events come back.
import type {
  ChromeFocusRegion,
  DialogShow,
  Disposition,
  ExternalSchemePrompt,
  InterstitialAction,
  InterstitialShow,
  NavError,
  NoticeKind,
  OmniboxSuggestions,
  TabInfo,
  TabUpdate,
  WindowSnapshot,
} from '../protocol';
import { applyLanguage } from '../lib/bootstrap';
import { ProtocolError, type ProtocolClient } from '../lib/protocol/client';

/**
 * A tab as the chrome shows it: the core's `TabInfo` (with `display` and, from snapshots,
 * `certificate`) plus what other events add.
 */
export interface TabUi extends TabInfo {
  progress: number;
  /** The failed navigation shown as an error page. */
  error: NavError | undefined;
  interstitial: InterstitialShow | undefined;
  /** Pending script dialogs of this tab, oldest first; shown only while the tab is active. */
  dialogs: DialogShow[];
  prompts: ExternalSchemePrompt[];
  /** The user chose "wait" on the unresponsive page (local only). */
  waiting: boolean;
}

export interface FocusRequest {
  region: ChromeFocusRegion;
  selectAll: boolean;
  /** Increments with every request, so the same region can be requested twice. */
  n: number;
}

function toUi(tab: TabInfo, previous?: TabUi): TabUi {
  return {
    ...tab,
    progress: previous?.progress ?? (tab.load === 'loading' ? 0.1 : 1),
    error: tab.load === 'failed' ? previous?.error : undefined,
    interstitial: previous?.interstitial,
    dialogs: previous?.dialogs ?? [],
    prompts: previous?.prompts ?? [],
    waiting: false,
  };
}

export class ChromeState {
  readonly client: ProtocolClient;
  readonly windowId: number;

  tabs = $state<TabUi[]>([]);
  activeTabId = $state(0);
  fullscreen = $state(false);
  /** The origin named by the fullscreen notice, set each time content enters fullscreen. */
  fullscreenNotice = $state<{ origin: string; n: number } | null>(null);
  notices = $state<NoticeKind[]>([]);
  focusRequest = $state<FocusRequest | null>(null);
  suggestions = $state<OmniboxSuggestions | null>(null);
  searchEngine = $state('google');
  closing = $state(false);
  /** Text announced by the polite live region (keyboard reorder). */
  announcement = $state('');

  private focusCounter = 0;

  constructor(client: ProtocolClient) {
    this.client = client;
    this.windowId = client.context.windowId;
    this.subscribe();
  }

  get active(): TabUi | undefined {
    return this.tabs.find((t) => t.tabId === this.activeTabId);
  }

  tab(tabId: number): TabUi | undefined {
    return this.tabs.find((t) => t.tabId === tabId);
  }

  requestFocus(region: ChromeFocusRegion, selectAll = false): void {
    this.focusCounter += 1;
    this.focusRequest = { region, selectAll, n: this.focusCounter };
  }

  // -------------------------------------------------------------------------------------------
  // Events

  applySnapshot(s: WindowSnapshot): void {
    this.tabs = s.tabs.map((t) => toUi(t, this.tab(t.tabId)));
    this.activeTabId = s.activeTabId;
    this.fullscreen = s.fullscreen;
  }

  private update(change: TabUpdate): void {
    const tab = this.tab(change.tabId);
    if (!tab) return;
    // `rest` still holds `tabId`, which is the tab's own id.
    const { display, faviconUrl, omniboxDraft, openerTabId, ...rest } = change;
    Object.assign(tab, rest);
    // The display form belongs to one URL and comes with it; `null` when the URL has no host. A
    // new URL without one must not keep the old host's.
    if (display) tab.display = display;
    else if (display === null || change.url !== undefined) delete tab.display;
    if (faviconUrl === null) delete tab.faviconUrl;
    else if (faviconUrl !== undefined) tab.faviconUrl = faviconUrl;
    if (omniboxDraft === null) delete tab.omniboxDraft;
    else if (omniboxDraft !== undefined) tab.omniboxDraft = omniboxDraft;
    if (openerTabId === null) delete tab.openerTabId;
    else if (openerTabId !== undefined) tab.openerTabId = openerTabId;
    if (change.load === 'loading') {
      tab.error = undefined;
      tab.interstitial = undefined;
      tab.progress = Math.min(tab.progress, 0.1);
      tab.waiting = false;
    }
    if (change.url !== undefined && change.load !== 'failed') {
      tab.error = undefined;
      tab.interstitial = undefined;
    }
    if (change.load === 'crashed' || change.load === 'unresponsive') tab.waiting = false;
  }

  private subscribe(): void {
    const c = this.client;
    c.on('window.snapshot', (s) => this.applySnapshot(s));
    c.on('window.closing', () => (this.closing = true));
    c.on('tab.created', ({ tab, index }) => {
      if (this.tab(tab.tabId)) return;
      this.tabs.splice(Math.min(index, this.tabs.length), 0, toUi(tab));
    });
    c.on('tab.updated', (u) => this.update(u));
    c.on('tab.closed', ({ tabId }) => {
      this.tabs = this.tabs.filter((t) => t.tabId !== tabId);
    });
    c.on('tab.moved', ({ tabId, toIndex }) => {
      const from = this.tabs.findIndex((t) => t.tabId === tabId);
      if (from < 0) return;
      const [tab] = this.tabs.splice(from, 1);
      if (tab) this.tabs.splice(Math.min(toIndex, this.tabs.length), 0, tab);
    });
    c.on('tab.activated', ({ tabId }) => (this.activeTabId = tabId));
    c.on('nav.progress', ({ tabId, progress }) => {
      const tab = this.tab(tabId);
      if (tab) tab.progress = progress;
    });
    c.on('nav.error', (e) => {
      const tab = this.tab(e.tabId);
      if (tab) tab.error = e;
    });
    c.on('security.state', ({ tabId, state, certificate }) => {
      const tab = this.tab(tabId);
      if (!tab) return;
      tab.security = state;
      if (certificate) tab.certificate = certificate;
      else delete tab.certificate;
    });
    c.on('permission.blocked', ({ tabId, permission }) => {
      const tab = this.tab(tabId);
      if (!tab) return;
      const same = (p: typeof permission) =>
        p.kind === permission.kind && p.origin === permission.origin && p.embeddingOrigin === permission.embeddingOrigin;
      if (!tab.blocked.some(same)) tab.blocked.push(permission);
    });
    c.on('popup.blocked', ({ tabId }) => {
      const tab = this.tab(tabId);
      if (tab) tab.popupBlocked = true;
    });
    c.on('omnibox.suggestions', (s) => (this.suggestions = s));
    c.on('fullscreen.changed', ({ fullscreen, origin }) => {
      this.fullscreen = fullscreen;
      this.fullscreenNotice = fullscreen ? { origin, n: (this.fullscreenNotice?.n ?? 0) + 1 } : null;
    });
    c.on('dialog.show', (d) => this.tab(d.tabId)?.dialogs.push(d));
    c.on('dialog.dismissed', ({ dialogId }) => {
      for (const tab of this.tabs) tab.dialogs = tab.dialogs.filter((d) => d.dialogId !== dialogId);
    });
    c.on('interstitial.show', (i) => {
      const tab = this.tab(i.tabId);
      if (tab) tab.interstitial = i;
    });
    c.on('externalScheme.prompt', (p) => this.tab(p.tabId)?.prompts.push(p));
    c.on('settings.changed', ({ key, value }) => {
      if (key === 'general.language') applyLanguage(value);
      if (key === 'search.defaultEngine' && typeof value === 'string') this.searchEngine = value;
    });
    c.on('notice.show', ({ notice }) => this.addNotice(notice));
    c.on('focus.chrome', ({ region, selectAll }) => this.requestFocus(region, selectAll));
  }

  addNotice(notice: NoticeKind): void {
    if (!this.notices.includes(notice)) this.notices.push(notice);
  }

  dismissNotice(notice: NoticeKind): void {
    this.notices = this.notices.filter((n) => n !== notice);
  }

  // -------------------------------------------------------------------------------------------
  // Commands

  /** Sends a command; failures are reported to the console only (the core logs them). */
  private async send<T>(p: Promise<T>): Promise<T | undefined> {
    try {
      return await p;
    } catch (e) {
      if (!(e instanceof ProtocolError)) throw e;
      console.warn(`command failed: ${e.code}`);
      return undefined;
    }
  }

  async loadSettings(): Promise<void> {
    const r = await this.send(this.client.command('settings.get', { keys: ['general.language', 'search.defaultEngine'] }));
    for (const s of r?.settings ?? []) {
      if (s.key === 'general.language') applyLanguage(s.value);
      if (s.key === 'search.defaultEngine' && typeof s.value === 'string') this.searchEngine = s.value;
    }
  }

  async newTab(): Promise<void> {
    try {
      await this.client.command('tab.create', { windowId: this.windowId });
      this.requestFocus('omnibox', true);
    } catch (e) {
      if (!(e instanceof ProtocolError)) throw e;
      // No tab was added (tabs appear only through `tab.created`); tell the user.
      this.addNotice('tabCreationFailed');
    }
  }

  closeTab(tabId: number) {
    return this.send(this.client.command('tab.close', { windowId: this.windowId, tabId }));
  }

  activate(tabId: number) {
    if (tabId === this.activeTabId) return Promise.resolve(undefined);
    return this.send(this.client.command('tab.activate', { windowId: this.windowId, tabId }));
  }

  move(tabId: number, toIndex: number) {
    return this.send(this.client.command('tab.move', { windowId: this.windowId, tabId, toIndex }));
  }

  reopenClosed() {
    return this.send(this.client.command('tab.reopenClosed', { windowId: this.windowId }));
  }

  newWindow() {
    return this.send(this.client.command('window.new', {}));
  }

  selectTabAt(index: number) {
    const tab = index < 0 ? this.tabs[this.tabs.length - 1] : this.tabs[index];
    return tab ? this.activate(tab.tabId) : Promise.resolve(undefined);
  }

  cycleTab(delta: number) {
    const i = this.tabs.findIndex((t) => t.tabId === this.activeTabId);
    const n = this.tabs.length;
    if (n === 0) return Promise.resolve(undefined);
    return this.selectTabAt((((i + delta) % n) + n) % n);
  }

  back() {
    const t = this.active;
    return t?.canBack ? this.send(this.client.command('nav.back', { windowId: this.windowId, tabId: t.tabId })) : undefined;
  }

  forward() {
    const t = this.active;
    return t?.canForward ? this.send(this.client.command('nav.forward', { windowId: this.windowId, tabId: t.tabId })) : undefined;
  }

  reload(bypassCache = false, tabId = this.activeTabId) {
    return this.send(this.client.command('nav.reload', { windowId: this.windowId, tabId, bypassCache }));
  }

  stop() {
    return this.send(this.client.command('nav.stop', { windowId: this.windowId, tabId: this.activeTabId }));
  }

  home() {
    return this.send(this.client.command('nav.home', { windowId: this.windowId, tabId: this.activeTabId }));
  }

  open(url: string, disposition: Disposition) {
    return this.send(this.client.command('nav.open', { windowId: this.windowId, tabId: this.activeTabId, url, disposition }));
  }

  exitFullscreen() {
    return this.send(this.client.command('fullscreen.exit', { windowId: this.windowId }));
  }

  focusContent() {
    return this.send(this.client.command('focus.content', { windowId: this.windowId }));
  }

  restart() {
    return this.send(this.client.command('app.restart', {}));
  }

  async respondDialog(tabId: number, dialogId: number, accept: boolean, text?: string): Promise<void> {
    const payload = text === undefined ? { dialogId, accept } : { dialogId, accept, text };
    await this.send(this.client.command('dialog.respond', payload));
    const tab = this.tab(tabId);
    if (tab) tab.dialogs = tab.dialogs.filter((d) => d.dialogId !== dialogId);
  }

  async respondInterstitial(tabId: number, interstitialId: number, action: InterstitialAction): Promise<void> {
    await this.send(this.client.command('interstitial.respond', { interstitialId, action }));
    const tab = this.tab(tabId);
    if (tab?.interstitial?.interstitialId === interstitialId) tab.interstitial = undefined;
  }

  async respondExternal(tabId: number, promptId: number, allow: boolean): Promise<void> {
    await this.send(this.client.command('externalScheme.respond', { promptId, allow }));
    const tab = this.tab(tabId);
    if (tab) tab.prompts = tab.prompts.filter((p) => p.promptId !== promptId);
  }
}
