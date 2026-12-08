"""L13: Google sign-in (design D15, informational).

Only the sign-in page is loaded, once, in the content context with the engine's default user agent
(no spoofing). Nothing is typed or clicked: no identifier, e-mail or credential is entered. The full
sign-in outcome needs the owner's account and is recorded as not run (manual).
"""
import re
import time

import spikelib as S

g = S.Gate('L13')
URL = 'https://accounts.google.com/'
BLOCK_PATTERNS = [r'may not be secure', r'không an toàn', r"Couldn.t sign you in", r'Không thể đăng nhập', r'browser.*not supported',
                  r'trình duyệt.*không được hỗ trợ', r'unsupported browser', r'Try using a different browser', r'Hãy thử dùng một trình duyệt khác']

with S.Session('l13', certs=False) as s:
    app = s.launch(start_url='about:blank')
    time.sleep(0.5)
    ua = app.call('settings', tab=1)['content'].get('user-agent')
    m = app.mark()
    t0 = time.time()
    app.call('navigate', tab=1, url=URL)
    done = app.wait_event(lambda e: (e['ev'] == 'content.load' and e.get('event') == 'Finished') or e['ev'] in ('content.load-failed', 'content.tls-error'),
                          since=m, timeout=45)
    time.sleep(4.0)  # let the sign-in page render
    evs = app.events(since=m)
    failed = [e for e in evs if e['ev'] in ('content.load-failed', 'content.tls-error')]
    st = next(t for t in app.state()['tabs'] if t['id'] == 1)
    # load_ms: navigate -> after the fixed 4 s render wait above (not the load time itself).
    info = {'requested': URL, 'user_agent': ua, 'load_ms': round((time.time() - t0) * 1000), 'final_uri_origin_and_path': None,
            'title': st['title'], 'failures': failed}
    if st['uri']:
        info['final_uri_origin_and_path'] = st['uri'].split('?')[0]
    text = ''
    try:
        text = app.eval('return document.body ? document.body.innerText.slice(0, 3000) : ""', tab=1) or ''
    except Exception as e:  # noqa: BLE001
        info['text_error'] = str(e)
    info['identifier_field_present'] = app.eval("return !!document.querySelector('input[type=email], input#identifierId')", tab=1) if not failed else False
    info['blocked_message_matches'] = [p for p in BLOCK_PATTERNS if re.search(p, text, re.I)]
    info['visible_text_excerpt'] = text[:600]
    info['tls'] = app.call('tls', tab=1)
    if '?' in (info['tls'].get('uri') or ''):
        # The sign-in URL carries flow parameters and a flow token: keep them out of the evidence.
        info['tls']['uri'] = info['tls']['uri'].split('?')[0] + '?<query redacted>'
    shot = s.screenshot(S.evidence_path('L13', 'google-signin-page.png'), crop=(0, 0, 1280, 800))
    hsts = app.call('website_data', context='content', types='hsts')
    info['hsts_cache_after_load'] = hsts
    app.quit()

g.data['page_load'] = info
g.check('Google sign-in page loads and renders in the content context with the default user agent',
        done is not None and not failed and info['identifier_field_present'], title=info['title'], final=info['final_uri_origin_and_path'],
        identifier_field=info['identifier_field_present'], tls_errors=info['tls'].get('errors'))
g.note(f"blocked-browser messages before identifier entry: {info['blocked_message_matches'] or 'none'}")
g.note('full sign-in outcome: NOT RUN - needs the owner\'s account (manual). No identifier, e-mail or credential was entered.')
g.note(f"HSTS detectability with a valid-certificate site (L10): HSTS cache after the load lists {[d['name'] for d in hsts]}")
g.save()
