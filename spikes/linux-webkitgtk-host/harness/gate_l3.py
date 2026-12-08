"""L3: overlays above content (design D15).

Pass criterion: overlay view placement, focus and dismissal; Vietnamese IBus composition in an
overlay-backed omnibox; AT-SPI exposes overlay item names (read by this script).

Session A (GTK's default input method) checks the overlay mechanics and AT-SPI; session B runs
IBus with the Unikey engine for the Telex composition.
"""
import time

import spikelib as S

OVERLAY_BG = (0xff, 0xf8, 0xe1)
PAGE_GREEN = (0x2e, 0x7d, 0x32)
LABELS = ['Gợi ý thời tiết Hà Nội', 'Trang thử nghiệm phím', 'Tin tức Việt Nam']


def overlay_state(app):
    st = app.state()
    return st, st['overlay_view']['visible'], st['overlay_view']['info']['rect']


def omnibox_rect(app):
    return app.chrome_eval('const r = document.getElementById("omnibox").getBoundingClientRect(); return [r.left, r.top, r.width, r.height]')


def clear_omnibox():
    S.combo('Control_L', 'a')
    S.key_tap('BackSpace')
    time.sleep(0.3)


def wait_overlay(app, visible, timeout=5):
    t0 = time.time()
    while time.time() - t0 < timeout:
        st, vis, r = overlay_state(app)
        if vis == visible and (not visible or r['width'] > 1):
            return st, vis, r
        time.sleep(0.1)
    return overlay_state(app)


def phase_overlay(g):
  with S.Session('l3a') as s:
    app = s.launch(start_url=s.origin_a + '/probes/basic.html', passwd_shim=True)
    g.note('The AT-SPI checks ran with a getpwuid shim preloaded into the app (the container uid has no passwd entry and '
           'the app\'s AT-SPI bridge uses libdbus, which refuses to work without one); see harness/passwd-shim.c.')
    app.wait_load(since=0)
    time.sleep(0.5)

    # Placement: typing in the omnibox opens the overlay right below it, above the content view.
    ob = omnibox_rect(app)
    S.click(ob[0] + 40, ob[1] + ob[3] / 2)
    time.sleep(0.3)
    clear_omnibox()
    S.type_keys('vn')
    st, vis, r = wait_overlay(app, True)
    time.sleep(0.5)
    exp = {'x': round(ob[0]), 'y': round(ob[1] + ob[3] + 2), 'width': round(ob[2]), 'height': 4 * 34 + 8}
    png = s.screenshot(S.evidence_path('L3', 'overlay-open.png'), crop=(0, 0, 1280, 800))
    cx, cy = r['x'] + r['width'] - 30, r['y'] + r['height'] - 6
    px_overlay = S.pixel(png, cx, cy)
    px_below = S.pixel(png, cx, r['y'] + r['height'] + 30)
    content = st['tabs'][0]['rect']
    g.check('overlay view visible at the requested rectangle below the omnibox', vis and r == exp, rect=r, expected=exp)
    g.check('overlay drawn above the content view (overlay pixels inside the content area)',
            r['y'] + r['height'] > content['y'] and S.color_close(px_overlay, OVERLAY_BG) and S.color_close(px_below, PAGE_GREEN),
            overlay_pixel=px_overlay, content_pixel_below=px_below, content_rect=content)
    items = app.call('overlay_eval', js='return window.vbOverlay.state()')
    g.data['overlay_state'] = items
    g.check('overlay rendered the suggestion items sent through the channel', items['items'][1:] == LABELS, items=items['items'])
    active = app.chrome_eval('return document.activeElement.id')
    g.check('focus stays in the omnibox while the overlay is open', st['focus'] == 'chrome' and active == 'omnibox'
            and not st['overlay_view']['info']['has_focus'], focus=st['focus'], active=active, overlay_can_focus=st['overlay_view']['can_focus'])

    # AT-SPI exposes the overlay item names (and the chrome omnibox name, and content text).
    found, apps = S.find_accessible(app.pid, lambda n: (n.get_name() or '') in LABELS)
    names = sorted({n.get_name() for n in found})
    roles = sorted({n.get_role_name() for n in found})
    g.data['atspi_apps'] = apps
    g.check('AT-SPI exposes overlay item names (read by script)', names == sorted(LABELS), names=names, roles=roles)
    omni, _ = S.find_accessible(app.pid, lambda n: (n.get_name() or '') == 'Địa chỉ và tìm kiếm')
    g.check('AT-SPI exposes the chrome omnibox name', len(omni) >= 1, roles=sorted({n.get_role_name() for n in omni}))
    heading, _ = S.find_accessible(app.pid, lambda n: n.get_role_name() == 'heading' and 'Trang cơ bản' in (n.get_name() or ''))
    g.data['content_heading_via_atspi'] = len(heading)
    g.note(f'Sandboxed content page heading found through AT-SPI: {len(heading) >= 1} (accessibility spec, informational).')

    # Keyboard selection in the overlay driven from the omnibox.
    S.key_tap('Down')
    S.key_tap('Down')
    time.sleep(0.4)
    sel = app.call('overlay_eval', js='return window.vbOverlay.state().selected')
    g.check('Down arrow in the omnibox moves the overlay selection', sel == 1, selected=sel)

    # Dismissal 1: Escape.
    mark = app.mark()
    S.key_tap('Escape')
    st, vis, _ = wait_overlay(app, False)
    hid = [e for e in app.events(since=mark) if e['ev'] == 'overlay.hidden']
    g.check('Escape dismisses the overlay', not vis and hid and hid[0]['reason'] == 'escape', events=[e['reason'] for e in hid])

    # Dismissal 2: click into the content area.
    S.type_keys('a')
    vis_before = wait_overlay(app, True)[1]
    mark = app.mark()
    S.click(900, 700)
    st, vis, _ = wait_overlay(app, False)
    time.sleep(0.3)
    st = app.state()
    hid = [e for e in app.events(since=mark) if e['ev'] == 'overlay.hidden']
    g.check('click in the content area dismisses the overlay and focuses content', vis_before and not vis and hid and st['focus'] == 'content:1',
            reasons=[e['reason'] for e in hid], focus=st['focus'])

    # Dismissal 3: Ctrl+L / focus elsewhere is covered by blur; activation by click on an item.
    S.click(ob[0] + 40, ob[1] + ob[3] / 2)
    time.sleep(0.3)
    clear_omnibox()
    S.type_keys('tt')
    st, vis, r = wait_overlay(app, True)
    mark = app.mark()
    S.click(r['x'] + 60, r['y'] + 4 + 34 * 1 + 17)
    load = app.wait_load(since=mark, uri_part='s=weather', timeout=10)
    evs = app.events(since=mark)
    msgs = [e for e in evs if e['ev'] == 'overlay.message']
    st, vis, _ = overlay_state(app)
    g.check('clicking an overlay item activates it through the overlay channel and navigates the tab',
            load is not None and msgs and msgs[0]['caller'] == 'overlay' and msgs[0]['msg']['type'] == 'activate' and not vis,
            overlay_messages=[m['msg'] for m in msgs], loaded=load and load['uri'], focus_after=st['focus'])
    s.screenshot(S.evidence_path('L3', 'after-activation.png'), crop=(0, 0, 1280, 400))
    app.quit()

def phase_ime(g):
  with S.Session('l3b', ibus=True, certs=False) as s:
    g.data['ibus_engine'] = s.ibus_engine
    g.data['gtk_im_module'] = s.im_module
    g.check('IBus daemon running with the Unikey engine (Telex is the Unikey default)', s.ibus_engine == 'Unikey', engine=s.ibus_engine, gtk_im_module=s.im_module)
    if s.im_module != 'ibus':
        g.note('ibus-gtk3 (the GTK 3 IBus input module, im-ibus.so) is not installed in the dev container, so GTK reached '
               'IBus Unikey through XIM (ibus-x11). The im-ibus path of a standard Ubuntu desktop was not exercised.')
    app = s.launch(start_url=s.origin_a + '/probes/basic.html')
    app.wait_load(since=0)
    time.sleep(0.5)
    ob = omnibox_rect(app)
    S.click(ob[0] + 40, ob[1] + ob[3] / 2)
    time.sleep(0.3)
    clear_omnibox()
    app.chrome_eval('window.vbChrome.imeLog.length = 0; window.vbChrome.keyLog.length = 0; window.vbChrome.submitted.length = 0; return true')
    S.type_keys('thowfi tieets', delay=0.08)
    time.sleep(1.0)
    value_before_enter = app.chrome_eval('return document.getElementById("omnibox").value')
    st, vis, _ = overlay_state(app)
    overlay_items = app.call('overlay_eval', js='return window.vbOverlay.state().items')
    s.screenshot(S.evidence_path('L3', 'telex-composition.png'), crop=(0, 0, 1280, 300))
    S.key_tap('Return')
    time.sleep(1.0)
    value_after_enter = app.chrome_eval('return document.getElementById("omnibox").value')
    ime = app.chrome_eval('return window.vbChrome.imeLog')
    keys = app.chrome_eval('return window.vbChrome.keyLog')
    submitted = app.chrome_eval('return window.vbChrome.submitted')
    g.data['ime_log'] = ime
    g.data['omnibox_keydown_log'] = keys
    g.data['submitted_on_enter'] = submitted
    composed = 'thời tiết'
    final_ok = value_after_enter.strip() == composed
    g.check('Telex "thowfi tieets" composes to "thời tiết" in the omnibox while the overlay is open (no dropped or duplicated characters)',
            final_ok and vis, before_enter=value_before_enter, after_enter=value_after_enter,
            overlay_visible_during_typing=vis, overlay_first_item=overlay_items[0] if overlay_items else None)
    early = [x for x in submitted if not x.get('suppressed') and x.get('value', '').strip() != composed]
    g.data['enter_submitted_before_commit'] = bool(early)
    g.note('Enter with an uncommitted Telex word: ' + (
        f'the omnibox Enter keydown arrived before the commit and submitted {early[0]["value"]!r} '
        '(isComposing=false, keyCode 13); the commit followed. Under XIM there is no preedit in the DOM, '
        'only compositionend/insertFromComposition at commit. localization#composition-not-submitted-early '
        'must be checked manually with ibus-gtk3 (M-linux).' if early else 'no early submit observed.'))
    app.quit()


S.run_phases('L3', {'overlay': phase_overlay, 'ime': phase_ime})
