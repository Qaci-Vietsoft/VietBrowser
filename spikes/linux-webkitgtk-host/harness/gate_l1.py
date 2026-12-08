"""L1: Tauri 2 shell on Ubuntu 22.04 (design D15).

Pass criterion: app builds and runs under Xvfb; chrome loads bundled assets; CSP enforced;
chrome navigation to a remote URL cancelled; IPC round trip works.
"""
import statistics
import time

import servers
import spikelib as S

g = S.Gate('L1')
with S.Session('l1') as s:
    app = s.launch(start_url=s.origin_a + '/probes/basic.html')
    g.check('app runs under Xvfb (control channel up, host installed)', app.alive(), pid=app.pid, display=s.display)
    loaded = app.wait_event(lambda e: e.get('ev') == 'chrome.report' and e.get('kind') == 'chrome-loaded', since=0)
    g.data['chrome_loaded'] = loaded
    g.check('chrome page served from bundled assets (tauri://localhost/)',
            loaded and loaded['data']['href'] == 'tauri://localhost/', href=loaded and loaded['data']['href'])
    nav_events = [e for e in app.all_events() if e['ev'] == 'chrome.navigation']
    g.data['chrome_navigation_events_at_start'] = nav_events
    csp = app.wait_event(lambda e: e.get('ev') == 'chrome.report' and e.get('kind') == 'csp', timeout=20, since=0)
    res = csp['data'] if csp else {}
    g.data['csp_probe'] = res
    for k in ('eval', 'newFunction', 'dynamicInlineScript', 'remoteScript', 'fetch', 'image', 'iframe'):
        g.check(f'CSP blocks {k} in chrome', bool(res.get(k, {}).get('blocked')), result=res.get(k))
    policies = sorted({v['policy'] for v in res.get('violations', [])})
    g.data['effective_csp'] = policies
    g.check('securitypolicyviolation events reported', len(res.get('violations', [])) >= 4,
            directives=sorted({v['directive'] for v in res.get('violations', [])}))
    leaked = servers.requests_where(lambda r: r.get('path', '').startswith('/csp/'))
    g.check('no CSP-probe request reached the test server', len(leaked) == 0, requests=leaked)

    # Chrome navigation to remote URLs must be cancelled (three paths).
    mark = app.mark()
    target = s.origin_a + '/nav-from-chrome'
    app.chrome_eval(f"setTimeout(() => {{ location.href = '{target}'; }}, 10); return true;")
    time.sleep(1.5)
    app.chrome_eval(f"setTimeout(() => {{ window.open('{s.origin_a}/popup-from-chrome'); }}, 10); return true;")
    time.sleep(1.5)
    app.call('chrome_navigate', url=s.origin_a + '/tauri-navigate-from-core')
    time.sleep(1.5)
    sec = [e for e in app.events(since=mark) if e['ev'] == 'security']
    g.data['chrome_navigation_security_events'] = sec
    href = app.chrome_eval('return location.href')
    g.check('chrome location.href navigation cancelled', any(e['kind'] == 'chrome-navigation-cancelled' and e['url'] == target for e in sec), href_after=href)
    g.check('chrome window.open denied', any(e['kind'] == 'chrome-new-window-denied' for e in sec))
    g.check('core-initiated chrome navigation (WebviewWindow::navigate) cancelled',
            any(e['kind'] == 'chrome-navigation-cancelled' and 'tauri-navigate-from-core' in e['url'] for e in sec))
    g.check('chrome still on bundled page after attempts', href == 'tauri://localhost/', href=href)
    remote_hits = servers.requests_where(lambda r: r.get('path') in ('/nav-from-chrome', '/popup-from-chrome', '/tauri-navigate-from-core'))
    g.check('no chrome navigation request reached the test server', len(remote_hits) == 0, requests=remote_hits)

    # IPC round trips: chrome -> core -> chrome (invoke), and core -> chrome event -> ack.
    pings = app.chrome_eval('return await window.vbChrome.pingTest(50)')
    rtts = [p['rtt_ms'] for p in pings]
    g.data['ipc_rtt_ms'] = {'n': len(rtts), 'median': statistics.median(rtts), 'max': max(rtts), 'min': min(rtts)}
    g.check('IPC invoke round trip (50/50 ok, payload echoed incl. Vietnamese text)', len(pings) == 50 and all(p['ok'] for p in pings), **g.data['ipc_rtt_ms'])
    mark = app.mark()
    for i in range(5):
        app.call('emit_ping', seq=100 + i)
    time.sleep(1.0)
    acks = sorted(e['seq'] for e in app.events(since=mark) if e['ev'] == 'chrome.ack')
    g.check('core -> chrome event delivered and acknowledged (5/5)', acks == [100, 101, 102, 103, 104], acks=acks)
    shot = s.screenshot(S.evidence_path('L1', 'chrome-and-content.png'), crop=(0, 0, 1280, 800))
    g.data['screenshot'] = 'chrome-and-content.png'
    g.data['tauri_conf_csp'] = "default-src 'self'; script-src 'self'; object-src 'none'; frame-src 'none'; connect-src ipc: http://ipc.localhost"
    app.quit()
g.save()
