"""L12: Linux performance baseline (design D15, informational).

Records cold start, new tab, 10-page memory and recovery time for the spike (release build) and for
GNOME Web (epiphany-browser, same WebKitGTK) in the same container. Raw numbers only; no target.

Methodology (both browsers unless noted):
- page load completion = the page's onload beacon as seen by the local test server (server clock);
- cold start = process spawn -> first page beacon, with a fresh, empty profile each time (the OS
  page cache is warm: the container cannot drop caches);
- new tab = request -> beacon. Spike: test command channel (in-process). GNOME Web: `epiphany URL`
  forwarded to the running instance over D-Bus, which opens it in a new tab of the open window
  (includes the client process; `epiphany --new-tab URL` opened nothing in GNOME Web 42.4);
- memory = sum of PSS over the browser's whole process tree with 10 loaded pages (one per tab);
- recovery = SIGKILL of the tab's web process, then reload -> beacon. Spike: reload through the
  test channel. GNOME Web: F5 sent with XTest to its window (after a click on the page area).

GNOME Web runs with its ad blocker and Safe Browsing turned off (GSettings keyfile backend in the
fresh profile). With its defaults, a fresh profile downloads filter lists from the internet
(easylist-downloads.adblockplus.org was contacted) and holds the first page load until the filters
are ready (about 4 s here); the comparison must use local servers only and measure the engine.
"""
import os
import signal
import statistics
import subprocess
import time

import spikelib as S

g = S.Gate('L12')
COLD_RUNS = 5
NEWTAB_RUNS = 5
RECOVERY_RUNS = 3
EPIPHANY_SETTINGS = '[org/gnome/epiphany/web]\nenable-adblock=false\nenable-safe-browsing=false\n'


def beacon_ms(page, after_ms, timeout=20):
    end = time.time() + timeout
    while time.time() < end:
        hits = S.servers.requests_where(lambda r: r.get('path') == '/beacon' and f'page={page}&' in (r.get('query') or '') + '&'
                                        and r['epoch_ms'] >= after_ms)
        if hits:
            return hits[0]['epoch_ms']
        time.sleep(0.02)
    return None


def fresh_profile(s, tag):
    home = os.path.join(s.dir, 'profiles', tag)
    env = {'HOME': home}
    for k, sub in (('XDG_DATA_HOME', 'data'), ('XDG_CACHE_HOME', 'cache'), ('XDG_CONFIG_HOME', 'config'), ('XDG_STATE_HOME', 'state')):
        env[k] = os.path.join(home, sub)
        os.makedirs(env[k], exist_ok=True)
    return env


def tree_pss(root):
    procs = [S.proc_info(root)] + S.tree(root)
    out = {}
    total = 0
    for p in procs:
        if not p:
            continue
        kb = S.pss_kb(p['pid'])
        kind = p['comm']
        out.setdefault(kind, 0)
        if kb:
            out[kind] += kb
            total += kb
    return total, out


def sandboxed_web(root):
    ui = S.proc_info(root)
    return [p['pid'] for p in S.tree(root) if p['comm'].startswith('WebKitWebProces') and p['ns']['pid'] != ui['ns']['pid']]


def stats(xs):
    xs = [x for x in xs if x is not None]
    return {'n': len(xs), 'min': round(min(xs), 1), 'median': round(statistics.median(xs), 1), 'max': round(max(xs), 1)} if xs else None


def epiphany_env(s, prof):
    env = {k: v for k, v in dict(os.environ, **s.env).items() if not k.startswith(('WEBKIT_', 'SPIKE_', 'JSC_'))}
    env.update(prof)
    env['GSETTINGS_BACKEND'] = 'keyfile'
    d = os.path.join(prof['XDG_CONFIG_HOME'], 'glib-2.0', 'settings')
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, 'keyfile'), 'w') as f:
        f.write(EPIPHANY_SETTINGS)
    return env


def spawn_epiphany(s, prof, url, log):
    return subprocess.Popen(['epiphany', url], env=epiphany_env(s, prof), stdout=log, stderr=subprocess.STDOUT, start_new_session=True)


def stop(p):
    try:
        os.killpg(p.pid, signal.SIGTERM)
        p.wait(10)
    except Exception:  # noqa: BLE001
        try:
            os.killpg(p.pid, signal.SIGKILL)
        except Exception:  # noqa: BLE001
            pass


with S.Session('l12', screen='1600x1000x24', certs=False) as s:
    spike_bin = S.binary('release')
    res = {'spike': {}, 'epiphany': {}}
    page = [100]

    def next_page():
        page[0] += 1
        return page[0]

    # --- Cold start --------------------------------------------------------------------------
    for kind in ('spike', 'epiphany'):
        vals = []
        for i in range(COLD_RUNS):
            prof = fresh_profile(s, f'{kind}-cold-{i}')
            n = next_page()
            url = f'{s.origin_a}/perf/page-{n}.html'
            t0 = time.time() * 1000
            if kind == 'spike':
                app = s.launch(bin_path=spike_bin, start_url=url, env=prof, name=f'cold-{i}', wait_ready=False)
                b = beacon_ms(n, t0)
                app.quit()
            else:
                log = open(os.path.join(s.dir, f'epiphany-cold-{i}.log'), 'w')
                p = spawn_epiphany(s, prof, url, log)
                b = beacon_ms(n, t0)
                stop(p)
            vals.append(b - t0 if b else None)
            time.sleep(1.0)
        res[kind]['cold_start_ms'] = {'raw': [round(v, 1) if v else None for v in vals], **(stats(vals) or {})}
        print(kind, 'cold', res[kind]['cold_start_ms'], flush=True)

    # --- New tab, 10-page memory, recovery: spike ----------------------------------------------
    prof = fresh_profile(s, 'spike-main')
    n0 = next_page()
    t0 = time.time() * 1000
    app = s.launch(bin_path=spike_bin, start_url=f'{s.origin_a}/perf/page-{n0}.html', env=prof, name='spike-main')
    loaded = [beacon_ms(n0, t0)]
    time.sleep(1.0)
    nt = []
    for i in range(NEWTAB_RUNS):
        n = next_page()
        t0 = time.time() * 1000
        app.call('new_tab', url=f'{s.origin_a}/perf/page-{n}.html')
        b = beacon_ms(n, t0)
        loaded.append(b)
        nt.append(b - t0 if b else None)
        time.sleep(0.5)
    res['spike']['new_tab_ms'] = {'raw': [round(v, 1) if v else None for v in nt], **(stats(nt) or {})}
    # Up to 10 tabs with loaded pages.
    while len(app.state()['tabs']) < 10:
        n = next_page()
        t0 = time.time() * 1000
        app.call('new_tab', url=f'{s.origin_a}/perf/page-{n}.html')
        loaded.append(beacon_ms(n, t0))
    time.sleep(3.0)
    total, by = tree_pss(app.proc.pid)
    res['spike']['ten_pages'] = {'tabs': len(app.state()['tabs']), 'pages_loaded': sum(1 for b in loaded if b),
                                 'web_processes': len(S.web_processes(app.proc.pid)), 'sandboxed_web_processes': len(sandboxed_web(app.proc.pid)),
                                 'pss_total_mib': round(total / 1024, 1),
                                 'pss_by_process_kind_mib': {k: round(v / 1024, 1) for k, v in by.items()},
                                 'process_count': len(S.tree(app.proc.pid)) + 1}
    print('spike 10 pages', res['spike']['ten_pages'], flush=True)
    app.quit()
    time.sleep(1.0)
    rec = []
    for i in range(RECOVERY_RUNS):
        prof = fresh_profile(s, f'spike-rec-{i}')
        n = next_page()
        t0 = time.time() * 1000
        app = s.launch(bin_path=spike_bin, start_url=f'{s.origin_a}/perf/page-{n}.html', env=prof, name=f'spike-rec-{i}')
        beacon_ms(n, t0)
        time.sleep(1.0)
        pids = sandboxed_web(app.proc.pid)
        m = app.mark()
        for pid in pids:
            os.kill(pid, signal.SIGKILL)
        app.wait_event(lambda e: e['ev'] == 'content.web-process-terminated', since=m, timeout=10)
        t0 = time.time() * 1000
        app.call('reload', tab=1)
        b = beacon_ms(n, t0)
        rec.append(b - t0 if b else None)
        app.quit()
        time.sleep(1.0)
    res['spike']['recovery_reload_ms'] = {'raw': [round(v, 1) if v else None for v in rec], **(stats(rec) or {})}

    # --- New tab, 10-page memory, recovery: GNOME Web -----------------------------------------
    prof = fresh_profile(s, 'epiphany-main')
    n0 = next_page()
    log = open(os.path.join(s.dir, 'epiphany-main.log'), 'w')
    t0 = time.time() * 1000
    p = spawn_epiphany(s, prof, f'{s.origin_a}/perf/page-{n0}.html', log)
    loaded = [beacon_ms(n0, t0)]
    time.sleep(2.0)
    nt = []
    env = epiphany_env(s, prof)
    for i in range(NEWTAB_RUNS):
        n = next_page()
        t0 = time.time() * 1000
        subprocess.run(['epiphany', f'{s.origin_a}/perf/page-{n}.html'], env=env, capture_output=True, timeout=20)
        b = beacon_ms(n, t0)
        loaded.append(b)
        nt.append(b - t0 if b else None)
        time.sleep(0.5)
    res['epiphany']['new_tab_ms'] = {'raw': [round(v, 1) if v else None for v in nt], **(stats(nt) or {})}
    for i in range(10 - 1 - NEWTAB_RUNS):
        n = next_page()
        t0 = time.time() * 1000
        subprocess.run(['epiphany', f'{s.origin_a}/perf/page-{n}.html'], env=env, capture_output=True, timeout=20)
        loaded.append(beacon_ms(n, t0))
    time.sleep(3.0)
    total, by = tree_pss(p.pid)
    res['epiphany']['ten_pages'] = {'tabs': 10, 'pages_loaded': sum(1 for b in loaded if b),
                                    'web_processes': len(S.web_processes(p.pid)), 'sandboxed_web_processes': len(sandboxed_web(p.pid)),
                                    'pss_total_mib': round(total / 1024, 1),
                                    'pss_by_process_kind_mib': {k: round(v / 1024, 1) for k, v in by.items()},
                                    'process_count': len(S.tree(p.pid)) + 1}
    print('epiphany 10 pages', res['epiphany']['ten_pages'], flush=True)
    s.screenshot(S.evidence_path('L12', 'epiphany-ten-tabs.png'), crop=(0, 0, 1280, 800))
    stop(p)
    time.sleep(1.5)
    rec = []
    for i in range(RECOVERY_RUNS):
        prof = fresh_profile(s, f'epiphany-rec-{i}')
        n = next_page()
        log = open(os.path.join(s.dir, f'epiphany-rec-{i}.log'), 'w')
        t0 = time.time() * 1000
        p = spawn_epiphany(s, prof, f'{s.origin_a}/perf/page-{n}.html', log)
        beacon_ms(n, t0)
        time.sleep(1.5)
        for pid in sandboxed_web(p.pid):
            os.kill(pid, signal.SIGKILL)
        time.sleep(1.5)
        S.click(640, 500)
        time.sleep(0.3)
        t0 = time.time() * 1000
        S.key_tap('F5')
        b = beacon_ms(n, t0, timeout=15)
        rec.append(b - t0 if b else None)
        stop(p)
        time.sleep(1.5)
    res['epiphany']['recovery_reload_ms'] = {'raw': [round(v, 1) if v else None for v in rec], **(stats(rec) or {})}

    def run(*cmd):
        return subprocess.run(cmd, capture_output=True, text=True).stdout.strip()
    cpu = next((line.split(':', 1)[1].strip() for line in open('/proc/cpuinfo') if line.startswith('model name')), None)
    g.data['machine'] = {'nproc': run('nproc'), 'free_g': run('free', '-g'), 'cpu_model': cpu, 'kernel': run('uname', '-r'),
                         'environment': 'ubuntu:22.04 dev container, Xvfb (no GPU, no compositor), shared host'}
    g.data['results'] = res
    g.data['versions_compared'] = {'spike': 'release build, WebKitGTK 2.50.4', 'epiphany': run('dpkg-query', '-W', '-f=${Version}', 'epiphany-browser')}
    g.data['epiphany_settings'] = EPIPHANY_SETTINGS
    g.check('performance numbers recorded for both browsers (informational gate)',
            all(res[k].get('cold_start_ms', {}).get('n') == COLD_RUNS and res[k].get('new_tab_ms', {}).get('n') == NEWTAB_RUNS
                and res[k].get('ten_pages', {}).get('pages_loaded') == 10 and res[k].get('recovery_reload_ms', {}).get('n') == RECOVERY_RUNS
                for k in res), **res)
g.save()
