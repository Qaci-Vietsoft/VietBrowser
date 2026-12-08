"""The release build (no `e2e` feature): no test channel, no WebDriver automation, no inspector,
whatever the environment asks (feasibility finding S5; design D5). The checks are also the
building blocks of release verification on Linux (task 5.29), which adds open tabs."""
import os
import time
import unittest

from harness import (BIN_RELEASE, Session, WebDriverError, e2e_markers_in, environ_names, free_port, is_sandboxed,
                     kill_group, listeners_of, require_binary, require_webdriver, sandbox_report, tree, wait_until)

HOSTILE = ('WEBKIT_INSPECTOR_SERVER', 'WEBKIT_INSPECTOR_HTTP_SERVER', 'TAURI_WEBVIEW_AUTOMATION',
           'WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS', 'JSC_useJIT')


def started(session):
    return [line for line in session.log_lines() if ' shell event=started ' in f'{line} ']


class ReleaseBuild(unittest.TestCase):
    # covers: trust-boundaries/forbidden-engine-configuration#engine-debugging-enabled-through-the-environment
    def test_release_build_ignores_engine_debugging_environment(self):
        binary = require_binary(BIN_RELEASE, 'release build')
        with Session('release-env') as s:
            inspector, inspector_http = free_port(), free_port()
            control = os.path.join(s.runtime, 'release.sock')
            env = {
                'WEBKIT_INSPECTOR_SERVER': f'127.0.0.1:{inspector}',
                'WEBKIT_INSPECTOR_HTTP_SERVER': f'127.0.0.1:{inspector_http}',
                'TAURI_WEBVIEW_AUTOMATION': 'true',
                'WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS': '1',
                'JSC_useJIT': 'false',
                'VB_E2E_CONTROL': control,
            }
            app = s.launch(binary, env=env, control=False)
            wait_until(lambda: started(s), 30, what='the shell started')
            ui, web = wait_until(lambda: (lambda r: r if r[1] else None)(sandbox_report(app.pid)), 30,
                                 what='the chrome web process')
            time.sleep(1.0)
            # No effect on the engine: no inspector endpoint, the sandbox stays on, and none of the
            # variables reaches an engine process.
            pids = [app.pid] + [p['pid'] for p in tree(app.pid)]
            self.assertEqual(listeners_of(pids, ports=(inspector, inspector_http)), [])
            for entry in web:
                self.assertTrue(is_sandboxed(entry), entry)
            for p in tree(app.pid):
                names = environ_names(p['pid'])
                if names is not None:
                    self.assertFalse(set(names) & set(HOSTILE), f'{p["comm"]} inherited {set(names) & set(HOSTILE)}')
            # A security event names each ignored variable, without its value.
            ignored = s.security_events('environment_variable_ignored')
            for name in HOSTILE:
                self.assertTrue(any(f'name="{name}"' in line for line in ignored), f'{name}: {ignored}')
            for line in ignored:
                self.assertNotIn('127.0.0.1', line)
            # No test channel in this build.
            self.assertFalse(os.path.exists(control), 'the release build opened a test channel')
            self.assertTrue(app.alive())

    def test_release_build_has_no_test_channel_and_refuses_webdriver(self):
        binary = require_binary(BIN_RELEASE, 'release build')
        self.assertEqual(e2e_markers_in(binary), [], 'e2e-only code in the release binary')
        require_webdriver()
        with Session('release-webdriver') as s:
            wd = s.webdriver()
            refused = None
            try:
                wd.start(binary, timeout=40)
                refused = False
            except (WebDriverError, OSError) as e:
                refused = str(e)
            finally:
                if wd.sid:
                    wd.stop()
                # Whatever WebKitWebDriver started goes away with the driver's process group.
                for p in tree(wd.process.pid):
                    try:
                        os.kill(p['pid'], 9)
                    except OSError:
                        pass
                kill_group(wd.process)
            self.assertTrue(refused, 'a WebDriver session attached to the release build')
            # The application did start (the refusal is not a start failure).
            self.assertTrue(started(s), s.log_lines())


if __name__ == '__main__':
    unittest.main()
