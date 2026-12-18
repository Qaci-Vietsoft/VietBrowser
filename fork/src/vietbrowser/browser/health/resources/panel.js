// The Health panel (change add-health-center, design D2, D5).
//
// Sends the user's choices to the browser with chrome.send; the browser
// holds every address the panel opens (design D12). The bubble stays hidden
// until the panel asks to be shown, once it has drawn its status line.

import './strings.m.js';

import {addWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';

import {formatBytes} from './format.js';
import {browserSummary, bytesOrDash, el, percentOrDash, plural, QuickActions, rowAction, rowName, sleepTab, StatusLine, str, updateKeyed, ValueCards} from './shared.js';

const status = new StatusLine();
const cards =
    new ValueCards(document.getElementById('values'), {page: false});
const actions = new QuickActions(document.getElementById('actions'));
let order = 'memory';
let lastMetrics = null;

document.getElementById('close').addEventListener(
    'click', () => chrome.send('close'));
document.getElementById('details').addEventListener(
    'click', () => chrome.send('openDetails'));

// The heaviest list's order: memory, the default, or CPU.
for (const button of document.querySelectorAll('.segmented button')) {
  button.addEventListener('click', () => {
    order = button.dataset.order;
    for (const other of document.querySelectorAll('.segmented button')) {
      other.setAttribute('aria-pressed', String(other === button));
    }
    if (lastMetrics) {
      drawRows(lastMetrics);
    }
  });
}

// A row: its name, memory and CPU, and its action or the reason it has none.
function makeRow(row) {
  const name = el('span', {cls: 'row-name'});
  const memory = el('span', {cls: 'row-value'});
  const cpu = el('span', {cls: 'row-value'});
  const action = el('span', {cls: 'row-action'});
  const item = el('li', {cls: 'row'}, name, memory, cpu, action);
  refreshRow(item, row);
  return item;
}

function refreshRow(item, row) {
  const [name, memory, cpu, action] = item.children;
  name.textContent = rowName(row);
  name.title = rowName(row);
  // The values carry their labels for screen readers (design D5).
  memory.replaceChildren(
      el('span', {cls: 'visually-hidden', text: `${str('memory')} `}),
      bytesOrDash(row.memory));
  cpu.replaceChildren(
      el('span', {cls: 'visually-hidden', text: `${str('cpu')} `}),
      percentOrDash(row.cpuPercent));
  // The action changes only with the tab's state.
  if (item.dataset.sleep !== row.sleep) {
    item.dataset.sleep = row.sleep || '';
    const next = rowAction(row, sleepTab);
    action.replaceChildren(...(next ? [next] : []));
  }
}

// Incognito tabs and other profiles: one row each, no title (design D12).
async function drawGroups(metrics) {
  const groups = [];
  if (metrics.incognito) {
    groups.push({
      key: 'incognito',
      name: await plural('incognitoTabs', metrics.incognito.tabs),
      ...metrics.incognito,
    });
  }
  for (const [index, profile] of (metrics.otherProfiles || []).entries()) {
    groups.push(
        {key: `profile-${index}`, ...profile,
         name: str('otherProfile', profile.name)});
  }
  // No empty list for a screen reader to announce.
  document.getElementById('groups').hidden = groups.length === 0;
  updateKeyed(
      document.getElementById('groups'), groups, group => group.key,
      group => makeRow({kind: 'group', title: group.name, ...group}),
      (item, group) =>
          refreshRow(item, {kind: 'group', ...group, title: group.name}));
}

function drawRows(metrics) {
  const rows = (metrics.heaviest && metrics.heaviest[order]) || [];
  updateKeyed(
      document.getElementById('heaviest'), rows,
      row => `${row.kind}:${row.id}`, makeRow, refreshRow);
  drawGroups(metrics);
}

function drawMetrics(metrics) {
  lastMetrics = metrics;
  document.getElementById('summary').textContent = browserSummary(metrics);
  cards.update(metrics);
  drawRows(metrics);
  actions.update(metrics);
}

// Draws the status line, then asks to be shown. A panel taller than the
// room under the button on the screen scrolls between its header and its
// footer, which stay in view.
function drawAndShow() {
  actions.refresh();
  Promise.all([
    sendWithPromise('getStatus'),
    sendWithPromise('getMaxHeight'),
  ]).then(([value, maxHeight]) => {
    document.body.style.maxHeight = maxHeight ? `${maxHeight}px` : '';
    status.show(value);
    chrome.send('showUI');
  });
}

addWebUiListener('status-changed', value => status.show(value));
addWebUiListener('metrics-changed', drawMetrics);
drawAndShow();

// The browser keeps a closed panel's page for a short while and reuses it
// when the panel opens again; the page then becomes visible but has to ask
// to be shown again, as Chromium's Tab Search does.
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible') {
    drawAndShow();
  }
});

// The measured values come as "metrics-changed" every 2 seconds while the
// panel is visible (design D4).
chrome.send('observeMetrics');

// For the tests: the formatter the panel uses.
export {formatBytes};
