#!/usr/bin/env python3
"""ChromeDriver smoke test of a built VietBrowser (task 2.6, design D7).

covers: platform-support/release-platforms#smoke-test-on-each-release-platform
        (here on the Linux development build; the release platforms follow in
        task 7.5)

Steps, each timed:
  1. start   ChromeDriver starts the browser with a new, temporary profile.
  2. https   Open a page from a local HTTPS test server. The server uses a
             certificate made for this run, which the browser accepts only by
             its public key (--ignore-certificate-errors-spki-list), so the
             TLS handshake is real. Check the page's title, that it came over
             HTTPS, and that the browser lists VietBrowser in
             navigator.userAgentData.brands (the branded build is the one
             under test).
  3. tab     Open a second tab and load a page in it.
  4. window  Open a second window and load a page in it. Check that the
             second tab is in the first window and the new window is another.
  5. quit    Open one more page, then at once end the session, which quits
             the browser the way a user's exit does. Check that every browser
             process of this profile has exited within 10 s, that the log
             shows no crash, and that the profile's history holds the page
             opened just before quitting. This also covers the carry-over row
             browser-shell / Graceful shutdown (task 6.2): "Exit with pending
             writes" and "Engine processes terminated".

Uses only the Python standard library and the W3C WebDriver protocol, so it
runs wherever ChromeDriver and Python run. openssl makes the test certificate;
where there is none (Windows), --certificate-dir gives one made beforehand.
Process checks use /proc on Linux, `ps` on macOS and PowerShell on Windows; the
macOS and Windows forms are untested until those builds exist (task 7.5).

  smoke_test.py --target linux-dev
      the browser and chromedriver from $VB_CHROMIUM_ROOT/src/out/<target>
  smoke_test.py --browser PATH --chromedriver PATH [--headed] [--keep]

On Linux the browser runs on Chromium's headless Ozone platform (no display
needed, sandbox on) unless --headed is given. The test uses a temporary home
folder and profile, so the user's own profiles are never touched.

Exit status: 0 when every check passes, 1 when a check fails, 2 when the test
could not run. Prints a JSON report; the temporary folder (logs, profile) is
kept when the test fails or with --keep.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import re
import shutil
import signal
import socket
import sqlite3
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PAGES = {
    "/": "VietBrowser smoke test: first page",
    "/tab": "VietBrowser smoke test: second tab",
    "/window": "VietBrowser smoke test: second window",
    "/last": "VietBrowser smoke test: last page before quitting",
}
PROCESS_EXIT_LIMIT_S = 10
CRASH_RE = re.compile(r"Received signal \d+|Check failed:|FATAL:|tab crashed|"
                      r"Renderer process crashed|Segmentation fault|Aborted \(core dumped\)")


class SetupError(Exception):
    """The test could not run (exit 2)."""


class CheckFailed(Exception):
    """A step's check failed (exit 1)."""


# --------------------------------------------------------------------------
# Local HTTPS server


def make_certificate(folder: Path) -> tuple[Path, Path, str]:
    """A self-signed certificate for 127.0.0.1 and localhost, and its SPKI hash."""
    if not shutil.which("openssl"):
        raise SetupError("openssl is needed to make the test certificate "
                         "(or give --certificate-dir)")
    cert, key = folder / "cert.pem", folder / "key.pem"
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                    "-subj", "/CN=VietBrowser smoke test", "-keyout", str(key), "-out", str(cert),
                    "-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1"],
                   check=True, capture_output=True)
    return cert, key, spki_hash(cert.read_bytes())


def _der_header(data: bytes, at: int) -> tuple[int, int, int]:
    """(tag, header length, content length) of the DER element at `at`."""
    tag, first = data[at], data[at + 1]
    if first < 0x80:
        return tag, 2, first
    count = first & 0x7F
    return tag, 2 + count, int.from_bytes(data[at + 2:at + 2 + count], "big")


def spki_hash(pem: bytes) -> str:
    """Base64 SHA-256 of a PEM certificate's SubjectPublicKeyInfo: the value
    of --ignore-certificate-errors-spki-list. Pure Python, so a machine
    without openssl (Windows) can check a certificate made elsewhere."""
    text = pem.decode("ascii")
    body = text.split("-----BEGIN CERTIFICATE-----", 1)[1].split("-----END CERTIFICATE-----", 1)[0]
    der = base64.b64decode("".join(body.split()))
    _, header, _ = _der_header(der, 0)  # Certificate
    at = header
    _, header, _ = _der_header(der, at)  # TBSCertificate
    at += header
    # version [0] (optional), serialNumber, signature, issuer, validity,
    # subject, subjectPublicKeyInfo.
    tag, header, length = _der_header(der, at)
    if tag == 0xA0:
        at += header + length
    for _ in range(5):
        _, header, length = _der_header(der, at)
        at += header + length
    _, header, length = _der_header(der, at)
    return base64.b64encode(hashlib.sha256(der[at:at + header + length]).digest()).decode()


def certificate_from(folder: Path) -> tuple[Path, Path, str]:
    """cert.pem and key.pem made beforehand in `folder`, and the SPKI hash."""
    cert, key = folder / "cert.pem", folder / "key.pem"
    for path in (cert, key):
        if not path.is_file():
            raise SetupError(f"no {path}")
    return cert, key, spki_hash(cert.read_bytes())


class Server:
    def __init__(self, cert: Path, key: Path) -> None:
        self.requests: list[dict] = []
        requests = self.requests

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self) -> None:  # noqa: N802 (http.server's name)
                title = PAGES.get(self.path.split("?")[0])
                requests.append({"path": self.path, "tls": self.connection.version(),
                                 "status": 200 if title else 404})
                body = (f"<!doctype html><meta charset=utf-8><title>{title}</title>"
                        f"<h1>{title}</h1>" if title else "not found").encode("utf-8")
                self.send_response(200 if title else 404)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args) -> None:
                pass

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(str(cert), str(key))
        self.httpd.socket = context.wrap_socket(self.httpd.socket, server_side=True)
        self.url = f"https://127.0.0.1:{self.httpd.server_address[1]}"
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def close(self) -> None:
        self.httpd.shutdown()
        self.httpd.server_close()


# --------------------------------------------------------------------------
# WebDriver


class WebDriver:
    """Just enough of the W3C WebDriver protocol, over plain HTTP."""

    def __init__(self, port: int) -> None:
        self.base = f"http://127.0.0.1:{port}"
        self.opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))  # never a proxy
        self.session = ""

    def call(self, method: str, path: str, body: dict | None = None, timeout: float = 60):
        url = self.base + path.replace("{session}", self.session)
        data = json.dumps(body).encode() if body is not None else None
        request = urllib.request.Request(url, data=data, method=method,
                                         headers={"Content-Type": "application/json"})
        try:
            with self.opener.open(request, timeout=timeout) as response:
                return json.loads(response.read() or b"{}").get("value")
        except urllib.error.HTTPError as error:
            value = json.loads(error.read() or b"{}").get("value", {})
            message = (value.get("message") or "").splitlines()
            raise CheckFailed(f"{method} {path}: {value.get('error')}: "
                              f"{message[0] if message else ''}") from None

    def wait_ready(self, seconds: float) -> dict:
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            try:
                status = self.call("GET", "/status", timeout=2)
                if status and status.get("ready"):
                    return status
            except (urllib.error.URLError, ConnectionError, OSError, CheckFailed):
                pass
            time.sleep(0.2)
        raise SetupError(f"ChromeDriver did not become ready within {seconds:.0f} s")

    def window_id(self, handle: str) -> int:
        """The browser window that holds a tab, from the DevTools protocol."""
        self.call("POST", "/session/{session}/window", {"handle": handle})
        result = self.call("POST", "/session/{session}/goog/cdp/execute",
                           {"cmd": "Browser.getWindowForTarget", "params": {}})
        return result["windowId"]


# --------------------------------------------------------------------------
# Browser processes


def browser_processes(profile: Path) -> list[int]:
    """IDs of processes started with this profile folder."""
    marker = f"--user-data-dir={profile}"
    found = []
    if Path("/proc/self/cmdline").exists():
        for entry in Path("/proc").iterdir():
            if not entry.name.isdigit():
                continue
            try:
                cmdline = (entry / "cmdline").read_bytes().replace(b"\0", b" ").decode("utf-8", "replace")
            except OSError:
                continue
            if marker in cmdline:
                found.append(int(entry.name))
        return found
    if os.name == "posix":
        out = subprocess.run(["ps", "-axww", "-o", "pid=,command="], capture_output=True, text=True).stdout
    else:
        out = subprocess.run(["powershell", "-NoProfile", "-Command",
                              "Get-CimInstance Win32_Process | ForEach-Object "
                              "{ \"$($_.ProcessId) $($_.CommandLine)\" }"],
                             capture_output=True, text=True).stdout
    for line in out.splitlines():
        pid, _, command = line.strip().partition(" ")
        if marker in command and pid.isdigit():
            found.append(int(pid))
    return found


def process_tree(pids: list[int]) -> list[int]:
    """`pids` and every process descended from them. Linux only (from /proc);
    elsewhere `pids` as given. The browser's helper processes carry its
    --user-data-dir, except a few, such as the GPU process's broker on Linux."""
    if not Path("/proc/self/stat").exists():
        return sorted(pids)
    parents = {}
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            stat = (entry / "stat").read_text(errors="replace")
        except OSError:
            continue
        parents[int(entry.name)] = int(stat.rsplit(")", 1)[1].split()[1])
    tree, grew = set(pids), True
    while grew:
        grew = False
        for pid, parent in parents.items():
            if parent in tree and pid not in tree:
                tree.add(pid)
                grew = True
    return sorted(tree)


def still_running(pids: list[int]) -> list[int]:
    """Those of `pids` still running: present and not a zombie, which has
    exited and waits only for its parent to collect it (Linux, from /proc;
    elsewhere none)."""
    if not Path("/proc/self/stat").exists():
        return []
    running = []
    for pid in pids:
        try:
            stat = Path(f"/proc/{pid}/stat").read_text(errors="replace")
        except OSError:
            continue
        if stat.rsplit(")", 1)[1].split()[0] != "Z":
            running.append(pid)
    return running


def visited(profile: Path, url: str) -> bool:
    """Whether the profile's history database records a visit to `url`."""
    database = profile / "Default" / "History"
    if not database.exists():
        return False
    connection = sqlite3.connect(f"file:{database}?mode=ro", uri=True)
    try:
        row = connection.execute(
            "SELECT COUNT(*) FROM visits JOIN urls ON visits.url = urls.id WHERE urls.url = ?",
            (url,)).fetchone()
    finally:
        connection.close()
    return bool(row and row[0])


def free_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


# --------------------------------------------------------------------------
# The test


class Smoke:
    def __init__(self, browser: Path, chromedriver: Path, work: Path, headed: bool,
                 certificate_dir: Path | None = None) -> None:
        self.browser, self.chromedriver, self.work, self.headed = browser, chromedriver, work, headed
        self.certificate_dir = certificate_dir
        self.profile = work / "profile"
        self.log = work / "chromedriver.log"
        self.steps: list[dict] = []
        self.checks: dict[str, bool] = {}
        self.info: dict = {}

    def check(self, name: str, ok: bool, detail: str = "") -> None:
        self.checks[name] = bool(ok)
        if not ok:
            raise CheckFailed(f"{name}{': ' + detail if detail else ''}")

    def step(self, name: str, action) -> None:
        started = time.monotonic()
        entry = {"step": name, "ok": False}
        self.steps.append(entry)
        try:
            detail = action()
            entry["ok"] = True
            if detail:
                entry.update(detail)
        finally:
            entry["seconds"] = round(time.monotonic() - started, 2)

    def environment(self) -> dict[str, str]:
        env = dict(os.environ)
        if sys.platform.startswith("linux"):
            home = self.work / "home"
            for sub in ("config", "cache", "data"):
                (home / sub).mkdir(parents=True, exist_ok=True)
            env.update(HOME=str(home), XDG_CONFIG_HOME=str(home / "config"),
                       XDG_CACHE_HOME=str(home / "cache"), XDG_DATA_HOME=str(home / "data"))
        return env

    def run(self) -> None:
        cert, key, spki = (certificate_from(self.certificate_dir) if self.certificate_dir
                           else make_certificate(self.work))
        server = Server(cert, key)
        self.info["server"] = server.url
        port = free_port()
        driver_proc = subprocess.Popen(
            [str(self.chromedriver), f"--port={port}", f"--log-path={self.log}", "--enable-chrome-logs"],
            env=self.environment(), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        wd = WebDriver(port)
        try:
            status = wd.wait_ready(30)
            self.info["chromedriver_version"] = status.get("build", {}).get("version")
            self.step("start", lambda: self.start(wd, spki))
            self.step("https", lambda: self.https(wd, server))
            self.step("tab", lambda: self.tab(wd, server))
            self.step("window", lambda: self.window(wd, server))
            self.step("quit", lambda: self.quit(wd, server))
            self.info["requests"] = server.requests
        finally:
            driver_proc.terminate()
            try:
                driver_proc.wait(10)
            except subprocess.TimeoutExpired:
                driver_proc.kill()
            server.close()
            leftover = browser_processes(self.profile)
            for pid in leftover:  # only after a failed quit; reported as a failure
                try:
                    os.kill(pid, signal.SIGKILL if hasattr(signal, "SIGKILL") else signal.SIGTERM)
                except OSError:
                    pass

    def start(self, wd: WebDriver, spki: str) -> dict:
        args = [f"--user-data-dir={self.profile}", "--no-first-run", "--no-default-browser-check",
                "--password-store=basic", f"--ignore-certificate-errors-spki-list={spki}"]
        if sys.platform.startswith("linux") and not self.headed:
            args.append("--ozone-platform=headless")
        result = wd.call("POST", "/session", {"capabilities": {"alwaysMatch": {
            "browserName": "chrome",
            "goog:chromeOptions": {"binary": str(self.browser), "args": args},
        }}}, timeout=120)
        wd.session = result["sessionId"]
        caps = result["capabilities"]
        self.info["browser_version"] = caps.get("browserVersion")
        self.check("the browser started with the temporary profile",
                   bool(browser_processes(self.profile)), "no browser process uses the profile")
        return {"browser_version": caps.get("browserVersion")}

    def https(self, wd: WebDriver, server: Server) -> dict:
        wd.call("POST", "/session/{session}/url", {"url": server.url + "/"})
        title = wd.call("GET", "/session/{session}/title")
        protocol = wd.call("POST", "/session/{session}/execute/sync",
                           {"script": "return location.protocol", "args": []})
        brands = wd.call("POST", "/session/{session}/execute/sync", {"script":
                         "return navigator.userAgentData ? "
                         "navigator.userAgentData.brands.map(b => b.brand) : null", "args": []})
        tls = next((r["tls"] for r in server.requests if r["path"] == "/"), None)
        self.check("the HTTPS page loaded", title == PAGES["/"], f"title {title!r}")
        self.check("the page came over HTTPS", protocol == "https:" and tls is not None,
                   f"protocol {protocol!r}, TLS {tls!r}")
        self.check("the browser is VietBrowser", bool(brands) and "VietBrowser" in brands,
                   f"brands {brands!r}")
        return {"title": title, "tls": tls, "brands": brands}

    def open_and_load(self, wd: WebDriver, kind: str, url: str) -> str:
        handle = wd.call("POST", "/session/{session}/window/new", {"type": kind})["handle"]
        wd.call("POST", "/session/{session}/window", {"handle": handle})
        wd.call("POST", "/session/{session}/url", {"url": url})
        return handle

    def tab(self, wd: WebDriver, server: Server) -> dict:
        self.first = wd.call("GET", "/session/{session}/window")
        self.second_tab = self.open_and_load(wd, "tab", server.url + "/tab")
        title = wd.call("GET", "/session/{session}/title")
        self.check("the second tab loaded", title == PAGES["/tab"], f"title {title!r}")
        return {"title": title}

    def window(self, wd: WebDriver, server: Server) -> dict:
        second_window = self.open_and_load(wd, "window", server.url + "/window")
        title = wd.call("GET", "/session/{session}/title")
        self.check("the second window loaded", title == PAGES["/window"], f"title {title!r}")
        handles = wd.call("GET", "/session/{session}/window/handles")
        self.check("three tabs are open", len(handles) == 3, f"{len(handles)} handles")
        ids = {name: wd.window_id(h) for name, h in
               (("first", self.first), ("second tab", self.second_tab), ("second window", second_window))}
        self.check("the second tab is in the first window", ids["first"] == ids["second tab"], str(ids))
        self.check("the second window is a separate window", ids["second window"] != ids["first"], str(ids))
        return {"title": title, "window_ids": ids}

    def quit(self, wd: WebDriver, server: Server) -> dict:
        last = server.url + "/last"
        wd.call("POST", "/session/{session}/url", {"url": last})
        loaded_at = time.monotonic()
        before = process_tree(browser_processes(self.profile))
        self.check("the browser's processes were found before quitting", bool(before))
        wd.call("DELETE", "/session/{session}", timeout=60)
        quit_at = time.monotonic()

        def left() -> list[int]:
            return sorted(set(browser_processes(self.profile)) | set(still_running(before)))

        while left() and time.monotonic() - quit_at < 30:
            time.sleep(0.2)
        exited_after = time.monotonic() - quit_at
        left = left()
        self.check("every browser process exited", not left, f"still running: {left}")
        self.check(f"every browser process exited within {PROCESS_EXIT_LIMIT_S} s",
                   exited_after <= PROCESS_EXIT_LIMIT_S, f"{exited_after:.1f} s")
        log = self.log.read_text(encoding="utf-8", errors="replace") if self.log.exists() else ""
        crashes = sorted({m.group(0) for m in CRASH_RE.finditer(log)})
        self.check("no crash in the browser's log", not crashes, ", ".join(crashes))
        self.check("the page opened just before quitting is in history",
                   visited(self.profile, last), last)
        return {"processes_before_quit": len(before),
                "processes_exited_after_s": round(exited_after, 1),
                "last_page_loaded_before_quit_s": round(quit_at - loaded_at, 2)}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--target", help="build target under $VB_CHROMIUM_ROOT/src/out")
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--chromedriver", type=Path)
    parser.add_argument("--headed", action="store_true", help="Linux: use the display instead of headless Ozone")
    parser.add_argument("--keep", action="store_true", help="keep the temporary folder")
    parser.add_argument("--certificate-dir", type=Path,
                        help="use cert.pem and key.pem from this folder instead of making "
                             "them with openssl (Windows has no openssl)")
    args = parser.parse_args(argv)
    if args.target:
        out = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser() / "src" / "out" / args.target
        exe = ".exe" if os.name == "nt" else ""
        args.browser = args.browser or out / f"vietbrowser{exe}"
        args.chromedriver = args.chromedriver or out / f"chromedriver{exe}"
    if not args.browser or not args.chromedriver:
        parser.error("give --target, or --browser and --chromedriver")
    for path in (args.browser, args.chromedriver):
        if not path.is_file():
            print(f"smoke_test.py: {path} does not exist (build it first)", file=sys.stderr)
            return 2

    work = Path(tempfile.mkdtemp(prefix="vb-smoke-"))
    smoke = Smoke(args.browser.resolve(), args.chromedriver.resolve(), work, args.headed,
                  args.certificate_dir)
    started = time.monotonic()
    error, code = None, 0
    try:
        smoke.run()
    except CheckFailed as failure:
        error, code = str(failure), 1
    except (SetupError, OSError, subprocess.CalledProcessError) as failure:
        error, code = f"could not run: {failure}", 2
    report = {
        "browser": str(args.browser), "chromedriver": str(args.chromedriver),
        "platform": sys.platform, "headless": sys.platform.startswith("linux") and not args.headed,
        **smoke.info, "steps": smoke.steps, "checks": smoke.checks,
        "seconds": round(time.monotonic() - started, 1),
        "passed": code == 0 and bool(smoke.checks) and all(smoke.checks.values()),
    }
    if error:
        report["error"] = error
    if code or args.keep:
        report["kept"] = str(work)
    else:
        shutil.rmtree(work, ignore_errors=True)
    print(json.dumps(report, indent=2, ensure_ascii=False))
    return 0 if report["passed"] else (code or 1)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
