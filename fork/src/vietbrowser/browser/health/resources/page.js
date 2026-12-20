// The Health page (change add-health-center, design D2, D5, task 4.3): the
// status line, the panel's suggestion and cards with their 5-minute trends,
// one table of every tab and extension of this profile with the browser's
// other parts as one row, and links. The trends are kept in this page's
// memory only.

import './strings.m.js';

import {addWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';

import {formatBytes, formatSpeed} from './format.js';
import {bytesOrDash, el, percentOrDash, plural, QuickActions, rowAction, rowName, sleepTab, StatusLine, str, updateKeyed, ValueCards} from './shared.js';

const status = new StatusLine();
const cards = new ValueCards(document.getElementById('values'), {page: true});
const actions = new QuickActions({
  suggestions: document.getElementById('suggestions'),
  ...cards.slots(),
});
let sortKey = 'memory';
let lastMetrics = null;
let updates = 0;

// The table sorts by memory, the default, CPU or network, highest first.
const SORT_VALUE = {
  memory: row => row.memory,
  cpu: row => row.cpuPercent,
  network: row => row.network,
};

function sorted(rows) {
  const value = SORT_VALUE[sortKey];
  return [...rows].sort((a, b) => {
    const x = value(a);
    const y = value(b);
    if (x === undefined || y === undefined) {
      return (x === undefined) - (y === undefined);
    }
    return y - x;
  });
}

function showSort() {
  for (const header of document.querySelectorAll('th[data-sort]')) {
    header.setAttribute(
        'aria-sort',
        header.dataset.sort === sortKey ? 'descending' : 'none');
  }
}

for (const header of document.querySelectorAll('th[data-sort]')) {
  header.querySelector('button').addEventListener('click', () => {
    sortKey = header.dataset.sort;
    showSort();
    if (lastMetrics) {
      drawTable(lastMetrics);
    }
  });
}
showSort();

// The cells of a row: name, window, memory, CPU, network, and "Sleep" or
// the reason the tab cannot sleep.
const COLUMNS = 6;
function cells(item) {
  while (item.children.length < COLUMNS) {
    item.append(el('td'));
  }
  item.children[1].className = 'window-column';
  return [...item.children];
}

// A tab or an extension (an extension offers nothing to do).
function refreshRow(item, row) {
  const [name, window, memory, cpu, network, state] = cells(item);
  name.textContent = rowName(row);
  window.textContent = row.kind !== 'tab' || row.window === undefined ?
      '' :
      str('windowNumber', row.window);
  memory.textContent = bytesOrDash(row.memory);
  cpu.textContent = percentOrDash(row.cpuPercent);
  network.textContent = formatSpeed(row.network || 0);
  const sleep = row.kind === 'tab' ? row.sleep : '';
  if (item.dataset.sleep !== sleep) {
    item.dataset.sleep = sleep;
    const action = rowAction(row, sleepTab);
    state.replaceChildren(...(action ? [action] : []));
  }
}

// The rows at the end, without titles (design D12): incognito tabs, other
// profiles, and the browser's other parts, every other process together.
async function drawGroups(metrics) {
  const groups = [];
  if (metrics.incognito) {
    groups.push({
      key: 'incognito',
      title: await plural('incognitoTabs', metrics.incognito.tabs),
      ...metrics.incognito,
    });
  }
  for (const [index, profile] of (metrics.otherProfiles || []).entries()) {
    groups.push({
      key: `profile-${index}`,
      ...profile,
      title: str('otherProfile', profile.name),
    });
  }
  const parts = metrics.parts || [];
  if (parts.length) {
    const sum = values => values.some(v => v !== undefined) ?
        values.reduce((total, v) => total + (v || 0), 0) :
        undefined;
    groups.push({
      key: 'parts',
      title: str('parts'),
      memory: sum(parts.map(part => part.memory)),
      cpuPercent: sum(parts.map(part => part.cpuPercent)),
    });
  }
  const refresh = (item, group) => {
    const [name, , memory, cpu] = cells(item);
    name.textContent = group.title;
    memory.textContent = bytesOrDash(group.memory);
    cpu.textContent = percentOrDash(group.cpuPercent);
  };
  // No empty row group for a screen reader to announce.
  document.getElementById('tab-groups').hidden = groups.length === 0;
  updateKeyed(
      document.getElementById('tab-groups'), groups, group => group.key,
      group => {
        const item = el('tr');
        refresh(item, group);
        return item;
      },
      refresh);
}

function drawTable(metrics) {
  const tabs = (metrics.tabs || []).map(row => ({kind: 'tab', ...row}));
  const extensions =
      (metrics.extensions || []).map(row => ({kind: 'extension', ...row}));
  updateKeyed(
      document.getElementById('tabs'), sorted([...tabs, ...extensions]),
      row => `${row.kind}:${row.id}`,
      row => {
        const item = el('tr');
        refreshRow(item, row);
        return item;
      },
      refreshRow);
  // The window column only when there is more than one window.
  const windows = new Set(
      tabs.map(row => row.window).filter(window => window !== undefined));
  document.getElementById('tabs-table')
      .classList.toggle('one-window', windows.size <= 1);
  drawGroups(metrics);
}

function drawMetrics(metrics) {
  lastMetrics = metrics;
  ++updates;
  cards.update(metrics);
  drawTable(metrics);
  actions.update(metrics);
}

document.getElementById('task-manager').addEventListener(
    'click', () => chrome.send('openTaskManager'));
document.getElementById('performance-settings').addEventListener(
    'click', () => chrome.send('openPerformanceSettings'));
document.getElementById('delete-data').addEventListener(
    'click', () => sendWithPromise('openDeleteBrowsingData'));

addWebUiListener('status-changed', value => status.show(value));
addWebUiListener('metrics-changed', drawMetrics);
sendWithPromise('getStatus').then(value => status.show(value));
actions.refresh();
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible') {
    actions.refresh();
  }
});

// The measured values come as "metrics-changed" every 2 seconds while the
// page is visible (design D4).
chrome.send('observeMetrics');

// For the tests: what the page keeps, how many updates it drew, and the
// formatter it uses.
window.healthPage = {
  trendLengths: () => cards.trendLengths(),
  updates: () => updates,
  formatBytes,
};
