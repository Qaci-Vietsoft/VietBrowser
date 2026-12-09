// Spike chrome page (zone Z1). Talks to the host only through Tauri IPC.
'use strict';
(function () {
  const T = window.__TAURI__;
  const invoke = T.core.invoke;
  const listen = T.event.listen;
  const $ = (id) => document.getElementById(id);
  const omnibox = $('omnibox');
  const toolbar = $('toolbar');
  const state = {
    config: null,
    tabs: [],
    active: null,
    imeLog: [],
    keyLog: [],
    cspViolations: [],
    cspResults: null,
    events: [],
    overlayOpen: false,
    selected: -1,
    items: [],
    submitted: [],
  };
  window.vbChrome = state;

  document.addEventListener('securitypolicyviolation', (e) => {
    state.cspViolations.push({
      directive: e.violatedDirective,
      blocked: e.blockedURI,
      policy: e.originalPolicy,
      disposition: e.disposition,
    });
  });

  function reportInsets() {
    const r = toolbar.getBoundingClientRect();
    invoke('set_content_insets', { insets: { top: r.bottom, left: 0, right: 0, bottom: 0 } })
      .catch((e) => state.events.push({ insetsError: String(e) }));
  }

  function renderTabs() {
    const strip = $('tabstrip');
    strip.replaceChildren();
    for (const t of state.tabs) {
      const b = document.createElement('button');
      b.type = 'button';
      b.setAttribute('role', 'tab');
      b.setAttribute('aria-selected', String(t.id === state.active));
      b.textContent = t.title || t.uri || 'Thẻ mới';
      b.addEventListener('click', () => invoke('activate_tab', { id: t.id }));
      strip.appendChild(b);
    }
  }

  function suggestionsFor(text) {
    const o = (state.config && state.config.test_origin) || 'http://127.0.0.1';
    return [
      { label: 'Tìm kiếm: ' + text, url: o + '/probes/basic.html?q=' + encodeURIComponent(text) },
      { label: 'Gợi ý thời tiết Hà Nội', url: o + '/probes/basic.html?s=weather' },
      { label: 'Trang thử nghiệm phím', url: o + '/probes/keys.html' },
      { label: 'Tin tức Việt Nam', url: o + '/probes/basic.html?s=news' },
    ];
  }

  function overlayRect() {
    const r = omnibox.getBoundingClientRect();
    return { x: Math.round(r.left), y: Math.round(r.bottom + 2), width: Math.round(r.width), height: 4 * 34 + 8 };
  }

  function showOverlay() {
    state.items = suggestionsFor(omnibox.value);
    state.selected = -1;
    state.overlayOpen = true;
    invoke('overlay_show', { rect: overlayRect(), items: state.items });
  }

  function hideOverlay(reason) {
    if (!state.overlayOpen) return;
    state.overlayOpen = false;
    invoke('overlay_hide', { reason });
  }

  omnibox.addEventListener('compositionstart', (e) => state.imeLog.push({ t: 'compositionstart', data: e.data, value: omnibox.value }));
  omnibox.addEventListener('compositionupdate', (e) => state.imeLog.push({ t: 'compositionupdate', data: e.data, value: omnibox.value }));
  omnibox.addEventListener('compositionend', (e) => state.imeLog.push({ t: 'compositionend', data: e.data, value: omnibox.value }));
  omnibox.addEventListener('input', (e) => {
    state.imeLog.push({ t: 'input', inputType: e.inputType, isComposing: e.isComposing, data: e.data, value: omnibox.value });
    if (omnibox.value.length > 0) showOverlay(); else hideOverlay('empty');
  });
  omnibox.addEventListener('keydown', (e) => {
    state.keyLog.push({ key: e.key, code: e.code, isComposing: e.isComposing, keyCode: e.keyCode });
    if (e.key === 'Escape') { hideOverlay('escape'); return; }
    if (e.key === 'ArrowDown' && state.overlayOpen) {
      e.preventDefault();
      state.selected = Math.min(state.items.length - 1, state.selected + 1);
      invoke('overlay_select', { index: state.selected });
      return;
    }
    if (e.key === 'ArrowUp' && state.overlayOpen) {
      e.preventDefault();
      state.selected = Math.max(0, state.selected - 1);
      invoke('overlay_select', { index: state.selected });
      return;
    }
    if (e.key === 'Enter') {
      // Never submit while an input method composition is in progress.
      if (e.isComposing || e.keyCode === 229) { state.submitted.push({ suppressed: true, value: omnibox.value }); return; }
      const sel = state.overlayOpen && state.selected >= 0 ? state.items[state.selected] : null;
      const url = sel ? sel.url : omnibox.value;
      state.submitted.push({ value: omnibox.value, url });
      hideOverlay('submit');
      invoke('navigate', { url });
    }
  });
  omnibox.addEventListener('blur', () => hideOverlay('omnibox-blur'));
  window.addEventListener('blur', () => hideOverlay('window-blur'));

  $('newtab').addEventListener('click', () => invoke('new_tab', { url: null }));
  $('back').addEventListener('click', () => invoke('go_back', {}));
  $('reload').addEventListener('click', () => invoke('reload', {}));

  listen('vb://event', (ev) => {
    const p = ev.payload || {};
    state.events.push(p.kind);
    if (p.kind === 'tabs') {
      state.tabs = p.tabs;
      state.active = p.active;
      renderTabs();
      const a = state.tabs.find((t) => t.id === state.active);
      if (a && document.activeElement !== omnibox) omnibox.value = a.uri || '';
    } else if (p.kind === 'focus-omnibox') {
      omnibox.focus();
      omnibox.select();
    } else if (p.kind === 'overlay-activated') {
      omnibox.value = p.url;
      state.overlayOpen = false;
    } else if (p.kind === 'overlay-hidden') {
      state.overlayOpen = false;
    } else if (p.kind === 'ping') {
      invoke('ack', { seq: p.seq });
    }
  });

  // IPC round trip: chrome -> core -> chrome, timed.
  state.pingTest = async function (n) {
    const out = [];
    for (let i = 0; i < n; i++) {
      const t0 = performance.now();
      const r = await invoke('ping', { seq: i, payload: 'xin chào ' + i });
      out.push({ seq: i, ok: r.seq === i && r.echo === 'xin chào ' + i, rtt_ms: performance.now() - t0 });
    }
    return out;
  };

  // CSP probe: every attempt below must be blocked by the chrome CSP.
  async function cspProbe(origin) {
    const res = {};
    try { res.eval = { blocked: false, value: eval('1+1') }; } catch (e) { res.eval = { blocked: true, error: e.name }; }
    try { res.newFunction = { blocked: false, value: new Function('return 2')() }; } catch (e) { res.newFunction = { blocked: true, error: e.name }; }
    window.__inlineRan = false;
    const s = document.createElement('script');
    s.textContent = 'window.__inlineRan = true;';
    document.head.appendChild(s);
    res.dynamicInlineScript = { blocked: !window.__inlineRan };
    res.remoteScript = await new Promise((resolve) => {
      const r = document.createElement('script');
      r.src = origin + '/csp/remote.js';
      r.onload = () => resolve({ blocked: false });
      r.onerror = () => resolve({ blocked: true });
      document.head.appendChild(r);
      setTimeout(() => resolve({ blocked: true, timeout: true }), 3000);
    });
    try { await fetch(origin + '/csp/fetch'); res.fetch = { blocked: false }; } catch (e) { res.fetch = { blocked: true, error: e.name }; }
    res.image = await new Promise((resolve) => {
      const i = new Image();
      i.onload = () => resolve({ blocked: false });
      i.onerror = () => resolve({ blocked: true });
      i.src = origin + '/csp/img.png';
      setTimeout(() => resolve({ blocked: true, timeout: true }), 3000);
    });
    res.iframe = await new Promise((resolve) => {
      const f = document.createElement('iframe');
      f.style.display = 'none';
      f.src = origin + '/csp/frame.html';
      document.body.appendChild(f);
      setTimeout(() => {
        let href = null;
        try { href = f.contentWindow.location.href; } catch (e) { href = 'cross-origin'; }
        f.remove();
        resolve({ blocked: href !== origin + '/csp/frame.html', href });
      }, 1500);
    });
    await new Promise((r) => setTimeout(r, 300));
    res.violations = state.cspViolations.slice();
    return res;
  }

  async function init() {
    state.config = await invoke('get_config', {});
    reportInsets();
    new ResizeObserver(reportInsets).observe(toolbar);
    window.addEventListener('resize', reportInsets);
    // Storage written by the chrome context; content must never observe it (L4).
    try { localStorage.setItem('vb-chrome-secret', 'chrome-only-value'); } catch (e) { /* recorded below */ }
    document.cookie = 'vbchrome=chrome-cookie-value; path=/';
    await invoke('report', {
      kind: 'chrome-loaded',
      data: {
        href: location.href,
        origin: location.origin,
        dpr: window.devicePixelRatio,
        inner: [window.innerWidth, window.innerHeight],
        ua: navigator.userAgent,
        localStorage: localStorage.getItem('vb-chrome-secret'),
        cookie: document.cookie,
      },
    });
    if (state.config.test_origin) {
      state.cspResults = await cspProbe(state.config.test_origin);
      await invoke('report', { kind: 'csp', data: state.cspResults });
    }
  }
  init().catch((e) => invoke('report', { kind: 'chrome-init-error', data: String(e) }));
})();
