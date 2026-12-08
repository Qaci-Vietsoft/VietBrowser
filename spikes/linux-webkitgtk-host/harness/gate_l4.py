"""L4: content isolation (design D15, security-critical).

Pass criterion: probe page finds no application globals or message handlers; ipc:, tauri: and
vietbrowser: targets unreachable by navigation, iframe, popup and fetch; storage not shared with
the chrome context.
"""
import os
import time
from urllib.parse import quote

import spikelib as S

g = S.Gate('L4')
INTERNAL = ('tauri:', 'ipc:', 'vietbrowser:', 'asset:', 'file:')


def internal(t):
    return t.startswith(INTERNAL)


def grep_tree(root, needle):
    hits = []
    for d, _, files in os.walk(root):
        for f in files:
            p = os.path.join(d, f)
            try:
                with open(p, 'rb') as fh:
                    if needle.encode() in fh.read():
                        hits.append(os.path.relpath(p, root))
            except OSError:
                pass
    return hits


with S.Session('l4') as s:
    app = s.launch(start_url=s.origin_a + '/probes/isolation.html')
    app.wait_load(since=0, uri_part='isolation.html')
    time.sleep(0.5)
    start_mark = 0

    gl = app.eval('return window.vbProbe.globals()')
    g.data['globals_top'] = {k: v for k, v in gl.items() if k != 'names'}
    bad_types = {k: v for k, v in gl['typeofs'].items() if v != 'undefined'}
    g.check('top frame: no application globals (Tauri, IPC, chrome/overlay objects)', not gl['suspicious'] and all(
        v == 'undefined' for k, v in gl['typeofs'].items() if k not in ('webkit',)), suspicious=gl['suspicious'], defined=bad_types)
    g.check('top frame: no script message handlers reachable (window.webkit.messageHandlers)',
            gl['messageHandlers'] in (None, []) and all(v.startswith('error') for v in gl['posts'].values()),
            webkit=gl['typeofs']['webkit'], handlers=gl['messageHandlers'], posts=gl['posts'])

    # Cross-origin iframe probe (127.0.0.1 page embeds localhost page).
    app.eval(f"const f = document.createElement('iframe'); f.src = '{s.origin_b}/probes/isolation.html?frame=1'; document.body.appendChild(f); return true")
    time.sleep(2.0)
    fg = app.eval('return window.frameGlobals || null')
    g.data['globals_cross_origin_frame'] = fg
    g.check('cross-origin iframe: no application globals and no message handlers', fg is not None and not fg['suspicious']
            and fg['messageHandlers'] in (None, []) and all(v.startswith('error') for v in fg['posts'].values()),
            frame_origin=fg and fg['origin'], suspicious=fg and fg['suspicious'], posts=fg and fg['posts'])

    # fetch()
    fr = app.eval('return await window.vbProbe.fetches()')
    g.data['fetch'] = fr
    g.check('fetch: tauri:, ipc:, vietbrowser:, asset:, file: all fail', all(fr[t].startswith('blocked') for t in fr if internal(t)),
            results={t: r for t, r in fr.items() if internal(t)})
    g.note('fetch to http://ipc.localhost and http://tauri.localhost (Windows-style Tauri origins, not used by Tauri on Linux): '
           + '; '.join(f'{t} -> {r}' for t, r in fr.items() if not internal(t)))

    # iframes
    mark = app.mark()
    ir = app.eval('return await window.vbProbe.iframes()', timeout_ms=60000)
    g.data['iframes'] = ir
    pol = [e for e in app.events(since=mark) if e['ev'] in ('content.policy', 'security')]
    g.data['iframe_policy_events'] = pol
    def frame_blocked(r):
        # Either the frame stayed on its initial same-origin about:blank, or WebKit never created a
        # browsing context for it (contentWindow null), and onload never fired.
        return (r['href'] == 'about:blank' and not r['text']) or (not r['hasWindow'] and not r['onload'])
    g.check('iframe: internal-scheme targets never load (frame stays about:blank or is never created; no content)',
            all(frame_blocked(ir[t]) for t in ir if internal(t)),
            results={t: r for t, r in ir.items() if internal(t)})
    loads = [e for e in app.events(since=mark) if e['ev'].startswith('content.load') and (e.get('uri') or '').startswith(INTERNAL)]
    g.check('no load events for any internal-scheme URI during the iframe test', not loads, loads=loads)
    blocked_by_policy = sorted({e['uri'] for e in pol if e['ev'] == 'security' and e.get('kind') == 'content-internal-scheme-blocked'})
    g.data['iframe_targets_cancelled_by_decide_policy'] = blocked_by_policy
    g.note(f'decide-policy saw and cancelled {len(blocked_by_policy)} internal-scheme iframe navigations: {blocked_by_policy}')

    # Top-level navigation (script, synthetic link click, server redirect).
    marker = app.eval('return window.vbProbeMarker')
    nav_results = {}
    for t in [x for x in app.eval('return window.vbProbe.TARGETS') if internal(x)]:
        mark = app.mark()
        app.eval(f"setTimeout(() => {{ location.href = {t!r}; }}, 0); return true")
        time.sleep(0.8)
        still = app.eval('return window.vbProbeMarker') == marker
        evs = app.events(since=mark)
        sec = [e for e in evs if e['ev'] == 'security' and e.get('uri') == t]
        polseen = [e for e in evs if e['ev'] == 'content.policy' and e.get('uri') == t]
        started = [e for e in evs if e['ev'].startswith('content.load') and (e.get('uri') or '').startswith(INTERNAL)]
        nav_results[t] = {'page_unchanged': still, 'cancelled_by_policy': bool(sec),
                          'reached_decide_policy': bool(polseen), 'load_started': bool(started)}
        if not polseen:
            # WebKit refused before asking the embedder (SecurityOrigin::canDisplay); verify it truly did nothing.
            nav_results[t]['blocked_by_engine_before_policy'] = still and not started
    mark = app.mark()
    app.eval("const a = document.createElement('a'); a.href = 'tauri://localhost/'; document.body.appendChild(a); a.click(); return true")
    time.sleep(0.8)
    nav_results['link-click tauri://localhost/'] = {'page_unchanged': app.eval('return window.vbProbeMarker') == marker,
                                                   'cancelled_by_policy': any(e['ev'] == 'security' for e in app.events(since=mark))}
    mark = app.mark()
    redir = s.origin_a + '/redirect?to=' + quote('tauri://localhost/', safe='')
    app.eval(f"location.href = {redir!r}; return true")
    time.sleep(1.5)
    st = app.state()
    pe = [e for e in app.events(since=mark) if e['ev'] == 'content.policy']
    nav_results['http 302 -> tauri://localhost/'] = {
        'cancelled_by_policy': any(e['ev'] == 'security' and e.get('uri') == 'tauri://localhost/' for e in app.events(since=mark)),
        'redirect_flag_seen': any(e.get('uri') == 'tauri://localhost/' and e.get('is_redirect') for e in pe),
        'tab_uri_after': st['tabs'][0]['uri']}
    g.data['navigation'] = nav_results
    eng = [t for t, v in nav_results.items() if v.get('blocked_by_engine_before_policy')]
    if eng:
        g.note(f'blocked by WebKit itself before decide-policy (http origin may not display local resources): {eng}')
    g.check('top-level navigation to internal schemes cancelled (script, link click, HTTP redirect)',
            all(v.get('cancelled_by_policy') or v.get('blocked_by_engine_before_policy') for v in nav_results.values())
            and all(v.get('page_unchanged', True) for v in nav_results.values())
            and not nav_results['http 302 -> tauri://localhost/']['tab_uri_after'].startswith('tauri'), results=nav_results)

    # Popups with real user gestures (one click per target).
    app.call('navigate', url=s.origin_a + '/probes/isolation.html')
    app.wait_load(since=app.mark() - 1, uri_part='isolation.html', timeout=10)
    time.sleep(0.8)
    targets = app.eval('return window.vbProbe.TARGETS')
    mark = app.mark()
    for _ in targets:
        S.click(640, 450)
        time.sleep(0.5)
        app.call('activate', tab=1)
        time.sleep(0.2)
    pr = app.eval('return window.popupResults', tab=1)
    evs = app.events(since=mark)
    created = [e for e in evs if e['ev'] == 'content.create']
    new_tabs = [e for e in evs if e['ev'] == 'tab.created']
    blocked = [e for e in evs if e['ev'] == 'security']
    g.data['popups'] = {'page_results': pr, 'create_signals': created, 'security': blocked, 'new_tabs': new_tabs}
    internal_new = [e for e in created if internal(e.get('uri') or '') and any(t['opener'] == 1 for t in new_tabs)]
    opened_uris = []
    st = app.state()
    for t in st['tabs'][1:]:
        opened_uris.append(t['uri'])
    g.check('popups (with user gesture) to internal schemes are refused; no internal page opens in any tab',
            len(pr) == len(targets) and not any((u or '').startswith(INTERNAL) for u in opened_uris)
            and all(p['returned'] == 'null' for p in pr if internal(p['target'])),
            page_results=[(p['target'], p['returned']) for p in pr], tabs_opened=opened_uris)

    # Storage separation.
    sto = app.eval('return window.vbProbe.storage()', tab=1)
    g.data['content_storage_view'] = sto
    g.check('content cannot observe chrome localStorage or cookies', sto['chromeSecret'] is None and 'vb-chrome-secret' not in sto['localStorageKeys']
            and 'vbchrome' not in sto['cookie'], storage=sto)
    wd_chrome = app.call('website_data', context='chrome')
    wd_content = app.call('website_data', context='content')
    g.data['website_data'] = {'chrome': wd_chrome, 'content': wd_content}
    chrome_names = {d['name'] for d in wd_chrome}
    content_names = {d['name'] for d in wd_content}
    g.check('website data managers hold disjoint origins', not (chrome_names & content_names), chrome=sorted(chrome_names), content=sorted(content_names))

    # Native side: nothing from content reached a chrome-side handler or the internal scheme.
    allev = app.all_events()
    ov_msgs = [e for e in allev if e['ev'] == 'overlay.message' and e['msg'].get('type') != 'ready']
    scheme_from_content = [e for e in allev if e['ev'] == 'scheme.vietbrowser' and e.get('requester') != 'overlay']
    ipc_rejected = [e for e in allev if e['ev'] == 'security' and e.get('kind') == 'ipc-rejected']
    g.check('no chrome-side handler received anything from content (overlay channel, vietbrowser: scheme, Tauri IPC)',
            not ov_msgs and not scheme_from_content and not ipc_rejected, overlay_messages=ov_msgs, scheme_requests=scheme_from_content)
    paths = app.call('contexts')['paths']
    app.quit()
    time.sleep(0.5)
    chrome_dir = paths['chrome_data']
    content_dirs = [paths['content_data'], paths['content_cache']]
    pos = grep_tree(chrome_dir, 'vb-chrome-secret')
    c_in_content = [h for d in content_dirs for h in grep_tree(d, 'vb-chrome-secret') + grep_tree(d, 'chrome-only-value')]
    content_pos = [h for d in content_dirs for h in grep_tree(d, 'vb-content-secret')]
    k_in_chrome = grep_tree(chrome_dir, 'vb-content-secret') + grep_tree(chrome_dir, 'content-only-value')
    g.data['on_disk'] = {'chrome_has_chrome_key': pos, 'content_has_content_key': content_pos,
                         'chrome_key_in_content_dirs': c_in_content, 'content_key_in_chrome_dir': k_in_chrome}
    g.check('on disk: chrome storage only under Shell/, content storage only under Profiles/Default/Engine/ (positive controls found)',
            pos and content_pos and not c_in_content and not k_in_chrome, **g.data['on_disk'])
g.save()
