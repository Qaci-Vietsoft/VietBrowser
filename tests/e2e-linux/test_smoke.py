"""Smoke: the application starts, the chrome renders from the bundle, a command round-trips
through the core, and its events come back to the chrome."""
import unittest

from harness import BIN_E2E, Control, Session, require_binary, require_webdriver, wait_until

TABS = "return document.querySelectorAll('[role=tab]').length;"


class Smoke(unittest.TestCase):
    def test_app_starts_and_chrome_renders_the_bundled_ui(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        with Session('smoke-start') as s:
            app = s.launch(binary)
            window = app.state()['windows'][0]
            self.assertEqual(window['label'], 'chrome-1')
            self.assertIn(window['chrome']['uri'], ('tauri://localhost/index.html', 'tauri://localhost/'))
            page = app.chrome_eval("""
                return {
                  origin: location.origin,
                  tabs: document.querySelectorAll('[role=tab]').length,
                  scripts: [...document.scripts].map((s) => s.src),
                  styles: [...document.querySelectorAll('link[rel=stylesheet]')].map((l) => l.href),
                  csp: [...document.querySelectorAll('meta[http-equiv="Content-Security-Policy"]')].map((m) => m.content),
                  lang: document.documentElement.lang,
                };""")
            self.assertEqual(page['origin'], 'tauri://localhost')
            self.assertEqual(page['tabs'], 1)
            self.assertTrue(page['scripts'], page)
            for src in page['scripts'] + page['styles']:
                self.assertTrue(src.startswith('tauri://localhost/assets/'), src)
            self.assertTrue(any("script-src 'self'" in c for c in page['csp']), page['csp'])
            started = [line for line in s.log_lines() if ' shell event=started ' in f'{line} ']
            self.assertEqual(len(started), 1, s.log_lines())
            # The chrome's website data is in Shell/ (design D8), apart from the content profile.
            st = app.state()
            self.assertEqual(window['chrome']['data_directory'], st['dirs']['shell'])
            self.assertTrue(window['chrome']['sandbox_enabled'])
            self.assertFalse(window['chrome']['automation_allowed'], 'automation without WebDriver')

    def test_closing_the_last_window_ends_the_application(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        with Session('smoke-close') as s:
            app = s.launch(binary)
            app.call('native_close', window=1)
            self.assertEqual(app.proc.wait(30), 0)
            # Through the core (window.close), then a clean shutdown of storage.
            shutdown = [line for line in s.log_lines() if ' shell event=shutdown ' in f'{line} ']
            self.assertEqual(len(shutdown), 1, s.log_lines())
            self.assertIn('visits_flushed=1', shutdown[0])
            self.assertIn('storage_closed=1', shutdown[0])

    def test_command_round_trips_through_the_core(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        require_webdriver()
        with Session('smoke-roundtrip') as s:
            ctl_path = f'{s.runtime}/wd.sock'
            wd = s.webdriver({'VB_E2E_CONTROL': ctl_path})
            wd.start(binary)
            control = Control(ctl_path)
            try:
                wait_until(lambda: wd.execute('return document.documentElement.dataset.vbReady || null;') == 'true',
                           45, interval=0.2, what='chrome UI ready')
                self.assertEqual(wd.title(), 'VietBrowser')
                self.assertEqual(wd.execute(TABS), 1)
                # A click in the chrome: tab.create goes to the core through vb_dispatch, and the
                # tab appears only through the core's tab.created event (vb://event).
                wd.click(wd.find('button.new-tab'))
                wait_until(lambda: wd.execute(TABS) == 2, 15, what='second tab in the tab strip')
                control.connect(20)
                snapshot = control.call('dispatch', window=1, envelope={
                    'v': 1, 'id': 's-1', 'type': 'window.snapshot', 'payload': {'windowId': 1}})
                self.assertTrue(snapshot['ok'], snapshot)
                self.assertEqual(len(snapshot['result']['tabs']), 2)
                # The chrome page's own command: the response comes back to the page.
                from_page = wd.req('POST', f'/session/{wd.sid}/execute/async', {'script': """
                    const done = arguments[arguments.length - 1];
                    window.__TAURI_INTERNALS__.invoke('vb_dispatch', {envelope: {
                      v: 1, id: 'p-1', type: 'window.snapshot', payload: {windowId: 1}}})
                      .then(done, (e) => done({error: String(e)}));""", 'args': []})
                self.assertTrue(from_page.get('ok'), from_page)
                self.assertEqual(from_page['id'], 'p-1')
                self.assertEqual(len(from_page['result']['tabs']), 2)
            finally:
                control.close()
                wd.stop()


if __name__ == '__main__':
    unittest.main()
