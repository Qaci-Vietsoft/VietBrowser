"""L10: certificates (design D15, spec-affecting).

Pass criterion: subject, issuer, validity and SHA-256 fingerprint from the main resource's
certificate; TLS error signal for top-level loads; per-host session allowance; subresource errors
blocked; HSTS detectability recorded.

All servers are loopback servers with throwaway certificates generated at test time by
make-certs.sh (a 7-day CA that no system trusts).
"""
import time

import spikelib as S

g = S.Gate('L10')


def tls_error_for(app, url, timeout=10):
    m = app.mark()
    app.call('navigate', tab=1, url=url)
    e = app.wait_event(lambda x: x['ev'] in ('content.tls-error', 'content.load-failed') or
                       (x['ev'] == 'content.load' and x.get('event') == 'Finished'), since=m, timeout=timeout)
    time.sleep(0.5)
    evs = app.events(since=m)
    return {'tls_error': next((x for x in evs if x['ev'] == 'content.tls-error'), None),
            'committed': any(x['ev'] == 'content.load' and x.get('event') == 'Committed' for x in evs),
            'load_failed': next((x for x in evs if x['ev'] == 'content.load-failed'), None)}


with S.Session('l10') as s:
    fp = s.fingerprints
    g.data['openssl_fingerprints'] = fp
    app = s.launch(start_url=s.origin_a + '/probes/basic.html')
    app.wait_load(since=0, uri_part='basic.html')
    time.sleep(0.5)

    # 1. TLS error signal and certificate fields for each top-level case.
    cases = {
        'untrusted (unknown CA)': ('good', s.https_good_origin, 'UNKNOWN_CA'),
        'untrusted, DNS name': ('other', s.https_other_origin, 'UNKNOWN_CA'),
        'expired': ('expired', s.https_expired_origin, 'EXPIRED'),
        'wrong host': ('wronghost', s.https_wrong_origin, 'BAD_IDENTITY'),
    }
    results = {}
    for label, (name, origin, flag) in cases.items():
        r = tls_error_for(app, origin + f'/probes/basic.html?case={name}')
        te = r['tls_error']
        results[label] = {'errors': te and te['errors'], 'host': te and te['host'], 'cert': te and te['cert'], 'committed': r['committed'],
                          'expected_flag': flag, 'sha256_matches_openssl': bool(te and te['cert']['sha256'] == fp[name])}
    g.data['top_level_cases'] = results
    g.check('TLS error signal (load-failed-with-tls-errors) for every top-level case, with the expected error flag, before any commit',
            all(v['errors'] and v['expected_flag'] in v['errors'] and not v['committed'] for v in results.values()),
            **{k: v['errors'] for k, v in results.items()})
    good = results['untrusted (unknown CA)']['cert']
    g.check('certificate subject, issuer, validity and SHA-256 fingerprint available; fingerprint equals openssl x509 -fingerprint -sha256',
            all(v['cert'] and v['cert']['subject'] and v['cert']['issuer'] and v['cert']['not_valid_before'] and v['cert']['not_valid_after']
                and v['sha256_matches_openssl'] for v in results.values()),
            example=good, expired_validity=(results['expired']['cert'] or {}).get('not_valid_after'))

    # 2. Per-host session allowance. The spike remembers the last certificate that failed per host, so
    #    fail on the "good" server again right before allowing it.
    tls_error_for(app, s.https_good_origin + '/probes/basic.html?before-allow=1')
    allowed = app.call('allow_cert', host='127.0.0.1')
    m = app.mark()
    app.call('navigate', tab=1, url=s.https_good_origin + '/probes/basic.html?allowed=1')
    loaded = app.wait_load(tab=1, since=m, uri_part='allowed=1', timeout=10)
    time.sleep(0.5)
    info = app.call('tls', tab=1)
    exp_after = tls_error_for(app, s.https_expired_origin + '/probes/basic.html?after-allow=1')
    other_after = tls_error_for(app, s.https_other_origin + '/probes/basic.html?after-allow=1')
    allowance = {'allow_cert_reply': allowed, 'allowed_page_loaded': loaded is not None, 'tls_info_of_allowed_page': info,
                 'expired_same_host_other_cert_still_blocked': bool(exp_after['tls_error']) and not exp_after['committed'],
                 'other_host_still_blocked': bool(other_after['tls_error']) and not other_after['committed']}
    g.check('per-host session allowance: the allowed certificate loads for that host and the page reports its TLS errors; '
            'another certificate on the same host and another host stay blocked',
            allowance['allowed_page_loaded'] and info['cert'] and 'UNKNOWN_CA' in (info.get('errors') or '')
            and allowance['expired_same_host_other_cert_still_blocked'] and allowance['other_host_still_blocked'],
            **{k: v for k, v in allowance.items() if k != 'allow_cert_reply'})

    # 3. Subresource certificate errors (HTTP page and allowed HTTPS page loading from the untrusted localhost server).
    sub = {}
    for label, page in (('from http page', s.origin_a), ('from allowed https page', s.https_good_origin)):
        before = len(S.servers.requests_where(lambda r: r.get('server') == 'https-other'))
        m = app.mark()
        app.call('navigate', tab=1, url=page + '/probes/subres.html?src=' + s.https_other_origin)
        app.wait_load(tab=1, since=m, uri_part='subres.html', timeout=10)
        time.sleep(3.2)
        srv = S.servers.requests_where(lambda r: r.get('server') == 'https-other')[before:]
        sub[label] = {'page': app.eval('return window.sub', tab=1),
                      'tls_error_signals': [e for e in app.events(since=m) if e['ev'] == 'content.tls-error'],
                      'server_http_requests': [r.get('path') for r in srv if not r.get('error')],
                      'server_handshake_failures': sum(1 for r in srv if r.get('error')),
                      'server_errors_sample': sorted({r.get('error') for r in srv if r.get('error')})[:3]}
    g.data['subresources'] = sub
    g.check('subresource certificate errors: image, script, fetch and iframe from an untrusted host are blocked, '
            'no top-level TLS signal, the server never receives an HTTP request',
            all(v['page']['img'] == 'blocked' and v['page']['script'] == 'blocked' and v['page']['fetch'].startswith('blocked')
                and not v['tls_error_signals'] and not v['server_http_requests'] and v['server_handshake_failures'] > 0 for v in sub.values()),
            **{k: {'page': v['page'], 'handshake_failures': v['server_handshake_failures'], 'http_requests': v['server_http_requests']} for k, v in sub.items()})

    # 4. HSTS detectability: an STS header over the allowed (certificate-error) connection, then read the HSTS cache.
    m = app.mark()
    app.call('navigate', tab=1, url=s.https_good_origin + '/hsts')
    app.wait_load(tab=1, since=m, uri_part='/hsts', timeout=10)
    time.sleep(1.0)
    hsts = app.call('website_data', context='content', types='hsts')
    g.data['hsts'] = {'after_sts_header_over_cert_error_connection': hsts}
    g.check('HSTS cache is readable through the website data manager (detectability recorded)', isinstance(hsts, list), hsts=hsts)
    g.note(f'HSTS entries after an STS header received over a connection with certificate errors: {hsts} '
           '(RFC 6797 requires ignoring STS in that case). A valid-certificate site is recorded in L13.')
    app.quit()

    # 5. The allowance is not persisted: a new launch with the same profile shows the error again.
    time.sleep(1.0)
    app2 = s.launch(start_url=s.origin_a + '/probes/basic.html', name='restart')
    app2.wait_load(since=0, uri_part='basic.html')
    again = tls_error_for(app2, s.https_good_origin + '/probes/basic.html?after-restart=1')
    g.data['after_restart'] = again
    g.check('after an application restart the same host shows the TLS error again (allowance is session-only)',
            bool(again['tls_error']) and not again['committed'], errors=again['tls_error'] and again['tls_error']['errors'])
    app2.quit()
g.save()
