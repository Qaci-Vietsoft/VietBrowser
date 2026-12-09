"""The internal scheme `vietbrowser:` in the real application: registered on the chrome context
only, serving the bundled internal pages with their CSP and UI language; internal pages talk to
the shell over the per-view channel and cannot use the chrome's Tauri IPC.

The probe view is a temporary view of the chrome context made by the e2e channel (the engine
adapter, which creates the real internal-page views, is plugged in by task 5.7); the core has
never registered it, so the core must refuse its commands."""
import unittest

from harness import BIN_E2E, Session, require_binary

PROBE_SCRIPT = """
  const ipc = await fetch('ipc://localhost/vb_dispatch', {
      method: 'POST',
      headers: {'Content-Type': 'application/json', 'Tauri-Callback': '1', 'Tauri-Error': '2'},
      body: JSON.stringify({envelope: {v: 1, id: 'x-1', type: 'window.new', payload: {}}}),
    }).then((r) => ({status: r.status}), (e) => ({error: String(e)}));
  return {
    href: location.href,
    lang: document.documentElement.lang,
    csp: [...document.querySelectorAll('meta[http-equiv="Content-Security-Policy"]')].map((m) => m.content),
    scripts: [...document.scripts].map((s) => s.src),
    tauri: typeof window.__TAURI_INTERNALS__,
    ipc,
  };
"""


class InternalScheme(unittest.TestCase):
    def test_internal_page_loads_from_the_bundle_in_the_chrome_context(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        with Session('internal-scheme') as s:
            # First run with a Vietnamese system language: the UI language is Vietnamese.
            app = s.launch(binary, env={'LANGUAGE': 'vi', 'LANG': 'vi_VN.UTF-8'})
            window = app.state()['windows'][0]
            self.assertTrue(window['chrome']['internal_scheme'], window)
            probe = app.call('internal_probe', page='settings', settle_ms=2500, script=PROBE_SCRIPT,
                             timeout_ms=30000)
            self.assertTrue(probe['load_finished'], probe)
            self.assertIsNone(probe['load_failed'], probe)
            page = probe['script']['value']
            self.assertEqual(page['href'], 'vietbrowser://settings/')
            self.assertEqual(page['lang'], 'vi')
            self.assertTrue(any("script-src 'self'" in c for c in page['csp']), page)
            self.assertTrue(page['scripts'], page)
            for src in page['scripts']:
                self.assertTrue(src.startswith('vietbrowser://settings/assets/'), src)
            # The page's script ran and said hello on the per-view channel, then sent commands.
            self.assertEqual(probe['messages'][0], {'vbChannel': 'hello'}, probe)
            self.assertGreaterEqual(len(probe['messages']), 2, probe)
            # The core refuses a view it never registered, whatever the page sends.
            self.assertTrue(probe['responses'], probe)
            for r in probe['responses']:
                self.assertFalse(r['ok'], r)
                self.assertEqual(r['error']['code'], 'UNAUTHORIZED', r)
            # No Tauri in internal pages: no injected API, and the IPC endpoint refuses the view.
            self.assertEqual(page['tauri'], 'undefined', page)
            self.assertTrue('error' in page['ipc'] or page['ipc']['status'] >= 400, page['ipc'])
            self.assertEqual(app.state()['core_windows'], [1], 'no window opened through IPC')

    def test_internal_scheme_serves_nothing_outside_the_page_mapping(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        with Session('internal-scheme-map') as s:
            app = s.launch(binary)
            probe = app.call('internal_probe', page='settings', settle_ms=1500, timeout_ms=30000, script="""
                const status = (u) => fetch(u).then((r) => r.status, () => 'failed');
                return {
                  page: await status('vietbrowser://settings/'),
                  chromeDocument: await status('vietbrowser://settings/index.html'),
                  otherDocument: await status('vietbrowser://settings/history.html'),
                  unknownHost: await status('vietbrowser://unknown/'),
                  missingAsset: await status('vietbrowser://settings/assets/missing.js'),
                  parent: await status('vietbrowser://settings/assets/../../index.html'),
                };""")
            r = probe['script']['value']
            self.assertEqual(r.pop('page'), 200, probe)
            for name, outcome in r.items():
                self.assertEqual(outcome, 'failed', f'{name}: {r}')


if __name__ == '__main__':
    unittest.main()
