"""L7: new windows (design D15, architecture-critical).

Pass criterion: a new-window request yields a related view shown as a tab; opener postMessage works;
the user-gesture flag is available.
"""
import time

import spikelib as S

g = S.Gate('L7')
BTN = (640, 350)
SETTINGS_KEYS = ['enable-developer-extras', 'enable-write-console-messages-to-stdout', 'allow-file-access-from-file-urls',
                 'allow-universal-access-from-file-urls', 'javascript-can-open-windows-automatically', 'enable-media-stream',
                 'allow-modal-dialogs', 'enable-fullscreen', 'enable-back-forward-navigation-gestures']


def wait_for(fn, timeout=8.0, step=0.2):
    end = time.time() + timeout
    v = fn()
    while not v and time.time() < end:
        time.sleep(step)
        v = fn()
    return v


def popup_step(app, tag):
    app.call('activate', tab=1)
    time.sleep(0.4)
    m = app.mark()
    S.click(*BTN)
    created = app.wait_event(lambda e: e['ev'] == 'tab.created', since=m, timeout=8)
    tab = created and created['tab']
    if tab:
        app.wait_event(lambda e: e['ev'] == 'content.load' and e.get('tab') == tab and e.get('event') == 'Finished', since=m, timeout=10)
    time.sleep(1.0)
    evs = app.events(since=m)
    st = app.state()
    return {
        'tag': tag, 'tab': tab,
        'create': next((e for e in evs if e['ev'] == 'content.create'), None),
        'tab_created': created,
        'ready_to_show': any(e['ev'] == 'content.ready-to-show' and e.get('tab') == tab for e in evs),
        'active_after': st['active'],
        'tab_uri': next((t['uri'] for t in st['tabs'] if t['id'] == tab), None),
        'opener_results': app.eval('return window.openResults', tab=1),
    }


with S.Session('l7') as s:
    base = f"{s.origin_a}/probes/popup.html?a={s.origin_a}&b={s.origin_b}"
    app = s.launch(start_url=base)
    app.wait_load(since=0, uri_part='popup.html')
    time.sleep(1.0)
    steps = {}
    for tag in ('same-origin', 'cross-origin', 'noopener', 'target-blank-link'):
        steps[tag] = popup_step(app, tag)
        r = steps[tag]
        if r['tab']:
            r['child'] = app.eval('return {hasOpener: window.hasOpener, gotFromOpener: window.gotFromOpener, origin: location.origin}', tab=r['tab'])
        print(f"  {tag}: tab={r['tab']} gesture={r['create'] and r['create']['user_gesture']} child={r.get('child')}", flush=True)
    msgs = app.eval('return window.messages', tab=1)
    g.data['steps'] = steps
    g.data['opener_messages'] = msgs

    so, co = steps['same-origin'], steps['cross-origin']
    g.check('new-window request (window.open after a click) yields a related view in the content context, shown and activated as a tab',
            all(r['tab'] and r['tab_created']['opener'] == 1 and r['tab_created']['content_context'] and r['ready_to_show'] and r['active_after'] == r['tab']
                for r in (so, co)),
            same_origin={k: so[k] for k in ('tab', 'ready_to_show', 'active_after', 'tab_uri')},
            cross_origin={k: co[k] for k in ('tab', 'ready_to_show', 'active_after', 'tab_uri')})

    def got(tag, kind):
        return [m for m in msgs if m['data'].get('kind') == kind and (m['data'].get('tag') == tag or kind == 'child-ack')]
    so_ok = so.get('child', {}).get('hasOpener') and so['child'].get('gotFromOpener') and got('same-origin', 'child-hello')
    co_ok = (co.get('child', {}).get('hasOpener') and co['child'].get('gotFromOpener') and co['child']['gotFromOpener']['origin'] == s.origin_a
             and any(m['origin'] == s.origin_b and m['data'].get('tag') == 'cross-origin' for m in msgs))
    g.check('opener postMessage works both ways, same-origin and cross-origin (OAuth pattern with explicit target origins)',
            bool(so_ok and co_ok), same_origin_child=so.get('child'), cross_origin_child=co.get('child'),
            opener_received=[(m['origin'], m['data'].get('kind'), m['data'].get('tag')) for m in msgs])
    g.check('user-gesture flag is true on click-initiated new-window requests',
            all(r['create'] and r['create']['user_gesture'] is True for r in steps.values() if r['create']),
            flags={t: r['create'] and r['create']['user_gesture'] for t, r in steps.items()})

    # Settings parity: a related view must not fall back to engine defaults.
    st = {t: app.call('settings', tab=t)['content'] for t in [1] + [r['tab'] for r in steps.values() if r['tab']]}
    diff = {t: {k: (st[1].get(k), v.get(k)) for k in SETTINGS_KEYS if v.get(k) != st[1].get(k)} for t, v in st.items() if t != 1}
    g.data['popup_settings_vs_opener'] = diff
    g.check('popup views carry the content settings of the opener (no engine-default settings)', not any(diff.values()), differences=diff)

    nr = steps['noopener']
    lk = steps['target-blank-link']
    g.data['noopener'] = {'noopener_feature': nr.get('child'), 'target_blank_link': lk.get('child')}
    g.note(f"noopener: create signal emitted={bool(nr['create'])}, tab={nr['tab']}, child window.opener present={nr.get('child', {}).get('hasOpener')}; "
           f"target=_blank link: create={bool(lk['create'])}, child window.opener present={lk.get('child', {}).get('hasOpener')}")

    # window.close() from a script-opened child closes its tab.
    app.call('activate', tab=so['tab'])
    time.sleep(0.4)
    m = app.mark()
    S.click(*BTN)
    closed = app.wait_event(lambda e: e['ev'] == 'tab.closed' and e.get('tab') == so['tab'], since=m, timeout=6)
    g.check('window.close() in a script-opened child emits close and the tab is removed',
            closed is not None, close_request=any(e['ev'] == 'content.close-request' for e in app.events(since=m)))

    # Scripted window.open without a user gesture (from the load event) under the default settings.
    m = app.mark()
    app.call('navigate', tab=1, url=base + '&auto=load')
    app.wait_load(tab=1, since=m, uri_part='auto=load')
    time.sleep(2.0)
    auto = app.eval('return window.autoResult', tab=1)
    evs = app.events(since=m)
    g.data['no_gesture_default'] = {'window_open_returned': auto, 'create_events': [e for e in evs if e['ev'] == 'content.create'],
                                    'tabs_created': [e for e in evs if e['ev'] == 'tab.created']}
    g.check('without a user gesture and with javascript-can-open-windows-automatically=false, window.open returns null and no tab opens',
            auto == 'null' and not g.data['no_gesture_default']['tabs_created'], window_open_returned=auto)
    app.quit()

    # Same page with javascript-can-open-windows-automatically=true: the create signal carries user_gesture=false.
    time.sleep(1.0)
    app2 = s.launch(start_url=base + '&auto=load', env={'SPIKE_JS_OPEN_WINDOWS': '1'}, name='js-open-windows')
    app2.wait_load(since=0, uri_part='auto=load')
    created = app2.wait_event(lambda e: e['ev'] == 'content.create', since=0, timeout=8)
    time.sleep(1.5)
    tab2 = next((e['tab'] for e in app2.all_events() if e['ev'] == 'tab.created' and e.get('opener') == 1), None)
    child2 = app2.eval('return {hasOpener: window.hasOpener, gotFromOpener: window.gotFromOpener}', tab=tab2) if tab2 else None
    g.data['no_gesture_allowed'] = {'create': created, 'tab': tab2, 'child': child2, 'window_open_returned': app2.eval('return window.autoResult', tab=1)}
    g.check('user-gesture flag is false for a load-initiated window.open (javascript-can-open-windows-automatically=true)',
            created is not None and created['user_gesture'] is False, create=created, child=child2)
    app2.quit()
g.save()
