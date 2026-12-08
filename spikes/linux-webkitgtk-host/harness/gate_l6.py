"""L6: permission denial (design D15, security-critical).

Pass criterion: every permission request type the engine reports is denied explicitly; no engine
UI appears; camera, microphone, geolocation and notifications return the standard denied result;
unsupported kinds recorded.

Each probe runs from a real click (XTest through AT-SPI) so that APIs requiring user activation are
exercised. Run twice: without capture devices (the container has none) and with WebKit's mock
capture devices (test-only setting) so getUserMedia reaches the permission handler.
"""
import time

import spikelib as S

g = S.Gate('L6')
BTN = (640, 300)      # inside the probe button (top 60% of the content area)
FRAME = (640, 650)    # inside the cross-site iframe


def visible_toplevels(app):
    return [t for t in app.call('toplevels') if t['visible']]


def run(s, label, env):
    app = s.launch(start_url=s.origin_a + '/probes/permissions.html?other=' + s.origin_b, env=env, name=f'perm-{label}')
    app.wait_load(since=0, uri_part='permissions.html')
    time.sleep(1.5)
    base_top = visible_toplevels(app)
    tests = app.eval('return window.permTests')
    rows = []
    ui_seen = []
    for i, name in enumerate(tests):
        m = app.mark()
        S.click(*BTN)
        t_end = time.time() + 15
        while time.time() < t_end and app.eval('return window.permResults.length') <= i:
            time.sleep(0.2)
        res = app.eval('return window.permResults')
        r = res[i] if len(res) > i else {'name': name, 'result': 'NO RESULT within 15 s', 'ms': None}
        evs = [e for e in app.events(since=m) if e['ev'] == 'content.permission']
        top = visible_toplevels(app)
        extra = [t for t in top if t not in base_top]
        if extra:
            ui_seen.append({'test': name, 'toplevels': extra})
        rows.append({'test': name, 'result': r['result'], 'ms': r['ms'],
                     'permission_requests': [{k: e.get(k) for k in ('type', 'decision', 'audio', 'video', 'display', 'key_system') if k in e} for e in evs]})
        print(f'  [{label}] {name}: {r["result"]}  requests={[e["type"] for e in evs]}', flush=True)
    # Requests from a cross-site iframe (features delegated with allow=): storage access, camera, geolocation.
    for i, name in enumerate(('storage-access', 'camera', 'geolocation')):
        m = app.mark()
        S.click(*FRAME)
        t_end = time.time() + 12
        fr = []
        while time.time() < t_end and len(fr) <= i:
            fr = app.eval('return window.frameResults')
            time.sleep(0.2)
        r = fr[i] if len(fr) > i else None
        evs = [e for e in app.events(since=m) if e['ev'] == 'content.permission']
        rows.append({'test': f'iframe {name}', 'result': r['result'] if r else 'NO RESULT within 12 s', 'frame_origin': r and r.get('origin'),
                     'permission_requests': [{k: e.get(k) for k in ('type', 'decision', 'origin')} for e in evs]})
        print(f'  [{label}] iframe {name}: {rows[-1]["result"]}  requests={[(e["type"], e.get("origin")) for e in evs]}', flush=True)
    shot = s.screenshot(S.evidence_path('L6', f'after-all-probes-{label}.png'), crop=(0, 0, 1280, 800))
    all_perm = [e for e in app.all_events() if e['ev'] == 'content.permission']
    notif_shown = [e for e in app.all_events() if e.get('kind') == 'notification-shown']
    launches = open(s.launch_log).read() if __import__('os').path.exists(s.launch_log) else ''
    app.quit()
    return {'rows': rows, 'engine_ui': ui_seen, 'base_toplevels': base_top, 'permission_events': all_perm,
            'notification_shown_events': notif_shown, 'launch_attempts': launches, 'screenshot': shot.split('docs/architecture/')[-1]}


with S.Session('l6') as s:
    plain = run(s, 'no-devices', {})
    time.sleep(1.0)
    mock = run(s, 'mock-capture', {'SPIKE_MOCK_CAPTURE': '1'})

g.data['no_devices'] = plain
g.data['mock_capture'] = mock


def res(d, name):
    return next((r for r in d['rows'] if r['test'] == name), {}).get('result', '')


def types(d):
    return sorted({e['type'] for e in d['permission_events']})


for label, d in (('no devices', plain), ('mock capture', mock)):
    g.check(f'[{label}] every permission request the engine reported was denied explicitly by the handler',
            d['permission_events'] and all(e['decision'] == 'deny' for e in d['permission_events']),
            types=types(d), count=len(d['permission_events']))
    g.check(f'[{label}] no engine UI appeared (no new visible GTK toplevel at any step; no notification shown; no launcher invoked)',
            not d['engine_ui'] and not d['notification_shown_events'] and not d['launch_attempts'],
            engine_ui=d['engine_ui'], base=[(t['type'], t['window_type']) for t in d['base_toplevels']])
    g.check(f'[{label}] geolocation: standard denied result (PositionError code 1, PERMISSION_DENIED)',
            res(d, 'geolocation').startswith('error code 1'), result=res(d, 'geolocation'))
    g.check(f'[{label}] notifications: Notification.requestPermission() resolves "denied"',
            res(d, 'notifications').startswith('requestPermission -> denied'), result=res(d, 'notifications'))

for name in ('camera', 'microphone', 'camera+microphone'):
    g.check(f'[mock capture] {name}: getUserMedia rejects with NotAllowedError after the handler denies',
            res(mock, name).startswith('rejected NotAllowedError')
            and any(r['test'] == name and any(p['type'] == 'WebKitUserMediaPermissionRequest' for p in r['permission_requests']) for r in mock['rows']),
            result=res(mock, name))
ifr = [r for r in mock['rows'] if r['test'] in ('iframe camera', 'iframe geolocation')]
g.check('[mock capture] cross-site iframe camera and geolocation requests reach the handler and are denied with the standard result',
        all(r['permission_requests'] and all(p['decision'] == 'deny' for p in r['permission_requests']) for r in ifr)
        and res(mock, 'iframe camera').startswith('rejected NotAllowedError') and res(mock, 'iframe geolocation').startswith('error code 1'),
        rows=ifr)
origins_seen = sorted({p.get('origin') for r in ifr for p in r['permission_requests']})
g.data['iframe_request_origin_information'] = {'frame_origin': s.origin_b, 'top_level_origin': s.origin_a, 'origin_available_to_handler': origins_seen}
g.note('FINDING: WebKitPermissionRequest (geolocation, user media, notification, clipboard, pointer lock, device info, media key system) has '
       'no requesting-origin accessor in WebKitGTK 2.50; the handler only knows the view URI. For the iframe requests above the handler '
       f'saw {origins_seen} (the top-level origin), not the requesting frame origin {s.origin_b}. Only '
       'WebKitWebsiteDataAccessPermissionRequest (requesting domain) and WebKitPermissionStateQuery (security origin) carry origins.')
g.note('without capture devices (container): ' + '; '.join(f"{n}: {res(plain, n)}" for n in ('camera', 'microphone', 'camera+microphone', 'display-capture')))

ALL_TYPES = ['WebKitGeolocationPermissionRequest', 'WebKitNotificationPermissionRequest', 'WebKitUserMediaPermissionRequest',
             'WebKitDeviceInfoPermissionRequest', 'WebKitPointerLockPermissionRequest', 'WebKitClipboardPermissionRequest',
             'WebKitMediaKeySystemPermissionRequest', 'WebKitWebsiteDataAccessPermissionRequest', 'WebKitInstallMissingMediaPluginsPermissionRequest']
seen = sorted(set(types(plain)) | set(types(mock)))
g.data['permission_request_types_in_webkitgtk_2_50'] = ALL_TYPES
g.data['permission_request_types_observed'] = seen
g.note(f'permission request classes in WebKitGTK 2.50 (gir): {len(ALL_TYPES)}; observed and denied: {seen}; '
       f'not triggered by any probe: {[t for t in ALL_TYPES if t not in seen]}')
unsupported = sorted({r['test'] for d in (plain, mock) for r in d['rows'] if r['result'].startswith('unsupported')})
g.data['unsupported_kinds'] = unsupported
g.note(f'unsupported in this engine build (API absent): {unsupported}')
if res(mock, 'screen-wake-lock').startswith('GRANTED'):
    g.note('FINDING: navigator.wakeLock.request("screen") is GRANTED by the engine without any permission request reaching the embedder. '
           'Screen wake lock is not in the site-permissions deny list; if it should be denied, the ScreenWakeLockAPI feature flag '
           '(webkit_settings_set_feature_enabled, 2.42) can turn the API off.')
g.note(f"navigator.permissions.query after the denials: {res(mock, 'permissions-query')} (notifications stays 'prompt' although "
       "Notification.permission is 'denied'; the adapter can answer WebKitWebView::query-permission-state, 2.40, to report 'denied').")
if res(plain, 'camera').startswith('rejected OverconstrainedError'):
    g.note('without any capture device, getUserMedia rejects with OverconstrainedError before the permission stage (no request reaches the '
           'handler); with devices present it reaches the handler and rejects with NotAllowedError.')
summary = {r['test']: {'no-devices': r['result'], 'mock-capture': res(mock, r['test']),
                       'requests': sorted({p['type'] for p in r['permission_requests']} | {p['type'] for x in mock['rows'] if x['test'] == r['test'] for p in x['permission_requests']})}
           for r in plain['rows']}
g.data['summary_table'] = summary
g.save()
