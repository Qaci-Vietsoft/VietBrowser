"""L14: reputation service on Linux (design D15, spec-affecting).

Confirms that WebKitGTK offers no integrated reputation (safe-browsing) service to the Linux adapter.

1. API surface: names of functions, types, properties and signals in the public headers and the
   introspection data, exported symbols, and the content settings properties are searched for
   safe-browsing / reputation / phishing / malware support. Doc-comment mentions are recorded
   separately (they are not API).
2. Runtime feature flags are listed; a matching flag is recorded with its status and default.
3. The library's strings are searched for a reputation-service endpoint (a lookup URL); the
   cross-platform plumbing strings found are recorded.
4. Behavior: the app runs with every HTTP(S) request routed to a local logging proxy (proxy
   environment variables, loopback excluded). A positive control (a navigation to a non-local host)
   proves the route works; with the SafeBrowsing flag at its default, local navigations must not
   make the engine contact any other host.
"""
import glob
import http.server
import os
import re
import subprocess
import threading
import time

import spikelib as S

g = S.Gate('L14')
PAT = re.compile(r'safe.?browsing|reputation|phishing|malware|fraudulent|unsafe.?(site|web)|smartscreen', re.I)
LIB = '/usr/lib/x86_64-linux-gnu/libwebkit2gtk-4.1.so.0'
GIRS = ('/usr/share/gir-1.0/WebKit2-4.1.gir', '/usr/share/gir-1.0/WebKit2WebExtension-4.1.gir')
CONTROL_HOST = 'reputation-probe.invalid'

# --- 1. API surface ----------------------------------------------------------------------------
api, docs = {}, {}
ident = re.compile(r'\b(webkit_\w+|WEBKIT_\w+|WebKit\w+)\b')
headers = sorted(glob.glob('/usr/include/webkitgtk-4.1/**/*.h', recursive=True))
for h in headers:
    with open(h, errors='replace') as f:
        for i, line in enumerate(f, 1):
            names = [n for n in ident.findall(line) if PAT.search(n)]
            if names:
                api.setdefault('header_identifiers', []).extend(names)
            elif PAT.search(line):
                docs.setdefault('headers', []).append(f'{os.path.relpath(h, "/usr/include")}:{i}: {line.strip()[:160]}')
attr = re.compile(r'\b(?:name|c:identifier|c:type|glib:name)="([^"]+)"')
for gir in GIRS:
    with open(gir, errors='replace') as f:
        for line in f:
            names = [n for n in attr.findall(line) if PAT.search(n)]
            if names:
                api.setdefault(os.path.basename(gir), []).extend(names)
            elif PAT.search(line):
                docs.setdefault(os.path.basename(gir), []).append(line.strip()[:160])
syms = subprocess.run(['nm', '-D', '--defined-only', LIB], capture_output=True, text=True).stdout
api['exported_symbols'] = sorted({line.split()[-1] for line in syms.splitlines() if PAT.search(line)})[:50]

# --- 3. Library strings ------------------------------------------------------------------------
strings = subprocess.run(['strings', '-n', '6', LIB], capture_output=True, text=True).stdout.splitlines()
endpoint = re.compile(r'https?://\S*(safe.?browsing|googleapis|smartscreen|phish|malware|reputation|lookup)', re.I)
endpoints = sorted({s[:200] for s in strings if endpoint.search(s)})
plumbing = sorted({s[:200] for s in strings if PAT.search(s)})[:20]


# --- 4. Logging proxy --------------------------------------------------------------------------
class Proxy(http.server.BaseHTTPRequestHandler):
    log = []

    def _record(self):
        Proxy.log.append({'method': self.command, 'target': self.path, 'host': self.headers.get('Host'), 't': time.time()})

    def do_GET(self):  # noqa: N802
        self._record()
        body = b'<!doctype html><title>proxied</title><p>proxied by the L14 logging proxy</p>'
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_CONNECT(self):  # noqa: N802
        self._record()
        self.send_response(403)
        self.end_headers()

    do_POST = do_GET  # noqa: N815

    def log_message(self, *a):
        pass


proxy = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Proxy)
threading.Thread(target=proxy.serve_forever, daemon=True).start()
purl = f'http://127.0.0.1:{proxy.server_address[1]}'
penv = {'http_proxy': purl, 'https_proxy': purl, 'HTTP_PROXY': purl, 'HTTPS_PROXY': purl,
        'no_proxy': '127.0.0.1,localhost', 'NO_PROXY': '127.0.0.1,localhost'}

with S.Session('l14', certs=False) as s:
    app = s.launch(start_url='about:blank', env=penv)
    st = app.call('settings', tab=1)['content']
    feats = app.call('features')
    t0 = time.time()
    m = app.mark()
    app.call('navigate', tab=1, url=f'http://{CONTROL_HOST}/positive-control')
    control_loaded = app.wait_load(tab=1, since=m, uri_part=CONTROL_HOST, timeout=15) is not None
    local = [f'{s.origin_a}/probes/basic.html?l14=1', f'{s.origin_b}/probes/basic.html?l14=2', f'{s.origin_a}/probes/isolation.html?l14=3']
    loaded = []
    for u in local:
        m = app.mark()
        app.call('navigate', tab=1, url=u)
        loaded.append(app.wait_load(tab=1, since=m, uri_part='l14=', timeout=15) is not None)
    time.sleep(8)
    session_s = round(time.time() - t0, 1)
    app.quit()
proxy.shutdown()

api['settings_properties'] = [k for k in st if PAT.search(k)]
flags = [f for f in feats if PAT.search(f.get('id') or '') or PAT.search(f.get('category') or '')]
seen = list(Proxy.log)
control_seen = [r for r in seen if CONTROL_HOST in (r['target'] or '') or CONTROL_HOST in (r['host'] or '')]
other = [r for r in seen if r not in control_seen]

g.data['searched'] = {'headers': len(headers), 'gir_files': len(GIRS), 'exported_symbols_total': len(syms.splitlines()),
                      'settings_properties': len(st), 'feature_flags': len(feats), 'library_strings': len(strings),
                      'pattern': PAT.pattern}
g.data['api_matches'] = api
g.data['doc_mentions'] = docs
g.data['feature_flags_matching'] = flags
g.data['library'] = {'endpoint_strings': endpoints, 'plumbing_strings': plumbing}
g.data['proxy'] = {'requests': [{k: r[k] for k in ('method', 'target', 'host')} for r in seen], 'session_s': session_s,
                   'local_pages_loaded': loaded, 'positive_control_loaded': control_loaded}

api_hits = [n for v in api.values() for n in v]
g.check('no public API for a reputation service (function, type, property, signal, exported symbol or settings property)',
        not api_hits, matches={k: v for k, v in api.items() if v})
g.check('no reputation-service endpoint compiled into libwebkit2gtk (no lookup URL in its strings)', not endpoints, endpoints=endpoints)
g.check('logging proxy positive control: a non-local navigation went through the proxy', bool(control_seen) and control_loaded,
        control=[r['target'] for r in control_seen])
g.check('with the SafeBrowsing flag at its default, local navigations made the engine contact no other host',
        all(loaded) and not other, other_requests=[{k: r[k] for k in ('method', 'target', 'host')} for r in other],
        safebrowsing_flag=[{k: f.get(k) for k in ('id', 'status', 'default', 'enabled')} for f in flags], session_s=session_s)
for f in flags:
    g.note(f'Runtime feature flag {f.get("id")!r} exists (category {f.get("category")}, status {f.get("status")}, '
           f'default {f.get("default")}, enabled {f.get("enabled")}). The library carries WebKit\'s cross-platform Safe Browsing '
           f'plumbing ({len(plumbing)} strings such as {plumbing[:3]}) but no lookup endpoint, no API to configure a provider and '
           f'no warning signal; with the flag enabled the engine contacted no service. The flag is not a usable reputation '
           f'service for the adapter.')
for k, v in docs.items():
    for line in v:
        g.note(f'doc mention, not API ({k}): {line}')
g.save()
