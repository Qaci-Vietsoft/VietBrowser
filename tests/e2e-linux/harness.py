"""Harness of the L4-linux suite: the built application under Xvfb (design D12, D15).

Each test runs in its own `Session`: an Xvfb display, a private D-Bus session, fresh XDG
directories (so the application starts on a new profile) and a short `XDG_RUNTIME_DIR` (WebKit's
sandbox puts D-Bus proxy sockets there, and a socket path longer than `sun_path` makes the UI
process abort; feasibility finding S4). Adapted from the Linux feasibility prototype's harness
(spikes/linux-webkitgtk-host/harness/spikelib.py).

The application is reached three ways:

- the `e2e` build's test command channel (`App`, a Unix socket; crates/vb-app/src/e2e/), which
  runs requests on the browser thread: state, commands as a chrome, script in the chrome webview,
  internal-page probes, and later the engine adapter's own commands for content views;
- WebDriver for the chrome webview (`WebDriver`: tauri-driver and WebKitWebDriver). Lists are read
  inside one script evaluation, never with Find Elements, which is not atomic while the chrome
  re-renders (feasibility finding A8);
- the operating system: `/proc` (process tree, namespaces, seccomp, environment, listening
  sockets), the diagnostics log, and loopback servers that record every request.

Binaries come from tests/e2e-linux/run.sh: `VB_L4_BIN_E2E` (debug build with the `e2e` feature)
and `VB_L4_BIN_RELEASE` (release build without it). A test whose binary is missing is skipped,
and the runner records it as skipped, never as passed.
"""
import glob
import http.server
import json
import os
import re
import shutil
import signal
import socket
import subprocess
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
BIN_E2E = os.environ.get('VB_L4_BIN_E2E', '')
BIN_RELEASE = os.environ.get('VB_L4_BIN_RELEASE', '')
WEBKIT_WEBDRIVER = os.environ.get('VB_L4_WEBKIT_WEBDRIVER', '/usr/bin/WebKitWebDriver')
NAMESPACES = ('user', 'pid', 'net', 'mnt', 'ipc', 'uts', 'cgroup')

_run_dir = None


def run_dir():
    """Where sessions keep their files (outside the repository: results are fingerprinted)."""
    global _run_dir
    if _run_dir is None:
        _run_dir = os.environ.get('VB_L4_RUN_DIR') or tempfile.mkdtemp(prefix='vb-l4-')
        os.makedirs(_run_dir, exist_ok=True)
    return _run_dir


def require_binary(path, what):
    if not path or not os.access(path, os.X_OK):
        raise unittest.SkipTest(f'{what} not built (run tests/e2e-linux/run.sh)')
    return path


def require_webdriver():
    if not shutil.which('tauri-driver') or not os.access(WEBKIT_WEBDRIVER, os.X_OK):
        raise unittest.SkipTest('tauri-driver or WebKitWebDriver missing')


def wait_until(pred, timeout=20.0, interval=0.05, what='condition'):
    """Polls `pred` until it returns a truthy value; returns it, or raises AssertionError."""
    end = time.time() + timeout
    last_error = None
    while time.time() < end:
        try:
            v = pred()
            if v:
                return v
        except Exception as e:  # noqa: BLE001 - polled conditions may fail while starting
            last_error = e
        time.sleep(interval)
    raise AssertionError(f'timed out waiting for {what}' + (f' (last error: {last_error})' if last_error else ''))


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
    s.close()
    return port


# -- processes ------------------------------------------------------------------------------------


def proc_info(pid):
    try:
        with open(f'/proc/{pid}/stat') as f:
            stat = f.read()
        comm = stat[stat.index('(') + 1:stat.rindex(')')]
        ppid = int(stat[stat.rindex(')') + 2:].split()[1])
        status = {}
        with open(f'/proc/{pid}/status') as f:
            for line in f:
                k, _, v = line.partition(':')
                status[k] = v.strip()
        ns = {}
        for n in NAMESPACES:
            try:
                ns[n] = os.readlink(f'/proc/{pid}/ns/{n}')
            except OSError as e:
                ns[n] = f'unreadable: {e.strerror}'
        return {
            'pid': pid, 'ppid': ppid, 'comm': comm, 'ns': ns,
            'seccomp': status.get('Seccomp'), 'no_new_privs': status.get('NoNewPrivs'),
            'state': status.get('State', ''),
        }
    except (FileNotFoundError, ProcessLookupError, ValueError, PermissionError):
        return None


def all_procs():
    out = []
    for d in os.listdir('/proc'):
        if d.isdigit():
            info = proc_info(int(d))
            if info:
                out.append(info)
    return out


def tree(root_pid):
    """Every descendant of `root_pid`."""
    procs = all_procs()
    kids = {}
    for p in procs:
        kids.setdefault(p['ppid'], []).append(p)
    out, stack = [], [root_pid]
    while stack:
        pid = stack.pop()
        for k in kids.get(pid, []):
            out.append(k)
            stack.append(k['pid'])
    return out


def web_processes(root_pid):
    return [p for p in tree(root_pid) if p['comm'].startswith('WebKitWebProces') and not p['state'].startswith('Z')]


def sandbox_report(ui_pid):
    """Each web process of the application compared with the UI process (feasibility gate L5)."""
    ui = proc_info(ui_pid)
    procs = {p['pid']: p for p in tree(ui_pid)}
    out = []
    for p in web_processes(ui_pid):
        parent = procs.get(p['ppid']) or proc_info(p['ppid']) or {}
        out.append({
            'pid': p['pid'],
            'parent': parent.get('comm'),
            'shares_with_ui': {n: p['ns'].get(n) == ui['ns'].get(n) for n in NAMESPACES},
            'seccomp': p['seccomp'],
            'no_new_privs': p['no_new_privs'],
        })
    return ui, out


def is_sandboxed(entry):
    """Own user, pid, net and mount namespaces, a seccomp filter, NoNewPrivs, child of bwrap."""
    own = not any(entry['shares_with_ui'][n] for n in ('user', 'pid', 'net', 'mnt'))
    return own and entry['seccomp'] == '2' and entry['no_new_privs'] == '1' and entry['parent'] == 'bwrap'


def environ_names(pid):
    try:
        with open(f'/proc/{pid}/environ', 'rb') as f:
            return sorted(e.split(b'=', 1)[0].decode(errors='replace') for e in f.read().split(b'\0') if e)
    except OSError:
        return None


def _socket_inodes(pid):
    inodes = set()
    for fd in glob.glob(f'/proc/{pid}/fd/*'):
        try:
            target = os.readlink(fd)
        except OSError:
            continue
        m = re.fullmatch(r'socket:\[(\d+)\]', target)
        if m:
            inodes.add(m.group(1))
    return inodes


def tcp_listeners():
    """(port, inode) of every listening TCP socket in this network namespace."""
    out = []
    for table in ('/proc/net/tcp', '/proc/net/tcp6'):
        try:
            with open(table) as f:
                next(f)
                for line in f:
                    parts = line.split()
                    if parts[3] == '0A':  # TCP_LISTEN
                        out.append((int(parts[1].rsplit(':', 1)[1], 16), parts[9]))
        except OSError:
            continue
    return out


def listeners_of(pids, ports=()):
    """Listening TCP sockets owned by `pids`, or bound to one of `ports`."""
    inodes = set()
    for pid in pids:
        inodes |= _socket_inodes(pid)
    return sorted({port for port, inode in tcp_listeners() if inode in inodes or port in set(ports)})


# -- loopback server ------------------------------------------------------------------------------


class RecordingServer:
    """A loopback HTTP server that records the path of every request it receives."""

    def __init__(self):
        self.requests = []
        recorder = self.requests

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self):  # noqa: N802 - http.server API
                recorder.append(self.path)
                body = b'<!doctype html><title>remote</title><p>remote page'
                self.send_response(200)
                self.send_header('Content-Type', 'text/html')
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args):
                pass

        self.server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.port = self.server.server_address[1]
        self.origin = f'http://127.0.0.1:{self.port}'
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()


# -- the e2e channel ------------------------------------------------------------------------------


class Control:
    def __init__(self, path):
        self.path = path
        self.sock = None
        self.buf = b''
        self.n = 0

    def connect(self, timeout=30.0, alive=lambda: True):
        end = time.time() + timeout
        while time.time() < end:
            if not alive():
                raise RuntimeError('application exited before its control channel opened')
            if os.path.exists(self.path):
                try:
                    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                    s.connect(self.path)
                    self.sock = s
                    return
                except OSError:
                    pass
            time.sleep(0.05)
        raise TimeoutError('control channel not available')

    def call(self, cmd, timeout_ms=30000, **kw):
        self.n += 1
        self.sock.sendall((json.dumps(dict(kw, id=self.n, cmd=cmd, timeout_ms=timeout_ms)) + '\n').encode())
        self.sock.settimeout(timeout_ms / 1000 + 5)
        while b'\n' not in self.buf:
            chunk = self.sock.recv(1 << 20)
            if not chunk:
                raise ConnectionError('control channel closed')
            self.buf += chunk
        line, self.buf = self.buf.split(b'\n', 1)
        resp = json.loads(line)
        if not resp.get('ok'):
            raise RuntimeError(f'{cmd}: {resp.get("error")}')
        return resp.get('result')

    def close(self):
        if self.sock:
            self.sock.close()
            self.sock = None


class App:
    """A running application with its control channel (`e2e` build)."""

    def __init__(self, session, proc, ctl):
        self.session = session
        self.proc = proc
        self.ctl = ctl
        self.pid = proc.pid
        self._helpers = []

    def call(self, cmd, **kw):
        return self.ctl.call(cmd, **kw)

    def state(self):
        return self.ctl.call('state')

    def chrome_eval(self, script, window=1, timeout_ms=30000):
        """Runs `script` as the body of an async function in the chrome webview's page."""
        return self.ctl.call('chrome_eval', window=window, script=script, timeout_ms=timeout_ms)

    def dispatch(self, type_, payload, window=1, id_='t-1'):
        """Delivers a command envelope to the core as the chrome of `window`."""
        envelope = {'v': 1, 'id': id_, 'type': type_, 'payload': payload}
        return self.ctl.call('dispatch', window=window, envelope=envelope)

    def wait_ready(self, window=1, timeout=45.0):
        """Waits until the window's chrome webview is attached and the chrome UI has mounted."""
        def attached():
            st = self.state()
            return any(w['id'] == window and w['attached'] for w in st['windows'])
        wait_until(attached, timeout, what=f'window {window} attached')
        wait_until(lambda: self.chrome_eval('return document.documentElement.dataset.vbReady || null;', window) == 'true',
                   timeout, interval=0.1, what='chrome UI ready (data-vb-ready)')

    def alive(self):
        return self.proc.poll() is None

    def quit(self, timeout=15.0):
        if self.alive():
            try:
                self.ctl.call('quit', timeout_ms=3000)
            except Exception:  # noqa: BLE001 - the channel may already be gone
                pass
        try:
            self.proc.wait(timeout)
        except subprocess.TimeoutExpired:
            kill_group(self.proc)
        self.ctl.close()


def kill_group(proc):
    try:
        os.killpg(proc.pid, signal.SIGKILL)
    except OSError:
        pass
    try:
        proc.wait(5)
    except Exception:  # noqa: BLE001
        pass


# -- WebDriver ------------------------------------------------------------------------------------

ELEMENT = 'element-6066-11e4-a52e-4f735466cecf'


class WebDriverError(RuntimeError):
    pass


class WebDriver:
    """A W3C WebDriver client for tauri-driver (one driver per session; see `Session.webdriver`)."""

    def __init__(self, port):
        self.base = f'http://127.0.0.1:{port}'
        self.sid = None

    def req(self, method, path, body=None, timeout=90):
        data = json.dumps(body).encode() if body is not None else None
        r = urllib.request.Request(self.base + path, data=data, method=method,
                                   headers={'Content-Type': 'application/json'})
        try:
            with urllib.request.urlopen(r, timeout=timeout) as resp:
                raw = resp.read()
                return json.loads(raw).get('value') if raw else None
        except urllib.error.HTTPError as e:
            raise WebDriverError(f'{method} {path}: HTTP {e.code} {e.read()[:300]!r}') from None

    def start(self, application, timeout=90):
        caps = {'capabilities': {'alwaysMatch': {'tauri:options': {'application': application}}}}
        self.sid = self.req('POST', '/session', caps, timeout=timeout)['sessionId']
        return self.sid

    def execute(self, script, *args):
        return self.req('POST', f'/session/{self.sid}/execute/sync', {'script': script, 'args': list(args)})

    def find(self, css):
        """One element (Find Element is atomic; never use Find Elements, finding A8)."""
        return self.req('POST', f'/session/{self.sid}/element', {'using': 'css selector', 'value': css})[ELEMENT]

    def click(self, element):
        self.req('POST', f'/session/{self.sid}/element/{element}/click', {})

    def title(self):
        return self.req('GET', f'/session/{self.sid}/title')

    def stop(self):
        if self.sid:
            try:
                self.req('DELETE', f'/session/{self.sid}', timeout=30)
            finally:
                self.sid = None


# -- session --------------------------------------------------------------------------------------


class Session:
    """One isolated test environment: Xvfb display, D-Bus session, fresh XDG directories."""

    def __init__(self, name, screen='1600x1000x24'):
        stamp = time.strftime('%H%M%S')
        self.dir = tempfile.mkdtemp(prefix=f'{name}-{stamp}-', dir=run_dir())
        self.screen = screen
        self.procs = []
        self.apps = []
        self.drivers = []
        self.env = {}

    def __enter__(self):
        home = os.path.join(self.dir, 'home')
        for d in ('data', 'cache', 'config', 'state'):
            os.makedirs(os.path.join(home, d), exist_ok=True)
        self.runtime = tempfile.mkdtemp(prefix='vbrt-', dir='/tmp')
        os.chmod(self.runtime, 0o700)
        self.env = {
            'HOME': home,
            'XDG_DATA_HOME': os.path.join(home, 'data'),
            'XDG_CACHE_HOME': os.path.join(home, 'cache'),
            'XDG_CONFIG_HOME': os.path.join(home, 'config'),
            'XDG_STATE_HOME': os.path.join(home, 'state'),
            'XDG_RUNTIME_DIR': self.runtime,
            'GDK_BACKEND': 'x11',
            'LANG': 'C.UTF-8',
            'NO_AT_BRIDGE': '1',
            'PATH': os.environ.get('PATH', '/usr/bin:/bin'),
        }
        try:
            self.env['DISPLAY'] = self._start_xvfb()
            self._start_dbus()
        except Exception:
            self.__exit__(None, None, None)
            raise
        return self

    def __exit__(self, *exc):
        for app in self.apps:
            app.quit()
        for drv in self.drivers:
            kill_group(drv)
        for p in reversed(self.procs):
            try:
                p.terminate()
                p.wait(5)
            except Exception:  # noqa: BLE001
                kill_group(p)
        shutil.rmtree(self.runtime, ignore_errors=True)
        return False

    def _start_xvfb(self):
        for n in range(90, 400):
            if os.path.exists(f'/tmp/.X11-unix/X{n}') or os.path.exists(f'/tmp/.X{n}-lock'):
                continue
            p = subprocess.Popen(['Xvfb', f':{n}', '-screen', '0', self.screen, '-nolisten', 'tcp', '-dpi', '96'],
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            for _ in range(100):
                if os.path.exists(f'/tmp/.X11-unix/X{n}'):
                    self.procs.append(p)
                    return f':{n}'
                if p.poll() is not None:
                    break
                time.sleep(0.05)
            kill_group(p)
        raise RuntimeError('no free X display')

    def _passwd_shim(self):
        """The container uid has no passwd entry, which dbus-daemon needs (see passwd-shim.c)."""
        if subprocess.run(['getent', 'passwd', str(os.getuid())], capture_output=True).returncode == 0:
            return {}
        so = os.path.join(self.dir, 'passwd-shim.so')
        subprocess.run(['gcc', '-shared', '-fPIC', '-O2', '-o', so, os.path.join(HERE, 'passwd-shim.c'), '-ldl'],
                       check=True)
        return {'LD_PRELOAD': so}

    def _start_dbus(self):
        env = dict(os.environ, **self.env, **self._passwd_shim())
        p = subprocess.Popen(['dbus-daemon', '--session', '--nofork', '--print-address=1'], stdout=subprocess.PIPE,
                             stderr=open(os.path.join(self.dir, 'dbus.log'), 'w'), env=env, text=True,
                             start_new_session=True)
        addr = p.stdout.readline().strip()
        self.procs.append(p)
        if not addr:
            raise RuntimeError('dbus-daemon did not start')
        self.env['DBUS_SESSION_BUS_ADDRESS'] = addr

    def app_env(self, extra=None):
        """The environment of an application start: this session's, without inherited engine variables."""
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(('WEBKIT_', 'JSC_', 'TAURI_', 'VB_', 'WEBVIEW2_'))}
        env.update(self.env)
        env.update(extra or {})
        return env

    def launch(self, binary, env=None, name='app', control=True, timeout=45.0):
        """Starts `binary`; with `control`, connects to its e2e channel and waits for the chrome."""
        e = self.app_env(env)
        ctl_path = os.path.join(self.runtime, f'{name}.sock')
        if control:
            e['VB_E2E_CONTROL'] = ctl_path
        out = open(os.path.join(self.dir, f'{name}.out.log'), 'w')
        p = subprocess.Popen([binary], env=e, stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
        app = App(self, p, Control(ctl_path))
        self.apps.append(app)
        if control:
            app.ctl.connect(timeout, alive=app.alive)
            app.wait_ready(timeout=timeout)
        return app

    def webdriver(self, env=None):
        """Starts a tauri-driver whose applications get this session's environment."""
        port, native = free_port(), free_port()
        log = open(os.path.join(self.dir, f'tauri-driver-{port}.log'), 'w')
        drv = subprocess.Popen(['tauri-driver', '--port', str(port), '--native-port', str(native),
                                '--native-driver', WEBKIT_WEBDRIVER],
                               env=self.app_env(env), stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
        self.drivers.append(drv)
        wd = WebDriver(port)

        def answering():
            try:
                wd.req('GET', '/status', timeout=2)
                return True
            except (OSError, WebDriverError):
                return False

        wait_until(answering, 20, interval=0.2, what='tauri-driver')
        wd.process = drv
        return wd

    # -- what the application wrote ---------------------------------------------------------------
    def log_lines(self):
        """The diagnostics log, oldest first."""
        logs = os.path.join(self.env['XDG_STATE_HOME'], 'vietbrowser', 'logs')
        lines = []
        for i in range(4, -1, -1):
            path = os.path.join(logs, f'diagnostics-{i}.log')
            if os.path.exists(path):
                with open(path, encoding='utf-8', errors='replace') as f:
                    lines.extend(line.rstrip('\n') for line in f)
        return lines

    def security_events(self, kind):
        """Log lines of one security event kind (`security <kind> key=value ...`)."""
        pattern = re.compile(rf'^ts=\d+ security {re.escape(kind)}( |$)')
        return [line for line in self.log_lines() if pattern.match(line)]


# -- release-build properties (reused by release verification, task 5.29) --------------------------

# Strings that exist only in the `e2e` build (crates/vb-app/src/e2e/).
E2E_MARKERS = (b'VB_E2E_CONTROL', b'internal_probe', b'chrome_navigate', b'vb-e2e-conn')


def e2e_markers_in(binary):
    """The e2e-only strings found in `binary` (none in a release build)."""
    with open(binary, 'rb') as f:
        data = f.read()
    return [m.decode() for m in E2E_MARKERS if m in data]
