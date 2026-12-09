"""L2: content hosting in the Tauri window (design D15).

Pass criterion: raw WebKitWebView in a separate context sized to the content rectangle; resize;
scale 1 and 2; focus moves in and out; Ctrl+T and Ctrl+L handled while the page captures all keys.
Input is real X input (XTest through AT-SPI), not script-generated events.
"""
import os
import time

import spikelib as S

TOOLBAR = (0x37, 0x47, 0x4f)
MAGENTA = (0xff, 0x00, 0xff)
PAGE_BLUE = (0x15, 0x65, 0xc0)
g = S.Gate('L2')


def magenta_in(png, rect, scale=1, step=40):
    x0, y0, w, h = [v * scale for v in rect]
    bad = []
    for x in list(range(x0 + 6 * scale, x0 + w - 6 * scale, step)) + [x0 + 1, x0 + w - 2]:
        for y in list(range(y0 + 6 * scale, y0 + h - 6 * scale, step)) + [y0 + 1, y0 + h - 2]:
            if S.color_close(S.pixel(png, x, y), MAGENTA, 10):
                bad.append((x, y))
    return bad


def geometry(app, s, name, expect_w, expect_h, top=84, scale=1):
    st = app.state()
    tab = [t for t in st['tabs'] if t['id'] == st['active']][0]
    r = tab['rect']
    inner = app.eval('return [innerWidth, innerHeight, devicePixelRatio]', tab=tab['id'])
    png = s.screenshot(S.evidence_path('L2', f'{name}.png'), crop=(0, 0, expect_w * scale, (expect_h) * scale))
    bad = magenta_in(png, (0, top, expect_w, expect_h - top), scale)
    tb = S.pixel(png, 300 * scale, 2 * scale)
    ok = (r == {'x': 0, 'y': top, 'width': expect_w, 'height': expect_h - top} and inner[:2] == [expect_w, expect_h - top]
          and inner[2] == scale and not bad and S.color_close(tb, TOOLBAR))
    g.check(f'{name}: content view fills the content rectangle exactly', ok, widget_rect=r, page_inner=inner,
            window=st['window'], magenta_gaps=bad[:5], toolbar_pixel=tb, screenshot=os.path.basename(png))
    return st


with S.Session('l2') as s:
    app = s.launch(start_url=s.origin_a + '/probes/keys.html')
    app.wait_load(since=0, uri_part='keys.html')
    time.sleep(0.5)
    ctx = app.call('contexts')
    g.data['contexts'] = ctx
    g.check('content views use a separate WebKitWebContext', ctx['same_context'] is False and ctx['tabs_in_content_context']
            and not ctx['content']['is_default_context'] and not ctx['chrome']['is_default_context'])
    g.check('separate website data directories (chrome Shell/ vs content Profiles/Default/Engine/)',
            ctx['content']['base_data_directory'] != ctx['chrome']['base_data_directory']
            and ctx['content']['base_data_directory'].endswith('Profiles/Default/Engine')
            and ctx['chrome']['base_data_directory'].endswith('Shell'),
            chrome=ctx['chrome']['base_data_directory'], content=ctx['content']['base_data_directory'],
            content_cache=ctx['content']['base_cache_directory'])
    st = app.state()
    g.check('content views get a fresh user content manager each (no handlers)', st['content_user_content_managers'] == len(st['tabs']))

    geometry(app, s, 'scale1-1280x800', 1280, 800)
    app.call('resize', width=1000, height=700)
    time.sleep(1.0)
    geometry(app, s, 'scale1-resized-1000x700', 1000, 700)
    app.call('resize', width=1400, height=900)
    time.sleep(1.0)
    st = geometry(app, s, 'scale1-resized-1400x900', 1400, 900)
    app.call('resize', width=1280, height=800)
    time.sleep(1.0)

    # Focus in and out with real clicks and keys.
    ob = app.chrome_eval('const r = document.getElementById("omnibox").getBoundingClientRect(); return [r.left + 40, r.top + r.height / 2]')
    S.click(*ob)
    time.sleep(0.4)
    st = app.state()
    active_el = app.chrome_eval('return document.activeElement && document.activeElement.id')
    g.check('click on omnibox: GTK focus in chrome view, omnibox focused', st['focus'] == 'chrome' and active_el == 'omnibox', focus=st['focus'], active=active_el)
    S.click(640, 450)
    time.sleep(0.4)
    st = app.state()
    has_focus = app.eval('return document.hasFocus()')
    g.check('click in content: GTK focus moves into the content view', st['focus'] == 'content:1' and has_focus is True, focus=st['focus'], page_has_focus=has_focus)
    app.eval('window.keyLog.length = 0; return true')
    S.type_keys('ab')
    time.sleep(0.4)
    log = app.eval('return window.keyLog')
    g.check('page receives and captures ordinary keys', [k['key'] for k in log if k['type'] == 'keydown'] == ['a', 'b'], keys=[(k['type'], k['key']) for k in log])

    mark = app.mark()
    app.eval('window.keyLog.length = 0; return true')
    S.combo('Control_L', 'l')
    time.sleep(0.6)
    ev = [e for e in app.events(since=mark) if e['ev'] == 'shortcut']
    st = app.state()
    sel = app.chrome_eval('const o = document.getElementById("omnibox"); return [document.activeElement.id, o.selectionStart, o.selectionEnd, o.value.length]')
    log = app.eval('return window.keyLog', tab=1)
    page_saw_l = [k for k in log if k['key'].lower() == 'l']
    g.check('Ctrl+L while the page captures all keys: omnibox focused with text selected',
            ev and ev[0]['action'] == 'focus-omnibox' and ev[0]['focus_before'] == 'content:1' and st['focus'] == 'chrome'
            and sel[0] == 'omnibox' and sel[1] == 0 and sel[2] == sel[3] and sel[3] > 0,
            shortcut_events=ev, focus_after=st['focus'], omnibox=sel)
    g.check('page never saw the Ctrl+L key', not page_saw_l, page_keys=[(k['type'], k['key'], k['ctrl']) for k in log])

    S.click(640, 450)
    time.sleep(0.4)
    app.eval('window.keyLog.length = 0; return true', tab=1)
    mark = app.mark()
    S.combo('Control_L', 't')
    time.sleep(1.0)
    ev = [e for e in app.events(since=mark) if e['ev'] == 'shortcut']
    st = app.state()
    log = app.eval('return window.keyLog', tab=1)
    g.check('Ctrl+T while the page captures all keys: new tab opened and active',
            ev and ev[0]['action'] == 'new-tab' and ev[0]['focus_before'] == 'content:1' and len(st['tabs']) == 2 and st['active'] == 2,
            shortcut_events=ev, tabs=len(st['tabs']), active=st['active'], focus_after=st['focus'])
    g.check('page never saw the Ctrl+T key', not [k for k in log if k['key'].lower() == 't'], page_keys=[(k['type'], k['key']) for k in log])
    s.screenshot(S.evidence_path('L2', 'after-ctrl-t.png'), crop=(0, 0, 1280, 800))

    # F6 cycles between chrome and content (accessibility spec; informational for L2).
    app.call('activate', tab=1)
    time.sleep(0.3)
    S.click(*ob)
    time.sleep(0.3)
    S.key_tap('F6')
    time.sleep(0.4)
    f1 = app.state()['focus']
    S.key_tap('F6')
    time.sleep(0.4)
    f2 = app.state()['focus']
    g.data['f6_cycle'] = [f1, f2]
    g.note(f'F6 from the omnibox moved focus to {f1}, then back to {f2} (informational).')
    app.quit()

# Scale 2 (GDK_SCALE=2, X11 integer scaling) in a larger Xvfb screen.
with S.Session('l2-scale2', screen='2600x1700x24', certs=False) as s:
    app = s.launch(start_url=s.origin_a + '/probes/keys.html', env={'GDK_SCALE': '2'})
    app.wait_load(since=0, uri_part='keys.html')
    time.sleep(0.8)
    chrome_dpr = app.chrome_eval('return devicePixelRatio')
    st = geometry(app, s, 'scale2-1280x800', 1280, 800, scale=2)
    g.check('scale 2: window scale factor 2, chrome and content devicePixelRatio 2',
            st['window']['scale'] == 2 and chrome_dpr == 2, window=st['window'], chrome_dpr=chrome_dpr)
    # Downscale the large evidence image to keep the repository small.
    p = S.evidence_path('L2', 'scale2-1280x800.png')
    os.system(f'convert {p} -resize 50% -strip -define png:compression-level=9 {p}')
    app.call('resize', width=1000, height=700)
    time.sleep(1.0)
    geometry(app, s, 'scale2-resized-1000x700', 1000, 700, scale=2)
    p = S.evidence_path('L2', 'scale2-resized-1000x700.png')
    os.system(f'convert {p} -resize 50% -strip -define png:compression-level=9 {p}')
    app.quit()
g.save()
