"""L8: failure recovery (design D15, architecture-critical).

Pass criterion: web-process termination is reported with a reason; unresponsiveness is detected;
network-process failure recovers; recovery time recorded.
"""
import os
import signal
import time

import spikelib as S

g = S.Gate('L8')
CONTENT_CLICK = (640, 400)


def content_pids(app):
    ui = S.proc_info(app.proc.pid)
    out = set()
    for p in S.tree(app.proc.pid):
        if p['comm'].startswith('WebKitWebProces') and p['ns']['pid'] != ui['ns']['pid'] and p['seccomp'] == '2':
            out.add(p['pid'])
    return out


def network_pids(app):
    """{pid: 'content'|'chrome'|'unknown'} by which profile directory the network process holds open."""
    out = {}
    for p in S.tree(app.proc.pid):
        if p['comm'].startswith('WebKitNetworkPr'):
            kind = 'unknown'
            try:
                for fd in os.listdir(f"/proc/{p['pid']}/fd"):
                    try:
                        t = os.readlink(f"/proc/{p['pid']}/fd/{fd}")
                    except OSError:
                        continue
                    if 'Profiles/Default/Engine' in t:
                        kind = 'content'
                        break
                    if '/vietbrowser-spike/Shell' in t:
                        kind = 'chrome'
            except OSError:
                pass
            out[p['pid']] = kind
    return out


def ms_since(t0, ev):
    return round(ev['epoch_ms'] - t0 * 1000, 1) if ev else None


def alive_check(app, tab):
    try:
        return app.eval('return 6 * 7', tab=tab, timeout_ms=5000) == 42
    except Exception as e:  # noqa: BLE001
        return f'error: {e}'


def chrome_ok(app):
    try:
        return app.chrome_eval('return document.readyState', timeout_ms=5000) == 'complete'
    except Exception as e:  # noqa: BLE001
        return f'error: {e}'


with S.Session('l8') as s:
    app = s.launch(start_url=s.origin_a + '/probes/basic.html?tab=1')
    app.wait_load(since=0, uri_part='tab=1')
    time.sleep(1.0)
    p_tab1 = content_pids(app)
    m = app.mark()
    app.call('new_tab', url=s.origin_b + '/probes/basic.html?tab=2')
    app.wait_load(since=m, uri_part='tab=2')
    time.sleep(1.0)
    p_tab2 = content_pids(app) - p_tab1
    g.data['pids'] = {'tab1': sorted(p_tab1), 'tab2': sorted(p_tab2), 'network': network_pids(app)}
    assert len(p_tab1) == 1 and len(p_tab2) == 1, g.data['pids']
    pid1, pid2 = next(iter(p_tab1)), next(iter(p_tab2))

    # 1. Crash of tab 1's web process. Signals are tried in order; the first one that ends the process counts.
    m = app.mark()
    signals_tried = []
    term, t0 = None, None
    for sig in (signal.SIGSEGV, signal.SIGABRT, signal.SIGKILL):
        mm = app.mark()
        t0 = time.time()
        os.kill(pid1, sig)
        term = app.wait_event(lambda e: e['ev'] == 'content.web-process-terminated' and e.get('tab') == 1, since=mm, timeout=4)
        signals_tried.append({'signal': sig.name, 'process_survived': os.path.exists(f'/proc/{pid1}') and term is None,
                              'reported_reason': term and term['reason']})
        if term:
            break
    others = [e for e in app.events(since=m) if e['ev'] == 'content.web-process-terminated' and e.get('tab') != 1]
    crash = {'signals': signals_tried, 'reason': term and term['reason'], 'detect_ms': ms_since(t0, term), 'other_tabs_terminated': others,
             'tab2_alive': alive_check(app, 2), 'chrome_alive': chrome_ok(app), 'ui_alive': app.alive(),
             'state_crashed_flag': next(t['crashed'] for t in app.state()['tabs'] if t['id'] == 1)}
    m = app.mark()
    t1 = time.time()
    app.call('reload', tab=1)
    done = app.wait_event(lambda e: e['ev'] == 'content.load' and e.get('tab') == 1 and e.get('event') == 'Finished', since=m, timeout=15)
    crash['reload_after_crash_ms'] = ms_since(t1, done)
    crash['kill_to_reloaded_ms'] = ms_since(t0, done)
    crash['tab1_alive_after_reload'] = alive_check(app, 1)
    g.data['crash'] = crash
    g.check('abnormal exit of a content web process is reported with reason Crashed; other tab, chrome and UI keep working; reload recovers',
            crash['reason'] == 'Crashed' and not others and crash['tab2_alive'] is True and crash['chrome_alive'] is True
            and crash['ui_alive'] and crash['tab1_alive_after_reload'] is True, **crash)

    # 2. Termination through the API.
    m = app.mark()
    t0 = time.time()
    app.call('terminate', tab=2)
    term = app.wait_event(lambda e: e['ev'] == 'content.web-process-terminated' and e.get('tab') == 2, since=m, timeout=10)
    api = {'reason': term and term['reason'], 'detect_ms': ms_since(t0, term), 'tab1_alive': alive_check(app, 1)}
    m = app.mark()
    t1 = time.time()
    app.call('reload', tab=2)
    done = app.wait_event(lambda e: e['ev'] == 'content.load' and e.get('tab') == 2 and e.get('event') == 'Finished', since=m, timeout=15)
    api['reload_ms'] = ms_since(t1, done)
    g.data['terminate_api'] = api
    g.check('webkit_web_view_terminate_web_process is reported with reason TerminatedByApi; reload recovers',
            api['reason'] == 'TerminatedByApi' and done is not None, **api)

    # 3. Hang: busy loop in tab 1. WebKit checks responsiveness when it waits on the web process for input
    #    handling; measure (a) no input, (b) a mouse click, (c) a key press.
    app.call('activate', tab=1)
    time.sleep(0.5)
    S.click(*CONTENT_CLICK)  # focus the content view before the hang
    time.sleep(0.5)
    app.eval('setTimeout(() => { for (;;) {} }, 50); return true', tab=1)
    time.sleep(0.5)

    def unresponsive(since, timeout):
        return app.wait_event(lambda e: e['ev'] == 'content.responsive' and e.get('tab') == 1 and e['responsive'] is False, since=since, timeout=timeout)
    hang = {}
    m = app.mark()
    t0 = time.time()
    unresp = unresponsive(m, 25)
    hang['no_input_detect_ms'] = ms_since(t0, unresp)
    hang['no_input_waited_s'] = 25
    if not unresp:
        t0 = time.time()
        S.click(*CONTENT_CLICK)
        unresp = unresponsive(m, 8)
        hang['after_click_detect_ms'] = ms_since(t0, unresp)
    if not unresp:
        t0 = time.time()
        S.key_tap('a')
        unresp = unresponsive(m, 10)
        hang['after_key_detect_ms'] = ms_since(t0, unresp)
    hang.update({'tab2_alive_during_hang': alive_check(app, 2), 'chrome_alive_during_hang': chrome_ok(app),
                 'ui_responsive_during_hang': app.call('ping') is not None})
    m = app.mark()
    t1 = time.time()
    app.call('terminate', tab=1)
    term = app.wait_event(lambda e: e['ev'] == 'content.web-process-terminated' and e.get('tab') == 1, since=m, timeout=10)
    app.call('reload', tab=1)
    done = app.wait_event(lambda e: e['ev'] == 'content.load' and e.get('tab') == 1 and e.get('event') == 'Finished', since=m, timeout=15)
    hang['terminate_reason'] = term and term['reason']
    hang['terminate_and_reload_ms'] = ms_since(t1, done)
    hang['responsive_after'] = next(t['responsive'] for t in app.state()['tabs'] if t['id'] == 1)
    g.data['hang'] = hang
    g.check('unresponsive web process detected (is-web-process-responsive -> false) while chrome and other tabs stay usable; terminate+reload recovers',
            unresp is not None and hang['tab2_alive_during_hang'] is True and hang['chrome_alive_during_hang'] is True
            and done is not None and hang['responsive_after'] is True, **hang)

    # 4. Network process failure (content context's network process).
    nets = network_pids(app)
    g.data['network_processes_before'] = nets
    content_net = [p for p, k in nets.items() if k == 'content']
    net = {'identified': content_net, 'all': nets}
    if content_net:
        m = app.mark()
        t0 = time.time()
        os.kill(content_net[0], signal.SIGKILL)
        time.sleep(0.5)
        app.call('navigate', tab=2, url=s.origin_b + '/probes/basic.html?after-network-kill=1')
        done = app.wait_event(lambda e: e['ev'] == 'content.load' and e.get('tab') == 2 and e.get('event') == 'Finished'
                              and 'after-network-kill' in (e.get('uri') or ''), since=m, timeout=20)
        evs = app.events(since=m)
        net['events'] = [e for e in evs if e['ev'] in ('content.web-process-terminated', 'content.load-failed')]
        net['kill_to_next_load_finished_ms'] = ms_since(t0, done)
        net['navigation_issued_ms_after_kill'] = 500
        net['new_network_processes'] = network_pids(app)
        net['tab1_reload'] = None
        m2 = app.mark()
        t1 = time.time()
        app.call('reload', tab=1)
        d1 = app.wait_event(lambda e: e['ev'] == 'content.load' and e.get('tab') == 1 and e.get('event') == 'Finished', since=m2, timeout=20)
        net['tab1_reload'] = ms_since(t1, d1)
        net['cookie_store_after'] = app.eval('document.cookie = "after=1; path=/"; return document.cookie', tab=2)
        net['chrome_alive'] = chrome_ok(app)
        g.data['network_failure'] = net
        g.check('content network process killed (SIGKILL): WebKit starts a new one and the next navigation loads; recovery time recorded',
                done is not None and d1 is not None and net['chrome_alive'] is True,
                **{k: v for k, v in net.items() if k != 'all'})
    else:
        g.check('content network process identified', False, network=nets)
    app.quit()
g.save()
