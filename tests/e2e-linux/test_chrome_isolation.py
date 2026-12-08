"""Browser chrome isolation (trust-boundaries/browser-chrome-isolation) in the real application:
the chrome webview shows only the bundled UI, never navigates elsewhere, runs no inline or remote
script, and reaches the core through its one command only."""
import time
import unittest

from harness import BIN_E2E, RecordingServer, Session, free_port, require_binary, wait_until

MARK = 'window.__vbIsolationMark'


class ChromeIsolation(unittest.TestCase):
    # covers: trust-boundaries/browser-chrome-isolation#chrome-navigation-to-remote-url-is-blocked
    def test_chrome_navigation_to_remote_url_is_blocked(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        server = RecordingServer()
        try:
            with Session('chrome-nav') as s:
                app = s.launch(binary)
                app.chrome_eval(f'{MARK} = 42; return null;')
                # An https URL on a port where nothing listens (WebKit refuses some well-known
                # ports before asking the application, so a free one is used).
                https = f'https://127.0.0.1:{free_port()}/https-target'
                attempts = [
                    # Navigations the chrome page could start itself.
                    lambda: app.chrome_eval(f"location.href = '{server.origin}/by-location'; return null;"),
                    lambda: app.chrome_eval(f"""
                        const a = document.createElement('a');
                        a.href = '{https}';
                        document.body.appendChild(a);
                        a.click();
                        a.remove();
                        return null;"""),
                    lambda: app.chrome_eval(f"return window.open('{server.origin}/by-window-open') === null;"),
                    # Navigations started on the native side (Tauri's navigate on the chrome webview).
                    lambda: app.call('chrome_navigate', window=1, url=f'{server.origin}/by-shell'),
                    lambda: app.call('chrome_navigate', window=1, url='https://example.com/by-shell'),
                ]
                results = []
                for n, attempt in enumerate(attempts, start=1):
                    results.append(attempt())
                    # One at a time, so that no attempt supersedes a pending one.
                    try:
                        wait_until(lambda: len(s.security_events('navigation_blocked')) >= n, 5)
                    except AssertionError:
                        pass
                opened = results[2]
                time.sleep(1.0)
                lines = s.security_events('navigation_blocked')
                # The chrome is still the same bundled document: never left, never reloaded.
                self.assertEqual(app.chrome_eval(f'return {MARK} ?? null;'), 42)
                bundled = ('tauri://localhost/', 'tauri://localhost/index.html')
                self.assertIn(app.chrome_eval('return location.href;'), bundled)
                self.assertIn(app.state()['windows'][0]['chrome']['uri'], bundled)
                self.assertEqual(app.state()['core_windows'], [1], 'window.open created no window')
                self.assertTrue(opened, 'window.open returned a window')
                # Nothing reached the remote server.
                self.assertEqual(server.requests, [])
                # One security event per attempt, with the zone, a fixed reason and the redacted
                # target (scheme and host only, never the path).
                lock = [line for line in lines if 'zone=chrome' in line and 'reason=chrome-navigation-lock' in line]
                new_window = [line for line in lines if 'zone=chrome' in line and 'reason=chrome-new-window' in line]
                self.assertEqual(len(lock), 4, lines)
                self.assertEqual(len(new_window), 1, lines)
                targets = sorted(line.split('target=', 1)[1].split(' ', 1)[0] for line in lock)
                self.assertEqual(targets, sorted(['"http://127.0.0.1"', '"https://127.0.0.1"',
                                                  '"http://127.0.0.1"', '"https://example.com"']))
                for line in lines:
                    self.assertNotIn('by-', line, 'URL path in the log')
        finally:
            server.close()

    def test_chrome_runs_no_inline_eval_or_remote_script(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        server = RecordingServer()
        try:
            with Session('chrome-csp') as s:
                app = s.launch(binary)
                result = app.chrome_eval(f"""
                    const violations = [];
                    document.addEventListener('securitypolicyviolation', (e) => violations.push(e.violatedDirective));
                    let evalRan = false;
                    try {{ evalRan = eval('true'); }} catch (e) {{ evalRan = false; }}
                    let functionRan = false;
                    try {{ functionRan = new Function('return true')(); }} catch (e) {{ functionRan = false; }}
                    window.__inlineRan = false;
                    const inline = document.createElement('script');
                    inline.textContent = 'window.__inlineRan = true;';
                    document.head.appendChild(inline);
                    const remote = await new Promise((resolve) => {{
                      const s = document.createElement('script');
                      s.src = '{server.origin}/remote.js';
                      s.onload = () => resolve('loaded');
                      s.onerror = () => resolve('blocked');
                      document.head.appendChild(s);
                    }});
                    await new Promise((r) => setTimeout(r, 300));
                    return {{evalRan, functionRan, inlineRan: window.__inlineRan, remote, violations}};""")
                self.assertFalse(result['evalRan'], result)
                self.assertFalse(result['functionRan'], result)
                self.assertFalse(result['inlineRan'], result)
                self.assertEqual(result['remote'], 'blocked', result)
                self.assertTrue(any(v.startswith('script-src') for v in result['violations']), result)
                self.assertEqual(server.requests, [])
        finally:
            server.close()

    def test_chrome_reaches_only_its_command_entry(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        with Session('chrome-acl') as s:
            app = s.launch(binary)
            result = app.chrome_eval("""
                const T = window.__TAURI_INTERNALS__;
                const attempt = (cmd, args) => T.invoke(cmd, args).then(() => 'allowed', (e) => 'refused');
                return {
                  dispatch: await T.invoke('vb_dispatch', {envelope: {v: 1, id: 'a-1', type: 'window.snapshot',
                                                                      payload: {windowId: 1}}}).then((r) => r.ok),
                  emit: await attempt('plugin:event|emit', {event: 'vb://event', payload: {}}),
                  emitTo: await attempt('plugin:event|emit_to', {target: {kind: 'Any'}, event: 'x', payload: {}}),
                  close: await attempt('plugin:window|close', {label: 'chrome-1'}),
                  title: await attempt('plugin:window|set_title', {label: 'chrome-1', value: 'x'}),
                  webviews: await attempt('plugin:webview|get_all_webviews', {}),
                  appVersion: await attempt('plugin:app|version', {}),
                  path: await attempt('plugin:path|resolve_directory', {directory: 11}),
                  unknown: await attempt('vb_unknown', {}),
                };""")
            self.assertTrue(result.pop('dispatch'), 'vb_dispatch must work')
            for name, outcome in result.items():
                self.assertEqual(outcome, 'refused', f'{name}: {result}')
            self.assertEqual(app.state()['core_windows'], [1])


if __name__ == '__main__':
    unittest.main()
