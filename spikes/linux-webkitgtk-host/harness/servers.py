"""Local HTTP/HTTPS test servers for the spike probes (loopback only).

Every request is recorded so gates can assert that something did NOT reach the network
(for example the chrome CSP probe, or content attempts at internal schemes).
"""
import json
import os
import ssl
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

PROBES = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'probes')
SAMPLE = bytes(range(256)) * 64  # 16 KiB deterministic download body

LOG = []
LOG_LOCK = threading.Lock()


def perf_page(n):
    rows = ''.join(
        f'<tr><td>{i}</td><td>Hàng {i} — nội dung thử nghiệm tiếng Việt</td><td>{i * n}</td></tr>' for i in range(400)
    )
    script = ''.join(f'window.vbData{i} = new Array(2000).fill({n}).map((x, j) => x + j);' for i in range(20))
    return f'''<!doctype html><html lang="vi"><head><meta charset="utf-8"><title>Trang hiệu năng {n}</title>
<style>body{{font:14px sans-serif;background:#e8f5e9}} td{{border:1px solid #ccc;padding:2px}}</style></head>
<body><h1>Trang hiệu năng {n}</h1><canvas id="c" width="600" height="200"></canvas><table>{rows}</table>
<script src="/perf/script.js?n={n}"></script></body></html>'''.encode()


class Handler(BaseHTTPRequestHandler):
    server_version = 'VBSpike/1'
    protocol_version = 'HTTP/1.1'

    def log_message(self, fmt, *args):  # quiet
        pass

    def record(self):
        u = urlparse(self.path)
        with LOG_LOCK:
            LOG.append({
                't': time.monotonic(),
                'epoch_ms': time.time() * 1000,
                'server': self.server.name,
                'port': self.server.server_address[1],
                'method': self.command,
                'path': u.path,
                'query': u.query,
                'cookie': self.headers.get('Cookie'),
                'accept_language': self.headers.get('Accept-Language'),
                'user_agent': self.headers.get('User-Agent'),
                'referer': self.headers.get('Referer'),
            })
        return u

    def send(self, code, body=b'', ctype='text/html; charset=utf-8', headers=None):
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        self.end_headers()
        if self.command != 'HEAD':
            self.wfile.write(body)

    def do_HEAD(self):
        self.do_GET()

    def do_POST(self):
        n = int(self.headers.get('Content-Length') or 0)
        if n:
            self.rfile.read(n)
        self.do_GET()

    def do_GET(self):
        u = self.record()
        q = parse_qs(u.query)
        p = u.path
        if p in ('/beacon', '/csp/fetch') or p.startswith('/csp/'):
            return self.send(204, b'')
        if p == '/echo':
            body = json.dumps({k: v for k, v in self.headers.items()}).encode()
            return self.send(200, body, 'application/json', {'Access-Control-Allow-Origin': '*'})
        if p == '/download/sample.bin':
            return self.send(200, SAMPLE, 'application/octet-stream',
                             {'Content-Disposition': 'attachment; filename="vb-sample.bin"'})
        if p == '/download/run-me.sh':
            body = b'#!/bin/sh\ntouch /tmp/vb-spike-download-was-executed\n'
            return self.send(200, body, 'application/x-sh',
                             {'Content-Disposition': 'attachment; filename="run-me.sh"'})
        if p == '/hsts':
            body = b'<!doctype html><title>HSTS</title><p>HSTS host</p>'
            return self.send(200, body, headers={'Strict-Transport-Security': 'max-age=31536000'})
        if p == '/redirect':
            to = q.get('to', ['about:blank'])[0]
            self.send_response(302)
            self.send_header('Location', to)
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        if p == '/slow':
            time.sleep(int(q.get('ms', ['1000'])[0]) / 1000)
            return self.send(200, b'<!doctype html><title>slow</title>slow')
        if p == '/img.png':
            # 1x1 PNG
            png = bytes.fromhex('89504e470d0a1a0a0000000d4948445200000001000000010806000000'
                                '1f15c4890000000d49444154789c6360f8cfc0f01f0005fe02fea7d6'
                                'a4a90000000049454e44ae426082')
            return self.send(200, png, 'image/png', {'Access-Control-Allow-Origin': '*'})
        if p == '/script.js':
            return self.send(200, b'window.vbSubresourceScriptRan = true;', 'text/javascript')
        if p == '/perf/script.js':
            n = q.get('n', ['0'])[0]
            body = (f'(function(){{const c=document.getElementById("c").getContext("2d");'
                    f'for(let i=0;i<200;i++){{c.fillStyle="hsl("+(i*7)+",60%,50%)";c.fillRect(i*3,0,3,200);}}'
                    f'window.addEventListener("load",()=>fetch("/beacon?ev=load&page={n}&t="+performance.now()));}})();').encode()
            return self.send(200, body, 'text/javascript')
        if p.startswith('/perf/page-'):
            n = int(p.split('-')[1].split('.')[0])
            return self.send(200, perf_page(n))
        if p.startswith('/probes/'):
            rel = os.path.normpath(p[len('/probes/'):])
            if rel.startswith('..'):
                return self.send(404)
            path = os.path.join(PROBES, rel)
            if os.path.isfile(path):
                ctype = {'.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css'}.get(
                    os.path.splitext(path)[1], 'application/octet-stream')
                with open(path, 'rb') as f:
                    return self.send(200, f.read(), ctype)
        return self.send(404, b'not found')


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def handle_error(self, request, client_address):
        with LOG_LOCK:
            LOG.append({'t': time.monotonic(), 'server': self.name, 'port': self.server_address[1], 'error': 'handshake-or-io'})

    def get_request(self):
        # With a wrapped listening socket the TLS handshake runs in accept(); socketserver drops
        # its errors silently, so record them (a client that rejects the certificate aborts here).
        try:
            return super().get_request()
        except OSError as e:
            with LOG_LOCK:
                LOG.append({'t': time.monotonic(), 'server': self.name, 'port': self.server_address[1],
                            'error': f'handshake: {type(e).__name__}: {str(e)[:120]}'})
            raise


def start(name, host='127.0.0.1', certfile=None, keyfile=None):
    srv = Server((host, 0), Handler)
    srv.name = name
    if certfile:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(certfile, keyfile)
        srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv


def requests(**match):
    with LOG_LOCK:
        return [r for r in LOG if all(r.get(k) == v for k, v in match.items())]


def requests_where(pred):
    with LOG_LOCK:
        return [r for r in LOG if pred(r)]
