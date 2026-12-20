// What the Health panel and the Health page share (change add-health-center,
// design D5, D6, D7, D8, D9, D10): the status line, the cards, the rows of
// tabs and extensions, and the actions, each on the card it helps (task 4.3).
//
// Everything is drawn with DOM calls and textContent: no markup is built
// from strings. Values the browser does not send are shown as a dash, never
// as 0 (spec resource-monitoring, platform-support).

import {addWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import {PluralStringProxyImpl} from 'chrome://resources/js/plural_string_proxy.js';

import {formatBytes, formatMinutes, formatPercent, formatSpeed} from './format.js';

export const NO_VALUE = '—';

// An element with a class, text and attributes.
export function el(tag, {cls, text, attrs} = {}, ...children) {
  const node = document.createElement(tag);
  if (cls) {
    node.className = cls;
  }
  if (text !== undefined) {
    node.textContent = text;
  }
  for (const [name, value] of Object.entries(attrs || {})) {
    node.setAttribute(name, value);
  }
  node.append(...children);
  return node;
}

export function str(key, ...args) {
  return args.length ? loadTimeData.getStringF(key, ...args) :
                       loadTimeData.getString(key);
}

// Words with a count, asked of the browser once each.
const plurals = new Map();
export function plural(name, count) {
  const key = `${name}/${count}`;
  if (!plurals.has(key)) {
    plurals.set(
        key, PluralStringProxyImpl.getInstance().getPluralString(name, count));
  }
  return plurals.get(key);
}

export function bytesOrDash(bytes) {
  return bytes === undefined ? NO_VALUE : formatBytes(bytes);
}

export function percentOrDash(percent) {
  return percent === undefined ? NO_VALUE : formatPercent(percent);
}

// The status line (design D6), and its announcement: a change is read out
// through a polite live region at most once every 10 seconds (design D5).
export class StatusLine {
  constructor() {
    this.line_ = document.getElementById('status');
    this.label_ = document.getElementById('status-label');
    this.cause_ = document.getElementById('status-cause');
    this.live_ = document.getElementById('live');
    this.announced_ = '';
    this.lastAnnouncement_ = -Infinity;
    this.timer_ = 0;
  }

  show(status) {
    this.line_.classList.remove('muted');
    this.line_.dataset.level = status.level;
    this.label_.textContent = status.label;
    this.cause_.textContent = status.cause;
    this.announce_([status.label, status.cause].filter(Boolean).join('. '));
  }

  announce_(text) {
    if (!this.announced_) {
      // The first status is read with the page itself.
      this.announced_ = text;
      this.lastAnnouncement_ = performance.now();
      return;
    }
    this.pending_ = text;
    if (this.timer_) {
      return;
    }
    const wait =
        Math.max(0, this.lastAnnouncement_ + 10000 - performance.now());
    this.timer_ = setTimeout(() => {
      this.timer_ = 0;
      // A timer can fire a fraction of a millisecond early: wait the rest.
      if (performance.now() - this.lastAnnouncement_ < 10000) {
        this.announce_(this.pending_);
        return;
      }
      if (this.pending_ !== this.announced_) {
        this.announced_ = this.pending_;
        this.lastAnnouncement_ = performance.now();
        this.live_.textContent = this.pending_;
      }
    }, wait);
  }
}

// The cards' icons: 24 x 24 line drawings, decorative (the card's name is
// in text beside them).
const SVG = 'http://www.w3.org/2000/svg';
const ICONS = {
  memory: ['M3 7h18v9H3z', 'M7 16v3M11 16v3M15 16v3M19 16v3',
           'M6 10h3v3H6zM11 10h3v3h-3zM16 10h2v3h-2z'],
  cpu: ['M7 7h10v10H7z', 'M10 10h4v4h-4z',
        'M10 3v4M14 3v4M10 17v4M14 17v4M3 10h4M3 14h4M17 10h4M17 14h4'],
  disk: ['M3 6h18v12H3z', 'M3 13h18', 'M16 15.5h2'],
  battery: ['M2 8h17v8H2z', 'M21 11v2', 'M5 11h7v2H5z'],
  network: ['M8 20V4M4 8l4-4 4 4', 'M16 4v16M12 16l4 4 4-4'],
  duplicates: ['M8 8h12v12H8z', 'M4 16V4h12'],
};

export function icon(name) {
  const svg = document.createElementNS(SVG, 'svg');
  svg.setAttribute('class', 'icon');
  svg.setAttribute('viewBox', '0 0 24 24');
  svg.setAttribute('aria-hidden', 'true');
  for (const d of ICONS[name]) {
    const path = document.createElementNS(SVG, 'path');
    path.setAttribute('d', d);
    svg.append(path);
  }
  return svg;
}

// A card (design D5): its icon and name, its main value, lines under it,
// its trend on the page, and the actions that help with it.
class Card {
  constructor(parent, name, label, trend) {
    this.root = el('div', {cls: 'card', attrs: {id: `card-${name}`}});
    this.value_ = el('dd', {cls: 'card-value'});
    this.lines_ = el('dd', {cls: 'card-lines'});
    // Empty until the actions put something in; hidden while all of it is
    // (health.css).
    this.actions = el('dd', {cls: 'card-actions'});
    this.root.append(
        el('dt', {cls: 'card-label'}, icon(name), el('span', {text: label})),
        this.value_, this.lines_);
    if (trend) {
      this.trend_ = new Trend(this.root);
    }
    this.root.append(this.actions);
    parent.append(this.root);
  }

  set(value, ...lines) {
    this.value_.textContent = value;
    const shown = lines.filter(Boolean);
    this.lines_.replaceChildren(...shown.map(line => el('span', {text: line})));
    // No empty definition for a screen reader to land on.
    this.lines_.hidden = shown.length === 0;
  }

  sample(value) {
    if (this.trend_) {
      this.trend_.add(value);
    }
  }

  hide(hidden) {
    this.root.hidden = hidden;
  }
}

// A card's line over the last 5 minutes, kept in memory only while the page
// is open (spec resource-monitoring, nothing-kept-nothing-sent). It is
// decorative: the values are in text beside it.
const TREND_POINTS = 150;
class Trend {
  constructor(parent) {
    this.values_ = [];
    this.svg_ = document.createElementNS(SVG, 'svg');
    this.svg_.setAttribute('class', 'trend');
    this.svg_.setAttribute('viewBox', `0 0 ${TREND_POINTS - 1} 32`);
    this.svg_.setAttribute('preserveAspectRatio', 'none');
    this.svg_.setAttribute('aria-hidden', 'true');
    this.line_ = document.createElementNS(SVG, 'polyline');
    this.svg_.append(this.line_);
    parent.append(this.svg_);
  }

  add(value) {
    if (value === undefined || !Number.isFinite(value)) {
      return;
    }
    this.values_.push(value);
    if (this.values_.length > TREND_POINTS) {
      this.values_.shift();
    }
    const max = Math.max(...this.values_, 1e-9);
    const start = TREND_POINTS - this.values_.length;
    this.line_.setAttribute(
        'points',
        this.values_.map((v, i) => `${start + i},${(31 - 30 * v / max)}`)
            .join(' '));
  }

  get length() {
    return this.values_.length;
  }
}

// The cards: memory, CPU, disk and battery; on the page also network, and
// the browser's graphics memory on the memory card, each with its trend.
// The main value is the computer's; "Browser" names VietBrowser's share,
// once (spec health-center, one-card-per-resource).
export class ValueCards {
  constructor(parent, {page}) {
    this.page_ = page;
    this.memory_ = new Card(parent, 'memory', str('memory'), page);
    this.cpu_ = new Card(parent, 'cpu', str('cpu'), page);
    this.disk_ = new Card(parent, 'disk', str('disk'), page);
    this.battery_ = new Card(parent, 'battery', str('battery'), page);
    this.battery_.hide(true);
    if (page) {
      this.network_ = new Card(parent, 'network', str('network'), page);
    }
  }

  // Where the actions go (design D5).
  slots() {
    return {
      memory: this.memory_.actions,
      disk: this.disk_.actions,
      battery: this.battery_.actions,
    };
  }

  // The number of points each trend holds, for the tests.
  trendLengths() {
    return [this.memory_, this.cpu_, this.disk_, this.battery_, this.network_]
        .filter(card => card && card.trend_)
        .map(card => card.trend_.length);
  }

  update(metrics) {
    const computer = metrics.computer || {};
    const browser = metrics.browser || {};
    const browserLabel = str('browser');

    const total = computer.memoryTotal;
    const used = total !== undefined && computer.memoryAvailable !== undefined ?
        total - computer.memoryAvailable :
        undefined;
    this.memory_.set(
        used === undefined ? bytesOrDash(total) :
                             str('memoryOfTotal', formatBytes(used),
                                 formatBytes(total)),
        `${browserLabel} ${bytesOrDash(browser.memory)}`,
        this.page_ ?
            `${str('graphicsMemory')} ${bytesOrDash(browser.gpuMemory)}` :
            '');
    this.memory_.sample(used !== undefined && total ? 100 * used / total :
                                                      undefined);

    this.cpu_.set(
        percentOrDash(computer.cpuPercent),
        `${browserLabel} ${percentOrDash(browser.cpuPercent)}`);
    this.cpu_.sample(computer.cpuPercent);

    this.disk_.set(
        computer.diskFree === undefined ?
            NO_VALUE :
            str('diskFree', formatBytes(computer.diskFree)));
    this.disk_.sample(computer.diskFree);

    // No battery: no card (spec resource-monitoring, values-for-the-computer).
    const battery = metrics.battery;
    this.battery_.hide(!battery);
    if (battery) {
      this.battery_.set(
          percentOrDash(battery.percent),
          str(battery.onExternalPower ? 'charging' : 'notCharging'),
          battery.minutesLeft === undefined ?
              '' :
              str('timeLeft', formatMinutes(battery.minutesLeft)));
      this.battery_.sample(battery.percent);
    }

    // Download and upload, each once.
    if (this.network_) {
      const network = metrics.network;
      const speed = value => network ? formatSpeed(value) : NO_VALUE;
      this.network_.set(
          `${str('download')} ${speed(network && network.downloadPerSecond)}`,
          `${str('upload')} ${speed(network && network.uploadPerSecond)}`);
      this.network_.sample(network && network.downloadPerSecond);
    }
  }
}

// What a tab's row offers: "Sleep" when it can sleep, otherwise the reason
// in words (design D7). Extensions offer nothing.
export function rowAction(row, onSleep) {
  if (row.kind !== 'tab') {
    return null;
  }
  if (row.sleep === 'canSleep') {
    const button = el('button', {
      cls: 'row-button',
      text: str('sleep'),
      attrs: {type: 'button', 'aria-label': str('sleepTab', row.title)},
    });
    button.addEventListener('click', () => onSleep(row, button));
    return button;
  }
  return el('span', {cls: 'reason', text: str(`sleepState_${row.sleep}`)});
}

// The name a row shows.
export function rowName(row) {
  return row.kind === 'extension' ? str('extensionRow', row.title) :
                                    row.title;
}

// Puts a tab to sleep from its row; the row shows it asleep at the next
// update. A tab that could not sleep, such as one that started playing
// sound, keeps its button.
export function sleepTab(row, button) {
  button.disabled = true;
  sendWithPromise('sleepTab', row.id).then(result => {
    if (!result.tabs) {
      button.disabled = false;
    }
  });
}

// Replaces `parent`'s children with `items`, keeping each element whose key
// is unchanged, so that the keyboard focus stays on its button across the
// updates every 2 seconds.
export function updateKeyed(parent, items, keyOf, make, refresh) {
  const focused = document.activeElement;
  const existing = new Map();
  for (const child of parent.children) {
    existing.set(child.dataset.key, child);
  }
  const children = items.map(item => {
    const key = keyOf(item);
    let node = existing.get(key);
    if (node) {
      refresh(node, item);
    } else {
      node = make(item);
      node.dataset.key = key;
    }
    return node;
  });
  const same = children.length === parent.children.length &&
      children.every((child, i) => parent.children[i] === child);
  if (!same) {
    parent.replaceChildren(...children);
    if (focused && focused !== document.activeElement &&
        parent.contains(focused)) {
      focused.focus();
    }
  }
}

// The actions (design D5): sleep inactive tabs and Memory Saver on the
// memory card, clear cached files after a confirmation on the disk card,
// Energy Saver on the battery card, and close duplicate tabs with Undo
// above the cards. Each shows its effect before it runs and a short result
// after. An action that cannot be done is not shown; its result stays.
export class QuickActions {
  constructor({suggestions, memory, disk, battery}) {
    // Sleep inactive tabs.
    this.sleepButton_ = el('button', {
      cls: 'action-button',
      attrs: {type: 'button', id: 'sleep-inactive'},
    });
    this.sleepLabel_ = el('span');
    this.sleepEstimate_ = el('span', {cls: 'estimate'});
    this.sleepButton_.append(this.sleepLabel_, this.sleepEstimate_);
    this.sleepResult_ =
        el('p', {cls: 'result', attrs: {id: 'sleep-result', role: 'status'}});
    this.sleepButton_.addEventListener('click', () => this.sleepInactive_());

    // Close duplicate tabs, then Undo for 10 seconds.
    this.duplicatesButton_ = el('button', {
      cls: 'action-button',
      attrs: {type: 'button', id: 'close-duplicates'},
    });
    this.duplicatesLabel_ = el('span');
    this.duplicatesButton_.append(icon('duplicates'), this.duplicatesLabel_);
    this.duplicatesButton_.addEventListener(
        'click', () => this.closeDuplicates_());
    this.duplicatesText_ = el('span');
    this.undoButton_ = el('button', {
      cls: 'link',
      text: str('undo'),
      attrs: {type: 'button', id: 'undo'},
    });
    this.undoButton_.hidden = true;
    this.undoButton_.addEventListener('click', () => this.undo_());
    this.duplicatesResult_ = el(
        'p', {cls: 'result', attrs: {id: 'duplicates-result', role: 'status'}},
        this.duplicatesText_, this.undoButton_);

    // Clear cached files, after a confirmation that names what is kept.
    this.cacheButton_ = el('button', {
      cls: 'action-button',
      attrs: {type: 'button', id: 'clear-cache', 'aria-expanded': 'false'},
    });
    this.cacheEstimate_ = el('span', {cls: 'estimate'});
    this.cacheButton_.append(el('span', {text: str('clearCache')}),
                             this.cacheEstimate_);
    this.cacheButton_.addEventListener('click', () => this.confirmCache_(true));
    this.cacheClear_ = el('button', {
      cls: 'action-button primary',
      text: str('clear'),
      attrs: {type: 'button', id: 'cache-clear'},
    });
    this.cacheClear_.addEventListener('click', () => this.clearCache_());
    const cancel = el('button', {
      cls: 'action-button',
      text: str('cancel'),
      attrs: {type: 'button', id: 'cache-cancel'},
    });
    cancel.addEventListener('click', () => this.confirmCache_(false));
    const more = el('button', {
      cls: 'link',
      text: str('deleteBrowsingData'),
      attrs: {type: 'button', id: 'delete-browsing-data'},
    });
    more.addEventListener(
        'click', () => sendWithPromise('openDeleteBrowsingData'));
    this.cacheConfirm_ = el(
        'div', {
          cls: 'confirm',
          attrs: {
            id: 'cache-confirm',
            role: 'group',
            'aria-labelledby': 'cache-confirm-text',
          },
        },
        el('p', {
          text: str('clearCacheConfirm'),
          attrs: {id: 'cache-confirm-text'},
        }),
        el('div', {cls: 'buttons'}, this.cacheClear_, cancel), more);
    this.cacheConfirm_.hidden = true;
    this.cacheResult_ =
        el('p', {cls: 'result', attrs: {id: 'cache-result', role: 'status'}});

    // The switches.
    this.memorySaver_ = new Switch('memory-saver', str('memorySaver'),
                                   on => sendWithPromise('setMemorySaver', on));
    this.energySaver_ = new Switch('energy-saver', str('energySaver'),
                                   on => sendWithPromise('setEnergySaver', on));

    this.sleepAction_ =
        el('div', {cls: 'action'}, this.sleepButton_, this.sleepResult_);
    this.duplicatesAction_ = el(
        'div', {cls: 'action'}, this.duplicatesButton_, this.duplicatesResult_);
    this.suggestions_ = suggestions;
    suggestions.append(this.duplicatesAction_);
    memory.append(this.sleepAction_, this.memorySaver_.root);
    disk.append(el('div', {cls: 'action'}, this.cacheButton_,
                   this.cacheConfirm_, this.cacheResult_));
    battery.append(this.energySaver_.root);
    // Nothing to do yet: nothing shown until the first values come.
    this.sleepButton_.hidden = true;
    this.duplicatesButton_.hidden = true;
    this.showWhatCanBeDone_();

    addWebUiListener('savers-changed', savers => this.showSavers_(savers));
    this.preview_ = {tabs: 0, duplicates: 0};
  }

  // Asks again for what is not in the metrics: the cache's size and the
  // switches. Called when the panel or the page is shown.
  refresh() {
    sendWithPromise('getCachedFiles').then(size => this.showCache_(size));
    sendWithPromise('getSavers').then(savers => this.showSavers_(savers));
  }

  // An action shows while it can be done or while its result is in view
  // (spec health-center, each-action-where-it-helps#nothing-to-do).
  showWhatCanBeDone_() {
    this.sleepAction_.hidden =
        this.sleepButton_.hidden && !this.sleepResult_.textContent;
    this.duplicatesAction_.hidden = this.duplicatesButton_.hidden &&
        !this.duplicatesText_.textContent && this.undoButton_.hidden;
    this.suggestions_.hidden = this.duplicatesAction_.hidden;
  }

  update(metrics) {
    const sleep = metrics.sleepInactive || {tabs: 0};
    this.preview_.tabs = sleep.tabs;
    this.sleepButton_.hidden = sleep.tabs === 0;
    this.sleepButton_.disabled = sleep.tabs === 0;
    if (sleep.tabs === 0) {
      this.sleepLabel_.textContent = '';
      this.sleepEstimate_.textContent = '';
    } else {
      plural('sleepInactive', sleep.tabs).then(text => {
        if (this.preview_.tabs === sleep.tabs) {
          this.sleepLabel_.textContent = text;
        }
      });
      this.sleepEstimate_.textContent = sleep.memory === undefined ?
          '' :
          str('about', formatBytes(sleep.memory));
    }

    const duplicates = (metrics.duplicates && metrics.duplicates.tabs) || 0;
    this.preview_.duplicates = duplicates;
    this.duplicatesButton_.hidden = duplicates === 0;
    this.duplicatesButton_.disabled = duplicates === 0;
    if (duplicates !== 0) {
      plural('closeDuplicates', duplicates).then(text => {
        if (this.preview_.duplicates === duplicates) {
          this.duplicatesLabel_.textContent = text;
        }
      });
    }
    this.showWhatCanBeDone_();
  }

  sleepInactive_() {
    this.sleepButton_.disabled = true;
    sendWithPromise('sleepInactiveTabs').then(result => {
      this.sleepResult_.textContent = result.tabs === 0 ?
          str('nothingToSleep') :
          str('freed', formatBytes(result.memory));
      this.showWhatCanBeDone_();
    });
  }

  async closeDuplicates_() {
    this.duplicatesButton_.disabled = true;
    const result = await sendWithPromise('closeDuplicateTabs');
    const parts = [await plural('closedTabs', result.closed)];
    if (result.inUse) {
      parts.push(await plural('tabsInUse', result.inUse));
    }
    if (result.waiting) {
      parts.push(await plural('pagesAsking', result.waiting));
    }
    this.duplicatesText_.textContent = parts.join(' ');
    this.undoButton_.hidden = !result.canUndo;
    this.showWhatCanBeDone_();
    clearTimeout(this.undoTimer_);
    if (result.canUndo) {
      this.undoTimer_ = setTimeout(() => {
        this.undoButton_.hidden = true;
        this.duplicatesText_.textContent = '';
        this.showWhatCanBeDone_();
      }, 10000);
    }
  }

  async undo_() {
    clearTimeout(this.undoTimer_);
    this.undoButton_.hidden = true;
    const result = await sendWithPromise('undoCloseDuplicateTabs');
    this.duplicatesText_.textContent =
        await plural('reopenedTabs', result.reopened);
    this.showWhatCanBeDone_();
  }

  confirmCache_(open) {
    this.cacheConfirm_.hidden = !open;
    this.cacheButton_.setAttribute('aria-expanded', String(open));
    (open ? this.cacheClear_ : this.cacheButton_).focus();
  }

  clearCache_() {
    this.confirmCache_(false);
    this.cacheButton_.disabled = true;
    sendWithPromise('clearCachedFiles').then(result => {
      this.cacheButton_.disabled = false;
      this.cacheResult_.textContent =
          str(result.cleared ? 'cacheCleared' : 'cacheNotCleared');
      this.showCache_(result);
    });
  }

  showCache_(size) {
    this.cacheEstimate_.textContent =
        size.bytes === undefined ? '' : str('about', formatBytes(size.bytes));
  }

  showSavers_(savers) {
    this.memorySaver_.show(savers.memorySaver);
    this.energySaver_.show(savers.energySaver);
  }
}

// A switch, as Settings > Performance has, read-only with "Managed by your
// organization" when a policy sets it (design D10).
class Switch {
  constructor(id, label, set) {
    const labelId = `${id}-label`;
    const managedId = `${id}-managed`;
    this.button_ = el('button', {
      cls: 'switch',
      attrs: {
        type: 'button',
        role: 'switch',
        id,
        'aria-checked': 'false',
        'aria-labelledby': labelId,
      },
    });
    this.button_.append(el('span', {cls: 'knob', attrs: {'aria-hidden': 'true'}}));
    this.managed_ = el('p', {
      cls: 'managed',
      text: str('managedByOrganization'),
      attrs: {id: managedId},
    });
    this.managed_.hidden = true;
    this.root = el(
        'div', {cls: 'switch-row'},
        el('span', {cls: 'switch-label', text: label, attrs: {id: labelId}}),
        this.button_, this.managed_);
    this.root.hidden = true;
    this.button_.addEventListener('click', () => {
      // A switch a policy sets stays reachable, to be read, but does not
      // change.
      if (this.button_.getAttribute('aria-disabled') === 'true') {
        return;
      }
      const on = this.button_.getAttribute('aria-checked') !== 'true';
      set(on).then(savers => {
        this.show(savers[id === 'memory-saver' ? 'memorySaver' :
                                                 'energySaver']);
      });
    });
  }

  show(state) {
    this.root.hidden = !state.shown;
    this.button_.setAttribute('aria-checked', String(state.on));
    this.button_.setAttribute('aria-disabled', String(state.managed));
    this.managed_.hidden = !state.managed;
    if (state.managed) {
      this.button_.setAttribute('aria-describedby', this.managed_.id);
    } else {
      this.button_.removeAttribute('aria-describedby');
    }
  }
}
