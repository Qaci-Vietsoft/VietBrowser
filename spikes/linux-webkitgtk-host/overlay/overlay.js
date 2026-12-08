// Overlay view (zone Z1, chrome context). Its only channel to the host is the
// `vbOverlay` script message handler, registered on this view's user content manager only.
'use strict';
(function () {
  const list = document.getElementById('list');
  let items = [];
  let selected = -1;
  function post(msg) {
    window.webkit.messageHandlers.vbOverlay.postMessage(JSON.stringify(msg));
  }
  function paint() {
    Array.from(list.children).forEach((li, i) => li.setAttribute('aria-selected', String(i === selected)));
  }
  window.vbOverlay = {
    render(newItems) {
      items = newItems;
      selected = -1;
      list.replaceChildren();
      items.forEach((it, i) => {
        const li = document.createElement('li');
        li.setAttribute('role', 'option');
        li.setAttribute('aria-selected', 'false');
        li.textContent = it.label;
        li.addEventListener('mouseenter', () => { selected = i; paint(); });
        li.addEventListener('click', () => post({ type: 'activate', index: i, url: it.url }));
        list.appendChild(li);
      });
      return items.length;
    },
    select(i) { selected = i; paint(); return selected; },
    state() { return { items: items.map((x) => x.label), selected, href: location.href, hasFocus: document.hasFocus() }; },
  };
  post({ type: 'ready' });
})();
