// The page summary panel (change add-ai-page-summary, design D9).
//
// Shows the state the browser sends ("state-changed") and sends back the
// user's choices. Every text is set with textContent and every element is
// made with DOM methods, so model text stays text: nothing in it can add
// markup, script or a link (Trusted Types stay enforced). The page has no
// links: a source is a button, and the browser builds the address it opens
// (design D7).

import './strings.m.js';

import {addWebUiListener} from 'chrome://resources/js/cr.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

const content = document.getElementById('content');

function element(tag, className, text) {
  const node = document.createElement(tag);
  if (className) {
    node.className = className;
  }
  if (text !== undefined) {
    node.textContent = text;
  }
  return node;
}

function button(text, onClick, primary) {
  const node = element('button', primary ? 'primary' : 'secondary', text);
  node.type = 'button';
  node.addEventListener('click', onClick);
  return node;
}

function summarizeButton(textKey) {
  return button(
      loadTimeData.getString(textKey), () => chrome.send('summarize'), true);
}

// A notice in the style of the pack's Message: `kind` is '' (plain),
// 'info' or 'error'.
function message(kind, title, text) {
  const box = element('section', kind ? `msg ${kind}` : 'msg');
  if (title) {
    box.append(element('h2', '', title));
  }
  box.append(element('p', '', text));
  return box;
}

function working() {
  const card = element('section', 'card working');
  card.setAttribute('role', 'status');
  const spinner = element('span', 'spinner');
  spinner.setAttribute('aria-hidden', 'true');
  card.append(spinner, element('p', '', loadTimeData.getString('working')));
  return card;
}

function consent(state) {
  const card = element('section', 'card');
  const remember = element('input');
  remember.type = 'checkbox';
  remember.id = 'remember';
  const label = element('label', 'remember', state.remember);
  label.htmlFor = 'remember';
  const choice = element('div', 'choice');
  choice.append(remember, label);
  const actions = element('div', 'actions');
  actions.append(
      button(
          loadTimeData.getString('send'),
          () => chrome.send('agree', [remember.checked]), true),
      button(
          loadTimeData.getString('decline'), () => chrome.send('decline'),
          false));
  card.append(
      element('h2', '', state.title), element('p', '', state.text), choice,
      actions);
  return card;
}

function summary(state) {
  const nodes = [];
  if (state.truncated) {
    nodes.push(element('p', 'note', loadTimeData.getString('truncated')));
  }
  const list = element('ol', 'points');
  state.points.forEach((point, pointIndex) => {
    const item = element('li', 'point');
    item.append(element('p', 'point-text', point.text));
    const sources = element('div', 'sources');
    sources.append(element('p', 'sources-label',
                           loadTimeData.getString('sources')));
    point.sources.forEach((source, sourceIndex) => {
      const quote = button(
          `“${source.text}”`,
          () => chrome.send('openSource', [pointIndex, sourceIndex]), false);
      quote.className = 'source';
      quote.setAttribute('aria-label', source.label);
      sources.append(quote);
    });
    item.append(sources);
    list.append(item);
  });
  nodes.push(list, element('p', 'made-by', state.madeBy));
  return nodes;
}

function render(state) {
  const nodes = [];
  switch (state.step) {
    case 'idle':
      nodes.push(summarizeButton('summarize'));
      break;
    case 'working':
      nodes.push(working());
      break;
    case 'unavailable':
      nodes.push(
          message('info', loadTimeData.getString('unavailableTitle'),
                  state.message));
      break;
    case 'consent':
      nodes.push(consent(state));
      break;
    case 'declined':
      nodes.push(
          message('', '', loadTimeData.getString('declined')),
          summarizeButton('tryAgain'));
      break;
    case 'done':
      nodes.push(...summary(state));
      break;
    case 'failed':
      nodes.push(
          message('error', loadTimeData.getString('failedTitle'),
                  state.message),
          summarizeButton('tryAgain'));
      break;
  }
  content.replaceChildren(...nodes);
  content.dataset.step = state.step;
}

addWebUiListener('state-changed', render);
chrome.send('ready');
