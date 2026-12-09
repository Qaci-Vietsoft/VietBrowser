"""L11: headless automation (design D15, architecture-critical at test level).

Pass criterion: tauri-driver + WebKitWebDriver drive the chrome UI under Xvfb; the e2e harness drives
content views; a smoke suite passes 20 consecutive runs.

Each run is a fresh W3C WebDriver session (tauri-driver -> WebKitWebDriver -> the `e2e` build of the
spike). The chrome UI is driven through WebDriver (the Tauri chrome context is the only context with
automation allowed); content views are driven through the spike's test command channel. Every run is
recorded; failures are kept, not retried.
"""
import json
import os
import socket
import statistics
import subprocess
import sys
import time
import urllib.error
import urllib.request

import spikelib as S

RUNS = int(os.environ.get('L11_RUNS', '20'))
# Series 1 counted tabs with Find Elements and recorded 18/20 (two "stale element reference" errors while
# the chrome rebuilt the tab strip): docs/architecture/feasibility/L11/result-series1.json.
# Series 2 (default) counts them inside one script evaluation. Both series are reported.
SERIES = int(os.environ.get('L11_SERIES', '2'))
ELEM = 'element-6066-11e4-a52e-4f735466cecf'
g = S.Gate('L11')


class WD:
    def __init__(self, port):
        self.base = f'http://127.0.0.1:{port}'

    def req(self, method, path, body=None, timeout=90):
        data = json.dumps(body).encode() if body is not None else None
        r = urllib.request.Request(self.base + path, data=data, method=method, headers={'Content-Type': 'application/json'})
        try:
            with urllib.request.urlopen(r, timeout=timeout) as resp:
                raw = resp.read()
                return json.loads(raw).get('value') if raw else None
        except urllib.error.HTTPError as e:
            raise RuntimeError(f'{method} {path}: HTTP {e.code} {e.read()[:400]!r}') from None


class Proc:
    def __init__(self, pid):
        self.pid = pid

    def poll(self):
        try:
            with open(f'/proc/{self.pid}/stat') as f:
                st = f.read()
            return 0 if st[st.rindex(')') + 2] == 'Z' else None
        except OSError:
            return 0


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


def ms(t0):
    return round((time.time() - t0) * 1000, 1)


with S.Session('l11') as s:
    binp = S.binary(e2e=True)
    ctl_path = os.path.join(s.dir, 'e2e.sock')
    log_path = os.path.join(s.dir, 'e2e.log.jsonl')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('WEBKIT_', 'JSC_', 'SPIKE_'))}
    env.update(s.env)
    env.update({'SPIKE_CONTROL': ctl_path, 'SPIKE_LOG': log_path, 'SPIKE_TEST_ORIGIN': s.origin_a,
                'SPIKE_START_URL': s.origin_a + '/probes/basic.html?start=1'})
    port, nport = free_port(), free_port()
    drv_log = open(os.path.join(s.dir, 'tauri-driver.log'), 'w')
    drv = subprocess.Popen(['tauri-driver', '--port', str(port), '--native-port', str(nport), '--native-driver', '/usr/bin/WebKitWebDriver'],
                           env=env, stdout=drv_log, stderr=subprocess.STDOUT, start_new_session=True)
    s.procs.append(drv)
    wd = WD(port)
    t0 = time.time()
    status = None
    while time.time() - t0 < 20:
        try:
            status = wd.req('GET', '/status', timeout=2)
            break
        except Exception:  # noqa: BLE001
            time.sleep(0.2)
    g.data['tauri_driver_status'] = status
    g.data['binary'] = binp.split('/spikes/')[-1]
    runs = []
    for i in range(1, RUNS + 1):
        r = {'run': i, 'steps': {}, 'error': None}
        t_run = time.time()
        sid = None
        app = None
        try:
            t = time.time()
            sess = wd.req('POST', '/session', {'capabilities': {'alwaysMatch': {'tauri:options': {'application': binp}}}})
            sid = sess['sessionId']
            r['session_ms'] = ms(t)
            ctl = S.Control(ctl_path)
            ctl.connect(20)
            app = S.App(s, Proc(0), ctl, log_path)
            app.proc = Proc(app.state()['pid'])
            # 1. Chrome page reached through WebDriver.
            r['steps']['title'] = wd.req('GET', f'/session/{sid}/title') == 'VietBrowser spike chrome'
            # 2. IPC round trip in the chrome page, started by WebDriver.
            res = wd.req('POST', f'/session/{sid}/execute/async', {
                'script': 'const done = arguments[arguments.length - 1]; window.vbChrome.pingTest(3).then(done, (e) => done(String(e)));', 'args': []})
            r['steps']['ipc_ping'] = isinstance(res, list) and len(res) == 3 and all(x['ok'] for x in res)
            # 3. Type a URL into the omnibox (WebDriver key events) and check the content view (e2e channel).
            el = wd.req('POST', f'/session/{sid}/element', {'using': 'css selector', 'value': '#omnibox'})[ELEM]
            wd.req('POST', f'/session/{sid}/element/{el}/click', {})
            wd.req('POST', f'/session/{sid}/element/{el}/clear', {})
            m = app.mark()
            url = f'{s.origin_a}/probes/basic.html?run={i}'
            t = time.time()
            wd.req('POST', f'/session/{sid}/element/{el}/value', {'text': url + ''})
            loaded = app.wait_load(since=m, uri_part=f'run={i}', timeout=10)
            r['nav_ms'] = ms(t)
            r['steps']['omnibox_navigates_content'] = loaded is not None and app.eval('return location.search') == f'?run={i}'
            # 4. New tab from the chrome button; the tab strip shows two tabs.
            m = app.mark()
            # Count tab-strip re-renders (the chrome rebuilds the strip on every tabs event).
            wd.req('POST', f'/session/{sid}/execute/sync', {'script': "window.__tabMut = 0; new MutationObserver(() => window.__tabMut++)"
                                                                      ".observe(document.getElementById('tabstrip'), {childList: true}); return true", 'args': []})
            nt = wd.req('POST', f'/session/{sid}/element', {'using': 'css selector', 'value': '#newtab'})[ELEM]
            wd.req('POST', f'/session/{sid}/element/{nt}/click', {})
            created = app.wait_event(lambda e: e['ev'] == 'tab.created', since=m, timeout=5)
            n_tabs = 0
            end = time.time() + 5
            while time.time() < end:
                if SERIES == 1:
                    # Series 1: Find Elements (not atomic in WebKitWebDriver against DOM replacement).
                    n_tabs = len(wd.req('POST', f'/session/{sid}/elements', {'using': 'css selector', 'value': '#tabstrip [role=tab]'}))
                else:
                    # Series 2: count inside one script evaluation (atomic).
                    n_tabs = wd.req('POST', f'/session/{sid}/execute/sync', {'script': "return document.querySelectorAll('#tabstrip [role=tab]').length", 'args': []})
                if n_tabs == 2:
                    break
                time.sleep(0.1)
            time.sleep(0.3)
            r['tabstrip_rerenders_after_click'] = wd.req('POST', f'/session/{sid}/execute/sync', {'script': 'return window.__tabMut', 'args': []})
            r['steps']['new_tab'] = created is not None and n_tabs == 2 and len(app.state()['tabs']) == 2
            # 5. Content isolation spot check in the automated build: no Tauri globals in content.
            r['steps']['content_has_no_tauri_globals'] = app.eval("return typeof window.__TAURI__ === 'undefined' && "
                                                                  "typeof window.__TAURI_INTERNALS__ === 'undefined'", tab=1) is True
        except Exception as e:  # noqa: BLE001
            r['error'] = f'{type(e).__name__}: {e}'[:500]
        finally:
            t = time.time()
            if sid:
                try:
                    wd.req('DELETE', f'/session/{sid}', timeout=30)
                except Exception as e:  # noqa: BLE001
                    r['error'] = (r['error'] or '') + f' | delete: {e}'[:300]
            if app:
                end = time.time() + 10
                while time.time() < end and app.proc.poll() is None:
                    time.sleep(0.05)
                r['app_exited_after_delete'] = app.proc.poll() is not None
                app.ctl.close()
            r['quit_ms'] = ms(t)
        r['total_ms'] = ms(t_run)
        r['pass'] = r['error'] is None and bool(r['steps']) and all(r['steps'].values()) and r.get('app_exited_after_delete', False)
        runs.append(r)
        print(f"  run {i:2d}: {'PASS' if r['pass'] else 'FAIL'} total={r['total_ms']}ms session={r.get('session_ms')}ms "
              f"nav={r.get('nav_ms')}ms steps={r['steps']} err={r['error']}", flush=True)
    passed = sum(1 for r in runs if r['pass'])
    tot = [r['total_ms'] for r in runs]
    sess_t = [r['session_ms'] for r in runs if 'session_ms' in r]
    nav_t = [r['nav_ms'] for r in runs if 'nav_ms' in r]

    def stats(xs):
        return {'min': min(xs), 'median': statistics.median(xs), 'max': max(xs), 'mean': round(statistics.mean(xs), 1)} if xs else None
    g.data['runs'] = runs
    g.data['series'] = SERIES
    g.data['summary'] = {'series': SERIES, 'runs': RUNS, 'passed': passed, 'total_ms': stats(tot), 'session_create_ms': stats(sess_t), 'omnibox_to_content_load_ms': stats(nav_t)}
    g.check(f'smoke suite passes {RUNS} consecutive runs (tauri-driver + WebKitWebDriver on the chrome UI, e2e channel on content)',
            passed == RUNS and RUNS >= 20, **g.data['summary'])
    drv.terminate()
g.save()
