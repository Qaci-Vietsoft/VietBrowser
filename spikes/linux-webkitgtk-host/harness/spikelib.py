"""Shared harness for the Linux feasibility gates (run inside the dev container).

Starts Xvfb, a private D-Bus session (AT-SPI is D-Bus activated from it), optionally IBus,
the loopback test servers, and the spike binary; talks to the spike's test command channel;
generates real X input through AT-SPI (XTest); inspects processes in /proc.
"""
import json
import os
import shutil
import signal
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SPIKE = os.path.abspath(os.path.join(HERE, '..'))
REPO = os.path.abspath(os.path.join(SPIKE, '..', '..'))
EVIDENCE = os.path.join(REPO, 'docs', 'architecture', 'feasibility')
sys.path.insert(0, HERE)
import servers  # noqa: E402


def binary(profile='debug', e2e=False):
    """Default build in target/, the `e2e` feature build in target/e2e/ (cargo --target-dir)."""
    base = os.path.join(SPIKE, 'target', 'e2e') if e2e else os.path.join(SPIKE, 'target')
    return os.path.join(base, 'release' if profile == 'release' else 'debug', 'vb-spike-host')


def now_ms():
    return time.time() * 1000


class Control:
    def __init__(self, path):
        self.path = path
        self.sock = None
        self.buf = b''
        self.n = 0

    def connect(self, timeout=30):
        t0 = time.time()
        while time.time() - t0 < timeout:
            if os.path.exists(self.path):
                try:
                    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                    s.connect(self.path)
                    self.sock = s
                    return
                except OSError:
                    pass
            time.sleep(0.05)
        raise TimeoutError('control socket not available: ' + self.path)

    def call(self, cmd, timeout_ms=60000, **kw):
        self.n += 1
        req = dict(kw, id=self.n, cmd=cmd, timeout_ms=timeout_ms)
        self.sock.sendall((json.dumps(req) + '\n').encode())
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


class App:
    def __init__(self, session, proc, ctl, log_path):
        self.session = session
        self.proc = proc
        self.ctl = ctl
        self.log_path = log_path
        self.pid = proc.pid
        self.seen = 0

    def call(self, cmd, **kw):
        return self.ctl.call(cmd, **kw)

    def events(self, since=None):
        r = self.ctl.call('events', since=self.seen if since is None else since)
        return r['events']

    def all_events(self):
        return self.ctl.call('events', since=0)['events']

    def mark(self):
        self.seen = self.ctl.call('events', since=10**12)['last']
        return self.seen

    def wait_event(self, pred, timeout=15, since=None):
        start = self.seen if since is None else since
        t0 = time.time()
        while time.time() - t0 < timeout:
            for e in self.ctl.call('events', since=start)['events']:
                if pred(e):
                    return e
            time.sleep(0.05)
        return None

    def wait_load(self, tab=None, timeout=20, since=None, uri_part=None):
        def pred(e):
            return (e.get('ev') == 'content.load' and e.get('event') == 'Finished'
                    and (tab is None or e.get('tab') == tab)
                    and (uri_part is None or uri_part in (e.get('uri') or '')))
        return self.wait_event(pred, timeout, since)

    def eval(self, js, tab=None, timeout_ms=30000):
        kw = {'js': js, 'timeout_ms': timeout_ms}
        if tab is not None:
            kw['tab'] = tab
        return self.ctl.call('eval', **kw)

    def chrome_eval(self, js, timeout_ms=30000):
        return self.ctl.call('chrome_eval', js=js, timeout_ms=timeout_ms)

    def state(self):
        return self.ctl.call('state')

    def alive(self):
        return self.proc.poll() is None

    def quit(self, timeout=10):
        try:
            self.ctl.call('quit', timeout_ms=3000)
        except Exception:
            pass
        try:
            self.proc.wait(timeout)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait(5)
        self.ctl.close()
        # Reap any orphaned engine helpers of this app.
        for p in descendants_of_dead(self.pid):
            try:
                os.kill(p, signal.SIGKILL)
            except OSError:
                pass


def descendants_of_dead(_pid):
    return []


class Session:
    """One isolated test environment: Xvfb display, D-Bus session, XDG dirs, servers."""

    def __init__(self, name, ibus=False, screen='1600x1000x24', certs=True):
        stamp = time.strftime('%Y%m%d-%H%M%S')
        self.dir = os.path.join(SPIKE, 'runs', f'{name}-{stamp}-{os.getpid()}')
        os.makedirs(self.dir, exist_ok=True)
        self.procs = []
        self.apps = []
        self.env = {}
        self.screen = screen
        self.want_ibus = ibus
        self.want_certs = certs

    # -- lifecycle -----------------------------------------------------------------------
    def __enter__(self):
        home = os.path.join(self.dir, 'home')
        for d in ('data', 'cache', 'config', 'state', 'Downloads'):
            os.makedirs(os.path.join(home, d), exist_ok=True)
        # Short runtime dir: WebKit's sandbox puts D-Bus proxy sockets there, and a socket path
        # longer than sun_path (108 bytes) is truncated by xdg-dbus-proxy, so bwrap cannot find it
        # and the UI process aborts (docs/architecture/feasibility/L5/long-runtime-dir-abort.stderr.log).
        import tempfile
        self.runtime = tempfile.mkdtemp(prefix='vbrt-', dir='/tmp')
        os.chmod(self.runtime, 0o700)
        env = {
            'HOME': home,
            'XDG_DATA_HOME': os.path.join(home, 'data'),
            'XDG_CACHE_HOME': os.path.join(home, 'cache'),
            'XDG_CONFIG_HOME': os.path.join(home, 'config'),
            'XDG_STATE_HOME': os.path.join(home, 'state'),
            'XDG_RUNTIME_DIR': self.runtime,
            'XDG_DOWNLOAD_DIR': os.path.join(home, 'Downloads'),
            'GDK_BACKEND': 'x11',
            'LANG': 'C.UTF-8',
            'NO_AT_BRIDGE': '0',
            'PATH': os.path.join(self.dir, 'shim') + ':' + os.environ.get('PATH', '/usr/bin:/bin'),
        }
        # Shims that record any attempt to open files or launch handlers (must stay empty).
        shim = os.path.join(self.dir, 'shim')
        os.makedirs(shim, exist_ok=True)
        self.launch_log = os.path.join(self.dir, 'launch-attempts.log')
        for tool in ('xdg-open', 'gio', 'gvfs-open', 'gnome-open', 'kde-open', 'exo-open', 'sensible-browser', 'x-www-browser'):
            p = os.path.join(shim, tool)
            with open(p, 'w') as f:
                f.write(f'#!/bin/sh\necho "{tool} $*" >> {self.launch_log}\n')
            os.chmod(p, 0o755)
        self.display = self._start_xvfb()
        env['DISPLAY'] = self.display
        self.env = env
        self._start_dbus()
        self._start_a11y()
        if self.want_ibus:
            self._start_ibus()
        if self.want_certs:
            self.certs = os.path.join(self.dir, 'certs')
            out = subprocess.run(['bash', os.path.join(HERE, 'make-certs.sh'), self.certs], capture_output=True, text=True, check=True)
            self.fingerprints = dict(line.split(' sha256=') for line in out.stdout.strip().splitlines())
        self._start_servers()
        return self

    def __exit__(self, *exc):
        global _atspi
        if _atspi is not None:
            # The AT-SPI bus belongs to this session; reconnect in the next one.
            try:
                _atspi.exit()
            except Exception:
                pass
            _atspi = None
        for a in self.apps:
            if a.alive():
                a.quit()
        for p in reversed(self.procs):
            try:
                p.terminate()
                p.wait(5)
            except Exception:
                try:
                    p.kill()
                except Exception:
                    pass
        return False

    def _start_xvfb(self):
        for n in range(90, 200):
            if not os.path.exists(f'/tmp/.X11-unix/X{n}') and not os.path.exists(f'/tmp/.X{n}-lock'):
                p = subprocess.Popen(['Xvfb', f':{n}', '-screen', '0', self.screen, '-nolisten', 'tcp', '-dpi', '96', '+extension', 'XTEST'],
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                for _ in range(100):
                    if os.path.exists(f'/tmp/.X11-unix/X{n}'):
                        self.procs.append(p)
                        return f':{n}'
                    time.sleep(0.05)
                p.kill()
        raise RuntimeError('no free X display')

    def _passwd_shim(self):
        """The container uid has no passwd entry; D-Bus needs one (see passwd-shim.c)."""
        if subprocess.run(['getent', 'passwd', str(os.getuid())], capture_output=True).returncode == 0:
            return {}
        so = os.path.join(self.dir, 'passwd-shim.so')
        subprocess.run(['gcc', '-shared', '-fPIC', '-O2', '-o', so, os.path.join(HERE, 'passwd-shim.c'), '-ldl'], check=True)
        self.shim_used = True
        return {'LD_PRELOAD': so}

    def _start_dbus(self):
        self.helper_env = self._passwd_shim()
        env = dict(os.environ, **self.env, **self.helper_env)
        p = subprocess.Popen(['dbus-daemon', '--session', '--nofork', '--print-address=1'], stdout=subprocess.PIPE,
                             stderr=open(os.path.join(self.dir, 'dbus.log'), 'w'), env=env, text=True)
        addr = p.stdout.readline().strip()
        self.procs.append(p)
        if not addr:
            raise RuntimeError('dbus-daemon did not start; see ' + os.path.join(self.dir, 'dbus.log'))
        self.env['DBUS_SESSION_BUS_ADDRESS'] = addr
        os.environ['DBUS_SESSION_BUS_ADDRESS'] = addr
        os.environ['DISPLAY'] = self.display
        subprocess.run(['dbus-update-activation-environment', '--verbose', 'DISPLAY', 'XDG_RUNTIME_DIR', 'HOME', 'XDG_CONFIG_HOME'],
                       env=dict(os.environ, **self.env), capture_output=True)

    def _start_a11y(self):
        """Bring up the AT-SPI bus and registry before any app starts, as a desktop session does."""
        env = dict(os.environ, **self.env)
        for _ in range(100):
            r = subprocess.run(['gdbus', 'call', '--session', '--dest', 'org.a11y.Bus', '--object-path', '/org/a11y/bus',
                                '--method', 'org.a11y.Bus.GetAddress'], env=env, capture_output=True, text=True)
            if r.returncode == 0:
                addr = r.stdout.strip().strip("(),'")
                r2 = subprocess.run(['gdbus', 'call', '--address', addr, '--dest', 'org.a11y.atspi.Registry',
                                     '--object-path', '/org/a11y/atspi/registry', '--method', 'org.freedesktop.DBus.Peer.Ping'],
                                    env=env, capture_output=True, text=True)
                if r2.returncode == 0:
                    self.a11y_address = addr
                    return
            time.sleep(0.1)
        raise RuntimeError('AT-SPI bus not available: ' + r.stderr)

    def _start_ibus(self):
        env = dict(os.environ, **self.env)
        sock = os.path.join(self.dir, 'ibus.sock')
        self.env['IBUS_ADDRESS'] = f'unix:path={sock}'
        env['IBUS_ADDRESS'] = self.env['IBUS_ADDRESS']
        env.update(self.helper_env)
        p = subprocess.Popen(['ibus-daemon', '--panel=disable', '--xim', '--replace', f'--address=unix:path={sock}', '--verbose'],
                             env=env, stdout=open(os.path.join(self.dir, 'ibus.log'), 'w'), stderr=subprocess.STDOUT)
        self.procs.append(p)
        for _ in range(100):
            r = subprocess.run(['ibus', 'engine', 'Unikey'], env=env, capture_output=True, text=True)
            if r.returncode == 0:
                break
            time.sleep(0.1)
        r = subprocess.run(['ibus', 'engine'], env=env, capture_output=True, text=True)
        self.ibus_engine = r.stdout.strip()
        # The GTK 3 IBus module (package ibus-gtk3, im-ibus.so) is not installed in the dev container;
        # GTK then reaches IBus through XIM (ibus-x11, started by ibus-daemon --xim).
        im_ibus = '/usr/lib/x86_64-linux-gnu/gtk-3.0/3.0.0/immodules/im-ibus.so'
        self.im_module = 'ibus' if os.path.exists(im_ibus) else 'xim'
        self.env['GTK_IM_MODULE'] = self.im_module
        self.env['XMODIFIERS'] = '@im=ibus'

    def _start_servers(self):
        c = getattr(self, 'certs', None)
        self.http_a = servers.start('http-a')
        self.http_b = servers.start('http-b')
        self.origin_a = f'http://127.0.0.1:{self.http_a.server_address[1]}'
        self.origin_b = f'http://localhost:{self.http_b.server_address[1]}'
        if c:
            self.https_good = servers.start('https-good', certfile=f'{c}/good.pem', keyfile=f'{c}/good.key')
            self.https_other = servers.start('https-other', certfile=f'{c}/other.pem', keyfile=f'{c}/other.key')
            self.https_expired = servers.start('https-expired', certfile=f'{c}/expired.pem', keyfile=f'{c}/expired.key')
            self.https_wrong = servers.start('https-wronghost', certfile=f'{c}/wronghost.pem', keyfile=f'{c}/wronghost.key')
            self.https_good_origin = f'https://127.0.0.1:{self.https_good.server_address[1]}'
            self.https_other_origin = f'https://localhost:{self.https_other.server_address[1]}'
            self.https_expired_origin = f'https://127.0.0.1:{self.https_expired.server_address[1]}'
            self.https_wrong_origin = f'https://127.0.0.1:{self.https_wrong.server_address[1]}'

    # -- app -----------------------------------------------------------------------------
    def launch(self, bin_path=None, args=(), env=None, start_url=None, name='app', wait_ready=True, timeout=60,
               passwd_shim=False):
        bin_path = bin_path or binary()
        e = dict(os.environ)
        for k in list(e):
            if k.startswith('WEBKIT_') or k.startswith('JSC_') or k.startswith('SPIKE_'):
                del e[k]
        e.update(self.env)
        ctl_path = os.path.join(self.dir, f'{name}.sock')
        log_path = os.path.join(self.dir, f'{name}.log.jsonl')
        e['SPIKE_CONTROL'] = ctl_path
        e['SPIKE_LOG'] = log_path
        e['SPIKE_TEST_ORIGIN'] = self.origin_a
        if start_url:
            e['SPIKE_START_URL'] = start_url
        if passwd_shim and self.helper_env:
            # Only for AT-SPI checks: the app's AT-SPI bridge (libdbus) also needs a passwd entry.
            e.update(self.helper_env)
        e.update(env or {})
        stderr = open(os.path.join(self.dir, f'{name}.stderr.log'), 'w')
        t0 = time.time()
        p = subprocess.Popen([bin_path, *args], env=e, stdout=stderr, stderr=subprocess.STDOUT, start_new_session=True)
        ctl = Control(ctl_path)
        ctl.connect(timeout)
        app = App(self, p, ctl, log_path)
        app.t_spawn = t0
        self.apps.append(app)
        if wait_ready:
            app.wait_event(lambda ev: ev.get('ev') == 'host.installed', timeout=timeout, since=0)
            app.wait_event(lambda ev: ev.get('ev') == 'chrome.report' and ev.get('kind') == 'chrome-loaded', timeout=timeout, since=0)
        return app

    def screenshot(self, path, crop=None):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        args = ['import', '-display', self.display, '-window', 'root']
        if crop:
            x, y, w, h = crop
            args += ['-crop', f'{w}x{h}+{x}+{y}']
        args += ['-strip', '-define', 'png:compression-level=9', f'png:{path}']
        subprocess.run(args, check=True, env=dict(os.environ, **self.env))
        return path


# -- evidence ------------------------------------------------------------------------------
class Gate:
    """Collects named checks for one gate and writes result.json."""

    def __init__(self, gate):
        self.gate = gate
        self.checks = []
        self.notes = []
        self.data = {}
        self.t0 = time.time()

    def check(self, name, ok, **detail):
        self.checks.append({'check': name, 'pass': bool(ok), **detail})
        print(('PASS ' if ok else 'FAIL ') + name, json.dumps(detail, ensure_ascii=False, default=str)[:400], flush=True)
        return ok

    def note(self, text):
        self.notes.append(text)
        print('NOTE', text, flush=True)

    def save(self, extra=None):
        out = {
            'gate': self.gate,
            'run_at': time.strftime('%Y-%m-%dT%H:%M:%S%z'),
            'duration_s': round(time.time() - self.t0, 1),
            'all_checks_passed': all(c['pass'] for c in self.checks),
            'checks': self.checks,
            'notes': self.notes,
            'data': self.data,
            'versions': versions(),
        }
        if extra:
            out.update(extra)
        write_evidence(self.gate, 'result.json', out)
        print(self.gate, 'all_checks_passed =', out['all_checks_passed'], flush=True)
        return out


def run_phases(gate_name, phases):
    """Run each phase (one Session each) in its own process, because libatspi cannot reconnect
    to a new session's AT-SPI bus within one process; merge the checks into one result.json."""
    import tempfile
    if '--phase' in sys.argv:
        name = sys.argv[sys.argv.index('--phase') + 1]
        out = sys.argv[sys.argv.index('--out') + 1]
        g = Gate(gate_name)
        try:
            phases[name](g)
        finally:
            with open(out, 'w') as f:
                json.dump({'checks': g.checks, 'notes': g.notes, 'data': g.data}, f, ensure_ascii=False, default=str)
        sys.exit(0)
    g = Gate(gate_name)
    for name in phases:
        fd, out = tempfile.mkstemp(prefix=f'{gate_name}-{name}-', suffix='.json')
        os.close(fd)
        r = subprocess.run([sys.executable, sys.argv[0], '--phase', name, '--out', out])
        try:
            with open(out) as f:
                part = json.load(f)
        except Exception:
            part = None
        if r.returncode != 0 or part is None:
            g.check(f'phase {name} completed without errors', False, returncode=r.returncode)
        if part:
            g.checks += part['checks']
            g.notes += part['notes']
            g.data[name] = part['data']
        os.unlink(out)
    return g.save()


def write_evidence(gate, name, data):
    d = os.path.join(EVIDENCE, gate)
    os.makedirs(d, exist_ok=True)
    p = os.path.join(d, name)
    with open(p, 'w') as f:
        if isinstance(data, (dict, list)):
            json.dump(data, f, indent=2, ensure_ascii=False, sort_keys=False)
            f.write('\n')
        else:
            f.write(data)
    return p


def evidence_path(gate, name):
    d = os.path.join(EVIDENCE, gate)
    os.makedirs(d, exist_ok=True)
    return os.path.join(d, name)


# -- processes -----------------------------------------------------------------------------
def proc_info(pid):
    try:
        with open(f'/proc/{pid}/stat') as f:
            stat = f.read()
        comm = stat[stat.index('(') + 1:stat.rindex(')')]
        ppid = int(stat[stat.rindex(')') + 2:].split()[1])
        with open(f'/proc/{pid}/cmdline', 'rb') as f:
            cmd = f.read().split(b'\0')
        status = {}
        with open(f'/proc/{pid}/status') as f:
            for line in f:
                k, _, v = line.partition(':')
                status[k] = v.strip()
        ns = {}
        for n in ('user', 'pid', 'net', 'mnt', 'ipc', 'uts', 'cgroup'):
            try:
                ns[n] = os.readlink(f'/proc/{pid}/ns/{n}')
            except OSError as e:
                ns[n] = f'unreadable: {e.strerror}'
        return {
            'pid': pid, 'ppid': ppid, 'comm': comm,
            'cmd': [c.decode(errors='replace') for c in cmd if c],
            'ns': ns,
            'seccomp': status.get('Seccomp'), 'no_new_privs': status.get('NoNewPrivs'),
            'uid': status.get('Uid'), 'cap_eff': status.get('CapEff'),
            'nspid': status.get('NSpid'),
        }
    except (FileNotFoundError, ProcessLookupError, ValueError):
        return None


def all_procs():
    out = []
    for d in os.listdir('/proc'):
        if d.isdigit():
            i = proc_info(int(d))
            if i:
                out.append(i)
    return out


def tree(root_pid):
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


def web_processes(root_pid, kind='WebKitWebProcess'):
    return [p for p in tree(root_pid) if p['comm'].startswith(kind[:15]) or any(kind in c for c in p['cmd'][:1])]


def environ_of(pid):
    try:
        with open(f'/proc/{pid}/environ', 'rb') as f:
            return [e.decode(errors='replace') for e in f.read().split(b'\0') if e]
    except OSError as e:
        return f'unreadable: {e.strerror}'


def pss_kb(pid):
    try:
        with open(f'/proc/{pid}/smaps_rollup') as f:
            for line in f:
                if line.startswith('Pss:'):
                    return int(line.split()[1])
    except OSError:
        return None
    return None


def listening_tcp():
    r = subprocess.run(['ss', '-ltnpH'], capture_output=True, text=True)
    return r.stdout


# -- input through AT-SPI (XTest) ----------------------------------------------------------
_atspi = None


def atspi():
    global _atspi
    if _atspi is None:
        import gi
        gi.require_version('Atspi', '2.0')
        from gi.repository import Atspi
        Atspi.init()
        _atspi = Atspi
    return _atspi


KEYSYM = {
    'Control_L': 0xffe3, 'Shift_L': 0xffe1, 'Alt_L': 0xffe9, 'Return': 0xff0d, 'Escape': 0xff1b,
    'Tab': 0xff09, 'BackSpace': 0xff08, 'Down': 0xff54, 'Up': 0xff52, 'F5': 0xffc2, 'F6': 0xffc3, 'space': 0x20,
}


def keysym(k):
    if k in KEYSYM:
        return KEYSYM[k]
    if len(k) == 1:
        return ord(k)
    raise KeyError(k)


_keycodes = {}
_displays = {}


def keycode(k):
    """X keycode for a keysym on the current display (AT-SPI PRESS/RELEASE take keycodes)."""
    d = os.environ['DISPLAY']
    if (d, k) not in _keycodes:
        import gi
        gi.require_version('Gdk', '3.0')
        from gi.repository import Gdk
        disp = _displays.get(d) or Gdk.Display.open(d)
        _displays[d] = disp
        ok, keys = Gdk.Keymap.get_for_display(disp).get_entries_for_keyval(keysym(k))
        if not ok or not keys:
            raise KeyError(k)
        keys = sorted(keys, key=lambda e: (e.group, e.level))
        _keycodes[(d, k)] = keys[0].keycode
    return _keycodes[(d, k)]


def key_press(k):
    A = atspi()
    A.generate_keyboard_event(keycode(k), None, A.KeySynthType.PRESS)


def key_release(k):
    A = atspi()
    A.generate_keyboard_event(keycode(k), None, A.KeySynthType.RELEASE)


def key_tap(k, delay=0.03):
    key_press(k)
    time.sleep(delay)
    key_release(k)
    time.sleep(delay)


def combo(*keys, delay=0.05):
    for k in keys:
        key_press(k)
        time.sleep(delay)
    for k in reversed(keys):
        key_release(k)
        time.sleep(delay)


def type_keys(text, delay=0.06):
    for ch in text:
        key_tap('space' if ch == ' ' else ch, delay)


def click(x, y, delay=0.1):
    A = atspi()
    A.generate_mouse_event(int(x), int(y), 'abs')
    time.sleep(delay)
    A.generate_mouse_event(int(x), int(y), 'b1c')
    time.sleep(delay)


def find_accessible(app_pid, pred, max_depth=40):
    """Walk the AT-SPI tree of the application with process id app_pid (AT-SPI follows the
    WebKit web process plugs, so web content nodes come from the web processes)."""
    A = atspi()
    desktop = A.get_desktop(0)
    found = []
    apps = []
    for i in range(desktop.get_child_count()):
        a = desktop.get_child_at_index(i)
        if a is None:
            continue
        try:
            apid = a.get_process_id()
        except Exception:
            apid = None
        apps.append({'name': a.get_name(), 'pid': apid})
        if apid != app_pid:
            continue
        stack = [(a, 0)]
        while stack:
            node, depth = stack.pop()
            try:
                if pred(node):
                    found.append(node)
                if depth < max_depth:
                    for j in range(node.get_child_count()):
                        c = node.get_child_at_index(j)
                        if c is not None:
                            stack.append((c, depth + 1))
            except Exception:
                continue
    return found, apps


def pixel(png_path, x, y):
    import gi
    gi.require_version('GdkPixbuf', '2.0')
    from gi.repository import GdkPixbuf
    pb = GdkPixbuf.Pixbuf.new_from_file(png_path)
    data = pb.get_pixels()
    n = pb.get_n_channels()
    rs = pb.get_rowstride()
    o = y * rs + x * n
    return tuple(data[o:o + 3])


def color_close(c, ref, tol=24):
    return all(abs(a - b) <= tol for a, b in zip(c, ref))


def versions():
    def run(*cmd):
        try:
            return subprocess.run(cmd, capture_output=True, text=True).stdout.strip()
        except Exception as e:
            return f'unavailable: {e}'
    dpkg = run('dpkg-query', '-W', '-f', '${Package} ${Version}\n', 'libwebkit2gtk-4.1-0', 'libgtk-3-0', 'libglib2.0-0',
               'libsoup-3.0-0', 'glib-networking', 'bubblewrap', 'xdg-dbus-proxy', 'xvfb', 'webkit2gtk-driver', 'ibus',
               'ibus-unikey', 'at-spi2-core', 'epiphany-browser', 'gstreamer1.0-plugins-base', 'libgstreamer1.0-0')
    return {
        'pkg_config': {
            'webkit2gtk-4.1': run('pkg-config', '--modversion', 'webkit2gtk-4.1'),
            'gtk+-3.0': run('pkg-config', '--modversion', 'gtk+-3.0'),
            'glib-2.0': run('pkg-config', '--modversion', 'glib-2.0'),
            'libsoup-3.0': run('pkg-config', '--modversion', 'libsoup-3.0'),
        },
        'dpkg': dpkg.splitlines(),
        'rustc': run('rustc', '--version'),
        'cargo_tauri': run('cargo', 'tauri', '--version'),
        'tauri_driver': run('tauri-driver', '--version') or 'tauri-driver (no --version output)',
        'kernel': run('uname', '-r'),
        'os': run('sh', '-c', '. /etc/os-release; echo $PRETTY_NAME'),
        'container': os.environ.get('VB_DEVENV') == '1',
        'userns_clone': run('sysctl', '-n', 'kernel.unprivileged_userns_clone'),
    }
