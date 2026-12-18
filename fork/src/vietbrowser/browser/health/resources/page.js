// The Health page (change add-health-center, design D2, D5): the status
// line, six value cards with their 5-minute trends, every tab and extension
// of this profile, the browser's other parts, the panel's actions and links.
// The trends are kept in this page's memory only.

import './strings.m.js';

import {addWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';

import {formatBytes, formatSpeed} from './format.js';
import {browserSummary, bytesOrDash, el, NO_VALUE, percentOrDash, plural, QuickActions, rowAction, rowName, sleepTab, StatusLine, str, updateKeyed, ValueCards} from './shared.js';

const status = new StatusLine();
const cards = new ValueCards(document.getElementById('values'), {page: true});
const actions = new QuickActions(document.getElementById('actions'));
let sortKey = 'memory';
let lastMetrics = null;
let updates = 0;

// The tables sort by memory, the default, CPU or network, highest first.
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
      drawTables(lastMetrics);
    }
  });
}
showSort();

function cells(item, count) {
  while (item.children.length < count) {
    item.append(el('td'));
  }
  return [...item.children];
}

// A tab: name, window, memory, CPU, network, state, and "Sleep" when it can.
function refreshTab(item, row) {
  const [name, window, memory, cpu, network, state, action] = cells(item, 7);
  name.textContent = row.title;
  window.textContent =
      row.window === undefined ? NO_VALUE : str('windowNumber', row.window);
  memory.textContent = bytesOrDash(row.memory);
  cpu.textContent = percentOrDash(row.cpuPercent);
  network.textContent = formatSpeed(row.network || 0);
  if (item.dataset.sleep !== row.sleep) {
    item.dataset.sleep = row.sleep;
    state.textContent = row.sleep === 'canSleep' ?
        str('active') :
        str(`sleepState_${row.sleep}`);
    action.replaceChildren(
        ...(row.sleep === 'canSleep' ? [rowAction(row, sleepTab)] : []));
  }
}

function refreshExtension(item, row) {
  const [name, memory, cpu, network, state] = cells(item, 5);
  name.textContent = row.title;
  memory.textContent = bytesOrDash(row.memory);
  cpu.textContent = percentOrDash(row.cpuPercent);
  network.textContent = formatSpeed(row.network || 0);
  state.textContent = str('extensionOn');
}

// Incognito tabs and other profiles, one row each, no title (design D12).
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
  const refresh = (item, group) => {
    const [name, , memory, cpu] = cells(item, 7);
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

// The browser's own processes, by kind.
async function drawParts(metrics) {
  const parts = metrics.parts || [];
  const counts =
      await Promise.all(parts.map(p => plural('processCount', p.processes)));
  const refresh = (item, part) => {
    const [name, processes, memory, cpu] = cells(item, 4);
    name.textContent = str(`part_${part.kind}`);
    processes.textContent = counts[parts.indexOf(part)];
    memory.textContent = bytesOrDash(part.memory);
    cpu.textContent = percentOrDash(part.cpuPercent);
  };
  updateKeyed(
      document.getElementById('parts'), parts, part => part.kind, part => {
        const item = el('tr');
        refresh(item, part);
        return item;
      }, refresh);
}

function rowMaker(refresh) {
  return row => {
    const item = el('tr');
    refresh(item, row);
    return item;
  };
}

function drawTables(metrics) {
  updateKeyed(
      document.getElementById('tabs'), sorted(metrics.tabs || []),
      row => `tab:${row.id}`, rowMaker(refreshTab), refreshTab);
  const extensions = metrics.extensions || [];
  updateKeyed(
      document.getElementById('extensions'), sorted(extensions),
      row => `extension:${row.id}`, rowMaker(refreshExtension),
      refreshExtension);
  // No extension: a sentence in place of an empty table.
  document.getElementById('extensions-table').hidden = extensions.length === 0;
  document.getElementById('no-extensions').hidden = extensions.length !== 0;
  drawGroups(metrics);
  drawParts(metrics);
}

function drawMetrics(metrics) {
  lastMetrics = metrics;
  ++updates;
  document.getElementById('summary').textContent = browserSummary(metrics);
  cards.update(metrics);
  drawTables(metrics);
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
