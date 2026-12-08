"""The chrome's web process runs in the WebKitGTK sandbox (feasibility finding S1).

Tauri (wry) creates the chrome's WebKitWebContext without the sandbox. The shell sets
WEBKIT_FORCE_SANDBOX=1 at start-up, after the environment scrub and before GTK, so every context of
the process, the chrome's included, gets a bubblewrap-sandboxed web process. Checked as in the
feasibility gate L5: each web process of the application against the UI process, from /proc.
"""
import json
import sys
import unittest

from harness import BIN_E2E, Session, is_sandboxed, require_binary, sandbox_report, wait_until


class ChromeSandbox(unittest.TestCase):
    def test_chrome_web_process_is_sandboxed_and_the_chrome_still_works(self):
        binary = require_binary(BIN_E2E, 'e2e build')
        with Session('chrome-sandbox') as s:
            # Hostile values: one that would disable the sandbox (removed by the scrub, also in
            # the e2e build) and one that asks WebKit not to force it (overwritten by the shell).
            app = s.launch(binary, env={'WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS': '1',
                                        'WEBKIT_FORCE_SANDBOX': '0'})
            window = app.state()['windows'][0]
            self.assertTrue(window['chrome']['sandbox_enabled'], window)

            def report():
                ui, web = sandbox_report(app.pid)
                return (ui, web) if web else None

            ui, web = wait_until(report, 20, what='a web process of the chrome')
            detail = {'ui_namespaces': ui['ns'], 'ui_seccomp': ui['seccomp'], 'web_processes': web}
            print(f'\nS1 evidence: {json.dumps(detail, sort_keys=True)}', file=sys.stderr)
            self.assertEqual(ui['seccomp'], '0', f'the UI process itself is not filtered: {detail}')
            for entry in web:
                self.assertTrue(is_sandboxed(entry), f'web process {entry["pid"]} not sandboxed: {detail}')
            ignored = s.security_events('environment_variable_ignored')
            self.assertTrue(any('WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS' in line for line in ignored), ignored)

            # The chrome still works inside the sandbox: commands and events through Tauri IPC...
            created = app.chrome_eval("""
                const r = await window.__TAURI_INTERNALS__.invoke('vb_dispatch', {envelope: {
                  v: 1, id: 'sb-1', type: 'tab.create', payload: {windowId: 1}}});
                return r;""")
            self.assertTrue(created['ok'], created)
            wait_until(lambda: app.chrome_eval("return document.querySelectorAll('[role=tab]').length;") == 2,
                       15, what='the new tab in the chrome (event delivered)')
            # ...and the internal scheme, in a sandboxed web process of the chrome context.
            probe = app.call('internal_probe', page='settings', timeout_ms=30000,
                             script='return document.documentElement.lang;')
            self.assertTrue(probe['load_finished'], probe)
            self.assertEqual(probe['script'], {'ok': True, 'value': 'en'}, probe)  # C.UTF-8: English
            _, web = sandbox_report(app.pid)
            self.assertTrue(web and all(is_sandboxed(e) for e in web), web)


if __name__ == '__main__':
    unittest.main()
