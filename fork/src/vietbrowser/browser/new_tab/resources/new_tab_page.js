// VietBrowser's new-tab page (change add-new-tab-page, design D2).
// Builds the app tiles from loadTimeData with DOM methods only (Trusted Types
// stay enforced), and sends the two actions to the browser: search and
// opening an incognito window.

import './strings.m.js';

import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

function appTile(app) {
  const tile = document.createElement(app.url ? 'a' : 'div');
  tile.className = 'tile';
  if (app.url) {
    tile.href = app.url;
  }
  const icon = document.createElement('span');
  icon.className = 'tile-icon';
  const logo = document.createElement('img');
  logo.src = `generated/logos/${app.logo}`;
  logo.alt = '';
  logo.width = 40;
  logo.height = 40;
  icon.append(logo);
  const name = document.createElement('span');
  name.className = 'tile-name';
  name.textContent = app.name;
  tile.append(icon, name);
  if (!app.url) {
    const soon = document.createElement('span');
    soon.className = 'tile-soon';
    soon.textContent = loadTimeData.getString('comingSoon');
    tile.append(soon);
  }
  const item = document.createElement('li');
  item.dataset.app = app.id;
  item.append(tile);
  return item;
}

function init() {
  const list = document.getElementById('apps');
  for (const app of loadTimeData.getValue('apps')) {
    list.append(appTile(app));
  }

  const form = document.getElementById('search');
  if (loadTimeData.getBoolean('searchEnabled')) {
    form.addEventListener('submit', (event) => {
      event.preventDefault();
      const text = document.getElementById('query').value.trim();
      if (text) {
        chrome.send('search', [text]);
      }
    });
  } else {
    form.hidden = true;
  }

  // The card states only what works: with incognito turned off by policy it
  // is not shown.
  const incognito = document.getElementById('incognito');
  if (loadTimeData.getBoolean('incognitoAvailable')) {
    incognito.addEventListener('click', () => {
      chrome.send('openIncognitoWindow');
    });
  } else {
    incognito.hidden = true;
  }

  document.documentElement.dataset.ready = 'true';
}

init();
