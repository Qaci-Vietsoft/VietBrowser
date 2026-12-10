#!/usr/bin/env python3
"""Traffic test: every host the browser contacts on its own (design D7, task 3.5).

The browser runs in the build container's own network namespace, under Xvfb,
started directly with a fresh profile and no automation switches (ChromeDriver
would add --disable-background-networking and others, which hide exactly the
traffic this test is for). tcpdump records DNS, TLS SNI, HTTP Host headers and
connection targets; nothing is decrypted. The hosts are compared with
fork/connection-list.json.

Scenarios (spec background-connections):
  first-run-idle       first run, new-tab page, then idle (#first-run-and-idle)
  password-submission  a local page fills in synthetic credentials and submits
                       them (#password-submission)
  renderer-crash       the first tab's renderer is crashed (chrome://crash),
                       then idle (no-usage-statistics...#fresh-install)

Usage (host):
  traffic_test.py --target linux-dev [--scenario NAME ...] [--idle-minutes 10]
                  [--browser-arg ARG ...]
Exit status: 0 if every host is listed, 1 if any is not, 2 if the test failed.
Reports and captures go to $VB_CHROMIUM_ROOT/logs/traffic-<time>/.
"""
from __future__ import annotations

import argparse
import fnmatch
import http.server
import json
import os
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
CONNECTION_LIST = REPO / "fork" / "connection-list.json"
MOUNT = "/chromium"
NETWORK = "vietbrowser-traffic"
SCENARIOS = ("first-run-idle", "password-submission", "renderer-crash")
# DNS, and every TCP or UDP flow that leaves the container's loopback.
CAPTURE_FILTER = ("udp port 53 or host 127.0.0.11 "
                  "or not (src net 127.0.0.0/8 and dst net 127.0.0.0/8)")

LOGIN_PAGE = b"""<!doctype html><title>Sign in</title>
<form id="form" method="post" action="/login">
  <input id="username" name="username" autocomplete="username">
  <input id="password" name="password" type="password"
         autocomplete="current-password">
  <button id="submit" type="submit">Sign in</button>
</form>
<script>
  // Synthetic credentials only. Filled in and submitted after the page has
  // settled, so the password manager sees an ordinary login.
  setTimeout(() => {
    document.getElementById('username').value = 'synthetic.user@example.test';
    document.getElementById('password').value = 'Synthetic-Password-4821';
    document.getElementById('submit').click();
  }, 3000);
</script>"""
WELCOME_PAGE = b"<!doctype html><title>Welcome</title><p>Signed in.</p>"


class LoginHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:  # noqa: N802
        self._send(LOGIN_PAGE if self.path.startswith("/login") else WELCOME_PAGE)

    def do_POST(self) -> None:  # noqa: N802
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        self.server.submitted = True  # type: ignore[attr-defined]
        self.send_response(303)
        self.send_header("Location", "/welcome")
        self.end_headers()

    def _send(self, body: bytes) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args) -> None:
        pass


def load_list(path: Path) -> list[dict]:
    return json.loads(path.read_text())["entries"]


def classify(host: str, entries: list[dict]) -> tuple[str, dict | None]:
    """Returns ("listed" | "pending" | "unlisted", the matching entry)."""
    for entry in entries:
        if fnmatch.fnmatch(host, entry["host"]):
            return ("listed" if entry.get("status") == "listed" else "pending"), entry
    return "unlisted", None


# ---------------------------------------------------------------- inside ----

def start_capture(pcap: Path) -> subprocess.Popen:
    capture = subprocess.Popen(
        ["tcpdump", "-i", "any", "-n", "-U", "-s", "0", "-w", str(pcap), CAPTURE_FILTER],
        stderr=subprocess.PIPE, text=True)
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        line = capture.stderr.readline()
        if "listening on" in line:
            threading.Thread(target=capture.stderr.read, daemon=True).start()
            return capture
        if capture.poll() is not None:
            break
    raise RuntimeError("tcpdump did not start: " + (capture.stderr.read() or "no output"))


def stop(process: subprocess.Popen, sig: int = signal.SIGTERM, wait: float = 30) -> int | None:
    if process.poll() is None:
        process.send_signal(sig)
        try:
            process.wait(wait)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(10)
    return process.returncode


def xwd_to_png(xwd: bytes) -> bytes:
    """Converts Xvfb's framebuffer (XWD, 32 bits per pixel) to a PNG."""
    fields = struct.unpack(">25I", xwd[:100])
    header, width, height, line_bytes, colors = fields[0], fields[4], fields[5], fields[12], fields[19]
    start = header + colors * 12
    rows = []
    for y in range(height):
        line = xwd[start + y * line_bytes:start + y * line_bytes + width * 4]
        pixels = bytearray(width * 3)
        pixels[0::3], pixels[1::3], pixels[2::3] = line[2::4], line[1::4], line[0::4]
        rows.append(b"\x00" + bytes(pixels))

    def chunk(kind: bytes, data: bytes) -> bytes:
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b""))


def crash_renderers() -> list[int]:
    """Crashes every renderer process with SIGSEGV, as a renderer bug would."""
    crashed = []
    for proc in Path("/proc").iterdir():
        if not proc.name.isdigit():
            continue
        try:
            # Chrome rewrites its children's process titles into one string.
            cmdline = (proc / "cmdline").read_bytes().replace(b"\0", b" ")
        except OSError:
            continue
        if b"/chrome " in cmdline and b" --type=renderer " in cmdline:
            try:
                os.kill(int(proc.name), signal.SIGSEGV)
                crashed.append(int(proc.name))
            except ProcessLookupError:
                pass
    return crashed


def run_browser(chrome: Path, profile: Path, url: str | None, seconds: float,
                extra: list[str], log: Path, screenshot: Path, netlog: Path,
                action=None) -> dict:
    """Runs the browser for `seconds`, then asks it to quit (SIGTERM).

    `action`, if any, runs 15 s after the start; a screenshot of the display
    is saved at 20 s.
    """
    display = ":%d" % (90 + os.getpid() % 100)
    framebuffer = Path(tempfile.mkdtemp(prefix="vb-fb-"))
    xvfb = subprocess.Popen(["Xvfb", display, "-screen", "0", "1280x800x24", "-nolisten", "tcp",
                             "-fbdir", str(framebuffer)],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    env = dict(os.environ, DISPLAY=display)
    env.pop("XDG_CURRENT_DESKTOP", None)
    # The net log names the URL behind each connection; it is written
    # locally and changes nothing the browser sends.
    command = [str(chrome), f"--user-data-dir={profile}", "--enable-logging=stderr",
               f"--log-net-log={netlog}", *extra] + ([url] if url else [])
    started = time.monotonic()
    with log.open("w") as log_file:
        browser = subprocess.Popen(command, env=env, stdout=log_file, stderr=subprocess.STDOUT)
        early_exit = None
        action_result = None
        try:
            browser.wait(min(15, seconds))
            early_exit = browser.returncode
        except subprocess.TimeoutExpired:
            pass
        if early_exit is None and action:
            action_result = action()
        try:
            if early_exit is None:
                browser.wait(min(5, seconds))
                early_exit = browser.returncode
        except subprocess.TimeoutExpired:
            screenshot.write_bytes(xwd_to_png((framebuffer / "Xvfb_screen0").read_bytes()))
            try:
                browser.wait(max(0, seconds - 20))
                early_exit = browser.returncode
            except subprocess.TimeoutExpired:
                pass
        code = stop(browser) if early_exit is None else early_exit
    stop(xvfb)
    return {"command": command, "ran_seconds": round(time.monotonic() - started, 1),
            "exited_early_with": early_exit, "exit_code": code, "action_result": action_result}


def scenario_run(name: str, chrome: Path, work: Path, idle_minutes: float,
                 extra: list[str]) -> dict:
    profile = work / f"{name}-profile"
    log = work / f"{name}-browser.log"
    details: dict = {}
    server = None
    if name == "first-run-idle":
        url, seconds = None, idle_minutes * 60
    elif name == "password-submission":
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), LoginHandler)
        server.submitted = False  # type: ignore[attr-defined]
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url, seconds = f"http://127.0.0.1:{server.server_port}/login", 90
    elif name == "renderer-crash":
        url, seconds = None, 120
    else:
        raise ValueError(name)
    details.update(run_browser(chrome, profile, url, seconds, extra, log,
                               work / f"{name}-screen.png", work / f"{name}-netlog.json",
                               crash_renderers if name == "renderer-crash" else None))
    if server:
        details["credentials_submitted"] = server.submitted  # type: ignore[attr-defined]
        server.shutdown()
    if name == "renderer-crash":
        details["renderers_crashed"] = len(details.get("action_result") or [])
    return details


def inside(args: argparse.Namespace) -> int:
    sys.path.insert(0, str(HERE))
    import traffic_capture  # noqa: PLC0415

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    chrome = Path(MOUNT) / "src" / "out" / args.target / "chrome"
    entries = load_list(CONNECTION_LIST)
    report: dict = {"target": args.target, "scenarios": {}}
    failed = False
    work = Path(tempfile.mkdtemp(prefix="vb-traffic-"))
    for name in args.scenario:
        pcap = out / f"{name}.pcap"
        capture = start_capture(pcap)
        capture_started = time.time()
        try:
            details = scenario_run(name, chrome, work, args.idle_minutes, args.browser_arg)
        finally:
            time.sleep(2)
            stop(capture, signal.SIGINT)
        for suffix in ("browser.log", "screen.png", "netlog.json"):
            if (work / f"{name}-{suffix}").exists():
                (out / f"{name}-{suffix}").write_bytes((work / f"{name}-{suffix}").read_bytes())
        try:
            requests = traffic_capture.netlog_requests(out / f"{name}-netlog.json")
        except (OSError, ValueError, KeyError) as error:
            requests, details["netlog_error"] = {}, str(error)
        hosts = []
        for contact in sorted(traffic_capture.contacts(pcap).values(), key=lambda c: c.first_seen):
            status, entry = classify(contact.host, entries)
            failed |= status != "listed"
            hosts.append({"host": contact.host, "status": status,
                          "entry": entry["host"] if entry else None,
                          "decision": entry.get("decision") if entry else None,
                          "first_seen_s": round(contact.first_seen - capture_started, 1),
                          "sources": sorted(contact.sources), "ports": sorted(contact.ports),
                          "requests": sorted(requests.get(contact.host, ()))})
        report["scenarios"][name] = {"details": details, "hosts": hosts,
                                     "unlisted": [h["host"] for h in hosts if h["status"] == "unlisted"],
                                     "pending": [h["host"] for h in hosts if h["status"] == "pending"]}
    report["passed"] = not failed
    (out / "report.json").write_text(json.dumps(report, indent=2))
    return 0 if not failed else 1


# ------------------------------------------------------------------ host ----

def host(args: argparse.Namespace) -> int:
    root = os.environ.get("VB_CHROMIUM_ROOT")
    if not root:
        print("traffic_test.py: VB_CHROMIUM_ROOT is not set", file=sys.stderr)
        return 2
    stamp = time.strftime("%Y%m%d-%H%M%S")
    out_host = Path(root) / "logs" / f"traffic-{stamp}"
    # A user-defined network gives the container Docker's embedded resolver,
    # which the browser uses as plain DNS (as with an ISP's resolver), so the
    # capture sees every name. On the default bridge the container gets the
    # host's public resolver, which the browser upgrades to DNS over HTTPS.
    if subprocess.run(["docker", "network", "inspect", NETWORK],
                      capture_output=True).returncode != 0:
        subprocess.run(["docker", "network", "create", "--label", "vietbrowser.build=1",
                        NETWORK], check=True, capture_output=True)
    command = [sys.executable, str(HERE / "build_env.py"), "run", "--network", NETWORK,
               "--browser-sandbox", "--cap-add", "NET_RAW", "--cap-add", "NET_ADMIN", "--",
               "python3", str(HERE / "traffic_test.py"), "--inside", "--target", args.target,
               "--out", f"{MOUNT}/logs/traffic-{stamp}", "--idle-minutes", str(args.idle_minutes)]
    for name in args.scenario:
        command += ["--scenario", name]
    for arg in args.browser_arg:
        command += [f"--browser-arg={arg}"]
    started = time.monotonic()
    code = subprocess.run(command).returncode
    report_path = out_host / "report.json"
    if not report_path.exists():
        print(f"traffic_test.py: no report (container exit {code})", file=sys.stderr)
        return 2
    report = json.loads(report_path.read_text())
    for name, result in report["scenarios"].items():
        print(f"== {name}: {len(result['hosts'])} hosts, {len(result['unlisted'])} unlisted, "
              f"{len(result['pending'])} pending")
        for item in result["hosts"]:
            note = f" (decision {item['decision']})" if item["decision"] else ""
            print(f"  {item['status']:8} {item['first_seen_s']:7.1f}s  {item['host']}"
                  f"  [{','.join(item['sources'])}]{note}")
            for request in item.get("requests", []):
                print(f"{'':20}{request}")
    print(f"{'PASS' if report['passed'] else 'FAIL'}  traffic: report {report_path} "
          f"({time.monotonic() - started:.0f} s)")
    return 0 if report["passed"] else 1


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--target", default="linux-dev")
    parser.add_argument("--scenario", action="append", choices=SCENARIOS)
    parser.add_argument("--idle-minutes", type=float, default=10)
    parser.add_argument("--browser-arg", action="append", default=[],
                        help="extra browser switch, e.g. to plant a connection")
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--out", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    args.scenario = args.scenario or list(SCENARIOS)
    try:
        return inside(args) if args.inside else host(args)
    except RuntimeError as error:
        print(f"traffic_test.py: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
