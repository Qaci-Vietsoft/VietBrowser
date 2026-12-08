"""L9: engine UX hooks (design D15, spec-affecting).

Pass criterion: asynchronous browser-owned script dialogs including before-unload; external schemes
intercepted with gesture information; downloads saved without auto-open; fullscreen enter/leave;
mixed-content detection.
"""
import hashlib
import os
import time

import spikelib as S

g = S.Gate('L9')
BTN = (640, 350)


def launches(s):
    return open(s.launch_log).read() if os.path.exists(s.launch_log) else ''


with S.Session('l9') as s:
    ux = s.origin_a + '/probes/ux.html'
    app = s.launch(start_url=ux)
    app.wait_load(since=0, uri_part='ux.html')
    m = app.mark()
    app.call('new_tab', url=s.origin_b + '/probes/basic.html?other=1')
    app.wait_load(since=m, uri_part='other=1')
    app.call('activate', tab=1)
    time.sleep(0.8)

    def step(name, tab=1):
        app.eval(f'window.nextStep = {name!r}; return true', tab=tab)
        mm = app.mark()
        S.click(*BTN)
        return mm

    # 1. Script dialogs held asynchronously by the browser (mode "hold").
    dialogs = {}
    for kind, respond in (('alert', {'accept': True}), ('confirm', {'accept': False}), ('prompt', {'accept': True, 'text': 'Nguyễn Văn A'})):
        mm = step(kind)
        d = app.wait_event(lambda e: e['ev'] == 'content.script-dialog', since=mm, timeout=6)
        time.sleep(0.8)  # hold the dialog open for a while
        t0 = time.time()
        chrome = app.chrome_eval('return 1 + 1', timeout_ms=5000)
        chrome_ms = round((time.time() - t0) * 1000, 1)
        other = app.eval('return 2 + 2', tab=2, timeout_ms=5000)
        held = app.state()['pending_dialogs']
        app.call('dialog_respond', dialog=d['dialog'], **respond)
        time.sleep(0.6)
        page = app.eval('return {done: window.done, confirmResult: window.confirmResult, promptResult: window.promptResult}', tab=1)
        dialogs[kind] = {'event': d, 'chrome_eval_while_held': chrome, 'chrome_eval_ms': chrome_ms, 'other_tab_eval_while_held': other,
                         'pending_while_held': held, 'page_after_response': page}
    g.data['dialogs'] = dialogs
    g.check('alert/confirm/prompt reach the browser as script-dialog events and are held asynchronously while chrome, other tabs and UI keep working',
            all(v['event'] and v['chrome_eval_while_held'] == 2 and v['other_tab_eval_while_held'] == 4 and v['pending_while_held'] for v in dialogs.values()),
            kinds={k: v['event'] and v['event']['kind'] for k, v in dialogs.items()},
            messages={k: v['event'] and v['event']['message'] for k, v in dialogs.items()},
            chrome_ms={k: v['chrome_eval_ms'] for k, v in dialogs.items()})
    pg = dialogs['prompt']['page_after_response']
    g.check('browser responses are delivered to the page (alert returns, confirm -> false, prompt -> supplied Vietnamese text)',
            pg['done'] == ['alert-returned', 'confirm-returned', 'prompt-returned'] and pg['confirmResult'] is False and pg['promptResult'] == 'Nguyễn Văn A',
            page=pg)

    # 2. Before-unload (page armed after a real click): stay, then leave; also on tab close.
    step('arm-beforeunload')
    time.sleep(0.4)
    mm = app.mark()
    app.call('navigate', tab=1, url=s.origin_a + '/probes/basic.html?after-bu=1')
    d1 = app.wait_event(lambda e: e['ev'] == 'content.script-dialog', since=mm, timeout=6)
    app.call('dialog_respond', dialog=d1['dialog'], accept=False)
    time.sleep(1.0)
    # The page itself (the view's uri property already shows the requested URI once a load starts).
    uri_after_stay = app.eval('return location.href', tab=1)
    view_uri_after_stay = next(t['uri'] for t in app.state()['tabs'] if t['id'] == 1)
    mm = app.mark()
    app.call('navigate', tab=1, url=s.origin_a + '/probes/basic.html?after-bu=1')
    d2 = app.wait_event(lambda e: e['ev'] == 'content.script-dialog', since=mm, timeout=6)
    if d2:
        app.call('dialog_respond', dialog=d2['dialog'], accept=True)
    left = app.wait_load(tab=1, since=mm, uri_part='after-bu=1', timeout=10)
    bu = {'first': d1, 'uri_after_stay': uri_after_stay, 'view_uri_property_after_stay': view_uri_after_stay, 'second': d2,
          'navigated_after_leave': left is not None}
    # Tab close path (webkit_web_view_try_close).
    mm = app.mark()
    app.call('new_tab', url=ux)
    app.wait_load(since=mm, uri_part='ux.html')
    tab3 = next(e['tab'] for e in app.events(since=mm) if e['ev'] == 'tab.created')
    app.call('activate', tab=tab3)
    time.sleep(0.6)
    step('arm-beforeunload', tab=tab3)
    time.sleep(0.4)
    mm = app.mark()
    app.call('try_close', tab=tab3)
    d3 = app.wait_event(lambda e: e['ev'] == 'content.script-dialog', since=mm, timeout=6)
    app.call('dialog_respond', dialog=d3['dialog'], accept=False)
    time.sleep(0.8)
    still_open = any(t['id'] == tab3 for t in app.state()['tabs'])
    mm = app.mark()
    app.call('try_close', tab=tab3)
    d4 = app.wait_event(lambda e: e['ev'] == 'content.script-dialog', since=mm, timeout=6)
    if d4:
        app.call('dialog_respond', dialog=d4['dialog'], accept=True)
    closed = app.wait_event(lambda e: e['ev'] == 'tab.closed' and e.get('tab') == tab3, since=mm, timeout=6)
    bu.update({'close_first': d3, 'tab_still_open_after_stay': still_open, 'close_second': d4, 'tab_closed_after_leave': closed is not None})
    g.data['before_unload'] = bu
    g.check('before-unload is a browser-owned asynchronous dialog: "stay" cancels navigation and tab close, "leave" proceeds',
            d1 and d1['kind'] == 'BeforeUnloadConfirm' and uri_after_stay.startswith(ux) and bu['navigated_after_leave']
            and d3 and d3['kind'] == 'BeforeUnloadConfirm' and still_open and bu['tab_closed_after_leave'],
            stay_uri=uri_after_stay, kinds=[x and x['kind'] for x in (d1, d2, d3, d4)])

    # 3. External schemes with gesture information (nothing is launched).
    app.call('activate', tab=1)
    mm = app.mark()
    app.call('navigate', tab=1, url=ux)
    app.wait_load(tab=1, since=mm, uri_part='ux.html')
    time.sleep(0.6)
    mm = step('mailto-click')
    time.sleep(1.0)
    step('custom-scheme-click')
    time.sleep(1.0)
    m_auto = app.mark()
    app.call('navigate', tab=1, url=ux + '?auto=mailto')
    time.sleep(2.0)
    ext = [e for e in app.events(since=mm) if e['ev'] == 'content.external-scheme']
    g.data['external_schemes'] = {'events': ext, 'launch_attempts': launches(s)}
    click_mailto = [e for e in ext if e['uri'].startswith('mailto:') and 'vb-probe' in e['uri']]
    click_custom = [e for e in ext if e['uri'].startswith('vbtest-ext:')]
    auto_mailto = [e for e in ext if 'vb-auto' in e['uri']]
    g.check('external schemes intercepted in decide-policy with the gesture flag (click: true, load-initiated: false); nothing launched',
            click_mailto and click_mailto[0]['user_gesture'] is True and click_custom and click_custom[0]['user_gesture'] is True
            and auto_mailto and auto_mailto[0]['user_gesture'] is False and not launches(s),
            click_mailto=click_mailto[:1], custom=click_custom[:1], auto=auto_mailto[:1], launch_attempts=launches(s))

    # 4. Downloads saved to XDG_DOWNLOAD_DIR without auto-open.
    mm = app.mark()
    app.call('navigate', tab=1, url=ux)
    app.wait_load(tab=1, since=mm, uri_part='ux.html')
    time.sleep(0.6)
    dl = {}
    for name, fname in (('download', 'vb-sample.bin'), ('download-script', 'run-me.sh')):
        mm = step(name)
        fin = app.wait_event(lambda e: e['ev'] in ('download.finished', 'download.failed'), since=mm, timeout=10)
        time.sleep(0.3)
        path = os.path.join(s.env['XDG_DOWNLOAD_DIR'], fname)
        evs = [e for e in app.events(since=mm) if e['ev'].startswith('download') or e['ev'] == 'content.response-policy']
        dl[name] = {'events': evs, 'exists': os.path.exists(path),
                    'sha256': hashlib.sha256(open(path, 'rb').read()).hexdigest() if os.path.exists(path) else None,
                    'mode': oct(os.stat(path).st_mode & 0o777) if os.path.exists(path) else None, 'finished': fin}
    expect = hashlib.sha256(S.servers.SAMPLE).hexdigest()
    executed = os.path.exists('/tmp/vb-spike-download-was-executed')
    g.data['downloads'] = {'results': dl, 'expected_sha256': expect, 'script_was_executed': executed, 'launch_attempts': launches(s),
                           'download_dir': s.env['XDG_DOWNLOAD_DIR'].split('/runs/')[-1]}
    g.check('downloads land in XDG_DOWNLOAD_DIR with correct content; nothing is opened or executed; files are not executable',
            dl['download']['exists'] and dl['download']['sha256'] == expect and dl['download-script']['exists']
            and not (int(dl['download-script']['mode'], 8) & 0o111) and not executed and not launches(s),
            sample_sha_ok=dl['download']['sha256'] == expect, script_mode=dl['download-script']['mode'], executed=executed)


    # 5. Mixed content on an HTTPS page (throwaway certificate allowed for this host for the session).
    url = s.https_good_origin + '/probes/mixed.html?http=' + s.origin_a
    mm = app.mark()
    app.call('navigate', tab=1, url=url)
    app.wait_event(lambda e: e['ev'] == 'content.tls-error', since=mm, timeout=10)
    app.call('allow_cert', host='127.0.0.1')
    mm = app.mark()
    app.call('navigate', tab=1, url=url)
    app.wait_load(tab=1, since=mm, uri_part='mixed.html', timeout=10)
    time.sleep(2.0)
    insecure = [e for e in app.events(since=mm) if e['ev'] == 'content.insecure-content']
    mixed = app.eval('return window.mixed', tab=1)
    reqs = S.servers.requests_where(lambda r: 'mixed=' in (r.get('query') or '') or r.get('error'))
    seen = [(r.get('server'), r.get('path'), r.get('query'), r.get('error')) for r in reqs]
    g.data['mixed_content'] = {'insecure_content_events': insecure, 'page': mixed, 'server_side_requests': seen,
                               'tls': app.call('tls', tab=1)}
    passive_over_http = any(sv == 'http-a' and q and 'passive' in q for sv, _, q, _ in seen)
    g.data['mixed_content']['insecure_content_detected_emitted'] = bool(insecure)
    alt = [e for e in app.events(since=mm) if e['ev'] == 'content.mixed-resource']
    g.data['mixed_content']['resource_load_started_http_on_https'] = alt
    g.check('mixed-content detection: the HTTP subresource loads of the HTTPS page are visible to the browser '
            '(resource-load-started; the dedicated insecure-content-detected signal is recorded separately)',
            any('mixed=passive' in e['uri'] for e in alt), uris=[e['uri'] for e in alt],
            insecure_content_detected_events=[e['event'] for e in insecure], page=mixed, server_side=seen)
    if not insecure:
        g.note('FINDING: insecure-content-detected is deprecated since WebKitGTK 2.46 and "generally no longer emitted" (gir). Observed: passive '
               f"HTTP image on the HTTPS page {mixed['img']} (server saw it over plain HTTP: {passive_over_http}), active HTTP script {mixed['script']}, "
               f"no signal. resource-load-started saw these HTTP loads: {[e['uri'].split('?')[-1] for e in alt]}.")
    app.quit()

    # 6. Fullscreen enter / leave (Escape), last and in its own launch: in this environment the engine
    #    aborts the UI process after enter-fullscreen (see the reproduction below).
    time.sleep(1.0)
    fs = {}
    for mode in ('layout', 'handled'):
        a = s.launch(start_url=ux, env={'SPIKE_FULLSCREEN_MODE': mode}, name=f'fullscreen-{mode}')
        a.wait_load(since=0, uri_part='ux.html')
        time.sleep(0.8)
        a.eval("window.nextStep = 'fullscreen'; return true", tab=1)
        t0 = time.time()
        S.click(*BTN)
        end = time.time() + 5
        while time.time() < end and a.alive():
            time.sleep(0.1)
        # Read the event log file directly: the control socket is gone if the UI process died.
        import json as _json
        with open(a.log_path) as f:
            logged = [_json.loads(line) for line in f if line.strip()]
        enter = next((e for e in logged if e['ev'] == 'content.enter-fullscreen'), None)
        r = {'enter_signal': enter is not None, 'ui_alive_5s_after': a.alive(), 'returncode': a.proc.poll(),
             'died_after_s': None if a.alive() else round(time.time() - t0, 1)}
        if a.alive():
            st = a.state()
            r['layout_fullscreen'] = st['layout']['fullscreen']
            r['content_rect'] = next(t['rect'] for t in st['tabs'] if t['id'] == 1)
            r['page'] = a.eval('return {el: document.fullscreenElement !== null, events: window.fullscreenEvents}', tab=1)
            s.screenshot(S.evidence_path('L9', 'fullscreen.png'), crop=(0, 0, 1280, 800))
            mm2 = a.mark()
            S.key_tap('Escape')
            r['leave_signal'] = a.wait_event(lambda e: e['ev'] == 'content.leave-fullscreen', since=mm2, timeout=6) is not None
            a.quit()
        fs[mode] = r
    # Reproduction with plain WebKitGTK clients in the same environment (no spike code involved).
    import subprocess
    repro = {}
    mb = ['/usr/lib/x86_64-linux-gnu/webkit2gtk-4.1/MiniBrowser', '--geometry=1280x800', s.origin_a + '/probes/fullscreen.html']
    for name, cmd, extra in (('MiniBrowser', mb, {}),
                             ('MiniBrowser WEBKIT_DISABLE_DMABUF_RENDERER=1', mb, {'WEBKIT_DISABLE_DMABUF_RENDERER': '1'}),
                             ('MiniBrowser WEBKIT_DISABLE_COMPOSITING_MODE=1', mb, {'WEBKIT_DISABLE_COMPOSITING_MODE': '1'}),
                             ('GNOME Web (epiphany 42)', ['epiphany', '--private-instance', '--new-window', s.origin_a + '/probes/fullscreen.html'], {})):
        env = {k: v for k, v in dict(os.environ, **s.env).items() if not k.startswith(('WEBKIT_', 'SPIKE_'))}
        env.update(extra)
        with open(os.path.join(s.dir, f'repro-{len(repro)}.log'), 'w') as log:
            p = subprocess.Popen(cmd, env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
            time.sleep(6)
            before = p.poll() is None
            S.click(640, 450)
            time.sleep(4)
            rc = p.poll()
            if rc is None:
                p.terminate()
                p.wait(5)
        repro[name] = {'alive_before_click': before, 'returncode_after_click': rc}
    fs['reproduction_without_spike_code'] = repro
    fs['window_manager'] = 'none (Xvfb only); _NET_SUPPORTED absent'
    g.data['fullscreen'] = fs
    ok = all(fs[m]['enter_signal'] and fs[m]['ui_alive_5s_after'] and fs[m].get('leave_signal') for m in ('layout', 'handled'))
    g.check('fullscreen: enter-fullscreen signal, then Escape -> leave-fullscreen (NOT fully testable here if the engine aborts)', ok,
            layout=fs['layout'], handled=fs['handled'], reproduction=repro)
    if not ok:
        g.note('FINDING (environment-limited): after enter-fullscreen, WebKitGTK 2.50.4 aborts the UI process (SIGABRT raised inside libwebkit2gtk '
               'during IPC dispatch), whether the embedder lets WebKit fullscreen the window or handles the signal itself. MiniBrowser and '
               f'GNOME Web abort the same way in this container ({repro}). The container has Xvfb without a window manager; disabling the '
               'DMA-BUF renderer or compositing mode does not change it. Leave-fullscreen could not be observed. Needs a re-test '
               'in a real desktop session before L9 can pass; if it reproduces there, any page can crash the browser with requestFullscreen.')
g.save()
